#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Spinbot.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <cstdint>
#include <cmath>
#include <algorithm>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace Spinbot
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

    std::uint64_t Resolve_Humanoid()
    {
        if (Globals::LocalPlayer.Humanoid.Address)
        {
            const std::uint64_t out = Globals::LocalPlayer.Humanoid.Address;
            return out;
        }
        const std::uint64_t character = Globals::LocalPlayer.Character.Address;
        if (!character)
        {
            return 0;
        }
        SDK::Instance inst(character);
        SDK::Instance h = inst.Find_First_Child_Of_Class(XS("Humanoid").c_str());
        if (!h.Address)
            h = inst.Find_First_Child(XS("Humanoid").c_str());
        return h.Address;
    }

    void Write_Hrp_Rotation(std::uint64_t hrp, const SDK::Matrix3& rot)
    {
        // Set_Rotation expects a BasePart and resolves Primitive itself.
        // Never call it on an already-resolved primitive (double-deref → crash).
        if (!hrp || !Driver || !Driver->Get_Handle())
            return;
        SDK::Part root(hrp);
        const SDK::Part prim = root.Get_Primitive();
        if (!prim.Address)
            return;
        Driver->Write<SDK::Matrix3>(prim.Address + Offsets::Primitive::Rotation, rot);
    }

    void Restore_Identity(std::uint64_t hrp, std::uint64_t humanoid)
    {
        if (hrp && Driver)
        {
            SDK::Matrix3 identity{};
            identity.data[0] = 1.f; identity.data[1] = 0.f; identity.data[2] = 0.f;
            identity.data[3] = 0.f; identity.data[4] = 1.f; identity.data[5] = 0.f;
            identity.data[6] = 0.f; identity.data[7] = 0.f; identity.data[8] = 1.f;
            Write_Hrp_Rotation(hrp, identity);
        }
        if (humanoid && Driver && Driver->Get_Handle())
            Driver->Write<std::uint8_t>(humanoid + Offsets::Humanoid::AutoRotate, 1);
    }
}

void RunService()
{
    bool was_enabled = false;
    bool toggle_on = false;
    bool key_prev = false;
    float angle = 0.07f;
    auto last_tick = std::chrono::steady_clock::now();

    while (true)
    {

        try
        {
            const int key = Globals::Settings::Spinbot_Key;
            const int mode = Globals::Settings::Spinbot_Mode;
            const bool down = Key_Down(key);
            const bool focused = Roblox_Focused();
            bool key_active = true;
            if (mode == 2 || key <= 0)
            {
                key_active = true;
            }
            else if (mode == 1)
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

            const bool active = Globals::Settings::Spinbot_Enabled && key_active;
            Globals::Settings::Spinbot_Key_Active.store(active);
            if (!active)
            {
                if (was_enabled)
                {
                    Restore_Identity(Resolve_Hrp(), Resolve_Humanoid());
                    was_enabled = false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                continue;
            }

            if (!Driver || !Driver->Get_Handle())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            was_enabled = true;
            const auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - last_tick).count();
            last_tick = now;
            if (dt < 0.f) dt = 0.f;
            if (dt > 0.05f) dt = 0.05f;
            const float speed = (std::max)(0.01f, Globals::Settings::Spinbot_Speed);
            angle += speed * (dt / 0.008f);
            if (angle > 6.283185f)
                angle -= 6.283185f;

            const std::uint64_t hrp = Resolve_Hrp();
            const std::uint64_t humanoid = Resolve_Humanoid();
            if (!hrp || !humanoid)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                continue;
            }

            Driver->Write<std::uint8_t>(humanoid + Offsets::Humanoid::AutoRotate, 0);

            const float c = std::cos(angle);
            const float s = std::sin(angle);
            SDK::Matrix3 rot_y{};
            rot_y.data[0] = c;  rot_y.data[1] = 0.f; rot_y.data[2] = -s;
            rot_y.data[3] = 0.f; rot_y.data[4] = 1.f; rot_y.data[5] = 0.f;
            rot_y.data[6] = s;  rot_y.data[7] = 0.f; rot_y.data[8] = c;
            for (int i = 0; i < 4; ++i)
                Write_Hrp_Rotation(hrp, rot_y);
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}
}

#pragma optimize("", on)
