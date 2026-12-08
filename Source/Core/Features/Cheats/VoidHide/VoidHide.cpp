#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "VoidHide.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <vector>
#include <unordered_set>
#include <limits>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Graphics/Graphics.h"
#include "../../../../Driver/Driver.h"

#pragma optimize("", off)

namespace VoidHide
{
namespace
{
    constexpr float kPush = 9.999999e18f;
    const SDK::Vector3 kZero{ 0.f, 0.f, 0.f };
    const SDK::Vector3 kSafeFallback{ 0.f, 50.f, 0.f };

    bool Key_Down(int vk)
    {
        return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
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

    bool Ok_Ptr(std::uint64_t a)
    {
        return a >= 0x10000ull && a < 0x00007FFFFFFFFFFFull;
    }

    bool Is_Real_Pos(const SDK::Vector3& p)
    {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
            std::fabs(p.x) < 1.0e7f && std::fabs(p.y) < 1.0e7f && std::fabs(p.z) < 1.0e7f;
    }

    bool Resolve_Prim(std::uint64_t& prim_out)
    {
        prim_out = 0;
        if (!Driver || !Driver->Get_Handle())
            return false;

        std::uint64_t hrp = Globals::LocalPlayer.HumanoidRootPart.Address;
        if (!Ok_Ptr(hrp) && Globals::LocalPlayer.Character.Address)
        {
            SDK::Instance ch(Globals::LocalPlayer.Character.Address);
            hrp = ch.Find_First_Child(XS("HumanoidRootPart").c_str()).Address;
        }
        if (!Ok_Ptr(hrp))
            return false;

        const std::uint64_t prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
        if (!Ok_Ptr(prim))
            return false;

        prim_out = prim;
        return true;
    }

    SDK::Vector3 Read_Pos(std::uint64_t prim)
    {
        SDK::Vector3 cur{};
        if (!Ok_Ptr(prim) || !Driver || !Driver->Get_Handle())
            return cur;
        cur = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
        if (!std::isfinite(cur.x) || !std::isfinite(cur.y) || !std::isfinite(cur.z))
            return {};
        return cur;
    }

    // Write the complete position vector directly. This intentionally does not
    // read or rewrite the primitive CFrame/rotation matrix.
    void Write_Pos(std::uint64_t prim, const SDK::Vector3& pos)
    {
        if (!Ok_Ptr(prim) || !Driver || !Driver->Get_Handle())
            return;
        if (!Is_Real_Pos(pos) && (std::fabs(pos.x) < 1.0e7f ||
            std::fabs(pos.y) < 1.0e7f || std::fabs(pos.z) < 1.0e7f))
            return;
        Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, pos);
    }

    void Write_Pos_Smooth(std::uint64_t prim, const SDK::Vector3& target, float alpha)
    {
        if (!Ok_Ptr(prim) || !Driver || !Driver->Get_Handle())
            return;
        if (!std::isfinite(target.x) || !std::isfinite(target.y) || !std::isfinite(target.z))
            return;

        const SDK::Vector3 current = Read_Pos(prim);
        if (!Is_Real_Pos(current))
        {
            Write_Pos(prim, target);
            return;
        }

        alpha = std::clamp(alpha, 0.01f, 1.0f);
        const SDK::Vector3 next{
            current.x + (target.x - current.x) * alpha,
            current.y + (target.y - current.y) * alpha,
            current.z + (target.z - current.z) * alpha
        };
        Write_Pos(prim, next);
    }

    void Write_Vel(std::uint64_t prim, const SDK::Vector3& vel)
    {
        if (!Ok_Ptr(prim) || !Driver || !Driver->Get_Handle())
            return;
        Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, vel);
    }

