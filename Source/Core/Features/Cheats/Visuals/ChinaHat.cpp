#define NOMINMAX
#include "ChinaHat.h"
#include "Core/WebAuth/skStr.h"
#include "Globals.hxx"
#include "Core/Features/Cache/Cache.h"
#include "Core/Graphics/Graphics.h"
#include "Engine/Engine.h"
#include <ImGui/imgui.h>
#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <unordered_map>

#pragma optimize("", off)

extern std::unique_ptr<Graphics> Graphic;

namespace {

    constexpr int kSegments = 32;
    constexpr float kHatHeight = 0.85f;
    constexpr float kHatRadius = 1.05f;
    constexpr float kMaxDist = 500.f;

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

    struct ViewCtx
    {
        SDK::Matrix4 vm{};
        SDK::Vector2 dims{};
        float view_l = 0.f;
        float view_t = 0.f;
        bool ok = false;
    };

    ViewCtx Build_View()
    {
        ViewCtx ctx{};
        if (!Globals::VisualEngine.Address)
            return ctx;

        ctx.vm = Globals::VisualEngine.Get_ViewMatrix();
        for (int i = 0; i < 16; ++i)
        {
            if (!std::isfinite(ctx.vm.data[i]))
                return ctx;
        }
        if (std::fabs(ctx.vm.data[12]) < 1e-5f && std::fabs(ctx.vm.data[13]) < 1e-5f &&
            std::fabs(ctx.vm.data[14]) < 1e-5f && std::fabs(ctx.vm.data[15] - 1.0f) < 1e-3f)
            return ctx;

        ctx.dims = Globals::VisualEngine.Get_Dimensions();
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
                    ctx.dims = { w, h };
                    POINT o{ 0, 0 };
                    if (ClientToScreen(roblox, &o))
                    {
                        ctx.view_l = float(o.x);
                        ctx.view_t = float(o.y);
                    }
                }
            }
        }
        ctx.ok = ctx.dims.x > 1.f && ctx.dims.y > 1.f;
        return ctx;
    }

    bool Project(const ViewCtx& ctx, const SDK::Vector3& world, ImVec2& out)
    {
        SDK::Vector4 q;
        q.x = world.x * ctx.vm.data[0] + world.y * ctx.vm.data[1] + world.z * ctx.vm.data[2] + ctx.vm.data[3];
        q.y = world.x * ctx.vm.data[4] + world.y * ctx.vm.data[5] + world.z * ctx.vm.data[6] + ctx.vm.data[7];
        q.z = world.x * ctx.vm.data[8] + world.y * ctx.vm.data[9] + world.z * ctx.vm.data[10] + ctx.vm.data[11];
        q.w = world.x * ctx.vm.data[12] + world.y * ctx.vm.data[13] + world.z * ctx.vm.data[14] + ctx.vm.data[15];
        if (q.w < 0.15f)
            return false;
        const float inv = 1.f / q.w;
        out.x = ctx.view_l + (ctx.dims.x * 0.5f * q.x * inv) + (ctx.dims.x * 0.5f);
        out.y = ctx.view_t + (-(ctx.dims.y * 0.5f * q.y * inv) + (ctx.dims.y * 0.5f));
        return std::isfinite(out.x) && std::isfinite(out.y);
    }

    bool Read_Head(const SDK::Player& player, SDK::Vector3& out)
    {
        if (!player.Head.Address)
            return false;

        {
            std::shared_ptr<const std::unordered_map<std::uintptr_t, Cache::Quick_Prim>> quick;
            {
                std::lock_guard<std::mutex> lock(Cache::Quick_Mutex);
                quick = Cache::Quick_Map;
            }
            if (quick)
            {
                const auto it = quick->find(player.Head.Address);
                if (it != quick->end())
                {
                    out = it->second.Position;
                    if (std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z))
                        return (std::fabs(out.x) + std::fabs(out.y) + std::fabs(out.z)) > 0.01f;
                }
            }
        }

        SDK::Part head(player.Head.Address);
        out = head.Get_PartPosition();
        return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z)
            && (std::fabs(out.x) + std::fabs(out.y) + std::fabs(out.z)) > 0.01f;
    }

    void Rainbow(float t, float& r, float& g, float& b)
    {
        const float hue = std::fmod(t, 1.f);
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

    ImU32 Hat_Color(float alpha_mul, float rainbow_t)
    {
        float r = Globals::Visuals::Colors::ChinaHat[0];
        float g = Globals::Visuals::Colors::ChinaHat[1];
        float b = Globals::Visuals::Colors::ChinaHat[2];
        if (Globals::Visuals::ChinaHat_Rainbow)
            Rainbow(rainbow_t + (float)ImGui::GetTime() * 0.25f, r, g, b);
        const int a = (int)(Globals::Visuals::Colors::ChinaHat[3] * alpha_mul * 255.f);
        return IM_COL32((int)(r * 255.f), (int)(g * 255.f), (int)(b * 255.f),
            (std::max)(0, (std::min)(255, a)));
    }

    void Draw_Hat(ImDrawList* draw, const ViewCtx& ctx, const SDK::Vector3& head_pos)
    {
        const SDK::Vector3 apex{
            head_pos.x,
            head_pos.y + kHatHeight + 0.12f,
            head_pos.z
        };

        ImVec2 apex_screen{};
        if (!Project(ctx, apex, apex_screen))
            return;

        ImVec2 base_screen[kSegments];
        int valid = 0;
        for (int i = 0; i < kSegments; ++i)
        {
            const float angle = (2.0f * 3.14159265f * (float)i) / (float)kSegments;
            const SDK::Vector3 pt{
                head_pos.x + kHatRadius * cosf(angle),
                head_pos.y + 0.15f,
                head_pos.z + kHatRadius * sinf(angle)
            };
            if (!Project(ctx, pt, base_screen[i]))
                return; 
            ++valid;
        }
        if (valid < kSegments)
            return;

        const unsigned old_flags = draw->Flags;
        draw->Flags |= ImDrawListFlags_AntiAliasedFill | ImDrawListFlags_AntiAliasedLines;

        for (int i = 0; i < kSegments; ++i)
        {
            const int next = (i + 1) % kSegments;
            const float t = (float)i / (float)kSegments;
            draw->AddTriangleFilled(
                apex_screen,
                base_screen[i],
                base_screen[next],
                Hat_Color(0.45f, t));
        }

        
        for (int i = 0; i < kSegments; ++i)
        {
            const int next = (i + 1) % kSegments;
            draw->AddLine(base_screen[i], base_screen[next], Hat_Color(0.85f, (float)i / kSegments), 1.4f);
            draw->AddLine(apex_screen, base_screen[i], Hat_Color(0.35f, (float)i / kSegments), 1.0f);
        }

        draw->Flags = old_flags;
    }
}

