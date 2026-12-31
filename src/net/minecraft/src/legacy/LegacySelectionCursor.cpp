#include "LegacySelectionCursor.h"

#include <algorithm>

#include "LegacyUiTexture.h"
#include "net/minecraft/src/Minecraft.h"
#include "net/minecraft/src/RenderEngine.h"
#include "net/minecraft/src/Tessellator.h"
#include "platform/PlatformConfig.h"
#include "platform/PlatformTuning.h"
#include "platform/RenderAPI.h"

namespace
{
LegacyUiTexture g_selectionCursor("/cursor.png");

static void emitQuad(Tessellator *tess, int_t x1, int_t y1, int_t x2, int_t y2, float_t zLevel)
{
    tess->addVertex(x1, y2, zLevel);
    tess->addVertex(x2, y2, zLevel);
    tess->addVertex(x2, y1, zLevel);
    tess->addVertex(x1, y1, zLevel);
}

// [Cursor Enhancement / Issue #3 Fix]:
// Procedural fallback that replicates the classic Minecraft: Legacy Console Edition (Xbox 360 / PS3 / Wii U)
// four-arm crosshair cursor with a central ring and hollow center.
//
// Why this exists:
// Previously, GuiScreen and cursor routines directly bound /cursor.png without validating if the
// asset was present or loaded. When cursor.png was absent, RenderEngine fell back to the 16x16
// checkerboard error texture (missingTextureImage), resulting in an unsightly corrupted box.
// This procedural renderer uses Tessellator quads to draw the authentic cursor vectorially so
// the game NEVER falls back to a checkerboard error pattern, even if the PNG texture is missing.
static void drawLegacyProceduralCursor(int_t centerX, int_t centerY, int_t size, float_t zLevel)
{
    const int_t r = std::max<int_t>(6, size / 2);
    const int_t cx = centerX;
    const int_t cy = centerY;

    renderDisable(RenderCapability::DepthTest);
    renderEnable(RenderCapability::Blend);
    renderBlendFunc(RenderBlendFactor::SrcAlpha, RenderBlendFactor::OneMinusSrcAlpha);
    renderDisable(RenderCapability::Texture2D);

    Tessellator *tess = &Tessellator::instance;

    // 1. Black outer cross and ring outline
    renderColor4f(0.0f, 0.0f, 0.0f, 1.0f);
    tess->startDrawingQuads();
    tess->setColorRGBA_F(0.0f, 0.0f, 0.0f, 1.0f);
    emitQuad(tess, cx - 2, cy - r, cx + 2, cy + r, zLevel);
    emitQuad(tess, cx - r, cy - 2, cx + r, cy + 2, zLevel);
    emitQuad(tess, cx - 4, cy - 4, cx + 4, cy + 4, zLevel);
    tess->draw();

    // 2. White cross arms and surrounding ring
    renderColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    tess->startDrawingQuads();
    tess->setColorRGBA_F(1.0f, 1.0f, 1.0f, 1.0f);
    emitQuad(tess, cx - 1, cy - r + 1, cx + 1, cy - 3, zLevel);
    emitQuad(tess, cx - 1, cy + 3, cx + 1, cy + r - 1, zLevel);
    emitQuad(tess, cx - r + 1, cy - 1, cx - 3, cy + 1, zLevel);
    emitQuad(tess, cx + 3, cy - 1, cx + r - 1, cy + 1, zLevel);

    emitQuad(tess, cx - 3, cy - 3, cx + 3, cy - 2, zLevel);
    emitQuad(tess, cx - 3, cy + 2, cx + 3, cy + 3, zLevel);
    emitQuad(tess, cx - 3, cy - 2, cx - 2, cy + 2, zLevel);
    emitQuad(tess, cx + 2, cy - 2, cx + 3, cy + 2, zLevel);
    tess->draw();

    // 3. Inner black square surrounding transparent center hole
    renderColor4f(0.0f, 0.0f, 0.0f, 1.0f);
    tess->startDrawingQuads();
    tess->setColorRGBA_F(0.0f, 0.0f, 0.0f, 1.0f);
    emitQuad(tess, cx - 2, cy - 2, cx + 2, cy - 1, zLevel);
    emitQuad(tess, cx - 2, cy + 1, cx + 2, cy + 2, zLevel);
    emitQuad(tess, cx - 2, cy - 1, cx - 1, cy + 1, zLevel);
    emitQuad(tess, cx + 1, cy - 1, cx + 2, cy + 1, zLevel);
    tess->draw();

    renderEnable(RenderCapability::Texture2D);
    renderDisable(RenderCapability::Blend);
    renderColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}
}

// Draws the selection cursor centered at (centerX, centerY).
// First attempts to render the authentic textured cursor (/cursor.png) if valid and loaded.
// If the texture cannot be loaded or resolved, seamlessly falls back to the procedural reticle.

