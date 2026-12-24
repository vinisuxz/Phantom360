#pragma once

class GameSettings;

// Title-screen style resolution, kept separate from GuiMainMenu so the priority
// rule is explicit and testable:
//
//   1. newMainMenu  -> New Heritage title
//   2. legacyUI     -> Legacy console title
//   3. otherwise    -> classic Java-style title
//
// The new title screen and its option row land in the next phase; until then
// GuiMainMenu still renders the existing two styles. This resolver is the single
// place the priority will be consumed from when that screen is wired.
enum class MainMenuStyle
{
    Classic,
    Legacy,
    New
};

MainMenuStyle resolveMainMenuStyle(bool newMainMenu, bool legacyUI);
MainMenuStyle resolveMainMenuStyle(const GameSettings *settings);
