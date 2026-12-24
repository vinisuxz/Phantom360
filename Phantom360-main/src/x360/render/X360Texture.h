#pragma once

// X360Texture.h -- texture storage for the Xenos backend.
//
// Textures live in GPU memory as tiled R8G8B8A8 (XsdkTexture). A CPU-side RGBA
// shadow is kept so sub-rectangle uploads (animated water/lava/fire strips) can
// be merged and re-sent as whole rows, which is what xsdk_texture_upload_rows
// takes. Level 0 only: the backend reports no mipmap support.

#include "xsdk/texture.h"

namespace xr
{
namespace texture
{

void resetAll();
bool allocate(int id, int width, int height);
void destroy(int id);
bool exists(int id);
void setParameters(int id, bool blur, bool clamp);
void upload(int id, int x, int y, int width, int height, const void* rgba);

// Resolves an id to its GPU texture + sampler (a shared 8x8 white fallback for
// an id without storage, so an unbound name modulates as plain vertex colour).
// uvScale is the logical/GPU size ratio; always 1 here (no padding to pow2).
void resolve(int id, const XsdkTexture*& texture, const XsdkSamplerState*& sampler, float (&uvScale)[2]);

// Called once the GPU may be reading textures (a draw was queued) / is idle.
// Uploads wait for the GPU only when it may still be reading.
void noteGpuBusy();
void noteGpuIdle();

} // namespace texture
} // namespace xr
