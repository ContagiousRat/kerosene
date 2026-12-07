#pragma once

#include <cstddef>
#include <cstdint>



namespace LuaGc
{
    bool SetGcStop();
    bool SetGcRestart();
    bool IsGcRunning();

    std::uint64_t GetGcKb();
    bool SetGcPause(int value);
    int GetGcPause();
    bool SetGcStepMul(int value);
    int GetGcStepMul();

    struct GcInfo
    {
        std::uint64_t L = 0;
        std::uint64_t G = 0;
        std::uint64_t kb = 0;
        int gcstate = 0;
        bool is_running = false;
        int pause = 0;
        int stepmul = 0;
        int pages = 0;
        int gray = 0;
        int grayagain = 0;
        int weak = 0;
        int total = 0;
        int by_type[16] = {};
        std::uint64_t samples[24] = {};
        int sample_tt[24] = {};
        int sample_count = 0;
    };

    GcInfo GetGcInfo();
    int CountGameTables();

    int PinCooldownTables(double delay);

    struct GcRecord
    {
        std::uint64_t address = 0;
        int type = 0;
    };

    // Walk the game Luau heap. type_filter is "table", "function", "string", "thread", "userdata", or empty for all.
    int CollectGc(GcRecord* out, int cap, const char* type_filter);
    bool WriteGc(std::uint64_t address, const char* type, double number, const void* bytes, std::size_t size);
}
