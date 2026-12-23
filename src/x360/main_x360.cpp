// Xbox 360 full-game entry point. The renderer opens the GPU in Display::create(),
// the pad is polled by InputBackend_X360; this only starts the game and keeps a log.
#ifdef X360_PLATFORM

#include "xsdk/log.h"

#include <chrono>
#include <thread>

#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include "platform/Log.h"
#include "client/Minecraft.h"
#include "java/String.h"

// XAM brings the network up lazily at the first socket, which can take seconds (link + DHCP).
// Doing that on the first "Join server" press froze the screen, so wake it up in the
// background while the menus load, and time a lookup so debug logs show what the network does.
static void warmUpNetwork()
{
	typedef std::chrono::steady_clock Clock;
	const Clock::time_point t0 = Clock::now();
	const int fd = socket(AF_INET, SOCK_DGRAM, 0);
	const double socketMs = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
	if (fd >= 0)
		close(fd);
	xsdk_log_write("x360 net: socket() %s after %.0f ms", fd >= 0 ? "ok" : "FAILED", socketMs);

	const Clock::time_point t1 = Clock::now();
	struct addrinfo hints = {};
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	struct addrinfo* result = nullptr;
	const int rc = getaddrinfo("mush.gay", "25565", &hints, &result);
	xsdk_log_write("x360 net: getaddrinfo(mush.gay) rc=%d in %.0f ms", rc,
	               std::chrono::duration<double, std::milli>(Clock::now() - t1).count());
	if (result != nullptr)
		freeaddrinfo(result);
}

int main(void)
{
	xsdk_log_write("oc_game: OptiCraft Heritage Xbox 360 start");
	// Messages before this are buffered and replayed; debug.log lands next to the .xex.
	McLog::openSessionFile("game:");
	MC_LOG_INFO("game", "[X360] main() start\n");

	std::thread(warmUpNetwork).detach();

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
