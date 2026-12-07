#include <iostream>
#include "visuals.h"
#include "../../../../Engine/Engine.h"
#include <cfloat>
#include <Clipper2Lib/include/clipper2/clipper.h>
#include <imgui/imgui.h>
#include <Globals.hxx>
#include <Windows.h>
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <string>
#include <ImGui/imgui_internal.h>
#include "../../../Graphics/Graphics.h"
#include "../../Cache/Cache.h"
#include "Core/WebAuth/skStr.h"

#define IMGUI_DEFINE_MATH_OPERATORS

#define FlotationDevice(c) ImGui::ColorConvertFloat4ToU32(ImVec4(c[0], c[1], c[2], c[3]))

// Overlay is fullscreen; W2S must use Roblox client size + ClientToScreen origin
// or boxes drift above targets (worse when far / small on screen).
struct EspView
{
    SDK::Matrix4 vm{};
    float dims_x = 0.f;
    float dims_y = 0.f;
    float view_l = 0.f;
    float view_t = 0.f;
    bool ok = false;
};

static EspView ResolveEspView()
{
    EspView ctx{};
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

    const SDK::Vector2 ve = Globals::VisualEngine.Get_Dimensions();
    ctx.dims_x = ve.x;
    ctx.dims_y = ve.y;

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
                ctx.dims_x = w;
                ctx.dims_y = h;
                POINT o{ 0, 0 };
                if (ClientToScreen(roblox, &o))
                {
                    ctx.view_l = float(o.x);
                    ctx.view_t = float(o.y);
                }
            }
        }
    }

    ctx.ok = ctx.dims_x > 1.f && ctx.dims_y > 1.f;
    return ctx;
}

static bool ProjectWorld(const EspView& ctx, const SDK::Vector3& world, float& out_x, float& out_y)
{
    if (!ctx.ok)
        return false;

    SDK::Vector4 q;
    q.x = world.x * ctx.vm.data[0] + world.y * ctx.vm.data[1] + world.z * ctx.vm.data[2] + ctx.vm.data[3];
    q.y = world.x * ctx.vm.data[4] + world.y * ctx.vm.data[5] + world.z * ctx.vm.data[6] + ctx.vm.data[7];
    q.z = world.x * ctx.vm.data[8] + world.y * ctx.vm.data[9] + world.z * ctx.vm.data[10] + ctx.vm.data[11];
    q.w = world.x * ctx.vm.data[12] + world.y * ctx.vm.data[13] + world.z * ctx.vm.data[14] + ctx.vm.data[15];
    if (q.w < 0.15f)
        return false;

    const float inv = 1.f / q.w;
    out_x = ctx.view_l + (ctx.dims_x * 0.5f * q.x * inv) + (ctx.dims_x * 0.5f);
    out_y = ctx.view_t + (-(ctx.dims_y * 0.5f * q.y * inv) + (ctx.dims_y * 0.5f));
    return std::isfinite(out_x) && std::isfinite(out_y);
}

static ImVec2 EspTracerOrigin(const EspView& ctx)
{
    if (Globals::Visuals::Snapline_Origin == 1)
    {
        POINT cursor{};
        if (GetCursorPos(&cursor))
            return ImVec2(static_cast<float>(cursor.x), static_cast<float>(cursor.y));
    }
    // Camera: bottom-center of the Roblox client.
    return ImVec2(ctx.view_l + ctx.dims_x * 0.5f, ctx.view_t + ctx.dims_y);
}

static void DrawCircleEsp(ImDrawList* draw, const EspView& ctx,
    const SDK::Vector3& center, float y0, float y1, float radius, ImU32 color)
{
    if (!draw || radius < 0.2f)
        return;

    const float height = (std::max)(1.5f, y1 - y0);
    const float cx = center.x;
    const float cz = center.z;

    auto ProjectPt = [&](float x, float y, float z, ImVec2& out) -> bool
    {
        return ProjectWorld(ctx, SDK::Vector3{ x, y, z }, out.x, out.y);
    };

    auto DrawEdge = [&](float x0, float yA, float z0, float x1, float yB, float z1)
    {
        ImVec2 a{}, b{};
        if (ProjectPt(x0, yA, z0, a) && ProjectPt(x1, yB, z1, b))
            draw->AddLine(a, b, color, 1.35f);
    };

    if (Globals::Visuals::CircleESP_Box)
    {
        const float hw = radius;
        const float hd = radius;
        // Bottom face
        DrawEdge(cx - hw, y0, cz - hd, cx + hw, y0, cz - hd);
        DrawEdge(cx + hw, y0, cz - hd, cx + hw, y0, cz + hd);
        DrawEdge(cx + hw, y0, cz + hd, cx - hw, y0, cz + hd);
        DrawEdge(cx - hw, y0, cz + hd, cx - hw, y0, cz - hd);
        // Top face
        DrawEdge(cx - hw, y1, cz - hd, cx + hw, y1, cz - hd);
        DrawEdge(cx + hw, y1, cz - hd, cx + hw, y1, cz + hd);
        DrawEdge(cx + hw, y1, cz + hd, cx - hw, y1, cz + hd);
        DrawEdge(cx - hw, y1, cz + hd, cx - hw, y1, cz - hd);
        // Pillars
        DrawEdge(cx - hw, y0, cz - hd, cx - hw, y1, cz - hd);
        DrawEdge(cx + hw, y0, cz - hd, cx + hw, y1, cz - hd);
        DrawEdge(cx + hw, y0, cz + hd, cx + hw, y1, cz + hd);
        DrawEdge(cx - hw, y0, cz + hd, cx - hw, y1, cz + hd);
    }

    // Bounce between floor and ceiling of the volume.
    const float wave = (std::sinf(static_cast<float>(ImGui::GetTime()) * 2.6f) + 1.f) * 0.5f;
    const float cy = y0 + height * wave;

    constexpr int segs = 48;
    ImVec2 pts[segs];
    int valid = 0;
    for (int i = 0; i < segs; ++i)
    {
        const float ang = (6.2831853f * static_cast<float>(i)) / static_cast<float>(segs);
        ImVec2 p{};
        if (ProjectPt(cx + radius * std::cosf(ang), cy, cz + radius * std::sinf(ang), p))
            pts[valid++] = p;
    }
    if (valid < 6)
        return;

    draw->AddPolyline(pts, valid, color, ImDrawFlags_Closed, 2.0f);
}

static void DrawEspTracer(ImDrawList* draw, const ImVec2& start, const ImVec2& end, ImU32 color)
{
    if (!draw)
        return;
    const float dx = end.x - start.x, dy = end.y - start.y;
    if (dx * dx + dy * dy < 1.f)
        return;

    constexpr float thickness = 1.f;
    constexpr float outline = 2.5f;

    if (Globals::Visuals::Snapline_Curvy)
    {
        const float midX = (start.x + end.x) * 0.5f;
        const float midY = (start.y + end.y) * 0.5f;
        const ImVec2 control(midX, midY + 250.0f);
        constexpr int segments = 35;
        for (int i = 0; i < segments; ++i)
        {
            const float t0 = i / static_cast<float>(segments);
            const float t1 = (i + 1) / static_cast<float>(segments);
            const float u0 = 1.f - t0, u1 = 1.f - t1;
            const ImVec2 p0(
                u0 * u0 * start.x + 2.f * u0 * t0 * control.x + t0 * t0 * end.x,
                u0 * u0 * start.y + 2.f * u0 * t0 * control.y + t0 * t0 * end.y);
            const ImVec2 p1(
                u1 * u1 * start.x + 2.f * u1 * t1 * control.x + t1 * t1 * end.x,
                u1 * u1 * start.y + 2.f * u1 * t1 * control.y + t1 * t1 * end.y);
            draw->AddLine(p0, p1, IM_COL32(0, 0, 0, 255), outline);
            draw->AddLine(p0, p1, color, thickness);
        }
        return;
    }

    draw->AddLine(start, end, IM_COL32(0, 0, 0, 255), outline);
    draw->AddLine(start, end, color, thickness);
}

