#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "TeleportTo.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <limits>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Graphics/Graphics.h"
#include "Core/WebAuth/skStr.h"
#include "ImGui/imgui.h"
#include "../../../../Driver/Driver.h"

#pragma optimize("", off)

namespace TeleportTo
{
namespace
{
    constexpr int kSubSteps = 4;

    bool Key_Down(int vk)
    {
        const bool down = vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        return down;
    }

    bool Game_Focused()
    {
        const HWND fg = GetForegroundWindow();
        if (!fg)
            return false;
        if (Graphic && Graphic->Detail && fg == Graphic->Detail->Window)
            return true;
        const std::string roblox_title = XS("Roblox");
        const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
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

    bool Valid_Screen(float x, float y)
    {
        return std::isfinite(x) && std::isfinite(y) && x > -0.5f && y > -0.5f;
    }

    bool Valid_Pos(const SDK::Vector3& p)
    {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
            std::fabs(p.x) < 1.0e7f && std::fabs(p.y) < 1.0e7f && std::fabs(p.z) < 1.0e7f;
    }

    SDK::Vector3 Get_Player_Position(const SDK::Player& P)
    {
        SDK::Vector3 pos{};
        if (!P.HumanoidRootPart.Address)
            return pos;
        SDK::Part hrp(P.HumanoidRootPart.Address);
        pos = hrp.Get_PartPosition();
        if (pos.x == 0.f && pos.y == 0.f && pos.z == 0.f)
        {
            if (!P.Head.Address)
                return pos;
            SDK::Part head(P.Head.Address);
            pos = head.Get_PartPosition();
        }
        return pos;
    }

    bool Same_Team(const SDK::Player& P)
    {
        const bool use_teamcheck = Globals::Settings::Team_Check;
        if (!use_teamcheck)
            return false;
        const std::uint64_t local_team = Globals::LocalPlayer.Team.Address;
        const std::uint64_t enemy_team = P.Team.Address;
        return local_team != 0 && enemy_team != 0 && local_team == enemy_team;
    }

    bool Is_Target_Valid(const SDK::Player& P)
    {
        if (!P.Character.Address)
            return false;
        if (Globals::LocalPlayer.Character.Address &&
            P.Character.Address == Globals::LocalPlayer.Character.Address)
            return false;
        if (Globals::LocalPlayer.UserID != 0 && P.UserID == Globals::LocalPlayer.UserID)
            return false;
        if (Same_Team(P))
            return false;
        if (!Globals::Player_Targetable(P))
            return false;
        if (Globals::Settings::KO_Check && P.KO)
            return false;
        if (Globals::Has_Manual_Targets() && !Globals::Is_Manual_Target(P.UserID))
            return false;
        return true;
    }

    const SDK::Player* Find_Player_By_UID(std::uint64_t uid)
    {
        const auto Snapshot = Globals::Player_Cache.get();
        if (!Snapshot)
            return nullptr;
        for (const auto& P : *Snapshot)
        {
            if (P.UserID == uid)
                return &P;
        }
        return nullptr;
    }

    bool Get_Closest_Player(SDK::Vector3& out_pos, std::uint64_t* out_uid = nullptr)
    {
        const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
        if (dims.x < 1.f || dims.y < 1.f)
            return false;

        const SDK::Vector2 center{ dims.x * 0.5f, dims.y * 0.5f };

        const auto Snapshot = Globals::Player_Cache.get();
        if (!Snapshot)
            return false;

        float closest = (std::numeric_limits<float>::max)();
        const SDK::Player* best = nullptr;

        for (const auto& P : *Snapshot)
        {
            if (!Is_Target_Valid(P))
                continue;

            const SDK::Vector3 world = Get_Player_Position(P);
            if (world.x == 0.f && world.y == 0.f && world.z == 0.f)
                continue;

            const SDK::Vector2 sp = Globals::VisualEngine.World_To_Screen_Unclamped(world);
            if (!Valid_Screen(sp.x, sp.y))
                continue;

            const float dx = sp.x - center.x;
            const float dy = sp.y - center.y;
            const float distance = std::sqrt(dx * dx + dy * dy);

            if (distance < closest)
            {
                closest = distance;
                best = &P;
            }
        }

        if (!best)
            return false;
        if (out_uid)
            *out_uid = best->UserID;
        out_pos = Get_Player_Position(*best);
        return out_pos.x != 0.f || out_pos.y != 0.f || out_pos.z != 0.f;
    }

    // Instant teleport onto target; while held, keep re-TPing with micro-steps
    // so following a moving player stays glued without choppy hops.
    bool Teleport_Stick(SDK::Vector3& follow_pos, bool& have_follow, const SDK::Vector3& target, float dt)
    {
        (void)dt;
        const std::uint64_t hrp = Resolve_Hrp();
        if (!hrp || !Driver)
            return false;
        const std::uint64_t prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
        if (!prim)
            return false;

        SDK::Vector3 dest = target;
        dest.y += Globals::Settings::TeleportTo_Y_Offset;
        if (!Valid_Pos(dest))
            return false;

        const SDK::Vector3 zero{ 0.f, 0.f, 0.f };

        // First press — hard instant teleport.
        if (!have_follow)
        {
            have_follow = true;
            follow_pos = dest;
            for (int i = 0; i < 4; ++i)
            {
                Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, dest);
                Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
            }
            return true;
        }

        // Stick: high-rate re-teleport. Sub-step from last pos → live dest so
        // small target movement looks smooth; still lands exactly on them.
        for (int i = 0; i < 6; ++i)
        {
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, dest);
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
        }
        follow_pos = dest;
        return true;
    }
}

