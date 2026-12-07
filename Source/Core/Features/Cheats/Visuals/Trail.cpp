#include "Trail.h"
#include "Core/WebAuth/skStr.h"
#include "Globals.hxx"
#include "Core/Graphics/Graphics.h"
#include "Engine/Engine.h"
#include <ImGui/imgui.h>
#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <mutex>

#pragma optimize("", off)

extern std::unique_ptr<Graphics> Graphic;

namespace {

    struct TrailPoint
    {
        SDK::Vector3 world{};
        std::chrono::steady_clock::time_point time{};
    };

    std::deque<TrailPoint> g_points;
    std::mutex g_mutex;
    bool g_toggle_on = false;
    bool g_key_prev = false;
    int g_last_follow_part = -1;

    bool Key_Down(int vk)
    {
        return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
    }

    bool Is_Roblox_Focused()
    {
        static HWND roblox_hwnd = nullptr;
        static auto last_check = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        if (!roblox_hwnd || (now - last_check) > std::chrono::milliseconds(500))
        {
            const std::string roblox_title = XS("Roblox");
            roblox_hwnd = FindWindowA(nullptr, roblox_title.c_str());
            last_check = now;
        }
        const HWND Fg = GetForegroundWindow();
        if (Graphic && Graphic->Detail && Fg == Graphic->Detail->Window)
            return true;
        return roblox_hwnd && Fg == roblox_hwnd;
    }

    bool Trail_Active()
    {
        if (!Globals::Visuals::Trail)
        {
            Globals::Visuals::Trail_Key_Active.store(false);
            g_toggle_on = false;
            return false;
        }

        const int key = Globals::Visuals::Trail_Key;
        const int mode = Globals::Visuals::Trail_Mode;
        const bool down = Key_Down(key);
        bool key_active = true;

        if (key > 0)
        {
            if (mode == 0) 
            {
                if (down && !g_key_prev)
                    g_toggle_on = !g_toggle_on;
                key_active = g_toggle_on;
            }
            else if (mode == 1) 
            {
                key_active = down;
            }
            else
            {
                key_active = true;
            }
        }
        g_key_prev = down;
        Globals::Visuals::Trail_Key_Active.store(key_active);
        return key_active;
    }

