#include "MainMenuStyle.h"

#include "GameSettings.h"

MainMenuStyle resolveMainMenuStyle(bool newMainMenu, bool legacyUI)
{
    if (newMainMenu)
        return MainMenuStyle::New;
    if (legacyUI)
        return MainMenuStyle::Legacy;
    return MainMenuStyle::Classic;
}

MainMenuStyle resolveMainMenuStyle(const GameSettings *settings)
{
    if (settings == nullptr)
        return MainMenuStyle::Classic;
    return resolveMainMenuStyle(settings->newMainMenu, settings->legacyUI);
}
