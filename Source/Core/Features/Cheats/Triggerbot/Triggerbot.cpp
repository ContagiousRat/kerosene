#include "Triggerbot.h"
#include "Core/WebAuth/skStr.h"

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Core/Features/Cheats/WallCheck/MapParser.h"

#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <string>
#include <utility>
#include <vector>

namespace Triggerbot {

#pragma optimize("", off)

namespace {

    using Clock = std::chrono::steady_clock;

    float Dist2(float ax, float ay, float bx, float by)
    {
        const float dx = ax - bx;
        const float dy = ay - by;
        return std::sqrt(dx * dx + dy * dy);
    }

    float Dist3(const SDK::Vector3& a, const SDK::Vector3& b)
    {
        const float dx = a.x - b.x;
        const float dy = a.y - b.y;
        const float dz = a.z - b.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    SDK::Vector3 Part_World(std::uintptr_t addr)
    {
        SDK::Vector3 out{};
        if (addr)
        {
            const SDK::Part p(addr);
            if (p.Address)
                out = p.Get_Primitive().Get_Position();
        }
        return out;
    }

    bool Valid_World(const SDK::Vector3& p)
    {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
            !(p.x == 0.f && p.y == 0.f && p.z == 0.f);
    }

    HWND Roblox_Hwnd()
    {
        const std::string title = XS("Roblox");
        return FindWindowA(nullptr, title.c_str());
    }

    bool Cursor_Client(HWND hwnd, POINT& cursor)
    {
        if (!hwnd || !IsWindow(hwnd))
            return false;
        if (!GetCursorPos(&cursor))
            return false;
        if (!ScreenToClient(hwnd, &cursor))
            return false;
        return true;
    }

    bool Screen_Of(const SDK::Vector3& world, float& x, float& y)
    {
        if (!Globals::VisualEngine.Address)
            return false;
        const SDK::Vector2 s = Globals::VisualEngine.World_To_Screen(world);
        if (s.x < -0.5f || s.y < -0.5f)
            return false;
        x = s.x;
        y = s.y;
        return true;
    }

    bool Contains_Ci(const std::string& hay, const char* needle)
    {
        if (hay.empty() || !needle || !needle[0])
            return false;
        for (size_t i = 0; i < hay.size(); ++i)
        {
            size_t j = 0;
            while (needle[j] && i + j < hay.size())
            {
                const char a = static_cast<char>(std::tolower(static_cast<unsigned char>(hay[i + j])));
                const char b = static_cast<char>(std::tolower(static_cast<unsigned char>(needle[j])));
                if (a != b)
                    break;
                ++j;
            }
            if (!needle[j])
                return true;
        }
        return false;
    }

    bool Holding_Knife()
    {
        const std::string& tool = Globals::LocalPlayer.Tool_Name;
        return Contains_Ci(tool, XS("knife").c_str()) || Contains_Ci(tool, XS("[knife]").c_str());
    }

    bool Same_Team(const SDK::Player& player)
    {
        const std::uint64_t local_team = Globals::LocalPlayer.Team.Address;
        const std::uint64_t entity_team = player.Team.Address;
        return local_team != 0 && entity_team != 0 && local_team == entity_team;
    }

    bool Is_Npc(const SDK::Player& player)
    {
        return (player.UserID & (1ULL << 63)) != 0;
    }

    // Universal dead check — health + cached KO/status (not DaHood BodyEffects).
    bool Is_Dead(const SDK::Player& player)
    {
        if (player.Health <= 0.f && player.MaxHealth > 0.f)
            return true;
        if (player.KO)
            return true;
        return false;
    }

    SDK::Vector3 Camera_Pos()
    {
        if (!Globals::Camera.Address)
            return {};
        return SDK::Camera(Globals::Camera.Address).Get_CameraPos();
    }

    void Mouse_Click()
    {
        INPUT down{};
        down.type = INPUT_MOUSE;
        down.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        SendInput(1, &down, sizeof(INPUT));

        INPUT up{};
        up.type = INPUT_MOUSE;
        up.mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(1, &up, sizeof(INPUT));
    }

    bool Player_Eligible(const SDK::Player& player)
    {
        if (!player.Character.Address || player.UserID == 0)
            return false;
        if (!player.Head.Address || !player.HumanoidRootPart.Address)
            return false;
        if (Globals::LocalPlayer.Character.Address &&
            player.Character.Address == Globals::LocalPlayer.Character.Address)
            return false;
        if (Globals::LocalPlayer.UserID && player.UserID == Globals::LocalPlayer.UserID)
            return false;
        if (Globals::Settings::Triggerbot_Friend_Check && Globals::Is_Whitelisted(player.UserID))
            return false;
        if (Globals::Settings::Triggerbot_NPC_Check && Is_Npc(player))
            return false;
        if (Globals::Settings::Triggerbot_Knocked_Check && Is_Dead(player))
            return false;
        if (Globals::Settings::Triggerbot_Team_Check && Same_Team(player))
            return false;
        if (Globals::Settings::Triggerbot_Range_Limit &&
            player.Distance > Globals::Settings::Triggerbot_Max_Range)
            return false;
        return true;
    }

    // Closest player to cursor by head screen distance (from provided triggerbot).
    bool Find_Closest(SDK::Player& out, float cx, float cy)
    {
        const auto snapshot = Globals::Player_Cache.get();
        if (!snapshot || snapshot->empty())
            return false;

        bool found = false;
        float best = 9e9f;
        for (const SDK::Player& p : *snapshot)
        {
            if (!Player_Eligible(p))
                continue;

            const SDK::Vector3 head = Part_World(p.Head.Address);
            if (!Valid_World(head))
                continue;

            float sx = 0.f, sy = 0.f;
            if (!Screen_Of(head, sx, sy))
                continue;

            const float d = Dist2(cx, cy, sx, sy);
            if (d < best)
            {
                best = d;
                out = p;
                found = true;
            }
        }
        return found;
    }

    void Collect_Parts(const SDK::Player& player, std::vector<std::uintptr_t>& parts)
    {
        parts.clear();
        const std::uintptr_t candidates[] = {
            player.Head.Address,
            player.HumanoidRootPart.Address,
            player.UpperTorso.Address,
            player.LowerTorso.Address,
            player.Torso.Address,
            player.LeftUpperArm.Address,
            player.RightUpperArm.Address,
            player.LeftLowerArm.Address,
            player.RightLowerArm.Address,
            player.LeftHand.Address,
            player.RightHand.Address,
            player.LeftArm.Address,
            player.RightArm.Address,
            player.LeftFoot.Address,
            player.RightFoot.Address,
            player.LeftLeg.Address,
            player.RightLeg.Address,
            player.LeftUpperLeg.Address,
            player.RightUpperLeg.Address,
            player.LeftLowerLeg.Address,
            player.RightLowerLeg.Address,
        };
        for (std::uintptr_t a : candidates)
        {
            if (!a)
                continue;
            bool dup = false;
            for (std::uintptr_t b : parts)
            {
                if (b == a) { dup = true; break; }
            }
            if (!dup)
                parts.push_back(a);
        }
    }

    // Cursor over any body part within threshold (provided logic), plus wall/range checks.
    bool Cursor_On_Body(const SDK::Player& player, float cx, float cy, float client_w, float client_h)
    {
        if (Globals::Settings::Triggerbot_Knocked_Check && Is_Dead(player))
            return false;

        std::vector<std::uintptr_t> parts;
        Collect_Parts(player, parts);
        if (parts.empty())
            return false;

        const float threshold = Globals::Settings::Triggerbot_Cursor_Threshold > 0.f
            ? Globals::Settings::Triggerbot_Cursor_Threshold
            : 15.f;

        SDK::Vector3 local_hrp = Part_World(Globals::LocalPlayer.HumanoidRootPart.Address);
        const bool have_local = Valid_World(local_hrp);
        const SDK::Vector3 target_hrp = Part_World(player.HumanoidRootPart.Address);

        const SDK::Vector3 campos = Camera_Pos();
        const bool do_wall = Globals::Settings::Triggerbot_Wall_Check || Globals::Settings::Wall_Check;

        for (std::uintptr_t part : parts)
        {
            const SDK::Vector3 world = Part_World(part);
            if (!Valid_World(world))
                continue;

            float sx = 0.f, sy = 0.f;
            if (!Screen_Of(world, sx, sy))
                continue;
            if (sx < 0.f || sy < 0.f || sx > client_w || sy > client_h)
                continue;

            if (Dist2(cx, cy, sx, sy) > threshold)
                continue;

            if (Globals::Settings::Triggerbot_Range_Limit && have_local && Valid_World(target_hrp))
            {
                if (Dist3(local_hrp, target_hrp) > Globals::Settings::Triggerbot_Max_Range)
                    continue;
            }

            if (do_wall)
            {
                if (!Valid_World(campos) || !MapParser::Is_Visible(campos, world))
                    continue;
            }

            return true;
        }
        return false;
    }

    bool Roblox_Focused()
    {
        const HWND fg = GetForegroundWindow();
        const HWND roblox = Roblox_Hwnd();
        return roblox && fg && (fg == roblox || IsChild(roblox, fg));
    }

    bool Key_Active(bool& key_was_pressed, bool& toggle_state)
    {
        const int mode = Globals::Settings::Triggerbot_Mode;
        const int key = Globals::Settings::Triggerbot_Key;
        const bool raw_down = key > 0 && (GetAsyncKeyState(key) & 0x8000) != 0;
        const bool focused = Roblox_Focused();
        if (mode == 0)
        {
            key_was_pressed = raw_down;
            return focused && raw_down;
        }
        if (mode == 1)
        {
            if (focused && raw_down && !key_was_pressed)
                toggle_state = !toggle_state;
            key_was_pressed = raw_down;
            return toggle_state;
        }
        return true; // always
    }

} // namespace

void RunService()
{

    static bool key_was_pressed = false;
    static bool toggle_state = false;
    static Clock::time_point last_fire = Clock::now();

    if (!Globals::Settings::Triggerbot)
    {
        toggle_state = false;
        Globals::Settings::Triggerbot_Key_Active = false;
        return;
    }

    const bool pressed = Key_Active(key_was_pressed, toggle_state);
    Globals::Settings::Triggerbot_Key_Active = pressed;
    if (!pressed)
    {
        return;
    }

    if (Globals::Settings::Triggerbot_Knife_Check && Holding_Knife())
    {
        return;
    }

    HWND hwnd = Roblox_Hwnd();
    if (!hwnd || !IsWindow(hwnd))
    {
        return;
    }

    RECT window_rect{};
    if (!GetWindowRect(hwnd, &window_rect))
    {
        return;
    }

    POINT screen_pt{};
    if (!GetCursorPos(&screen_pt))
    {
        return;
    }

    // Cursor must be over the Roblox window (from provided triggerbot).
    if (screen_pt.x < window_rect.left || screen_pt.x > window_rect.right ||
        screen_pt.y < window_rect.top || screen_pt.y > window_rect.bottom)
    {
        return;
    }

    POINT cursor{};
    if (!Cursor_Client(hwnd, cursor))
    {
        return;
    }

    const float client_w = static_cast<float>(window_rect.right - window_rect.left);
    const float client_h = static_cast<float>(window_rect.bottom - window_rect.top);
    const float cx = static_cast<float>(cursor.x);
    const float cy = static_cast<float>(cursor.y);

    SDK::Player target{};
    if (!Find_Closest(target, cx, cy))
    {
        return;
    }

    if (!Cursor_On_Body(target, cx, cy, client_w, client_h))
    {
        return;
    }

    const auto now = Clock::now();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_fire).count();
    const long long delay_ms = static_cast<long long>(
        (std::max)(0.f, Globals::Settings::Triggerbot_Delay));
    if (elapsed < delay_ms)
    {
        return;
    }

    Mouse_Click();
    last_fire = now;

}

#pragma optimize("", on)

} // namespace Triggerbot