    bool Valid_Pos(const SDK::Vector3& p)
    {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)
            && (std::fabs(p.x) + std::fabs(p.y) + std::fabs(p.z)) > 0.01f;
    }

    std::uintptr_t Follow_Part_Address(int part)
    {
        const auto& lp = Globals::LocalPlayer;
        switch (part)
        {
        case 0:  return lp.HumanoidRootPart.Address;
        case 1:  return lp.Head.Address;
        case 2:  return lp.UpperTorso.Address ? lp.UpperTorso.Address : lp.Torso.Address;
        case 3:  return lp.LowerTorso.Address ? lp.LowerTorso.Address : lp.Torso.Address;
        case 4:  return lp.Torso.Address ? lp.Torso.Address : lp.UpperTorso.Address;
        case 5:  return lp.LeftHand.Address;
        case 6:  return lp.RightHand.Address;
        case 7:  return lp.LeftFoot.Address ? lp.LeftFoot.Address : lp.LeftLeg.Address;
        case 8:  return lp.RightFoot.Address ? lp.RightFoot.Address : lp.RightLeg.Address;
        case 9:  return lp.LeftUpperArm.Address ? lp.LeftUpperArm.Address : lp.LeftArm.Address;
        case 10: return lp.RightUpperArm.Address ? lp.RightUpperArm.Address : lp.RightArm.Address;
        case 11: return lp.LeftLowerArm.Address ? lp.LeftLowerArm.Address : lp.LeftArm.Address;
        case 12: return lp.RightLowerArm.Address ? lp.RightLowerArm.Address : lp.RightArm.Address;
        case 13: return lp.LeftUpperLeg.Address ? lp.LeftUpperLeg.Address : lp.LeftLeg.Address;
        case 14: return lp.RightUpperLeg.Address ? lp.RightUpperLeg.Address : lp.RightLeg.Address;
        case 15: return lp.LeftLowerLeg.Address ? lp.LeftLowerLeg.Address : lp.LeftLeg.Address;
        case 16: return lp.RightLowerLeg.Address ? lp.RightLowerLeg.Address : lp.RightLeg.Address;
        case 17: return lp.LeftArm.Address;
        case 18: return lp.RightArm.Address;
        case 19: return lp.LeftLeg.Address;
        case 20: return lp.RightLeg.Address;
        default: return lp.HumanoidRootPart.Address;
        }
    }

    bool Read_Follow_Pos(SDK::Vector3& out)
    {
        std::uintptr_t addr = Follow_Part_Address(Globals::Visuals::Trail_Follow_Part);
        if (!addr)
            addr = Globals::LocalPlayer.HumanoidRootPart.Address;
        if (!addr)
            return false;

        SDK::Part part(addr);
        out = part.Get_PartPosition();
        if (Valid_Pos(out))
            return true;

        out = part.Get_Position();
        return Valid_Pos(out);
    }

    SDK::Vector2 Project(const SDK::Matrix4& vm, float view_l, float view_t,
        const SDK::Vector2& dims, const SDK::Vector3& world)
    {
        SDK::Vector4 q;
        q.x = world.x * vm.data[0] + world.y * vm.data[1] + world.z * vm.data[2] + vm.data[3];
        q.y = world.x * vm.data[4] + world.y * vm.data[5] + world.z * vm.data[6] + vm.data[7];
        q.z = world.x * vm.data[8] + world.y * vm.data[9] + world.z * vm.data[10] + vm.data[11];
        q.w = world.x * vm.data[12] + world.y * vm.data[13] + world.z * vm.data[14] + vm.data[15];
        if (q.w < 0.1f)
            return { -1.f, -1.f };
        const float inv = 1.f / q.w;
        return {
            view_l + (dims.x * 0.5f * q.x * inv) + (dims.x * 0.5f),
            view_t + (-(dims.y * 0.5f * q.y * inv) + (dims.y * 0.5f)),
        };
    }

    bool Offscreen_Sentinel(const SDK::Vector2& s)
    {
        return s.x < 0.f && s.y < 0.f;
    }

    void Trail_Rgb(float t01, float& r, float& g, float& b)
    {
        r = Globals::Visuals::Colors::Trail[0];
        g = Globals::Visuals::Colors::Trail[1];
        b = Globals::Visuals::Colors::Trail[2];
        if (!Globals::Visuals::Trail_Rainbow)
            return;

        const float hue = std::fmod(t01 * 3.f + (float)ImGui::GetTime() * 0.35f, 1.f);
        const float h6 = hue * 6.f;
        const int i = (int)h6;
        const float f = h6 - (float)i;
        const float q = 1.f - f;
        switch (i % 6)
        {
        case 0: r = 1.f; g = f; b = 0.f; break;
        case 1: r = q; g = 1.f; b = 0.f; break;
        case 2: r = 0.f; g = 1.f; b = f; break;
        case 3: r = 0.f; g = q; b = 1.f; break;
        case 4: r = f; g = 0.f; b = 1.f; break;
        default: r = 1.f; g = 0.f; b = q; break;
        }
    }

    ImU32 Trail_Color(float t01, float alpha)
    {
        float r, g, b;
        Trail_Rgb(t01, r, g, b);
        const int a = (int)(alpha * Globals::Visuals::Colors::Trail[3] * 255.f);
        return IM_COL32((int)(r * 255.f), (int)(g * 255.f), (int)(b * 255.f), (std::max)(0, (std::min)(255, a)));
    }
}

