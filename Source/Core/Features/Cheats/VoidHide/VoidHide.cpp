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

    void Write_Pos(std::uint64_t prim, const SDK::Vector3& pos)
    {
        if (!Ok_Ptr(prim) || !Driver || !Driver->Get_Handle())
            return;
        if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z))
            return;
        Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, pos);
    }

    void Write_Vel(std::uint64_t prim, const SDK::Vector3& vel)
    {
        if (!Ok_Ptr(prim) || !Driver || !Driver->Get_Handle())
            return;
        Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, vel);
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
                if (have_prim && spam_on)
                    Pull_Out(prim, spam_have ? spam_last : hide_last, spam_have || hide_have);
                spam_on = false;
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
                    if (spam_on)
                        Pull_Out(prim, spam_last, spam_have);
                }
                hide_on = false;
                spam_on = false;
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

            // Prefer void spam over plain hide when both held.
            if (want_spam)
            {
                if (!spam_on)
                {
                    const SDK::Vector3 cur = Read_Pos(prim);
                    if (Is_Real_Pos(cur))
                    {
                        spam_last = cur;
                        spam_have = true;
                    }
                    spam_on = true;
                }

                float speed = Globals::Settings::VoidSpam_Speed;
                if (speed < 1.f) speed = 1.f;
                if (speed > 100.f) speed = 100.f;
                const float span = 40.f * speed;
                const float t = (float)GetTickCount64() * 0.001f * (0.35f + speed * 0.12f);
                const int bursts = 12 + (int)(speed * 0.5f);

                for (int i = 0; i < bursts; ++i)
                {
                    if (!Still_Active(Globals::Settings::VoidSpam_Enabled,
                            Globals::Settings::VoidSpam_Key,
                            Globals::Settings::VoidSpam_Mode,
                            spam_toggle))
                        break;
                    if (!Game_Focused())
                        break;
                    if ((i % 8) == 0 && !Resolve_Prim(prim))
                        break;

                    const float u = t + i * 0.17f;
                    const SDK::Vector3 origin = spam_have ? spam_last : hide_last;
                    Write_Pos(prim, SDK::Vector3{
                        origin.x + std::sinf(u * 3.1f) * span + std::cosf(u * 1.1f) * span * 0.45f,
                        origin.y + kPush,
                        origin.z + std::cosf(u * 2.7f) * span + std::sinf(u * 1.4f) * span * 0.45f
                    });
                }

                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            }
            else if (spam_on)
            {
                Pull_Out(prim, spam_last, spam_have);
                spam_on = false;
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
            hide_on = false;
            spam_on = false;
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
