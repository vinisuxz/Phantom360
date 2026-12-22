// X360Texture.cpp -- see X360Texture.h.
#include "x360/render/X360Texture.h"

#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "xsdk/gpu.h"
#include "xsdk/texture.h"

namespace xr
{
namespace texture
{
namespace
{
struct Record
{
	XsdkTexture texture;
	XsdkSamplerState sampler;
	int width = 0;
	int height = 0;
	bool blur = false;
	bool clamp = false;
	int dirtyFirst = 0;  // rows not yet pushed to the GPU (lazy: coalesces the animated-tile uploads)
	int dirtyEnd = 0;    // exclusive; dirtyFirst >= dirtyEnd means clean
	std::vector<std::uint8_t> shadow; // width*height*4, RGBA bytes
};

std::unordered_map<int, Record> s_records;
Record s_white;
bool s_whiteReady = false;
bool s_gpuBusy = false;

void buildSampler(Record& record)
{
	XsdkSampler sampler = {};
	sampler.mag_filter = record.blur ? XSDK_FILTER_LINEAR : XSDK_FILTER_POINT;
	sampler.min_filter = record.blur ? XSDK_FILTER_LINEAR : XSDK_FILTER_POINT;
	sampler.mip_filter = XSDK_FILTER_POINT;
	sampler.address_u = record.clamp ? XSDK_ADDRESS_CLAMP : XSDK_ADDRESS_WRAP;
	sampler.address_v = record.clamp ? XSDK_ADDRESS_CLAMP : XSDK_ADDRESS_WRAP;
	sampler.address_w = XSDK_ADDRESS_CLAMP;
	sampler.lod_bias = 0.0f;
	sampler.max_anisotropy = 0;
	sampler.min_level = 0;
	sampler.level_count = 1;
	sampler.border = XSDK_BORDER_BLACK;
	xsdk_texture_sampler_state(&record.sampler, &sampler);
}

void waitIfBusy()
{
	if (!s_gpuBusy)
		return;
	xsdk_gpu_wait(xsdk_gpu_fence(), 1000);
	s_gpuBusy = false;
}

void pushRows(Record& record, int firstRow, int rowCount)
{
	if (rowCount <= 0)
		return;
	const std::uint8_t* data = record.shadow.data() + static_cast<std::size_t>(firstRow) * record.width * 4u;
	xsdk_texture_upload_rows(&record.texture, 0, static_cast<std::uint32_t>(firstRow),
	                         static_cast<std::uint32_t>(rowCount), data,
	                         static_cast<std::uint32_t>(record.width) * 4u);
	xsdk_gpu_invalidate(record.texture.address, record.texture.size_bytes);
}

bool create(Record& record, int width, int height)
{
	if (width <= 0 || height <= 0 || width > XSDK_TEXTURE_MAX_SIZE || height > XSDK_TEXTURE_MAX_SIZE)
		return false;
	if (!NT_SUCCESS(xsdk_texture_create(&record.texture, XSDK_FORMAT_R8G8B8A8,
	                                    static_cast<std::uint32_t>(width),
	                                    static_cast<std::uint32_t>(height), 1, true)))
		return false;
	record.width = width;
	record.height = height;
	record.shadow.assign(static_cast<std::size_t>(width) * height * 4u, 0u);
	buildSampler(record);
	return true;
}

void ensureWhite()
{
	if (s_whiteReady)
		return;
	if (!create(s_white, 8, 8))
		return;
	std::memset(s_white.shadow.data(), 0xFF, s_white.shadow.size());
	pushRows(s_white, 0, 8);
	s_whiteReady = true;
}
} // namespace

void resetAll()
{
	waitIfBusy();
	for (auto& entry : s_records)
		xsdk_texture_free(&entry.second.texture);
	s_records.clear();
}

bool allocate(int id, int width, int height)
{
	destroy(id);
	Record& record = s_records[id];
	if (!create(record, width, height))
	{
		s_records.erase(id);
		return false;
	}
	return true;
}

void destroy(int id)
{
	const auto it = s_records.find(id);
	if (it == s_records.end())
		return;
	waitIfBusy();
	xsdk_texture_free(&it->second.texture);
	s_records.erase(it);
}

bool exists(int id) { return s_records.find(id) != s_records.end(); }

void setParameters(int id, bool blur, bool clamp)
{
	const auto it = s_records.find(id);
	if (it == s_records.end())
		return;
	it->second.blur = blur;
	it->second.clamp = clamp;
	buildSampler(it->second);
}

void upload(int id, int x, int y, int width, int height, const void* rgba)
{
	const auto it = s_records.find(id);
	if (it == s_records.end() || rgba == nullptr)
		return;
	Record& record = it->second;
	if (x < 0 || y < 0 || width <= 0 || height <= 0 || x + width > record.width || y + height > record.height)
		return;
	const std::uint8_t* src = static_cast<const std::uint8_t*>(rgba);
	for (int row = 0; row < height; ++row)
	{
		std::memcpy(record.shadow.data() + (static_cast<std::size_t>(y + row) * record.width + x) * 4u,
		            src + static_cast<std::size_t>(row) * width * 4u, static_cast<std::size_t>(width) * 4u);
	}
	// Defer the transfer to the first draw that samples the texture.
	if (record.dirtyFirst >= record.dirtyEnd)
	{
		record.dirtyFirst = y;
		record.dirtyEnd = y + height;
	}
	else
	{
		if (y < record.dirtyFirst) record.dirtyFirst = y;
		if (y + height > record.dirtyEnd) record.dirtyEnd = y + height;
	}
}

void resolve(int id, const XsdkTexture*& texture, const XsdkSamplerState*& sampler, float (&uvScale)[2])
{
	uvScale[0] = 1.0f;
	uvScale[1] = 1.0f;
	const auto it = s_records.find(id);
	if (it != s_records.end())
	{
		Record& record = it->second;
		if (record.dirtyFirst < record.dirtyEnd)
		{
			pushRows(record, record.dirtyFirst, record.dirtyEnd - record.dirtyFirst);
			record.dirtyFirst = record.dirtyEnd = 0;
		}
		texture = &record.texture;
		sampler = &record.sampler;
		return;
	}
	ensureWhite();
	texture = &s_white.texture;
	sampler = &s_white.sampler;
}

void noteGpuBusy() { s_gpuBusy = true; }
void noteGpuIdle() { s_gpuBusy = false; }

} // namespace texture
} // namespace xr
