#include "net/minecraft/src/UiStrings.h"
#include "LegacyHeritageOptions.h"

#include "LegacyGuiButton.h"
#include "LegacyOptionCheckbox.h"
#include "LegacyOptionText.h"
#include "LegacyOptionMetrics.h"
#include "LegacyOptionStyle.h"
#include "net/minecraft/src/EnumOptions.h"
#include "net/minecraft/src/EntityRenderer.h"
#include "net/minecraft/src/GameSettings.h"
#include "net/minecraft/src/GuiButton.h"
#include "net/minecraft/src/GuiDeadzoneSettings.h"
#include "net/minecraft/src/GuiPlayerSettings.h"
#include "net/minecraft/src/Minecraft.h"
#include "net/minecraft/src/ScaledResolution.h"
#include "platform/PlatformConfig.h"
#include "platform/PlatformUserSettings.h"

namespace
{
constexpr int_t BUTTON_ASPECT_RATIO = 603;
constexpr int_t BUTTON_LEGACY_UI = 604;
constexpr int_t BUTTON_LEGACY_LOOK = 605;
constexpr int_t BUTTON_ALTERNATIVE_CONTROLS = 601;
constexpr int_t BUTTON_DEADZONE = 602;
constexpr int_t BUTTON_DONE = 600;
// Opens GuiPlayerSettings; the offline name itself lives on that screen now.
constexpr int_t BUTTON_PLAYER_SETTINGS = 606;
constexpr int_t BUTTON_SPLITSCREEN_LAYOUT = 607;
constexpr int_t BUTTON_AUTO_JUMP = 608;
constexpr int_t BUTTON_LEGACY_CRAFTING = 609;
constexpr int_t BUTTON_LEGACY_CREATIVE = 610;
constexpr int_t BUTTON_ORIGINAL_LOGO = 611;
constexpr int_t BUTTON_TOGGLE_SHIFT = 612;
constexpr int_t BUTTON_NEW_MAIN_MENU = 613;

}

LegacyHeritageOptions::LegacyHeritageOptions(GuiScreen *parent, GameSettings *settingsValue,
    LegacyOptionsBackgroundMode backgroundModeValue)
    : LegacyOptionsScreen(parent, settingsValue, backgroundModeValue), legacyUiCheckbox(nullptr), newMainMenuCheckbox(nullptr),
      legacyLookCheckbox(nullptr), autoJumpCheckbox(nullptr), toggleShiftCheckbox(nullptr), legacyCraftingCheckbox(nullptr), legacyCreativeCheckbox(nullptr),
      originalLogoCheckbox(nullptr), alternativeControlsCheckbox(nullptr)
#if defined(CTR_PLATFORM)
      , faceCameraCheckbox(nullptr), touchMapCheckbox(nullptr), touchCoordsCheckbox(nullptr),
      pocketTouchCheckbox(nullptr), touchHudSwapCheckbox(nullptr)
#endif
{
}

