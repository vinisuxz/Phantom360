// Runtime_x360.cpp — Xbox 360 implementation of java/Runtime.h.
//
// The console has 512 MB shared with the GPU and the system; newlib's malloc
// grows into it. Report a fixed ceiling (the budget the game may assume) and
// derive "used" from mallinfo, so freeMemory() never exceeds totalMemory().
#ifdef X360_PLATFORM

#include "java/Runtime.h"

#include <malloc.h>

namespace
{
constexpr long kHeapCeilingBytes = 320L * 1024L * 1024L;
}

Runtime Runtime::instance;

Runtime &Runtime::getRuntime()
{
	return instance;
}

long_t Runtime::maxMemory()
{
	return static_cast<long_t>(kHeapCeilingBytes);
}

long_t Runtime::totalMemory()
{
	const struct mallinfo mi = mallinfo();
	const long committed = static_cast<long>(mi.arena);
	return static_cast<long_t>(committed > 0 ? committed : 1);
}

long_t Runtime::freeMemory()
{
	const struct mallinfo mi = mallinfo();
	const long used = static_cast<long>(mi.uordblks);
	const long free = kHeapCeilingBytes - used;
	return static_cast<long_t>(free > 0 ? free : 0);
}

#endif // X360_PLATFORM
