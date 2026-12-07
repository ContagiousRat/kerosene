#include "gui.h"
#include "gui_colors.h"
#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"
#include "Core/Features/Cheats/WallCheck/MapParser.h"
#include "Core/Features/Cheats/Skybox/Skybox.h"
#include "Core/Features/PlayerList/AvatarCache.h"
#include "kerosene_bridge/JewsploitBridge.h"
#include "features/visuals/ESPPreview.h"
#include "EspPreview/Arsenal/EspPreview.h"
#include "app/Graphics.h"
#include <Windows.h>
#include <d3d11.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <string>

namespace {

ImU32 Col4(const float* c, float a_mul = 1.f)
{
    const int a = (int)std::lroundf((std::max)(0.f, (std::min)(1.f, c[3] * a_mul)) * 255.f);
    return IM_COL32(
        (int)std::lroundf(c[0] * 255.f),
        (int)std::lroundf(c[1] * 255.f),
        (int)std::lroundf(c[2] * 255.f),
        a);
}

void DrawEspLayoutPreview(ImDrawList* dl, ImVec2 origin, ImVec2 size)
{
    if (!dl || size.x < 40.f || size.y < 40.f)
        return;

    // Same framing as Players → preview: square full-body, centered, still.
    const float side = (std::min)(size.x - 8.f, size.y - 8.f);
    const float draw = side * 0.88f;
    const ImVec2 center(origin.x + size.x * 0.5f, origin.y + size.y * 0.5f);
    const ImVec2 img0(center.x - draw * 0.5f, center.y - draw * 0.5f);
    const ImVec2 img1(center.x + draw * 0.5f, center.y + draw * 0.5f);

    // Character silhouette inside the 420x420 thumb (for ESP overlays only).
    const ImVec2 body_min(
        img0.x + (img1.x - img0.x) * 0.22f,
        img0.y + (img1.y - img0.y) * 0.06f);
    const ImVec2 body_max(
        img0.x + (img1.x - img0.x) * 0.78f,
        img0.y + (img1.y - img0.y) * 0.96f);
    const float body_w = body_max.x - body_min.x;
    const float body_h = body_max.y - body_min.y;

    std::uint64_t uid = Globals::LocalPlayer.UserID;
    if (uid && !(uid & (1ULL << 63)))
    {
        const std::uint64_t ids[1] = { uid };
        AvatarCache::Preload(ids, 1, true);
        AvatarCache::Tick(ids, 1);
    }
    ID3D11ShaderResourceView* av = nullptr;
    if (uid && !(uid & (1ULL << 63)))
    {
        av = AvatarCache::GetFull(uid);
        if (!av)
            av = AvatarCache::Get(uid);
    }

    const ImU32 box_col = Col4(Globals::Visuals::Colors::Box);
    const ImU32 name_col = Col4(Globals::Visuals::Colors::Name);
    const ImU32 dist_col = Col4(Globals::Visuals::Colors::Distance);
    const ImU32 hp_col = Col4(Globals::Visuals::Colors::Healthbar);
    const ImU32 skel_col = Col4(Globals::Visuals::Colors::Skeleton);
    const ImU32 tool_col = Col4(Globals::Visuals::Colors::Tool);

    auto Edge = [&](ImVec2 a, ImVec2 bpt, ImU32 col, float th)
    {
        dl->AddLine(a, bpt, IM_COL32(0, 0, 0, 160), th + 1.1f);
        dl->AddLine(a, bpt, col, th);
    };

    if (Globals::Visuals::Box_Fill)
    {
        const float fill_a = 1.f - Globals::Visuals::Box_Fill_Transparency;
        if (Globals::Visuals::Box_Fill_Gradient)
        {
            dl->AddRectFilledMultiColor(body_min, body_max,
                Col4(Globals::Visuals::Colors::BoxFill_Top, fill_a),
                Col4(Globals::Visuals::Colors::BoxFill_Top, fill_a),
                Col4(Globals::Visuals::Colors::BoxFill_Bottom, fill_a),
                Col4(Globals::Visuals::Colors::BoxFill_Bottom, fill_a));
        }
        else
            dl->AddRectFilled(body_min, body_max, Col4(Globals::Visuals::Colors::BoxFill_Top, fill_a));
    }

    if (av)
        dl->AddImage((ImTextureID)av, img0, img1);
    else
    {
        const char* loading = XS("loading...").c_str();
        const ImVec2 ts = ImGui::CalcTextSize(loading);
        dl->AddText(
            ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f),
            ImGui::GetColorU32(ui::colors::text_muted), loading);
    }

    if (Globals::Visuals::Box)
    {
        const ImVec2 b0(body_min.x - 2.f, body_min.y - 2.f);
        const ImVec2 b1(body_max.x + 2.f, body_max.y + 2.f);
        if (Globals::Visuals::Box_Type == 1)
        {
            const float len = (std::min)(12.f, (b1.x - b0.x) * 0.28f);
            auto Corner = [&](ImVec2 a, ImVec2 dx, ImVec2 dy)
            {
                Edge(a, ImVec2(a.x + dx.x, a.y + dx.y), box_col, 1.35f);
                Edge(a, ImVec2(a.x + dy.x, a.y + dy.y), box_col, 1.35f);
            };
            Corner(b0, ImVec2(len, 0), ImVec2(0, len));
            Corner(ImVec2(b1.x, b0.y), ImVec2(-len, 0), ImVec2(0, len));
            Corner(ImVec2(b0.x, b1.y), ImVec2(len, 0), ImVec2(0, -len));
            Corner(b1, ImVec2(-len, 0), ImVec2(0, -len));
        }
        else
        {
            dl->AddRect(b0, b1, IM_COL32(0, 0, 0, 180), 0.f, 0, 2.2f);
            dl->AddRect(b0, b1, box_col, 0.f, 0, 1.25f);
        }
    }

    if (Globals::Visuals::CircleESP)
    {
        const ImVec2 c((body_min.x + body_max.x) * 0.5f, (body_min.y + body_max.y) * 0.55f);
        dl->AddCircle(c, (std::min)(body_w, body_h) * 0.48f,
            Col4(Globals::Visuals::Colors::CircleESP), 48, 1.4f);
    }

    if (Globals::Visuals::Skeleton)
    {
        const float cx = (body_min.x + body_max.x) * 0.5f;
        const float head_y = body_min.y + body_h * 0.10f;
        const float neck_y = body_min.y + body_h * 0.20f;
        const float hip_y = body_min.y + body_h * 0.52f;
        const float foot_y = body_min.y + body_h * 0.94f;
        const float sh_y = body_min.y + body_h * 0.26f;
        const float arm_y = body_min.y + body_h * 0.46f;
        const float span = body_w * 0.32f;
        auto Bone = [&](ImVec2 a, ImVec2 bpt) { Edge(a, bpt, skel_col, 1.25f); };
        Bone(ImVec2(cx, head_y), ImVec2(cx, neck_y));
        Bone(ImVec2(cx, neck_y), ImVec2(cx, hip_y));
        Bone(ImVec2(cx - span, sh_y), ImVec2(cx + span, sh_y));
        Bone(ImVec2(cx - span, sh_y), ImVec2(cx - span * 1.1f, arm_y));
        Bone(ImVec2(cx + span, sh_y), ImVec2(cx + span * 1.1f, arm_y));
        Bone(ImVec2(cx, hip_y), ImVec2(cx - span * 0.65f, foot_y));
        Bone(ImVec2(cx, hip_y), ImVec2(cx + span * 0.65f, foot_y));
    }

