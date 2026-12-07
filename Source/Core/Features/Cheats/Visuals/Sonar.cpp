#define NOMINMAX
#include "Sonar.h"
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
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#pragma optimize("", off)

extern std::unique_ptr<Graphics> Graphic;

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace Sonar
{
    namespace
    {
        bool Read_Hrp(const SDK::Player& player, SDK::Vector3& out)
        {
            if (!player.HumanoidRootPart.Address)
                return false;

            {
                std::shared_ptr<const std::unordered_map<std::uintptr_t, Cache::Quick_Prim>> quick;
                {
                    std::lock_guard<std::mutex> lock(Cache::Quick_Mutex);
                    quick = Cache::Quick_Map;
                }
                if (quick)
                {
                    const auto it = quick->find(player.HumanoidRootPart.Address);
                    if (it != quick->end())
                    {
                        out = it->second.Position;
                        if (std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z))
                            return (std::fabs(out.x) + std::fabs(out.y) + std::fabs(out.z)) > 0.01f;
                    }
                }
            }

            SDK::Part hrp(player.HumanoidRootPart.Address);
            out = hrp.Get_PartPosition();
            return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z)
                && (std::fabs(out.x) + std::fabs(out.y) + std::fabs(out.z)) > 0.01f;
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
            if (q.w < 0.1f)
                return false;
            const float inv = 1.f / q.w;
            out.x = ctx.view_l + (ctx.dims.x * 0.5f * q.x * inv) + (ctx.dims.x * 0.5f);
            out.y = ctx.view_t + (-(ctx.dims.y * 0.5f * q.y * inv) + (ctx.dims.y * 0.5f));
            return std::isfinite(out.x) && std::isfinite(out.y);
        }
    }

    void RunService()
    {

        if (!Globals::Visuals::Sonar)
        {
            return;
        }

        const ViewCtx ctx = Build_View();
        if (!ctx.ok)
        {
            return;
        }

        SDK::Vector3 humanoid_pos{};
        if (!Read_Hrp(Globals::LocalPlayer, humanoid_pos))
        {
            return;
        }

        ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
        if (!draw_list)
        {
            return;
        }

        static auto start_time = std::chrono::steady_clock::now();
        const auto current_time = std::chrono::steady_clock::now();
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(current_time - start_time).count();
        const float time_seconds = elapsed / 1000.f;

        static std::map<std::string, float> player_dot_times;
        static float last_scan_cycle = 0.f;

        const float scan_cycle = fmodf(time_seconds * 0.8f, 1.f);
        if (scan_cycle < last_scan_cycle && scan_cycle < 0.1f)
            player_dot_times.clear();
        last_scan_cycle = scan_cycle;

        const float expansion_progress = fmodf(time_seconds * 0.8f, 1.f);
        const float current_radius = expansion_progress * Globals::Visuals::Sonar_Range;
        const float circle_alpha = 0.9f * (1.f - expansion_progress);

        const ImColor circle_color(
            Globals::Visuals::Colors::Sonar[0],
            Globals::Visuals::Colors::Sonar[1],
            Globals::Visuals::Colors::Sonar[2],
            Globals::Visuals::Colors::Sonar[3] * circle_alpha);

        ImVec2 center_screen{};
        if (!Project(ctx, humanoid_pos, center_screen))
            return;
        (void)center_screen;

        constexpr int num_segments = 64;
        std::vector<ImVec2> screen_points;
        screen_points.reserve(num_segments + 1);

        for (int i = 0; i <= num_segments; i++)
        {
            const float angle = (float)(2.0 * M_PI * i) / (float)num_segments;
            const SDK::Vector3 circle_point_3d(
                humanoid_pos.x + cosf(angle) * current_radius,
                humanoid_pos.y,
                humanoid_pos.z + sinf(angle) * current_radius);

            ImVec2 screen_point{};
            if (!Project(ctx, circle_point_3d, screen_point))
                continue;

            if (screen_point.x > ctx.view_l - 1000.f &&
                screen_point.x < ctx.view_l + ctx.dims.x + 1000.f &&
                screen_point.y > ctx.view_t - 1000.f &&
                screen_point.y < ctx.view_t + ctx.dims.y + 1000.f)
            {
                screen_points.push_back(screen_point);
            }
        }

        if (screen_points.size() >= 8)
        {
            const float thick = Globals::Visuals::Sonar_Thickness * (1.f + expansion_progress * 0.3f);
            for (size_t i = 0; i + 1 < screen_points.size(); i++)
            {
                const float dx = screen_points[i + 1].x - screen_points[i].x;
                const float dy = screen_points[i + 1].y - screen_points[i].y;
                const float distance = sqrtf(dx * dx + dy * dy);
                if (distance < 500.f)
                    draw_list->AddLine(screen_points[i], screen_points[i + 1], circle_color, thick);
            }

            if (screen_points.size() > 2)
            {
                const float dx = screen_points.front().x - screen_points.back().x;
                const float dy = screen_points.front().y - screen_points.back().y;
                const float distance = sqrtf(dx * dx + dy * dy);
                if (distance < 500.f)
                    draw_list->AddLine(screen_points.back(), screen_points.front(), circle_color, thick);
            }
        }

        auto cache = Globals::Player_Cache.get();
        if (!cache)
            return;

        for (const auto& player : *cache)
        {
            if (player.Local_Player)
                continue;
            if (player.Name == Globals::LocalPlayer.Name)
                continue;
            if (!Globals::Player_Targetable(player))
                continue;

            SDK::Vector3 player_pos{};
            if (!Read_Hrp(player, player_pos))
                continue;

            const SDK::Vector3 delta = player_pos - humanoid_pos;
            const float distance = delta.magnitude();
            if (distance > Globals::Visuals::Sonar_Range)
                continue;

            const float distance_to_wave = fabsf(distance - current_radius);
            if (distance_to_wave > 25.f)
                continue;

            ImVec2 screen_pos{};
            if (!Project(ctx, player_pos, screen_pos))
                continue;

            if (screen_pos.x < ctx.view_l || screen_pos.x > ctx.view_l + ctx.dims.x ||
                screen_pos.y < ctx.view_t || screen_pos.y > ctx.view_t + ctx.dims.y)
                continue;

            if (player_dot_times.find(player.Name) == player_dot_times.end())
                player_dot_times[player.Name] = time_seconds;

            float fade_factor = 1.f - (distance_to_wave / 25.f);
            fade_factor = (std::max)(0.f, (std::min)(1.f, fade_factor));
            const float dot_alpha = 0.9f * fade_factor;

            const ImColor glow_color(
                Globals::Visuals::Colors::Sonar_Dot[0],
                Globals::Visuals::Colors::Sonar_Dot[1],
                Globals::Visuals::Colors::Sonar_Dot[2],
                (Globals::Visuals::Colors::Sonar_Dot[3] * dot_alpha) * 0.3f);
            draw_list->AddCircleFilled(screen_pos, 8.f, glow_color);

            const ImColor middle_glow(
                Globals::Visuals::Colors::Sonar_Dot[0],
                Globals::Visuals::Colors::Sonar_Dot[1],
                Globals::Visuals::Colors::Sonar_Dot[2],
                (Globals::Visuals::Colors::Sonar_Dot[3] * dot_alpha) * 0.6f);
            draw_list->AddCircleFilled(screen_pos, 5.f, middle_glow);

            const ImColor core_dot(
                Globals::Visuals::Colors::Sonar_Dot[0],
                Globals::Visuals::Colors::Sonar_Dot[1],
                Globals::Visuals::Colors::Sonar_Dot[2],
                Globals::Visuals::Colors::Sonar_Dot[3] * dot_alpha);
            draw_list->AddCircleFilled(screen_pos, 3.f, core_dot);
        }

    }
}

#pragma optimize("", on)
