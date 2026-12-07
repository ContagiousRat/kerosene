#include "core/console/Console.h"

namespace Cheat::Console {

void Clear() {}
void Log(Color, const char*, ...) {}
void Log(const char*, ...) {}
void Ptr(Color, const char*, std::uint64_t) {}
void Ptr(const char*, std::uint64_t) {}
void DumpWorld() {}
void DumpSilent(bool, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, const char*) {}
void DumpGate(bool, const char*, std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t, bool, int) {}
void GateTimeout(const char*, std::uint64_t) {}
void DumpCrash(unsigned long) {}
void DumpLastCrash() {}

} // namespace Cheat::Console