    if (Globals::Visuals::Healthbar)
    {
        const float bar_w = 3.f;
        const float x0 = body_min.x - 8.f;
        const ImVec2 a(x0, body_min.y);
        const ImVec2 bp(x0 + bar_w, body_max.y);
        dl->AddRectFilled(ImVec2(a.x - 1.f, a.y - 1.f), ImVec2(bp.x + 1.f, bp.y + 1.f), IM_COL32(0, 0, 0, 180));
        dl->AddRectFilled(ImVec2(a.x, a.y + (bp.y - a.y) * 0.18f), bp, hp_col);
    }

    std::string name = Globals::LocalPlayer.Display_Name;
    if (name.empty())
        name = Globals::LocalPlayer.Name;
    if (name.empty())
        name = XS("you").c_str();
    if (Globals::Visuals::Name)
    {
        if (Globals::Visuals::Name_Type == 0 && !Globals::LocalPlayer.Name.empty())
            name = Globals::LocalPlayer.Name;
        else if (Globals::Visuals::Name_Type == 2 && !Globals::LocalPlayer.Name.empty()
            && !Globals::LocalPlayer.Display_Name.empty()
            && Globals::LocalPlayer.Name != Globals::LocalPlayer.Display_Name)
            name = Globals::LocalPlayer.Display_Name + " (" + Globals::LocalPlayer.Name + ")";

        const ImVec2 ts = ImGui::CalcTextSize(name.c_str());
        const ImVec2 np((body_min.x + body_max.x) * 0.5f - ts.x * 0.5f, body_min.y - ts.y - 4.f);
        dl->AddText(ImVec2(np.x + 1.f, np.y + 1.f), IM_COL32(0, 0, 0, 200), name.c_str());
        dl->AddText(np, name_col, name.c_str());
    }

    float below_y = body_max.y + 4.f;
    if (Globals::Visuals::Distance)
    {
        const char* dist = XS("12m").c_str();
        const ImVec2 ts = ImGui::CalcTextSize(dist);
        const ImVec2 dp((body_min.x + body_max.x) * 0.5f - ts.x * 0.5f, below_y);
        dl->AddText(ImVec2(dp.x + 1.f, dp.y + 1.f), IM_COL32(0, 0, 0, 200), dist);
        dl->AddText(dp, dist_col, dist);
        below_y += ts.y + 2.f;
    }
    if (Globals::Visuals::Tool)
    {
        const char* tool = XS("Combat").c_str();
        const ImVec2 ts = ImGui::CalcTextSize(tool);
        const ImVec2 tp((body_min.x + body_max.x) * 0.5f - ts.x * 0.5f, below_y);
        dl->AddText(ImVec2(tp.x + 1.f, tp.y + 1.f), IM_COL32(0, 0, 0, 200), tool);
        dl->AddText(tp, tool_col, tool);
    }

    if (Globals::Visuals::Snapline)
    {
        const ImVec2 from(origin.x + size.x * 0.5f, origin.y + size.y - 4.f);
        const ImVec2 to((body_min.x + body_max.x) * 0.5f, body_max.y);
        Edge(from, to, Col4(Globals::Visuals::Colors::Snapline), 1.2f);
    }
}

} // namespace


#pragma optimize("", off)

