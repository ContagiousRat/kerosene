#include "Gravity.h"

#include <Windows.h>
#include <thread>
#include <chrono>
#include <cmath>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Graphics/Graphics.h"
#include "Core/WebAuth/skStr.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace Gravity
{
    namespace
    {
        bool key_prev = false;
        bool key_toggled = false;
        bool was_enabled = false;
        float original_gravity = 196.2f;
        uintptr_t last_world = 0;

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
    }

    void RunService()
    {
        timeBeginPeriod(1);

        while (true)
        {

            const bool enabled = Globals::Settings::Gravity_Enabled;
            const int key = Globals::Settings::Gravity_Key;
            const int mode = Globals::Settings::Gravity_Key_Mode;

            bool key_active = false;
            const bool always = (mode == 2);
            if (!enabled)
            {
                key_toggled = false;
            }
            else if (always)
            {
                // Checkbox on + always: no key required.
                key_active = true;
                key_toggled = false;
                key_prev = false;
            }
            else if (key <= 0)
            {
                key_active = false;
                key_toggled = false;
            }
            else if (mode == 1)
            {
                key_active = Roblox_Focused() && Key_Down(key);
            }
            else
            {
                const bool down = Key_Down(key);
                if (Roblox_Focused() && down && !key_prev)
                    key_toggled = !key_toggled;
                key_prev = down;
                key_active = key_toggled;
            }

            // Fly forces gravity to 0 while active — don't overwrite it.
            if (Globals::Settings::Fly_Key_Active.load())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                continue;
            }

            // Always follows the checkbox alone. Hold/toggle still need Roblox focused.
            const bool is_active = enabled && key_active && (always || Roblox_Focused());
            Globals::Settings::Gravity_Key_Active.store(enabled && key_active);

            if (!is_active && !was_enabled)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
                continue;
            }

            if (!Driver || !Driver->Get_Handle())
            {
                was_enabled = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            if (!is_active)
            {
                if (Globals::Workspace.Address && last_world)
                {
                    const uintptr_t world = Driver->Read<uintptr_t>(Globals::Workspace.Address + Offsets::Workspace::World);
                    if (world && world == last_world)
                        Driver->Write<float>(world + Offsets::World::Gravity, original_gravity);
                }
                was_enabled = false;
                last_world = 0;
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }

            if (!Globals::Workspace.Address)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const uintptr_t world = Driver->Read<uintptr_t>(Globals::Workspace.Address + Offsets::Workspace::World);
            if (!world)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            if (world != last_world)
            {
                was_enabled = false;
                last_world = world;
            }

            float cur = Driver->Read<float>(world + Offsets::World::Gravity);
            if (!was_enabled)
            {
                if (cur > 0.0f && cur <= 2000.0f)
                    original_gravity = cur;
                else
                    original_gravity = 196.2f;
            }

            if (cur != Globals::Settings::Gravity_Value)
                Driver->Write<float>(world + Offsets::World::Gravity, Globals::Settings::Gravity_Value);

            was_enabled = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        timeEndPeriod(1);
    }
}

#pragma optimize("", on)
