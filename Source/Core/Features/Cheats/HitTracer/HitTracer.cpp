#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "HitTracer.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <cmath>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <algorithm>
#include <cctype>

#include <ImGui/imgui.h>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "Core/Graphics/Graphics.h"


#pragma optimize("", off)

namespace HitTracer
{
namespace
{
    std::vector<Tracer_t> g_tracers;
    std::mutex g_tracers_mtx;

    bool Roblox_Focused()
    {
        bool focused = false;
        const HWND fg = GetForegroundWindow();
        if (fg)
        {
            const std::string roblox_title = XS("Roblox");
            const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
            focused = roblox && (fg == roblox || IsChild(roblox, fg));
        }
        return focused;
    }

    bool Read_Part_Position(std::uintptr_t part_addr, SDK::Vector3& out)
    {
        if (!part_addr || !Driver)
        {
            return false;
        }
        const std::uintptr_t prim = Driver->Read<std::uintptr_t>(part_addr + Offsets::BasePart::Primitive);
        if (!prim)
        {
            return false;
        }
        out = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
        return true;
    }

    SDK::Vector3 Get_Camera_Pos()
    {
        SDK::Vector3 out{};
        if (Globals::Camera.Address)
            out = Globals::Camera.Get_CameraPos();
        return out;
    }

    SDK::Vector3 Get_Local_Pos()
    {
        SDK::Vector3 out{};
        Read_Part_Position(Globals::LocalPlayer.HumanoidRootPart.Address, out);
        return out;
    }

    bool Is_Zero(const SDK::Vector3& v)
    {
        return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f;
    }

    bool Try_Get_Beam_Positions(SDK::Vector3& start_pos, SDK::Vector3& end_pos)
    {
        bool ok = false;
        try
        {
            SDK::Instance gun_beam(0);

            const std::uintptr_t character = Globals::LocalPlayer.Character.Address;
            if (character)
                gun_beam = SDK::Instance(character).Find_First_Child(XS("GunBeam").c_str());

            if (!gun_beam.Address && Globals::Workspace.Address)
                gun_beam = Globals::Workspace.Find_First_Child(XS("GunBeam").c_str());

            if (!gun_beam.Address && Globals::Datamodel.Address)
            {
                SDK::Instance replicated = Globals::Datamodel.Find_First_Child_Of_Class(XS("ReplicatedStorage").c_str());
                if (replicated.Address)
                    gun_beam = replicated.Find_First_Child(XS("GunBeam").c_str());
            }

            if (gun_beam.Address)
            {
                SDK::Instance attachment0 = gun_beam.Find_First_Child(XS("Attachment0").c_str());
                SDK::Instance attachment1 = gun_beam.Find_First_Child(XS("Attachment1").c_str());

                if (attachment0.Address && attachment1.Address)
                {
                    const std::uintptr_t parent0 = Driver->Read<std::uintptr_t>(attachment0.Address + Offsets::Instance::Parent);
                    const std::uintptr_t parent1 = Driver->Read<std::uintptr_t>(attachment1.Address + Offsets::Instance::Parent);

                    if (parent0 && parent1 &&
                        Read_Part_Position(parent0, start_pos) &&
                        Read_Part_Position(parent1, end_pos))
                        ok = true;
                }
            }
        }
        catch (...) {}
        return ok;
    }

    bool Try_Get_Target_Point(SDK::Vector3& end_pos)
    {
        bool ok = false;
        const std::uintptr_t hum = Globals::LocalPlayer.Humanoid.Address;
        if (hum && Driver)
        {
            end_pos = Driver->Read<SDK::Vector3>(hum + Offsets::Humanoid::TargetPoint);
            ok = true;
        }
        return ok;
    }

    SDK::Instance Find_Local_Tool()
    {
        SDK::Instance tool(0);
        const std::uintptr_t character = Globals::LocalPlayer.Character.Address;
        if (character)
            tool = SDK::Instance(character).Find_First_Child_Of_Class(XS("Tool").c_str());
        return tool;
    }

