#include "LegacyGuiButtonStyle.h"

LegacyGuiButtonVisual legacyGuiButtonVisual(bool enabled, bool hovered)
{
    LegacyGuiButtonVisual visual{};
    visual.enabled = enabled;
    visual.hovered = enabled && hovered;
    // Heritage button art in /gui/gui.png: row 0 gray, row 1 green, row 2 gray
    // (disabled). Idle buttons stay gray; only the hovered/selected one turns
    // green.
    visual.vanillaState = !enabled ? 2 : (visual.hovered ? 1 : 0);
    visual.textShadowColor = static_cast<int_t>(0x60000000u);
    // The /gui/gui.png button sprite already carries an opaque black 1px edge on
    // all four sides; an outer ring on top of it only doubles the stroke. Kept at
    // 0 so LegacyGuiButton skips it, leaving legacyGuiButtonBorderRects() available
    // for states that do want one.
    visual.outerBorderColor = 0;
    visual.buttonShadowColor = enabled
        ? static_cast<int_t>(0x78000000u)
        : static_cast<int_t>(0x50000000u);

    if (!enabled)
    {
        visual.textColor = static_cast<int_t>(0xffa0a0a0u);
        visual.hoverFillTop = 0;
        visual.hoverFillBottom = 0;
        visual.hoverHighlightColor = 0;
        visual.hoverShadowColor = 0;
        return visual;
    }

    // Gray button carries slightly dark gray text, the green (selected) one
    // white text.
    visual.textColor = visual.hovered
        ? static_cast<int_t>(0xffffffffu)
        : static_cast<int_t>(0xff303030u);
    // The green art already is the selected look: no tint on top of it.
    visual.hoverFillTop = 0;
    visual.hoverFillBottom = 0;
    visual.hoverHighlightColor = 0;
    visual.hoverShadowColor = 0;
    return visual;
}

LegacyGuiButtonBorderRects legacyGuiButtonBorderRects(int_t x, int_t y, int_t width, int_t height)
{
    LegacyGuiButtonBorderRects rects{};
    rects.top = {x - 1, y - 1, x + width + 1, y};
    rects.bottom = {x - 1, y + height, x + width + 1, y + height + 1};
    rects.left = {x - 1, y, x, y + height};
    rects.right = {x + width, y, x + width + 1, y + height};
    return rects;
}

int_t legacyGuiButtonTextY(int_t buttonY, int_t buttonHeight)
{
    return buttonY + (buttonHeight - 8 + 1) / 2;
}

float_t legacyGuiButtonClampOpacity(float_t opacity)
{
    if (opacity < 0.0f) return 0.0f;
    if (opacity > 1.0f) return 1.0f;
    return opacity;
}
