#define NOMINMAX
#include "Weather.h"
#include "Core/WebAuth/skStr.h"
#include "Globals.hxx"
#include "Core/Graphics/Graphics.h"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include <ImGui/imgui.h>
#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <vector>

#pragma optimize("", off)

extern std::unique_ptr<Graphics> Graphic;

namespace {

    std::mt19937& Rng()
    {
        static std::mt19937 g{ std::random_device{}() };
        return g;
    }

    float Randf(float lo, float hi)
    {
        std::uniform_real_distribution<float> d(lo, hi);
        return d(Rng());
    }

    bool Valid_Pos(const SDK::Vector3& p)
    {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)
            && (std::fabs(p.x) + std::fabs(p.y) + std::fabs(p.z)) > 0.01f;
    }

    bool Read_Local_Pos(SDK::Vector3& out)
    {
        const auto hrp = Globals::LocalPlayer.HumanoidRootPart.Address;
        if (!hrp)
            return false;
        SDK::Part part(hrp);
        out = part.Get_PartPosition();
        if (Valid_Pos(out))
            return true;
        out = part.Get_Position();
        return Valid_Pos(out);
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

    SDK::Vector2 Project(const ViewCtx& ctx, const SDK::Vector3& world)
    {
        SDK::Vector4 q;
        q.x = world.x * ctx.vm.data[0] + world.y * ctx.vm.data[1] + world.z * ctx.vm.data[2] + ctx.vm.data[3];
        q.y = world.x * ctx.vm.data[4] + world.y * ctx.vm.data[5] + world.z * ctx.vm.data[6] + ctx.vm.data[7];
        q.z = world.x * ctx.vm.data[8] + world.y * ctx.vm.data[9] + world.z * ctx.vm.data[10] + ctx.vm.data[11];
        q.w = world.x * ctx.vm.data[12] + world.y * ctx.vm.data[13] + world.z * ctx.vm.data[14] + ctx.vm.data[15];
        if (q.w < 0.1f)
            return { -1.f, -1.f };
        const float inv = 1.f / q.w;
        return {
            ctx.view_l + (ctx.dims.x * 0.5f * q.x * inv) + (ctx.dims.x * 0.5f),
            ctx.view_t + (-(ctx.dims.y * 0.5f * q.y * inv) + (ctx.dims.y * 0.5f)),
        };
    }

    bool On_Screen(const ViewCtx& ctx, const SDK::Vector2& s)
    {
        if (s.x < 0.f && s.y < 0.f)
            return false;
        return s.x >= ctx.view_l && s.x <= ctx.view_l + ctx.dims.x
            && s.y >= ctx.view_t && s.y <= ctx.view_t + ctx.dims.y;
    }

    
    struct Snowflake
    {
        SDK::Vector3 pos{};
        float target_y = 0.f;
        float drift_x = 0.f, drift_z = 0.f;
        float spin = 0.f, spin_vel = 0.f;
        float size = 0.2f;
        float land_timer = 0.f;
        bool landed = false;
        bool active = false;
    };

    std::vector<Snowflake> g_flakes;
    float g_snow_last_t = 0.f;

    void Spawn_Flake(Snowflake& f, const SDK::Vector3& player)
    {
        constexpr float R = 180.f;
        f.pos.x = player.x + Randf(-R, R);
        f.pos.z = player.z + Randf(-R, R);
        f.target_y = player.y - 3.f;
        f.pos.y = f.target_y + Randf(6.f, 80.f);
        f.drift_x = Randf(-0.4f, 0.4f);
        f.drift_z = Randf(-0.4f, 0.4f);
        f.spin = Randf(0.f, 6.2832f);
        f.spin_vel = Randf(0.8f, 2.8f) * (Randf(0.f, 1.f) > 0.5f ? 1.f : -1.f);
        f.size = Randf(0.14f, 0.40f);
        f.land_timer = 0.f;
        f.landed = false;
        f.active = true;
    }

    void Draw_Snowflake_Shape(ImDrawList* dl, float cx, float cy,
        float r, float angle, ImU32 col, ImU32 col_core)
    {
        constexpr float PI3 = 3.14159265f / 3.f;
        for (int i = 0; i < 6; ++i)
        {
            const float a = angle + i * PI3;
            const float ca = cosf(a), sa = sinf(a);
            dl->AddLine(ImVec2(cx, cy), ImVec2(cx + ca * r, cy + sa * r), col, 1.0f);
            const float bl = r * 0.42f;
            const float bx = cx + ca * r * 0.55f;
            const float by = cy + sa * r * 0.55f;
            for (int b = -1; b <= 1; b += 2)
            {
                const float ba = a + b * PI3;
                dl->AddLine(ImVec2(bx, by),
                    ImVec2(bx + cosf(ba) * bl, by + sinf(ba) * bl),
                    col, 0.8f);
            }
        }
        dl->AddCircleFilled(ImVec2(cx, cy), r * 0.20f, col_core, 6);
    }

    void Tick_Snow(ImDrawList* dl, const ViewCtx& ctx, const SDK::Vector3& player, float dt)
    {
        int desired = Globals::Visuals::Weather_Snow_Count;
        desired = (std::max)(50, (std::min)(2000, desired));
        if ((int)g_flakes.size() != desired)
        {
            const int old = (int)g_flakes.size();
            g_flakes.resize(desired);
            for (int i = old; i < desired; ++i)
                g_flakes[i].active = false;
        }

        constexpr float R = 180.f;
        const float spd = Globals::Visuals::Weather_Snow_Speed;

        for (auto& f : g_flakes)
        {
            if (!f.active) { Spawn_Flake(f, player); continue; }

            if (f.landed)
            {
                f.land_timer -= dt;
                if (f.land_timer <= 0.f) { Spawn_Flake(f, player); continue; }
            }
            else
            {
                f.pos.y -= spd * dt;
                f.pos.x += f.drift_x * dt;
                f.pos.z += f.drift_z * dt;
                f.spin += f.spin_vel * dt;
                if (f.pos.y <= f.target_y + 0.05f)
                {
                    f.pos.y = f.target_y + 0.05f;
                    f.landed = true;
                    f.land_timer = Randf(0.5f, 2.0f);
                }
                const float dx = f.pos.x - player.x, dz = f.pos.z - player.z;
                if (dx * dx + dz * dz > R * R) { Spawn_Flake(f, player); continue; }
            }

            const SDK::Vector2 sc = Project(ctx, f.pos);
            if (!On_Screen(ctx, sc))
                continue;

            const float ddx = f.pos.x - player.x, ddy = f.pos.y - player.y, ddz = f.pos.z - player.z;
            float dist = sqrtf(ddx * ddx + ddy * ddy + ddz * ddz);
            float alpha = 1.f - dist / (R * 0.85f);
            if (alpha < 0.02f)
                continue;
            alpha = (std::min)(1.f, alpha);

            float screen_r = f.size * 110.f / (dist + 0.5f);
            screen_r = (std::max)(1.f, (std::min)(13.f, screen_r));

            if (f.landed)
            {
                float fade = f.land_timer / 0.6f;
                fade = (std::min)(1.f, fade);
                alpha *= fade;
                if (alpha < 0.02f)
                    continue;
                const int a = (int)(alpha * 220.f);
                dl->AddCircleFilled(ImVec2(sc.x, sc.y), screen_r * 1.6f,
                    IM_COL32(160, 190, 255, a / 5), 10);
                dl->AddCircleFilled(ImVec2(sc.x, sc.y), screen_r * 1.1f,
                    IM_COL32(210, 228, 255, a), 10);
            }
            else
            {
                const int a = (int)(alpha * 220.f);
                const int a_core = (int)(alpha * 255.f);
                const ImU32 arm = IM_COL32(200, 220, 255, a);
                const ImU32 core = IM_COL32(255, 255, 255, a_core);
                if (screen_r > 2.5f)
                    Draw_Snowflake_Shape(dl, sc.x, sc.y, screen_r, f.spin, arm, core);
                else
                {
                    dl->AddCircleFilled(ImVec2(sc.x, sc.y), screen_r, arm, 6);
                    dl->AddCircleFilled(ImVec2(sc.x, sc.y), screen_r * 0.3f, core, 4);
                }
            }
        }
    }

    
    struct Raindrop
    {
        SDK::Vector3 pos{};
        float target_y = 0.f;
        float drift_x = 0.f, drift_z = 0.f;
        float size = 0.6f;
        float splash_timer = 0.f;
        bool splashing = false;
        bool active = false;
    };

    std::vector<Raindrop> g_drops;
    float g_rain_last_t = 0.f;

    void Spawn_Drop(Raindrop& d, const SDK::Vector3& player)
    {
        constexpr float R = 150.f;
        d.pos.x = player.x + Randf(-R, R);
        d.pos.z = player.z + Randf(-R, R);
        d.target_y = player.y - 3.f;
        d.pos.y = d.target_y + Randf(8.f, 90.f);
        d.drift_x = 1.5f + Randf(-0.5f, 0.5f);
        d.drift_z = 0.5f + Randf(-0.3f, 0.3f);
        d.size = Randf(0.5f, 0.9f);
        d.splash_timer = 0.f;
        d.splashing = false;
        d.active = true;
    }

    void Tick_Rain(ImDrawList* dl, const ViewCtx& ctx, const SDK::Vector3& player, float dt)
    {
        int desired = Globals::Visuals::Weather_Rain_Count;
        desired = (std::max)(50, (std::min)(3000, desired));
        if ((int)g_drops.size() != desired)
        {
            const int old = (int)g_drops.size();
            g_drops.resize(desired);
            for (int i = old; i < desired; ++i)
                g_drops[i].active = false;
        }

        constexpr float R = 150.f;
        const float spd = Globals::Visuals::Weather_Rain_Speed;
        const float thickness = (std::max)(0.4f, (std::min)(6.f, Globals::Visuals::Weather_Rain_Thickness));

        for (auto& d : g_drops)
        {
            if (!d.active) { Spawn_Drop(d, player); continue; }

            if (d.splashing)
            {
                d.splash_timer -= dt;
                if (d.splash_timer <= 0.f) { Spawn_Drop(d, player); continue; }
            }
            else
            {
                d.pos.y -= spd * dt;
                d.pos.x += d.drift_x * dt;
                d.pos.z += d.drift_z * dt;
                if (d.pos.y <= d.target_y + 0.05f)
                {
                    d.pos.y = d.target_y + 0.05f;
                    d.splashing = true;
                    d.splash_timer = Randf(0.08f, 0.18f);
                }
                const float dx = d.pos.x - player.x, dz = d.pos.z - player.z;
                if (dx * dx + dz * dz > R * R) { Spawn_Drop(d, player); continue; }
            }

            const SDK::Vector2 sc = Project(ctx, d.pos);
            if (!On_Screen(ctx, sc))
                continue;

            const float ddx = d.pos.x - player.x, ddy = d.pos.y - player.y, ddz = d.pos.z - player.z;
            float dist = sqrtf(ddx * ddx + ddy * ddy + ddz * ddz);
            float alpha = 1.f - dist / (R * 0.85f);
            if (alpha < 0.02f)
                continue;
            alpha = (std::min)(1.f, alpha);

            const float* rc = Globals::Visuals::Colors::Weather_Rain;
            const int cr = (int)(rc[0] * 255.f);
            const int cg = (int)(rc[1] * 255.f);
            const int cb = (int)(rc[2] * 255.f);
            const float ca = rc[3];

            const int a = (int)(alpha * ca * 100.f);

            if (d.splashing)
            {
                float prog = 1.f - d.splash_timer / 0.15f;
                prog = (std::max)(0.f, (std::min)(1.f, prog));
                const int sa = (int)(alpha * ca * 90.f * (1.f - prog));
                float r1 = 2.f + prog * 6.f;
                r1 = (std::max)(1.f, (std::min)(8.f, r1));
                dl->AddCircle(ImVec2(sc.x, sc.y), r1, IM_COL32(cr, cg, cb, sa), 12, 0.9f);
            }
            else
            {
                SDK::Vector3 top_pos = d.pos;
                top_pos.y += d.size * 1.0f * (spd / 25.f);
                const SDK::Vector2 sc_top = Project(ctx, top_pos);

                float lx = sc_top.x - sc.x;
                float ly = sc_top.y - sc.y;
                float ll = sqrtf(lx * lx + ly * ly);
                if (ll < 1.f) ll = 1.f;
                if (ll > 12.f) { const float s = 12.f / ll; lx *= s; ly *= s; }

                const int soft = (std::max)(0, (std::min)(255, a / 4));
                dl->AddLine(ImVec2(sc.x - 0.5f, sc.y),
                    ImVec2(sc.x - 0.5f + lx, sc.y + ly),
                    IM_COL32(
                        (std::min)(255, cr + 20),
                        (std::min)(255, cg + 10),
                        (std::min)(255, cb),
                        soft), thickness * 1.4f);
                dl->AddLine(ImVec2(sc.x, sc.y),
                    ImVec2(sc.x + lx, sc.y + ly),
                    IM_COL32(cr, cg, cb, (std::max)(0, (std::min)(255, a))), thickness);
            }
        }
    }
}

