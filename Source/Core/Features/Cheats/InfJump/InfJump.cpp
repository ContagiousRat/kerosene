#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "InfJump.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <mmsystem.h>
#include <chrono>
#include <thread>
#include <cmath>

#pragma comment(lib, "winmm.lib")

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "Core/Graphics/Graphics.h"


#pragma optimize("", off)

namespace InfJump
{
namespace
{
    bool Key_Down(int vk)
    {
        return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
    }

    bool Roblox_Focused()
    {
        bool focused = false;
        const HWND fg = GetForegroundWindow();
        if (fg)
        {
            if (Graphic && Graphic->Detail && fg == Graphic->Detail->Window)
            {
                focused = true;
            }
            else
            {
                const std::string roblox_title = XS("Roblox");
                const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
                focused = roblox && (fg == roblox || IsChild(roblox, fg));
            }
        }
        return focused;
    }

    std::uint64_t Resolve_Humanoid(std::uint64_t character)
    {
        std::uint64_t out = 0;
        if (character)
        {
            if (Globals::LocalPlayer.Humanoid.Address &&
                Globals::LocalPlayer.Character.Address == character)
            {
                out = Globals::LocalPlayer.Humanoid.Address;
            }
            else
            {
                SDK::Instance inst(character);
                auto h = inst.Find_First_Child_Of_Class(XS("Humanoid").c_str());
                out = h.Address ? h.Address : inst.Find_First_Child(XS("Humanoid").c_str()).Address;
            }
        }
        return out;
    }

    float Resolve_Jump_Velocity(std::uint64_t hum_addr)
    {
        float out = 50.f;
        if (hum_addr && Driver)
        {
            const bool use_power = Driver->Read<std::uint8_t>(hum_addr + Offsets::Humanoid::UseJumpPower) != 0;
            if (use_power)
            {
                const float jp = Driver->Read<float>(hum_addr + Offsets::Humanoid::JumpPower);
                if (std::isfinite(jp) && jp > 1.f)
                    out = jp;
            }
            else
            {
                const float jh = Driver->Read<float>(hum_addr + Offsets::Humanoid::JumpHeight);
                if (std::isfinite(jh) && jh > 0.f)
                {
                    const float v = std::sqrt(2.f * 196.2f * jh);
                    if (std::isfinite(v) && v > 1.f)
                        out = v;
                }
            }
        }
        return out;
    }

    void Pulse_Jump(std::uint64_t hum_addr, std::uint64_t hrp_addr)
    {
        if (!hum_addr || !hrp_addr || !Driver || !Driver->Get_Handle())
            return;

        // Retrigger Humanoid.Jump each pulse (holding true only fires once).
        Driver->Write<std::uint8_t>(hum_addr + Offsets::Humanoid::Jump, 0);
        Driver->Write<std::uint8_t>(hum_addr + Offsets::Humanoid::Jump, 1);

        const float jump_velocity = Resolve_Jump_Velocity(hum_addr);
        const std::uint64_t prim =
            Driver->Read<std::uint64_t>(hrp_addr + Offsets::BasePart::Primitive);
        if (!prim)
            return;

        SDK::Vector3 vel =
            Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity);
        vel.y = jump_velocity;
        for (int i = 0; i < 8; ++i)
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, vel);
    }

    void Clear_Jump(std::uint64_t hum_addr)
    {
        if (hum_addr && Driver && Driver->Get_Handle())
            Driver->Write<std::uint8_t>(hum_addr + Offsets::Humanoid::Jump, 0);
    }
}

void RunService()
{
    timeBeginPeriod(1);

    bool toggle_on = false;
    bool prev_bind_down = false;
    bool was_effect_on = false;
    bool prev_space = false;
    int last_key = 0;
    int last_mode = -1;

    while (true)
    {

        const bool enabled = Globals::Settings::InfJump_Enabled;
        const int key = Globals::Settings::InfJump_Key;
        const int mode = Globals::Settings::InfJump_Mode; // 0 toggle, 1 hold, 2 always

        if (key != last_key || mode != last_mode)
        {
            prev_bind_down = Key_Down(key);
            last_key = key;
            last_mode = mode;
            if (mode != 0)
                toggle_on = false;
        }

        bool feature_armed = false;
        const bool down = Key_Down(key);
        const bool focused = Roblox_Focused();
        if (!enabled)
        {
            toggle_on = false;
        }
        else if (mode == 2 || key <= 0)
        {
            feature_armed = true;
        }
        else if (mode == 1)
        {
            feature_armed = focused && down;
        }
        else
        {
            if (focused && down && !prev_bind_down)
                toggle_on = !toggle_on;
            feature_armed = toggle_on;
        }
        prev_bind_down = down;

        if (Globals::Settings::Fly_Key_Active.load())
        {
            if (was_effect_on)
            {
                Clear_Jump(Resolve_Humanoid(Globals::LocalPlayer.Character.Address));
                was_effect_on = false;
            }
            Globals::Settings::InfJump_Key_Active.store(false);
            prev_space = Key_Down(VK_SPACE);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }

        const bool space_down = Key_Down(VK_SPACE);
        const bool effect_on = enabled && feature_armed && space_down && focused;
        Globals::Settings::InfJump_Key_Active.store(enabled && feature_armed);

        const std::uint64_t character = Globals::LocalPlayer.Character.Address;
        const std::uint64_t hum_addr = Resolve_Humanoid(character);
        const std::uint64_t hrp_addr = Globals::LocalPlayer.HumanoidRootPart.Address;

        if (effect_on && hum_addr && hrp_addr)
        {
            try
            {
                // Pulse on press and while falling / near apex so air jumps keep working.
                const std::uint64_t prim =
                    Driver->Read<std::uint64_t>(hrp_addr + Offsets::BasePart::Primitive);
                float vy = 0.f;
                if (prim)
                    vy = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity).y;

                const bool rising_edge = space_down && !prev_space;
                if (rising_edge || vy < 8.f)
                    Pulse_Jump(hum_addr, hrp_addr);
            }
            catch (...) {}
            was_effect_on = true;
            prev_space = space_down;
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        else
        {
            if (was_effect_on)
                Clear_Jump(hum_addr);
            was_effect_on = false;
            prev_space = space_down;
            std::this_thread::sleep_for(std::chrono::milliseconds(enabled ? 10 : 30));
        }
    }

}
}

#pragma optimize("", on)
