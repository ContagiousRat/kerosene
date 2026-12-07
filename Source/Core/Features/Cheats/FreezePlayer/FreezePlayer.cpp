#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "FreezePlayer.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <cstdint>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace FreezePlayer
{
namespace
{
    // Mirrors the external reference: overwrite TargetTimeDelayFacctorTenths with a
    // huge negative 64-bit value to stall the character's physics time accumulation
    // (frozen), then restore the sane flag value (20) on release.
    constexpr long long kFreeze_Value = -999999999999999999LL;
    constexpr long long kRelease_Value = 20LL;

    bool Key_Down(int vk)
    {
        const bool down = vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        return down;
    }

    bool Roblox_Focused()
    {
        const HWND fg = GetForegroundWindow();
        if (!fg)
            return false;
        const std::string title = XS("Roblox");
        const HWND roblox = FindWindowA(nullptr, title.c_str());
        return roblox && (fg == roblox || IsChild(roblox, fg));
    }

    void Write_Freeze(std::uint64_t addr)
    {
        Driver->Write<long long>(addr, kFreeze_Value);
    }

    void Write_Release(std::uint64_t addr)
    {
        // Must match freeze width — writing int left high bytes dirty and felt choppy.
        Driver->Write<long long>(addr, kRelease_Value);
    }
}

void RunService()
{
    bool was_on = false;
    bool toggle_on = false;
    bool key_prev = false;
    int restore_hold = 0;

    while (true)
    {

        try
        {
            if (!Driver || !Driver->Get_Handle())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }

            if (Globals::Settings::Safe_Mode)
            {
                Globals::Settings::FreezePlayer_Enabled = false;
                Globals::Settings::FreezePlayer_Key_Active.store(false);
                if (was_on)
                {
                    const std::uint64_t base = Driver->Get_Module();
                    if (base)
                    {
                        restore_hold = 20;
                        Write_Release(base + Offsets::FFlag::TargetTimeDelayFacctorTenths);
                    }
                    was_on = false;
                }
                if (restore_hold > 0)
                {
                    const std::uint64_t base = Driver->Get_Module();
                    if (base)
                        Write_Release(base + Offsets::FFlag::TargetTimeDelayFacctorTenths);
                    --restore_hold;
                }
                toggle_on = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }

            const int key = Globals::Settings::FreezePlayer_Key;
            const int mode = Globals::Settings::FreezePlayer_Mode;

            bool key_active = true;
            if (key > 0)
            {
                const bool down = Key_Down(key);
                const bool focused = Roblox_Focused();
                if (mode == 1)
                {
                    if (focused && down && !key_prev)
                        toggle_on = !toggle_on;
                    key_active = toggle_on;
                }
                else
                {
                    key_active = focused && down;
                }
                key_prev = down;
            }

            const bool active = Globals::Settings::FreezePlayer_Enabled && key_active;
            Globals::Settings::FreezePlayer_Key_Active.store(active);

            const std::uint64_t base = Driver->Get_Module();
            if (base)
            {
                const std::uint64_t addr = base + Offsets::FFlag::TargetTimeDelayFacctorTenths;

                if (active)
                {
                    // Re-assert every tick so the game can't hand the flag back.
                    Write_Freeze(addr);
                    was_on = true;
                    restore_hold = 0;
                    // ~500 Hz while freezing — 50 ms left the flag flickering / choppy.
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    continue;
                }
                else
                {
                    if (was_on)
                        restore_hold = 40;
                    if (restore_hold > 0)
                    {
                        Write_Release(addr);
                        --restore_hold;
                        std::this_thread::sleep_for(std::chrono::milliseconds(2));
                        continue;
                    }
                    else
                    {
                        was_on = false;
                    }
                }
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        catch (...)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    }
}
}

#pragma optimize("", on)