namespace {
    bool g_nightActive = false;
    SDK::Vector3 g_nightBackupAmbient{};
    SDK::Vector3 g_nightBackupOutdoorAmbient{};
    float g_nightBackupBrightness = 1.f;
    float g_nightBackupClockTime = 14.f;
    bool g_nightHaveBackup = false;

    void ApplyNightMode()
    {
        if (!Globals::Lighting.Address || !Driver || !Driver->Get_Handle())
            return;

        if (!g_nightHaveBackup)
        {
            g_nightBackupAmbient = Driver->Read<SDK::Vector3>(Globals::Lighting.Address + Offsets::Lighting::Ambient);
            g_nightBackupOutdoorAmbient = Driver->Read<SDK::Vector3>(Globals::Lighting.Address + Offsets::Lighting::OutdoorAmbient);
            g_nightBackupBrightness = Driver->Read<float>(Globals::Lighting.Address + Offsets::Lighting::Brightness);
            g_nightBackupClockTime = Driver->Read<float>(Globals::Lighting.Address + Offsets::Lighting::ClockTime);
            g_nightHaveBackup = true;
        }

        const float level = std::clamp(Globals::Settings::NightMode_Level, 0.0f, 1.0f);
        const SDK::Vector3 dark{ 0.07f * level, 0.07f * level, 0.11f * level };

        Driver->Write<SDK::Vector3>(Globals::Lighting.Address + Offsets::Lighting::Ambient, dark);
        Driver->Write<SDK::Vector3>(Globals::Lighting.Address + Offsets::Lighting::OutdoorAmbient, dark);
        Driver->Write<float>(Globals::Lighting.Address + Offsets::Lighting::Brightness, 1.0f);
        Driver->Write<float>(Globals::Lighting.Address + Offsets::Lighting::ClockTime, 0.0f);

        g_nightActive = true;
    }

