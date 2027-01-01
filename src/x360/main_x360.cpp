// Xbox 360 full-game entry point. The renderer opens the GPU in Display::create(),
// the pad is polled by InputBackend_X360; this only starts the game and keeps a log.
#ifdef X360_PLATFORM

#include "xsdk/log.h"

#include <chrono>
#include <thread>

#include <netdb.h>
#include <poll.h>
#include <cstdio>
#include <exception>
#include <new>
#include <cstring>
#include <cerrno>
#include <malloc.h>
#include <sys/socket.h>
#include <unistd.h>

#include "platform/Log.h"
#include "x360/render/X360Perf.h"
#include "client/Minecraft.h"
#include "java/String.h"

// XAM brings the network up lazily at the first socket, which can take seconds (link + DHCP).
// Doing that on the first "Join server" press froze the screen, so wake it up in the
// background while the menus load, and time a lookup so debug logs show what the network does.
static void rawStatusPing(const char* host, const char* sniHost);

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

	rawStatusPing("mc.hypixel.net", "mc.hypixel.net");
	rawStatusPing("srv.kaizenmc.gg", "kaizenmc.gg");
	rawStatusPing("root.br.mushmc.com.br", "mushmc.com.br");
}


// Raw Minecraft status ping (1.8 protocol 47) to see exactly what the socket layer returns.
static void rawStatusPing(const char* host, const char* sniHost)
{
	typedef std::chrono::steady_clock Clock;
	struct addrinfo hints = {};
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	struct addrinfo* r = nullptr;
	if (getaddrinfo(host, "25565", &hints, &r) != 0 || r == nullptr)
	{
		xsdk_log_write("x360 ping %s: dns fail", host);
		return;
	}
	const int s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0 || connect(s, r->ai_addr, r->ai_addrlen) != 0)
	{
		xsdk_log_write("x360 ping %s: connect fail errno=%d", host, errno);
		freeaddrinfo(r);
		return;
	}
	freeaddrinfo(r);
	unsigned char pkt[96];
	int n = 0;
	const int hl = static_cast<int>(strlen(sniHost));
	pkt[n++] = static_cast<unsigned char>(1 + 1 + 1 + hl + 2 + 1);
	pkt[n++] = 0x00;
	pkt[n++] = 47;
	pkt[n++] = static_cast<unsigned char>(hl);
	memcpy(pkt + n, sniHost, hl);
	n += hl;
	pkt[n++] = 0x63;
	pkt[n++] = 0xDD;
	pkt[n++] = 0x01;
	pkt[n++] = 0x01;
	pkt[n++] = 0x00;
	const int sent = static_cast<int>(send(s, pkt, n, 0));
	xsdk_log_write("x360 ping %s: sent %d/%d errno=%d", host, sent, n, sent < 0 ? errno : 0);
	struct pollfd p = {};
	p.fd = s;
	p.events = POLLIN;
	const Clock::time_point t = Clock::now();
	const int pr = poll(&p, 1, 4000);
	xsdk_log_write("x360 ping %s: poll=%d revents=0x%x after %.0f ms", host, pr, p.revents,
	               std::chrono::duration<double, std::milli>(Clock::now() - t).count());
	if (pr > 0)
	{
		unsigned char buf[64];
		const int got = static_cast<int>(recv(s, buf, sizeof(buf), 0));
		char hex[200] = "";
		for (int i = 0; i < got && i < 24; ++i)
			snprintf(hex + strlen(hex), sizeof(hex) - strlen(hex), "%02x ", buf[i]);
		xsdk_log_write("x360 ping %s: recv=%d errno=%d first: %s", host, got, got < 0 ? errno : 0, hex);
	}
	close(s);
}

// Keeps the previous session's debug.log (the console may restart the game after a crash,
// and the next start would truncate it).
static bool copyFile(const char* from, const char* to)
{
	FILE* in = std::fopen(from, "rb");
	if (!in)
		return false;
	FILE* out = std::fopen(to, "wb");
	if (!out)
	{
		std::fclose(in);
		return false;
	}
	char buf[4096];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0)
		std::fwrite(buf, 1, n, out);
	std::fclose(out);
	std::fclose(in);
	return true;
}

// Keeps the last 5 sessions (debug_h1.log = newest ... debug_h5.log) plus their last_state,
// so repeated automatic restarts after a crash never overwrite the crashed session.
// debug_prev.log / last_state_prev.txt are still written (copy of the newest).
static void keepPreviousLog()
{
	char a[64], b[64];
	for (int i = 5; i >= 2; --i)
	{
		std::snprintf(a, sizeof(a), "game:debug_h%d.log", i - 1);
		std::snprintf(b, sizeof(b), "game:debug_h%d.log", i);
		copyFile(a, b);
		std::snprintf(a, sizeof(a), "game:state_h%d.txt", i - 1);
		std::snprintf(b, sizeof(b), "game:state_h%d.txt", i);
		copyFile(a, b);
	}
	copyFile("game:debug.log", "game:debug_h1.log");
	copyFile("game:last_state.txt", "game:state_h1.txt");
	copyFile("game:last_state.txt", "game:last_state_prev.txt");
	copyFile("game:debug.log", "game:debug_prev.log");
}

