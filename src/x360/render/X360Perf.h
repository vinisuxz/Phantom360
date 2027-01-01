#pragma once
// Frame profile for the Xbox 360 port: where the game's own time goes (as opposed to the
// renderer's, which X360Render.cpp logs). Cheap: a few clock reads per frame.
#ifdef X360_PLATFORM
#include <atomic>
#include <string>
#include <chrono>
#include "xsdk/log.h"

namespace x360perf
{
using Clock = std::chrono::steady_clock;
inline double ms(Clock::time_point a, Clock::time_point b)
{
	return std::chrono::duration<double, std::milli>(b - a).count();
}
inline double g_tickMs = 0, g_renderMs = 0, g_buildMs = 0, g_updateMs = 0, g_lightMs = 0;
inline int g_ticks = 0, g_frames = 0, g_logs = 0;
inline Clock::time_point g_windowStart = Clock::now();

// Stall watchdog: coarse "where is each thread" markers, read by a watchdog thread in main_x360.cpp.
inline std::atomic<const char*> g_stage{"boot"};
inline std::atomic<const char*> g_sockRead{"-"};
inline std::atomic<const char*> g_sockWrite{"-"};
inline std::atomic<unsigned> g_beat{0};
inline std::atomic<int> g_pktIn{-1};  // last 1.8 clientbound packet id being translated
inline std::atomic<unsigned> g_tickCount{0}; // client game ticks run
inline std::atomic<unsigned> g_movePkts{0}; // serverbound movement packets sent
inline std::atomic<int> g_pktProc{-1}; // native packet id the game thread is dispatching
inline std::atomic<int> g_chunkX{0}; // chunk being handled by the game thread
inline std::atomic<int> g_chunkZ{0};
inline std::atomic<long> g_heapUsedKB{0}; // mallinfo, sampled on the main thread
inline std::atomic<long> g_heapArenaKB{0};
inline std::atomic<long> g_ringPeakKB{0}; // most vertex-ring bytes used by one frame
inline std::atomic<int> g_chunkOp{-1}; // 0 unload, 1 preload, 2 map data, -1 none
inline std::atomic<int> g_pktOut{-1}; // last native serverbound packet id being translated
// Debug switches read from game:oc_flags.txt at boot (words such as noparticles).
inline std::string g_flags;
inline bool flag(const char* name) { return g_flags.find(name) != std::string::npos; }
inline void mark(const char* s) { g_stage.store(s, std::memory_order_relaxed); }

inline void frameDone()
{
	g_beat.fetch_add(1, std::memory_order_relaxed);
	++g_frames;
	if (g_frames < 120 || g_logs >= 30)
		return;
	const Clock::time_point now = Clock::now();
	const double total = ms(g_windowStart, now);
	const double n = g_frames;
	xsdk_log_write("x360 game: %.1f fps | per frame ms: total %.1f ticks %.1f (%.2f ticks/frame) render %.1f (chunk build %.1f) displayUpdate %.1f lighting %.1f",
	               n * 1000.0 / total, total / n, g_tickMs / n, g_ticks / n, g_renderMs / n, g_buildMs / n, g_updateMs / n, g_lightMs / n);
	++g_logs;
	g_frames = 0;
	g_ticks = 0;
	g_tickMs = g_renderMs = g_buildMs = g_updateMs = g_lightMs = 0;
	g_windowStart = now;
}
} // namespace x360perf
#endif
