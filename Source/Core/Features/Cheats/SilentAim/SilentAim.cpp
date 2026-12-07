#include "SilentAim.h"
#include "Core/WebAuth/skStr.h"
#include "RaycastSilent.h"
#include "SpreadModsGc.h"
#include "Engine/Engine.h"
#include "Globals.hxx"
#include "Core/Graphics/Graphics.h"
#include "Core/Features/Cheats/WallCheck/MapParser.h"
#include "Core/Features/PlayerList/AvatarCache.h"
#include "Miscellaneous/Output/Output.h"
#include "ImGui/imgui.h"
#include <Windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <algorithm>
#include <limits>
#include <vector>
#include <random>
#include <cctype>
#include <chrono>
#include <thread>
#include <mutex>
#include <atomic>


#pragma optimize("", off)

namespace SilentAim {

    namespace {

        bool Viewport_Method();

        SDK::Vector3 Part_Position(const SDK::Instance& Part)
        {
            if (!Part.Address)
                return SDK::Vector3{};

            const SDK::Part P(Part.Address);
            if (!P.Address)
                return SDK::Vector3{};

            const SDK::Vector3 out = P.Get_Primitive().Get_Position();
            return out;
        }

        bool ValidScreen(float x, float y)
        {
            const bool ok = std::isfinite(x) && std::isfinite(y) && x > -0.5f && y > -0.5f;
            return ok;
        }

        struct Target
        {
            std::uint64_t uid = 0;
            SDK::Vector3 world{};
            SDK::Vector3 vel{};
            float dist = (std::numeric_limits<float>::max)();
            bool ok = false;
        };

        std::vector<SDK::Vector3> Collect_Body_Parts(const SDK::Player& Player)
        {
            std::vector<SDK::Vector3> parts;
            parts.reserve(20);

            const SDK::Instance* list[] = {
                &Player.Head, &Player.UpperTorso, &Player.Torso, &Player.HumanoidRootPart,
                &Player.LowerTorso, &Player.LeftArm, &Player.RightArm, &Player.LeftLeg,
                &Player.RightLeg, &Player.LeftLowerArm, &Player.RightLowerArm,
                &Player.LeftHand, &Player.RightHand, &Player.LeftUpperLeg,
                &Player.RightUpperLeg, &Player.LeftLowerLeg, &Player.RightLowerLeg,
                &Player.LeftFoot, &Player.RightFoot
            };

            for (const auto* part : list)
            {
                if (!part || !part->Address)
                    continue;

                const SDK::Vector3 world = Part_Position(*part);
                if (world.x == 0.f && world.y == 0.f && world.z == 0.f)
                    continue;

                parts.push_back(world);
            }

            return parts;
        }

        bool Part_In_Fov(const SDK::Vector3& world, float cx, float cy, float fov_sq)
        {
            const SDK::Vector2 w2s = Globals::VisualEngine.World_To_Screen_Unclamped(world);
            if (!ValidScreen(w2s.x, w2s.y))
                return false;

            const float dx = w2s.x - cx;
            const float dy = w2s.y - cy;
            const bool inside = dx * dx + dy * dy <= fov_sq;
            return inside;
        }

        SDK::Vector3 Closest_Body_Part(const SDK::Player& Player, const SDK::Vector3& ,
            float cx, float cy, float fov_sq)
        {
            const std::vector<SDK::Vector3> parts = Collect_Body_Parts(Player);
            if (parts.empty())
                return Part_Position(Player.Head);

            const SDK::Vector3* best = &parts.front();
            float best_dist = (std::numeric_limits<float>::max)();

            for (const SDK::Vector3& part : parts)
            {
                if (!Part_In_Fov(part, cx, cy, fov_sq))
                    continue;

                
                const SDK::Vector2 w2s = Globals::VisualEngine.World_To_Screen_Unclamped(part);
                const float dx = w2s.x - cx;
                const float dy = w2s.y - cy;
                const float dist = dx * dx + dy * dy;
                if (dist < best_dist)
                {
                    best_dist = dist;
                    best = &part;
                }
            }

            const SDK::Vector3 out = *best;
            return out;
        }

        // Hitpart UI: 0 Closest Part, 1 Head, 2 Torso, 3 HRP, 4 Left Leg, 5 Right Leg, 6 Closest Point
        const SDK::Instance* Player_Part(const SDK::Player& P, int idx)
        {
            switch (idx)
            {
            case 1: return &P.Head;
            case 2: return &P.Torso;
            case 3: return &P.HumanoidRootPart;
            case 4: return &P.LeftLeg;
            case 5: return &P.RightLeg;
            default: return &P.Head;
            }
        }

        void Consider_Part(const SDK::Player& P, const SDK::Instance& Part, float cx, float cy,
            float fov_sq, const SDK::Vector3& camera_pos, Target& best)
        {
            const SDK::Vector3 world = Part_Position(Part);
            if (world.x == 0.f && world.y == 0.f && world.z == 0.f)
                return;

            if (Globals::Settings::Wall_Check && !MapParser::Is_Visible(camera_pos, world))
                return;

            const SDK::Vector2 w2s = Globals::VisualEngine.World_To_Screen_Unclamped(world);
            if (!ValidScreen(w2s.x, w2s.y))
                return;

            const float dx = w2s.x - cx;
            const float dy = w2s.y - cy;
            const float dist_sq = dx * dx + dy * dy;
            if (dist_sq > fov_sq)
                return;

            
            if (dist_sq < best.dist)
            {
                best.uid = P.UserID;
                best.world = world;
                best.dist = dist_sq;
                best.ok = true;
            }
        }

        bool Is_Roblox_Focused()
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

        
        bool Get_Aim_Cursor(float& out_x, float& out_y)
        {
            const ImVec2 disp = ImGui::GetIO().DisplaySize;
            out_x = disp.x * 0.5f;
            out_y = disp.y * 0.5f;

            POINT cur{};
            if (GetCursorPos(&cur))
            {
                out_x = static_cast<float>(cur.x);
                out_y = static_cast<float>(cur.y);
                return true;
            }

            const ImVec2 mouse = ImGui::GetIO().MousePos;
            if (mouse.x >= 0.f && mouse.y >= 0.f)
            {
                out_x = mouse.x;
                out_y = mouse.y;
                return true;
            }
            return false;
        }

        float& Vec_Comp(SDK::Vector3& v, int i)
        {
            float& out = i == 0 ? v.x : (i == 1 ? v.y : v.z);
            return out;
        }

        float Vec_Comp(const SDK::Vector3& v, int i)
        {
            const float out = i == 0 ? v.x : (i == 1 ? v.y : v.z);
            return out;
        }

        SDK::Vector3 Closest_Surface_Point(const SDK::Instance& Part, float cx, float cy, int density)
        {
            if (!Part.Address)
                return {};

            const SDK::Part prim(Part.Address);
            const SDK::Part body = prim.Get_Primitive();
            if (!body.Address)
                return Part_Position(Part);

            const SDK::Vector3 pos = body.Get_Position();
            const SDK::Vector3 size = body.Get_Size();
            const SDK::Matrix3 rot = body.Get_Rotation();

            if (size.x == 0.f && size.y == 0.f && size.z == 0.f)
                return pos;

            const int grid = (std::max)(2, 2 * (std::clamp)(density, 1, 6));
            constexpr float shrink = 0.85f;
            const SDK::Vector3 sz{ size.x * shrink, size.y * shrink, size.z * shrink };
            const SDK::Vector3 half{ sz.x * 0.5f, sz.y * 0.5f, sz.z * 0.5f };

            struct Face { int n; float sign; int t1; int t2; };
            static constexpr Face faces[6] = {
                { 0,  1.f, 1, 2 }, { 0, -1.f, 1, 2 },
                { 1,  1.f, 0, 2 }, { 1, -1.f, 0, 2 },
                { 2,  1.f, 0, 1 }, { 2, -1.f, 0, 1 },
            };

            SDK::Vector3 best = pos;
            float best_dsq = (std::numeric_limits<float>::max)();
            const float step = 1.f / static_cast<float>(grid - 1);

            for (const Face& face : faces)
            {
                for (int i = 0; i < grid; ++i)
                {
                    for (int j = 0; j < grid; ++j)
                    {
                        SDK::Vector3 local{};
                        Vec_Comp(local, face.n) = face.sign * Vec_Comp(half, face.n);
                        Vec_Comp(local, face.t1) = (i * step * Vec_Comp(sz, face.t1)) - Vec_Comp(half, face.t1);
                        Vec_Comp(local, face.t2) = (j * step * Vec_Comp(sz, face.t2)) - Vec_Comp(half, face.t2);

                        const SDK::Vector3 world = pos + (rot * local);
                        const SDK::Vector2 sp = Globals::VisualEngine.World_To_Screen_Unclamped(world);
                        if (!ValidScreen(sp.x, sp.y))
                            continue;

                        const float dx = sp.x - cx;
                        const float dy = sp.y - cy;
                        const float dsq = dx * dx + dy * dy;
                        if (dsq < best_dsq)
                        {
                            best_dsq = dsq;
                            best = world;
                        }
                    }
                }
            }

            const SDK::Vector3 out = best;
            return out;
        }

