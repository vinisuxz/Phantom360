#pragma once

#include "LegacyOptionsScreen.h"

class GuiButton;
class LegacyOptionCheckbox;

class LegacyHeritageOptions : public LegacyOptionsScreen
{
public:
    LegacyHeritageOptions(GuiScreen *parent, GameSettings *settings,
        LegacyOptionsBackgroundMode backgroundMode = LegacyOptionsBackgroundMode::Panorama);

    void initGui() override;
    void drawScreen(int_t mouseX, int_t mouseY, float_t partialTick) override;

protected:
    void actionPerformed(GuiButton *button) override;

private:
    LegacyOptionCheckbox *legacyUiCheckbox;
    LegacyOptionCheckbox *newMainMenuCheckbox;
    LegacyOptionCheckbox *legacyLookCheckbox;
    LegacyOptionCheckbox *autoJumpCheckbox;
    LegacyOptionCheckbox *legacyCraftingCheckbox;
    LegacyOptionCheckbox *legacyCreativeCheckbox;
    LegacyOptionCheckbox *originalLogoCheckbox;
    LegacyOptionCheckbox *alternativeControlsCheckbox;
    LegacyOptionCheckbox *toggleShiftCheckbox;
#if defined(CTR_PLATFORM)
    LegacyOptionCheckbox *faceCameraCheckbox;
    LegacyOptionCheckbox *touchMapCheckbox;
    LegacyOptionCheckbox *touchCoordsCheckbox;
    LegacyOptionCheckbox *pocketTouchCheckbox;
    LegacyOptionCheckbox *touchHudSwapCheckbox;
#endif
};
