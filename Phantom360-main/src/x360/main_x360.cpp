// Xbox 360 full-game entry point. The renderer opens the GPU in Display::create(),
// the pad is polled by InputBackend_X360; this only starts the game and keeps a log.
#ifdef X360_PLATFORM

#include "xsdk/log.h"

#include <chrono>
#include <thread>

#include <netdb.h>
#include <cerrno>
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

	// Connectivity probes: numeric IP (no DNS), DNS names, and a few Minecraft servers.
	static const char* const kTests[][2] = {
		{"1.1.1.1", "80"}, {"8.8.8.8", "53"}, {"example.com", "80"},
		{"mc.hypixel.net", "25565"}, {"kaizenmc.gg", "25565"},
	};
	for (unsigned i = 0; i < sizeof(kTests) / sizeof(kTests[0]); ++i)
	{
		const Clock::time_point a = Clock::now();
		struct addrinfo* r = nullptr;
		const int grc = getaddrinfo(kTests[i][0], kTests[i][1], &hints, &r);
		const double dnsMs = std::chrono::duration<double, std::milli>(Clock::now() - a).count();
		if (grc != 0 || r == nullptr)
		{
			xsdk_log_write("x360 net: %s dns FAIL rc=%d in %.0f ms", kTests[i][0], grc, dnsMs);
			continue;
		}
		const int s = socket(AF_INET, SOCK_STREAM, 0);
		const Clock::time_point b = Clock::now();
		const int crc = (s >= 0) ? connect(s, r->ai_addr, r->ai_addrlen) : -2;
		const int err = errno;
		xsdk_log_write("x360 net: %s:%s dns %.0f ms, connect rc=%d errno=%d in %.0f ms", kTests[i][0], kTests[i][1],
		               dnsMs, crc, crc == 0 ? 0 : err, std::chrono::duration<double, std::milli>(Clock::now() - b).count());
		if (s >= 0)
			close(s);
		freeaddrinfo(r);
	}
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