    void RestoreNightMode()
    {
        if (!g_nightActive || !g_nightHaveBackup)
            return;

        if (Globals::Lighting.Address && Driver && Driver->Get_Handle())
        {
            Driver->Write<SDK::Vector3>(Globals::Lighting.Address + Offsets::Lighting::Ambient, g_nightBackupAmbient);
            Driver->Write<SDK::Vector3>(Globals::Lighting.Address + Offsets::Lighting::OutdoorAmbient, g_nightBackupOutdoorAmbient);
            Driver->Write<float>(Globals::Lighting.Address + Offsets::Lighting::Brightness, g_nightBackupBrightness);
            Driver->Write<float>(Globals::Lighting.Address + Offsets::Lighting::ClockTime, g_nightBackupClockTime);
        }

        g_nightActive = false;
        g_nightHaveBackup = false;
    }

    bool Key_Down(int vk)
    {
        return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
    }

    bool NightMode_Active()
    {
        if (!Globals::Settings::NightMode_Enabled)
            return false;

        const int key = Globals::Settings::NightMode_Key;
        const int mode = Globals::Settings::NightMode_Key_Mode;

        if (mode == 2)
            return true;
        if (key <= 0)
            return false;
        if (mode == 1)
            return Key_Down(key);

        static bool tog_on = false;
        static bool key_prev = false;
        const bool down = Key_Down(key);
        if (down && !key_prev)
            tog_on = !tog_on;
        key_prev = down;
        return tog_on;
    }
}

