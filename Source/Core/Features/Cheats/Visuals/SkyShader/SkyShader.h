#pragma once

#include <cstddef>
#include <cstdint>

namespace SkyShader
{
	void RunService();
	void Shutdown();
	bool CaveBusy(std::uintptr_t at, std::size_t n);
}
