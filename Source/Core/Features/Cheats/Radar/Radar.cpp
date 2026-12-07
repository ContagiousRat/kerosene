#include "Radar.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Features/Cheats/WallCheck/MapParser.h"
#include "../../../../Driver/Driver.h"
#include "ImGui/imgui.h"


#pragma optimize("", off)

namespace Radar
{
    namespace
    {
        SDK::Vector3 Col(const SDK::Matrix3& m, int i)
        {
            const SDK::Vector3 out{ m.data[i], m.data[i + 3], m.data[i + 6] };
            return out;
        }

        SDK::Vector3 Norm(const SDK::Vector3& v)
        {
            SDK::Vector3 out{};
            const float len = v.magnitude();
            if (len > 1e-6f && std::isfinite(len))
                out = v / len;
            return out;
        }

        
        void Flat_Basis(const SDK::Matrix3& rot, SDK::Vector3& right_out, SDK::Vector3& fwd_out)
        {
            SDK::Vector3 fwd = Col(rot, 2);
            fwd = SDK::Vector3{ -fwd.x, 0.f, -fwd.z };
            fwd = Norm(fwd);
            if (fwd.magnitude() <= 1e-4f)
                fwd = SDK::Vector3{ 0.f, 0.f, -1.f };

            SDK::Vector3 right = Col(rot, 0);
            right = SDK::Vector3{ right.x, 0.f, right.z };
            right = Norm(right);
            
            if (right.magnitude() <= 1e-4f)
                right = SDK::Vector3{ fwd.z, 0.f, -fwd.x };

            right_out = right;
            fwd_out = fwd;
        }

        bool Live_Part_Pos(std::uintptr_t part_addr, SDK::Vector3& out)
        {
            if (!part_addr || !Driver || !Driver->Get_Handle())
                return false;
            const std::uintptr_t prim =
                Driver->Read<std::uintptr_t>(part_addr + Offsets::BasePart::Primitive);
            if (!prim)
                return false;
            out = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
            return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.z)
                && (out.x != 0.f || out.y != 0.f || out.z != 0.f);
        }

        bool Snapshot_Pos(const SDK::Player& player, SDK::Vector3& out)
        {
            // Live HRP/Head first — Cached_Prims alone was why radar looked dead.
            if (Live_Part_Pos(player.HumanoidRootPart.Address, out)
                || Live_Part_Pos(player.Head.Address, out)
                || Live_Part_Pos(player.UpperTorso.Address, out)
                || Live_Part_Pos(player.Torso.Address, out))
            {
                return true;
            }

            static std::string kNames_s[] = { XS("HumanoidRootPart"), XS("Head"), XS("UpperTorso"), XS("Torso"), XS("LowerTorso") }; static const char* kNames[] = { kNames_s[0].c_str(), kNames_s[1].c_str(), kNames_s[2].c_str(), kNames_s[3].c_str(), kNames_s[4].c_str() };
            bool found = false;
            for (const char* name : kNames)
            {
                for (const auto& slot : player.Cached_Prims)
                {
                    if (slot.Address != 0 && slot.Name == name)
                    {
                        if (std::isfinite(slot.Position.x) &&
                            std::isfinite(slot.Position.y) &&
                            std::isfinite(slot.Position.z) &&
                            (slot.Position.x != 0.f || slot.Position.y != 0.f || slot.Position.z != 0.f))
                        {
                            out = slot.Position;
                            found = true;
                        }
                        break;
                    }
                }
                if (found)
                    break;
            }
            return found;
        }

        bool Same_Team(const SDK::Player& player)
        {
            const std::uint64_t local_team = Globals::LocalPlayer.Team.Address;
            const std::uint64_t entity_team = player.Team.Address;
            return local_team != 0 && entity_team != 0 && local_team == entity_team;
        }

