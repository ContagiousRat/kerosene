#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "BushHide.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Graphics/Graphics.h"
#include "ImGui/imgui.h"
#include "../../../../Driver/Driver.h"
#include "Core/WebAuth/skStr.h"


#pragma optimize("", off)

namespace BushHide
{
namespace
{
    std::atomic<bool> g_has_saved{ false };

    bool Key_Down(int vk)
    {
        const bool down = vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        return down;
    }

    bool Game_Focused()
    {
        bool focused = false;
        const HWND fg = GetForegroundWindow();
        if (fg)
        {
            if (Graphic && Graphic->Detail && fg == Graphic->Detail->Window)
                focused = true;
            else
            {
                const std::string roblox_title = XS("Roblox");
                const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
                focused = roblox && fg == roblox;
            }
        }
        return focused;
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

    bool Read_Hrp_Out(std::uint64_t& hrp, std::uint64_t& prim)
    {
        hrp = Resolve_Hrp();
        if (!hrp || !Driver)
        {
            return false;
        }
        prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
        return prim != 0;
    }
}

bool Save_Current_Position()
{
    if (!Driver || !Driver->Get_Handle())
    {
        return false;
    }
    std::uint64_t hrp = 0, prim = 0;
    if (!Read_Hrp_Out(hrp, prim))
    {
        return false;
    }
    const SDK::Vector3 pos = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
    if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z))
    {
        return false;
    }
    Globals::Settings::BushHide_Saved_X = pos.x;
    Globals::Settings::BushHide_Saved_Y = pos.y;
    Globals::Settings::BushHide_Saved_Z = pos.z;
    g_has_saved.store(true, std::memory_order_relaxed);
    return true;
}

void RunService()
{
    bool key_prev = false;
    bool toggle_on = false;
    bool was_on = false;

    while (true)
    {

        try
        {
            if (Globals::Settings::Safe_Mode)
                Globals::Settings::BushHide_Enabled = false;

            if (!Globals::Settings::BushHide_Enabled || Globals::Settings::BushHide_Key == 0 ||
                !Driver || !Driver->Get_Handle())
            {
                key_prev = false;
                toggle_on = false;
                Globals::Settings::BushHide_Key_Active.store(false);
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const int key = Globals::Settings::BushHide_Key;
            const int mode = Globals::Settings::BushHide_Mode;
            const bool down = Key_Down(key);
            const bool focused = Game_Focused();
            bool key_active = false;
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
            Globals::Settings::BushHide_Key_Active.store(key_active);

            std::uint64_t hrp = 0, prim = 0;
            if (!Read_Hrp_Out(hrp, prim))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                continue;
            }

            if (key_active)
            {
                // Light pin each tick so release stays responsive (no 400ms Sleep stall).
                const SDK::Vector3 zero{ 0.f, 0.f, 0.f };
                const SDK::Vector3 dest{
                    Globals::Settings::BushHide_Saved_X,
                    Globals::Settings::BushHide_Saved_Y,
                    Globals::Settings::BushHide_Saved_Z
                };
                for (int pass = 0; pass < 8; ++pass)
                {
                    if (mode == 0 && !Key_Down(key))
                        break;
                    if ((pass % 4) == 0 && !Read_Hrp_Out(hrp, prim))
                        break;
                    Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, dest);
                    Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
                }
                was_on = true;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            else
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                was_on = false;
            }
        }
        catch (...)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}
}

#pragma optimize("", on)
