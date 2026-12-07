#pragma once

#include <cstdint>

namespace HitboxExpander
{
	void RunService();

	// Blood spoof target published by the expander (optional consumers).
	void Publish(std::uint64_t player, std::uint64_t part, std::uint64_t character);
	void Clear();
}
