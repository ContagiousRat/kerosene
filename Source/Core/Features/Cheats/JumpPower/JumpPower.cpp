#include "JumpPower.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <thread>
#include <chrono>
#include <cmath>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace JumpPower
{
    namespace
    {
        bool Key_Down(int vk)
        {
            const bool down = vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
            return down;
        }

        bool Roblox_Focused()
        {
            bool focused = false;
            const HWND fg = GetForegroundWindow();
            if (fg)
            {
                const std::string roblox_title = XS("Roblox");
                const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
                focused = roblox && (fg == roblox || IsChild(roblox, fg));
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

        // Roblox resets JumpPower often — always force UseJumpPower + value (no equality skip).
        void Apply_Jump(std::uint64_t humanoid_addr, float value, bool use_power)
        {
            if (humanoid_addr && Driver && Driver->Get_Handle())
            {
                Driver->Write<bool>(humanoid_addr + Offsets::Humanoid::UseJumpPower, use_power);
                if (use_power)
                {
                    Driver->Write<float>(humanoid_addr + Offsets::Humanoid::JumpPower, value);
                    // Keep JumpHeight in sync so either mode the engine reads still feels boosted.
                    const float height = (std::max)(0.1f, (value * value) / (2.f * 196.2f));
                    Driver->Write<float>(humanoid_addr + Offsets::Humanoid::JumpHeight, height);
                }
                else
                {
                    Driver->Write<float>(humanoid_addr + Offsets::Humanoid::JumpPower, 50.f);
                    Driver->Write<float>(humanoid_addr + Offsets::Humanoid::JumpHeight, 7.2f);
                }
            }
        }
    }

    void RunService()
    {
        timeBeginPeriod(1);

        while (true)
        {

            const int key = Globals::Settings::Jump_Key;
            const int mode = Globals::Settings::Jump_Mode;
            static bool tog_on = false;
            static bool key_prev = false;
            const bool raw_down = Key_Down(key);
            const bool focused = Roblox_Focused();
            const bool down = focused && raw_down;
            bool key_active = false;
            if (Globals::Settings::Jump_Enabled)
            {
                if (mode == 2)
                    key_active = true;
                else if (key > 0)
                {
                    if (mode == 1)
                        key_active = down;
                    else
                    {
                        if (down && !key_prev)
                            tog_on = !tog_on;
                        key_active = tog_on;
                    }
                }
                else
                {
                    // Enabled with no bind → always on (same as WalkSpeed-style QOL).
                    key_active = true;
                }
            }
            else
            {
                tog_on = false;
            }
            key_prev = raw_down;
            Globals::Settings::Jump_Key_Active.store(key_active);

            static bool was_active = false;
            const std::uint64_t character = Globals::LocalPlayer.Character.Address;
            const std::uint64_t hum = Resolve_Humanoid(character);

            if (key_active && Driver && Driver->Get_Handle())
            {
                Apply_Jump(hum, Globals::Settings::Jump_Value, true);
                Apply_Jump(hum, Globals::Settings::Jump_Value, true);
            }
            else if (was_active)
            {
                Apply_Jump(hum, 50.f, true);
            }
            was_active = key_active;

            // No jump cooldown: Da Hood zeroes JumpPower after ~3 jumps.
            // Keep overwriting 50 faster than the game when jump hack is idle.
            if (Globals::Settings::NoJumpCooldown_Enabled && !key_active
                && hum && Driver && Driver->Get_Handle())
            {
                Apply_Jump(hum, 50.f, true);
            }

            const int sleep_ms = Globals::Settings::NoJumpCooldown_Enabled
                ? 1
                : (key_active ? 16 : 40);
            std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
        }

        timeEndPeriod(1);
    }
}

#pragma optimize("", on)