    bool Get_Aim_Target_Position(SDK::Vector3& position)
    {
        const std::uint64_t uid = Globals::Aim_Target_UserID.load();
        if (!uid)
            return false;

        const auto snapshot = Globals::Player_Cache.get();
        if (!snapshot)
            return false;

        for (const auto& player : *snapshot)
        {
            if (player.UserID != uid || player.Health <= 0.f || player.KO || player.Grabbed)
                continue;

            std::uint64_t part = player.Head.Address;
            if (!Ok_Ptr(part))
                part = player.UpperTorso.Address;
            if (!Ok_Ptr(part))
                return false;

            const std::uint64_t primitive = Driver->Read<std::uint64_t>(part + Offsets::BasePart::Primitive);
            if (!Ok_Ptr(primitive))
                return false;

            position = Driver->Read<SDK::Vector3>(primitive + Offsets::Primitive::Position);
            return Is_Real_Pos(position);
        }
        return false;
    }

    void Emulate_Left_Click()
    {
        INPUT inputs[2]{};
        inputs[0].type = INPUT_MOUSE;
        inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        inputs[1].type = INPUT_MOUSE;
        inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, inputs, sizeof(INPUT));
    }

    bool Want_Active(bool enabled, int key, int mode, bool& toggle_on, bool& key_prev)
    {
        if (!enabled || key <= 0)
            return false;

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
        return key_active;
    }

    bool Still_Active(bool enabled, int key, int mode, bool toggle_on)
    {
        if (!enabled || key <= 0)
            return false;
        return mode == 1 ? toggle_on : Key_Down(key);
    }

    void Pull_Out(std::uint64_t prim, const SDK::Vector3& lastpos, bool have_last)
    {
        const SDK::Vector3 dest = (have_last && Is_Real_Pos(lastpos)) ? lastpos : kSafeFallback;
        for (int i = 0; i < 64; ++i)
        {
            if ((i % 16) == 0 && !Resolve_Prim(prim))
                break;
            Write_Pos(prim, dest);
        }
        Write_Vel(prim, kZero);
        Write_Vel(prim, kZero);
    }

    struct SavedCollisionFlag
    {
        std::uint64_t primitive = 0;
        std::uint8_t flags = 0;
    };

    std::uint64_t Workspace_Address()
    {
        if (!Ok_Ptr(Globals::Datamodel.Address))
            return 0;
        return Driver->Read<std::uint64_t>(
            Globals::Datamodel.Address + Offsets::DataModel::Workspace);
    }

    bool Find_Ground_Surface(const SDK::Vector3& origin, SDK::Vector3& stand_position)
    {
        const std::uint64_t workspace_address = Workspace_Address();
        if (!Ok_Ptr(workspace_address))
            return false;

        std::unordered_set<std::uint64_t> local_parts;
        if (Ok_Ptr(Globals::LocalPlayer.Character.Address))
        {
            std::vector<SDK::Instance> pending{ SDK::Instance(Globals::LocalPlayer.Character.Address) };
            std::size_t walked = 0;
            while (!pending.empty() && walked < 4096)
            {
                SDK::Instance item = pending.back();
                pending.pop_back();
                ++walked;
                if (!Ok_Ptr(item.Address))
                    continue;
                local_parts.insert(item.Address);
                for (const auto& child : item.Children())
                    if (Ok_Ptr(child.Address))
                        pending.push_back(child);
            }
        }

        std::vector<SDK::Instance> pending;
        try { pending = SDK::Instance(workspace_address).Children(); }
        catch (...) { return false; }

        float nearest_drop = (std::numeric_limits<float>::max)();
        bool found = false;
        std::size_t scanned = 0;
        while (!pending.empty() && scanned < 60000)
        {
            SDK::Instance item = pending.back();
            pending.pop_back();
            if (!Ok_Ptr(item.Address))
                continue;
            ++scanned;
            try
            {
                const std::string cls = item.Class();
                if (cls.find("Part") != std::string::npos &&
                    local_parts.find(item.Address) == local_parts.end())
                {
                    const std::uint64_t primitive = Driver->Read<std::uint64_t>(
                        item.Address + Offsets::BasePart::Primitive);
                    if (Ok_Ptr(primitive))
                    {
                        const SDK::Vector3 size = Driver->Read<SDK::Vector3>(
                            primitive + Offsets::Primitive::Size);
                        const float transparency = Driver->Read<float>(
                            item.Address + Offsets::BasePart::Transparency);
                        const std::uint8_t flags = Driver->Read<std::uint8_t>(
                            primitive + Offsets::Primitive::Flags);
                        if (size.x >= 6.f && size.y >= 4.5f && size.z >= 3.f &&
                            transparency < 1.f &&
                            (flags & Offsets::PrimitiveFlags::CanCollide) != 0)
                        {
                            const SDK::Vector3 pos = Read_Pos(primitive);
                            const float top = pos.y + size.y * 0.5f;
                            const float drop = origin.y - top;
                            const bool covers = std::fabs(origin.x - pos.x) <= size.x * 0.5f &&
                                std::fabs(origin.z - pos.z) <= size.z * 0.5f;
                            if (covers && drop >= -2.f && drop <= 1000.f && drop < nearest_drop)
                            {
                                nearest_drop = drop;
                                stand_position = { origin.x, top + 3.f, origin.z };
                                found = true;
                            }
                        }
                    }
                }
                for (const auto& child : item.Children())
                    if (Ok_Ptr(child.Address) && scanned + pending.size() < 60000)
                        pending.push_back(child);
            }
            catch (...) {}
        }
        return found;
    }

    bool Local_Grounded()
    {
        std::uint64_t humanoid = Globals::LocalPlayer.Humanoid.Address;
        if (!Ok_Ptr(humanoid) && Ok_Ptr(Globals::LocalPlayer.Character.Address))
            humanoid = SDK::Instance(Globals::LocalPlayer.Character.Address)
                .Find_First_Child(XS("Humanoid").c_str()).Address;
        return Ok_Ptr(humanoid) &&
            Driver->Read<int>(humanoid + Offsets::Humanoid::FloorMaterial) != 0;
    }

    bool Read_Gravity(float& gravity, std::uint64_t& gravity_address)
    {
        const std::uint64_t workspace = Workspace_Address();
        if (!Ok_Ptr(workspace))
            return false;
        const std::uint64_t world = Driver->Read<std::uint64_t>(
            workspace + Offsets::Workspace::World);
        if (!Ok_Ptr(world))
            return false;
        gravity_address = world + Offsets::World::Gravity;
        gravity = Driver->Read<float>(gravity_address);
        return std::isfinite(gravity) && gravity >= 0.f && gravity <= 1000.f;
    }

    void Write_Teleport(std::uint64_t primitive, const SDK::Vector3& position,
        const SDK::Matrix3& rotation)
    {
        if (!Ok_Ptr(primitive) || !Is_Real_Pos(position))
            return;
        Driver->Write<SDK::Vector3>(primitive + Offsets::Primitive::Position, position);
        Driver->Write<SDK::Matrix3>(primitive + Offsets::Primitive::Rotation, rotation);
        Driver->Write<SDK::Vector3>(primitive + Offsets::Primitive::AssemblyLinearVelocity, kZero);
        Driver->Write<SDK::Vector3>(primitive + Offsets::Primitive::AssemblyAngularVelocity, kZero);
    }

    SDK::Matrix3 Rotate_Sideways(const SDK::Matrix3& original)
    {
        const float cs = 0.f;
        const float sn = 1.f;
        const float rz[9] = { cs, -sn, 0.f, sn, cs, 0.f, 0.f, 0.f, 1.f };
        SDK::Matrix3 result{};
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col)
                for (int k = 0; k < 3; ++k)
                    result.data[row * 3 + col] += original.data[row * 3 + k] * rz[k * 3 + col];
        return result;
    }

    void Set_Local_Noclip(bool enabled, std::vector<SavedCollisionFlag>& saved)
    {
        if (!Ok_Ptr(Globals::LocalPlayer.Character.Address))
            return;
        std::vector<SDK::Instance> pending{ SDK::Instance(Globals::LocalPlayer.Character.Address) };
        std::size_t walked = 0;
        while (!pending.empty() && walked < 4096)
        {
            SDK::Instance item = pending.back();
            pending.pop_back();
            ++walked;
            if (!Ok_Ptr(item.Address))
                continue;
            const std::string cls = item.Class();
            if (cls.find("Part") != std::string::npos)
            {
                const std::uint64_t primitive = Driver->Read<std::uint64_t>(
                    item.Address + Offsets::BasePart::Primitive);
                if (Ok_Ptr(primitive))
                {
                    std::uint8_t flags = Driver->Read<std::uint8_t>(
                        primitive + Offsets::Primitive::Flags);
                    if (enabled)
                    {
                        const auto it = std::find_if(saved.begin(), saved.end(),
                            [primitive](const SavedCollisionFlag& x) { return x.primitive == primitive; });
                        if (it == saved.end())
                            saved.push_back({ primitive, flags });
                        flags &= ~static_cast<std::uint8_t>(Offsets::PrimitiveFlags::CanCollide);
                        Driver->Write<std::uint8_t>(primitive + Offsets::Primitive::Flags, flags);
                    }
                }
            }
            for (const auto& child : item.Children())
                if (Ok_Ptr(child.Address))
                    pending.push_back(child);
        }
    }

    void Restore_Local_Noclip(std::vector<SavedCollisionFlag>& saved)
    {
        for (const auto& item : saved)
            if (Ok_Ptr(item.primitive))
                Driver->Write<std::uint8_t>(
                    item.primitive + Offsets::Primitive::Flags, item.flags);
        saved.clear();
    }

}

