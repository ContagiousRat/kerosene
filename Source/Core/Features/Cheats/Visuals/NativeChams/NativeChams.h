#pragma once

#include <cstddef>
#include <cstdint>

namespace nativechams
{
	bool CaveBusy(std::uintptr_t at, std::size_t n);
}

namespace NativeChams
{
	void RunService();
	void Shutdown();
	const char* MapReflectionStatus();
}
