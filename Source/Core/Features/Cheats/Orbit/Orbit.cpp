#include "Orbit.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <thread>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <random>
#include <limits>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Graphics/Graphics.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace Orbit
{
    namespace
    {
        SDK::Vector3 Normalize_Vec(const SDK::Vector3& v)
        {
            SDK::Vector3 out = v;
            const float len = v.magnitude();
            if (len > 1e-6f)
                out = v / len;
            return out;
        }

        SDK::Vector3 Cross_Vec(const SDK::Vector3& a, const SDK::Vector3& b)
        {
            const SDK::Vector3 out{
                a.y * b.z - a.z * b.y,
                a.z * b.x - a.x * b.z,
                a.x * b.y - a.y * b.x
            };
            return out;
        }

        // Yaw-only look-at using the same axis packing as Aimbot (keeps character upright).
        SDK::Matrix3 Look_At_Upright(const SDK::Vector3& from, const SDK::Vector3& to)
        {
            SDK::Matrix3 m{};
            m.data[0] = 1.f; m.data[4] = 1.f; m.data[8] = 1.f;

            SDK::Vector3 forward{ to.x - from.x, 0.f, to.z - from.z };
            const float flen = forward.magnitude();
            if (flen < 1e-4f)
            {
                return m;
            }
            forward = forward / flen;

            SDK::Vector3 right = Cross_Vec(SDK::Vector3{ 0.f, 1.f, 0.f }, forward);
            const float rlen = right.magnitude();
            if (rlen < 1e-4f)
            {
                return m;
            }
            right = right / rlen;
            const SDK::Vector3 up{ 0.f, 1.f, 0.f };

            // Match Aimbot Matrix_From_Axes packing.
            m.data[0] = -right.x; m.data[1] = up.x; m.data[2] = -forward.x;
            m.data[3] = -right.y; m.data[4] = up.y; m.data[5] = -forward.y;
            m.data[6] = -right.z; m.data[7] = up.z; m.data[8] = -forward.z;
            return m;
        }

        bool Key_Down(int vk)
        {
            const bool down = vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
            return down;
        }

        bool Game_Focused()
        {
            bool focused = false;
            const HWND fg = GetForegroundWindow();
            if (fg)
            {
                if (Graphic && Graphic->Detail && fg == Graphic->Detail->Window)
                {
                    focused = true;
                }
                else
                {
                    const std::string roblox_title = XS("Roblox");
                    const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
                    focused = roblox && (fg == roblox || IsChild(roblox, fg));
                }
            }
            return focused;
        }

        SDK::Vector3 Part_World(const SDK::Instance& part)
        {
            SDK::Vector3 out{};
            if (part.Address)
            {
                const SDK::Part p(part.Address);
                if (p.Address)
                    out = p.Get_Primitive().Get_Position();
            }
            return out;
        }

        bool Valid_Pos(const SDK::Vector3& v)
        {
            bool ok = std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
            if (ok && v.x == 0.f && v.y == 0.f && v.z == 0.f)
                ok = false;
            return ok;
        }

        bool Valid_Screen(const SDK::Vector2& s)
        {
            return std::isfinite(s.x) && std::isfinite(s.y) && s.x > -0.5f && s.y > -0.5f;
        }

        bool Same_Team(const SDK::Player& player)
        {
            bool same = false;
            if (Globals::Settings::Team_Check)
            {
                const std::uint64_t local_team = Globals::LocalPlayer.Team.Address;
                const std::uint64_t entity_team = player.Team.Address;
                same = local_team != 0 && entity_team != 0 && local_team == entity_team;
            }
            return same;
        }

        // Pick who you're looking at (camera look / crosshair), NOT who is closest in world.
        // After the first pick the target is hard-locked: looking elsewhere keeps the lock
        // until the bind is released/untoggled.
        bool Find_Orbit_Target(float max_distance, std::uint64_t sticky_key, const SDK::Player*& out)
        {
            out = nullptr;
            const auto snapshot = Globals::Player_Cache.get();
            if (!snapshot || snapshot->empty())
                return false;
            if (!Globals::LocalPlayer.HumanoidRootPart.Address)
                return false;

            SDK::Part local_hrp(Globals::LocalPlayer.HumanoidRootPart.Address);
            const SDK::Vector3 local_pos = local_hrp.Get_PartPosition();
            if (!Valid_Pos(local_pos))
                return false;

            const std::uint64_t local_char = Globals::LocalPlayer.Character.Address;
            const bool unlimited = !(max_distance > 0.f);
            const float max_dsq = unlimited
                ? (std::numeric_limits<float>::max)()
                : max_distance * max_distance;

            SDK::Vector3 cam_pos = local_pos;
            SDK::Vector3 cam_fwd{ 0.f, 0.f, -1.f };
            bool have_look = false;
            if (Globals::Camera.Address)
            {
                cam_pos = Globals::Camera.Get_CameraPos();
                if (Valid_Pos(cam_pos))
                {
                    const SDK::Matrix3 rot = Globals::Camera.Get_CameraRot();
                    // Camera forward is -Z column of the rotation matrix.
                    cam_fwd = Normalize_Vec(SDK::Vector3{ -rot.data[2], -rot.data[5], -rot.data[8] });
                    if (cam_fwd.magnitude() > 0.1f)
                        have_look = true;
                }
            }

            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            const float cx = dims.x * 0.5f;
            const float cy = dims.y * 0.5f;
            const bool have_screen = dims.x > 1.f && dims.y > 1.f;

            const SDK::Player* sticky = nullptr;
            const SDK::Player* best_look = nullptr;
            const SDK::Player* best_screen = nullptr;
            float best_look_dot = -1.f; // higher = closer to crosshair
            float best_screen_dsq = (std::numeric_limits<float>::max)();

            const bool exclusive_targets = Globals::Has_Manual_Targets();

            auto player_ok = [&](const SDK::Player& player) -> bool
            {
                if (!player.Character.Address)
                    return false;
                if (local_char && player.Character.Address == local_char)
                    return false;
                if (Globals::Is_Whitelisted(player.UserID))
                    return false;
                if (Same_Team(player))
                    return false;
                if (Globals::Settings::KO_Check && player.KO)
                    return false;
                if (player.MaxHealth > 0.f && player.Health <= 0.f)
                    return false;
                if (!player.HumanoidRootPart.Address && !player.UpperTorso.Address && !player.Head.Address)
                    return false;
                // Playerlist target(s) selected → orbit only them.
                if (exclusive_targets && !Globals::Is_Manual_Target(player.UserID))
                    return false;
                return true;
            };

            auto bone_pos = [&](const SDK::Player& player, SDK::Vector3& pos) -> bool
            {
                // Prefer head for crosshair aim checks, fall back to torso/root.
                if (player.Head.Address)
                    pos = Part_World(player.Head);
                if (!Valid_Pos(pos) && player.HumanoidRootPart.Address)
                    pos = Part_World(player.HumanoidRootPart);
                if (!Valid_Pos(pos) && player.UpperTorso.Address)
                    pos = Part_World(player.UpperTorso);
                return Valid_Pos(pos);
            };

            for (const auto& player : *snapshot)
            {
                if (!player_ok(player))
                    continue;

                SDK::Vector3 pos{};
                if (!bone_pos(player, pos))
                    continue;

                const float dx = pos.x - local_pos.x;
                const float dy = pos.y - local_pos.y;
                const float dz = pos.z - local_pos.z;
                const float world_dsq = dx * dx + dy * dy + dz * dz;
                if (!unlimited && world_dsq > max_dsq && player.UserID != sticky_key &&
                    !(exclusive_targets && Globals::Is_Manual_Target(player.UserID)))
                    continue;

                // Only hard-lock the already-chosen sticky — don't sticky every
                // manual target (that picked an arbitrary list entry).
                if (sticky_key != 0 && player.UserID == sticky_key)
                    sticky = &player;

                if (have_look)
                {
                    SDK::Vector3 to{
                        pos.x - cam_pos.x,
                        pos.y - cam_pos.y,
                        pos.z - cam_pos.z
                    };
                    to = Normalize_Vec(to);
                    const float dot = cam_fwd.x * to.x + cam_fwd.y * to.y + cam_fwd.z * to.z;
                    // Must be roughly in front of the camera.
                    if (dot > 0.15f && dot > best_look_dot)
                    {
                        best_look_dot = dot;
                        best_look = &player;
                    }
                }

                if (have_screen)
                {
                    const SDK::Vector2 sp = Globals::VisualEngine.World_To_Screen_Unclamped(pos);
                    if (Valid_Screen(sp) &&
                        sp.x >= -50.f && sp.y >= -50.f &&
                        sp.x <= dims.x + 50.f && sp.y <= dims.y + 50.f)
                    {
                        const float sdx = sp.x - cx;
                        const float sdy = sp.y - cy;
                        const float screen_dsq = sdx * sdx + sdy * sdy;
                        if (screen_dsq < best_screen_dsq)
                        {
                            best_screen_dsq = screen_dsq;
                            best_screen = &player;
                        }
                    }
                }
            }

            // Keep sticky only if that player is still the look target (or close to it).
            // Never keep a world-nearest sticky when your crosshair is on someone else.
            if (sticky)
            {
                SDK::Vector3 pos{};
                if (bone_pos(*sticky, pos))
                {
                    const float dx = pos.x - local_pos.x;
                    const float dy = pos.y - local_pos.y;
                    const float dz = pos.z - local_pos.z;
                    const bool in_range = unlimited || (dx * dx + dy * dy + dz * dz <= max_dsq);
                    if (in_range)
                    {
                        // Hard lock: keep orbiting the same target until the bind is
                        // released/untoggled — moving the crosshair does NOT switch.
                        out = sticky;
                        return true;
                    }
                }
            }

            if (best_look)
            {
                out = best_look;
                return true;
            }
            if (best_screen)
            {
                out = best_screen;
                return true;
            }
            // No world-distance fallback — that was locking the nearest body instead of aim.
            return false;
        }
    }

    void RunService()
    {
        timeBeginPeriod(1);

        std::uint64_t sticky_key = 0;
        float angle = 0.f;
        constexpr float kTwoPi = 6.28318530718f;
        constexpr int kSubSteps = 8;

        bool toggle_on = false;
        bool key_prev = false;
        bool was_orbit_on = false;

        float saved_gravity = 0.f;
        bool gravity_overridden = false;

        SDK::Vector3 smooth_pos{};
        bool have_smooth = false;
        SDK::Vector3 origin_pos{};
        bool have_origin = false;
        bool spectate_on = false;
        std::uint64_t saved_subject = 0;

        LARGE_INTEGER frequency{};
        LARGE_INTEGER last_time{};
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&last_time);

        while (true)
        {
            try
            {

                const int key = Globals::Settings::Orbit_Key;
                const int mode = Globals::Settings::Orbit_Mode;
                const bool down = Key_Down(key);
                const bool focused = Game_Focused();
                bool key_active = false;
                if (key > 0)
                {
                    if (mode == 1)
                    {
                        if (focused && down && !key_prev)
                            toggle_on = !toggle_on;
                        key_active = toggle_on;
                    }
                    else
                    {
                        key_active = focused && down;
                        toggle_on = false;
                    }
                }
                else
                {
                    toggle_on = false;
                }
                key_prev = down;

                if (Globals::Settings::Safe_Mode)
                {
                    Globals::Settings::Orbit_Enabled = false;
                    Globals::Settings::Orbit_Key_Active.store(false);
                }
                const bool orbit_on = Globals::Settings::Orbit_Enabled && key_active && Game_Focused();
                Globals::Settings::Orbit_Key_Active.store(orbit_on);

                if (!orbit_on && was_orbit_on)
                {
                    if (Globals::Settings::Orbit_Return_To_Origin && have_origin
                        && Globals::LocalPlayer.HumanoidRootPart.Address && Valid_Pos(origin_pos))
                    {
                        SDK::Part local_hrp(Globals::LocalPlayer.HumanoidRootPart.Address);
                        const SDK::Vector3 zero{ 0.f, 0.f, 0.f };
                        for (int i = 0; i < 48; ++i)
                        {
                            local_hrp.Set_PartPosition(origin_pos);
                            local_hrp.Write_Velocity(zero);
                        }
                    }
                    if (spectate_on && Globals::Camera.Address && saved_subject && Driver)
                        Driver->Write<std::uint64_t>(
                            Globals::Camera.Address + Offsets::Camera::CameraSubject, saved_subject);
                    have_origin = false;
                    spectate_on = false;
                    saved_subject = 0;
                }

                // Fresh press: drop sticky so we re-pick nearest to crosshair.
                if (orbit_on && !was_orbit_on)
                {
                    sticky_key = 0;
                    have_smooth = false;
                    angle = 0.f;
                    if (Globals::LocalPlayer.HumanoidRootPart.Address)
                    {
                        SDK::Part local_hrp(Globals::LocalPlayer.HumanoidRootPart.Address);
                        origin_pos = local_hrp.Get_PartPosition();
                        have_origin = Valid_Pos(origin_pos);
                    }
                }
                was_orbit_on = orbit_on;

                const uintptr_t ws = Globals::Workspace.Address;
                const uintptr_t world = ws ? Driver->Read<std::uintptr_t>(ws + Offsets::Workspace::World) : 0;
                if (orbit_on && world)
                {
                    if (!gravity_overridden)
                    {
                        saved_gravity = Driver->Read<float>(world + Offsets::World::Gravity);
                        gravity_overridden = true;
                    }
                    Driver->Write<float>(world + Offsets::World::Gravity, 0.f);
                }
                else if (gravity_overridden)
                {
                    if (world)
                        Driver->Write<float>(world + Offsets::World::Gravity, saved_gravity);
                    gravity_overridden = false;
                }

                if (!orbit_on || !Driver || !Driver->Get_Handle())
                {
                    sticky_key = 0;
                    angle = 0.f;
                    have_smooth = false;
                }
                else
                {
                    // 0 = unlimited range
                    const float max_distance = Globals::Settings::Orbit_MaxDistance;
                    const SDK::Player* target = nullptr;
                    if (Find_Orbit_Target(max_distance, sticky_key, target) && target)
                    {
                        sticky_key = target->UserID;

                        if (Globals::Settings::Orbit_Spectate && Globals::Camera.Address
                            && target->Humanoid.Address && Driver)
                        {
                            if (!spectate_on)
                            {
                                saved_subject = Driver->Read<std::uint64_t>(
                                    Globals::Camera.Address + Offsets::Camera::CameraSubject);
                                spectate_on = true;
                            }
                            Driver->Write<std::uint64_t>(
                                Globals::Camera.Address + Offsets::Camera::CameraSubject,
                                target->Humanoid.Address);
                        }
                        else if (spectate_on)
                        {
                            if (Globals::Camera.Address && saved_subject && Driver)
                                Driver->Write<std::uint64_t>(
                                    Globals::Camera.Address + Offsets::Camera::CameraSubject, saved_subject);
                            spectate_on = false;
                            saved_subject = 0;
                        }

                        SDK::Instance center_part = target->HumanoidRootPart.Address
                            ? target->HumanoidRootPart
                            : (target->UpperTorso.Address ? target->UpperTorso : target->Head);
                        if (center_part.Address && Globals::LocalPlayer.HumanoidRootPart.Address)
                        {
                            const SDK::Vector3 center = Part_World(center_part);
                            if (Valid_Pos(center))
                            {
                                static auto last_tick = std::chrono::steady_clock::time_point{};
                                const auto now_tick = std::chrono::steady_clock::now();
                                float dt = 1.f / 144.f;
                                if (last_tick.time_since_epoch().count() != 0)
                                {
                                    dt = std::chrono::duration<float>(now_tick - last_tick).count();
                                    dt = std::clamp(dt, 0.001f, 0.033f);
                                }
                                last_tick = now_tick;

                                const float radius = (std::max)(0.5f, Globals::Settings::Orbit_Radius);
                                const float speed = (std::max)(0.1f, Globals::Settings::Orbit_Speed);

                                angle += speed * dt;
                                if (angle > kTwoPi)
                                    angle -= kTwoPi;

                                const int type = Globals::Settings::Orbit_Type;
                                SDK::Vector3 offset{};
                                if (type == 2)
                                {
                                    static std::default_random_engine gen(
                                        static_cast<unsigned int>(GetTickCount()));
                                    static std::uniform_real_distribution<float> dx(-radius, radius);
                                    static std::uniform_real_distribution<float> dz(-radius, radius);
                                    const float hi = (std::max)(1.f, Globals::Settings::Orbit_Height * 2.f);
                                    std::uniform_real_distribution<float> dy(0.5f, hi);
                                    offset = SDK::Vector3{ dx(gen), dy(gen), dz(gen) };
                                }
                                else if (type == 1)
                                {
                                    offset = SDK::Vector3{
                                        0.f,
                                        std::sin(angle) * Globals::Settings::Orbit_Height,
                                        std::cos(angle) * Globals::Settings::Orbit_Height
                                    };
                                }
                                else
                                {
                                    offset = SDK::Vector3{
                                        std::sin(angle) * radius,
                                        Globals::Settings::Orbit_Height,
                                        std::cos(angle) * radius
                                    };
                                }

                                const SDK::Vector3 desired = center + offset;
                                SDK::Part local_hrp(Globals::LocalPlayer.HumanoidRootPart.Address);
                                const SDK::Part local_prim = local_hrp.Get_Primitive();
                                if (local_prim.Address)
                                {
                                    if (!have_smooth)
                                    {
                                        smooth_pos = local_hrp.Get_PartPosition();
                                        if (!Valid_Pos(smooth_pos))
                                            smooth_pos = desired;
                                        have_smooth = true;
                                    }

                                    // Stay on the orbit slot. A slow blend let physics drag
                                    // you back, which read as teleporting back and forth.
                                    const float blend = std::clamp(48.f * dt, 0.45f, 1.f);
                                    const SDK::Vector3 from = smooth_pos;
                                    smooth_pos.x += (desired.x - smooth_pos.x) * blend;
                                    smooth_pos.y += (desired.y - smooth_pos.y) * blend;
                                    smooth_pos.z += (desired.z - smooth_pos.z) * blend;

                                    // Micro-step the move so physics/render see a short run
                                    // of small positions instead of one hop per frame.
                                    const SDK::Vector3 step{
                                        (smooth_pos.x - from.x) / kSubSteps,
                                        (smooth_pos.y - from.y) / kSubSteps,
                                        (smooth_pos.z - from.z) / kSubSteps
                                    };
                                    SDK::Vector3 sub_pos = from;
                                    for (int i = 0; i < kSubSteps; ++i)
                                    {
                                        sub_pos.x += step.x;
                                        sub_pos.y += step.y;
                                        sub_pos.z += step.z;
                                        local_hrp.Set_PartPosition(sub_pos);
                                        local_hrp.Write_Velocity(SDK::Vector3{ 0.f, 0.f, 0.f });
                                        // Write rotation on the primitive directly — Set_Rotation
                                        // would Get_Primitive() again and corrupt memory.
                                        if (local_prim.Address)
                                            Driver->Write<SDK::Matrix3>(
                                                local_prim.Address + Offsets::Primitive::Rotation,
                                                Look_At_Upright(sub_pos, center));
                                    }
                                }
                            }
                            else
                            {
                                sticky_key = 0;
                                angle = 0.f;
                                have_smooth = false;
                            }
                        }
                        else
                        {
                            sticky_key = 0;
                            angle = 0.f;
                            have_smooth = false;
                        }
                    }
                    else
                    {
                        sticky_key = 0;
                        angle = 0.f;
                        have_smooth = false;
                    }
                }
            }
            catch (...)
            {
                sticky_key = 0;
                angle = 0.f;
                have_smooth = false;
                if (spectate_on && Globals::Camera.Address && saved_subject && Driver)
                    Driver->Write<std::uint64_t>(
                        Globals::Camera.Address + Offsets::Camera::CameraSubject, saved_subject);
                spectate_on = false;
                saved_subject = 0;
            }

            const double target_frame = 1.0 / 400.0;
            LARGE_INTEGER now_count{};
            QueryPerformanceCounter(&now_count);
            double elapsed = static_cast<double>(now_count.QuadPart - last_time.QuadPart) /
                static_cast<double>(frequency.QuadPart);
            if (elapsed < target_frame)
            {
                const DWORD sleep_ms = static_cast<DWORD>((target_frame - elapsed) * 1000.0);
                if (sleep_ms > 0)
                    Sleep(sleep_ms);
            }
            do
            {
                QueryPerformanceCounter(&now_count);
                elapsed = static_cast<double>(now_count.QuadPart - last_time.QuadPart) /
                    static_cast<double>(frequency.QuadPart);
            } while (elapsed < target_frame);
            last_time = now_count;
        }

        timeEndPeriod(1);
    }
}

#pragma optimize("", on)
