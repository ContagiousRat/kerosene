// Walkspeed with Roblox anti-kick sync: always keep Humanoid::Walkspeed and
// Humanoid::WalkspeedCheck identical (ported from the bypass speedhack snippet).
#include "WalkSpeed.h"

#include <Windows.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/WebAuth/skStr.h"
#include "../../../../Driver/Driver.h"

#pragma optimize("", off)

namespace WalkSpeed
{
namespace
{
    bool Key_Down(int vk)
    {
        return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
    }

    bool Roblox_Focused()
    {
        const HWND fg = GetForegroundWindow();
        if (!fg)
            return false;
        const std::string title = XS("Roblox");
        const HWND roblox = FindWindowA(nullptr, title.c_str());
        if (roblox && (fg == roblox || IsChild(roblox, fg)))
            return true;
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (!pid || !Driver)
            return false;
        const DWORD roblox_pid = Driver->Get_Process();
        return roblox_pid != 0 && pid == roblox_pid;
    }

    // Hold must release the instant the physical key is up (even if focus blips).
    // Toggle only flips on a focused press edge; raw key tracks edges across focus loss.
    bool Keybind_Active(int key, int mode, bool& tog, bool& was_raw_down)
    {
        if (mode == 2 || key <= 0)
            return true;

        const bool raw = Key_Down(key);
        const bool focused = Roblox_Focused();
        const bool pressed_edge = focused && raw && !was_raw_down;
        was_raw_down = raw;

        if (mode == 1)
        {
            // Hold: live key state only. Never latches.
            if (!raw)
                return false;
            return focused;
        }

        // Toggle
        if (pressed_edge)
            tog = !tog;
        return tog;
    }

    void Write_Humanoid_Speed(std::uint64_t hum, float speed, int times)
    {
        if (!hum || !Driver || !Driver->Get_Handle())
            return;
        for (int i = 0; i < times; ++i)
        {
            Driver->Write<float>(hum + Offsets::Humanoid::Walkspeed, speed);
            Driver->Write<float>(hum + Offsets::Humanoid::WalkspeedCheck, speed);
        }
    }

    void Restore_Humanoid_Speed()
    {
        Write_Humanoid_Speed(Globals::LocalPlayer.Humanoid.Address, 16.0f, 64);
    }

    void Zero_Velocity()
    {
        const std::uint64_t hrp = Globals::LocalPlayer.HumanoidRootPart.Address;
        if (!hrp || !Driver || !Driver->Get_Handle())
            return;
        const std::uint64_t prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
        if (!prim)
            return;
        const SDK::Vector3 cur =
            Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity);
        SDK::Vector3 stop = cur;
        stop.x = 0.f;
        stop.z = 0.f;
        for (int i = 0; i < 48; ++i)
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, stop);
    }

    // Abort mid-burst as soon as Hold releases so keyup never waits on a long write loop.
    bool Hold_Still_Active(int key, int mode)
    {
        if (mode != 1 || key <= 0)
            return true;
        return Key_Down(key) && Roblox_Focused();
    }

    void Speed_Hack(int key, int mode)
    {
        if (!Driver || !Driver->Get_Handle())
            return;

        if (Globals::Settings::Fly_Key_Active.load())
            return;

        const std::uint64_t hrp = Globals::LocalPlayer.HumanoidRootPart.Address;
        if (!hrp)
            return;

        const std::uint64_t prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
        if (!prim)
            return;

        if (!Globals::Camera.Address)
            return;

        const SDK::Matrix3 rotation =
            Driver->Read<SDK::Matrix3>(Globals::Camera.Address + Offsets::Camera::Rotation);

        SDK::Vector3 move_direction{ 0.f, 0.f, 0.f };
        if (Key_Down('W')) move_direction.z -= 1.f;
        if (Key_Down('S')) move_direction.z += 1.f;
        if (Key_Down('A')) move_direction.x -= 1.f;
        if (Key_Down('D')) move_direction.x += 1.f;

        const float len = move_direction.magnitude();
        if (!(len > 0.f) || !std::isfinite(len))
            return;

        move_direction = move_direction.normalize();
        SDK::Vector3 rotated_direction = rotation * move_direction;
        rotated_direction.y = 0.f;
        const float xz = rotated_direction.magnitude();
        if (xz > 0.f && std::isfinite(xz))
            rotated_direction = rotated_direction.normalize();

        const float speed = Globals::Settings::WalkSpeed_Speed;
        const int type = Globals::Settings::WalkSpeed_Type; // 0 velocity, 1 humanoid

        if (type == 0)
        {
            const SDK::Vector3 current_velocity =
                Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity);
            SDK::Vector3 new_velocity = rotated_direction * speed;
            new_velocity.y = current_velocity.y;
            // Short bursts + hold abort: stays kick-resistant without keyup lag.
            for (int i = 0; i < 512; ++i)
            {
                if ((i & 31) == 0 && !Hold_Still_Active(key, mode))
                    return;
                Driver->Write<SDK::Vector3>(
                    prim + Offsets::Primitive::AssemblyLinearVelocity, new_velocity);
            }
        }
        else if (type == 1)
        {
            const std::uint64_t hum = Globals::LocalPlayer.Humanoid.Address;
            if (!hum)
                return;
            for (int i = 0; i < 512; ++i)
            {
                if ((i & 31) == 0 && !Hold_Still_Active(key, mode))
                    return;
                Driver->Write<float>(hum + Offsets::Humanoid::Walkspeed, speed);
                Driver->Write<float>(hum + Offsets::Humanoid::WalkspeedCheck, speed);
            }
        }
    }
}