static void watchdog()
{
	unsigned last = 0xFFFFFFFFu;
	int stalled = 0, logs = 0;
	for (;;)
	{
		std::this_thread::sleep_for(std::chrono::seconds(1));
		static unsigned lastMv = 0;
		static int secs = 0, mvLogs = 0;
		const unsigned mvNow = x360perf::g_movePkts.load(std::memory_order_relaxed);
		const unsigned mvRate = mvNow - lastMv;
		lastMv = mvNow;
		static unsigned lastTk = 0;
		const unsigned tkNow = x360perf::g_tickCount.load(std::memory_order_relaxed);
		const unsigned tkRate = tkNow - lastTk;
		lastTk = tkNow;
		const long heapKB = x360perf::g_heapUsedKB.load(std::memory_order_relaxed);
		++secs;
		if ((secs % 10) == 0 || ((mvRate > 22 || tkRate > 22) && mvLogs < 60))
		{
			if (mvRate > 22 || tkRate > 22)
				++mvLogs;
			MC_LOG_INFO("x360", "ticks/s=%u movePkts/s=%u beat=%u heapKB=%ld\n", tkRate, mvRate, x360perf::g_beat.load(), heapKB);
		}
		if (FILE* f = std::fopen("game:last_state.txt", "wb"))
		{
			std::fprintf(f, "heapKB=%ld arenaKB=%ld ringPeakKB=%ld mv=%u chunk=%d,%d op=%d ", heapKB, x360perf::g_heapArenaKB.load(std::memory_order_relaxed), x360perf::g_ringPeakKB.load(std::memory_order_relaxed), mvRate, x360perf::g_chunkX.load(),
			             x360perf::g_chunkZ.load(), x360perf::g_chunkOp.load());
			std::fprintf(f, "beat=%u stage=%s sockRead=%s sockWrite=%s lastS2C=0x%02x lastC2S=0x%02x proc=%d\n",
			             x360perf::g_beat.load(), x360perf::g_stage.load(), x360perf::g_sockRead.load(),
			             x360perf::g_sockWrite.load(), static_cast<unsigned>(x360perf::g_pktIn.load()),
			             static_cast<unsigned>(x360perf::g_pktOut.load()), x360perf::g_pktProc.load());
			std::fclose(f);
		}
		const unsigned beat = x360perf::g_beat.load(std::memory_order_relaxed);
		if (beat == 0)
			continue; // still booting: no frame has been drawn yet
		if (beat != last)
		{
			last = beat;
			stalled = 0;
			continue;
		}
		++stalled;
		if (stalled >= 3 && logs < 40)
		{
			++logs;
			xsdk_log_write("x360 WATCHDOG: no frame for %d s | main stage=%s | sockRead=%s sockWrite=%s", stalled,
			               x360perf::g_stage.load(), x360perf::g_sockRead.load(), x360perf::g_sockWrite.load());
		}
	}
}

static void writeCrashNote(const char* what)
{
	if (FILE* f = std::fopen("game:crash.txt", "wb"))
	{
		std::fprintf(f, "%s | stage=%s heapKB=%ld arenaKB=%ld ringPeakKB=%ld beat=%u\n", what, x360perf::g_stage.load(),
		             x360perf::g_heapUsedKB.load(), x360perf::g_heapArenaKB.load(), x360perf::g_ringPeakKB.load(),
		             x360perf::g_beat.load());
		std::fclose(f);
	}
}

static void onTerminate()
{
	const char* what = "terminate: unknown";
	static char buf[200];
	try
	{
		if (auto e = std::current_exception())
			std::rethrow_exception(e);
	}
	catch (const std::exception& ex)
	{
		std::snprintf(buf, sizeof buf, "terminate: %s", ex.what());
		what = buf;
	}
	catch (...)
	{
	}
	writeCrashNote(what);
	std::abort();
}

static void onNewFailed()
{
	writeCrashNote("operator new failed: out of memory");
	throw std::bad_alloc();
}

int main(void)
{
	std::set_terminate(onTerminate);
	std::set_new_handler(onNewFailed);
	xsdk_log_write("oc_game: OptiCraft Heritage Xbox 360 start");
	// Messages before this are buffered and replayed; debug.log lands next to the .xex.
	keepPreviousLog();
	McLog::openSessionFile("game:");
	MC_LOG_INFO("game", "[X360] main() start\n");
	if (FILE* ff = std::fopen("game:oc_flags.txt", "rb"))
	{
		char fb[256] = {};
		const size_t n = std::fread(fb, 1, sizeof(fb) - 1, ff);
		std::fclose(ff);
		x360perf::g_flags.assign(fb, n);
		MC_LOG_INFO("game", "[X360] flags: %s\n", x360perf::g_flags.c_str());
	}

	std::thread(warmUpNetwork).detach();
	std::thread(watchdog).detach();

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