void Trail::RunService()
{

    if (!Trail_Active())
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_points.clear();
        g_last_follow_part = -1;
        return;
    }

    if (Globals::VisualEngine.Address == 0 || !Is_Roblox_Focused())
    {
        return;
    }

    const int follow = Globals::Visuals::Trail_Follow_Part;
    if (follow != g_last_follow_part)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_points.clear();
        g_last_follow_part = follow;
    }

    const auto now = std::chrono::steady_clock::now();
    const float duration = (std::max)(0.2f, Globals::Visuals::Trail_Duration);
    const float min_dist = (std::max)(0.05f, Globals::Visuals::Trail_Min_Distance);
    const float min_dist_sq = min_dist * min_dist;

    SDK::Vector3 pos{};
    const bool have_pos = Read_Follow_Pos(pos);

    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (have_pos)
        {
            bool push = g_points.empty();
            if (!push)
            {
                const auto& last = g_points.back().world;
                const float dx = pos.x - last.x, dy = pos.y - last.y, dz = pos.z - last.z;
                push = (dx * dx + dy * dy + dz * dz) >= min_dist_sq;
            }
            if (push)
                g_points.push_back({ pos, now });
        }

        const auto cutoff = now - std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<float>(duration));
        while (!g_points.empty() && g_points.front().time < cutoff)
            g_points.pop_front();
    }

    std::deque<TrailPoint> copy;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        copy = g_points;
    }
    if (copy.size() < 2)
    {
        return;
    }

    const SDK::Matrix4 vm = Globals::VisualEngine.Get_ViewMatrix();
    bool matrix_ok = true;
    for (int i = 0; i < 16; ++i)
    {
        if (!std::isfinite(vm.data[i])) { matrix_ok = false; break; }
    }
    if (matrix_ok && std::fabs(vm.data[12]) < 1e-5f && std::fabs(vm.data[13]) < 1e-5f &&
        std::fabs(vm.data[14]) < 1e-5f && std::fabs(vm.data[15] - 1.0f) < 1e-3f)
        matrix_ok = false;
    if (!matrix_ok)
    {
        return;
    }

    SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
    float view_l = 0.f, view_t = 0.f;
    const std::string roblox_title = XS("Roblox");
    if (HWND roblox = FindWindowA(nullptr, roblox_title.c_str()))
    {
        RECT rc{};
        if (GetClientRect(roblox, &rc))
        {
            const float w = float(rc.right - rc.left);
            const float h = float(rc.bottom - rc.top);
            if (w > 100.f && h > 100.f)
            {
                dims = { w, h };
                POINT o{ 0, 0 };
                if (ClientToScreen(roblox, &o))
                {
                    view_l = float(o.x);
                    view_t = float(o.y);
                }
            }
        }
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const float thickness = (std::max)(0.5f, Globals::Visuals::Trail_Thickness);
    const bool fade = Globals::Visuals::Trail_Fade;
    const bool glow = Globals::Visuals::Trail_Glow;
    const float dur_ms = duration * 1000.f;

    const unsigned old_flags = draw->Flags;
    if (glow)
        draw->Flags |= ImDrawListFlags_AntiAliasedLines;

    for (size_t i = 1; i < copy.size(); ++i)
    {
        const auto& a = copy[i - 1];
        const auto& b = copy[i];
        const SDK::Vector2 sa = Project(vm, view_l, view_t, dims, a.world);
        const SDK::Vector2 sb = Project(vm, view_l, view_t, dims, b.world);
        if (Offscreen_Sentinel(sa) || Offscreen_Sentinel(sb))
            continue;

        float alpha = 1.f;
        if (fade)
        {
            const float age_ms = (float)std::chrono::duration_cast<std::chrono::milliseconds>(now - a.time).count();
            alpha = 1.f - (age_ms / dur_ms);
            if (alpha < 0.05f)
                continue;
        }

        const float t01 = (float)i / (float)copy.size();
        const ImVec2 p0(sa.x, sa.y), p1(sb.x, sb.y);

        if (glow)
        {
            static constexpr float kGlowScale[3] = { 4.5f, 2.8f, 1.7f };
            static constexpr float kGlowAlpha[3] = { 0.10f, 0.18f, 0.28f };
            for (int g = 0; g < 3; ++g)
            {
                draw->AddLine(p0, p1, Trail_Color(t01, alpha * kGlowAlpha[g]),
                    thickness * kGlowScale[g]);
            }
        }

        draw->AddLine(p0, p1, Trail_Color(t01, alpha), thickness);
    }

    draw->Flags = old_flags;

}

#pragma optimize("", on)
