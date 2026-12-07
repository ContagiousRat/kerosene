// Ported from baserobloxexternal claudeai features/movement/fly (ALL of it).
#include "Fly.h"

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

namespace Fly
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

    void Write_Gravity(float gravity)
    {
        if (!Globals::Workspace.Address || !Driver)
            return;
        const std::uint64_t world = Driver->Read<std::uint64_t>(
            Globals::Workspace.Address + Offsets::Workspace::World);
        if (!world || world == 0xFFFFFFFFFFFFFFFFULL)
            return;
        Driver->Write<float>(world + Offsets::World::Gravity, gravity);
    }

    std::uint64_t Resolve_Prim(std::uint64_t hrp)
    {
        if (!hrp || !Driver)
            return 0;
        return Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
    }

    SDK::Vector3 Cam_Forward(const SDK::Matrix3& m)
    {
        return { -m.data[2], -m.data[5], -m.data[8] };
    }

    SDK::Vector3 Cam_Right(const SDK::Matrix3& m)
    {
        return { -m.data[0], -m.data[3], -m.data[6] };
    }

    SDK::Vector3 Cam_Up(const SDK::Matrix3& m)
    {
        return { m.data[1], m.data[4], m.data[7] };
    }

    SDK::Vector3 Safe_Norm(SDK::Vector3 v)
    {
        const float len = v.magnitude();
        if (!(len > 1e-4f) || !std::isfinite(len))
            return {};
        return v.normalize();
    }

    // 0 toggle, 1 hold, 2 always. Keep toggle state across brief focus loss.
    bool Keybind_Active(int key, int mode, bool& tog, bool& was_down)
    {
        if (mode == 2)
            return true;
        if (key <= 0)
            return mode == 2;

        const bool down = Roblox_Focused() && Key_Down(key);
        if (mode == 1)
        {
            was_down = down;
            return down;
        }

        if (down && !was_down)
            tog = !tog;
        was_down = down;
        return tog;
    }

    void Fly_Hack()
    {
        if (!Globals::Datamodel.Address || !Driver || !Driver->Get_Handle())
            return;

        const std::uint64_t hrp = Globals::LocalPlayer.HumanoidRootPart.Address;
        if (!hrp)
            return;

        if (!Globals::Camera.Address)
            return;

        Write_Gravity(0.0f);

        try
        {
            const std::uint64_t prim = Resolve_Prim(hrp);
            if (!prim)
                return;

            const SDK::Matrix3 rotation =
                Driver->Read<SDK::Matrix3>(Globals::Camera.Address + Offsets::Camera::Rotation);

            const SDK::Vector3 forward = Safe_Norm(Cam_Forward(rotation));
            const SDK::Vector3 right = Safe_Norm(Cam_Right(rotation));
            SDK::Vector3 up = Safe_Norm(Cam_Up(rotation));
            if (up.x == 0.f && up.y == 0.f && up.z == 0.f)
                up = { 0.f, 1.f, 0.f };

            SDK::Vector3 wish{ 0.f, 0.f, 0.f };
            if (Key_Down('W')) wish = wish + forward;
            if (Key_Down('S')) wish = wish + (forward * -1.f);
            if (Key_Down('D')) wish = wish + right;
            if (Key_Down('A')) wish = wish + (right * -1.f);
            if (Key_Down(VK_SPACE)) wish = wish + up;
            if (Key_Down(VK_LCONTROL) || Key_Down(VK_RCONTROL)) wish = wish + (up * -1.f);

            const int mode = Globals::Settings::Fly_Type; // 0 vel, 1 pos, 2 pos+rot
            const float speed = Globals::Settings::Fly_Speed;
            const float wish_len = wish.magnitude();
            const bool is_moving = wish_len > 1e-3f && std::isfinite(wish_len);

            if (!is_moving)
            {
                // Hover: kill velocity only — do NOT hard-lock position (that feels "stuck").
                const SDK::Vector3 zero{};
                for (int i = 0; i < 400; ++i)
                {
                    Write_Gravity(0.0f);
                    Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
                }
                return;
            }

            const SDK::Vector3 dir = Safe_Norm(wish);
            const SDK::Vector3 current_position =
                Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
            const SDK::Matrix3 current_rotation =
                Driver->Read<SDK::Matrix3>(prim + Offsets::Primitive::Rotation);
            const SDK::Vector3 zero{};

            if (mode == 0)
            {
                Write_Gravity(0.0f);
                const SDK::Vector3 new_velocity = dir * speed;
                for (int i = 0; i < 10000; ++i)
                {
                    Write_Gravity(0.0f);
                    Driver->Write<SDK::Vector3>(
                        prim + Offsets::Primitive::AssemblyLinearVelocity, new_velocity);
                }
            }
            else if (mode == 1)
            {
                const SDK::Vector3 new_position = current_position + (dir * (speed / 165.0f));
                for (int i = 0; i < 10000; ++i)
                {
                    Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, new_position);
                    Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
                }
            }
            else if (mode == 2)
            {
                const SDK::Vector3 new_position = current_position + (dir * (speed / 165.0f));
                for (int i = 0; i < 10000; ++i)
                {
                    Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, new_position);
                    Driver->Write<SDK::Matrix3>(prim + Offsets::Primitive::Rotation, current_rotation);
                    Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
                }
            }
        }
        catch (...)
        {
        }
    }
}

void RunService()
{
    timeBeginPeriod(1);

    bool tog = false;
    bool was_down = false;
    bool was_active = false;

    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));

        const bool enabled = Globals::Settings::Fly_Enabled;
        bool active = false;
        if (enabled)
        {
            active = Keybind_Active(
                Globals::Settings::Fly_Key,
                Globals::Settings::Fly_Mode,
                tog,
                was_down);
        }
        else
        {
            tog = false;
            was_down = false;
            active = false;
        }

        Globals::Settings::Fly_Key_Active.store(active);

        if (active)
        {
            for (int i = 0; i < 25; ++i)
                Write_Gravity(0.0f);
            Fly_Hack();
            was_active = true;
        }
        else if (was_active)
        {
            float restore = 196.2f;
            if (Globals::Settings::Gravity_Enabled)
                restore = Globals::Settings::Gravity_Value;
            Write_Gravity(restore);
            was_active = false;
            // Do not clear `tog` here — that made toggle feel broken after focus blips.
        }
    }

    timeEndPeriod(1);
}
}

#pragma optimize("", on)
