#include "platform/Input.h"

// Xbox 360 input, first cut: the contract is satisfied with "no pad" answers so
// the shared game code links. The XamInputGetState polling and the pad -> synthetic
// key/mouse translation (what InputBackend_PC does with SDL) come with the lwjgl
// Keyboard/Mouse/Display shims in the next step; until then nothing here reads
// the controller.

PlatformTextInputSnapshot platformTextInputSnapshot(int) { return PlatformTextInputSnapshot(); }
PlatformGamepadSnapshot platformGamepadSnapshot(int) { return PlatformGamepadSnapshot(); }
PlatformGamepadSnapshot platformRawGamepadSnapshot(int port) { return platformGamepadSnapshot(port); }

void platformPollGamepad(bool) {}

int platformMenuPad() { return 0; }
bool platformMenuPointerActive() { return false; }
bool platformMenuMouseActive() { return false; }
bool platformMenuCursorVisible() { return true; }
void platformSetMenuCursor(int, int) {}

bool platformConsumeTouchCraftRequest() { return false; }
bool platformConsumeTouchPadTap() { return false; }

namespace
{
bool g_crosshairTargetsBlock = false;
}
void platformSetCrosshairTargetsBlock(bool targetsBlock) { g_crosshairTargetsBlock = targetsBlock; }
bool platformCrosshairTargetsBlock() { return g_crosshairTargetsBlock; }

bool platformUsbKeyboardTypingRecently(int) { return false; }

const PlatformKeyboardHints& platformKeyboardHints()
{
    static const PlatformKeyboardHints hints = {
        { "A:type B:del D-pad:move", "LB:cap X:space Start:ok", "Y:close" }, 3
    };
    return hints;
}

const char* platformInputDebugLine() { return "x360 input: not wired"; }
