#pragma once
// Where on the block face a placement click landed (0..16 per axis, the 1.8
// "cursor position" bytes). The 1.2.5 place packet has no such field, so the
// controller queues it here and the 1.8 translator pops one per block place.
// Servers with anticheat flag the fixed centre (8,8,8) as impossible.
#include <array>
#include <cstdint>
#include <deque>
#include <mutex>

namespace placehit
{
inline std::mutex &lock() { static std::mutex m; return m; }
inline std::deque<std::array<std::uint8_t, 3>> &queue() { static std::deque<std::array<std::uint8_t, 3>> q; return q; }
inline void push(std::uint8_t x, std::uint8_t y, std::uint8_t z)
{
	std::lock_guard<std::mutex> g(lock());
	if (queue().size() > 64)
		queue().pop_front();
	queue().push_back({x, y, z});
}
inline bool pop(std::uint8_t &x, std::uint8_t &y, std::uint8_t &z)
{
	std::lock_guard<std::mutex> g(lock());
	if (queue().empty())
		return false;
	const auto v = queue().front();
	queue().pop_front();
	x = v[0]; y = v[1]; z = v[2];
	return true;
}
}
