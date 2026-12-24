#pragma once

// X360Render.h -- Xenos primitives behind the Xbox 360 RenderAPI surface.
//
// RenderAPI_X360.cpp owns the GL-shaped state the shared game code drives and
// pushes it here at draw time (same split as the 3DS backend). This layer owns
// the GPU: xsdk_gpu_open + the present chain, one fixed-function-emulating
// shader pair, a per-frame vertex ring in write-combined GPU memory, and the
// resolve+present at the end of the frame.

#include "platform/RenderAPI.h"

namespace xr
{

struct GpuState
{
	bool blend = false;
	RenderBlendFactor blendSrc = RenderBlendFactor::One;
	RenderBlendFactor blendDst = RenderBlendFactor::Zero;

	bool depthTest = false;
	bool depthWrite = true;
	RenderCompare depthFunc = RenderCompare::Less;

	bool alphaTest = false;
	RenderCompare alphaFunc = RenderCompare::Always;
	float alphaRef = 0.0f;

	bool cullFace = false;
	RenderFace cullFaceMode = RenderFace::Back;

	bool texture2d = false;
	int boundTexture = 0;

	bool colorWriteR = true;
	bool colorWriteG = true;
	bool colorWriteB = true;
	bool colorWriteA = true;

	// GL fog state (glFogi/glFogf/glFogColor + the GL_FOG capability). The
	// PICA200 has a fixed per-pixel fog unit -- a depth-indexed LUT plus a
	// fog colour, see the fog block in DsRender.cpp -- so the GL-shaped
	// values carry through untouched and the LUT is built from them at draw
	// time. projectionNear/projectionFar are recorded from the last
	// renderFrustum because the LUT converts the hardware's post-projection
	// depth back into eye distance through them (FogLut_CalcZ's inversion);
	// every fogged draw runs under the frustum projection that produced its
	// depths, so the pair is always the right one.
	bool fogEnabled = false;
	RenderFogMode fogMode = RenderFogMode::Linear;
	float fogStart = 0.0f;
	float fogEnd = 8.0f;
	float fogDensity = 1.0f;
	unsigned int fogColor = 0xFFFFFFFFu;
	float projectionNear = 0.05f;
	float projectionFar = 128.0f;

	// GL's current-colour register (glColor4f/glColor3f): the colour taken by
	// every vertex that arrives without one baked into the mesh -- the sky
	// dome, the horizon band, the sun/moon quads, GUI overlays. renderColor4f
	// stores it here and ds::draw writes it into the staged colour words of a
	// hasColor == false mesh, which is exactly the semantic the PS2/Wii
	// backends implement (ps2_render_color4f, WiiNativeState's current_color)
	// and GL spells with the fixed-function current colour.
	float currentColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
};

// Opens the GPU, shaders, vertex ring and the 720p present chain. False on any
// failure (the reason is in the xsdk log).
bool init();
void fini();

// Ends the frame: resolves eDRAM into the front buffer and presents it.
// Called from lwjgl::Display::swapBuffers().
bool present();
// Optional early notice that nothing more will be drawn this frame.
void submitFrame();

void setClearColor(float r, float g, float b, float a);
void setClearDepth(double depth);
void clear(unsigned mask);

void setViewport(int x, int y, int width, int height);
void getViewport(int* values);

// Immediate draw of one interleaved mesh (the fixed 32-byte Minecraft vertex)
// with the given state. False when the layout is not representable.
bool draw(const RenderInterleavedMesh& mesh, const GpuState& state);
// Same, for meshes whose bytes the caller keeps resident (display lists).
bool drawLinear(const RenderInterleavedMesh& mesh, const GpuState& state);
void* allocLinear(std::size_t bytes);
void freeLinear(void* p);

// The dynamic lightmap on texture unit 1 and the model-wide lightmap coord.
void setLightmapTexture(int textureId);
void setLightmapActive(bool enabled);
void setLightmapCoord(float u, float v);

} // namespace xr