void ui::tabs::visuals(const TabCategory tab)
{
    if (tab.name != XS("Visuals").c_str())
    {
        return;
    }

    constexpr ImGuiColorEditFlags PickerFlags =
        ImGuiColorEditFlags_NoSidePreview |
        ImGuiColorEditFlags_AlphaBar |
        ImGuiColorEditFlags_NoInputs |
        ImGuiColorEditFlags_NoLabel |
        ImGuiColorEditFlags_AlphaPreview;

    // Gelato-style: ColorEdit first (swatch pinned to row right), then checkbox on left.
    // Custom ColorButton lays out against ContentRegionAvail — CheckPicker matches that.
    auto color_swatch = [&](const char* id, float* col)
    {
        if (!col)
            return;
        ImGui::PushID(id);
        ImGui::ColorEdit4(XS("##esp_col").c_str(), col, PickerFlags);
        ImGui::PopID();
    };

    auto esp_toggle = [&](const char* label, bool* enabled, const char* swatch_id, float* col)
    {
        if (!enabled)
            return;
        if (col && *enabled)
            ImGui::CheckPicker(label, swatch_id, enabled, col);
        else
            ImGui::Checkbox(label, enabled);
    };

    static int vis_sub = 0;
    static bool trail_key_awaiting = false;
    static bool trail_key_prev[0x100] = {};
    static bool zoom_key_awaiting = false;
    static bool zoom_key_prev[0x100] = {};
    static bool night_key_awaiting = false;
    static bool night_key_prev[0x100] = {};

    auto begin_key_await = [](bool* awaiting, bool* prev)
    {
        *awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                prev[vk] = false;
        }
    };
    auto update_key_await = [](bool* awaiting, bool* prev, int* out_key)
    {
        if (!*awaiting)
            return;
        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !prev[vk])
            {
                if (vk == VK_ESCAPE) { *awaiting = false; return; }
                *out_key = vk;
                *awaiting = false;
                return;
            }
            prev[vk] = down;
        }
    };

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
    static std::string labels_s[] = { XS("Players"), XS("World"), XS("Camera") }; static const char* labels[] = { labels_s[0].c_str(), labels_s[1].c_str(), labels_s[2].c_str() };
    if (vis_sub > 2) vis_sub = 2;
    ui::draw_tab_toolbar(labels, 3, &vis_sub);

    if (vis_sub == 0)
    {
        static int players_main_h = 420;
        if (ui::begin_child_left(XS("main").c_str(), players_main_h,
            XS("visuals_players_main").c_str()))
        {
            if (ui::feature_matches(XS("box").c_str()))
            {
                esp_toggle(XS("box").c_str(), &Globals::Visuals::Box,
                    XS("##box").c_str(), Globals::Visuals::Colors::Box);
                if (Globals::Visuals::Box)
                {
                    if (Globals::Visuals::Box_Type < 0 || Globals::Visuals::Box_Type > 1)
                        Globals::Visuals::Box_Type = 0;
                    ui::combo(XS("box type").c_str(), &Globals::Visuals::Box_Type,
                        XS("Bounding Box\0Corners\0").c_str());
                    esp_toggle(XS("box fill").c_str(), &Globals::Visuals::Box_Fill,
                        XS("##boxfill_top").c_str(), Globals::Visuals::Colors::BoxFill_Top);
                    if (Globals::Visuals::Box_Fill)
                    {
                        ImGui::SetNextItemWidth(-1.f);
                        ImGui::SliderFloat(XS("fill transparency").c_str(), &Globals::Visuals::Box_Fill_Transparency, 0.f, 1.f, XS("%.2f").c_str());
                        esp_toggle(XS("gradient").c_str(), &Globals::Visuals::Box_Fill_Gradient,
                            XS("##boxfill_bot").c_str(), Globals::Visuals::Colors::BoxFill_Bottom);
                        if (Globals::Visuals::Box_Fill_Gradient)
                        {
                            ImGui::Checkbox(XS("rotate").c_str(), &Globals::Visuals::Box_Fill_Gradient_Rotate);
                            ui::combo(XS("fill type").c_str(), &Globals::Visuals::Box_Fill_Type, XS("Side\0Bottom\0Spin\0").c_str());
                            ImGui::SetNextItemWidth(-1.f);
                            ImGui::SliderInt(XS("fill speed").c_str(), &Globals::Visuals::BoxFillSpeed, 1, 8);
                        }
                    }
                }
            }

            if (ui::feature_matches(XS("skeletons").c_str()) || ui::feature_matches(XS("skeleton").c_str()))
            {
                esp_toggle(XS("skeletons").c_str(), &Globals::Visuals::Skeleton,
                    XS("##skeletons").c_str(), Globals::Visuals::Colors::Skeleton);
            }

            if (ui::feature_matches(XS("player names").c_str()) || ui::feature_matches(XS("name").c_str()))
            {
                esp_toggle(XS("player names").c_str(), &Globals::Visuals::Name,
                    XS("##names").c_str(), Globals::Visuals::Colors::Name);
                if (Globals::Visuals::Name)
                {
                    if (Globals::Visuals::Name_Type < 0 || Globals::Visuals::Name_Type > 2)
                        Globals::Visuals::Name_Type = 0;
                    ui::combo(XS("name type").c_str(), &Globals::Visuals::Name_Type,
                        XS("Username\0Display Name\0Both\0").c_str());
                }
            }

            if (ui::feature_matches(XS("health bar").c_str()) || ui::feature_matches(XS("health").c_str()))
            {
                esp_toggle(XS("health bar").c_str(), &Globals::Visuals::Healthbar,
                    XS("##healthbar").c_str(), Globals::Visuals::Colors::Healthbar);
                if (Globals::Visuals::Healthbar)
                {
                    if (Globals::Visuals::Healthbar_Type < 0 || Globals::Visuals::Healthbar_Type > 1)
                        Globals::Visuals::Healthbar_Type = 0;
                    ui::combo(XS("bar type").c_str(), &Globals::Visuals::Healthbar_Type,
                        XS("Static\0Gradient\0").c_str());
                }
            }

            if (ui::feature_matches(XS("health text").c_str()) || ui::feature_matches(XS("health").c_str()))
            {
                esp_toggle(XS("health text").c_str(), &Globals::Visuals::Health,
                    XS("##healthtxt").c_str(), Globals::Visuals::Colors::Health);
            }

            if (ui::feature_matches(XS("distance").c_str()))
            {
                esp_toggle(XS("distance").c_str(), &Globals::Visuals::Distance,
                    XS("##distance").c_str(), Globals::Visuals::Colors::Distance);
            }

            ui::section_divider();

            if (ui::feature_matches(XS("weapon names").c_str()) || ui::feature_matches(XS("weapon").c_str()) || ui::feature_matches(XS("tool").c_str()))
            {
                esp_toggle(XS("weapon names").c_str(), &Globals::Visuals::Tool,
                    XS("##tool").c_str(), Globals::Visuals::Colors::Tool);
            }

            if (ui::feature_matches(XS("rig type").c_str()) || ui::feature_matches(XS("rig").c_str()))
            {
                esp_toggle(XS("rig type").c_str(), &Globals::Visuals::Rig_Type,
                    XS("##rig").c_str(), Globals::Visuals::Colors::Rig_Type);
            }

            if (ui::feature_matches(XS("crosshair").c_str()))
            {
                esp_toggle(XS("crosshair").c_str(), &Globals::Visuals::Crosshair,
                    XS("##crosshair").c_str(), Globals::Visuals::Colors::Crosshair);
                if (Globals::Visuals::Crosshair)
                {
                    ui::combo(XS("crosshair style").c_str(), &Globals::Visuals::Crosshair_Style,
                        XS("Cross\0Dot\0Circle\0Cross + Dot\0T\0Box\0").c_str());
                    if (Globals::Visuals::Crosshair_Style < 0 || Globals::Visuals::Crosshair_Style > 5)
                        Globals::Visuals::Crosshair_Style = 0;
                    ImGui::SliderFloat(XS("crosshair size").c_str(), &Globals::Visuals::Crosshair_Size, 2.f, 40.f, XS("%.1f").c_str());
                    ImGui::SliderFloat(XS("crosshair gap").c_str(), &Globals::Visuals::Crosshair_Gap, 0.f, 30.f, XS("%.1f").c_str());
                    ImGui::SliderFloat(XS("crosshair thickness").c_str(), &Globals::Visuals::Crosshair_Thickness, 0.5f, 6.f, XS("%.1f").c_str());
                    ImGui::Checkbox(XS("crosshair outline").c_str(), &Globals::Visuals::Crosshair_Outline);
                    if (Globals::Visuals::Crosshair_Outline)
                        color_swatch(XS("##crosshair_outline").c_str(), Globals::Visuals::Colors::Crosshair_Outline);
                }
            }

            if (ui::feature_matches(XS("view angles").c_str()) || ui::feature_matches(XS("viewangle").c_str()))
            {
                esp_toggle(XS("view angles").c_str(), &Globals::Visuals::ViewAngles,
                    XS("##viewangles").c_str(), Globals::Visuals::Colors::ViewAngles);
                if (Globals::Visuals::ViewAngles)
                {
                    ImGui::SliderFloat(XS("angle length").c_str(), &Globals::Visuals::ViewAngles_Length, 2.f, 40.f, XS("%.1f").c_str());
                    ImGui::SliderFloat(XS("angle thickness").c_str(), &Globals::Visuals::ViewAngles_Thickness, 0.5f, 6.f, XS("%.1f").c_str());
                }
            }

            if (ui::feature_matches(XS("offscreen arrows").c_str()) || ui::feature_matches(XS("arrows").c_str()))
            {
                esp_toggle(XS("offscreen arrows").c_str(), &Globals::Visuals::OffscreenArrows,
                    XS("##arrows").c_str(), Globals::Visuals::Colors::OffscreenArrows);
                if (Globals::Visuals::OffscreenArrows)
                {
                    ImGui::SliderFloat(XS("arrow radius").c_str(), &Globals::Visuals::OffscreenArrows_Radius, 40.f, 400.f, XS("%.0f").c_str());
                    ImGui::SliderFloat(XS("arrow size").c_str(), &Globals::Visuals::OffscreenArrows_Size, 4.f, 40.f, XS("%.1f").c_str());
                    ImGui::Checkbox(XS("distance text").c_str(), &Globals::Visuals::OffscreenArrows_Distance);
                }
            }

            if (ui::feature_matches(XS("chams").c_str()))
            {
                esp_toggle(XS("chams").c_str(), &Globals::Visuals::Chams,
                    XS("##chams").c_str(), Globals::Visuals::Colors::Chams);
                if (Globals::Visuals::Chams)
                {
                    // parsing/render kept at Memory + GPU Shader (UI hidden).
                    Globals::Visuals::Chams_ParsingType = 0;
                    Globals::Visuals::Chams_Shader = 1;
                    ui::combo(XS("shader mode").c_str(), &Globals::Visuals::Chams_Mode,
                        XS("Flat\0Chrome\0Rainbow\0Pearl\0Glossy\0Holographic\0Fade\0Wireframe\0Glass\0Ropes\0Liquid Metal\0Neon Pulse\0Crystal\0Plasma\0Glitch\0Inferno\0Carbon Fiber\0Holo\0Magma\0Galaxy\0").c_str());
                    ImGui::Checkbox(XS("fill").c_str(), &Globals::Visuals::Chams_Fill);
                    if (Globals::Visuals::Chams_Fill)
                        ImGui::SliderFloat(XS("fill transparency").c_str(), &Globals::Visuals::Chams_Fill_Transparency, 0.f, 1.f, XS("%.2f").c_str());
                    {
                        const float y0 = ImGui::GetCursorPosY();
                        color_swatch(XS("##chams_fresnel").c_str(), Globals::Visuals::Colors::ChamsFresnel);
                        const float row_h = ImGui::GetFrameHeight();
                        const std::string fresnel_label = XS("fresnel");
                        const float text_h = ImGui::CalcTextSize(fresnel_label.c_str()).y;
                        ImGui::SetCursorPosY(y0 + ImMax(0.f, (row_h - text_h) * 0.5f));
                        ImGui::TextUnformatted(fresnel_label.c_str());
                        ImGui::SetCursorPosY(y0 + row_h + ImGui::GetStyle().ItemSpacing.y);
                    }
                    ImGui::SliderFloat(XS("fresnel power").c_str(), &Globals::Visuals::Chams_FresnelPower, 0.1f, 10.f, XS("%.2f").c_str());
                    if (Globals::Visuals::Chams_Shader != 0)
                    {
                        esp_toggle(XS("occlusion").c_str(), &Globals::Visuals::Chams_Occlusion,
                            XS("##chams_occl").c_str(), Globals::Visuals::Colors::ChamsOccluded);
                        if (Globals::Visuals::Chams_Occlusion)
                        {
                            ui::combo(XS("occluded mode").c_str(), &Globals::Visuals::Chams_OccludedMode,
                                XS("Flat\0Chrome\0Rainbow\0Pearl\0Glossy\0Holographic\0Fade\0Wireframe\0Glass\0Ropes\0Liquid Metal\0Neon Pulse\0Crystal\0Plasma\0Glitch\0Inferno\0Carbon Fiber\0Holo\0Magma\0Galaxy\0").c_str());
                            color_swatch(XS("##chams_occl_f").c_str(), Globals::Visuals::Colors::ChamsOccludedFresnel);
                        }
                        esp_toggle(XS("outline").c_str(), &Globals::Visuals::Chams_Outline,
                            XS("##chams_outline").c_str(), Globals::Visuals::Colors::ChamsOutline);
                        if (Globals::Visuals::Chams_Outline)
                            ImGui::SliderFloat(XS("outline fade").c_str(), &Globals::Visuals::Chams_OutlineFade, 0.5f, 5.f, XS("%.2f").c_str());
                    }
                    ImGui::SliderFloat(XS("head scale").c_str(), &Globals::Visuals::Chams_HeadScale, 0.1f, 3.f, XS("%.2f").c_str());
                    ImGui::SliderFloat(XS("client head scale").c_str(), &Globals::Visuals::Chams_ClientHeadScale, 0.1f, 3.f, XS("%.2f").c_str());
                }
            }

            // Removed non-Fang ESP extras.
            Globals::Visuals::HeadDot = false;
            Globals::Visuals::Movement_Status = false;
            Globals::Visuals::Glow = false;
            Globals::Visuals::CircleESP = false; // circle marker lives on waypoint now
            Globals::Visuals::Highlight_Enabled = false;

            if (ui::feature_matches(XS("native chams").c_str()) || ui::feature_matches(XS("native").c_str()))
            {
                esp_toggle(XS("native chams").c_str(), &Globals::Visuals::Native_Chams,
                    XS("##native_chams").c_str(), Globals::Visuals::Colors::Native_Chams);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("player D3D shader chams (same family as map chams / rtx, for players)").c_str());
                if (Globals::Visuals::Native_Chams)
                {
                    ui::combo(XS("native shader").c_str(), &Globals::Visuals::Native_Chams_Shader,
                        XS("Flat\0Lit\0Clay\0Glass\0Crystal\0Ice\0Prism\0Heat\0Core\0").c_str());
                    ImGui::Checkbox(XS("native walls").c_str(), &Globals::Visuals::Native_Chams_Walls);
                    esp_toggle(XS("native glow").c_str(), &Globals::Visuals::Native_Chams_Glow,
                        XS("##native_glow").c_str(), Globals::Visuals::Colors::Native_Glow);
                    if (Globals::Visuals::Native_Chams_Glow)
                        ImGui::SliderFloat(XS("glow strength").c_str(), &Globals::Visuals::Native_Chams_Glow_Strength, 0.1f, 4.f, XS("%.2f").c_str());
                    // Player-side mirrors of map chams / rtx knobs (world keeps its own on World tab).
                    if (Globals::Visuals::Native_Chams_Theme < 0 || Globals::Visuals::Native_Chams_Theme > 4)
                        Globals::Visuals::Native_Chams_Theme = 0;
                    ui::combo(XS("player theme").c_str(), &Globals::Visuals::Native_Chams_Theme,
                        XS("Default\0Cold\0Warm\0Neon\0Noir\0").c_str());
                    ImGui::SliderFloat(XS("color strength").c_str(), &Globals::Visuals::Native_Chams_Color_Strength, 0.f, 1.f, XS("%.2f").c_str());
                    ImGui::SliderFloat(XS("shine").c_str(), &Globals::Visuals::Native_Chams_Shine, 0.f, 1.f, XS("%.2f").c_str());
                    ImGui::SliderFloat(XS("fresnel").c_str(), &Globals::Visuals::Native_Chams_Fresnel, 0.2f, 4.f, XS("%.2f").c_str());
                }
            }

            if (ui::feature_matches(XS("engine chams").c_str()) || ui::feature_matches(XS("engine").c_str()))
            {
                ImGui::Checkbox(XS("engine chams").c_str(), &Globals::Visuals::Engine_Chams);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("material-layer / render-queue chams (memory)").c_str());
                if (Globals::Visuals::Engine_Chams)
                {
                    ui::combo(XS("engine style").c_str(), &Globals::Visuals::Engine_Chams_Style,
                        "Wireframe Normal\0Wireframe Textured\0Character Wireframe\0Character Mesh\0");
                    ui::combo(XS("engine mode").c_str(), &Globals::Visuals::Engine_Chams_Mode,
                        "Glow\0Invisible\0Always On Top\0Custom Queue\0");
                    ImGui::ColorEdit4(XS("engine color").c_str(), Globals::Visuals::Colors::Engine_Chams,
                        ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview);
                    if (Globals::Visuals::Engine_Chams_Mode == 3)
                        ImGui::SliderInt(XS("queue id").c_str(), &Globals::Visuals::Engine_Chams_Queue_Id, 0, 16);
                    ImGui::Checkbox(XS("weapon & arms").c_str(), &Globals::Visuals::Engine_Chams_Weapons);
                    if (Globals::Visuals::Engine_Chams_Weapons)
                    {
                        ui::combo(XS("weapon style").c_str(), &Globals::Visuals::Engine_Chams_Weapons_Style,
                            "Wireframe Normal\0Wireframe Textured\0Character Wireframe\0Character Mesh\0");
                        ui::combo(XS("weapon mode").c_str(), &Globals::Visuals::Engine_Chams_Weapons_Mode,
                            "Glow\0Invisible\0Always On Top\0");
                        ImGui::ColorEdit4(XS("weapon color").c_str(), Globals::Visuals::Colors::Engine_Chams_Weapons,
                            ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreview);
                    }
                }
            }

            if (ui::feature_matches(XS("tracers").c_str()) || ui::feature_matches(XS("tracer").c_str()) || ui::feature_matches(XS("snapline").c_str()))
            {
                esp_toggle(XS("tracers").c_str(), &Globals::Visuals::Snapline,
                    XS("##tracers").c_str(), Globals::Visuals::Colors::Snapline);
                if (Globals::Visuals::Snapline)
                {
                    ui::combo(XS("tracer origin").c_str(), &Globals::Visuals::Snapline_Origin,
                        XS("Camera\0Mouse\0").c_str());
                    ImGui::Checkbox(XS("curvy tracer").c_str(), &Globals::Visuals::Snapline_Curvy);
                }
            }

            // Circle ESP moved to waypoint marker (Utility → waypoint).

            if (ui::feature_matches(XS("radar").c_str()))
            {
                esp_toggle(XS("radar").c_str(), &Globals::Visuals::Radar,
                    XS("##radar").c_str(), Globals::Visuals::Colors::Radar);
                if (Globals::Visuals::Radar)
                {
                    ImGui::SliderFloat(XS("radar size").c_str(), &Globals::Visuals::Radar_Size, 120.f, 420.f, XS("%.0f").c_str());
                    ImGui::SliderFloat(XS("radar range").c_str(), &Globals::Visuals::Radar_Range, 50.f, 1000.f, XS("%.0f").c_str());
                    ui::combo(XS("player style").c_str(), &Globals::Visuals::Radar_Player_Style, XS("Dot\0Box\0Box + Dot\0").c_str());
                    ImGui::SliderFloat(XS("marker size").c_str(), &Globals::Visuals::Radar_Marker_Size, 2.f, 10.f, XS("%.1f").c_str());
                    esp_toggle(XS("show map").c_str(), &Globals::Visuals::Radar_Show_Map,
                        XS("##radar_map").c_str(), Globals::Visuals::Colors::Radar_Map);
                    ImGui::Checkbox(XS("rings").c_str(), &Globals::Visuals::Radar_Show_Rings);
                    ImGui::Checkbox(XS("names").c_str(), &Globals::Visuals::Radar_Show_Names);
                    ImGui::SameLine(0.f, 12.f);
                    ImGui::Checkbox(XS("show dist").c_str(), &Globals::Visuals::Radar_Show_Distance);
                    ImGui::Checkbox(XS("outline").c_str(), &Globals::Visuals::Radar_Outline);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(XS("team").c_str());
                    ImGui::SameLine(0.f, 8.f);
                    color_swatch(XS("##radar_team").c_str(), Globals::Visuals::Colors::Radar_Team);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(XS("you").c_str());
                    ImGui::SameLine(0.f, 8.f);
                    color_swatch(XS("##radar_local").c_str(), Globals::Visuals::Colors::Radar_Local);
                }
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("visuals_players_main").c_str(), &players_main_h, 200);

        static int players_checks_h = 200;
        if (ui::begin_child_right(XS("checks").c_str(), players_checks_h, XS("visuals_players_checks").c_str()))
        {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
            ImGui::Checkbox(XS("team check").c_str(), &Globals::Settings::Team_Check);
            Globals::Visuals::Wall_Check = false;
            ImGui::Checkbox(XS("client esp").c_str(), &Globals::Visuals::Client_Esp);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("show ESP on yourself").c_str());
            ImGui::Checkbox(XS("knocked check").c_str(), &Globals::Settings::KO_Check);
            Globals::Settings::Grabbed_Check = true;
            ImGui::Checkbox(XS("npc check").c_str(), &Globals::Settings::NPC_Check);
            ImGui::Checkbox(XS("distance limiter").c_str(), &Globals::Settings::Distance_Limiter);
            if (Globals::Settings::Distance_Limiter)
            {
                if (Globals::Settings::Limit_Distance < 1.f)
                    Globals::Settings::Limit_Distance = 500.f;
                ImGui::SliderFloat(XS("limit distance").c_str(), &Globals::Settings::Limit_Distance, 50.f, 2000.f, XS("%.0f").c_str());
            }
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("visuals_players_checks").c_str(), &players_checks_h, 40);

        // ESP preview — off by default; docks beside the menu when enabled.
        static int players_preview_h = 80;
        if (ui::begin_child_right(XS("esp preview").c_str(), players_preview_h, XS("visuals_esp_preview").c_str()))
        {
            ImGui::Checkbox(XS("esp preview").c_str(), &Globals::Visuals::Esp_Preview_Enabled);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("floating ESP layout preview beside the menu").c_str());
            if (Globals::Visuals::Esp_Preview_Enabled)
            {
                Globals::Visuals::Esp_Preview_Mode = 1;
                Globals::Visuals::Esp_Preview_Opt_Out = true;
                ImGui::Checkbox(XS("spinning preview").c_str(), &Globals::Visuals::Esp_Preview_Spinning);
                ImGui::Checkbox(XS("freeze preview").c_str(), &Globals::Visuals::Esp_Preview_Freeze);
                if (Globals::Visuals::Esp_Preview_Spinning && !Globals::Visuals::Esp_Preview_Freeze)
                {
                    ImGui::SliderFloat(XS("spin speed").c_str(), &Globals::Visuals::Esp_Preview_Spin_Speed,
                        0.1f, 3.f, XS("%.2fx").c_str());
                }
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("visuals_esp_preview").c_str(), &players_preview_h, 40);
        ui::child_needs_scroll[XS("visuals_esp_preview").c_str()] = false;
    }
    else if (vis_sub == 1)
    {
        // Settings-style: lighting + atmosphere on the left, effects on the right.
        static int lighting_h = 260;
        static int atmosphere_h = 220;
        static int effects_h = 200;

        if (ui::begin_child_left(XS("lighting").c_str(), lighting_h, XS("visuals_world_lighting").c_str()))
        {
            ImGui::PushItemWidth(-1.f);
            if (ui::feature_matches(XS("ambient").c_str()))
            {
                ImGui::Checkbox(XS("ambient").c_str(), &Globals::Settings::Ambient_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("override Lighting Ambient / OutdoorAmbient / Brightness").c_str());
                if (Globals::Settings::Ambient_Enabled)
                {
                    ImGui::ColorEdit4(XS("ambient color").c_str(), Globals::Settings::Ambient_Color, PickerFlags);
                    ImGui::ColorEdit4(XS("outdoor ambient").c_str(), Globals::Settings::Outdoor_Ambient_Color, PickerFlags);
                    ImGui::SliderFloat(XS("brightness").c_str(), &Globals::Settings::Ambient_Brightness, 0.f, 10.f, XS("%.2f").c_str());
                    if (ImGui::IsItemHovered())
                        ui::tooltip(XS("Lighting.Brightness + ambient scale + exposure (1 = default)").c_str());
                }
            }

            if (ui::feature_matches(XS("night").c_str()))
            {
                ui::align_toggle_row();
                ImGui::Checkbox(XS("night mode").c_str(), &Globals::Settings::NightMode_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("dark ambient lighting + midnight clock time").c_str());
                {
                    const std::string night_key_label = ui::keybind_label(
                        Globals::Settings::NightMode_Key, night_key_awaiting, Globals::Settings::NightMode_Key_Mode, 2);
                    if (ui::keybind_pill("night_bind", night_key_awaiting, night_key_label.c_str()))
                    {
                        if (night_key_awaiting)
                            night_key_awaiting = false;
                        else
                            begin_key_await(&night_key_awaiting, night_key_prev);
                    }
                    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                        ui::open_popup_left(XS("##night_mode").c_str());
                    if (ImGui::IsItemHovered())
                        ui::tooltip(XS("right-click bind for toggle / hold / always").c_str());
                    if (ui::begin_popup_boxed(XS("##night_mode").c_str()))
                    {
                        if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::NightMode_Key_Mode == 0))
                            Globals::Settings::NightMode_Key_Mode = 0;
                        if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::NightMode_Key_Mode == 1))
                            Globals::Settings::NightMode_Key_Mode = 1;
                        if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::NightMode_Key_Mode == 2))
                            Globals::Settings::NightMode_Key_Mode = 2;
                        ui::end_popup_boxed();
                    }
                }
                if (Globals::Settings::NightMode_Enabled)
                    ImGui::SliderFloat(XS("darkness").c_str(), &Globals::Settings::NightMode_Level, 0.f, 1.f, XS("%.2f").c_str());
            }

            if (ui::feature_matches(XS("shadow").c_str()))
            {
                ImGui::Checkbox(XS("disable shadows").c_str(), &Globals::Settings::Disable_Shadows);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("forces Lighting.GlobalShadows off (restores when disabled)").c_str());
            }

            ui::section_divider();

            if (ui::feature_matches(XS("clock").c_str()) || ui::feature_matches(XS("time").c_str()))
            {
                ImGui::Checkbox(XS("clock time").c_str(), &Globals::Settings::ClockTime_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("override Lighting ClockTime + sun/moon/sky gradient").c_str());
                if (Globals::Settings::ClockTime_Enabled)
                {
                    ImGui::SliderFloat(XS("time").c_str(), &Globals::Settings::ClockTime_Value, 0.f, 24.f, XS("%.2f h").c_str());
                    if (ImGui::IsItemHovered())
                        ui::tooltip(XS("0-24 hours (sun/moon + sky colors)").c_str());
                }
            }

            if (ui::feature_matches(XS("exposure").c_str()))
            {
                ImGui::Checkbox(XS("exposure").c_str(), &Globals::Settings::Exposure_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("Lighting.ExposureCompensation").c_str());
                if (Globals::Settings::Exposure_Enabled)
                    ImGui::SliderFloat(XS("exposure value").c_str(), &Globals::Settings::Exposure_Value, -5.f, 10.f, XS("%.2f").c_str());
            }

            ui::section_divider();

            if (ui::feature_matches(XS("skybox").c_str()))
            {
                ImGui::Checkbox(XS("skybox changer").c_str(), &Globals::Settings::Skybox_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("replace Lighting.Sky faces with a preset").c_str());
                if (Globals::Settings::Skybox_Enabled)
                {
                    static std::string sky_blob;
                    static int sky_blob_n = -1;
                    const int n = Skybox::PresetCount();
                    if (sky_blob_n != n)
                    {
                        sky_blob.clear();
                        const char* const* src = Skybox::PresetNames();
                        for (int i = 0; i < n; ++i)
                        {
                            sky_blob += src[i] ? src[i] : "";
                            sky_blob.push_back('\0');
                        }
                        sky_blob.push_back('\0');
                        sky_blob_n = n;
                    }
                    if (Globals::Settings::Skybox_Preset < 0 || Globals::Settings::Skybox_Preset >= n)
                        Globals::Settings::Skybox_Preset = 0;
                    ui::combo(XS("skybox preset").c_str(), &Globals::Settings::Skybox_Preset, sky_blob.c_str());
                }
            }

            ui::section_divider();

            if (ui::feature_matches(XS("sky shader").c_str()) || ui::feature_matches(XS("skybox shader").c_str()))
            {
                ImGui::Checkbox(XS("sky shader").c_str(), &Globals::Visuals::Sky_Shader_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("procedural sky pixel shader (hooks Roblox sky pass)").c_str());
                if (Globals::Visuals::Sky_Shader_Enabled)
                {
                    ui::combo(XS("sky mode").c_str(), &Globals::Visuals::Sky_Shader_Mode,
                        XS("Nebula\0Aurora\0Starfield\0Galaxy\0Synthwave\0Sunset\0Plasma\0").c_str());
                    esp_toggle(XS("sky tint").c_str(), &Globals::Visuals::Sky_Shader_Tint,
                        XS("##sky_tint").c_str(), Globals::Visuals::Sky_Shader_Tint_Color);
                    ImGui::Checkbox(XS("pause sky").c_str(), &Globals::Visuals::Sky_Shader_Paused);
                }
            }
            ImGui::PopItemWidth();
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("visuals_world_lighting").c_str(), &lighting_h, 160);

        if (ui::begin_child_left(XS("atmosphere").c_str(), atmosphere_h, XS("visuals_world_atmosphere").c_str()))
        {
            ImGui::PushItemWidth(-1.f);
            if (ui::feature_matches(XS("weather").c_str()) || ui::feature_matches(XS("snow").c_str()) || ui::feature_matches(XS("rain").c_str()))
            {
                ImGui::Checkbox(XS("weather").c_str(), &Globals::Visuals::Weather);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("overlay snow or rain around you").c_str());
                if (Globals::Visuals::Weather)
                {
                    ui::combo(XS("weather mode").c_str(), &Globals::Visuals::Weather_Mode, XS("snow\0rain\0").c_str());
                    if (Globals::Visuals::Weather_Mode < 0 || Globals::Visuals::Weather_Mode > 1)
                        Globals::Visuals::Weather_Mode = 0;

                    if (Globals::Visuals::Weather_Mode == 0)
                    {
                        ImGui::SliderInt(XS("flakes").c_str(), &Globals::Visuals::Weather_Snow_Count, 50, 2000);
                        ImGui::SliderFloat(XS("fall speed").c_str(), &Globals::Visuals::Weather_Snow_Speed, 2.f, 40.f, XS("%.1f").c_str());
                    }
                    else
                    {
                        ImGui::ColorEdit4(XS("rain color").c_str(), Globals::Visuals::Colors::Weather_Rain, PickerFlags);
                        ImGui::SliderInt(XS("drops").c_str(), &Globals::Visuals::Weather_Rain_Count, 50, 3000);
                        ImGui::SliderFloat(XS("fall speed").c_str(), &Globals::Visuals::Weather_Rain_Speed, 10.f, 120.f, XS("%.1f").c_str());
                        ImGui::SliderFloat(XS("thickness").c_str(), &Globals::Visuals::Weather_Rain_Thickness, 0.4f, 6.f, XS("%.1f").c_str());
                    }
                }
            }

            ui::section_divider();

            if (ui::feature_matches(XS("fog").c_str()))
            {
                ImGui::Checkbox(XS("fog").c_str(), &Globals::Visuals::Fog);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("override Lighting FogStart / FogEnd / FogColor").c_str());
                if (Globals::Visuals::Fog)
                {
                    ImGui::SliderFloat(XS("fog start").c_str(), &Globals::Visuals::Fog_Start, 0.f, 2000.f, XS("%.0f").c_str());
                    ImGui::SliderFloat(XS("fog end").c_str(), &Globals::Visuals::Fog_End, 1.f, 5000.f, XS("%.0f").c_str());
                    ImGui::ColorEdit4(XS("fog color").c_str(), Globals::Visuals::Colors::Fog, PickerFlags);
                    ImGui::Checkbox(XS("rainbow fog").c_str(), &Globals::Visuals::Fog_Rainbow);
                    if (Globals::Visuals::Fog_Rainbow)
                        ImGui::SliderFloat(XS("rainbow speed").c_str(), &Globals::Visuals::Fog_Rainbow_Speed, 0.1f, 5.f, XS("%.1f").c_str());
                    ImGui::Checkbox(XS("fog glow").c_str(), &Globals::Visuals::Fog_Glow);
                    if (Globals::Visuals::Fog_Glow)
                    {
                        ImGui::SliderFloat(XS("glow intensity").c_str(), &Globals::Visuals::Fog_Glow_Intensity, 0.1f, 5.f, XS("%.1f").c_str());
                        ImGui::ColorEdit4(XS("glow color").c_str(), Globals::Visuals::Colors::Fog_Glow, PickerFlags);
                    }
                }
            }
            ImGui::PopItemWidth();
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("visuals_world_atmosphere").c_str(), &atmosphere_h, 140);

        if (ui::begin_child_right(XS("World effects").c_str(), effects_h, XS("visuals_effects_main").c_str()))
        {
            ImGui::PushItemWidth(-1.f);
            ui::align_toggle_row();
            ImGui::Checkbox(XS("trail").c_str(), &Globals::Visuals::Trail);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("draw a fading trail behind your character").c_str());

            {
                const std::string key_label = ui::keybind_label(
                    Globals::Visuals::Trail_Key, trail_key_awaiting, Globals::Visuals::Trail_Mode, 2);
                if (ui::keybind_pill("trail_bind", trail_key_awaiting, key_label.c_str()))
                {
                    if (trail_key_awaiting)
                        trail_key_awaiting = false;
                    else
                        begin_key_await(&trail_key_awaiting, trail_key_prev);
                }
                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##trail_mode").c_str());
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("right-click bind for toggle / hold / always").c_str());
                if (ui::begin_popup_boxed(XS("##trail_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Visuals::Trail_Mode == 0))
                        Globals::Visuals::Trail_Mode = 0;
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Visuals::Trail_Mode == 1))
                        Globals::Visuals::Trail_Mode = 1;
                    if (ImGui::Selectable(XS("always").c_str(), Globals::Visuals::Trail_Mode == 2))
                        Globals::Visuals::Trail_Mode = 2;
                    ui::end_popup_boxed();
                }
            }

            if (Globals::Visuals::Trail)
            {
                ImGui::ColorEdit4(XS("trail color").c_str(), Globals::Visuals::Colors::Trail, PickerFlags);

                ui::combo(XS("follow point").c_str(), &Globals::Visuals::Trail_Follow_Part,
                    "HumanoidRootPart\0Head\0UpperTorso\0LowerTorso\0Torso\0"
                    "LeftHand\0RightHand\0LeftFoot\0RightFoot\0"
                    "LeftUpperArm\0RightUpperArm\0LeftLowerArm\0RightLowerArm\0"
                    "LeftUpperLeg\0RightUpperLeg\0LeftLowerLeg\0RightLowerLeg\0"
                    "LeftArm\0RightArm\0LeftLeg\0RightLeg\0");
                if (Globals::Visuals::Trail_Follow_Part < 0 || Globals::Visuals::Trail_Follow_Part > 20)
                    Globals::Visuals::Trail_Follow_Part = 0;

                ImGui::SliderFloat(XS("duration").c_str(), &Globals::Visuals::Trail_Duration, 0.3f, 4.f, XS("%.1f s").c_str());
                ImGui::SliderFloat(XS("thickness").c_str(), &Globals::Visuals::Trail_Thickness, 0.5f, 8.f, XS("%.1f").c_str());
                ImGui::SliderFloat(XS("spacing").c_str(), &Globals::Visuals::Trail_Min_Distance, 0.1f, 2.f, XS("%.2f").c_str());
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("minimum studs between trail samples").c_str());
                ImGui::Checkbox(XS("fade").c_str(), &Globals::Visuals::Trail_Fade);
                ImGui::Checkbox(XS("glow").c_str(), &Globals::Visuals::Trail_Glow);
                ImGui::Checkbox(XS("rainbow").c_str(), &Globals::Visuals::Trail_Rainbow);
            }

            ui::section_divider();

            if (ui::feature_matches(XS("hit sound").c_str()) || ui::feature_matches(XS("hitsound").c_str()))
            {
                ImGui::Checkbox(XS("hit sound").c_str(), &Globals::Settings::Hitsound);
                if (Globals::Settings::Hitsound)
                {
                    if (Globals::Settings::Hitsound_Type < 0 || Globals::Settings::Hitsound_Type > 10)
                        Globals::Settings::Hitsound_Type = 0;
                    ui::combo(XS("sound").c_str(), &Globals::Settings::Hitsound_Type,
                        XS("Among Us\0Skeet\0Beep\0Bonk\0Bubble\0COD\0CS:GO\0Fairy\0Fatality\0Osu\0Neverlose\0").c_str());
                    if (Globals::Settings::Hitsound_Method < 0 || Globals::Settings::Hitsound_Method > 2)
                        Globals::Settings::Hitsound_Method = 1;
                    ui::combo(XS("sound trigger").c_str(), &Globals::Settings::Hitsound_Method,
                        XS("On Damage\0On Click\0On Ammo\0").c_str());
                }
            }

            if (ui::feature_matches(XS("hit tracers").c_str()) || ui::feature_matches(XS("tracer").c_str()))
            {
                esp_toggle(XS("hit tracers").c_str(), &Globals::Settings::Hit_Tracers,
                    XS("##hit_tracers").c_str(), Globals::Settings::Hit_Tracers_Color);
                if (Globals::Settings::Hit_Tracers)
                {
                    if (Globals::Settings::Hit_Tracers_Method < 0 || Globals::Settings::Hit_Tracers_Method > 2)
                        Globals::Settings::Hit_Tracers_Method = 1;
                    ui::combo(XS("tracer trigger").c_str(), &Globals::Settings::Hit_Tracers_Method,
                        XS("On Damage\0On Click\0On Ammo\0").c_str());
                    ImGui::SliderFloat(XS("tracer duration").c_str(), &Globals::Settings::Hit_Tracers_Duration, 0.2f, 5.f, XS("%.1f s").c_str());
                    ImGui::Checkbox(XS("curvy tracers").c_str(), &Globals::Settings::Hit_Tracers_Curvy);
                }
            }

            ui::section_divider();

            if (ui::feature_matches(XS("china hat").c_str()) || ui::feature_matches(XS("chinahat").c_str()))
            {
                esp_toggle(XS("china hat").c_str(), &Globals::Visuals::ChinaHat,
                    XS("##china_hat").c_str(), Globals::Visuals::Colors::ChinaHat);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("cone above other players' heads").c_str());
                if (Globals::Visuals::ChinaHat)
                    ImGui::Checkbox(XS("rainbow hat").c_str(), &Globals::Visuals::ChinaHat_Rainbow);
            }

            if (ui::feature_matches(XS("sonar").c_str()))
            {
                esp_toggle(XS("sonar").c_str(), &Globals::Visuals::Sonar,
                    XS("##sonar").c_str(), Globals::Visuals::Colors::Sonar);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("expanding ring around you, with dots on nearby players").c_str());
                if (Globals::Visuals::Sonar)
                {
                    ImGui::SliderFloat(XS("sonar range").c_str(), &Globals::Visuals::Sonar_Range, 10.f, 400.f, XS("%.0f").c_str());
                    ImGui::SliderFloat(XS("sonar thickness").c_str(), &Globals::Visuals::Sonar_Thickness, 0.5f, 6.f, XS("%.1f").c_str());
                    ImGui::TextUnformatted(XS("sonar dots").c_str());
                    color_swatch(XS("##sonar_dot").c_str(), Globals::Visuals::Colors::Sonar_Dot);
                }
            }

            ui::section_divider();

            if (ui::feature_matches(XS("notifications").c_str()) || ui::feature_matches(XS("notify").c_str())
                || ui::feature_matches(XS("hit").c_str()) || ui::feature_matches(XS("kills").c_str()))
            {
                ImGui::Checkbox(XS("hit notifications").c_str(), &Globals::Settings::Notify_Enabled);
                if (Globals::Settings::Notify_Enabled)
                {
                    ImGui::Checkbox(XS("notify hits").c_str(), &Globals::Settings::Notify_Hit);
                    ImGui::Checkbox(XS("notify kills").c_str(), &Globals::Settings::Notify_Kill);
                    ImGui::SliderFloat(XS("notify duration").c_str(), &Globals::Settings::Notify_Duration, 1.f, 12.f, XS("%.1f s").c_str());
                    ui::combo(XS("notify side").c_str(), &Globals::Settings::Notify_Position,
                        XS("Top Right\0Top Left\0Bottom Right\0Bottom Left\0").c_str());
                    if (Globals::Settings::Notify_Position < 0 || Globals::Settings::Notify_Position > 3)
                        Globals::Settings::Notify_Position = 3;
                }
            }
            ImGui::PopItemWidth();
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("visuals_effects_main").c_str(), &effects_h, 100);

        static int world_h = 240;
        if (ui::begin_child_right(XS("world").c_str(), world_h, XS("visuals_world_bundle").c_str()))
        {
            ImGui::PushItemWidth(-1.f);
            if (ui::feature_matches(XS("world chams").c_str()))
            {
                esp_toggle(XS("world chams").c_str(), &Globals::Visuals::World_Chams,
                    XS("##world_chams").c_str(), Globals::Visuals::Colors::World_Chams);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("restyle the map around players. world chams override map chams").c_str());
                if (Globals::Visuals::World_Chams)
                {
                    if (Globals::Visuals::World_Chams_Style < 0 || Globals::Visuals::World_Chams_Style > 7)
                        Globals::Visuals::World_Chams_Style = 2;
                    ui::combo(XS("world style").c_str(), &Globals::Visuals::World_Chams_Style,
                        XS("X-Ray\0Ghost\0Wireframe\0Colored Frame\0Colored\0Smoke (No Shadow)\0Smoke\0Invisible\0").c_str());
                    if (Globals::Visuals::World_Chams_Style == 3 || Globals::Visuals::World_Chams_Style == 4)
                    {
                        if (Globals::Visuals::World_Chams_Palette < 0 || Globals::Visuals::World_Chams_Palette > 6)
                            Globals::Visuals::World_Chams_Palette = 3;
                        ui::combo(XS("world palette").c_str(), &Globals::Visuals::World_Chams_Palette,
                            XS("Red\0Green\0Orange\0Blue\0Pink\0Cyan\0White\0").c_str());
                    }
                }
            }
            ui::section_divider();
            if (ui::feature_matches(XS("map chams rtx reflection").c_str()))
            {
                esp_toggle(XS("map chams / rtx").c_str(), &Globals::Visuals::Map_Chams,
                    XS("##map_chams").c_str(), Globals::Visuals::Colors::Map_Chams);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("world materials only (players use native chams). world chams override this").c_str());
                if (Globals::Visuals::Map_Chams)
                {
                    if (Globals::Visuals::Map_Chams_Theme < 0 || Globals::Visuals::Map_Chams_Theme > 4)
                        Globals::Visuals::Map_Chams_Theme = 0;
                    ui::combo(XS("map theme").c_str(), &Globals::Visuals::Map_Chams_Theme,
                        XS("Default\0Cold\0Warm\0Neon\0Noir\0").c_str());
                    ImGui::SliderFloat(XS("color strength").c_str(), &Globals::Visuals::Map_Chams_Color_Strength, 0.f, 1.f, XS("%.2f").c_str());
                    ImGui::SliderFloat(XS("shine").c_str(), &Globals::Visuals::Map_Chams_Shine, 0.f, 1.f, XS("%.2f").c_str());
                    ImGui::SliderFloat(XS("reflection").c_str(), &Globals::Visuals::Map_Reflection_Strength, 0.f, 1.f, XS("%.2f").c_str());
                    ImGui::Checkbox(XS("reflect sky").c_str(), &Globals::Visuals::Map_Reflect_Sky);
                    ImGui::Checkbox(XS("reflect objects").c_str(), &Globals::Visuals::Map_Reflect_Objects);
                    ImGui::SliderFloat(XS("rtx sharpness").c_str(), &Globals::Visuals::Map_RTX_Sharpness, 0.f, 1.f, XS("%.2f").c_str());
                    ImGui::SliderFloat(XS("rtx fresnel").c_str(), &Globals::Visuals::Map_RTX_Fresnel, 0.2f, 4.f, XS("%.2f").c_str());
                }
            }
            ImGui::PopItemWidth();
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("visuals_world_bundle").c_str(), &world_h, 160);
    }
    else if (vis_sub == 2)
    {
        static int camera_h = 200;

        if (ui::begin_child_left(XS("camera").c_str(), camera_h, XS("visuals_camera_main").c_str()))
        {
            ImGui::PushItemWidth(-1.f);
            ImGui::Checkbox(XS("fov changer").c_str(), &Globals::Settings::FOV_Enabled);
            if (Globals::Settings::FOV_Enabled)
                ImGui::SliderFloat(XS("fov##fov").c_str(), &Globals::Settings::FOV_Value, 30.f, 120.f, XS("%.0f deg").c_str());

            ui::align_toggle_row();
            ImGui::Checkbox(XS("zoom").c_str(), &Globals::Settings::Zoom_Enabled);
            {
                const std::string zoom_key_label = ui::keybind_label(
                    Globals::Settings::Zoom_Key, zoom_key_awaiting, Globals::Settings::Zoom_Key_Mode, 2);
                if (ui::keybind_pill("zoom_bind", zoom_key_awaiting, zoom_key_label.c_str()))
                {
                    if (zoom_key_awaiting)
                        zoom_key_awaiting = false;
                    else
                        begin_key_await(&zoom_key_awaiting, zoom_key_prev);
                }
                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##zoom_mode").c_str());
                if (ui::begin_popup_boxed(XS("##zoom_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::Zoom_Key_Mode == 0))
                        Globals::Settings::Zoom_Key_Mode = 0;
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::Zoom_Key_Mode == 1))
                        Globals::Settings::Zoom_Key_Mode = 1;
                    if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::Zoom_Key_Mode == 2))
                        Globals::Settings::Zoom_Key_Mode = 2;
                    ui::end_popup_boxed();
                }
            }
            if (Globals::Settings::Zoom_Enabled)
            {
                float zoom_amount = 65.f - Globals::Settings::Zoom_Value;
                if (zoom_amount < 5.f) zoom_amount = 5.f;
                if (zoom_amount > 60.f) zoom_amount = 60.f;
                if (ImGui::SliderFloat(XS("zoom amount").c_str(), &zoom_amount, 5.f, 60.f, XS("%.0f").c_str()))
                    Globals::Settings::Zoom_Value = 65.f - zoom_amount;
            }
            ImGui::PopItemWidth();
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("visuals_camera_main").c_str(), &camera_h, 120);
    }

    update_key_await(&trail_key_awaiting, trail_key_prev, &Globals::Visuals::Trail_Key);
    update_key_await(&zoom_key_awaiting, zoom_key_prev, &Globals::Settings::Zoom_Key);
    update_key_await(&night_key_awaiting, night_key_prev, &Globals::Settings::NightMode_Key);
    ImGui::PopStyleVar();
}

#pragma optimize("", on)