        ImU32 Col4(const float c[4], float a_mul = 1.f)
        {
            return ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3] * a_mul));
        }

        std::atomic<bool> s_scan_inflight{ false };
        std::chrono::steady_clock::time_point s_last_scan_try{};

        void Ensure_Map_Scan()
        {
            if (!Globals::Visuals::Radar_Show_Map)
            {
                return;
            }

            const auto now = std::chrono::steady_clock::now();
            
            const bool empty = MapParser::Count() == 0;
            const auto wait = empty ? std::chrono::seconds(2) : std::chrono::seconds(8);
            if (now - s_last_scan_try < wait)
            {
                return;
            }

            s_last_scan_try = now;
            bool expected = false;
            if (s_scan_inflight.compare_exchange_strong(expected, true))
            {
                std::thread([] {
                    try { MapParser::Scan(); } catch (...) {}
                    s_scan_inflight.store(false);
                }).detach();
            }
        }

        void Draw_Local_Arrow(ImDrawList* draw, const ImVec2& c, float len, ImU32 col)
        {
            const ImVec2 tip(c.x, c.y - len);
            const ImVec2 left(c.x - len * 0.45f, c.y + len * 0.25f);
            const ImVec2 right(c.x + len * 0.45f, c.y + len * 0.25f);
            draw->AddTriangleFilled(tip, left, right, col);
            draw->AddTriangle(tip, left, right, IM_COL32(0, 0, 0, 160), 1.f);
        }
    }

    void RunService()
    {
        if (!Globals::Visuals::Radar)
            return;
        const auto snapshot = Globals::Player_Cache.get();
        if (!snapshot || Globals::Camera.Address == 0)
            return;
        if (!ImGui::GetCurrentContext())
            return;
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        if (!draw)
            return;

        Ensure_Map_Scan();

        const SDK::Camera camera(Globals::Camera.Address);
        const SDK::Vector3 cam_pos = camera.Get_CameraPos();
        if (!std::isfinite(cam_pos.x) || !std::isfinite(cam_pos.y) || !std::isfinite(cam_pos.z))
            return;

        SDK::Vector3 right{}, fwd{};
        Flat_Basis(camera.Get_CameraRot(), right, fwd);
        if (right.magnitude() <= 0.f || fwd.magnitude() <= 0.f)
            return;

        float size = Globals::Visuals::Radar_Size;
        if (!std::isfinite(size) || size < 120.f) size = 120.f;
        if (size > 420.f) size = 420.f;

        float range = Globals::Visuals::Radar_Range;
        if (!std::isfinite(range) || range < 50.f) range = 50.f;
        if (range > 1500.f) range = 1500.f;

        const ImVec2 disp = ImGui::GetIO().DisplaySize;
        const ImVec2 rmin(disp.x - size - 18.f, 18.f);
        const ImVec2 rmax(rmin.x + size, rmin.y + size);
        const ImVec2 center((rmin.x + rmax.x) * 0.5f, (rmin.y + rmax.y) * 0.5f);
        const float rounding = 14.f;

        // Soft glass plate + subtle edge glow.
        draw->AddRectFilled(rmin, rmax, IM_COL32(8, 10, 16, 210), rounding);
        draw->AddRectFilledMultiColor(rmin, rmax,
            IM_COL32(255, 255, 255, 22), IM_COL32(255, 255, 255, 8),
            IM_COL32(255, 255, 255, 4), IM_COL32(255, 255, 255, 14));
        draw->AddRect(rmin, rmax, IM_COL32(255, 255, 255, 42), rounding, 0, 1.25f);
        draw->AddRect(rmin + ImVec2(1.f, 1.f), rmax - ImVec2(1.f, 1.f), IM_COL32(120, 170, 210, 18), rounding - 1.f, 0, 1.f);

        draw->PushClipRect(rmin, rmax, true);

        const float pad = 14.f;
        const float radius = size * 0.5f - pad;
        const float scale = radius / range;

        auto to_radar = [&](const SDK::Vector3& world, ImVec2& out, float* out_dist = nullptr) -> bool
        {
            
            const float rx = world.x - cam_pos.x;
            const float rz = world.z - cam_pos.z;
            if (!std::isfinite(rx) || !std::isfinite(rz))
                return false;
            float sx = rx * right.x + rz * right.z;
            float sy = rx * fwd.x + rz * fwd.z;
            if (!std::isfinite(sx) || !std::isfinite(sy))
                return false;
            const float dist = std::sqrt(sx * sx + sy * sy);
            if (out_dist)
                *out_dist = dist;
            if (dist > range && dist > 1e-4f)
            {
                sx = sx / dist * range;
                sy = sy / dist * range;
            }
            out = ImVec2(center.x + sx * scale, center.y - sy * scale);
            return true;
        };

        // Always draw clean range rings.
        {
            draw->AddCircle(center, radius * (1.f / 3.f), IM_COL32(255, 255, 255, 16), 64, 1.f);
            draw->AddCircle(center, radius * (2.f / 3.f), IM_COL32(255, 255, 255, 20), 64, 1.f);
            draw->AddCircle(center, radius, IM_COL32(255, 255, 255, 28), 72, 1.25f);
            draw->AddLine(ImVec2(center.x - radius, center.y), ImVec2(center.x + radius, center.y), IM_COL32(255, 255, 255, 12), 1.f);
            draw->AddLine(ImVec2(center.x, center.y - radius), ImVec2(center.x, center.y + radius), IM_COL32(255, 255, 255, 12), 1.f);
        }

        const ImU32 enemy_col = Col4(Globals::Visuals::Colors::Radar);
        const ImU32 team_col = Col4(Globals::Visuals::Colors::Radar_Team);
        const ImU32 ko_col = IM_COL32(120, 120, 130, 200);
        const float marker = (std::clamp)(Globals::Visuals::Radar_Marker_Size, 3.f, 7.f);
        const std::uint64_t local_char = Globals::LocalPlayer.Character.Address;

        for (const auto& player : *snapshot)
        {
            if (!player.Character.Address)
                continue;
            if (local_char != 0 && player.Character.Address == local_char)
                continue;
            if (Globals::Settings::NPC_Check && (player.UserID & (1ULL << 63)))
                continue;
            if (Globals::Is_Whitelisted(player))
                continue;

            SDK::Vector3 pos{};
            if (!Snapshot_Pos(player, pos))
                continue;

            float world_dist = 0.f;
            ImVec2 p{};
            if (!to_radar(pos, p, &world_dist))
                continue;

            ImU32 col = enemy_col;
            if (player.KO)
                col = ko_col;
            else if (Same_Team(player))
                col = team_col;

            const float r = marker * 0.62f;
            draw->AddCircleFilled(p, r + 2.2f, IM_COL32(0, 0, 0, 110), 16);
            draw->AddCircleFilled(p, r, col, 16);
            draw->AddCircle(p, r, IM_COL32(255, 255, 255, 55), 16, 1.1f);

            if (Globals::Visuals::Radar_Show_Names || Globals::Visuals::Radar_Show_Distance)
            {
                char label[96]{};
                const char* name = player.Display_Name.empty() ? player.Name.c_str() : player.Display_Name.c_str();
                if (Globals::Visuals::Radar_Show_Names && Globals::Visuals::Radar_Show_Distance)
                    std::snprintf(label, sizeof(label), XS("%.8s %.0f").c_str(), name ? name : "?", world_dist);
                else if (Globals::Visuals::Radar_Show_Names)
                    std::snprintf(label, sizeof(label), XS("%.10s").c_str(), name ? name : "?");
                else
                    std::snprintf(label, sizeof(label), XS("%.0f").c_str(), world_dist);

                const ImVec2 ts = ImGui::CalcTextSize(label);
                const ImVec2 tp(p.x - ts.x * 0.5f, p.y - marker - ts.y - 2.f);
                draw->AddText(ImVec2(tp.x + 1.f, tp.y + 1.f), IM_COL32(0, 0, 0, 190), label);
                draw->AddText(tp, IM_COL32(235, 235, 240, 230), label);
            }
        }

        Draw_Local_Arrow(draw, center, (std::max)(9.f, marker + 5.f),
            Col4(Globals::Visuals::Colors::Radar_Local));

        {
            char tip[32];
            std::snprintf(tip, sizeof(tip), XS("%.0fm").c_str(), range);
            const ImVec2 ts = ImGui::CalcTextSize(tip);
            draw->AddText(ImVec2(rmax.x - ts.x - 8.f, rmax.y - ts.y - 6.f),
                IM_COL32(200, 200, 210, 160), tip);
        }

        draw->PopClipRect();
    }
}

#pragma optimize("", on)
