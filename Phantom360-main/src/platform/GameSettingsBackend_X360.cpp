#include "platform/GameSettingsBackend.h"

#include <ostream>

#include "lwjgl/Keyboard.h"
#include "net/minecraft/src/GameSettings.h"
#include "net/minecraft/src/KeyBinding.h"

// Console defaults, same shape as the desktop non-legacy path minus the render
// backend option (the Xbox 360 has exactly one: Xenos).

void platformGameSettingsApplyLegacyCrafting(GameSettings& settings)
{
	if (settings.keyBindCrafting != nullptr)
	{
		if (settings.legacyCrafting)
		{
			if (settings.keyBindCrafting->keyCode == 0)
				settings.keyBindCrafting->keyCode = lwjgl::Keyboard::KEY_C;
		}
		else
		{
			settings.keyBindCrafting->keyCode = 0;
		}
	}
}

void platformGameSettingsInitialize(GameSettings& settings)
{
	platformGameSettingsApplyLegacyCrafting(settings);
}
void platformGameSettingsResetControlBindings(GameSettings&) {}
int_t platformGameSettingsDefaultChunkUpdates() { return 1; }
int_t platformGameSettingsDefaultConnectedTextures() { return 2; }
int_t platformGameSettingsCycleRenderDistance(int_t current, int_t delta) { return (current + delta) & 3; }
int_t platformGameSettingsClampRenderDistance(int_t value) { return value; }
int_t platformGameSettingsClampFineRenderDistance(int_t value) { return value; }

void platformGameSettingsUpdateRenderDistanceFromFine(int_t fineDistance, int_t& renderDistance)
{
	renderDistance = 3;
	if (fineDistance > 32) renderDistance = 2;
	if (fineDistance > 64) renderDistance = 1;
	if (fineDistance > 128) renderDistance = 0;
}

bool platformGameSettingsAnaglyphValue(bool, bool requested) { return requested; }
bool platformGameSettingsLoadOption(GameSettings&, const std::string&, const std::string&) { return false; }
void platformGameSettingsFinalizeLoad(GameSettings& settings) { platformGameSettingsApplyLegacyCrafting(settings); }
void platformGameSettingsSyncControllerBindings(const GameSettings&) {}
void platformGameSettingsAddKnownKeys(std::unordered_set<std::string>&) {}
void platformGameSettingsWriteOptions(const GameSettings&, std::ostream&) {}