    bool Ammo_Name(const std::string& name)
    {
        std::string lower = name;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return lower.find(XS("ammo").c_str()) != std::string::npos ||
               lower.find(XS("mag").c_str()) != std::string::npos ||
               lower.find(XS("clip").c_str()) != std::string::npos ||
               lower.find(XS("bullet").c_str()) != std::string::npos ||
               lower.find(XS("round").c_str()) != std::string::npos ||
               lower == XS("currentammo").c_str() || lower == XS("ammoleft").c_str() || lower == XS("ammocount").c_str();
    }

    SDK::Instance Find_Ammo_Recursive(const SDK::Instance& parent, int depth)
    {
        if (depth > 3 || !parent.Address)
            return SDK::Instance(0);

        std::vector<SDK::Instance> children = parent.Children();

        for (const auto& child : children)
        {
            if (!child.Address)
                continue;
            const std::string cls = child.Class();
            if ((cls == XS("IntValue").c_str() || cls == XS("NumberValue").c_str()) && Ammo_Name(child.Name()))
                return child;
        }

        for (const auto& child : children)
        {
            if (!child.Address)
                continue;
            const std::string cls = child.Class();
            const std::string name = child.Name();
            if (cls == XS("Script").c_str() || cls == XS("LocalScript").c_str() || cls == XS("ModuleScript").c_str() ||
                cls == XS("Folder").c_str() || cls == XS("Configuration").c_str() ||
                name == XS("Settings").c_str() || name == XS("Config").c_str() || name == XS("Data").c_str())
            {
                SDK::Instance result = Find_Ammo_Recursive(child, depth + 1);
                if (result.Address)
                    return result;
            }
        }

        return SDK::Instance(0);
    }

    SDK::Instance Find_Ammo_Value(const SDK::Instance& tool)
    {
        SDK::Instance ammo = tool.Find_First_Child(XS("Ammo").c_str());
        if (!ammo.Address) ammo = tool.Find_First_Child(XS("CurrentAmmo").c_str());
        if (!ammo.Address) ammo = tool.Find_First_Child(XS("AmmoLeft").c_str());
        if (!ammo.Address) ammo = tool.Find_First_Child(XS("Magazine").c_str());
        if (!ammo.Address) ammo = tool.Find_First_Child(XS("Mag").c_str());

        if (!ammo.Address)
        {
            SDK::Instance script = tool.Find_First_Child(XS("Script").c_str());
            if (script.Address)
            {
                ammo = script.Find_First_Child(XS("Ammo").c_str());
                if (!ammo.Address) ammo = script.Find_First_Child(XS("CurrentAmmo").c_str());
            }
        }

        if (!ammo.Address)
        {
            SDK::Instance local_script = tool.Find_First_Child(XS("LocalScript").c_str());
            if (local_script.Address)
            {
                ammo = local_script.Find_First_Child(XS("Ammo").c_str());
                if (!ammo.Address) ammo = local_script.Find_First_Child(XS("CurrentAmmo").c_str());
            }
        }

        if (!ammo.Address)
        {
            const char* containers[] = { XS("Settings").c_str(), XS("Config").c_str(), XS("Configuration").c_str(), XS("Data").c_str(), XS("Values").c_str() };
            for (const char* name : containers)
            {
                SDK::Instance container = tool.Find_First_Child(name);
                if (container.Address)
                {
                    ammo = container.Find_First_Child(XS("Ammo").c_str());
                    if (!ammo.Address) ammo = container.Find_First_Child(XS("CurrentAmmo").c_str());
                    if (ammo.Address) break;
                }
            }
        }

        if (!ammo.Address)
            ammo = Find_Ammo_Recursive(tool, 0);

        return ammo;
    }

    void Add_Tracer(const SDK::Vector3& start, const SDK::Vector3& end)
    {
        Tracer_t tracer;
        tracer.Source = start;
        tracer.Hit = end;
        tracer.Timestamp = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> lock(g_tracers_mtx);
            g_tracers.push_back(tracer);
        }
    }