void RunService()
{
    SDK::Vector3 hide_last{};
    SDK::Vector3 spam_last{};
    bool hide_on = false;
    bool spam_on = false;
    bool hide_have = false;
    bool spam_have = false;
    bool hide_toggle = false;
    bool spam_toggle = false;
    bool hide_prev = false;
    bool spam_prev = false;
    bool spam_attack_phase = false;
    bool spam_waiting_ground = false;
    bool spam_ground_set = false;
    bool spam_gravity_active = false;
    bool spam_restoring = false;
    bool spam_noclip_restored = true;
    int spam_return_stable = 0;
    std::uint64_t spam_gravity_address = 0;
    float spam_original_gravity = 196.2f;
    SDK::Vector3 spam_ground_position{};
    SDK::Vector3 spam_intermission_position{};
    SDK::Matrix3 spam_original_rotation{};
    SDK::Matrix3 spam_active_rotation{};
    std::vector<SavedCollisionFlag> spam_collision_flags;
    auto spam_ground_time = std::chrono::steady_clock::now();
    auto spam_next_ground_search = spam_ground_time;
    auto spam_restore_start = spam_ground_time;
    auto spam_restore_started = spam_ground_time;
    auto spam_phase_start = std::chrono::steady_clock::now();
    auto spam_next_click = spam_phase_start;

    while (true)
    {

        try
        {
            if (!Driver || !Driver->Get_Handle())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            if (Globals::Settings::Safe_Mode)
            {
                Globals::Settings::VoidHide_Enabled = false;
                Globals::Settings::VoidSpam_Enabled = false;
                Globals::Settings::VoidHide_Key_Active.store(false);
                Globals::Settings::VoidSpam_Key_Active.store(false);
            }

            std::uint64_t prim = 0;
            const bool have_prim = Resolve_Prim(prim);

            // Force pull-out when a feature is turned off / unbound.
            if (!Globals::Settings::VoidHide_Enabled || Globals::Settings::VoidHide_Key <= 0)
            {
                hide_toggle = false;
                hide_prev = false;
                if (have_prim && hide_on)
                    Pull_Out(prim, hide_last, hide_have);
                hide_on = false;
            }

            if (!Globals::Settings::VoidSpam_Enabled || Globals::Settings::VoidSpam_Key <= 0)
            {
                spam_toggle = false;
                spam_prev = false;
                if (spam_gravity_active && spam_gravity_address)
                {
                    Driver->Write<float>(spam_gravity_address, spam_original_gravity);
                    spam_gravity_active = false;
                }
                if (!spam_noclip_restored)
                {
                    Restore_Local_Noclip(spam_collision_flags);
                    spam_noclip_restored = true;
                }
                if (have_prim && (spam_on || spam_waiting_ground))
                    Write_Teleport(prim, spam_last, spam_original_rotation);
                spam_on = false;
                spam_waiting_ground = false;
                spam_ground_set = false;
                spam_restoring = false;
                spam_attack_phase = false;
            }

            // Stuck in void while idle — yank back (covers toggle-off mid-void).
            if (have_prim && !hide_on && !spam_on)
            {
                const SDK::Vector3 cur = Read_Pos(prim);
                if (!Is_Real_Pos(cur))
                    Pull_Out(prim, hide_have ? hide_last : spam_last, hide_have || spam_have);
            }

            if (!Game_Focused())
            {
                if (have_prim)
                {
                    if (hide_on)
                        Pull_Out(prim, hide_last, hide_have);
                    if (spam_on || spam_waiting_ground)
                        Write_Teleport(prim, spam_last, spam_original_rotation);
                }
                if (spam_gravity_active && spam_gravity_address)
                {
                    Driver->Write<float>(spam_gravity_address, spam_original_gravity);
                    spam_gravity_active = false;
                }
                if (!spam_noclip_restored)
                {
                    Restore_Local_Noclip(spam_collision_flags);
                    spam_noclip_restored = true;
                }
                hide_on = false;
                spam_on = false;
                spam_waiting_ground = false;
                spam_ground_set = false;
                spam_restoring = false;
                spam_attack_phase = false;
                hide_prev = Key_Down(Globals::Settings::VoidHide_Key);
                spam_prev = Key_Down(Globals::Settings::VoidSpam_Key);
                if (Globals::Settings::VoidHide_Mode != 1 && !hide_prev)
                    hide_toggle = false;
                if (Globals::Settings::VoidSpam_Mode != 1 && !spam_prev)
                    spam_toggle = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                continue;
            }

            if (!have_prim && !Resolve_Prim(prim))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                continue;
            }

            // Sample surface position when idle.
            if (!hide_on && !spam_on)
            {
                const SDK::Vector3 cur = Read_Pos(prim);
                if (Is_Real_Pos(cur))
                {
                    hide_last = cur;
                    spam_last = cur;
                    hide_have = true;
                    spam_have = true;
                }
            }

            const bool want_hide = Want_Active(
                Globals::Settings::VoidHide_Enabled,
                Globals::Settings::VoidHide_Key,
                Globals::Settings::VoidHide_Mode,
                hide_toggle, hide_prev);

            const bool want_spam = Want_Active(
                Globals::Settings::VoidSpam_Enabled,
                Globals::Settings::VoidSpam_Key,
                Globals::Settings::VoidSpam_Mode,
                spam_toggle, spam_prev);

            // Obscyra-style setup: stand on the nearest floor, wait for grounded,
            // then lie sideways 5.5 studs below it with gravity and collisions disabled.
            if (want_spam)
            {
                const auto now = std::chrono::steady_clock::now();
                if (!spam_on && !spam_waiting_ground)
                {
                    spam_last = Read_Pos(prim);
                    spam_have = Is_Real_Pos(spam_last);
                    spam_original_rotation = Driver->Read<SDK::Matrix3>(
                        prim + Offsets::Primitive::Rotation);
                    spam_active_rotation = spam_original_rotation;
                    spam_waiting_ground = spam_have;
                    spam_ground_set = false;
                    spam_next_ground_search = now;
                }

                if (spam_waiting_ground && !spam_on && now >= spam_next_ground_search)
                {
                    SDK::Vector3 current_position = Read_Pos(prim);
                    if (!spam_ground_set && Find_Ground_Surface(current_position, spam_ground_position))
                    {
                        spam_ground_set = true;
                        spam_ground_time = now;
                    }
                    if (spam_ground_set)
                        Write_Teleport(prim, spam_ground_position, spam_original_rotation);

                    if (spam_ground_set &&
                        now - spam_ground_time >= std::chrono::milliseconds(150) &&
                        std::fabs(current_position.y - spam_ground_position.y) <= 2.5f &&
                        Local_Grounded())
                    {
                        spam_last = Read_Pos(prim);
                        spam_original_rotation = Driver->Read<SDK::Matrix3>(
                            prim + Offsets::Primitive::Rotation);
                        spam_active_rotation = Rotate_Sideways(spam_original_rotation);
                        spam_intermission_position = spam_last;
                        spam_intermission_position.y -= 5.5f;

                        if (Read_Gravity(spam_original_gravity, spam_gravity_address))
                        {
                            if (spam_original_gravity <= 0.f)
                                spam_original_gravity = 196.2f;
                            Driver->Write<float>(spam_gravity_address, 0.f);
                            spam_gravity_active = true;
                        }
                        spam_collision_flags.clear();
                        Set_Local_Noclip(true, spam_collision_flags);
                        spam_noclip_restored = false;
                        Write_Teleport(prim, spam_intermission_position, spam_active_rotation);
                        spam_waiting_ground = false;
                        spam_on = true;
                        spam_attack_phase = false;
                        spam_phase_start = now;
                        spam_next_click = now + std::chrono::milliseconds(100);
                    }
                    if (spam_ground_set && now - spam_ground_time > std::chrono::milliseconds(1500))
                        spam_ground_set = false;
                    spam_next_ground_search = now + std::chrono::milliseconds(100);
                }

                if (spam_on)
                {
                    const float interval_ms = std::clamp(
                        Globals::Settings::VoidSpam_Interval, 100.f, 5000.f);
                    const auto elapsed = now - spam_phase_start;

                    if (!spam_attack_phase &&
                        elapsed >= std::chrono::milliseconds(static_cast<int>(interval_ms)))
                    {
                        spam_attack_phase = true;
                        spam_phase_start = now;
                        spam_next_click = now + std::chrono::milliseconds(100);
                    }
                    else if (spam_attack_phase && elapsed >= std::chrono::milliseconds(300))
                    {
                        spam_attack_phase = false;
                        spam_phase_start = now;
                    }

                    if (spam_attack_phase)
                    {
                        SDK::Vector3 target_position{};
                        if (Get_Aim_Target_Position(target_position))
                        {
                            target_position.y += Globals::Settings::VoidSpam_Target_Height;
                            Write_Teleport(prim, target_position, spam_active_rotation);
                            if (now >= spam_next_click)
                            {
                                Emulate_Left_Click();
                                spam_next_click = now + std::chrono::milliseconds(50);
                            }
                        }
                    }
                    else
                    {
                        Write_Teleport(prim, spam_intermission_position, spam_active_rotation);
                    }
                }
                else if (!spam_waiting_ground)
                {
                    spam_waiting_ground = true;
                    spam_next_ground_search = now;
                }

                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            else if (spam_waiting_ground || spam_on)
            {
                const auto now = std::chrono::steady_clock::now();
                // Cancel setup or restore from the hidden phase. Restore physics first,
                // then repeatedly write the saved standing position until verified.
                if (spam_gravity_active && spam_gravity_address)
                {
                    Driver->Write<float>(spam_gravity_address, spam_original_gravity);
                    spam_gravity_active = false;
                }
                if (!spam_noclip_restored)
                {
                    Restore_Local_Noclip(spam_collision_flags);
                    spam_noclip_restored = true;
                }
                if (!spam_restoring)
                {
                    spam_restoring = true;
                    spam_restore_start = now;
                    spam_restore_started = now;
                    spam_return_stable = 0;
                }

                Write_Teleport(prim, spam_last, spam_original_rotation);
                const SDK::Vector3 actual = Read_Pos(prim);
                const SDK::Vector3 velocity = Driver->Read<SDK::Vector3>(
                    prim + Offsets::Primitive::AssemblyLinearVelocity);
                const bool position_ok = std::fabs(actual.x - spam_last.x) <= 2.f &&
                    std::fabs(actual.z - spam_last.z) <= 2.f &&
                    std::fabs(actual.y - spam_last.y) <= 3.5f;
                const bool velocity_ok = std::fabs(velocity.x) <= 1.5f &&
                    std::fabs(velocity.y) <= 1.5f && std::fabs(velocity.z) <= 1.5f;
                if (now - spam_restore_start >= std::chrono::milliseconds(500))
                {
                    if (position_ok && Local_Grounded() && velocity_ok)
                        ++spam_return_stable;
                    else
                        spam_return_stable = 0;
                    if (spam_return_stable >= 3 ||
                        (position_ok && now - spam_restore_started >= std::chrono::seconds(2)))
                    {
                        spam_on = false;
                        spam_waiting_ground = false;
                        spam_ground_set = false;
                        spam_restoring = false;
                        spam_attack_phase = false;
                        spam_have = false;
                        spam_return_stable = 0;
                    }
                    else
                    {
                        spam_restore_start = now;
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            else if (want_hide)
            {
                if (!hide_on)
                {
                    const SDK::Vector3 cur = Read_Pos(prim);
                    if (Is_Real_Pos(cur))
                    {
                        hide_last = cur;
                        hide_have = true;
                    }
                    hide_on = true;
                }

                for (int i = 0; i < 2500; ++i)
                {
                    if (!Still_Active(Globals::Settings::VoidHide_Enabled,
                            Globals::Settings::VoidHide_Key,
                            Globals::Settings::VoidHide_Mode,
                            hide_toggle))
                        break;
                    if (!Game_Focused())
                        break;
                    if (!Globals::Settings::VoidHide_Enabled)
                        break;
                    if ((i % 64) == 0 && !Resolve_Prim(prim))
                        break;

                    const SDK::Vector3 cur = Read_Pos(prim);
                    if (!std::isfinite(cur.x) || !std::isfinite(cur.y) || !std::isfinite(cur.z))
                        break;

                    Write_Pos(prim, SDK::Vector3{
                        cur.x + kPush,
                        cur.y + kPush,
                        cur.z + kPush
                    });
                }

                std::this_thread::sleep_for(std::chrono::milliseconds(8));
            }
            else if (hide_on)
            {
                Pull_Out(prim, hide_last, hide_have);
                hide_on = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            else
            {
                // Safety net: somehow in void with features off.
                if (!Globals::Settings::VoidHide_Enabled && !Globals::Settings::VoidSpam_Enabled)
                {
                    const SDK::Vector3 cur = Read_Pos(prim);
                    if (!Is_Real_Pos(cur))
                        Pull_Out(prim, hide_have ? hide_last : spam_last, hide_have || spam_have);
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
        }
        catch (...)
        {
            if (spam_gravity_active && spam_gravity_address)
            {
                Driver->Write<float>(spam_gravity_address, spam_original_gravity);
                spam_gravity_active = false;
            }
            if (!spam_noclip_restored)
            {
                Restore_Local_Noclip(spam_collision_flags);
                spam_noclip_restored = true;
            }
            std::uint64_t restore_primitive = 0;
            if (spam_on || spam_waiting_ground)
            {
                if (Resolve_Prim(restore_primitive))
                    Write_Teleport(restore_primitive, spam_last, spam_original_rotation);
            }
            hide_on = false;
            spam_on = false;
            spam_waiting_ground = false;
            spam_ground_set = false;
            spam_restoring = false;
            spam_attack_phase = false;
            hide_toggle = false;
            spam_toggle = false;
            Globals::Settings::VoidHide_Key_Active.store(false);
            Globals::Settings::VoidSpam_Key_Active.store(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        Globals::Settings::VoidHide_Key_Active.store(
            Globals::Settings::VoidHide_Enabled && hide_on);
        Globals::Settings::VoidSpam_Key_Active.store(
            Globals::Settings::VoidSpam_Enabled && spam_on);
    }
}
}

#pragma optimize("", on)