static void DrawFullBox(ImDrawList* Draw, ImVec2 Min, ImVec2 Max, ImU32 col)
{
    // Explicit closed polyline = all 4 sides every time.
    const ImVec2 pts[4] = {
        Min,
        ImVec2(Max.x, Min.y),
        Max,
        ImVec2(Min.x, Max.y),
    };
    Draw->AddPolyline(pts, 4, IM_COL32(0, 0, 0, 255), ImDrawFlags_Closed, 3.f);
    Draw->AddPolyline(pts, 4, col, ImDrawFlags_Closed, 1.f);
}

static ImU32 FillWithTransparency(const float col[4], float transparency)
{
    const float a = ImClamp(col[3] * ImClamp(transparency, 0.f, 1.f), 0.f, 1.f);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(col[0], col[1], col[2], a));
}

static ImU32 ApplyAlphaMul(ImU32 col, float mul)
{
    ImVec4 c = ImGui::ColorConvertU32ToFloat4(col);
    c.w = ImClamp(c.w * ImClamp(mul, 0.f, 1.f), 0.f, 1.f);
    return ImGui::ColorConvertFloat4ToU32(c);
}

static float EspFontSize()
{
    const float s = Globals::Visuals::Esp_Scale;
    return ImGui::GetFontSize() * ((s > 0.05f) ? s : 1.f);
}

static ImVec2 EspTextSize(const char* text)
{
    ImFont* font = ImGui::GetFont();
    const float sz = EspFontSize();
    if (font)
        return font->CalcTextSizeA(sz, FLT_MAX, 0.f, text ? text : "");
    return ImGui::CalcTextSize(text);
}

static void Outline(const ImVec2& Pos, const char* Text, const float Col[4])
{
    if (!Text || !*Text)
        return;

    ImDrawList* Draw = ImGui::GetBackgroundDrawList();
    Draw->Flags &= ~ImDrawListFlags_AntiAliasedLines;

    ImGui::PushFont(Tahoma_BoldXP);

    const ImVec2 Position(std::roundf(Pos.x), std::roundf(Pos.y));

    const ImU32 Col1 = ImGui::ColorConvertFloat4ToU32(ImVec4(Col[0], Col[1], Col[2], Col[3]));
    const ImU32 Col2 = IM_COL32(0, 0, 0, 255);

    static constexpr ImVec2 Offsets[8] = {
        {-1.f,  0.f}, {1.f,  0.f},
        { 0.f, -1.f}, {0.f,  1.f},
        {-1.f, -1.f}, {1.f, -1.f},
        {-1.f,  1.f}, {1.f,  1.f}
    };

    const float Font_Size = EspFontSize();

    for (const ImVec2& o : Offsets)
        Draw->AddText(nullptr, Font_Size, Position + o, Col2, Text);

    Draw->AddText(nullptr, Font_Size, Position, Col1, Text);

    ImGui::PopFont();
}

static bool Same_Team(const SDK::Player& Player)
{
    if (!Globals::Settings::Team_Check)
        return false;
    const std::uint64_t local_team = Globals::LocalPlayer.Team.Address;
    const std::uint64_t entity_team = Player.Team.Address;
    return local_team != 0 && entity_team != 0 && local_team == entity_team;
}

static const SDK::Vector3 Corners[8] = {

    {-1,-1,-1}, {1,-1,-1}, {-1,1,-1}, {1,1,-1},
    {-1,-1, 1}, {1,-1, 1}, {-1,1, 1}, {1,1, 1}
};

namespace Visuals {


    std::vector<const SDK::Instance*> Get_Bones(const SDK::Player& Player) {

        std::vector<const SDK::Instance*> Parts;

        const bool R15 = Player.UpperTorso.Address && Player.LowerTorso.Address;
        const bool R6 = Player.Torso.Address;

        if (R15) {

            if (Player.Head.Address) Parts.push_back(&Player.Head);

            if (Player.UpperTorso.Address) Parts.push_back(&Player.UpperTorso);
            if (Player.LowerTorso.Address) Parts.push_back(&Player.LowerTorso);

            if (Player.LeftUpperArm.Address) Parts.push_back(&Player.LeftUpperArm);
            if (Player.LeftLowerArm.Address) Parts.push_back(&Player.LeftLowerArm);
            if (Player.LeftHand.Address)     Parts.push_back(&Player.LeftHand);

            if (Player.RightUpperArm.Address) Parts.push_back(&Player.RightUpperArm);
            if (Player.RightLowerArm.Address) Parts.push_back(&Player.RightLowerArm);
            if (Player.RightHand.Address)     Parts.push_back(&Player.RightHand);

            if (Player.LeftUpperLeg.Address) Parts.push_back(&Player.LeftUpperLeg);
            if (Player.LeftLowerLeg.Address) Parts.push_back(&Player.LeftLowerLeg);
            if (Player.LeftFoot.Address)     Parts.push_back(&Player.LeftFoot);

            if (Player.RightUpperLeg.Address) Parts.push_back(&Player.RightUpperLeg);
            if (Player.RightLowerLeg.Address) Parts.push_back(&Player.RightLowerLeg);
            if (Player.RightFoot.Address)     Parts.push_back(&Player.RightFoot);
        }
        else if (R6) {

            if (Player.Head.Address)  Parts.push_back(&Player.Head);
            if (Player.Torso.Address) Parts.push_back(&Player.Torso);

            if (Player.LeftArm.Address)  Parts.push_back(&Player.LeftArm);
            if (Player.RightArm.Address) Parts.push_back(&Player.RightArm);

            if (Player.LeftLeg.Address)  Parts.push_back(&Player.LeftLeg);
            if (Player.RightLeg.Address) Parts.push_back(&Player.RightLeg);
        }
        else {

            for (const auto& Bone : Player.Bones) {

                if (Bone.Address)
                    Parts.push_back(&Bone);
            }

            if (Parts.empty()) {

                if (Player.HumanoidRootPart.Address) Parts.push_back(&Player.HumanoidRootPart);
                if (Player.Head.Address)             Parts.push_back(&Player.Head);
                if (Player.Torso.Address)            Parts.push_back(&Player.Torso);
                if (Player.UpperTorso.Address)       Parts.push_back(&Player.UpperTorso);
                if (Player.LowerTorso.Address)       Parts.push_back(&Player.LowerTorso);
            }
        }
        return Parts;
    }

    static bool NeedsHeavyEsp()
    {
        using namespace Globals::Visuals;
        return Enabled || Box || Box_Fill || Healthbar || Health || Name || Distance
            || Rig_Type || Tool || Skeleton || Chams || Snapline || CircleESP
            || Movement_Status || HeadDot || Flags || Glow;
    }