        const SDK::Instance* Nearest_Part_Instance(const SDK::Player& Player, float cx, float cy, float fov_sq)
        {
            const SDK::Instance* best = nullptr;
            float best_dsq = (std::numeric_limits<float>::max)();

            const SDK::Instance* parts[] = {
                &Player.Head, &Player.UpperTorso, &Player.Torso, &Player.HumanoidRootPart,
                &Player.LowerTorso, &Player.LeftArm, &Player.RightArm, &Player.LeftLeg,
                &Player.RightLeg, &Player.LeftLowerArm, &Player.RightLowerArm,
                &Player.LeftHand, &Player.RightHand, &Player.LeftUpperLeg,
                &Player.RightUpperLeg, &Player.LeftLowerLeg, &Player.RightLowerLeg,
                &Player.LeftFoot, &Player.RightFoot
            };

            for (const auto* part : parts)
            {
                if (!part || !part->Address)
                    continue;

                const SDK::Vector3 world = Part_Position(*part);
                if (world.x == 0.f && world.y == 0.f && world.z == 0.f)
                    continue;

                const SDK::Vector2 w2s = Globals::VisualEngine.World_To_Screen_Unclamped(world);
                if (!ValidScreen(w2s.x, w2s.y))
                    continue;

                const float dx = w2s.x - cx;
                const float dy = w2s.y - cy;
                const float dsq = dx * dx + dy * dy;
                if (dsq > fov_sq)
                    continue;

                if (dsq < best_dsq)
                {
                    best_dsq = dsq;
                    best = part;
                }
            }

            return best;
        }

        bool Evaluate_Player(const SDK::Player& Player, int part_mode, float cx, float cy,
            float fov_sq, const SDK::Vector3& camera_pos, Target& best)
        {
            if (part_mode == 0)
            {
                const SDK::Vector3 aim = Closest_Body_Part(Player, camera_pos, cx, cy, fov_sq);
                if (!Part_In_Fov(aim, cx, cy, fov_sq))
                    return false;

                
                const SDK::Vector2 w2s = Globals::VisualEngine.World_To_Screen_Unclamped(aim);
                const float dx = w2s.x - cx;
                const float dy = w2s.y - cy;
                const float dist_sq = dx * dx + dy * dy;
                if (dist_sq < best.dist)
                {
                    best.uid = Player.UserID;
                    best.world = aim;
                    best.dist = dist_sq;
                    best.ok = true;
                }
                return best.ok;
            }

            if (part_mode == 6) // Closest Point (bottom of hitpart list)
            {
                const SDK::Instance* nearest = Nearest_Part_Instance(Player, cx, cy, fov_sq);
                if (!nearest)
                    return false;

                const SDK::Vector3 center = Part_Position(*nearest);
                SDK::Vector3 aim = center;
                // No-spread always on — aim at part center for reliable hits.
                (void)cx; (void)cy;

                if (!Part_In_Fov(aim, cx, cy, fov_sq))
                    return false;

                
                const SDK::Vector2 w2s = Globals::VisualEngine.World_To_Screen_Unclamped(aim);
                const float dx = w2s.x - cx;
                const float dy = w2s.y - cy;
                const float dist_sq = dx * dx + dy * dy;
                if (dist_sq < best.dist)
                {
                    best.uid = Player.UserID;
                    best.world = aim;
                    best.dist = dist_sq;
                    best.ok = true;
                }
                return best.ok;
            }

            const SDK::Instance* primary = Player_Part(Player, part_mode);
            Consider_Part(Player, *primary, cx, cy, fov_sq, camera_pos, best);
            if (!best.ok)
            {
                Consider_Part(Player, Player.Head, cx, cy, fov_sq, camera_pos, best);
                Consider_Part(Player, Player.HumanoidRootPart, cx, cy, fov_sq, camera_pos, best);
            }

            const bool out = best.ok;
            return out;
        }