void RunService()
{
    timeBeginPeriod(1);

    bool tog_on = false;
    bool was_raw_down = false;
    bool was_active = false;
    int last_type = 0;
    int last_mode = -1;
    int last_key = 0;
    int restore_ticks = 0;

    for (;;)
    {

        const bool enabled = Globals::Settings::WalkSpeed_Enabled;
        const int key = Globals::Settings::WalkSpeed_Key;
        const int mode = Globals::Settings::WalkSpeed_Mode; // 0 toggle, 1 hold, 2 always
        const int type = Globals::Settings::WalkSpeed_Type; // 0 velocity, 1 humanoid

        // Switching bind mode/key must never leave a latched Hold/Toggle state behind.
        if (mode != last_mode || key != last_key)
        {
            if (mode == 1)
                tog_on = false;
            was_raw_down = Key_Down(key);
            last_mode = mode;
            last_key = key;
        }

        bool active = false;
        if (enabled)
        {
            active = Keybind_Active(key, mode, tog_on, was_raw_down);
            // Hold: re-sample immediately so a release during the prior burst clears now.
            if (mode == 1 && key > 0 && active && !Key_Down(key))
                active = false;
        }
        else
        {
            tog_on = false;
            was_raw_down = false;
            active = false;
        }

        Globals::Settings::WalkSpeed_Key_Active.store(active);

        if (active)
        {
            last_type = type;
            Speed_Hack(key, mode);
            // After burst, force Hold off if key already up (no wait for next sleep).
            if (mode == 1 && key > 0 && !Key_Down(key))
            {
                active = false;
                Globals::Settings::WalkSpeed_Key_Active.store(false);
            }
            else
            {
                was_active = true;
                restore_ticks = 0;
            }
        }

        if (!active && was_active)
        {
            if (last_type == 0)
                Zero_Velocity();
            if (last_type == 1 || type == 1)
            {
                Restore_Humanoid_Speed();
                restore_ticks = 24;
            }
            was_active = false;
        }
        else if (!active && restore_ticks > 0)
        {
            Restore_Humanoid_Speed();
            --restore_ticks;
        }

        // Hold polls as tight as possible; toggle/always can yield a tick.
        if (mode == 1 && enabled && key > 0)
            SwitchToThread();
        else
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    timeEndPeriod(1);
}
}

#pragma optimize("", on)