void Weather::RunService()
{

    bool night_want = NightMode_Active();
    if (night_want)
        ApplyNightMode();
    else if (g_nightActive)
        RestoreNightMode();

    if (!Globals::Visuals::Weather)
    {
        if (!g_flakes.empty()) g_flakes.clear();
        if (!g_drops.empty()) g_drops.clear();
        return;
    }

    if (!Is_Roblox_Focused() || Globals::VisualEngine.Address == 0)
    {
        return;
    }

    SDK::Vector3 player{};
    if (!Read_Local_Pos(player))
    {
        return;
    }

    const ViewCtx ctx = Build_View();
    if (!ctx.ok)
    {
        return;
    }

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl)
    {
        return;
    }

    const float now = (float)ImGui::GetTime();
    if (Globals::Visuals::Weather_Mode == 0)
    {
        if (!g_drops.empty())
            g_drops.clear();
        float dt = now - g_snow_last_t;
        if (dt > 0.1f) dt = 0.1f;
        if (dt < 0.f) dt = 0.f;
        g_snow_last_t = now;
        Tick_Snow(dl, ctx, player, dt);
    }
    else
    {
        if (!g_flakes.empty())
            g_flakes.clear();
        float dt = now - g_rain_last_t;
        if (dt > 0.1f) dt = 0.1f;
        if (dt < 0.f) dt = 0.f;
        g_rain_last_t = now;
        Tick_Rain(dl, ctx, player, dt);
    }

}

#pragma optimize("", on)