        SDK::Vector3 Get_Linear_Velocity(const SDK::Instance& Part)
        {
            SDK::Vector3 out{};
            if (Part.Address)
            {
                const SDK::Part P(Part.Address);
                const std::uintptr_t prim =
                    Driver->Read<std::uintptr_t>(P.Address + Offsets::BasePart::Primitive);
                if (prim)
                {
                    SDK::Vector3 v = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity);
                    if (std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z))
                    {
                        
                        const float vsq = v.x*v.x + v.y*v.y + v.z*v.z;
                        if (!(vsq > 10000.f * 10000.f)) 
                            out = v;
                    }
                }
            }
            return out;
        }

        void Update_Key_State()
        {
            const int mode = Globals::Settings::Silent_Aim_Key_Mode;
            const bool target_mode = Globals::Settings::Silent_Aim_Mode == 1;
            const int key = target_mode
                ? Globals::Settings::Silent_Aim_Target_Key
                : Globals::Settings::Silent_Aim_Key;

            if (mode == 2)
            {
                Globals::Settings::Silent_Aim_Key_Active = true;
                return;
            }

            static bool s_prev = false;
            const bool down = key > 0 && (GetAsyncKeyState(key) & 0x8000) != 0;

            if (mode == 1)
                Globals::Settings::Silent_Aim_Key_Active = down;
            else if (down && !s_prev)
                Globals::Settings::Silent_Aim_Key_Active = !Globals::Settings::Silent_Aim_Key_Active;

            s_prev = down;
        }

        bool Viewport_Method()
        {
            const bool vp = SilentAim::Viewport_Method();
            return vp;
        }

        // Classic Roblox ViewportPointToRay redirect (same math as Camera::FetchViewPort).
        // Using 2*(size-target) misses a lot of shots; the ratio form stays accurate at edges.
        std::uint32_t Calculate_Viewport(float tx, float ty, float sx, float sy)
        {
            if (!(sx > 1.f) || !(sy > 1.f) || !std::isfinite(sx) || !std::isfinite(sy) ||
                !std::isfinite(tx) || !std::isfinite(ty))
            {
                return 0;
            }

            // Inline Camera::FetchViewPort math (non-const method).
            const float mx = sx * 0.5f;
            const float my = sy * 0.5f;
            double target_y = static_cast<double>(ty);
            if (target_y < 1.0) target_y = 1.0;
            if (target_y > static_cast<double>(sy) - 1.0) target_y = static_cast<double>(sy) - 1.0;

            double ratio = static_cast<double>(my) / target_y;
            double vy = static_cast<double>(sy) * ratio;
            if (vy > 32767.0) vy = 32767.0;
            if (vy < 1.0) vy = 1.0;

            ratio = vy / static_cast<double>(sy);
            double vx = 2.0 * static_cast<double>(mx) -
                ratio * (2.0 * static_cast<double>(tx) - static_cast<double>(sx));
            if (vx > 32767.0) vx = 32767.0;
            if (vx < 1.0) vx = 1.0;

            const auto ox = static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(vx)));
            const auto oy = static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(vy)));
            return static_cast<std::uint32_t>(ox) |
                (static_cast<std::uint32_t>(oy) << 16);
        }

        std::mutex s_vp_mtx;
        std::uint64_t s_vp_cam = 0;
        std::uint32_t s_vp_saved = 0;
        bool s_vp_have_saved = false;
        bool s_vp_live_spoof = false;
        // While ESP is drawing, keep the real Camera.Viewport so W2S doesn't jitter.
        std::atomic<bool> s_esp_hold{ false };

        std::atomic<float> s_vp_x{ 0.f };
        std::atomic<float> s_vp_y{ 0.f };
        std::atomic<bool> s_vp_has_aim{ false };
        std::atomic<std::uint64_t> s_vp_last_fire_ms{ 0 };
        std::atomic<std::uint64_t> s_vp_last_log{ 0 };

        // Prefer Camera.ViewportSize (same space ViewportPointToRay uses). Fall back to VE dims.
        bool Resolve_Viewport_Screen(std::uint64_t cam, float& sx, float& sy)
        {
            sx = 0.f;
            sy = 0.f;
            if (cam && Driver && Driver->Get_Handle())
            {
                const SDK::Vector2 vs =
                    Driver->Read<SDK::Vector2>(cam + Offsets::Camera::ViewportSize);
                if (vs.x >= 1.f && vs.y >= 1.f &&
                    std::isfinite(vs.x) && std::isfinite(vs.y) &&
                    vs.x < 20000.f && vs.y < 20000.f)
                {
                    sx = vs.x;
                    sy = vs.y;
                    return true;
                }
            }
            if (s_vp_have_saved && s_vp_cam == cam)
            {
                const auto rx = static_cast<std::int16_t>(s_vp_saved & 0xFFFF);
                const auto ry = static_cast<std::int16_t>((s_vp_saved >> 16) & 0xFFFF);
                if (rx > 0 && ry > 0)
                {
                    sx = static_cast<float>(rx);
                    sy = static_cast<float>(ry);
                    return true;
                }
            }
            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            if (dims.x >= 1.f && dims.y >= 1.f &&
                std::isfinite(dims.x) && std::isfinite(dims.y))
            {
                sx = dims.x;
                sy = dims.y;
                return true;
            }
            return false;
        }

        std::uint32_t Pack_Viewport_XY(float x, float y)
        {
            const auto ox = static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(x)));
            const auto oy = static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(y)));
            return static_cast<std::uint32_t>(ox) |
                (static_cast<std::uint32_t>(oy) << 16);
        }

        // Identity viewport (target == mouse) resolves to screen size — fallback only.
        std::uint32_t Identity_Viewport(std::uint64_t cam)
        {
            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            if (cam && Driver && Driver->Get_Handle())
            {
                const SDK::Vector2 vs =
                    Driver->Read<SDK::Vector2>(cam + Offsets::Camera::ViewportSize);
                if (vs.x >= 1.f && vs.y >= 1.f &&
                    std::isfinite(vs.x) && std::isfinite(vs.y) &&
                    vs.x < 20000.f && vs.y < 20000.f)
                {
                    return Pack_Viewport_XY(vs.x, vs.y);
                }
            }
            if (dims.x >= 1.f && dims.y >= 1.f &&
                std::isfinite(dims.x) && std::isfinite(dims.y))
            {
                return Pack_Viewport_XY(dims.x, dims.y);
            }
            return Pack_Viewport_XY(1920.f, 1080.f);
        }

        // Armed = keyed silent + a published screen aim. Spoof stays up the whole
        // time so the game never samples the real viewport between ESP frames /
        // click edges (that was leaking "real aim" shots).
        bool Viewport_Armed()
        {
            return s_vp_has_aim.load(std::memory_order_acquire) &&
                Globals::Settings::Silent_Aim &&
                Globals::Settings::Silent_Aim_Key_Active &&
                Viewport_Method();
        }

        bool Viewport_Fire_Window()
        {
            const bool holding = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            const auto now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            if (holding)
                s_vp_last_fire_ms.store(static_cast<std::uint64_t>(now_ms));

            // Extra sticky window around LMB for pellet / remote delay after release.
            constexpr std::int64_t kGraceMs = 280;
            const std::uint64_t last = s_vp_last_fire_ms.load();
            return holding ||
                (last != 0 &&
                    (now_ms - static_cast<std::int64_t>(last)) >= 0 &&
                    (now_ms - static_cast<std::int64_t>(last)) < kGraceMs);
        }

        bool Viewport_Should_Hold_Spoof()
        {
            // Hold spoof whenever armed, and keep it a bit after LMB for pellets.
            return Viewport_Armed() ||
                (Viewport_Method() &&
                    Globals::Settings::Silent_Aim &&
                    Globals::Settings::Silent_Aim_Key_Active &&
                    Viewport_Fire_Window() &&
                    s_vp_has_aim.load(std::memory_order_acquire));
        }

        // Capture Roblox's real Camera.Viewport ONLY while we are not spoofing.
        // Never invent it from dims while a spoof could be live — that permanently
        // poisons BillboardGui / Hood Customs names.
        void Viewport_Capture_Real_Unlocked(std::uint64_t cam)
        {
            if (!cam || !Driver || !Driver->Get_Handle() || s_vp_live_spoof)
                return;

            std::uint32_t a =
                Driver->Read<std::uint32_t>(cam + Offsets::Camera::Viewport);
            std::uint32_t b =
                Driver->Read<std::uint32_t>(cam + Offsets::Camera::Viewport);
            if (a == 0 && b == 0)
                return;
            if (a == 0)
                a = b;
            else if (b != 0 && b != a)
                a = b; // engine can tick between reads — still save a valid snapshot

            // Trust the raw engine value verbatim so the restore is exact.
            // Inventing an "identity" size from dims is what permanently skews
            // BillboardGui / name tags - Roblox's real viewport usually excludes
            // the topbar, so dims != the true value.
            const auto sx = static_cast<std::int16_t>(a & 0xFFFF);
            const auto sy = static_cast<std::int16_t>((a >> 16) & 0xFFFF);
            if (sx <= 0 || sy <= 0)
                return;

            s_vp_saved = a;
            s_vp_cam = cam;
            s_vp_have_saved = true;
        }

        void Viewport_Write_Real_Unlocked(std::uint64_t cam)
        {
            if (!cam || !Driver || !Driver->Get_Handle())
                return;
            if (!s_vp_have_saved || s_vp_cam != cam)
            {
                // Nothing trustworthy captured - leave the live value alone
                // instead of inventing one (that skews name tags permanently).
                s_vp_live_spoof = false;
                Viewport_Capture_Real_Unlocked(cam);
                return;
            }
            Driver->Write<std::uint32_t>(cam + Offsets::Camera::Viewport, s_vp_saved);
            s_vp_live_spoof = false;
            // Re-sync from engine after restore so the next spoof saves clean.
            Viewport_Capture_Real_Unlocked(cam);
        }

        void Viewport_Write_Now()
        {
            const std::uint64_t cam = Globals::Camera.Address;
            if (!cam || !Driver || !Driver->Get_Handle())
                return;

            std::lock_guard<std::mutex> lock(s_vp_mtx);

            // Keep spoof through ESP frames when armed — restoring here was the
            // main leak (game samples Camera.Viewport mid-draw → real aim).
            const bool armed = Viewport_Should_Hold_Spoof();

            if (!armed)
            {
                if (s_vp_live_spoof)
                    Viewport_Write_Real_Unlocked(cam);
                else if (!s_esp_hold.load(std::memory_order_acquire))
                    Viewport_Capture_Real_Unlocked(cam);
                return;
            }

            float sx = 0.f, sy = 0.f;
            if (!Resolve_Viewport_Screen(cam, sx, sy))
            {
                if (s_vp_live_spoof)
                    Viewport_Write_Real_Unlocked(cam);
                return;
            }

            float tx = s_vp_x.load(std::memory_order_acquire);
            float ty = s_vp_y.load(std::memory_order_acquire);
            if (!std::isfinite(tx) || !std::isfinite(ty))
            {
                if (s_vp_live_spoof)
                    Viewport_Write_Real_Unlocked(cam);
                return;
            }

            // World_To_Screen is in VisualEngine dimension space — scale into
            // Camera.ViewportSize space when they differ (topbar / inset).
            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            if (dims.x > 1.f && dims.y > 1.f &&
                std::isfinite(dims.x) && std::isfinite(dims.y) &&
                (std::fabs(dims.x - sx) > 0.5f || std::fabs(dims.y - sy) > 0.5f))
            {
                tx *= sx / dims.x;
                ty *= sy / dims.y;
            }

            // Snapshot the real viewport once before the first spoof write.
            if (!s_vp_live_spoof)
                Viewport_Capture_Real_Unlocked(cam);
            if (!s_vp_have_saved || s_vp_cam != cam)
            {
                const std::uint32_t live =
                    Driver->Read<std::uint32_t>(cam + Offsets::Camera::Viewport);
                const auto lx = static_cast<std::int16_t>(live & 0xFFFF);
                const auto ly = static_cast<std::int16_t>((live >> 16) & 0xFFFF);
                if (live != 0 && lx > 0 && ly > 0)
                {
                    s_vp_saved = live;
                    s_vp_cam = cam;
                    s_vp_have_saved = true;
                }
                else if (s_vp_live_spoof)
                {
                    Viewport_Write_Real_Unlocked(cam);
                    return;
                }
                else
                {
                    return;
                }
            }

            SDK::Camera cam_obj(cam);
            const SDK::Vector2 packed = cam_obj.FetchViewPort({ tx, ty }, { sx, sy });
            const std::uint32_t v = Pack_Viewport_XY(packed.x, packed.y);
            if (v == 0)
            {
                if (s_vp_live_spoof)
                    Viewport_Write_Real_Unlocked(cam);
                return;
            }

            // Hammer the same value — engine / script can race a single write.
            const auto addr = cam + Offsets::Camera::Viewport;
            Driver->Write<std::uint32_t>(addr, v);
            Driver->Write<std::uint32_t>(addr, v);
            Driver->Write<std::uint32_t>(addr, v);
            s_vp_live_spoof = true;
        }

        void Viewport_Ensure_Real()
        {
            if (Viewport_Should_Hold_Spoof())
                return;

            const std::uint64_t cam = Globals::Camera.Address;
            if (!cam || !Driver || !Driver->Get_Handle())
                return;
            std::lock_guard<std::mutex> lock(s_vp_mtx);
            if (s_vp_live_spoof)
                Viewport_Write_Real_Unlocked(cam);
            else if (Viewport_Method() && Globals::Settings::Silent_Aim)
                Viewport_Capture_Real_Unlocked(cam);
        }

        void Viewport_Publish(const SDK::Vector3& target_world)
        {
            const SDK::Vector2 sp = Globals::VisualEngine.World_To_Screen_Unclamped(target_world);

            if (std::isfinite(sp.x) && std::isfinite(sp.y) &&
                sp.x > -5000.f && sp.y > -5000.f)
            {
                s_vp_x.store(sp.x);
                s_vp_y.store(sp.y);
                s_vp_has_aim.store(true);
            }
            else if (!s_vp_has_aim.load())
            {
                return;
            }

            Viewport_Write_Now();
        }

        void Viewport_Writer_Thread()
        {
            // 1ms timer resolution — without this, sleep_for(1ms) rounds up to
            // ~15ms and the spoof lags the click, leaking the real viewport.
            timeBeginPeriod(1);
            while (true)
            {
                if (Viewport_Should_Hold_Spoof())
                {
                    // Keep Camera.Viewport redirected while locked. Hammer only
                    // around the shot — continuous yield-spam starved ESP driver reads.
                    Viewport_Write_Now();
                    if (Viewport_Fire_Window())
                        std::this_thread::sleep_for(std::chrono::microseconds(400));
                    else
                        std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
                else
                {
                    Viewport_Ensure_Real();
                    std::this_thread::sleep_for(std::chrono::milliseconds(3));
                }
            }
        }

        void Viewport_Ensure_Writer()
        {
            static std::once_flag s_once;
            std::call_once(s_once, [] {
                std::thread(Viewport_Writer_Thread).detach();
            });
        }

        void Viewport_Restore_Viewport()
        {
            const std::uint64_t cam = Globals::Camera.Address;
            std::lock_guard<std::mutex> lock(s_vp_mtx);
            if (cam && Driver && Driver->Get_Handle())
                Viewport_Write_Real_Unlocked(cam);
            s_vp_have_saved = false;
            s_vp_cam = 0;
        }

        struct RedirectState
        {
            SDK::Vector3 aim{};
            SDK::Vector3 vel{};
            std::uint64_t uid = 0;
            bool valid = false;
            int grace = 0;
        };

        static RedirectState s_redirect{};

        void Clear_Redirect()
        {
            s_redirect = {};
            
            if (s_vp_has_aim.load())
            {
                s_vp_has_aim.store(false);
                Viewport_Restore_Viewport();
            }
            RaycastSilent::Passthrough();
        }

        std::uintptr_t Prim_For_Uid(std::uint64_t uid)
        {
            std::uintptr_t out = 0;
            const auto snap = Globals::Player_Cache.get();
            if (!snap || uid == 0)
            {
                return out;
            }
            for (const auto& P : *snap)
            {
                if (P.UserID != uid)
                    continue;
                const SDK::Instance* part = Player_Part(P, Globals::Settings::Silent_Aim_Part);
                if (!part || !part->Address)
                    part = P.Head.Address ? &P.Head : &P.HumanoidRootPart;
                if (part && part->Address)
                {
                    const SDK::Part p(part->Address);
                    out = p.Get_Primitive().Address;
                }
                break;
            }
            return out;
        }

        // Glock ApplySpread: pixel jitter when the hitchance roll misses.
        // Converted through the camera so viewport and raycast share one aim point.
        void Apply_Silent_Spread(SDK::Vector3& aim_world, const SDK::Vector3& camera_pos)
        {
            if (!Globals::Settings::Silent_Aim_Spread || Globals::Settings::Silent_Aim_Method != 1)
            {
                return;
            }

            float hitchance = Globals::Settings::Silent_Aim_Hitchance;
            if (!std::isfinite(hitchance))
                hitchance = 100.f;
            if (hitchance < 0.f) hitchance = 0.f;
            if (hitchance > 100.f) hitchance = 100.f;
            if (hitchance >= 99.5f)
            {
                return;
            }

            float sx = Globals::Settings::Silent_Aim_Spread_X;
            float sy = Globals::Settings::Silent_Aim_Spread_Y;
            if (!std::isfinite(sx) || sx < 0.f) sx = 0.f;
            if (!std::isfinite(sy) || sy < 0.f) sy = 0.f;
            if (sx > 64.f) sx = 64.f;
            if (sy > 64.f) sy = 64.f;
            if (sx <= 0.f && sy <= 0.f)
            {
                return;
            }

            static thread_local std::mt19937 spread_rng{ std::random_device{}() };
            std::uniform_real_distribution<float> roll(0.f, 100.f);
            if (roll(spread_rng) <= hitchance)
            {
                return;
            }

            float jx = 0.f;
            float jy = 0.f;
            if (sx > 0.f)
            {
                std::uniform_real_distribution<float> dx(-sx, sx);
                jx = dx(spread_rng);
            }
            if (sy > 0.f)
            {
                std::uniform_real_distribution<float> dy(-sy, sy);
                jy = dy(spread_rng);
            }

            SDK::Vector3 right{ 1.f, 0.f, 0.f };
            SDK::Vector3 up{ 0.f, 1.f, 0.f };
            if (Globals::Camera.Address)
            {
                const SDK::Matrix3 rot = Globals::Camera.Get_CameraRot();
                right = SDK::Vector3{ -rot.data[0], -rot.data[3], -rot.data[6] };
                up = SDK::Vector3{ rot.data[1], rot.data[4], rot.data[7] };
                const float rl = right.magnitude();
                const float ul = up.magnitude();
                if (rl > 1e-4f)
                    right = right / rl;
                if (ul > 1e-4f)
                    up = up / ul;
            }

            float dist = (aim_world - camera_pos).magnitude();
            if (!(dist > 0.5f) || !std::isfinite(dist))
                dist = 10.f;
            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            const float focal = (dims.y > 1.f) ? dims.y * 0.5f : 540.f;
            const float scale = dist / focal;
            aim_world = aim_world + right * (jx * scale) + up * (-jy * scale);
        }

        bool Viewport_Should_Spoof()
        {
            const bool spoof = Viewport_Method() &&
                Globals::Settings::Silent_Aim &&
                Globals::Settings::Silent_Aim_Key_Active;
            return spoof;
        }

        
        void Commit_Aim(const SDK::Vector3& target_world, const SDK::Vector3& camera_pos, bool use_spread,
            std::uint64_t aim_uid = 0)
        {
            (void)camera_pos;
            (void)use_spread;
            if (Viewport_Method())
            {
                if (Viewport_Should_Spoof())
                    Viewport_Publish(target_world);
                else if (s_vp_has_aim.exchange(false))
                    Viewport_Restore_Viewport();
                RaycastSilent::Passthrough();
                return;
            }

            // Raycast path — Viewport spoof stays untouched.
            if (s_vp_has_aim.exchange(false))
                Viewport_Restore_Viewport();

            const std::uint64_t uid = aim_uid ? aim_uid : Globals::Aim_Target_UserID.load();
            const std::uintptr_t prim = Prim_For_Uid(uid);
            if (prim && Globals::Settings::Silent_Aim_Key_Active
                && std::isfinite(target_world.x) && std::isfinite(target_world.y) && std::isfinite(target_world.z))
                RaycastSilent::Arm(prim, target_world.x, target_world.y, target_world.z);
            else
                RaycastSilent::Passthrough();
        }

        void Commit_Redirect(const SDK::Vector3& aim, const SDK::Vector3& vel, std::uint64_t uid)
        {
            s_redirect.aim = aim;
            s_redirect.vel = vel;
            s_redirect.uid = uid;
            s_redirect.valid = true;
            s_redirect.grace = 0;
        }

        bool Restore_Redirect(SDK::Vector3& aim, SDK::Vector3& vel, std::uint64_t& uid)
        {
            if (!s_redirect.valid || s_redirect.grace >= 90)
                return false;

            aim = s_redirect.aim;
            vel = s_redirect.vel;
            uid = s_redirect.uid;
            ++s_redirect.grace;
            const bool restored = true;
            return restored;
        }

        void Run_Service_Impl()
        {
            assisted::roblox::hook_silentaim();

            const bool enabled = Globals::Settings::Silent_Aim;
            const bool viewport = Viewport_Method();

            Viewport_Ensure_Writer();

            // Keep Viewport scrub when on Raycast so nametags never stick skewed.
            {
                static bool s_vp_was_on = false;
                const bool vp_on = Viewport_Should_Spoof();
                if (!viewport)
                {
                    if (s_vp_has_aim.exchange(false) || s_vp_was_on)
                        Viewport_Restore_Viewport();
                    s_vp_was_on = false;
                }
                else if (!vp_on && s_vp_was_on)
                {
                    s_vp_has_aim.store(false);
                    Viewport_Restore_Viewport();
                    s_vp_was_on = false;
                }
                else
                {
                    s_vp_was_on = vp_on;
                }
            }

            static std::uint64_t s_locked_uid = 0;

            if (!enabled)
            {
                s_locked_uid = 0;
                Clear_Redirect();
                Globals::Aim_Target_UserID.store(0);
                Globals::Settings::Silent_Aim_Key_Active = false;
                return;
            }

            Update_Key_State();

            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            float cx = 0.f, cy = 0.f;
            Get_Aim_Cursor(cx, cy);

            
            float origin_x = 0.f, origin_y = 0.f;
            const std::string roblox_title = XS("Roblox");
            const HWND roblox_wnd = FindWindowA(nullptr, roblox_title.c_str());
            if (roblox_wnd)
            {
                POINT origin{ 0, 0 };
                if (ClientToScreen(roblox_wnd, &origin))
                {
                    origin_x = static_cast<float>(origin.x);
                    origin_y = static_cast<float>(origin.y);
                }
            }

            const float fov = Globals::Settings::Silent_Aim_Fov;
            const float fov_sq = fov * fov;
            const int part_mode = Globals::Settings::Silent_Aim_Part;
            
            const bool target_mode = Globals::Settings::Silent_Aim_Mode == 1;
            const bool use_spread = false; // laser path — hitchance handled at commit
            (void)use_spread;

            
            static auto s_last_select = std::chrono::steady_clock::now() - std::chrono::seconds(1);
            const auto now_select = std::chrono::steady_clock::now();
            const bool spraying_now = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            // Track every frame while shooting so aim never lags a pellet.
            const bool select_due = spraying_now ||
                (now_select - s_last_select) >= std::chrono::milliseconds(16);
            if (select_due)
                s_last_select = now_select;

            if (Globals::Settings::Silent_Aim_Fov_Vis && dims.x > 0.f && dims.y > 0.f && Is_Roblox_Focused())
            {
                if (ImDrawList* draw = ImGui::GetForegroundDrawList())
                    draw->AddCircle(ImVec2(cx, cy), fov, IM_COL32(255, 255, 255, 170), 72, 1.f);
            }

            
            const float screen_cx = cx, screen_cy = cy;
            cx -= origin_x;
            cy -= origin_y;

            if (!Globals::Settings::Silent_Aim_Key_Active)
            {
                Clear_Redirect();
                Globals::Aim_Target_UserID.store(0);
                return;
            }

            if (dims.x < 1.f || dims.y < 1.f)
            {
                SDK::Vector3 hold_aim{};
                SDK::Vector3 hold_vel{};
                std::uint64_t hold_uid = 0;
                if (Restore_Redirect(hold_aim, hold_vel, hold_uid))
                {
                    Commit_Aim(hold_aim, Globals::Camera.Get_CameraPos(), use_spread, hold_uid);
                    Globals::Aim_Target_UserID.store(hold_uid);
                    return;
                }

                Clear_Redirect();
                Globals::Aim_Target_UserID.store(0);
                return;
            }

            if (Graphic->Running)
            {
                SDK::Vector3 hold_aim{};
                SDK::Vector3 hold_vel{};
                std::uint64_t hold_uid = 0;
                if (Restore_Redirect(hold_aim, hold_vel, hold_uid))
                {
                    Commit_Aim(hold_aim, Globals::Camera.Get_CameraPos(), use_spread, hold_uid);
                    Globals::Aim_Target_UserID.store(hold_uid);
                }
                return;
            }

            const auto Snapshot = Globals::Player_Cache.get();
            if (!Snapshot || Globals::Camera.Address == 0)
            {
                SDK::Vector3 hold_aim{};
                SDK::Vector3 hold_vel{};
                std::uint64_t hold_uid = 0;
                if (Restore_Redirect(hold_aim, hold_vel, hold_uid))
                {
                    Commit_Aim(hold_aim, Globals::Camera.Get_CameraPos(), use_spread, hold_uid);
                    Globals::Aim_Target_UserID.store(hold_uid);
                    return;
                }

                Clear_Redirect();
                Globals::Aim_Target_UserID.store(0);
                return;
            }

            const SDK::Vector3 camera_pos = Globals::Camera.Get_CameraPos();
            if (!std::isfinite(camera_pos.x) || !std::isfinite(camera_pos.y) || !std::isfinite(camera_pos.z))
            {
                Clear_Redirect();
                Globals::Aim_Target_UserID.store(0);
                return;
            }

            auto Same_Team = [](const SDK::Player& Player) -> bool
            {
                if (!Globals::Settings::Team_Check)
                    return false;
                const std::uint64_t local_team = Globals::LocalPlayer.Team.Address;
                const std::uint64_t entity_team = Player.Team.Address;
                return local_team != 0 && entity_team != 0 && local_team == entity_team;
            };

            auto player_valid = [&](const SDK::Player& Player) -> bool
            {
                if (!Player.Character.Address)
                    return false;
                if (Globals::LocalPlayer.Character.Address &&
                    Player.Character.Address == Globals::LocalPlayer.Character.Address)
                    return false;
                if (Globals::Is_Whitelisted(Player))
                    return false;
                if (!Globals::Player_Targetable(Player))
                    return false;
                if (Same_Team(Player))
                    return false;
                return true;
            };

            
            auto Restore_Valid = [&](std::uint64_t uid, const SDK::Vector3& aim) -> bool
            {
                if (uid == 0 || !Snapshot)
                    return false;
                const bool spraying = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
                for (const auto& Player : *Snapshot)
                {
                    if (Player.UserID != uid)
                        continue;
                    if (!player_valid(Player))
                        return false;
                    // Don't drop a live spray just because map visibility flickered.
                    if (!spraying && Globals::Settings::Wall_Check &&
                        !MapParser::Is_Visible(camera_pos, aim))
                        return false;
                    return true;
                }
                return false;
            };

            if (target_mode)
            {
                static bool s_target_prev = false;
                const int tkey = Globals::Settings::Silent_Aim_Target_Key;
                const int kmode = Globals::Settings::Silent_Aim_Key_Mode;
                const bool tdown = tkey > 0 && (GetAsyncKeyState(tkey) & 0x8000) != 0;
                // Always with no bind: keep re-locking whoever is under the cursor.
                const bool do_pick = (kmode == 2 && tkey <= 0)
                    || (tdown && !s_target_prev);
                if (do_pick)
                {
                    Target under{};
                    for (const auto& Player : *Snapshot)
                    {
                        if (!player_valid(Player))
                            continue;
                        Evaluate_Player(Player, part_mode, cx, cy, fov_sq, camera_pos, under);
                    }

                    if (under.ok)
                    {
                        // Hold: lock under cursor on press. Toggle: flip lock. Always: set lock.
                        if (kmode == 1)
                            s_locked_uid = under.uid;
                        else if (kmode == 0 && s_locked_uid == under.uid)
                            s_locked_uid = 0;
                        else
                            s_locked_uid = under.uid;
                    }
                    else if (kmode != 0)
                    {
                        s_locked_uid = 0;
                    }
                }
                s_target_prev = tdown;

                if (s_locked_uid != 0)
                {
                    bool still_valid = false;
                    for (const auto& Player : *Snapshot)
                    {
                        if (Player.UserID != s_locked_uid)
                            continue;
                        still_valid = player_valid(Player);
                        break;
                    }
                    if (!still_valid)
                        s_locked_uid = 0;
                }

                if (s_locked_uid != 0)
                {
                    
                    
                    if (Globals::Has_Manual_Targets() && !Globals::Is_Manual_Target(s_locked_uid))
                    {
                        Clear_Redirect();
                        Globals::Aim_Target_UserID.store(0);
                        return;
                    }
                }

                if (s_locked_uid == 0)
                {
                    Clear_Redirect();
                    Globals::Aim_Target_UserID.store(0);
                    return;
                }
            }
            else
            {
                s_locked_uid = 0;
            }

            // Hold key mode: stop aiming when the bind is released.
            if (target_mode && Globals::Settings::Silent_Aim_Key_Mode == 1)
            {
                const int hold_key = Globals::Settings::Silent_Aim_Target_Key;
                const bool hold_down = hold_key > 0 && (GetAsyncKeyState(hold_key) & 0x8000) != 0;
                if (!hold_down)
                {
                    Clear_Redirect();
                    Globals::Aim_Target_UserID.store(0);
                    return;
                }
            }

            Target tgt{};

            if (select_due)
            {
            if (target_mode)
            {
                for (const auto& Player : *Snapshot)
                {
                    if (Player.UserID != s_locked_uid)
                        continue;
                    if (!player_valid(Player))
                        break;

                    
                    Evaluate_Player(Player, part_mode, cx, cy,
                        (std::numeric_limits<float>::max)(), camera_pos, tgt);
                    if (!tgt.ok)
                    {
                        tgt.uid = Player.UserID;
                        tgt.world = Part_Position(Player.Head);
                        if (tgt.world.x == 0.f && tgt.world.y == 0.f && tgt.world.z == 0.f)
                            tgt.world = Part_Position(Player.HumanoidRootPart);
                        tgt.dist = 0.f;
                        tgt.ok = tgt.world.x != 0.f || tgt.world.y != 0.f || tgt.world.z != 0.f;
                    }
                    break;
                }
            }
            else
            {
                
                
                Target manual{};
                const std::vector<std::uint64_t> manual_uids = Globals::Manual_Target_List();
                if (!manual_uids.empty())
                {
                    for (std::uint64_t manual_uid : manual_uids)
                    {
                        for (const auto& Player : *Snapshot)
                        {
                            if (Player.UserID != manual_uid)
                                continue;
                            if (!player_valid(Player))
                                break;
                            Evaluate_Player(Player, part_mode, cx, cy,
                                (std::numeric_limits<float>::max)(), camera_pos, manual);
                            break;
                        }
                    }
                }

                if (!manual_uids.empty())
                {
                    if (!manual.ok)
                    {
                        // No hard clear here: a bone missing for a frame
                        // (jump/animation) must NOT restore the viewport —
                        // that leaks natural pellets. Fall through to the
                        // restore grace below, which holds last aim while
                        // spraying and only clears when truly idle.
                    }
                    else
                    {
                        tgt = manual;
                    }
                }
                else
                {
                    for (const auto& Player : *Snapshot)
                    {
                        if (!player_valid(Player))
                            continue;
                        Evaluate_Player(Player, part_mode, cx, cy, fov_sq, camera_pos, tgt);
                    }
                }
            }
            } 

            
            // Wall check is acquisition-only. Never blank a locked silent target
            // mid-spray (that was dropping pellets every shot behind cover).
            if (tgt.ok && Globals::Settings::Wall_Check &&
                !MapParser::Is_Visible(camera_pos, tgt.world))
            {
                const bool spraying = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
                if (!spraying)
                {
                    Clear_Redirect();
                    Globals::Aim_Target_UserID.store(0);
                    return;
                }
            }

            
            if (select_due && !tgt.ok)
            {
                const bool spraying = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
                if (!spraying)
                {
                    SDK::Vector3 hold_aim{};
                    SDK::Vector3 hold_vel{};
                    std::uint64_t hold_uid = 0;
                    if (!Restore_Redirect(hold_aim, hold_vel, hold_uid) ||
                        !Restore_Valid(hold_uid, hold_aim))
                    {
                        Clear_Redirect();
                        Globals::Aim_Target_UserID.store(0);
                        return;
                    }
                    
                    tgt.uid = hold_uid;
                    tgt.world = hold_aim;
                    tgt.vel = hold_vel;
                    tgt.ok = true;
                }
                
            }

            SDK::Vector3 aim_world{};
            SDK::Vector3 aim_vel{};
            std::uint64_t aim_uid = 0;

            if (tgt.ok)
            {
                aim_world = tgt.world;
                aim_uid = tgt.uid;

                if (!std::isfinite(aim_world.x) || !std::isfinite(aim_world.y) || !std::isfinite(aim_world.z) ||
                    (aim_world.x == 0.f && aim_world.y == 0.f && aim_world.z == 0.f))
                {
                    Clear_Redirect();
                    Globals::Aim_Target_UserID.store(0);
                    return;
                }
                else
                {
                    for (const auto& Player : *Snapshot)
                    {
                        if (Player.UserID != tgt.uid)
                            continue;

                        aim_vel = Get_Linear_Velocity(Player.HumanoidRootPart);
                        break;
                    }

                    if (Globals::Settings::Silent_Aim_Prediction)
                    {
                        float mx = Globals::Settings::Silent_Aim_Prediction_X;
                        float my = Globals::Settings::Silent_Aim_Prediction_Y;
                        float mz = Globals::Settings::Silent_Aim_Prediction_Z;
                        if (!std::isfinite(mx) || mx < 0.001f) mx = 0.f;
                        if (mx > 3.f) mx = 3.f;
                        if (!std::isfinite(my) || my < 0.001f) my = 0.f;
                        if (my > 3.f) my = 3.f;
                        if (!std::isfinite(mz) || mz < 0.001f) mz = 0.f;
                        if (mz > 3.f) mz = 3.f;

                        if (mx > 0.f || my > 0.f || mz > 0.f)
                        {
                            float speed = Globals::Settings::Silent_Aim_Pred_Speed;
                            if (!(speed > 50.f))
                                speed = 1000.f;
                            float dx = aim_world.x - camera_pos.x;
                            float dy = aim_world.y - camera_pos.y;
                            float dz = aim_world.z - camera_pos.z;
                            float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
                            if (!(dist > 0.f))
                                dist = 0.f;
                            float t = dist / speed;
                            if (!(t >= 0.f)) t = 0.f;
                            if (t > 2.f) t = 2.f;
                            if (std::isfinite(t))
                            {
                                aim_world.x += aim_vel.x * t * mx;
                                aim_world.y += aim_vel.y * t * my;
                                aim_world.z += aim_vel.z * t * mz;
                            }
                        }
                    }
                    if (!std::isfinite(aim_world.x) || !std::isfinite(aim_world.y) || !std::isfinite(aim_world.z))
                    {
                        Clear_Redirect();
                        Globals::Aim_Target_UserID.store(0);
                        return;
                    }
                    else
                    {
                        Commit_Redirect(aim_world, aim_vel, aim_uid);
                    }
                }
            }
            else if (!Restore_Redirect(aim_world, aim_vel, aim_uid) ||
                !Restore_Valid(aim_uid, aim_world))
            {
                Clear_Redirect();
                Globals::Aim_Target_UserID.store(0);
                return;
            }

            if (!std::isfinite(aim_world.x) || !std::isfinite(aim_world.y) || !std::isfinite(aim_world.z))
            {
                Clear_Redirect();
                Globals::Aim_Target_UserID.store(0);
                return;
            }
            if (!std::isfinite(camera_pos.x) || !std::isfinite(camera_pos.y) || !std::isfinite(camera_pos.z))
            {
                Clear_Redirect();
                Globals::Aim_Target_UserID.store(0);
                return;
            }

            // Raycast with no-spread, or hitchance >= 99.5, keeps aim on center.
            const bool perfect =
                Globals::Settings::Silent_Aim_No_Spread ||
                Globals::Settings::Silent_Aim_Hitchance >= 99.5f;
            if (!perfect)
            {
                static thread_local std::mt19937 rng{ std::random_device{}() };
                std::uniform_real_distribution<float> roll(0.f, 100.f);
                if (roll(rng) > Globals::Settings::Silent_Aim_Hitchance)
                {
                    std::uniform_real_distribution<float> miss(-2.5f, 2.5f);
                    aim_world.x += miss(rng);
                    aim_world.y += miss(rng);
                    aim_world.z += miss(rng);
                }
            }

            Apply_Silent_Spread(aim_world, camera_pos);
            Commit_Aim(aim_world, camera_pos, false, aim_uid);
            Globals::Aim_Target_UserID.store(aim_uid);

            if (Globals::Settings::Silent_Aim_Tracer)
            {
                do
                {
                    if (!ImGui::GetCurrentContext())
                        break;
                    ImDrawList* draw = ImGui::GetBackgroundDrawList();
                    if (!draw)
                        break;
                    if (!std::isfinite(aim_world.x) || !std::isfinite(aim_world.y) || !std::isfinite(aim_world.z))
                        break;
                    if (!std::isfinite(cx) || !std::isfinite(cy))
                        break;
                    if (dims.x < 1.f || dims.y < 1.f)
                        break;

                    
                    const SDK::Vector2 end = Globals::VisualEngine.World_To_Screen_Unclamped(aim_world);
                    if (!std::isfinite(end.x) || !std::isfinite(end.y))
                        break;
                    if (!ValidScreen(end.x, end.y))
                        break;
                    if (end.x < -5000.f || end.x > dims.x + 5000.f || end.y < -5000.f || end.y > dims.y + 5000.f)
                        break;

                    
                    const ImVec2 b{ (std::clamp)(end.x + origin_x, 0.f, dims.x), (std::clamp)(end.y + origin_y, 0.f, dims.y) };

                    ImVec2 a{};
                    if (Globals::Settings::Silent_Aim_Tracer_Origin == 1)
                    {
                        POINT cursor{};
                        if (GetCursorPos(&cursor))
                            a = ImVec2(static_cast<float>(cursor.x), static_cast<float>(cursor.y));
                        else
                            a = ImVec2(screen_cx, screen_cy);
                    }
                    else
                    {
                        // Camera: bottom-center of the Roblox client.
                        a = ImVec2(origin_x + dims.x * 0.5f, origin_y + dims.y);
                    }
                    a.x = (std::clamp)(a.x, 0.f, dims.x + origin_x);
                    a.y = (std::clamp)(a.y, 0.f, dims.y + origin_y);

                    const float dx = b.x - a.x, dy = b.y - a.y;
                    if (dx * dx + dy * dy >= 1.f)
                    {
                        constexpr float tracerThickness = 1.f;
                        constexpr float outlineThickness = 2.5f;
                        const ImU32 tracerColor = IM_COL32(255, 80, 80, 220);

                        if (Globals::Settings::Silent_Aim_Tracer_Curvy)
                        {
                            const float midX = (a.x + b.x) * 0.5f;
                            const float midY = (a.y + b.y) * 0.5f;
                            const ImVec2 control(midX, midY + 250.0f);
                            constexpr int segments = 35;
                            for (int i = 0; i < segments; ++i)
                            {
                                const float t0 = i / static_cast<float>(segments);
                                const float t1 = (i + 1) / static_cast<float>(segments);
                                const float u0 = 1.f - t0, u1 = 1.f - t1;
                                const ImVec2 p0(
                                    u0 * u0 * a.x + 2.f * u0 * t0 * control.x + t0 * t0 * b.x,
                                    u0 * u0 * a.y + 2.f * u0 * t0 * control.y + t0 * t0 * b.y);
                                const ImVec2 p1(
                                    u1 * u1 * a.x + 2.f * u1 * t1 * control.x + t1 * t1 * b.x,
                                    u1 * u1 * a.y + 2.f * u1 * t1 * control.y + t1 * t1 * b.y);
                                draw->AddLine(p0, p1, IM_COL32(0, 0, 0, 255), outlineThickness);
                                draw->AddLine(p0, p1, tracerColor, tracerThickness);
                            }
                        }
                        else
                        {
                            draw->AddLine(a, b, IM_COL32(0, 0, 0, 255), outlineThickness);
                            draw->AddLine(a, b, tracerColor, tracerThickness);
                        }
                    }
                } while (false);
            }

            // Highlight is drawn in Begin_Esp_Draw, before player ESP, so it
            // sits on the body instead of covering names and boxes.
            if (false && Globals::Settings::Silent_Aim_Highlight && aim_uid != 0)
            {
                do
                {
                    if (!ImGui::GetCurrentContext())
                        break;
                    ImDrawList* draw = ImGui::GetBackgroundDrawList();
                    if (!draw)
                        break;

                    const auto snap = Globals::Player_Cache.get();
                    if (!snap)
                        break;

                    const SDK::Player* tgt = nullptr;
                    for (const auto& p : *snap)
                    {
                        if (p.UserID == aim_uid)
                        {
                            tgt = &p;
                            break;
                        }
                    }
                    if (!tgt)
                        break;

                    const float pulse = (std::sin(static_cast<float>(ImGui::GetTime()) * 7.5f) + 1.f) * 0.5f;
                    const int fill_a = 70 + static_cast<int>(pulse * 70.f);
                    const ImU32 col = IM_COL32(255, 255, 255, fill_a);

                    const SDK::Instance* parts[] = {
                        &tgt->Head, &tgt->UpperTorso, &tgt->LowerTorso, &tgt->Torso,
                        &tgt->LeftUpperArm, &tgt->LeftLowerArm, &tgt->LeftHand, &tgt->LeftArm,
                        &tgt->RightUpperArm, &tgt->RightLowerArm, &tgt->RightHand, &tgt->RightArm,
                        &tgt->LeftUpperLeg, &tgt->LeftLowerLeg, &tgt->LeftFoot, &tgt->LeftLeg,
                        &tgt->RightUpperLeg, &tgt->RightLowerLeg, &tgt->RightFoot, &tgt->RightLeg
                    };

                    static const SDK::Vector3 kCorners[8] = {
                        {-1,-1,-1}, {1,-1,-1}, {-1,1,-1}, {1,1,-1},
                        {-1,-1, 1}, {1,-1, 1}, {-1,1, 1}, {1,1, 1}
                    };

                    for (const SDK::Instance* inst : parts)
                    {
                        if (!inst || !inst->Address)
                            continue;
                        const SDK::Part body(inst->Address);
                        const SDK::Part prim = body.Get_Primitive();
                        if (!prim.Address)
                            continue;
                        const SDK::Vector3 pos = prim.Get_Position();
                        const SDK::Vector3 size = prim.Get_Size();
                        if (!std::isfinite(pos.x) || !std::isfinite(size.x))
                            continue;
                        if (size.x > 6.f || size.y > 6.f || size.z > 6.f)
                            continue;
                        if (size.x < 0.05f && size.y < 0.05f && size.z < 0.05f)
                            continue;
                        const SDK::Matrix3 rot = body.Get_Rotation();

                        ImVec2 pts[8];
                        int n = 0;
                        for (const SDK::Vector3& c : kCorners)
                        {
                            const SDK::Vector3 world = pos + rot * SDK::Vector3{
                                c.x * size.x * 0.5f,
                                c.y * size.y * 0.5f,
                                c.z * size.z * 0.5f
                            };
                            const SDK::Vector2 sp = Globals::VisualEngine.World_To_Screen_Unclamped(world);
                            if (!ValidScreen(sp.x, sp.y))
                                continue;
                            pts[n++] = ImVec2(sp.x, sp.y);
                        }
                        if (n < 3)
                            continue;

                        std::sort(pts, pts + n, [](const ImVec2& a, const ImVec2& b)
                        {
                            return a.x < b.x || (a.x == b.x && a.y < b.y);
                        });

                        ImVec2 hull[16];
                        int h = 0;
                        auto cross = [](const ImVec2& o, const ImVec2& a, const ImVec2& b)
                        {
                            return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
                        };
                        for (int i = 0; i < n; ++i)
                        {
                            while (h >= 2 && cross(hull[h - 2], hull[h - 1], pts[i]) <= 0.f)
                                --h;
                            hull[h++] = pts[i];
                        }
                        const int lower = h;
                        for (int i = n - 2; i >= 0; --i)
                        {
                            while (h > lower && cross(hull[h - 2], hull[h - 1], pts[i]) <= 0.f)
                                --h;
                            hull[h++] = pts[i];
                        }
                        if (h > 1)
                            --h;
                        if (h >= 3)
                            draw->AddConvexPolyFilled(hull, h, col);
                    }
                } while (false);
            }

            // Target HUD card: avatar + green health + blue armor.
            if (Globals::Settings::Silent_Aim_HUD && aim_uid != 0)
            {
                do
                {
                    if (!ImGui::GetCurrentContext())
                        break;
                    ImDrawList* draw = ImGui::GetBackgroundDrawList();
                    if (!draw)
                        break;

                    const auto snap = Globals::Player_Cache.get();
                    if (!snap)
                        break;

                    const SDK::Player* tgt = nullptr;
                    for (const auto& p : *snap)
                    {
                        if (p.UserID == aim_uid)
                        {
                            tgt = &p;
                            break;
                        }
                    }
                    if (!tgt)
                        break;

                    const std::string& name = tgt->Display_Name.empty() ? tgt->Name : tgt->Display_Name;
                    if (name.empty())
                        break;

                    float hp = tgt->Health;
                    float max_hp = tgt->MaxHealth;
                    if (tgt->Humanoid.Address)
                    {
                        SDK::Humanoid hum(tgt->Humanoid.Address);
                        const float h = hum.Get_Health();
                        const float m = hum.Get_MaxHealth();
                        if (std::isfinite(h) && h >= 0.f) hp = h;
                        if (std::isfinite(m) && m > 0.f) max_hp = m;
                    }
                    if (!std::isfinite(hp) || hp < 0.f) hp = 0.f;
                    if (!std::isfinite(max_hp) || max_hp <= 0.f) max_hp = 100.f;
                    if (hp > max_hp) max_hp = hp;
                    float armor = tgt->Armor;
                    float max_armor = tgt->MaxArmor;
                    // Live armor from common character values (Da Hood BodyEffects, etc.).
                    if (tgt->Character.Address)
                    {
                        auto read_num = [](const SDK::Instance& inst) -> float
                        {
                            if (!inst.Address || !Driver || !Driver->Get_Handle()) return -1.f;
                            const std::string cls = inst.Class();
                            // NumberValue / DoubleConstrainedValue store a double.
                            if (cls == XS("NumberValue").c_str() || cls == XS("DoubleConstrainedValue").c_str())
                            {
                                const double d = Driver->Read<double>(inst.Address + Offsets::Misc::Value);
                                if (std::isfinite(d) && d >= 0.0 && d <= 100000.0)
                                    return (float)d;
                            }
                            if (cls == XS("IntValue").c_str())
                            {
                                const int i = Driver->Read<int>(inst.Address + Offsets::Misc::Value);
                                if (i >= 0 && i <= 100000) return (float)i;
                            }
                            // Fallback: try double then int then float at Value.
                            const double d = Driver->Read<double>(inst.Address + Offsets::Misc::Value);
                            if (std::isfinite(d) && d >= 0.0 && d <= 100000.0)
                                return (float)d;
                            const int i = Driver->Read<int>(inst.Address + Offsets::Misc::Value);
                            if (i >= 0 && i <= 100000) return (float)i;
                            const float f = Driver->Read<float>(inst.Address + Offsets::Misc::Value);
                            if (std::isfinite(f) && f >= 0.f && f <= 100000.f) return f;
                            return -1.f;
                        };
                        SDK::Instance be = tgt->Character.Find_First_Child(XS("BodyEffects").c_str());
                        if (!be.Address) be = tgt->Character.Find_First_Child(XS("Body Effects").c_str());
                        if (be.Address)
                        {
                            SDK::Instance def = be.Find_First_Child(XS("Defense").c_str());
                            if (!def.Address) def = be.Find_First_Child(XS("Armor").c_str());
                            if (!def.Address) def = be.Find_First_Child(XS("Defence").c_str());
                            const float v = read_num(def);
                            if (v >= 0.f) { armor = v; if (max_armor < 100.f) max_armor = 100.f; }
                        }
                        if (armor <= 0.f)
                        {
                            SDK::Instance a1 = tgt->Character.Find_First_Child(XS("Armor").c_str());
                            if (!a1.Address) a1 = tgt->Character.Find_First_Child(XS("ArmorValue").c_str());
                            const float v = read_num(a1);
                            if (v >= 0.f) { armor = v; if (max_armor < 100.f) max_armor = 100.f; }
                        }
                    }
                    if (!std::isfinite(armor) || armor < 0.f) armor = 0.f;
                    if (!std::isfinite(max_armor) || max_armor <= 0.f)
                        max_armor = 100.f;
                    if (armor > max_armor) max_armor = armor;

                    // Always display as "X / 100".
                    float hp_show = (max_hp > 0.f) ? (hp / max_hp) * 100.f : 0.f;
                    float ar_show = (max_armor > 0.f) ? (armor / max_armor) * 100.f : 0.f;
                    if (hp_show < 0.f) hp_show = 0.f; else if (hp_show > 100.f) hp_show = 100.f;
                    if (ar_show < 0.f) ar_show = 0.f; else if (ar_show > 100.f) ar_show = 100.f;
                    const float hp_frac = hp_show / 100.f;
                    const float ar_frac = ar_show / 100.f;

                    const std::uint64_t av_uid =
                        (tgt->UserID && !(tgt->UserID & (1ULL << 63))) ? tgt->UserID : 0;
                    if (av_uid)
                    {
                        AvatarCache::Preload(&av_uid, 1, false);
                        AvatarCache::Tick(&av_uid, 1);
                    }
                    ID3D11ShaderResourceView* avatar = av_uid ? AvatarCache::Get(av_uid) : nullptr;

                    ImFont* font = ImGui::GetFont();
                    const float name_sz = 15.f;
                    const float sub_sz = 12.f;
                    const ImVec2 name_ts = font->CalcTextSizeA(name_sz, FLT_MAX, 0.f, name.c_str());

                    char hp_buf[48];
                    char ar_buf[48];
                    std::snprintf(hp_buf, sizeof(hp_buf), XS("%.0f / 100 HP").c_str(), hp_show);
                    std::snprintf(ar_buf, sizeof(ar_buf), XS("%.0f / 100 AR").c_str(), ar_show);
                    const ImVec2 hp_ts = font->CalcTextSizeA(sub_sz, FLT_MAX, 0.f, hp_buf);
                    const ImVec2 ar_ts = font->CalcTextSizeA(sub_sz, FLT_MAX, 0.f, ar_buf);

                    constexpr float kAvatar = 36.f;
                    constexpr float kPad = 12.f;
                    constexpr float kBarH = 4.f;
                    constexpr float kMinCardW = 340.f; // longer card (a bit past the reference)
                    float text_w = name_ts.x;
                    if (hp_ts.x > text_w) text_w = hp_ts.x;
                    if (ar_ts.x > text_w) text_w = ar_ts.x;
                    const float text_h = name_ts.y + 1.f + hp_ts.y + 1.f + ar_ts.y;
                    const float body_h = (std::max)(kAvatar, text_h);
                    float card_w = kPad + kAvatar + 12.f + text_w + kPad;
                    if (card_w < kMinCardW) card_w = kMinCardW;
                    const float card_h = kPad + body_h + 8.f + kBarH + 3.f + kBarH + kPad;

                    // Bottom-center, above hotbar (white-line spot).
                    const ImVec2 disp = ImGui::GetIO().DisplaySize;
                    const float x0 = (disp.x - card_w) * 0.5f;
                    const float y0 = disp.y * 0.78f - card_h * 0.5f;
                    const ImVec2 a(x0, y0);
                    const ImVec2 b(x0 + card_w, y0 + card_h);

                    draw->AddRectFilled(a, b, IM_COL32(10, 11, 14, 210), 8.f);
                    draw->AddRect(a, b, IM_COL32(255, 255, 255, 28), 8.f, 0, 1.f);

                    const float av_x = a.x + kPad;
                    const float av_y = a.y + kPad + (body_h - kAvatar) * 0.5f;
                    const ImVec2 av0(av_x, av_y);
                    const ImVec2 av1(av_x + kAvatar, av_y + kAvatar);
                    if (avatar)
                        draw->AddImageRounded((ImTextureID)avatar, av0, av1, ImVec2(0, 0), ImVec2(1, 1),
                            IM_COL32_WHITE, 18.f);
                    else
                        draw->AddCircleFilled(ImVec2((av0.x + av1.x) * 0.5f, (av0.y + av1.y) * 0.5f),
                            kAvatar * 0.5f, IM_COL32(40, 42, 48, 255), 24);

                    const float tx = av1.x + 12.f;
                    float ty = a.y + kPad - 1.f;
                    draw->AddText(font, name_sz, ImVec2(tx, ty), IM_COL32(245, 245, 248, 255), name.c_str());
                    ty += name_ts.y + 1.f;
                    draw->AddText(font, sub_sz, ImVec2(tx, ty), IM_COL32(70, 210, 105, 255), hp_buf);
                    ty += hp_ts.y + 1.f;
                    draw->AddText(font, sub_sz, ImVec2(tx, ty), IM_COL32(90, 170, 255, 255), ar_buf);

                    const float bar_x0 = tx;
                    const float bar_x1 = b.x - kPad;
                    const float bar_w = (std::max)(8.f, bar_x1 - bar_x0);
                    float bar_y = b.y - kPad - kBarH - 3.f - kBarH;

                    // Health (green)
                    draw->AddRectFilled(ImVec2(bar_x0, bar_y), ImVec2(bar_x1, bar_y + kBarH),
                        IM_COL32(30, 34, 40, 220), 2.f);
                    if (hp_frac > 0.01f)
                        draw->AddRectFilled(ImVec2(bar_x0, bar_y),
                            ImVec2(bar_x0 + bar_w * hp_frac, bar_y + kBarH),
                            IM_COL32(70, 210, 105, 255), 2.f);

                    bar_y += kBarH + 3.f;
                    // Armor (blue)
                    draw->AddRectFilled(ImVec2(bar_x0, bar_y), ImVec2(bar_x1, bar_y + kBarH),
                        IM_COL32(30, 34, 40, 220), 2.f);
                    if (ar_frac > 0.01f)
                        draw->AddRectFilled(ImVec2(bar_x0, bar_y),
                            ImVec2(bar_x0 + bar_w * ar_frac, bar_y + kBarH),
                            IM_COL32(90, 170, 255, 255), 2.f);
                } while (false);
            }
        }
    }

        void Do_Pump_Spread()
        {
            // No Spread is always on (UI option removed).
            Globals::Settings::Silent_Aim_No_Spread = true;
            const bool attached = Driver && Driver->Get_Process() != 0 && Driver->Get_Handle();
            const bool want = attached
                && Globals::Settings::Silent_Aim
                && Globals::Settings::Silent_Aim_Method != 0;
            if (!want)
                SpreadModsGc::RestoreAll();
            SpreadModsGc::Tick();
        }

    void RunService()
    {
        Run_Service_Impl();
        PumpSpread();
        Viewport_Ensure_Real();
        if (Globals::Settings::Silent_Aim_Method != 0)
            Force_Restore_Viewport();
    }

    bool Viewport_Method()
    {
        const bool vp = Globals::Settings::Silent_Aim_Method == 0;
        return vp;
    }

    void Force_Restore_Viewport()
    {
        if (Globals::Settings::Silent_Aim_Method != 0)
        {
            s_vp_has_aim.store(false);
            Viewport_Restore_Viewport();
        }
        else
        {
            Viewport_Ensure_Real();
        }
    }

    void Draw_Locked_Highlight()
    {
        const std::uint64_t aim_uid = Globals::Aim_Target_UserID.load();
        if (!Globals::Settings::Silent_Aim_Highlight || aim_uid == 0)
            return;
        if (!ImGui::GetCurrentContext())
            return;
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        if (!draw)
            return;
        const auto snap = Globals::Player_Cache.get();
        if (!snap)
            return;
        const SDK::Player* tgt = nullptr;
        for (const auto& p : *snap)
        {
            if (p.UserID == aim_uid)
            {
                tgt = &p;
                break;
            }
        }
        if (!tgt)
            return;

        const float pulse = (std::sin(static_cast<float>(ImGui::GetTime()) * 7.5f) + 1.f) * 0.5f;
        const int fill_a = 70 + static_cast<int>(pulse * 70.f);
        const ImU32 col = IM_COL32(255, 255, 255, fill_a);
        const SDK::Instance* parts[] = {
            &tgt->Head, &tgt->UpperTorso, &tgt->LowerTorso, &tgt->Torso,
            &tgt->LeftUpperArm, &tgt->LeftLowerArm, &tgt->LeftHand, &tgt->LeftArm,
            &tgt->RightUpperArm, &tgt->RightLowerArm, &tgt->RightHand, &tgt->RightArm,
            &tgt->LeftUpperLeg, &tgt->LeftLowerLeg, &tgt->LeftFoot, &tgt->LeftLeg,
            &tgt->RightUpperLeg, &tgt->RightLowerLeg, &tgt->RightFoot, &tgt->RightLeg
        };
        static const SDK::Vector3 kCorners[8] = {
            {-1,-1,-1}, {1,-1,-1}, {-1,1,-1}, {1,1,-1},
            {-1,-1, 1}, {1,-1, 1}, {-1,1, 1}, {1,1, 1}
        };
        for (const SDK::Instance* inst : parts)
        {
            if (!inst || !inst->Address)
                continue;
            const SDK::Part body(inst->Address);
            const SDK::Part prim = body.Get_Primitive();
            if (!prim.Address)
                continue;
            const SDK::Vector3 pos = prim.Get_Position();
            const SDK::Vector3 size = prim.Get_Size();
            if (!std::isfinite(pos.x) || !std::isfinite(size.x))
                continue;
            if (size.x > 6.f || size.y > 6.f || size.z > 6.f)
                continue;
            if (size.x < 0.05f && size.y < 0.05f && size.z < 0.05f)
                continue;
            const SDK::Matrix3 rot = body.Get_Rotation();
            ImVec2 pts[8];
            int n = 0;
            for (const SDK::Vector3& c : kCorners)
            {
                const SDK::Vector3 world = pos + rot * SDK::Vector3{
                    c.x * size.x * 0.5f, c.y * size.y * 0.5f, c.z * size.z * 0.5f };
                const SDK::Vector2 sp = Globals::VisualEngine.World_To_Screen_Unclamped(world);
                if (!ValidScreen(sp.x, sp.y))
                    continue;
                pts[n++] = ImVec2(sp.x, sp.y);
            }
            if (n < 3)
                continue;
            std::sort(pts, pts + n, [](const ImVec2& a, const ImVec2& b) {
                return a.x < b.x || (a.x == b.x && a.y < b.y);
            });
            ImVec2 hull[16];
            int h = 0;
            auto cross = [](const ImVec2& o, const ImVec2& a, const ImVec2& b) {
                return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
            };
            for (int i = 0; i < n; ++i)
            {
                while (h >= 2 && cross(hull[h - 2], hull[h - 1], pts[i]) <= 0.f)
                    --h;
                hull[h++] = pts[i];
            }
            const int lower = h;
            for (int i = n - 2; i >= 0; --i)
            {
                while (h > lower && cross(hull[h - 2], hull[h - 1], pts[i]) <= 0.f)
                    --h;
                hull[h++] = pts[i];
            }
            if (h > 1)
                --h;
            if (h >= 3)
                draw->AddConvexPolyFilled(hull, h, col);
        }
    }

    void Begin_Esp_Draw()
    {
        Draw_Locked_Highlight();
        s_esp_hold.store(true, std::memory_order_release);
        // Never tear down an armed spoof for ESP — that race is what lets shots
        // fly in the real look direction. ESP may jitter slightly while locked on.
        if (Viewport_Should_Hold_Spoof())
        {
            return;
        }

        const std::uint64_t cam = Globals::Camera.Address;
        if (cam && Driver && Driver->Get_Handle())
        {
            std::lock_guard<std::mutex> lock(s_vp_mtx);
            if (s_vp_live_spoof || s_vp_have_saved)
                Viewport_Write_Real_Unlocked(cam);
        }
    }

    void End_Esp_Draw()
    {
        s_esp_hold.store(false, std::memory_order_release);
        if (Viewport_Should_Hold_Spoof())
            Viewport_Write_Now();
        else
            Viewport_Ensure_Real();
    }

    void PumpSpread()
    {
        Do_Pump_Spread();
    }

}

#pragma optimize("", on)

namespace assisted {
    namespace roblox {

        void hook_silentaim()
        {
            // Only arm Raycast when silent is on, method is Raycast, and game world is up.
            // Installing into a half-attached process was a common instant-crash path.
            const bool want =
                Globals::Settings::Silent_Aim
                && !SilentAim::Viewport_Method()
                && Globals::Workspace.Address != 0
                && Globals::Camera.Address != 0
                && Driver && Driver->Get_Handle();
            RaycastSilent::Ensure(want);
        }

    }
}