// Pointer cursor taken from the user's 32x32 "X" image: each entry is one horizontal
// run of opaque pixels {row, firstColumn, endColumn(exclusive), 0=black/1=white}.
// The X sits inside columns 8..24 / rows 9..24 of the original bitmap.
struct PointerRun { unsigned char y, x0, x1, white; };
static const PointerRun kPointerRuns[] = {
    {9,9,12,1},
    {9,19,22,1},
    {10,8,9,1},
    {10,9,12,0},
    {10,12,13,1},
    {10,18,19,1},
    {10,19,22,0},
    {10,22,23,1},
    {11,8,9,1},
    {11,9,13,0},
    {11,13,14,1},
    {11,17,18,1},
    {11,18,22,0},
    {11,22,23,1},
    {12,8,9,1},
    {12,9,14,0},
    {12,14,15,1},
    {12,16,17,1},
    {12,17,22,0},
    {12,22,23,1},
    {13,9,10,1},
    {13,10,15,0},
    {13,15,16,1},
    {13,16,21,0},
    {13,21,22,1},
    {14,10,11,1},
    {14,11,20,0},
    {14,20,21,1},
    {15,11,12,1},
    {15,12,19,0},
    {15,19,20,1},
    {16,12,13,1},
    {16,13,18,0},
    {16,18,19,1},
    {17,11,12,1},
    {17,12,19,0},
    {17,19,20,1},
    {18,10,11,1},
    {18,11,20,0},
    {18,20,21,1},
    {19,9,10,1},
    {19,10,15,0},
    {19,15,16,1},
    {19,16,21,0},
    {19,21,22,1},
    {20,8,9,1},
    {20,9,14,0},
    {20,14,15,1},
    {20,16,17,1},
    {20,17,22,0},
    {20,22,23,1},
    {21,8,9,1},
    {21,9,13,0},
    {21,13,14,1},
    {21,17,18,1},
    {21,18,22,0},
    {21,22,23,1},
    {22,8,9,1},
    {22,9,12,0},
    {22,12,13,1},
    {22,18,19,1},
    {22,19,22,0},
    {22,22,23,1},
    {23,9,12,1},
    {23,19,22,1}
};
static const float kPointerHotX = 16.0f;
static const float kPointerHotY = 16.5f;

// Draws the pointer with its hotspot at (hotX, hotY) in GUI units. `pixel` is the
// size of one bitmap pixel in GUI units (scaledWidth / displayWidth = 1:1 on screen).
void legacyDrawPointerCursor(float_t hotX, float_t hotY, float_t pixel, float_t zLevel)
{
    renderDisable(RenderCapability::DepthTest);
    renderEnable(RenderCapability::Blend);
    renderBlendFunc(RenderBlendFactor::SrcAlpha, RenderBlendFactor::OneMinusSrcAlpha);
    renderDisable(RenderCapability::Texture2D);

    Tessellator *tess = &Tessellator::instance;
    tess->startDrawingQuads();
    for (const PointerRun &r : kPointerRuns)
    {
        const float_t x1 = hotX + (static_cast<float_t>(r.x0) - kPointerHotX) * pixel;
        const float_t x2 = hotX + (static_cast<float_t>(r.x1) - kPointerHotX) * pixel;
        const float_t y1 = hotY + (static_cast<float_t>(r.y) - kPointerHotY) * pixel;
        const float_t y2 = y1 + pixel;
        const float_t c = r.white ? 1.0f : 0.0f;
        tess->setColorRGBA_F(c, c, c, 1.0f);
        tess->addVertex(x1, y2, zLevel);
        tess->addVertex(x2, y2, zLevel);
        tess->addVertex(x2, y1, zLevel);
        tess->addVertex(x1, y1, zLevel);
    }
    tess->draw();

    renderEnable(RenderCapability::Texture2D);
    renderDisable(RenderCapability::Blend);
    renderColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

void legacyDrawSelectionCursorCentered(Minecraft *mc, int_t centerX, int_t centerY,
    int_t size, float_t zLevel)
{
    if (mc == nullptr || mc->renderEngine == nullptr || size <= 0)
        return;

#if PLATFORM_CURSOR_TEXTURE
    // Resolve texture ID safely; LegacyUiTexture will return -1 if not loaded or failed
    const int_t texture = g_selectionCursor.resolve(mc->renderEngine);
    if (texture >= 0)
    {
        legacyDrawUiTexture(texture, centerX - size / 2, centerY - size / 2,
            size, size, zLevel + 1.0f);
        return;
    }
#endif

    // Procedural fallback when texture is unavailable
    drawLegacyProceduralCursor(centerX, centerY, size, zLevel + 1.0f);
}

void legacyDrawSelectionCursor(Minecraft *mc, int_t controlX, int_t controlY,
    int_t controlHeight, float_t zLevel)
{
    const int_t size = std::max<int_t>(10, std::min<int_t>(PLATFORM_CURSOR_SIZE, controlHeight));
    legacyDrawSelectionCursorCentered(mc, controlX - 4, controlY + controlHeight / 2,
        size, zLevel);
}