void ChinaHat::RunService()
{

    if (!Globals::Visuals::ChinaHat)
    {
        return;
    }
    if (!Is_Roblox_Focused() || Globals::VisualEngine.Address == 0)
    {
        return;
    }

    const ViewCtx ctx = Build_View();
    if (!ctx.ok)
    {
        return;
    }

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!draw)
    {
        return;
    }

    const auto& local = Globals::LocalPlayer;
    const std::uint64_t local_char = local.Character.Address;

    const auto snapshot = Globals::Player_Cache.get();
    if (snapshot)
    {
        for (const auto& player : *snapshot)
        {
            if (!player.Character.Address || !player.Head.Address)
                continue;
            if (local_char && player.Character.Address == local_char)
                continue;
            if (player.Distance > kMaxDist)
                continue;
            if (Globals::Is_Whitelisted(player))
                continue;
            if (Globals::Has_Manual_Targets() && !Globals::Is_Manual_Target(player))
                continue;

            SDK::Vector3 head{};
            if (!Read_Head(player, head))
                continue;
            Draw_Hat(draw, ctx, head);
        }
    }

    
    if (local.Head.Address)
    {
        SDK::Vector3 head{};
        if (Read_Head(local, head))
            Draw_Hat(draw, ctx, head);
    }

}

#pragma optimize("", on)
