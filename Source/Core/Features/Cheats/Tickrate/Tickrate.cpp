#include <Windows.h>
#include <thread>
#include <chrono>
#include <cmath>

#include "Tickrate.h"
#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Driver/Driver.h"


#pragma optimize("", off)

namespace Tickrate
{
    namespace
    {
        bool Key_Down(int vk)
        {
            return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        }

        uintptr_t Resolve_World()
        {
            const uintptr_t ws = Globals::Workspace.Address;
            if (!ws || !Driver || !Driver->Get_Handle())
                return 0;
            return Driver->Read<uintptr_t>(ws + Offsets::Workspace::World);
        }

        bool Sane_Tick(float v)
        {
            return std::isfinite(v) && v >= 1.f && v <= 500.f;
        }

        void Write_Tick(uintptr_t world, float value)
        {
            if (!world)
                return;
            Driver->Write<float>(world + Offsets::World::worldStepsPerSec, value);
        }
    }

    void RunService()
    {
        timeBeginPeriod(1);

        float original_tickrate = 60.f;
        bool have_original = false;
        bool was_effect_on = false;
        bool key_prev = false;
        bool key_toggled = false;

        while (true)
        {

            const bool enabled = Globals::Settings::TickRate_Enabled;
            const int key = Globals::Settings::TickRate_Key;
            const int mode = Globals::Settings::TickRate_Mode; // 0 toggle, 1 hold, 2 always

            bool key_active = false;
            if (!enabled)
            {
                key_toggled = false;
            }
            else if (mode == 2 || key <= 0)
            {
                // Checkbox alone (no bind) = on. Same as WalkSpeed.
                key_active = true;
            }
            else if (mode == 1)
            {
                key_active = Key_Down(key);
            }
            else
            {
                const bool down = Key_Down(key);
                if (down && !key_prev)
                    key_toggled = !key_toggled;
                key_active = key_toggled;
            }
            key_prev = Key_Down(key);

            const bool effect_on = enabled && key_active;
            const uintptr_t world = Resolve_World();

            if (effect_on && world)
            {
                if (!was_effect_on || !have_original)
                {
                    const float cur = Driver->Read<float>(world + Offsets::World::worldStepsPerSec);
                    if (Sane_Tick(cur) &&
                        std::fabs(cur - Globals::Settings::TickRate_Value) > 0.05f)
                        original_tickrate = cur;
                    else if (!have_original)
                        original_tickrate = 60.f;
                    have_original = true;
                }

                float desired = Globals::Settings::TickRate_Value;
                if (desired < 1.f) desired = 1.f;
                if (desired > 500.f) desired = 500.f;

                Write_Tick(world, desired);
                was_effect_on = true;
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
            }
            else
            {
                if (was_effect_on && have_original && world)
                    Write_Tick(world, original_tickrate);
                was_effect_on = false;
                if (!enabled)
                    have_original = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(enabled ? 25 : 50));
            }
        }

        timeEndPeriod(1);
    }
}

#pragma optimize("", on)
