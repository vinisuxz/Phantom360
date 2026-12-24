#include "platform/ClientPlatformPolicy.h"

#include <cstdio>
#include <cstdlib>

namespace ClientPlatformPolicy
{
// Xenos output is scaled by the console to the dashboard resolution; the
// bring-up title measured 1280x720 as the native game surface.
int initialWidth() { return 1280; }
int initialHeight() { return 720; }

// XSDK exposes the title directory as game:\ and the HDD as hdd:.
std::string minecraftDirectory() { return "game:/.minecraft"; }

std::vector<std::string> storageRoots()
{
    return {minecraftDirectory(), "hdd:/.minecraft", "usb:/.minecraft", "game:/"};
}

bool saveConverterUsesSavesSubdirectory() { return true; }

void applyGameSettingsDefaults(GameSettings*) {}
void preloadStartupTextures(RenderEngine*) {}
void releaseWorldEntryAssets(RenderEngine*) {}

int panoramaSampleGrid() { return 8; }

void shutdownFlush() {}
void shutdownFinalize() {}

void reportCrash(const std::string& description)
{
    // XSDK mirrors stderr into <title>.log beside the .xex.
    std::fprintf(stderr, "CRASH: %s\n", description.c_str());
    std::fflush(stderr);
    std::abort();
}
}
