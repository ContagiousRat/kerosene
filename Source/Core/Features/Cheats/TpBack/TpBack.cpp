#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "TpBack.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "ImGui/imgui.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace TpBack
{
namespace
{
    std::atomic<bool> g_marker_set{ false };
    SDK::Vector3 g_marker_pos{};

    bool Key_Down(int vk)
    {
        const bool down = vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        return down;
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

    bool Read_Hrp_Pos(SDK::Vector3& out)
    {
        const std::uint64_t hrp = Resolve_Hrp();
        if (!hrp || !Driver)
        {
            return false;
        }
        const std::uint64_t prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
        if (!prim)
        {
            return false;
        }
        out = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
        return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z);
    }

    void Teleport_To(const SDK::Vector3& target)
    {
        const std::uint64_t hrp = Resolve_Hrp();
        if (!hrp || !Driver)
        {
            return;
        }
        const std::uint64_t prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
        if (!prim)
        {
            return;
        }

        SDK::Vector3 dest = target;
        const SDK::Vector3 zero{ 0.f, 0.f, 0.f };
        // Light burst — 10k write spam freezes the client/driver.
        for (int i = 0; i < 24; ++i)
        {
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, dest);
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
        }
    }

    ImU32 Marker_Color()
    {
        const float* c = Globals::Visuals::Colors::CircleESP;
        const int a = (int)(std::max)(0.f, (std::min)(1.f, c[3]) * 255.f);
        return IM_COL32(
            (int)(c[0] * 255.f),
            (int)(c[1] * 255.f),
            (int)(c[2] * 255.f),
            a > 30 ? a : 230);
    }

    // Circle-ESP style upright ring around the waypoint (world-space).
    void Draw_Waypoint_Circle(ImDrawList* draw, const SDK::Vector3& pos)
    {
        if (!draw || !Globals::VisualEngine.Address)
        {
            return;
        }

        const float radius = 2.4f;
        const float y0 = pos.y - 0.05f;
        const float y1 = pos.y + 4.2f;
        const float cx = pos.x;
        const float cz = pos.z;
        const ImU32 col = Marker_Color();
        constexpr int kSeg = 28;

        auto Project = [&](float x, float y, float z, ImVec2& out) -> bool
        {
            const SDK::Vector2 sp = Globals::VisualEngine.World_To_Screen(SDK::Vector3{ x, y, z });
            if (sp.x < 0.f || sp.y < 0.f)
                return false;
            out = ImVec2(sp.x, sp.y);
            return true;
        };

        // Ground ring
        ImVec2 prev{};
        bool have_prev = false;
        for (int i = 0; i <= kSeg; ++i)
        {
            const float a = (6.2831853f * (float)i) / (float)kSeg;
            ImVec2 p{};
            if (!Project(cx + std::cos(a) * radius, y0, cz + std::sin(a) * radius, p))
            {
                have_prev = false;
                continue;
            }
            if (have_prev)
                draw->AddLine(prev, p, col, 1.6f);
            prev = p;
            have_prev = true;
        }

        // Top ring
        have_prev = false;
        for (int i = 0; i <= kSeg; ++i)
        {
            const float a = (6.2831853f * (float)i) / (float)kSeg;
            ImVec2 p{};
            if (!Project(cx + std::cos(a) * radius, y1, cz + std::sin(a) * radius, p))
            {
                have_prev = false;
                continue;
            }
            if (have_prev)
                draw->AddLine(prev, p, col, 1.35f);
            prev = p;
            have_prev = true;
        }

        // Vertical pillars
        for (int i = 0; i < 4; ++i)
        {
            const float a = (6.2831853f * (float)i) / 4.f;
            const float x = cx + std::cos(a) * radius;
            const float z = cz + std::sin(a) * radius;
            ImVec2 a0{}, a1{};
            if (Project(x, y0, z, a0) && Project(x, y1, z, a1))
                draw->AddLine(a0, a1, col, 1.35f);
        }

        // Soft center marker
        ImVec2 mid{};
        if (Project(cx, pos.y + 2.1f, cz, mid))
        {
            draw->AddCircleFilled(mid, 3.f, col);
            draw->AddCircle(mid, 6.f, col, 0, 1.2f);
        }
    }
}

void RunService()
{
    bool key_prev = false;

    while (true)
    {

        try
        {
            if (!Globals::Settings::TpBack_Enabled || !Driver || !Driver->Get_Handle())
            {
                key_prev = false;
                Globals::Settings::TpBack_Key_Active.store(false);
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }

            const int mode = Globals::Settings::TpBack_Mode;
            const int key = Globals::Settings::TpBack_Key;
            const bool down = (key != 0) && Key_Down(key);
            Globals::Settings::TpBack_Key_Active.store(
                mode == 2 || (key != 0 && down) ||
                g_marker_set.load(std::memory_order_relaxed));

            const bool refresh_marker = (mode == 2) || (mode == 1 && down);
            if (refresh_marker)
            {
                SDK::Vector3 pos{};
                if (Read_Hrp_Pos(pos))
                {
                    g_marker_pos = pos;
                    g_marker_set.store(true, std::memory_order_relaxed);
                }
            }
            else if (mode == 0 && key != 0 && down && !key_prev)
            {
                // Toggle (press): set / teleport on edge.
                if (!g_marker_set.load(std::memory_order_relaxed))
                {
                    SDK::Vector3 pos{};
                    if (Read_Hrp_Pos(pos))
                    {
                        g_marker_pos = pos;
                        g_marker_set.store(true, std::memory_order_relaxed);
                    }
                }
                else if (Globals::Settings::TpBack_Teleport)
                {
                    Teleport_To(g_marker_pos);
                    if (Globals::Settings::TpBack_Auto_Clear)
                        g_marker_set.store(false, std::memory_order_relaxed);
                }
                else
                {
                    SDK::Vector3 pos{};
                    if (Read_Hrp_Pos(pos))
                    {
                        g_marker_pos = pos;
                        g_marker_set.store(true, std::memory_order_relaxed);
                    }
                }
            }
            key_prev = down;
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void OnRenderFrame()
{
    if (!Globals::Settings::TpBack_Enabled ||
        !Globals::Settings::TpBack_Show_Marker ||
        !g_marker_set.load(std::memory_order_relaxed) ||
        !Globals::VisualEngine.Address)
    {
        return;
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (draw)
        Draw_Waypoint_Circle(draw, g_marker_pos);
}
}

#pragma optimize("", on)
