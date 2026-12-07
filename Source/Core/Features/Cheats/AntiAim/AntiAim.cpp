#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "AntiAim.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <cstdint>
#include <cmath>
#include <random>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace AntiAim
{
namespace
{
    int Random_Int(int min, int max)
    {
        static thread_local std::mt19937 rng{ std::random_device{}() };
        std::uniform_int_distribution<int> dist(min, max);
        const int out = dist(rng);
        return out;
    }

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

    std::uint64_t Resolve_Hrp()
    {
        if (Globals::LocalPlayer.HumanoidRootPart.Address)
        {
            const std::uint64_t out = Globals::LocalPlayer.HumanoidRootPart.Address;
            return out;
        }

        const std::uint64_t character = Globals::LocalPlayer.Character.Address;
        if (!character)
        {
            return 0;
        }

        SDK::Instance inst(character);
        SDK::Instance hrp = inst.Find_First_Child(XS("HumanoidRootPart").c_str());
        return hrp.Address;
    }
}

void RunService()
{
    bool toggle_on = false;
    bool key_prev = false;

    while (true)
    {

        try
        {
            
            const int key = Globals::Settings::AntiAim_Key;
            const int mode = Globals::Settings::AntiAim_Mode;
            const bool down = Key_Down(key);
            const bool focused = Roblox_Focused();
            bool key_active = true;
            if (key > 0)
            {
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
            }
            key_prev = down;

            const bool active = Globals::Settings::AntiAim_Enabled && key_active;
            Globals::Settings::AntiAim_Key_Active.store(active);
            if (!active)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            if (!Driver || !Driver->Get_Handle() || !Globals::Datamodel.Address)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const std::uint64_t hrp_addr = Resolve_Hrp();
            if (!hrp_addr)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            SDK::Part hrp(hrp_addr);
            const SDK::Vector3 old = hrp.Get_PartPosition();
            if (!std::isfinite(old.x) || !std::isfinite(old.y) || !std::isfinite(old.z))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const SDK::Vector3 jittered{
                old.x + static_cast<float>(Random_Int(0, 5)),
                old.y + static_cast<float>(Random_Int(0, 5)),
                old.z + static_cast<float>(Random_Int(0, 5))
            };
            hrp.Set_PartPosition(jittered);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            hrp.Set_PartPosition(old);
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}
}

#pragma optimize("", on)