void LegacyHeritageOptions::initGui()
{
    const int_t rowCount = 7;
    configureLegacyLayout(rowCount, true, LegacyOptionsLayoutPreset::Wide);
    const int_t x = legacyLayout.contentX;
    const int_t w = legacyLayout.contentWidth;
    const int_t h = legacyLayout.rowHeight;
    const int_t colGap = 8;
    const int_t colW = (w - colGap) / 2;
    const int_t leftX = x;
    const int_t rightX = x + colW + colGap;

    // --- Left Column: Player & Display / System Settings ---
    // The new title screen is opt-in and takes priority over Legacy UI for the
    // main menu; this is the first free row of the left column.
    newMainMenuCheckbox = new LegacyOptionCheckbox(BUTTON_NEW_MAIN_MENU, leftX, legacyLayout.rowY(0), colW, h,
        uiText("New Main Menu"), settings->newMainMenu);
    controlList.push_back(newMainMenuCheckbox);

    // The player identity (offline name + Microsoft account) has its own
    // screen, reachable from here and from the multiplayer list.
    controlList.push_back(new LegacyGuiButton(BUTTON_PLAYER_SETTINGS, leftX, legacyLayout.rowY(1), colW, h,
        uiText("Player Settings")));

#if PLATFORM_HAS_ASPECT_RATIO_OPTION
    controlList.push_back(new LegacyGuiButton(BUTTON_ASPECT_RATIO, leftX, legacyLayout.rowY(2), colW, h,
        settings->getKeyBinding(EnumOptions::ASPECT_RATIO)));
#endif

#if PLATFORM_PS2 || PLATFORM_WII
    controlList.push_back(new LegacyGuiButton(BUTTON_SPLITSCREEN_LAYOUT, leftX, legacyLayout.rowY(3), colW, h,
        settings->getKeyBinding(EnumOptions::SPLITSCREEN_LAYOUT)));
#endif

#if PLATFORM_HAS_CONTROLLER_CALIBRATION
    controlList.push_back(new LegacyGuiButton(BUTTON_DEADZONE, leftX, legacyLayout.rowY(4), colW, h,
        uiText("Deadzone Settings")));
    controlList.push_back(new LegacyGuiButton(BUTTON_DONE, leftX, legacyLayout.rowY(6), colW, h, uiText("Done")));
#else
    controlList.push_back(new LegacyGuiButton(BUTTON_DONE, leftX, legacyLayout.rowY(6), colW, h, uiText("Done")));
#endif

    // --- Right Column: Legacy Gameplay & Visual Checkboxes ---
    legacyUiCheckbox = new LegacyOptionCheckbox(BUTTON_LEGACY_UI, rightX, legacyLayout.rowY(0), colW, h,
        uiText("Legacy UI"), settings->legacyUI);
    controlList.push_back(legacyUiCheckbox);

    legacyLookCheckbox = new LegacyOptionCheckbox(BUTTON_LEGACY_LOOK, rightX, legacyLayout.rowY(1), colW, h,
        uiText("Legacy Look"), settings->legacyLook);
    controlList.push_back(legacyLookCheckbox);

    autoJumpCheckbox = new LegacyOptionCheckbox(BUTTON_AUTO_JUMP, rightX, legacyLayout.rowY(2), colW, h,
        uiText("Auto-Jump"), settings->autoJump);
    controlList.push_back(autoJumpCheckbox);

    toggleShiftCheckbox = new LegacyOptionCheckbox(BUTTON_TOGGLE_SHIFT, rightX, legacyLayout.rowY(3), colW, h,
        uiText("Toggle Sneak"), settings->toggleShift);
    controlList.push_back(toggleShiftCheckbox);

    legacyCraftingCheckbox = new LegacyOptionCheckbox(BUTTON_LEGACY_CRAFTING, rightX, legacyLayout.rowY(4), colW, h,
        uiText("Legacy Crafting"), settings->legacyCrafting);
    controlList.push_back(legacyCraftingCheckbox);

    legacyCreativeCheckbox = new LegacyOptionCheckbox(BUTTON_LEGACY_CREATIVE, rightX, legacyLayout.rowY(5), colW, h,
        uiText("Legacy Creative"), settings->legacyCreative);
    controlList.push_back(legacyCreativeCheckbox);

#ifdef WII_PLATFORM
    alternativeControlsCheckbox = new LegacyOptionCheckbox(BUTTON_ALTERNATIVE_CONTROLS, rightX,
        legacyLayout.rowY(6), colW, h, uiText("Alternative Controls"), settings->alternativeControllerLayout);
    controlList.push_back(alternativeControlsCheckbox);
#else
    originalLogoCheckbox = new LegacyOptionCheckbox(BUTTON_ORIGINAL_LOGO, rightX,
        legacyLayout.rowY(6), colW, h, uiText("Original Logo"), settings->originalTitleLogo);
    controlList.push_back(originalLogoCheckbox);
#endif
}

