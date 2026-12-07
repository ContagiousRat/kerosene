#pragma once

// No-op logging — gelato mesh_fetch used logging::print for enable/fetch spam.
namespace logging {
	template <typename... Args>
	inline void print(Args&&...) {}
}