    bool Detect_Health_Drop(SDK::Player* hit_player)
    {

        static std::unordered_map<std::uintptr_t, float> previous_healths;

        const auto snapshot = Globals::Player_Cache.get();
        if (!snapshot || snapshot->empty())
        {
            return false;
        }

        const std::uintptr_t local_character = Globals::LocalPlayer.Character.Address;
        const std::uint64_t local_uid = Globals::LocalPlayer.UserID;

        bool detected = false;
        std::unordered_set<std::uintptr_t> seen;
        for (const auto& player : *snapshot)
        {
            const std::uintptr_t char_addr = player.Character.Address;
            if (!char_addr)
                continue;
            if (char_addr == local_character)
                continue;
            if (local_uid != 0 && player.UserID == local_uid)
                continue;
            if (player.UserID != 0 && Globals::Is_Whitelisted(player.UserID))
                continue;

            const float hp = player.Humanoid.Address
                ? SDK::Humanoid(player.Humanoid.Address).Get_Health()
                : player.Health;
            if (!std::isfinite(hp))
                continue;

            seen.insert(char_addr);

            auto it = previous_healths.find(char_addr);
            if (it == previous_healths.end())
            {
                previous_healths[char_addr] = hp;
                continue;
            }

            if (hp < it->second && (it->second - hp) > 0.1f)
            {
                detected = true;
                if (hit_player)
                    *hit_player = player;
            }

            it->second = hp;
        }

        for (auto it = previous_healths.begin(); it != previous_healths.end();)
        {
            if (!seen.count(it->first))
                it = previous_healths.erase(it);
            else
                ++it;
        }

        return detected;
    }

    void Handle_Health_Detection()
    {
        SDK::Player hit_player{};
        if (!Detect_Health_Drop(&hit_player))
            return;

        SDK::Vector3 hit{};
        bool got = Read_Part_Position(hit_player.Head.Address, hit);
        if (!got)
            got = Read_Part_Position(hit_player.HumanoidRootPart.Address, hit);

        if (got)
        {
            SDK::Vector3 source = Get_Camera_Pos();
            if (Is_Zero(source))
                source = Get_Local_Pos();
            if (!Is_Zero(source) && !Is_Zero(hit))
                Add_Tracer(source, hit);
        }
    }

    void Handle_Click_Detection()
    {

        static bool last_click_state = false;

        if (!Roblox_Focused())
        {
            last_click_state = false;
            return;
        }

        const bool is_clicking = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        if (is_clicking && !last_click_state)
        {
            SDK::Vector3 start{};
            SDK::Vector3 end{};
            bool found = Try_Get_Beam_Positions(start, end);

            if (!found)
            {
                SDK::Instance tool = Find_Local_Tool();
                if (tool.Address)
                {
                    SDK::Instance handle = tool.Find_First_Child(XS("Handle").c_str());
                    if (!handle.Address) handle = tool.Find_First_Child(XS("Grip").c_str());
                    if (!handle.Address) handle = tool.Find_First_Child(XS("GripPart").c_str());
                    if (handle.Address)
                        Read_Part_Position(handle.Address, start);
                }
                if (Is_Zero(start))
                    start = Get_Camera_Pos();
                if (Try_Get_Target_Point(end))
                    found = true;
            }

            if (found && !Is_Zero(start) && !Is_Zero(end))
                Add_Tracer(start, end);
        }
        last_click_state = is_clicking;

    }

    void Handle_Ammo_Detection()
    {

        static int last_ammo = -1;
        static std::uint64_t last_tool_addr = 0;

        SDK::Instance tool = Find_Local_Tool();
        if (!tool.Address)
        {
            last_ammo = -1;
            last_tool_addr = 0;
            return;
        }

        if (tool.Address != last_tool_addr)
        {
            last_tool_addr = tool.Address;
            last_ammo = -1;
        }

        SDK::Instance ammo = Find_Ammo_Value(tool);
        if (!ammo.Address)
        {
            return;
        }

        const std::string cls = ammo.Class();
        if (cls != XS("IntValue").c_str() && cls != XS("NumberValue").c_str())
        {
            return;
        }

        const int current_ammo = Driver->Read<int>(ammo.Address + 0xD0);
        if (last_ammo != -1 && current_ammo < last_ammo)
        {
            SDK::Vector3 start{};
            SDK::Vector3 end{};
            bool found = Try_Get_Beam_Positions(start, end);

            if (!found)
            {
                SDK::Instance handle = tool.Find_First_Child(XS("Handle").c_str());
                if (!handle.Address) handle = tool.Find_First_Child(XS("Grip").c_str());
                if (!handle.Address) handle = tool.Find_First_Child(XS("GripPart").c_str());
                if (handle.Address)
                    Read_Part_Position(handle.Address, start);
                if (Is_Zero(start))
                    start = Get_Camera_Pos();
                if (Try_Get_Target_Point(end))
                    found = true;
            }

            if (found && !Is_Zero(start) && !Is_Zero(end))
                Add_Tracer(start, end);
        }
        last_ammo = current_ammo;

    }
}

