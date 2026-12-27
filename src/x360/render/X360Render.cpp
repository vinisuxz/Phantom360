// X360Render.cpp -- Xenos backend primitives (see X360Render.h).
//
// One shader pair emulates the fixed-function pipeline the game uses: MVP
// transform, vertex colour, one texture (plus the lightmap unit), alpha test and
// fog. Everything else the GL state machine holds is Xenos register state set per
// draw (depth, blend, cull, colour mask).
#include "x360/render/X360Render.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <chrono>

// The header xsdk_add_shaders writes for the target (<target>_shaders.h): uber_vert, uber_frag and the
// UBER_* register enums. The build names it through OC_X360_SHADER_HEADER.
#include OC_X360_SHADER_HEADER
#include "x360/render/X360Matrix.h"
#include "x360/render/X360Texture.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/texture.h"

namespace xr
{
namespace
{
constexpr std::uint32_t kWidth = 1280;
constexpr std::uint32_t kHeight = 720;
constexpr int kBuffers = 2;
constexpr std::uint32_t kRingBytes = 48u * 1024u * 1024u; // per frame in flight
constexpr std::uint32_t kStrideBytes = 32;
constexpr std::uint32_t kBeginTimeoutMs = 5000;
constexpr std::uint32_t kFenceTimeoutMs = 2000;

// ---- GPU objects ----
bool s_ready = false;
XsdkShader s_vertex = {};
XsdkShader s_pixel = {};
volatile std::uint32_t* s_ring[kBuffers] = {};
std::uint32_t s_ringUsed = 0;
int s_ringIndex = 0;
std::uint32_t s_ringFence[kBuffers] = {};
bool s_ringFenceValid[kBuffers] = {};
bool s_ringOverflowLogged = false;

// ---- frame ----
bool s_frameOpen = false;
std::uint32_t s_frameAddress = 0;
std::uint32_t s_drawsThisFrame = 0;
std::uint32_t s_lastDraws = 0;

// Profiling: where a frame's wall time goes (logged as "x360 perf" every 120 frames).
using PerfClock = std::chrono::steady_clock;
double perfMs(PerfClock::time_point a, PerfClock::time_point b)
{
	return std::chrono::duration<double, std::milli>(b - a).count();
}
double s_perfFenceMs = 0, s_perfBeginMs = 0, s_perfSubmitMs = 0, s_perfPresentMs = 0, s_perfStageBytes = 0;
std::uint64_t s_perfDraws = 0, s_perfVerts = 0;
int s_perfFrames = 0, s_perfLogs = 0;
PerfClock::time_point s_perfWindowStart = PerfClock::now();
std::uint32_t s_frameNumber = 0;

// ---- GL-visible state kept here ----
float s_clearColor[4] = {0.0f, 0.0f, 0.0f, 1.0f};
std::uint32_t s_pendingClearArgb = 0xFF000000u; // what the next resolve clears eDRAM to
double s_clearDepth = 1.0;
int s_viewport[4] = {0, 0, static_cast<int>(kWidth), static_cast<int>(kHeight)};
int s_lightmapTexture = 0;
bool s_lightmapActive = false;
float s_lightmapCoord[2] = {1.0f, 1.0f};

std::uint32_t packArgb(const float c[4])
{
	auto q = [](float v) -> std::uint32_t {
		const float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
		return static_cast<std::uint32_t>(clamped * 255.0f + 0.5f);
	};
	return q(c[3]) << 24 | q(c[0]) << 16 | q(c[1]) << 8 | q(c[2]);
}

const XsdkVertexElement kLayout[] = {
	{ XSDK_USAGE_POSITION, 0, XSDK_VERTEX_FLOAT3, 0, 0, { 0, 0, 0, 0 }, false },
	// Word 5 holds 0xRRGGBBAA on this big-endian console (Tessellator); the fetch
	// reads byte 0 (lowest bits) as x, so x..w pick the format's W, Z, Y, X.
	{ XSDK_USAGE_COLOR, 0, XSDK_VERTEX_UBYTE4N, 0, 20,
	  { XSDK_COMPONENT_W, XSDK_COMPONENT_Z, XSDK_COMPONENT_Y, XSDK_COMPONENT_X }, false },
	{ XSDK_USAGE_TEXCOORD, 0, XSDK_VERTEX_FLOAT2, 0, 12, { 0, 0, 0, 0 }, false },
	// Packed lightmap brightness (two 16-bit coordinates).
	{ XSDK_USAGE_TEXCOORD, 1, XSDK_VERTEX_SHORT2, 0, 28, { 0, 0, 0, 0 }, false },
};

// ---- uniforms ----
struct VertexUniforms // std140: mat4 mvp; vec4 mvz; vec4 uv; vec4 flags
{
	float mvp[16];   // column-major GL, clip z already remapped to Xenos 0..w
	float mvz[4];    // model-view row giving eye-space z
	float uv[4];     // xy texcoord scale; zw model-wide lightmap coordinate
	float flags[4];  // x: vertices carry their own lightmap word
};
struct PixelUniforms // std140: vec4 fogColor; vec4 fog; vec4 alpha
{
	float fogColor[4];
	float fog[4];    // start, end, density, mode (0 off, 1 linear, 2 exp, 3 exp2)
	float alpha[4];  // func, ref, texture enabled, lightmap enabled
};
struct Uniforms
{
	VertexUniforms vertex;
	PixelUniforms pixel;
};

void multiply(const float* a, const float* b, float* out) // out = a * b, column-major
{
	for (int col = 0; col < 4; ++col)
		for (int row = 0; row < 4; ++row)
		{
			float sum = 0.0f;
			for (int k = 0; k < 4; ++k)
				sum += a[k * 4 + row] * b[col * 4 + k];
			out[col * 4 + row] = sum;
		}
}

int alphaFuncCode(RenderCompare f)
{
	switch (f)
	{
	case RenderCompare::Always: return 0;
	case RenderCompare::Greater: return 1;
	case RenderCompare::GreaterEqual: return 2;
	case RenderCompare::Less: return 3;
	case RenderCompare::LessEqual: return 4;
	case RenderCompare::Equal: return 5;
	case RenderCompare::NotEqual: return 6;
	case RenderCompare::Never: return 7;
	}
	return 0;
}

// Uniform blocks take consecutive float constants from the register the build header
// names (UBER_<STAGE>_UNIFORM_<set>_<binding>); a mat4 is four of them, column by column.
void applyUniforms(const Uniforms& u)
{
	xsdk_gpu_set_vertex_constants(UBER_VERT_UNIFORM_0_0, reinterpret_cast<const float*>(&u.vertex),
	                              sizeof(VertexUniforms) / 16u);
	xsdk_gpu_set_pixel_constants(UBER_FRAG_UNIFORM_0_0, reinterpret_cast<const float*>(&u.pixel),
	                             sizeof(PixelUniforms) / 16u);
}

// ---- pipeline state ----
std::uint32_t blendFactor(RenderBlendFactor f)
{
	switch (f)
	{
	case RenderBlendFactor::Zero: return XSDK_BLEND_ZERO;
	case RenderBlendFactor::One: return XSDK_BLEND_ONE;
	case RenderBlendFactor::SrcColor: return XSDK_BLEND_SRC_COLOR;
	case RenderBlendFactor::OneMinusSrcColor: return XSDK_BLEND_ONE_MINUS_SRC_COLOR;
	case RenderBlendFactor::SrcAlpha: return XSDK_BLEND_SRC_ALPHA;
	case RenderBlendFactor::OneMinusSrcAlpha: return XSDK_BLEND_ONE_MINUS_SRC_ALPHA;
	case RenderBlendFactor::DstAlpha: return XSDK_BLEND_DST_ALPHA;
	case RenderBlendFactor::OneMinusDstAlpha: return XSDK_BLEND_ONE_MINUS_DST_ALPHA;
	case RenderBlendFactor::DstColor: return XSDK_BLEND_DST_COLOR;
	case RenderBlendFactor::OneMinusDstColor: return XSDK_BLEND_ONE_MINUS_DST_COLOR;
	}
	return XSDK_BLEND_ONE;
}

std::uint32_t compareOp(RenderCompare f)
{
	switch (f)
	{
	case RenderCompare::Never: return XSDK_COMPARE_NEVER;
	case RenderCompare::Less: return XSDK_COMPARE_LESS;
	case RenderCompare::Equal: return XSDK_COMPARE_EQUAL;
	case RenderCompare::LessEqual: return XSDK_COMPARE_LESS_EQUAL;
	case RenderCompare::Greater: return XSDK_COMPARE_GREATER;
	case RenderCompare::NotEqual: return XSDK_COMPARE_NOT_EQUAL;
	case RenderCompare::GreaterEqual: return XSDK_COMPARE_GREATER_EQUAL;
	case RenderCompare::Always: return XSDK_COMPARE_ALWAYS;
	}
	return XSDK_COMPARE_LESS;
}

void applyPipeline(const GpuState& state, bool forceNoColorWrite = false)
{
	XsdkDepthStencil depth = {};
	depth.depth_test = state.depthTest;
	depth.depth_write = state.depthTest && state.depthWrite;
	depth.depth_compare = compareOp(state.depthFunc);
	XsdkDepthStencilState depthState;
	xsdk_gpu_depth_stencil_state(&depthState, &depth);
	xsdk_gpu_set_depth_stencil(&depthState);

	XsdkBlend blend = {};
	if (state.blend)
	{
		blend.color_source = blend.alpha_source = blendFactor(state.blendSrc);
		blend.color_dest = blend.alpha_dest = blendFactor(state.blendDst);
	}
	else
	{
		blend.color_source = blend.alpha_source = XSDK_BLEND_ONE;
		blend.color_dest = blend.alpha_dest = XSDK_BLEND_ZERO;
	}
	blend.color_op = blend.alpha_op = XSDK_BLEND_OP_ADD;
	blend.write_mask = forceNoColorWrite ? 0u
	                   : (state.colorWriteR ? XSDK_WRITE_RED : 0u) | (state.colorWriteG ? XSDK_WRITE_GREEN : 0u) |
	                         (state.colorWriteB ? XSDK_WRITE_BLUE : 0u) | (state.colorWriteA ? XSDK_WRITE_ALPHA : 0u);
	XsdkBlendState blendState;
	xsdk_gpu_blend_state(&blendState, &blend);
	xsdk_gpu_set_blend(&blendState);

	XsdkRaster raster = {};
	raster.cull = !state.cullFace ? XSDK_CULL_NONE
	              : (state.cullFaceMode == RenderFace::Front ? XSDK_CULL_FRONT : XSDK_CULL_BACK);
	raster.front_clockwise = false; // GL: counter-clockwise is front
	raster.fill = XSDK_FILL_SOLID;
	XsdkRasterState rasterState;
	xsdk_gpu_raster_state(&rasterState, &raster);
	xsdk_gpu_set_raster(&rasterState);
}

// ---- frame control ----
void waitFence(std::uint32_t fence)
{
	const NTSTATUS status = xsdk_gpu_wait(fence, kFenceTimeoutMs);
	if (!NT_SUCCESS(status))
		xsdk_log_write("x360 render: xsdk_gpu_wait failed: 0x%08X", (unsigned)status);
}

void applyViewport()
{
	// GL's viewport origin is bottom-left; Xenos' is top-left.
	const float x = static_cast<float>(s_viewport[0]);
	const float w = static_cast<float>(s_viewport[2]);
	const float h = static_cast<float>(s_viewport[3]);
	const float y = static_cast<float>(static_cast<int>(kHeight) - s_viewport[1] - s_viewport[3]);
	xsdk_gpu_set_viewport(x, y, w, h, 0.0f, 1.0f);
}

bool beginFrame()
{
	if (s_frameOpen)
		return true;
	if (!s_ready)
		return false;
	// The ring half we are about to write was used two frames ago.
	if (s_ringFenceValid[s_ringIndex])
	{
		const PerfClock::time_point t0 = PerfClock::now();
		waitFence(s_ringFence[s_ringIndex]);
		s_perfFenceMs += perfMs(t0, PerfClock::now());
		s_ringFenceValid[s_ringIndex] = false;
	}
	const PerfClock::time_point tb = PerfClock::now();
	const NTSTATUS status = xsdk_present_begin(&s_frameAddress, kBeginTimeoutMs);
	s_perfBeginMs += perfMs(tb, PerfClock::now());
	if (!NT_SUCCESS(status))
	{
		xsdk_log_write("x360 render: xsdk_present_begin failed: 0x%08X", (unsigned)status);
		return false;
	}
	xsdk_gpu_set_target(kWidth, kHeight);
	xsdk_gpu_set_depth_clear(static_cast<float>(s_clearDepth), 0);
	s_ringUsed = 0;
	s_ringOverflowLogged = false;
	s_drawsThisFrame = 0;
	s_frameOpen = true;
	applyViewport();
	return true;
}

// ---- vertex building ----
struct Expanded
{
	std::uint32_t primitive; // XSDK_PRIMITIVE_*
	std::vector<std::uint32_t> order; // source vertex index per output vertex
};

bool buildOrder(RenderPrimitive primitive, int count, Expanded& out)
{
	out.order.clear();
	switch (primitive)
	{
	case RenderPrimitive::Points: out.primitive = XSDK_PRIMITIVE_POINT_LIST; break;
	case RenderPrimitive::Lines: out.primitive = XSDK_PRIMITIVE_LINE_LIST; break;
	case RenderPrimitive::LineStrip: out.primitive = XSDK_PRIMITIVE_LINE_STRIP; break;
	case RenderPrimitive::LineLoop: out.primitive = XSDK_PRIMITIVE_LINE_STRIP; break;
	case RenderPrimitive::Triangles: out.primitive = XSDK_PRIMITIVE_TRIANGLE_LIST; break;
	case RenderPrimitive::TriangleStrip: out.primitive = XSDK_PRIMITIVE_TRIANGLE_STRIP; break;
	case RenderPrimitive::TriangleFan: out.primitive = XSDK_PRIMITIVE_TRIANGLE_FAN; break;
	case RenderPrimitive::Quads: out.primitive = XSDK_PRIMITIVE_TRIANGLE_LIST; break;
	default: return false;
	}
	if (primitive == RenderPrimitive::Quads)
	{
		const int quads = count / 4;
		out.order.reserve(static_cast<std::size_t>(quads) * 6u);
		for (int q = 0; q < quads; ++q)
		{
			const std::uint32_t b = static_cast<std::uint32_t>(q * 4);
			const std::uint32_t idx[6] = { b, b + 1, b + 2, b, b + 2, b + 3 };
			out.order.insert(out.order.end(), idx, idx + 6);
		}
		return !out.order.empty();
	}
	out.order.reserve(static_cast<std::size_t>(count) + 1u);
	for (int i = 0; i < count; ++i)
		out.order.push_back(static_cast<std::uint32_t>(i));
	if (primitive == RenderPrimitive::LineLoop && count > 1)
		out.order.push_back(0);
	return !out.order.empty();
}

std::uint32_t packColorBE(const float c[4])
{
	auto q = [](float v) -> std::uint32_t {
		const float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
		return static_cast<std::uint32_t>(clamped * 255.0f + 0.5f);
	};
	return q(c[0]) << 24 | q(c[1]) << 16 | q(c[2]) << 8 | q(c[3]); // 0xRRGGBBAA
}

// Copies the expanded vertices into the frame ring; returns the GPU address or 0.
std::uint32_t stageVertices(const RenderInterleavedMesh& mesh, const GpuState& state, const Expanded& ex,
                            std::uint32_t& bytesOut)
{
	const std::uint32_t outCount = static_cast<std::uint32_t>(ex.order.size());
	const std::uint32_t bytes = outCount * kStrideBytes;
	if (s_ringUsed + bytes > kRingBytes)
	{
		if (!s_ringOverflowLogged)
		{
			xsdk_log_write("x360 render: vertex ring full, dropping draws until the next frame");
			s_ringOverflowLogged = true;
		}
		return 0;
	}
	volatile std::uint32_t* base = s_ring[s_ringIndex] + s_ringUsed / 4u;
	const std::uint32_t* src = static_cast<const std::uint32_t*>(mesh.data) + static_cast<std::size_t>(mesh.first) * 8u;
	const std::uint32_t fillColor = packColorBE(state.currentColor);
	for (std::uint32_t i = 0; i < outCount; ++i)
	{
		const std::uint32_t* v = src + static_cast<std::size_t>(ex.order[i]) * 8u;
		volatile std::uint32_t* d = base + static_cast<std::size_t>(i) * 8u;
		d[0] = v[0];
		d[1] = v[1];
		d[2] = v[2];
		d[3] = mesh.hasTexture ? v[3] : 0u;
		d[4] = mesh.hasTexture ? v[4] : 0u;
		d[5] = mesh.hasColor ? v[5] : fillColor;
		d[6] = 0u;
		d[7] = mesh.hasBrightness ? v[7] : 0u;
	}
	const std::uint32_t address = xsdk_gpu_address(s_ring[s_ringIndex]) + s_ringUsed;
	xsdk_gpu_invalidate(address, bytes);
	s_ringUsed += (bytes + 31u) & ~31u;
	bytesOut = bytes;
	return address;
}

void fillUniforms(const GpuState& state, bool meshHasBrightness, Uniforms& out, bool identity)
{
	VertexUniforms& v = out.vertex;
	PixelUniforms& p = out.pixel;
	if (identity)
	{
		const float id[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
		std::memcpy(v.mvp, id, sizeof id);
		v.mvz[0] = 0; v.mvz[1] = 0; v.mvz[2] = 1; v.mvz[3] = 0;
	}
	else
	{
		const float* proj = matrix::projectionTop();
		const float* mv = matrix::modelViewTop();
		float clip[16];
		multiply(proj, mv, clip);
		// GL clip z is -w..w, Xenos 0..w: z' = (z + w) / 2, row-wise on the product.
		for (int col = 0; col < 4; ++col)
			clip[col * 4 + 2] = 0.5f * (clip[col * 4 + 2] + clip[col * 4 + 3]);
		std::memcpy(v.mvp, clip, sizeof clip);
		v.mvz[0] = mv[2];
		v.mvz[1] = mv[6];
		v.mvz[2] = mv[10];
		v.mvz[3] = mv[14];
	}
	v.uv[0] = 1.0f;
	v.uv[1] = 1.0f;
	v.uv[2] = s_lightmapCoord[0];
	v.uv[3] = s_lightmapCoord[1];
	v.flags[0] = meshHasBrightness ? 1.0f : 0.0f;
	v.flags[1] = v.flags[2] = v.flags[3] = 0.0f;

	// fogColor is packed 0xRRGGBBAA by RenderAPI_X360.cpp.
	p.fogColor[0] = ((state.fogColor >> 24) & 0xFF) / 255.0f;
	p.fogColor[1] = ((state.fogColor >> 16) & 0xFF) / 255.0f;
	p.fogColor[2] = ((state.fogColor >> 8) & 0xFF) / 255.0f;
	p.fogColor[3] = (state.fogColor & 0xFF) / 255.0f;
	float mode = 0.0f;
	if (state.fogEnabled)
		mode = state.fogMode == RenderFogMode::Linear ? 1.0f : (state.fogMode == RenderFogMode::Exp ? 2.0f : 3.0f);
	p.fog[0] = state.fogStart;
	p.fog[1] = state.fogEnd;
	p.fog[2] = state.fogDensity;
	p.fog[3] = mode;
	p.alpha[0] = state.alphaTest ? static_cast<float>(alphaFuncCode(state.alphaFunc)) : 0.0f;
	p.alpha[1] = state.alphaRef;
	p.alpha[2] = state.texture2d ? 1.0f : 0.0f;
	p.alpha[3] = s_lightmapActive ? 1.0f : 0.0f;
}

void bindTextures(const GpuState& state, float* uvScale)
{
	const XsdkTexture* tex = nullptr;
	const XsdkSamplerState* sampler = nullptr;
	float uv[2];
	texture::resolve(state.texture2d ? state.boundTexture : 0, tex, sampler, uv);
	uvScale[0] = uv[0];
	uvScale[1] = uv[1];
	if (tex != nullptr)
		xsdk_gpu_set_texture(UBER_FRAG_SAMPLER_0_1, tex, sampler);
	texture::resolve(s_lightmapActive ? s_lightmapTexture : 0, tex, sampler, uv);
	if (tex != nullptr)
		xsdk_gpu_set_texture(UBER_FRAG_SAMPLER_0_2, tex, sampler);
}

bool submitImpl(const RenderInterleavedMesh& mesh, const GpuState& state, bool identity, bool noColor);
bool submit(const RenderInterleavedMesh& mesh, const GpuState& state, bool identity, bool noColor)
{
	const PerfClock::time_point t0 = PerfClock::now();
	const bool r = submitImpl(mesh, state, identity, noColor);
	s_perfSubmitMs += perfMs(t0, PerfClock::now());
	++s_perfDraws;
	s_perfVerts += static_cast<std::uint64_t>(mesh.count > 0 ? mesh.count : 0);
	return r;
}

bool submitImpl(const RenderInterleavedMesh& mesh, const GpuState& state, bool identity, bool noColor)
{
	if (mesh.data == nullptr || mesh.count <= 0 || mesh.positionShort || mesh.stride != static_cast<int>(kStrideBytes))
		return false;
	if (!beginFrame())
		return true; // nothing to draw into; not a layout problem
	Expanded ex;
	if (!buildOrder(mesh.primitive, mesh.count, ex))
		return true;
	std::uint32_t bytes = 0;
	const std::uint32_t address = stageVertices(mesh, state, ex, bytes);
	if (address == 0)
		return true;

	Uniforms uniforms;
	fillUniforms(state, mesh.hasBrightness, uniforms, identity);
	applyPipeline(state, noColor);
	xsdk_gpu_set_shaders(&s_vertex, &s_pixel);
	xsdk_built_shader_set_literals(&uber_vert);
	xsdk_built_shader_set_literals(&uber_frag);
	{
		float uvScale[2];
		bindTextures(state, uvScale);
		uniforms.vertex.uv[0] = uvScale[0];
		uniforms.vertex.uv[1] = uvScale[1];
	}
	applyUniforms(uniforms);
	xsdk_gpu_set_vertices(0, address, bytes);
	xsdk_gpu_draw(ex.primitive, static_cast<std::uint32_t>(ex.order.size()));
	texture::noteGpuBusy();
	++s_drawsThisFrame;
	// Diagnostics: the first draws of frames 40 and 41 (a menu is up by then) and a per-frame count.
	if ((s_frameNumber == 40 || s_frameNumber == 600 || s_frameNumber == 601) && s_drawsThisFrame <= 80)
		xsdk_log_write("x360 draw f%u #%u prim=%d verts=%u tex=%d(%d) lm=%d blend=%d(%d,%d) atest=%d(%d,%.2f) depth=%d/%d fog=%d brightness=%d exists=%d",
		               (unsigned)s_frameNumber, (unsigned)s_drawsThisFrame, (int)ex.primitive,
		               (unsigned)ex.order.size(), state.boundTexture, state.texture2d ? 1 : 0,
		               s_lightmapActive ? 1 : 0, state.blend ? 1 : 0, (int)state.blendSrc, (int)state.blendDst,
		               state.alphaTest ? 1 : 0, (int)state.alphaFunc, (double)state.alphaRef,
		               state.depthTest ? 1 : 0, state.depthWrite ? 1 : 0, state.fogEnabled ? 1 : 0,
		               mesh.hasBrightness ? 1 : 0, texture::exists(state.boundTexture) ? 1 : 0);
	return true;
}

// A full-screen quad in clip space, used for mid-frame clears.
void drawClearQuad(bool color, bool depth, const float rgba[4])
{
	std::uint32_t quad[4 * 8] = {};
	const float xs[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
	const float ys[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
	const std::uint32_t colorWord = packColorBE(rgba);
	for (int i = 0; i < 4; ++i)
	{
		float p[3] = { xs[i], ys[i], 1.0f };
		std::memcpy(&quad[i * 8], p, sizeof p);
		quad[i * 8 + 5] = colorWord;
	}
	RenderInterleavedMesh mesh;
	mesh.data = quad;
	mesh.stride = 32;
	mesh.count = 4;
	mesh.primitive = RenderPrimitive::Quads;
	mesh.hasColor = true;
	GpuState state;
	state.depthTest = true;
	state.depthWrite = depth;
	state.depthFunc = RenderCompare::Always;
	state.colorWriteR = state.colorWriteG = state.colorWriteB = state.colorWriteA = color;
	state.texture2d = false;
	submit(mesh, state, true, !color);
}
} // namespace

bool init()
{
	if (s_ready)
		return true;
	NTSTATUS status = xsdk_gpu_open();
	if (!NT_SUCCESS(status))
	{
		xsdk_log_write("x360 render: xsdk_gpu_open failed: 0x%08X", (unsigned)status);
		return false;
	}
	status = xsdk_shader_load(&s_vertex, uber_vert.container, uber_vert.container_bytes);
	if (NT_SUCCESS(status))
		status = xsdk_shader_load(&s_pixel, uber_frag.container, uber_frag.container_bytes);
	if (NT_SUCCESS(status))
	{
		static const std::uint32_t strides[] = { kStrideBytes };
		status = xsdk_shader_set_vertex_layout(&s_vertex, kLayout, sizeof kLayout / sizeof kLayout[0], strides);
	}
	if (!NT_SUCCESS(status))
	{
		xsdk_log_write("x360 render: loading the shaders failed: 0x%08X", (unsigned)status);
		return false;
	}
	for (int i = 0; i < kBuffers; ++i)
	{
		s_ring[i] = xsdk_gpu_alloc(kRingBytes);
		if (s_ring[i] == nullptr)
		{
			xsdk_log_write("x360 render: xsdk_gpu_alloc(%u) failed for ring %d", (unsigned)kRingBytes, i);
			return false;
		}
	}
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	// Swap interval 0 = present without waiting for vblank (frame rate above 60 Hz, may tear).
	// If the SDK refuses it, fall back to interval 1 (locked to the display).
	status = xsdk_present_open(XSDK_DISPLAY_720P, kBuffers, 0, &width, &height);
	if (!NT_SUCCESS(status))
	{
		xsdk_log_write("x360 render: swap interval 0 refused (0x%08X), using 1", (unsigned)status);
		status = xsdk_present_open(XSDK_DISPLAY_720P, kBuffers, 1, &width, &height);
	}
	if (!NT_SUCCESS(status))
	{
		xsdk_log_write("x360 render: xsdk_present_open failed: 0x%08X", (unsigned)status);
		return false;
	}
	xsdk_log_write("x360 render: display %ux%u, ring %u MB x%d", (unsigned)width, (unsigned)height,
	               (unsigned)(kRingBytes >> 20), kBuffers);
	s_ready = true;
	return true;
}

void fini()
{
	if (!s_ready)
		return;
	xsdk_gpu_wait(xsdk_gpu_fence(), kFenceTimeoutMs);
	texture::resetAll();
	xsdk_present_close();
	for (int i = 0; i < kBuffers; ++i)
		xsdk_gpu_free(s_ring[i]);
	xsdk_shader_free(&s_pixel);
	xsdk_shader_free(&s_vertex);
	xsdk_gpu_close();
	s_ready = false;
}

bool present()
{
	if (!s_ready)
		return false;
	if (!beginFrame())
		return false;
	const PerfClock::time_point tp = PerfClock::now();
	xsdk_gpu_resolve(s_frameAddress, kWidth, kHeight, s_pendingClearArgb);
	s_ringFence[s_ringIndex] = xsdk_gpu_fence();
	s_ringFenceValid[s_ringIndex] = true;
	xsdk_present_end();
	s_perfPresentMs += perfMs(tp, PerfClock::now());
	++s_perfFrames;
	if (s_perfFrames >= 120 && s_frameNumber > 300 && s_perfLogs < 25)
	{
		const PerfClock::time_point now = PerfClock::now();
		const double total = perfMs(s_perfWindowStart, now);
		const double n = static_cast<double>(s_perfFrames);
		xsdk_log_write("x360 perf: %.1f fps | per frame ms: total %.1f submit %.1f fenceWait %.1f presentBegin %.1f presentEnd %.1f | draws %.0f verts %.0f",
		               n * 1000.0 / total, total / n, s_perfSubmitMs / n, s_perfFenceMs / n, s_perfBeginMs / n,
		               s_perfPresentMs / n, static_cast<double>(s_perfDraws) / n, static_cast<double>(s_perfVerts) / n);
		++s_perfLogs;
		s_perfFrames = 0;
		s_perfFenceMs = s_perfBeginMs = s_perfSubmitMs = s_perfPresentMs = 0;
		s_perfDraws = s_perfVerts = 0;
		s_perfWindowStart = now;
	}
	texture::noteGpuBusy();
	s_ringIndex = (s_ringIndex + 1) % kBuffers;
	s_lastDraws = s_drawsThisFrame;
	s_frameOpen = false;
	++s_frameNumber;
	if (s_frameNumber == 1 || s_frameNumber == 40 || s_frameNumber % 600 == 0)
		xsdk_log_write("x360 render: frame %u presented, %u draws in the last", (unsigned)s_frameNumber,
		               (unsigned)s_lastDraws);
	return true;
}

void submitFrame() {}

void setClearColor(float r, float g, float b, float a)
{
	s_clearColor[0] = r;
	s_clearColor[1] = g;
	s_clearColor[2] = b;
	s_clearColor[3] = a;
}

void setClearDepth(double depth) { s_clearDepth = depth; }

void clear(unsigned mask)
{
	const bool wantColor = (mask & RenderClearMask::Color) != 0;
	const bool wantDepth = (mask & RenderClearMask::Depth) != 0;
	if (!wantColor && !wantDepth)
		return;
	// Nothing drawn yet this frame: eDRAM already holds what the last resolve
	// cleared it to, so only the colour the NEXT resolve clears to needs to move.
	if (s_frameOpen && s_drawsThisFrame > 0)
	{
		drawClearQuad(wantColor, wantDepth, s_clearColor);
		return;
	}
	if (wantColor)
	{
		const std::uint32_t argb = packArgb(s_clearColor);
		if (argb != s_pendingClearArgb)
		{
			// eDRAM holds the old colour for this frame: repaint it, then future
			// frames clear to the new colour at resolve time.
			s_pendingClearArgb = argb;
			if (beginFrame())
				drawClearQuad(true, false, s_clearColor);
		}
	}
}

void setViewport(int x, int y, int width, int height)
{
	s_viewport[0] = x;
	s_viewport[1] = y;
	s_viewport[2] = width;
	s_viewport[3] = height;
	if (s_frameOpen)
		applyViewport();
}

void getViewport(int* values)
{
	for (int i = 0; i < 4; ++i)
		values[i] = s_viewport[i];
}

bool draw(const RenderInterleavedMesh& mesh, const GpuState& state)
{
	return submit(mesh, state, false, false);
}

bool drawLinear(const RenderInterleavedMesh& mesh, const GpuState& state)
{
	return submit(mesh, state, false, false);
}

void* allocLinear(std::size_t bytes) { return std::malloc(bytes); }
void freeLinear(void* p) { std::free(p); }

void setLightmapTexture(int textureId) { s_lightmapTexture = textureId; }
void setLightmapActive(bool enabled) { s_lightmapActive = enabled; }
void setLightmapCoord(float u, float v)
{
	s_lightmapCoord[0] = u;
	s_lightmapCoord[1] = v;
}

} // namespace xr