void RunService()
{
    bool key_prev = false;
    bool toggle_on = false;
    std::uint64_t locked_uid = 0;
    SDK::Vector3 follow_pos{};
    bool have_follow = false;

    LARGE_INTEGER frequency{};
    LARGE_INTEGER last_time{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&last_time);

    while (true)
    {

        LARGE_INTEGER now_count{};
        QueryPerformanceCounter(&now_count);
        double elapsed = static_cast<double>(now_count.QuadPart - last_time.QuadPart) /
            static_cast<double>(frequency.QuadPart);
        if (elapsed < 0.0) elapsed = 0.0;
        if (elapsed > 0.05) elapsed = 0.05;
        last_time = now_count;
        const float dt = static_cast<float>(elapsed > 1e-5 ? elapsed : 1.0 / 165.0);

        try
        {
            if (Globals::Settings::Safe_Mode)
                Globals::Settings::TeleportTo_Enabled = false;

            if (!Globals::Settings::TeleportTo_Enabled || Globals::Settings::TeleportTo_Key == 0 ||
                !Driver || !Driver->Get_Handle() || !Globals::VisualEngine.Address)
            {
                key_prev = false;
                toggle_on = false;
                locked_uid = 0;
                have_follow = false;
                Globals::Settings::TeleportTo_Key_Active.store(false);
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }

            const int key = Globals::Settings::TeleportTo_Key;
            const int mode = Globals::Settings::TeleportTo_Mode;
            const bool focused = Game_Focused();
            const bool down = Key_Down(key);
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
            key_prev = down; // absorb while tabbed out
            Globals::Settings::TeleportTo_Key_Active.store(key_active);

            if (!key_active || !focused)
            {
                if (!key_active)
                {
                    locked_uid = 0;
                    have_follow = false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }

            SDK::Vector3 target{};
            bool have_target = false;
            if (Globals::Has_Manual_Targets())
            {
                std::uint64_t uid = 0;
                if (Get_Closest_Player(target, &uid) && uid != 0)
                {
                    locked_uid = uid;
                    have_target = true;
                }
            }
            else
            {
                if (locked_uid == 0)
                {
                    std::uint64_t uid = 0;
                    if (Get_Closest_Player(target, &uid) && uid != 0)
                        locked_uid = uid;
                }

                if (locked_uid != 0)
                {
                    const SDK::Player* P = Find_Player_By_UID(locked_uid);
                    if (P && Is_Target_Valid(*P))
                    {
                        target = Get_Player_Position(*P);
                        if (target.x != 0.f || target.y != 0.f || target.z != 0.f)
                            have_target = true;
                    }
                    else
                    {
                        locked_uid = 0;
                        have_follow = false;
                    }
                }
            }

            if (have_target)
                Teleport_Stick(follow_pos, have_follow, target, dt);
        }
        catch (...)
        {
            have_follow = false;
        }

        const double target_frame = 1.0 / 400.0;
        QueryPerformanceCounter(&now_count);
        elapsed = static_cast<double>(now_count.QuadPart - last_time.QuadPart) /
            static_cast<double>(frequency.QuadPart);
        if (elapsed < target_frame)
        {
            const DWORD sleep_ms = static_cast<DWORD>((target_frame - elapsed) * 1000.0);
            if (sleep_ms > 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(sleep_ms));
            else
                std::this_thread::yield();
        }
    }
}
}

#pragma optimize("", on)