void RunService()
{
    while (true)
    {

        if (!Globals::Settings::Hit_Tracers || !Driver || !Driver->Get_Handle())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }

        const int method = Globals::Settings::Hit_Tracers_Method;
        try
        {
            if (method == 0)
                Handle_Health_Detection();
            else if (method == 1)
                Handle_Click_Detection();
            else if (method == 2)
                Handle_Ammo_Detection();
        }
        catch (...) {}

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void Draw()
{

    if (!Globals::Settings::Hit_Tracers || !Globals::VisualEngine.Address)
    {
        return;
    }

    const SDK::Matrix4 ViewMatrix = Globals::VisualEngine.Get_ViewMatrix();
    const SDK::Vector2 VeDims = Globals::VisualEngine.Get_Dimensions();
    if (!(VeDims.x > 0.f && VeDims.y > 0.f))
    {
        return;
    }

    bool matrix_ok = true;
    for (int i = 0; i < 16; ++i)
    {
        if (!std::isfinite(ViewMatrix.data[i]))
        {
            matrix_ok = false;
            break;
        }
    }

    static SDK::Vector2 resolved_dims{};
    static ImVec2 resolved_origin(0.f, 0.f);
    static auto resolved_at = std::chrono::steady_clock::now() - std::chrono::seconds(1);
    {
        const auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - resolved_at).count() > 500)
        {
            resolved_at = now;
            resolved_dims = VeDims;
            resolved_origin = ImVec2(0.f, 0.f);
            const std::string roblox_title = XS("Roblox");
            if (HWND roblox = FindWindowA(nullptr, roblox_title.c_str()))
            {
                RECT rc{};
                if (GetClientRect(roblox, &rc))
                {
                    const float w = float(rc.right - rc.left);
                    const float h = float(rc.bottom - rc.top);
                    if (w > 100.f && h > 100.f && w < 20000.f && h < 20000.f)
                    {
                        resolved_dims = SDK::Vector2{ w, h };
                        POINT origin{ 0, 0 };
                        if (ClientToScreen(roblox, &origin))
                            resolved_origin = ImVec2(float(origin.x), float(origin.y));
                    }
                }
            }
        }
    }

    const SDK::Vector2 ScreenDims = (resolved_dims.x > 0.f && resolved_dims.y > 0.f) ? resolved_dims : VeDims;
    const float ViewL = resolved_origin.x;
    const float ViewT = resolved_origin.y;

    const auto Project = [&](const SDK::Vector3& World, SDK::Vector2& Out) -> bool
    {
        if (!matrix_ok)
            return false;
        SDK::Vector4 Q;
        Q.x = (World.x * ViewMatrix.data[0]) + (World.y * ViewMatrix.data[1]) + (World.z * ViewMatrix.data[2]) + ViewMatrix.data[3];
        Q.y = (World.x * ViewMatrix.data[4]) + (World.y * ViewMatrix.data[5]) + (World.z * ViewMatrix.data[6]) + ViewMatrix.data[7];
        Q.z = (World.x * ViewMatrix.data[8]) + (World.y * ViewMatrix.data[9]) + (World.z * ViewMatrix.data[10]) + ViewMatrix.data[11];
        Q.w = (World.x * ViewMatrix.data[12]) + (World.y * ViewMatrix.data[13]) + (World.z * ViewMatrix.data[14]) + ViewMatrix.data[15];
        if (Q.w < 0.1f)
            return false;
        const float InvW = 1.0f / Q.w;
        Out.x = ViewL + (ScreenDims.x * 0.5f * Q.x * InvW) + (ScreenDims.x * 0.5f);
        Out.y = ViewT + (-(ScreenDims.y * 0.5f * Q.y * InvW) + (ScreenDims.y * 0.5f));
        return true;
    };

    float duration = Globals::Settings::Hit_Tracers_Duration;
    if (!(duration > 0.01f))
        duration = 0.01f;

    const float cr = Globals::Settings::Hit_Tracers_Color[0];
    const float cg = Globals::Settings::Hit_Tracers_Color[1];
    const float cb = Globals::Settings::Hit_Tracers_Color[2];
    const float ca = Globals::Settings::Hit_Tracers_Color[3];

    const auto now = std::chrono::steady_clock::now();

    ImDrawList* draw = ImGui::GetBackgroundDrawList();

    std::lock_guard<std::mutex> lock(g_tracers_mtx);
    for (auto it = g_tracers.begin(); it != g_tracers.end();)
    {
        const float elapsed = std::chrono::duration<float>(now - it->Timestamp).count();
        if (elapsed > duration)
        {
            it = g_tracers.erase(it);
            continue;
        }

        SDK::Vector2 source_screen{};
        SDK::Vector2 hit_screen{};
        if (Project(it->Source, source_screen) && Project(it->Hit, hit_screen))
        {
            float alpha = 1.0f - (elapsed / duration);
            alpha = (std::max)(0.0f, (std::min)(1.0f, alpha));

            const ImU32 col = IM_COL32(
                static_cast<int>(cr * 255.f * alpha),
                static_cast<int>(cg * 255.f * alpha),
                static_cast<int>(cb * 255.f * alpha),
                static_cast<int>(ca * 255.f * alpha));

            const ImVec2 source_pos(source_screen.x, source_screen.y);
            const ImVec2 hit_pos(hit_screen.x, hit_screen.y);

            constexpr float tracerThickness = 1.5f;
            constexpr float outlineThickness = 2.5f;
            const ImU32 outline = IM_COL32(0, 0, 0, static_cast<int>(255.f * alpha));

            if (Globals::Settings::Hit_Tracers_Curvy)
            {
                const float midX = (source_pos.x + hit_pos.x) * 0.5f;
                const float midY = (source_pos.y + hit_pos.y) * 0.5f;
                const ImVec2 control(midX, midY + 250.0f);
                constexpr int segments = 35;
                for (int i = 0; i < segments; ++i)
                {
                    const float t0 = i / static_cast<float>(segments);
                    const float t1 = (i + 1) / static_cast<float>(segments);
                    const float u0 = 1.f - t0, u1 = 1.f - t1;
                    const ImVec2 p0(
                        u0 * u0 * source_pos.x + 2.f * u0 * t0 * control.x + t0 * t0 * hit_pos.x,
                        u0 * u0 * source_pos.y + 2.f * u0 * t0 * control.y + t0 * t0 * hit_pos.y);
                    const ImVec2 p1(
                        u1 * u1 * source_pos.x + 2.f * u1 * t1 * control.x + t1 * t1 * hit_pos.x,
                        u1 * u1 * source_pos.y + 2.f * u1 * t1 * control.y + t1 * t1 * hit_pos.y);
                    draw->AddLine(p0, p1, outline, outlineThickness);
                    draw->AddLine(p0, p1, col, tracerThickness);
                }
            }
            else
            {
                draw->AddLine(source_pos, hit_pos, outline, outlineThickness);
                draw->AddLine(source_pos, hit_pos, col, tracerThickness);
            }

            const float rotation_angle = elapsed * 5.0f;
            const float crosshair_size = 8.0f;
            const float line_thickness = 2.0f;

            const float cos_angle = std::cosf(rotation_angle);
            const float sin_angle = std::sinf(rotation_angle);

            const ImVec2 p0(hit_pos.x - crosshair_size * cos_angle, hit_pos.y - crosshair_size * sin_angle);
            const ImVec2 p1(hit_pos.x + crosshair_size * cos_angle, hit_pos.y + crosshair_size * sin_angle);
            const ImVec2 p2(hit_pos.x + crosshair_size * sin_angle, hit_pos.y - crosshair_size * cos_angle);
            const ImVec2 p3(hit_pos.x - crosshair_size * sin_angle, hit_pos.y + crosshair_size * cos_angle);

            draw->AddLine(p0, p1, col, line_thickness);
            draw->AddLine(p2, p3, col, line_thickness);
        }

        ++it;
    }

}
}

#pragma optimize("", on)