void LegacyHeritageOptions::actionPerformed(GuiButton *button)
{
    if (button == nullptr || !button->enabled || settings == nullptr)
        return;

    if (button->id == BUTTON_PLAYER_SETTINGS)
    {
        settings->saveOptions();
        mc->displayGuiScreen(new GuiPlayerSettings(this, settings));
        return;
    }

#if PLATFORM_HAS_ASPECT_RATIO_OPTION
    if (button->id == BUTTON_ASPECT_RATIO)
    {
        settings->setOptionValue(EnumOptions::ASPECT_RATIO, 1);
        ScaledResolution sr(settings, mc->displayWidth, mc->displayHeight);
        setWorldAndResolution(mc, sr.getScaledWidth(), sr.getScaledHeight());
        return;
    }
#endif

    if (button->id == BUTTON_SPLITSCREEN_LAYOUT)
    {
        settings->setOptionValue(EnumOptions::SPLITSCREEN_LAYOUT, 1);
        button->displayString = settings->getKeyBinding(EnumOptions::SPLITSCREEN_LAYOUT);
        settings->saveOptions();
        return;
    }

    if (button->id == BUTTON_LEGACY_UI)
    {
        const int_t previousScale = settings->guiScale;
        settings->setLegacyUiEnabled(!settings->legacyUI);
        settings->saveOptions();
        if (settings->guiScale != previousScale && mc != nullptr)
        {
            ScaledResolution sr(settings, mc->displayWidth, mc->displayHeight);
            setWorldAndResolution(mc, sr.getScaledWidth(), sr.getScaledHeight());
            return;
        }
        if (legacyUiCheckbox != nullptr)
            legacyUiCheckbox->setChecked(settings->legacyUI);
        return;
    }

    if (button->id == BUTTON_NEW_MAIN_MENU)
    {
        settings->newMainMenu = !settings->newMainMenu;
        if (newMainMenuCheckbox != nullptr)
            newMainMenuCheckbox->setChecked(settings->newMainMenu);
        settings->saveOptions();
        return;
    }

    if (button->id == BUTTON_LEGACY_LOOK)
    {
        settings->legacyLook = !settings->legacyLook;
        if (legacyLookCheckbox != nullptr)
            legacyLookCheckbox->setChecked(settings->legacyLook);
        settings->saveOptions();
        if (mc != nullptr && mc->entityRenderer != nullptr)
            mc->entityRenderer->updateWorldLightLevels();
        return;
    }

    if (button->id == BUTTON_AUTO_JUMP)
    {
        settings->autoJump = !settings->autoJump;
        if (autoJumpCheckbox != nullptr)
            autoJumpCheckbox->setChecked(settings->autoJump);
        settings->saveOptions();
        return;
    }

    if (button->id == BUTTON_TOGGLE_SHIFT)
    {
        settings->toggleShift = !settings->toggleShift;
        if (toggleShiftCheckbox != nullptr)
            toggleShiftCheckbox->setChecked(settings->toggleShift);
        settings->saveOptions();
        return;
    }

    if (button->id == BUTTON_LEGACY_CRAFTING)
    {
        settings->legacyCrafting = !settings->legacyCrafting;
        settings->applyLegacyCraftingBindings();
        if (legacyCraftingCheckbox != nullptr)
            legacyCraftingCheckbox->setChecked(settings->legacyCrafting);
        settings->saveOptions();
        return;
    }

    if (button->id == BUTTON_LEGACY_CREATIVE)
    {
        settings->legacyCreative = !settings->legacyCreative;
        if (legacyCreativeCheckbox != nullptr)
            legacyCreativeCheckbox->setChecked(settings->legacyCreative);
        settings->saveOptions();
        return;
    }

#ifdef WII_PLATFORM
    if (button->id == BUTTON_ALTERNATIVE_CONTROLS)
    {
        settings->alternativeControllerLayout = !settings->alternativeControllerLayout;
        PlatformUserSettings::setAlternativeControls(settings->alternativeControllerLayout);
        if (alternativeControlsCheckbox != nullptr)
            alternativeControlsCheckbox->setChecked(settings->alternativeControllerLayout);
        settings->saveOptions();
        return;
    }
#else
    if (button->id == BUTTON_ORIGINAL_LOGO)
    {
        settings->originalTitleLogo = !settings->originalTitleLogo;
        if (originalLogoCheckbox != nullptr)
            originalLogoCheckbox->setChecked(settings->originalTitleLogo);
        settings->saveOptions();
        return;
    }
#endif

#if PLATFORM_HAS_CONTROLLER_CALIBRATION
    if (button->id == BUTTON_DEADZONE)
    {
        settings->saveOptions();
        mc->displayGuiScreen(new GuiDeadzoneSettings(this, settings));
        return;
    }
#endif

    if (button->id == BUTTON_DONE)
    {
        returnToParent();
        return;
    }
}

void LegacyHeritageOptions::drawScreen(int_t mouseX, int_t mouseY, float_t partialTick)
{
    drawLegacyBackground(partialTick);
    legacyDrawOptionText(fontRenderer, uiText("Player"), legacyLayout.contentX + 2,
        legacyOptionTextY(legacyLayout.rowY(0), legacyLayout.rowHeight), legacyOptionNormalTextColor());
    updateLegacyPointerHover(mouseX, mouseY);
    GuiScreen::drawScreen(mouseX, mouseY, partialTick);
}