    static bool ReadPart(std::uintptr_t address, SDK::Vector3& pos, SDK::Matrix3& rot)
    {
        if (!address || !Driver || !Driver->Get_Handle())
            return false;
        const std::uintptr_t prim = Driver->Read<std::uintptr_t>(address + Offsets::BasePart::Primitive);
        if (!prim)
            return false;
        pos = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
        rot = Driver->Read<SDK::Matrix3>(prim + Offsets::Primitive::Rotation);
        return std::isfinite(pos.x) && std::isfinite(pos.y) && std::isfinite(pos.z);
    }

    static void DrawCrosshair(ImDrawList* draw, const EspView& view)
    {
        if (!draw || !Globals::Visuals::Crosshair || !view.ok)
            return;
        const float cx = std::floor(view.view_l + view.dims_x * 0.5f) + 0.5f;
        const float cy = std::floor(view.view_t + view.dims_y * 0.5f) + 0.5f;
        float size = Globals::Visuals::Crosshair_Size;
        float gap = Globals::Visuals::Crosshair_Gap;
        float thick = Globals::Visuals::Crosshair_Thickness;
        if (!(size > 1.f)) size = 8.f;
        if (gap < 0.f) gap = 0.f;
        if (!(thick > 0.5f)) thick = 1.5f;
        const int style = Globals::Visuals::Crosshair_Style;
        const ImU32 col = FlotationDevice(Globals::Visuals::Colors::Crosshair);
        const ImU32 outline = FlotationDevice(Globals::Visuals::Colors::Crosshair_Outline);
        const bool use_outline = Globals::Visuals::Crosshair_Outline;
        const ImDrawListFlags saved_flags = draw->Flags;
        draw->Flags |= ImDrawListFlags_AntiAliasedLines;

        auto stroke = [&](float x0, float y0, float x1, float y1)
        {
            if (use_outline)
                draw->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), outline, thick + 1.0f);
            draw->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), col, thick);
        };

        if (style == 1)
        {
            const float r = (std::max)(1.5f, size * 0.35f);
            if (use_outline)
                draw->AddCircleFilled(ImVec2(cx, cy), r + 1.2f, outline, 16);
            draw->AddCircleFilled(ImVec2(cx, cy), r, col, 16);
        }
        else if (style == 2)
        {
            const float r = size + gap;
            if (use_outline)
                draw->AddCircle(ImVec2(cx, cy), r, outline, 32, thick + 1.4f);
            draw->AddCircle(ImVec2(cx, cy), r, col, 32, thick);
        }
        else if (style == 4)
        {
            stroke(cx - gap - size, cy, cx + gap + size, cy);
            stroke(cx, cy, cx, cy + gap + size);
        }
        else if (style == 5)
        {
            const float half = size + gap;
            stroke(cx - half, cy - half, cx + half, cy - half);
            stroke(cx + half, cy - half, cx + half, cy + half);
            stroke(cx + half, cy + half, cx - half, cy + half);
            stroke(cx - half, cy + half, cx - half, cy - half);
        }
        else
        {
            stroke(cx - gap - size, cy, cx - gap, cy);
            stroke(cx + gap, cy, cx + gap + size, cy);
            stroke(cx, cy - gap - size, cx, cy - gap);
            stroke(cx, cy + gap, cx, cy + gap + size);
            if (style == 3)
            {
                const float r = (std::max)(1.2f, thick);
                if (use_outline)
                    draw->AddCircleFilled(ImVec2(cx, cy), r + 1.f, outline, 12);
                draw->AddCircleFilled(ImVec2(cx, cy), r, col, 12);
            }
        }
        draw->Flags = saved_flags;
    }

    static void DrawOffscreenArrow(ImDrawList* draw, const EspView& view, const SDK::Vector3& cam, const SDK::Vector3& world, float distance_m)
    {
        float sx = 0.f, sy = 0.f;
        const bool projected = ProjectWorld(view, world, sx, sy);
        const float left = view.view_l;
        const float top = view.view_t;
        const float right = view.view_l + view.dims_x;
        const float bottom = view.view_t + view.dims_y;
        if (projected && sx >= left && sx <= right && sy >= top && sy <= bottom)
            return;

        SDK::Vector3 delta{ world.x - cam.x, 0.f, world.z - cam.z };
        float len = delta.magnitude();
        if (len < 1e-4f)
        {
            delta = SDK::Vector3{ world.x - cam.x, world.y - cam.y, world.z - cam.z };
            len = delta.magnitude();
        }
        if (len < 1e-4f)
            return;
        delta = delta / len;

        const float angle = std::atan2(delta.z, delta.x);
        const float cx = view.view_l + view.dims_x * 0.5f;
        const float cy = view.view_t + view.dims_y * 0.5f;
        const float radius = Globals::Visuals::OffscreenArrows_Radius > 20.f
            ? Globals::Visuals::OffscreenArrows_Radius : 150.f;
        const float s = Globals::Visuals::OffscreenArrows_Size > 2.f
            ? Globals::Visuals::OffscreenArrows_Size : 12.f;
        const float dx = std::cos(angle);
        const float dy = std::sin(angle);
        const ImVec2 p1(cx + dx * radius, cy + dy * radius);
        const ImVec2 p2(p1.x - (dx + dy) * s, p1.y - (dy - dx) * s);
        const ImVec2 p3(p1.x - (dx - dy) * s, p1.y - (dy + dx) * s);
        const ImU32 fill = FlotationDevice(Globals::Visuals::Colors::OffscreenArrows);
        draw->AddTriangleFilled(p1, p2, p3, fill);
        draw->AddTriangle(p1, p2, p3, IM_COL32(0, 0, 0, 220), 1.f);

        if (Globals::Visuals::OffscreenArrows_Distance && distance_m > 0.f)
        {
            ImGui::PushFont(Tahoma_BoldXP);
            char buffer[16];
            std::snprintf(buffer, sizeof(buffer), XS("[%dm]").c_str(), static_cast<int>(distance_m));
            const ImVec2 text_size = EspTextSize(buffer);
            ImGui::PopFont();
            const float label_offset = s + 4.f;
            const ImVec2 text_pos(
                p1.x + dx * label_offset - text_size.x * 0.5f,
                p1.y + dy * label_offset - text_size.y * 0.5f);
            Outline(text_pos, buffer, Globals::Visuals::Colors::Distance);
        }
    }

    static void DrawViewAngle(ImDrawList* draw, const EspView& view, const SDK::Player& player)
    {
        if (!player.Head.Address)
            return;
        SDK::Vector3 pos{};
        SDK::Matrix3 rot{};
        if (!ReadPart(player.Head.Address, pos, rot))
            return;
        const SDK::Vector3 forward{ -rot.data[2], -rot.data[5], -rot.data[8] };
        float length = Globals::Visuals::ViewAngles_Length;
        if (!(length > 0.5f))
            length = 12.f;
        const SDK::Vector3 end = pos + forward * length;
        float ax = 0.f, ay = 0.f, bx = 0.f, by = 0.f;
        if (!ProjectWorld(view, pos, ax, ay) || !ProjectWorld(view, end, bx, by))
            return;
        float thick = Globals::Visuals::ViewAngles_Thickness;
        if (!(thick > 0.5f))
            thick = 1.5f;
        const ImU32 col = FlotationDevice(Globals::Visuals::Colors::ViewAngles);
        draw->AddLine(ImVec2(ax, ay), ImVec2(bx, by), IM_COL32(0, 0, 0, 220), thick + 1.4f);
        draw->AddLine(ImVec2(ax, ay), ImVec2(bx, by), col, thick);
    }

    void RunService()
    {
        if (Globals::VisualEngine.Address == 0 || Globals::Datamodel.Address == 0)
            return;

        const bool markers = Globals::Visuals::ViewAngles || Globals::Visuals::OffscreenArrows;
        if (!Globals::Visuals::AnyPlayerEsp() && !Globals::Visuals::Enabled && !Globals::Visuals::Crosshair && !markers)
            return;

        ImDrawList* Draw = ImGui::GetBackgroundDrawList();
        if (!Draw)
            return;
        Draw->Flags &= ~ImDrawListFlags_AntiAliasedLines;

        const EspView view = ResolveEspView();
        if (!view.ok)
            return;

        if (Globals::Visuals::Crosshair)
            DrawCrosshair(Draw, view);

        const auto Snapshot = Globals::Player_Cache.get();
        if (!Snapshot || Snapshot->empty())
            return;

        std::shared_ptr<const std::unordered_map<std::uintptr_t, Cache::Quick_Prim>> quick;
        {
            std::lock_guard<std::mutex> lock(Cache::Quick_Mutex);
            quick = Cache::Quick_Map;
        }

        struct PrimXform {
            SDK::Vector3 Position{};
            SDK::Vector3 Size{};
            SDK::Matrix3 Rotation{};
            bool ok = false;
        };

        auto ResolvePrim = [&](std::uintptr_t address) -> PrimXform {
            PrimXform out{};
            if (!address || !Driver || !Driver->Get_Handle())
                return out;

            // Live position/rotation every frame — cached Quick_Prim samples are what
            // made ESP trail behind movement. Size can stay cached (changes rarely).
            const std::uintptr_t prim =
                Driver->Read<std::uintptr_t>(address + Offsets::BasePart::Primitive);
            if (!prim)
                return out;

            out.Position = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
            out.Rotation = Driver->Read<SDK::Matrix3>(prim + Offsets::Primitive::Rotation);

            if (quick)
            {
                const auto it = quick->find(address);
                if (it != quick->end() &&
                    (it->second.Size.x != 0.f || it->second.Size.y != 0.f || it->second.Size.z != 0.f))
                {
                    out.Size = it->second.Size;
                }
            }
            if (out.Size.x == 0.f && out.Size.y == 0.f && out.Size.z == 0.f)
                out.Size = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Size);

            out.ok = (out.Size.x != 0.f || out.Size.y != 0.f || out.Size.z != 0.f)
                && std::isfinite(out.Position.x) && std::isfinite(out.Position.y)
                && std::isfinite(out.Position.z);
            return out;
        };

        const bool exclusive_targets = Globals::Has_Manual_Targets();

        for (const auto& Player : *Snapshot)
        {
            if (!Player.Character.Address)
                continue;

            const bool is_self =
                (Player.Local_Player) ||
                (Player.HumanoidRootPart.Address != 0 &&
                 Player.HumanoidRootPart.Address == Globals::LocalPlayer.HumanoidRootPart.Address) ||
                (Player.UserID != 0 && Player.UserID == Globals::LocalPlayer.UserID);
            if (is_self && !Globals::Visuals::Client_Esp)
                continue;

            const bool targeted = Globals::Is_Manual_Target(Player);

            if (exclusive_targets && !is_self && !targeted)
                continue;

            if (Globals::Settings::Distance_Limiter && Globals::Settings::Limit_Distance > 0.f
                && Player.Distance > Globals::Settings::Limit_Distance)
                continue;

            // Synthetic UserID bit (workspace bots / UserID==0) — same as aim/radar.
            if (Globals::Settings::NPC_Check && (Player.UserID & (1ULL << 63)))
                continue;

            if (Globals::Settings::KO_Check && Player.KO)
                continue;

            if (Globals::Settings::Grabbed_Check && Player.Grabbed)
                continue;

            if (Same_Team(Player))
                continue;

            if (markers)
            {
                SDK::Vector3 cam = Globals::Camera.Address
                    ? Globals::Camera.Get_CameraPos()
                    : SDK::Vector3{};
                if (Globals::Visuals::OffscreenArrows && Player.HumanoidRootPart.Address)
                {
                    SDK::Vector3 root{};
                    SDK::Matrix3 root_rot{};
                    if (ReadPart(Player.HumanoidRootPart.Address, root, root_rot))
                        DrawOffscreenArrow(Draw, view, cam, root, Player.Distance);
                }
                if (Globals::Visuals::ViewAngles)
                    DrawViewAngle(Draw, view, Player);
            }
            if (!NeedsHeavyEsp())
                continue;

            if (!Player.Head.Address) continue;

            const PrimXform HeadX = ResolvePrim(Player.Head.Address);
            if (!HeadX.ok) continue;

            float head_sx = 0.f, head_sy = 0.f;
            if (!ProjectWorld(view, HeadX.Position, head_sx, head_sy))
                continue;

            float Left = FLT_MAX, Top = FLT_MAX, Right = -FLT_MAX, Bottom = -FLT_MAX;
            bool Valid = false;

            auto Bones = Visuals::Get_Bones(Player);
            if (Bones.empty()) continue;

            for (auto* Inst : Bones) {
                if (!Inst || !Inst->Address) continue;

                PrimXform X = ResolvePrim(Inst->Address);
                if (!X.ok) continue;

                SDK::Vector3 Size = X.Size;
                const auto& Position = X.Position;
                const auto& Rotation = X.Rotation;

                if (Globals::GameID == 292439477)
                {
                    const auto Part = SDK::Part(Inst->Address);
                    std::string partName;
                    try { partName = Part.Name(); } catch (...) { partName.clear(); }

                    if (partName.find(XS("Other_").c_str()) != std::string::npos) {
                        Size = { 1.f, 2.f, 1.f };
                    }
                    else if (partName == XS("Head").c_str()) {
                        Size = { 1.f, 1.f, 1.f };
                    }
                    else if (partName == XS("Torso").c_str()) {
                        Size = { 2.f, 2.f, 1.f };
                    }
                }

                if (Size.x == 0.f && Size.y == 0.f && Size.z == 0.f)
                    continue;

                for (const auto& LocalCorners : Corners) {
                    SDK::Vector3 Offset{
                        LocalCorners.x * Size.x * 0.5f,
                        LocalCorners.y * Size.y * 0.5f,
                        LocalCorners.z * Size.z * 0.5f
                    };

                    SDK::Vector3 World = Position + Rotation * Offset;
                    float sx = 0.f, sy = 0.f;
                    if (!ProjectWorld(view, World, sx, sy))
                        continue;

                    Valid = true;
                    Left = (std::min)(Left, sx);
                    Top = (std::min)(Top, sy);
                    Right = (std::max)(Right, sx);
                    Bottom = (std::max)(Bottom, sy);
                }
            }

            if (!Valid || Left >= Right || Top >= Bottom) continue;

            ImVec2 Pos(Left - 1.f, Top - 1.f);
            ImVec2 Size((Right - Left) + 2.f, (Bottom - Top) + 2.f);

            if (Globals::Visuals::Snapline)
            {
                if (ImDrawList* Draw = ImGui::GetBackgroundDrawList())
                {
                    const ImVec2 from = EspTracerOrigin(view);
                    const ImVec2 to(head_sx, head_sy);
                    DrawEspTracer(Draw, from, to, FlotationDevice(Globals::Visuals::Colors::Snapline));
                }
            }

            if (Globals::Visuals::CircleESP)
            {
                if (ImDrawList* Draw = ImGui::GetBackgroundDrawList())
                {
                    SDK::Vector3 center = HeadX.Position;
                    float y0 = HeadX.Position.y - 3.2f;
                    float y1 = HeadX.Position.y + 0.65f;
                    float radius = 2.0f;

                    if (Player.HumanoidRootPart.Address)
                    {
                        const PrimXform RootX = ResolvePrim(Player.HumanoidRootPart.Address);
                        if (RootX.ok)
                        {
                            center = RootX.Position;
                            y0 = RootX.Position.y - 3.0f;
                            radius = (std::max)(1.6f, (std::max)(RootX.Size.x, RootX.Size.z) * 0.85f);
                        }
                    }
                    y1 = HeadX.Position.y + 0.7f;

                    // Prefer actual feet bones when cached.
                    auto FootY = [&](std::uintptr_t addr, float& out_y) -> bool
                    {
                        if (!addr) return false;
                        const PrimXform X = ResolvePrim(addr);
                        if (!X.ok) return false;
                        out_y = X.Position.y - X.Size.y * 0.5f;
                        return true;
                    };
                    float fy = 0.f;
                    if (FootY(Player.LeftFoot.Address ? Player.LeftFoot.Address : Player.LeftLeg.Address, fy) ||
                        FootY(Player.RightFoot.Address ? Player.RightFoot.Address : Player.RightLeg.Address, fy))
                        y0 = fy;

                    DrawCircleEsp(Draw, view, center, y0, y1, radius,
                        FlotationDevice(Globals::Visuals::Colors::CircleESP));
                }
            }

            if (Globals::Visuals::Box)
            {
                if (Globals::Visuals::Box_Type == 0) {

                    Pos.x = std::round(Pos.x);
                    Pos.y = std::round(Pos.y);
                    Size.x = std::round(Size.x);
                    Size.y = std::round(Size.y);

                    ImVec2 Min = Pos;
                    ImVec2 Max = ImVec2(Pos.x + Size.x, Pos.y + Size.y);

                    if (Globals::Visuals::Box_Fill) {
                        const float fillT = Globals::Visuals::Box_Fill_Transparency;

                        if (Globals::Visuals::Box_Fill_Gradient) {

                            float time = (Globals::Visuals::Box_Fill_Gradient_Rotate) ? (float)ImGui::GetTime() * Globals::Visuals::BoxFillSpeed : 0.0f;
                            ImU32 col1 = FillWithTransparency(Globals::Visuals::Colors::BoxFill_Top, fillT);
                            ImU32 col2 = FillWithTransparency(Globals::Visuals::Colors::BoxFill_Bottom, fillT);

                            float s = sinf(time);
                            float c = cosf(time);

                            ImU32 c_tl, c_tr, c_br, c_bl;

                            if (Globals::Visuals::Box_Fill_Type == 0) {
                                c_tl = c_bl = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (s + 1.0f) * 0.5f));
                                c_tr = c_br = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (c + 1.0f) * 0.5f));
                            }
                            else if (Globals::Visuals::Box_Fill_Type == 1) {
                                c_tl = c_tr = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (s + 1.0f) * 0.5f));
                                c_bl = c_br = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (c + 1.0f) * 0.5f));
                            }
                            else {
                                c_tl = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (s + 1.0f) * 0.5f));
                                c_tr = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (c + 1.0f) * 0.5f));
                                c_br = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (-s + 1.0f) * 0.5f));
                                c_bl = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (-c + 1.0f) * 0.5f));
                            }

                            Draw->AddRectFilledMultiColor(ImVec2(Min.x + 1.f, Min.y + 1.f), ImVec2(Max.x - 1.f, Max.y - 1.f), c_tl, c_tr, c_br, c_bl);

                        }
                        else {
                            Draw->AddRectFilled(ImVec2(Min.x + 1.f, Min.y + 1.f), ImVec2(Max.x - 1.f, Max.y - 1.f), FillWithTransparency(Globals::Visuals::Colors::BoxFill_Top, fillT));
                        }
                    }

                    DrawFullBox(Draw, Min, Max, FlotationDevice(Globals::Visuals::Colors::Box));
                }

                else if (Globals::Visuals::Box_Type == 1) {

                    float X1 = Pos.x - 1.f;
                    float Y1 = Pos.y - 1.f;
                    float X2 = Pos.x + Size.x + 1.f;
                    float Y2 = Pos.y + Size.y + 1.f;

                    float Box_Width = X2 - X1;
                    float Box_Height = Y2 - Y1;

                    float Length = std::min(Box_Width, Box_Height) * 0.25f;
                    Length = std::min(Length, 50.0f);
                    Length = std::min(Length, (std::min(Box_Width, Box_Height) * 0.5f) - 1.0f);

                    float X1_Length = X1 + Length;
                    float Y1_Length = Y1 + Length;
                    float X2_Length = X2 - Length;
                    float Y2_Length = Y2 - Length;

                    if (Globals::Visuals::Box_Fill) {
                        const float fillT = Globals::Visuals::Box_Fill_Transparency;

                        if (Globals::Visuals::Box_Fill_Gradient) {

                            float time = (Globals::Visuals::Box_Fill_Gradient_Rotate) ? (float)ImGui::GetTime() * Globals::Visuals::BoxFillSpeed : 0.0f;
                            ImU32 col1 = FillWithTransparency(Globals::Visuals::Colors::BoxFill_Top, fillT);
                            ImU32 col2 = FillWithTransparency(Globals::Visuals::Colors::BoxFill_Bottom, fillT);

                            float s = sinf(time);
                            float c = cosf(time);

                            ImU32 c_tl, c_tr, c_br, c_bl;

                            if (Globals::Visuals::Box_Fill_Type == 0) {
                                c_tl = c_bl = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (s + 1.0f) * 0.5f));
                                c_tr = c_br = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (c + 1.0f) * 0.5f));
                            }
                            else if (Globals::Visuals::Box_Fill_Type == 1) {
                                c_tl = c_tr = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (s + 1.0f) * 0.5f));
                                c_bl = c_br = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (c + 1.0f) * 0.5f));
                            }
                            else {
                                c_tl = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (s + 1.0f) * 0.5f));
                                c_tr = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (c + 1.0f) * 0.5f));
                                c_br = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (-s + 1.0f) * 0.5f));
                                c_bl = ImGui::ColorConvertFloat4ToU32(ImLerp(ImGui::ColorConvertU32ToFloat4(col1), ImGui::ColorConvertU32ToFloat4(col2), (-c + 1.0f) * 0.5f));
                            }

                            Draw->AddRectFilledMultiColor(ImVec2(X1 + 2.f, Y1 + 2.f), ImVec2(X2 - 2.f, Y2 - 2.f), c_tl, c_tr, c_br, c_bl);

                        }
                        else {
                            Draw->AddRectFilled(ImVec2(X1 + 2.f, Y1 + 2.f), ImVec2(X2 - 2.f, Y2 - 2.f), FillWithTransparency(Globals::Visuals::Colors::BoxFill_Top, fillT));
                        }
                    }

                    Draw->AddRectFilled(ImVec2(X1 - 1.f, Y1 - 1.f), ImVec2(X1_Length + 1.f, Y1 + 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X1 - 1.f, Y1 - 1.f), ImVec2(X1 + 1.f, Y1_Length + 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X2_Length - 1.f, Y1 - 1.f), ImVec2(X2 + 1.f, Y1 + 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X2 - 1.f, Y1 - 1.f), ImVec2(X2 + 1.f, Y1_Length + 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X1 - 1.f, Y2 - 1.f), ImVec2(X1_Length + 1.f, Y2 + 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X1 - 1.f, Y2_Length - 1.f), ImVec2(X1 + 1.f, Y2 + 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X2_Length - 1.f, Y2 - 1.f), ImVec2(X2 + 1.f, Y2 + 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X2 - 1.f, Y2_Length - 1.f), ImVec2(X2 + 1.f, Y2 + 1.f), IM_COL32(0, 0, 0, 255));

                    Draw->AddRectFilled(ImVec2(X1 + 1.f, Y1 + 1.f), ImVec2(X1_Length + 1.f, Y1 + 2.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X1 + 1.f, Y1 + 1.f), ImVec2(X1 + 2.f, Y1_Length + 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X2_Length - 1.f, Y1 + 1.f), ImVec2(X2 - 1.f, Y1 + 2.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X2 - 2.f, Y1 + 1.f), ImVec2(X2 - 1.f, Y1_Length + 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X1 + 1.f, Y2 - 2.f), ImVec2(X1_Length + 1.f, Y2 - 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X1 + 1.f, Y2_Length - 1.f), ImVec2(X1 + 2.f, Y2 - 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X2_Length - 1.f, Y2 - 2.f), ImVec2(X2 - 1.f, Y2 - 1.f), IM_COL32(0, 0, 0, 255));
                    Draw->AddRectFilled(ImVec2(X2 - 2.f, Y2_Length - 1.f), ImVec2(X2 - 1.f, Y2 - 1.f), IM_COL32(0, 0, 0, 255));

                    Draw->AddRectFilled(ImVec2(X1, Y1), ImVec2(X1_Length, Y1 + 1.f), FlotationDevice(Globals::Visuals::Colors::Box));
                    Draw->AddRectFilled(ImVec2(X1, Y1), ImVec2(X1 + 1.f, Y1_Length), FlotationDevice(Globals::Visuals::Colors::Box));
                    Draw->AddRectFilled(ImVec2(X2_Length, Y1), ImVec2(X2, Y1 + 1.f), FlotationDevice(Globals::Visuals::Colors::Box));
                    Draw->AddRectFilled(ImVec2(X2 - 1.f, Y1), ImVec2(X2, Y1_Length), FlotationDevice(Globals::Visuals::Colors::Box));
                    Draw->AddRectFilled(ImVec2(X1, Y2 - 1.f), ImVec2(X1_Length, Y2), FlotationDevice(Globals::Visuals::Colors::Box));
                    Draw->AddRectFilled(ImVec2(X1, Y2_Length), ImVec2(X1 + 1.f, Y2), FlotationDevice(Globals::Visuals::Colors::Box));
                    Draw->AddRectFilled(ImVec2(X2_Length, Y2 - 1.f), ImVec2(X2, Y2), FlotationDevice(Globals::Visuals::Colors::Box));
                    Draw->AddRectFilled(ImVec2(X2 - 1.f, Y2_Length), ImVec2(X2, Y2), FlotationDevice(Globals::Visuals::Colors::Box));
                }
            }

            // Live humanoid read — cached Health was going stale / zero after offset flips.
            float live_hp = Player.Health;
            float live_max_hp = Player.MaxHealth;
            if (Player.Humanoid.Address)
            {
                SDK::Humanoid hum(Player.Humanoid.Address);
                const float h = hum.Get_Health();
                const float m = hum.Get_MaxHealth();
                if (std::isfinite(h) && h >= 0.f) live_hp = h;
                if (std::isfinite(m) && m > 0.f) live_max_hp = m;
            }
            if (!std::isfinite(live_hp) || live_hp < 0.f) live_hp = 0.f;
            if (!std::isfinite(live_max_hp) || live_max_hp <= 0.f) live_max_hp = 100.f;
            if (live_hp > live_max_hp) live_max_hp = live_hp;

            if (Globals::Visuals::Healthbar) {
                const float hp = live_hp;
                const float max_hp = live_max_hp;
                const float Ratio = ImClamp(hp / max_hp, 0.f, 1.f);

                if (Globals::Visuals::Healthbar_Type == 0) {

                    float Gap = static_cast<float>(Globals::Visuals::Gap);
                    float Thickness = static_cast<float>(Globals::Visuals::Thickness);

                    float X_Min = Pos.x - Gap - Thickness - 3.f;
                    float Y_Min = Pos.y - 1.f;
                    float Y_Max = Pos.y + Size.y + 1.f;

                    ImVec2 Bg_Min(X_Min - 1.f, Y_Min - 1.f);
                    ImVec2 Bg_Max(X_Min + Thickness + 1.f, Y_Max + 1.f);
                    Draw->AddRectFilled(Bg_Min, Bg_Max, IM_COL32(0, 0, 0, 255));

                    ImVec2 Empty_Min(X_Min, Y_Min);
                    ImVec2 Empty_max(X_Min + Thickness, Y_Max);
                    Draw->AddRectFilled(Empty_Min, Empty_max, IM_COL32(130, 130, 130, 150));

                    float Height = (Y_Max - Y_Min) * Ratio;
                    ImVec2 Fg_Min(X_Min, Y_Max - Height);
                    ImVec2 Fg_max(X_Min + Thickness, Y_Max);
                    Draw->AddRectFilled(Fg_Min, Fg_max, FlotationDevice(Globals::Visuals::Colors::Healthbar));
                }

                else if (Globals::Visuals::Healthbar_Type == 1) {

                    float Gap = static_cast<float>(Globals::Visuals::Gap);
                    float Thickness = static_cast<float>(Globals::Visuals::Thickness);

                    float X_Min = Pos.x - Gap - Thickness - 3.f;
                    float Y_Min = Pos.y - 1.f;
                    float Y_Max = Pos.y + Size.y + 1.f;

                    Draw->AddRectFilled(ImVec2(X_Min - 1, Y_Min - 1), ImVec2(X_Min + Thickness + 1, Y_Max + 1), IM_COL32(0, 0, 0, 255));

                    Draw->AddRectFilled(ImVec2(X_Min, Y_Min), ImVec2(X_Min + Thickness, Y_Max), IM_COL32(130, 130, 130, 150));

                    ImU32 TopColor = IM_COL32((int)(Globals::Visuals::Colors::Healthbar_Top[0] * 255), (int)(Globals::Visuals::Colors::Healthbar_Top[1] * 255), (int)(Globals::Visuals::Colors::Healthbar_Top[2] * 255), (int)(Globals::Visuals::Colors::Healthbar_Top[3] * 255));
                    ImU32 MiddleColor = IM_COL32((int)(Globals::Visuals::Colors::Healthbar_Middle[0] * 255), (int)(Globals::Visuals::Colors::Healthbar_Middle[1] * 255), (int)(Globals::Visuals::Colors::Healthbar_Middle[2] * 255), (int)(Globals::Visuals::Colors::Healthbar_Middle[3] * 255));
                    ImU32 BottomColor = IM_COL32((int)(Globals::Visuals::Colors::Healthbar_Bottom[0] * 255), (int)(Globals::Visuals::Colors::Healthbar_Bottom[1] * 255), (int)(Globals::Visuals::Colors::Healthbar_Bottom[2] * 255), (int)(Globals::Visuals::Colors::Healthbar_Bottom[3] * 255));

                    float FullHeight = Y_Max - Y_Min;
                    float HealthHeight = FullHeight * Ratio;

                    float FillMinY = Y_Max - HealthHeight;
                    float MidY = Y_Min + FullHeight * 0.5f;

                    if (FillMinY < MidY) {

                        Draw->AddRectFilledMultiColor(ImVec2(X_Min, ImMax(FillMinY, Y_Min)), ImVec2(X_Min + Thickness, MidY), TopColor, TopColor, MiddleColor, MiddleColor);
                    }

                    Draw->AddRectFilledMultiColor(ImVec2(X_Min, ImMax(FillMinY, MidY)), ImVec2(X_Min + Thickness, Y_Max), MiddleColor, MiddleColor, BottomColor, BottomColor);
                }
            }

            if (Globals::Visuals::Health)
            {
                const int hp_i = static_cast<int>(std::lround(live_hp));
                std::string HealthStr = "[" + std::to_string(hp_i) + "]";

                float X_Text = Pos.x - 6.0f;
                if (Globals::Visuals::Healthbar) {
                    X_Text -= Globals::Visuals::Thickness + Globals::Visuals::Gap;
                }


                float Y_text = Pos.y - 3.0f;

                ImGui::PushFont(Tahoma_BoldXP);
                ImVec2 Text_Size = EspTextSize(HealthStr.c_str());
                ImGui::PopFont();

                ImVec2 Text_Pos(X_Text - Text_Size.x, Y_text);

                Outline(Text_Pos, HealthStr.c_str(), Globals::Visuals::Colors::Health);
            }

            // Name baseline — also used to stack whitelist/target tags above it.

            if (Globals::Visuals::Name) {
                const float* nameCol = Globals::Visuals::Colors::Name;

                if (Globals::Visuals::Name_Type == 0) {

                    ImGui::PushFont(Tahoma_BoldXP);
                    ImVec2 Text_Size = EspTextSize(Player.Name.c_str());
                    ImGui::PopFont();

                    ImVec2 Text_Position(Pos.x + (Size.x * 0.5f) - (Text_Size.x * 0.5f), Pos.y - Text_Size.y - 3.f);

                    Outline(Text_Position, Player.Name.c_str(), nameCol);
                }

                else if (Globals::Visuals::Name_Type == 1) {

                    ImGui::PushFont(Tahoma_BoldXP);
                    ImVec2 Text_Size = EspTextSize(Player.Display_Name.c_str());
                    ImGui::PopFont();

                    ImVec2 Text_Position(Pos.x + (Size.x * 0.5f) - (Text_Size.x * 0.5f), Pos.y - Text_Size.y - 3.f);

                    Outline(Text_Position, Player.Display_Name.c_str(), nameCol);
                }

                else if (Globals::Visuals::Name_Type == 2) {

                    std::string both = Player.Name + " [" + Player.Display_Name + "]";

                    ImGui::PushFont(Tahoma_BoldXP);
                    ImVec2 Text_Size = EspTextSize(both.c_str());
                    float NameW = EspTextSize((Player.Name + " ").c_str()).x;
                    float BracketW = EspTextSize("[").x;
                    float DisplayW = EspTextSize(Player.Display_Name.c_str()).x;
                    ImGui::PopFont();

                    ImVec2 Position(Pos.x + (Size.x * 0.5f) - (Text_Size.x * 0.5f), Pos.y - Text_Size.y - 3.f);

                    Outline(Position, Player.Name.c_str(), nameCol);
                    Outline(ImVec2(Position.x + NameW, Position.y - 2.f), "[", nameCol);

                    static float white[4] = { 1.f, 1.f, 1.f, 1.f };
                    Outline(ImVec2(Position.x + NameW + BracketW, Position.y - 1.f), Player.Display_Name.c_str(), white);

                    Outline(ImVec2(Position.x + NameW + BracketW + DisplayW, Position.y - 2.f), "]", nameCol);
                }
            }

            if (Globals::Visuals::Distance) {

                ImGui::PushFont(Tahoma_BoldXP);

                char Buffer[16];
                const int dist_m = static_cast<int>(Player.Distance);
                std::snprintf(Buffer, sizeof(Buffer), XS("[%dm]").c_str(), dist_m);

                ImVec2 Text_Size = EspTextSize(Buffer);
                ImGui::PopFont();

                ImVec2 Text_Position(Pos.x + (Size.x * 0.5f) - (Text_Size.x * 0.5f), Pos.y + Size.y + 3.0f);

                Outline(Text_Position, Buffer, Globals::Visuals::Colors::Distance);
            }

            if (Globals::Visuals::Rig_Type)
            {
                ImGui::PushFont(Tahoma_BoldXP);

                // Part layout is reliable. The Humanoid::RigType byte is often
                // neither 0 nor 1, which used to draw nothing.
                const bool r15 = Player.UpperTorso.Address != 0 || Player.LowerTorso.Address != 0
                    || Player.LeftUpperArm.Address != 0 || Player.RightUpperArm.Address != 0;
                const char* rigLabel = r15 ? XS("[R15]").c_str() : XS("[R6]").c_str();

                ImVec2 Text_Size = EspTextSize(rigLabel);
                ImVec2 Text_Position(std::round(Pos.x + Size.x + 5.0f), std::round(Pos.y + 2.0f));
                Outline(Text_Position, rigLabel, Globals::Visuals::Colors::Rig_Type);
                (void)Text_Size;
                ImGui::PopFont();
            }

            if (Globals::Visuals::Tool)
            {
                std::string Cl_Name;
                const std::string toolName = Player.Tool_Name;

                if (toolName.empty()) {

                    Cl_Name = XS("[None]").c_str();
                }

                else {

                    Cl_Name.reserve(toolName.size());

                    for (char c : toolName) {

                        if (c != '[' && c != ']')
                            Cl_Name.push_back(c);
                    }

                    if (!Cl_Name.empty()) {

                        Cl_Name.insert(Cl_Name.begin(), '[');
                        Cl_Name.push_back(']');
                    }
                }

                ImGui::PushFont(Tahoma_BoldXP);
                ImVec2 Text_Size = EspTextSize(Cl_Name.c_str());
                ImGui::PopFont();

                const float esp_s = (Globals::Visuals::Esp_Scale > 0.05f) ? Globals::Visuals::Esp_Scale : 1.f;
                float Offset = Globals::Visuals::Distance ? (18.0f * esp_s) : 3.0f;

                ImVec2 Text_Position(std::round(Pos.x + (Size.x * 0.5f) - (Text_Size.x * 0.5f)), std::round(Pos.y + Size.y + Offset));

                Outline(Text_Position, Cl_Name.c_str(), Globals::Visuals::Colors::Tool);
            }


            if (Globals::Visuals::Skeleton) {

                const ImU32 SkelCol = FlotationDevice(Globals::Visuals::Colors::Skeleton);
                const ImU32 OutlineCol = IM_COL32(0, 0, 0, 255);
                const float Thickness = 1.0f;

                auto W2S = [&](const SDK::Vector3& WorldPos, ImVec2& Out) -> bool
                    {
                        float sx = 0.f, sy = 0.f;
                        if (!ProjectWorld(view, WorldPos, sx, sy))
                            return false;
                        Out.x = std::roundf(sx);
                        Out.y = std::roundf(sy);
                        return true;
                    };

                auto DrawPoly = [&](const ImVec2* Points, int Count)
                    {
                        if (Count < 2) return;
                        Draw->AddPolyline(Points, Count, OutlineCol, false, Thickness + 2.f);
                        Draw->AddPolyline(Points, Count, SkelCol, false, Thickness);
                    };

                if (Player.UpperTorso.Address && Player.LowerTorso.Address)
                {

                    auto ProcessR6Chain = [&](const SDK::Instance* const* Instances, int Count)
                        {
                            ImVec2 ScreenPoints[4];
                            int ValidCount = 0;

                            for (int i = 0; i < Count; ++i)
                            {
                                if (!Instances[i] || !Instances[i]->Address)
                                {
                                    DrawPoly(ScreenPoints, ValidCount);
                                    ValidCount = 0;
                                    continue;
                                }

                                const PrimXform BoneX = ResolvePrim(Instances[i]->Address);
                                if (!BoneX.ok)
                                {
                                    DrawPoly(ScreenPoints, ValidCount);
                                    ValidCount = 0;
                                    continue;
                                }

                                ImVec2 ScreenPos;
                                if (!W2S(BoneX.Position, ScreenPos))
                                {
                                    DrawPoly(ScreenPoints, ValidCount);
                                    ValidCount = 0;
                                    continue;
                                }

                                ScreenPoints[ValidCount++] = ScreenPos;
                            }
                            DrawPoly(ScreenPoints, ValidCount);
                        };

                    const SDK::Instance* Spine[] = { &Player.Head, &Player.UpperTorso, &Player.LowerTorso };
                    ProcessR6Chain(Spine, 3);

                    const SDK::Instance* LeftArm[] = { &Player.UpperTorso, &Player.LeftUpperArm, &Player.LeftLowerArm, &Player.LeftHand };
                    ProcessR6Chain(LeftArm, 4);

                    const SDK::Instance* RightArm[] = { &Player.UpperTorso, &Player.RightUpperArm, &Player.RightLowerArm, &Player.RightHand };
                    ProcessR6Chain(RightArm, 4);

                    const SDK::Instance* LeftLeg[] = { &Player.LowerTorso, &Player.LeftUpperLeg, &Player.LeftLowerLeg, &Player.LeftFoot };
                    ProcessR6Chain(LeftLeg, 4);

                    const SDK::Instance* RightLeg[] = { &Player.LowerTorso, &Player.RightUpperLeg, &Player.RightLowerLeg, &Player.RightFoot };
                    ProcessR6Chain(RightLeg, 4);
                }

                else if (Player.Torso.Address && Player.Head.Address)
                {
                    const PrimXform TorsoX = ResolvePrim(Player.Torso.Address);
                    const PrimXform HeadBoneX = ResolvePrim(Player.Head.Address);
                    if (!TorsoX.ok || !HeadBoneX.ok)
                        continue;

                    const SDK::Vector3& TorsoPos = TorsoX.Position;
                    const SDK::Vector3& TorsoSize = TorsoX.Size;
                    const auto& TorsoRot = TorsoX.Rotation;
                    const SDK::Vector3& HeadPos = HeadBoneX.Position;
                    const SDK::Vector3& HeadSize = HeadBoneX.Size;

                    const SDK::Vector3 ShoulderCenter = TorsoPos + TorsoRot * SDK::Vector3{ 0, TorsoSize.y * 0.2f, 0 };
                    const SDK::Vector3 HipCenter = TorsoPos - TorsoRot * SDK::Vector3{ 0, TorsoSize.y * 0.4f, 0 };
                    const SDK::Vector3 HeadBottom = HeadPos - SDK::Vector3{ 0, HeadSize.y * 0.5f, 0 };
                    const SDK::Vector3 ShoulderLeft = ShoulderCenter + TorsoRot * SDK::Vector3{ -TorsoSize.x * 0.5f, 0, 0 };
                    const SDK::Vector3 ShoulderRight = ShoulderCenter + TorsoRot * SDK::Vector3{ TorsoSize.x * 0.5f, 0, 0 };

                    auto ProcessR15Chain = [&](const SDK::Vector3* Points, int Count)
                        {
                            ImVec2 ScreenPoints[8];
                            int ValidCount = 0;
                            for (int i = 0; i < Count; ++i)
                            {
                                ImVec2 ScreenPos;
                                if (W2S(Points[i], ScreenPos))
                                    ScreenPoints[ValidCount++] = ScreenPos;
                            }
                            DrawPoly(ScreenPoints, ValidCount);
                        };

                    {
                        const SDK::Vector3 SpinePts[] = { HeadPos, HeadBottom, ShoulderCenter, HipCenter };
                        ProcessR15Chain(SpinePts, 4);
                    }

                    {
                        SDK::Vector3 ArmPts[4];
                        int Count = 0;
                        ArmPts[Count++] = ShoulderCenter;
                        ArmPts[Count++] = ShoulderLeft;

                        if (Player.LeftArm.Address)
                        {
                            const PrimXform ArmX = ResolvePrim(Player.LeftArm.Address);
                            if (ArmX.ok)
                            {
                                ArmPts[Count++] = ArmX.Position + ArmX.Rotation * SDK::Vector3{ 0, ArmX.Size.y * 0.2f, 0 };
                                ArmPts[Count++] = ArmX.Position - ArmX.Rotation * SDK::Vector3{ 0, ArmX.Size.y * 0.5f, 0 };
                            }
                        }
                        ProcessR15Chain(ArmPts, Count);
                    }

                    {
                        SDK::Vector3 ArmPts[4];
                        int Count = 0;
                        ArmPts[Count++] = ShoulderCenter;
                        ArmPts[Count++] = ShoulderRight;

                        if (Player.RightArm.Address)
                        {
                            const PrimXform ArmX = ResolvePrim(Player.RightArm.Address);
                            if (ArmX.ok)
                            {
                                ArmPts[Count++] = ArmX.Position + ArmX.Rotation * SDK::Vector3{ 0, ArmX.Size.y * 0.2f, 0 };
                                ArmPts[Count++] = ArmX.Position - ArmX.Rotation * SDK::Vector3{ 0, ArmX.Size.y * 0.5f, 0 };
                            }
                        }
                        ProcessR15Chain(ArmPts, Count);
                    }

                    {
                        SDK::Vector3 LegPts[3];
                        int Count = 0;
                        LegPts[Count++] = HipCenter;

                        if (Player.LeftLeg.Address)
                        {
                            const PrimXform LegX = ResolvePrim(Player.LeftLeg.Address);
                            if (LegX.ok)
                            {
                                LegPts[Count++] = LegX.Position + LegX.Rotation * SDK::Vector3{ 0, LegX.Size.y * 0.5f, 0 };
                                LegPts[Count++] = LegX.Position - LegX.Rotation * SDK::Vector3{ 0, LegX.Size.y * 0.5f, 0 };
                            }
                        }
                        ProcessR15Chain(LegPts, Count);
                    }

                    {
                        SDK::Vector3 LegPts[3];
                        int Count = 0;
                        LegPts[Count++] = HipCenter;

                        if (Player.RightLeg.Address)
                        {
                            const PrimXform LegX = ResolvePrim(Player.RightLeg.Address);
                            if (LegX.ok)
                            {
                                LegPts[Count++] = LegX.Position + LegX.Rotation * SDK::Vector3{ 0, LegX.Size.y * 0.5f, 0 };
                                LegPts[Count++] = LegX.Position - LegX.Rotation * SDK::Vector3{ 0, LegX.Size.y * 0.5f, 0 };
                            }
                        }
                        ProcessR15Chain(LegPts, Count);
                    }
                }
            }
        }

    }
}