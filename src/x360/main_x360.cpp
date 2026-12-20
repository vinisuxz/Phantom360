// Xbox 360 full-game entry point. The renderer opens the GPU in Display::create(),
// the pad is polled by InputBackend_X360; this only starts the game and keeps a log.
#ifdef X360_PLATFORM

#include "xsdk/log.h"

#include "platform/Log.h"
#include "client/Minecraft.h"
#include "java/String.h"

int main(void)
{
	xsdk_log_write("oc_game: OptiCraft Heritage Xbox 360 start");
	// Messages before this are buffered and replayed; debug.log lands next to the .xex.
	McLog::openSessionFile("game:");
	MC_LOG_INFO("game", "[X360] main() start\n");

	// Offline nick; the first-run prompt and the options screen change it later.
	jstring username = "Player";
	jstring auth = "-";
	MC_LOG_INFO("game", "[X360] Minecraft::start()\n");
	Minecraft::start(&username, &auth);
	MC_LOG_INFO("game", "[X360] Minecraft::start returned\n");
	xsdk_log_write("oc_game: Minecraft::start returned");
	return 0;
}

#endif
