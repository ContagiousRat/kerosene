#include "Aimbot.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Graphics/Graphics.h"
#include "Core/Features/Cheats/WallCheck/MapParser.h"
#include "Core/WebAuth/skStr.h"
#include "ImGui/imgui.h"
#include <Windows.h>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <chrono>
#include <limits>
#include <random>
#include <thread>

#pragma optimize("", off)

namespace Aimbot {

    void Hold_Camera_Type();
    void Release_Camera_Type();

    namespace {

        constexpr float kPi = 3.14159265358979323846f;

        SDK::Vector3 Part_Position(const SDK::Instance& Part)
        {
            if (!Part.Address)
                return SDK::Vector3{};
            const SDK::Part P(Part.Address);
            if (!P.Address)
                return SDK::Vector3{};
            return P.Get_Primitive().Get_Position();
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
                        const float vsq = v.x * v.x + v.y * v.y + v.z * v.z;
                        if (!(vsq > 10000.f * 10000.f))
                            out = v;
                    }
                }
            }
            return out;
        }

        SDK::Vector3 Safe_Normalize(const SDK::Vector3& v)
        {
            const float len = v.magnitude();
            if (len < 1e-4f)
                return SDK::Vector3{ 0.f, 0.f, 0.f };
            return { v.x / len, v.y / len, v.z / len };
        }

        bool Valid_Screen(float x, float y)
        {
            return std::isfinite(x) && std::isfinite(y) && x > -0.5f && y > -0.5f;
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

        HWND Get_Roblox_HWND()
        {
            const std::string roblox_title = XS("Roblox");
            HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
            if (!roblox)
                roblox = FindWindowA(XS("WINDOWSCLIENT").c_str(), nullptr);
            if (!roblox && Graphic && Graphic->Detail)
                roblox = Graphic->Detail->Window;
            return roblox;
        }

        SDK::Vector3 Camera_Forward(const SDK::Matrix3& m)
        {
            return { -m.data[2], -m.data[5], -m.data[8] };
        }

        SDK::Vector3 Camera_Right(const SDK::Matrix3& m)
        {
            return { -m.data[0], -m.data[3], -m.data[6] };
        }

        SDK::Vector3 Camera_Up(const SDK::Matrix3& m)
        {
            return { m.data[1], m.data[4], m.data[7] };
        }

        SDK::Matrix3 Matrix_From_Axes(const SDK::Vector3& right, const SDK::Vector3& up, const SDK::Vector3& forward)
        {
            SDK::Matrix3 out{};
            out.data[0] = -right.x; out.data[1] = up.x; out.data[2] = -forward.x;
            out.data[3] = -right.y; out.data[4] = up.y; out.data[5] = -forward.y;
            out.data[6] = -right.z; out.data[7] = up.z; out.data[8] = -forward.z;
            return out;
        }

        SDK::Matrix3 Look_At(const SDK::Vector3& from, const SDK::Vector3& to)
        {
            SDK::Vector3 forward = to - from;
            forward = Safe_Normalize(forward);
            if (forward.x == 0.f && forward.y == 0.f && forward.z == 0.f)
                forward = SDK::Vector3{ 0.f, 0.f, -1.f };

            SDK::Vector3 world_up{ 0.f, 1.f, 0.f };
            SDK::Vector3 right = world_up.cross(forward);
            if (right.magnitude() < 0.0001f)
            {
                world_up = SDK::Vector3{ 0.f, 0.f, 1.f };
                right = world_up.cross(forward);
            }
            right = Safe_Normalize(right);
            if (right.x == 0.f && right.y == 0.f && right.z == 0.f)
                right = SDK::Vector3{ 1.f, 0.f, 0.f };

            SDK::Vector3 up = forward.cross(right);

            return Matrix_From_Axes(right, up, forward);
        }

        SDK::Matrix3 Lerp_Rotation(const SDK::Matrix3& from, const SDK::Matrix3& to, float t)
        {
            SDK::Vector3 from_fw = Camera_Forward(from), to_fw = Camera_Forward(to);
            SDK::Vector3 from_rt = Camera_Right(from), to_rt = Camera_Right(to);
            SDK::Vector3 from_up = Camera_Up(from), to_up = Camera_Up(to);

            SDK::Vector3 lerped_fw = Safe_Normalize(from_fw + (to_fw - from_fw) * t);
            SDK::Vector3 lerped_rt = Safe_Normalize(from_rt + (to_rt - from_rt) * t);
            if (lerped_fw.x == 0.f && lerped_fw.y == 0.f && lerped_fw.z == 0.f)
                lerped_fw = to_fw;
            if (lerped_rt.x == 0.f && lerped_rt.y == 0.f && lerped_rt.z == 0.f)
                lerped_rt = to_rt;

            SDK::Vector3 lerped_up = lerped_fw.cross(lerped_rt);
            lerped_up = Safe_Normalize(lerped_up);
            lerped_rt = lerped_up.cross(lerped_fw);
            lerped_rt = Safe_Normalize(lerped_rt);

            return Matrix_From_Axes(lerped_rt, lerped_up, lerped_fw);
        }

        // Owned look angles — Documents lerped Get_CameraRot every tick = intermittent jerk.
        struct CamAimState
        {
            bool have = false;
            float yaw = 0.f;
            float pitch = 0.f;
            SDK::Vector3 filt_pos{};
            bool have_pos = false;
            std::uint64_t air_uid = 0;
            bool in_air = false;
        };
        CamAimState& Cam_State() { static CamAimState s; return s; }
        void Reset_Cam_State() { Cam_State() = CamAimState{}; }

        // Scriptable + clear Subject stops CameraModule reclaim, but freeze Position
        // or the camera detaches and spins (see 15.25 clip).
        struct CamHold
        {
            bool held = false;
            int saved_type = 5;
            std::uintptr_t saved_subject = 0;
            SDK::Vector3 frozen_pos{};
        };
        CamHold& Camera_Hold() { static CamHold h; return h; }

        float WrapAngle(float a)
        {
            constexpr float kTwoPi = kPi * 2.f;
            while (a > kPi) a -= kTwoPi;
            while (a < -kPi) a += kTwoPi;
            return a;
        }

        void Angles_From_Dir(const SDK::Vector3& dir, float& yaw, float& pitch)
        {
            const SDK::Vector3 n = Safe_Normalize(dir);
            yaw = std::atan2(-n.x, -n.z);
            pitch = std::asin(std::clamp(n.y, -1.f, 1.f));
        }

        SDK::Matrix3 Matrix_From_Angles(const SDK::Vector3& at, float yaw, float pitch)
        {
            const float cp = std::cosf(pitch);
            const SDK::Vector3 fw{ -cp * std::sinf(yaw), std::sinf(pitch), -cp * std::cosf(yaw) };
            return Look_At(at, at + fw);
        }

        SDK::Vector3 Get_Player_Velocity(const SDK::Player& P)
        {
            SDK::Vector3 v = Get_Linear_Velocity(P.HumanoidRootPart);
            if (v.x != 0.f || v.y != 0.f || v.z != 0.f)
                return v;
            v = Get_Linear_Velocity(P.Head);
            return v;
        }

        int Resolve_Aim_Part(const SDK::Player& P)
        {
            auto& st = Cam_State();
            const SDK::Vector3 v = Get_Player_Velocity(P);
            const float vy = std::fabs(v.y);
            if (st.air_uid != P.UserID)
            {
                st.air_uid = P.UserID;
                st.in_air = vy > 4.f;
            }
            else if (st.in_air ? (vy < 1.f) : (vy > 4.f))
                st.in_air = !st.in_air;
            return st.in_air ? Globals::Settings::Aimbot_Air_Part : Globals::Settings::Aimbot_Part;
        }

        SDK::Vector3 Filter_Bone(SDK::Vector3 sample, float dt)
        {
            auto& st = Cam_State();
            if (!st.have_pos)
            {
                st.filt_pos = sample;
                st.have_pos = true;
                return sample;
            }
            const float jdx = sample.x - st.filt_pos.x;
            const float jdy = sample.y - st.filt_pos.y;
            const float jdz = sample.z - st.filt_pos.z;
            const float j2 = jdx * jdx + jdy * jdy + jdz * jdz;
            if (j2 > 36.f)
                st.filt_pos = sample;
            else
            {
                float a = 1.f - std::exp(-dt / 0.020f);
                if (j2 < 0.01f) a *= 0.4f;
                a = std::clamp(a, 0.04f, 0.50f);
                st.filt_pos.x += jdx * a;
                st.filt_pos.y += jdy * a;
                st.filt_pos.z += jdz * a;
            }
            return st.filt_pos;
        }

        SDK::Vector3 Get_Player_Position(const SDK::Player& P)
        {
            SDK::Vector3 pos = Part_Position(P.HumanoidRootPart);
            if (pos.x == 0.f && pos.y == 0.f && pos.z == 0.f)
                pos = Part_Position(P.Head);
            return pos;
        }

        float Get_Workspace_Gravity()
        {
            if (!Globals::Datamodel.Address)
                return 196.2f;
            const std::uintptr_t workspace =
                Driver->Read<std::uintptr_t>(Globals::Datamodel.Address + Offsets::DataModel::Workspace);
            if (!workspace)
                return 196.2f;
            const std::uintptr_t container =
                Driver->Read<std::uintptr_t>(workspace + Offsets::Workspace::World);
            if (!container)
                return 196.2f;
            const float gravity = Driver->Read<float>(container + Offsets::World::Gravity);
            if (gravity <= 0.f || !std::isfinite(gravity))
                return 196.2f;
            return gravity;
        }

        SDK::Vector3 Apply_Prediction(const SDK::Player& P, SDK::Vector3 position, const SDK::Vector3& from_pos)
        {
            const SDK::Vector3 velocity = Get_Player_Velocity(P);

            float mx = Globals::Settings::Aimbot_Pred_X;
            float my = Globals::Settings::Aimbot_Pred_Y;
            float mz = Globals::Settings::Aimbot_Pred_Z;
            if (!std::isfinite(mx) || mx < 0.f) mx = 0.f;
            if (mx > 3.f) mx = 3.f;
            if (!std::isfinite(my) || my < 0.f) my = 0.f;
            if (my > 3.f) my = 3.f;
            if (!std::isfinite(mz) || mz < 0.f) mz = 0.f;
            if (mz > 3.f) mz = 3.f;

            // Distance-based lead time (same idea as silent aim: vel * t * multiplier).
            const float dx = position.x - from_pos.x;
            const float dy = position.y - from_pos.y;
            const float dz = position.z - from_pos.z;
            float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (!std::isfinite(dist) || dist < 0.f)
                dist = 0.f;

            constexpr float kLeadSpeed = 160.f;
            float t = (kLeadSpeed > 1.f) ? (dist / kLeadSpeed) : 0.f;
            if (!std::isfinite(t) || t < 0.f) t = 0.f;
            if (t > 1.5f) t = 1.5f;

            SDK::Vector3 offset{};
            offset.x = velocity.x * t * mx;
            offset.y = velocity.y * t * my;
            offset.z = velocity.z * t * mz;

            if (velocity.y > 1.0f && Globals::Settings::Aimbot_Jump_Prediction)
            {
                float jt = Globals::Settings::Aimbot_Jump_Prediction_Value * 0.01f;
                if (!std::isfinite(jt) || jt < 0.f) jt = 0.f;
                if (jt > 1.5f) jt = 1.5f;
                const float gravity = Get_Workspace_Gravity();
                offset.y = (velocity.y * jt) - (0.5f * gravity * jt * jt);
            }
            else if (velocity.y < -1.0f && Globals::Settings::Aimbot_Fall_Prediction)
            {
                float ft = Globals::Settings::Aimbot_Fall_Prediction_Value * 0.01f;
                if (!std::isfinite(ft) || ft < 0.f) ft = 0.f;
                if (ft > 1.5f) ft = 1.5f;
                const float gravity = Get_Workspace_Gravity();
                offset.y = (velocity.y * ft) - (0.5f * gravity * ft * ft);
            }

            SDK::Vector3 out = position + offset;
            if (!std::isfinite(out.x) || !std::isfinite(out.y) || !std::isfinite(out.z))
                return position;
            return out;
        }

        namespace easing {
            float linear(float t) { return t; }
            float ease_in_quad(float t) { return t * t; }
            float ease_out_quad(float t) { return t * (2 - t); }
            float ease_in_out_quad(float t) { return t < 0.5 ? 2 * t * t : -1 + (4 - 2 * t) * t; }
            float ease_in_cubic(float t) { return t * t * t; }
            float ease_out_cubic(float t) { return (--t) * t * t + 1; }
            float ease_in_out_cubic(float t) { return t < 0.5 ? 4 * t * t * t : (t - 1) * (2 * t - 2) * (2 * t - 2) + 1; }
            float ease_in_sine(float t) { return 1 - cos((t * kPi) / 2); }
            float ease_out_sine(float t) { return sin((t * kPi) / 2); }
            float ease_in_out_sine(float t) { return -(cos(kPi * t) - 1) / 2; }

            float style(int idx, float t)
            {
                switch (idx)
                {
                case 1: return linear(t);
                case 2: return ease_in_quad(t);
                case 3: return ease_out_quad(t);
                case 4: return ease_in_out_quad(t);
                case 5: return ease_in_cubic(t);
                case 6: return ease_out_cubic(t);
                case 7: return ease_in_out_cubic(t);
                case 8: return ease_in_sine(t);
                case 9: return ease_out_sine(t);
                case 10: return ease_in_out_sine(t);
                default: return t;
                }
            }
        }

        float Get_Distance_From_Center(const SDK::Vector2& point, const SDK::Vector2& position)
        {
            const float dx = position.x - point.x;
            const float dy = position.y - point.y;
            return std::sqrt(dx * dx + dy * dy);
        }

        struct Part_List
        {
            const char* names[8]{};
            int count = 0;
        };

        Part_List Get_Part_List(const char* type)
        {
            Part_List list;
            std::string t = type;
            if (t == XS("Head").c_str())
            {
                list.names[list.count++] = XS("Head").c_str();
            }
            else if (t == XS("Torso").c_str() || t == XS("UpperTorso").c_str() || t == XS("LowerTorso").c_str())
            {
                list.names[list.count++] = XS("Torso").c_str();
                list.names[list.count++] = XS("UpperTorso").c_str();
                list.names[list.count++] = XS("LowerTorso").c_str();
            }
            else if (t == XS("HumanoidRootPart").c_str())
            {
                list.names[list.count++] = XS("HumanoidRootPart").c_str();
            }
            else if (t == XS("LeftArm").c_str() || t == XS("LeftUpperArm").c_str() || t == XS("LeftLowerArm").c_str() || t == XS("LeftHand").c_str() || t == XS("Left Arm").c_str())
            {
                list.names[list.count++] = XS("LeftArm").c_str();
                list.names[list.count++] = XS("LeftUpperArm").c_str();
                list.names[list.count++] = XS("LeftLowerArm").c_str();
                list.names[list.count++] = XS("LeftHand").c_str();
                list.names[list.count++] = XS("Left Arm").c_str();
            }
            else if (t == XS("RightArm").c_str() || t == XS("RightUpperArm").c_str() || t == XS("RightLowerArm").c_str() || t == XS("RightHand").c_str() || t == XS("Right Arm").c_str())
            {
                list.names[list.count++] = XS("RightArm").c_str();
                list.names[list.count++] = XS("RightUpperArm").c_str();
                list.names[list.count++] = XS("RightLowerArm").c_str();
                list.names[list.count++] = XS("RightHand").c_str();
                list.names[list.count++] = XS("Right Arm").c_str();
            }
            else if (t == XS("LeftLeg").c_str() || t == XS("LeftUpperLeg").c_str() || t == XS("LeftLowerLeg").c_str() || t == XS("LeftFoot").c_str() || t == XS("Left Leg").c_str())
            {
                list.names[list.count++] = XS("LeftLeg").c_str();
                list.names[list.count++] = XS("LeftUpperLeg").c_str();
                list.names[list.count++] = XS("LeftLowerLeg").c_str();
                list.names[list.count++] = XS("LeftFoot").c_str();
                list.names[list.count++] = XS("Left Leg").c_str();
            }
            else if (t == XS("RightLeg").c_str() || t == XS("RightUpperLeg").c_str() || t == XS("RightLowerLeg").c_str() || t == XS("RightFoot").c_str() || t == XS("Right Leg").c_str())
            {
                list.names[list.count++] = XS("RightLeg").c_str();
                list.names[list.count++] = XS("RightUpperLeg").c_str();
                list.names[list.count++] = XS("RightLowerLeg").c_str();
                list.names[list.count++] = XS("RightFoot").c_str();
                list.names[list.count++] = XS("Right Leg").c_str();
            }
            return list;
        }

        const SDK::Instance* Find_Part_By_Name(const SDK::Player& P, const char* name)
        {
            if (!name || !name[0])
                return nullptr;

            const std::string n(name);
            if (n == XS("Head").c_str()) return &P.Head;
            if (n == XS("Torso").c_str()) return &P.Torso;
            if (n == XS("UpperTorso").c_str()) return &P.UpperTorso;
            if (n == XS("LowerTorso").c_str()) return &P.LowerTorso;
            if (n == XS("HumanoidRootPart").c_str()) return &P.HumanoidRootPart;
            if (n == XS("LeftArm").c_str() || n == XS("Left Arm").c_str()) return &P.LeftArm;
            if (n == XS("RightArm").c_str() || n == XS("Right Arm").c_str()) return &P.RightArm;
            if (n == XS("LeftLeg").c_str() || n == XS("Left Leg").c_str()) return &P.LeftLeg;
            if (n == XS("RightLeg").c_str() || n == XS("Right Leg").c_str()) return &P.RightLeg;
            if (n == XS("LeftUpperArm").c_str()) return &P.LeftUpperArm;
            if (n == XS("LeftLowerArm").c_str()) return &P.LeftLowerArm;
            if (n == XS("LeftHand").c_str()) return &P.LeftHand;
            if (n == XS("RightUpperArm").c_str()) return &P.RightUpperArm;
            if (n == XS("RightLowerArm").c_str()) return &P.RightLowerArm;
            if (n == XS("RightHand").c_str()) return &P.RightHand;
            if (n == XS("LeftUpperLeg").c_str()) return &P.LeftUpperLeg;
            if (n == XS("LeftLowerLeg").c_str()) return &P.LeftLowerLeg;
            if (n == XS("LeftFoot").c_str()) return &P.LeftFoot;
            if (n == XS("RightUpperLeg").c_str()) return &P.RightUpperLeg;
            if (n == XS("RightLowerLeg").c_str()) return &P.RightLowerLeg;
            if (n == XS("RightFoot").c_str()) return &P.RightFoot;
            return nullptr;
        }

        bool Get_Part_Position(const SDK::Player& P, const char* name, SDK::Vector3& out)
        {
            const SDK::Instance* part = Find_Part_By_Name(P, name);
            if (!part || !part->Address)
                return false;
            out = Part_Position(*part);
            return out.x != 0.f || out.y != 0.f || out.z != 0.f;
        }

        void Bias_Head(const SDK::Player& P, SDK::Vector3& pos)
        {
            SDK::Vector3 neck{};
            if (!Get_Part_Position(P, XS("UpperTorso").c_str(), neck))
                Get_Part_Position(P, XS("Torso").c_str(), neck);
            if (neck.x == 0.f && neck.y == 0.f && neck.z == 0.f) return;
            pos.x = pos.x * 0.88f + neck.x * 0.12f;
            pos.y = pos.y * 0.88f + neck.y * 0.12f;
            pos.z = pos.z * 0.88f + neck.z * 0.12f;
        }

        bool World_To_Screen(const SDK::Vector3& world, SDK::Vector2& out)
        {
            const SDK::Vector2 sp = Globals::VisualEngine.World_To_Screen_Unclamped(world);
            if (!Valid_Screen(sp.x, sp.y))
                return false;
            out = sp;
            return true;
        }

        bool Closest_Bone_On_Screen(const SDK::Player& P, const SDK::Vector3& cam, SDK::Vector3& out)
        {
            static std::string bn_s[] = {
                XS("Head"), XS("UpperTorso"), XS("Torso"), XS("HumanoidRootPart"),
                XS("LeftUpperArm"), XS("RightUpperArm"), XS("LeftUpperLeg"), XS("RightUpperLeg")
            };
            static const char* bn[] = {
                bn_s[0].c_str(), bn_s[1].c_str(), bn_s[2].c_str(), bn_s[3].c_str(),
                bn_s[4].c_str(), bn_s[5].c_str(), bn_s[6].c_str(), bn_s[7].c_str()
            };
            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            const SDK::Vector2 ctr = dims * 0.5f;
            float best = (std::numeric_limits<float>::max)();
            bool ok = false;
            for (const char* name : bn)
            {
                SDK::Vector3 p{};
                if (!Get_Part_Position(P, name, p)) continue;
                if (Globals::Settings::Aimbot_Wall_Check && !MapParser::Is_Visible(cam, p)) continue;
                SDK::Vector2 sp{};
                if (!World_To_Screen(p, sp)) continue;
                const float d = Get_Distance_From_Center(ctr, sp);
                if (d < best) { best = d; out = p; ok = true; }
            }
            return ok;
        }

        bool Is_Whitelisted_Player(const SDK::Player& P)
        {
            return Globals::Is_Whitelisted(P.UserID);
        }

        bool Is_Friendly(const SDK::Player& P)
        {
            return Is_Whitelisted_Player(P);
        }

        float Get_World_Distance_To_Entity(const SDK::Player& P, const SDK::Vector3& cam_pos)
        {
            if (cam_pos.x != 0.f || cam_pos.y != 0.f || cam_pos.z != 0.f)
            {
                const SDK::Vector3 pos = Get_Player_Position(P);
                return cam_pos.distance(pos);
            }
            return (std::numeric_limits<float>::max)();
        }

        bool Get_Target_Point_For_Entity(
            const SDK::Player& P,
            const SDK::Vector2& dims,
            float fov,
            float& out_distance,
            SDK::Vector2& out_screen,
            int target_part_override = -1,
            bool check_fov = true,
            const SDK::Vector3& cam_pos = SDK::Vector3{},
            bool sticky_locked = false)
        {
            const SDK::Vector2 center_pos = dims * 0.5f;

            float best_distance = (std::numeric_limits<float>::max)();
            bool found = false;

            auto try_part = [&](const char* name)
            {
                SDK::Vector3 pos_3d{};
                if (!Get_Part_Position(P, name, pos_3d))
                    return;

                // Wall check always applies (sticky used to skip it → toggle looked broken).
                if (Globals::Settings::Aimbot_Wall_Check &&
                    (cam_pos.x != 0.f || cam_pos.y != 0.f || cam_pos.z != 0.f) &&
                    !MapParser::Is_Visible(cam_pos, pos_3d))
                    return;

                if (Globals::Settings::Aimbot_Prediction)
                    pos_3d = Apply_Prediction(P, pos_3d, cam_pos);

                SDK::Vector2 pos_2d{};
                if (!World_To_Screen(pos_3d, pos_2d))
                    return;

                const float distance = Get_Distance_From_Center(center_pos, pos_2d);

                if (check_fov && !sticky_locked &&
                    (Globals::Settings::Aimbot_Use_Fov || Globals::Settings::Aimbot_Fov_Check) &&
                    distance > fov)
                    return;

                if (distance < best_distance)
                {
                    best_distance = distance;
                    out_screen = pos_2d;
                    found = true;
                }
            };

            const int part_to_use = target_part_override != -1 ? target_part_override : Globals::Settings::Aimbot_Part;

            switch (part_to_use)
            {
            case 0:
                try_part(XS("Head").c_str());
                break;
            case 1:
            {
                const Part_List names = Get_Part_List(XS("Torso").c_str());
                for (int i = 0; i < names.count; ++i)
                    try_part(names.names[i]);
                break;
            }
            case 2:
                try_part(XS("HumanoidRootPart").c_str());
                break;
            case 3:
            {
                const Part_List names = Get_Part_List(XS("LeftArm").c_str());
                for (int i = 0; i < names.count; ++i)
                    try_part(names.names[i]);
                break;
            }
            case 4:
            {
                const Part_List names = Get_Part_List(XS("RightArm").c_str());
                for (int i = 0; i < names.count; ++i)
                    try_part(names.names[i]);
                break;
            }
            case 5:
            {
                const Part_List names = Get_Part_List(XS("LeftLeg").c_str());
                for (int i = 0; i < names.count; ++i)
                    try_part(names.names[i]);
                break;
            }
            case 6:
            {
                const Part_List names = Get_Part_List(XS("RightLeg").c_str());
                for (int i = 0; i < names.count; ++i)
                    try_part(names.names[i]);
                break;
            }
            case 7:
            case 8:
            {
                static std::string all_bones_s[] = { XS("Head"), XS("Torso"), XS("UpperTorso"), XS("LowerTorso"), XS("HumanoidRootPart"), XS("LeftArm"), XS("LeftUpperArm"), XS("LeftLowerArm"), XS("LeftHand"), XS("Left Arm"), XS("RightArm"), XS("RightUpperArm"), XS("RightLowerArm"), XS("RightHand"), XS("Right Arm"), XS("LeftLeg"), XS("LeftUpperLeg"), XS("LeftLowerLeg"), XS("LeftFoot"), XS("Left Leg"), XS("RightLeg"), XS("RightUpperLeg"), XS("RightLowerLeg"), XS("RightFoot"), XS("Right Leg") }; static const char* all_bones[] = { all_bones_s[0].c_str(), all_bones_s[1].c_str(), all_bones_s[2].c_str(), all_bones_s[3].c_str(), all_bones_s[4].c_str(), all_bones_s[5].c_str(), all_bones_s[6].c_str(), all_bones_s[7].c_str(), all_bones_s[8].c_str(), all_bones_s[9].c_str(), all_bones_s[10].c_str(), all_bones_s[11].c_str(), all_bones_s[12].c_str(), all_bones_s[13].c_str(), all_bones_s[14].c_str(), all_bones_s[15].c_str(), all_bones_s[16].c_str(), all_bones_s[17].c_str(), all_bones_s[18].c_str(), all_bones_s[19].c_str(), all_bones_s[20].c_str(), all_bones_s[21].c_str(), all_bones_s[22].c_str(), all_bones_s[23].c_str(), all_bones_s[24].c_str() };
                for (const char* bone : all_bones)
                    try_part(bone);
                break;
            }
            default:
                try_part(XS("Head").c_str());
                break;
            }

            if (!found)
            {
                try_part(XS("Head").c_str());
                if (!found)
                    try_part(XS("HumanoidRootPart").c_str());
            }

            if (!found)
                return false;

            out_distance = best_distance;
            return true;
        }

        void Mouse_Aim(const SDK::Vector2& target, const SDK::Vector2& dims)
        {
            SDK::Vector2 center = dims * 0.5f;
            SDK::Vector2 screen_pos = center;

            const HWND roblox_hwnd = Get_Roblox_HWND();
            POINT cursor{};

            if (GetCursorPos(&cursor) && roblox_hwnd)
            {
                ScreenToClient(roblox_hwnd, &cursor);
                if (cursor.x >= 0 && cursor.y >= 0 && cursor.x <= dims.x && cursor.y <= dims.y)
                    screen_pos = SDK::Vector2{ static_cast<float>(cursor.x), static_cast<float>(cursor.y) };
            }

            float delta_x = target.x - screen_pos.x;
            float delta_y = target.y - screen_pos.y;

            const float distance = std::sqrt(delta_x * delta_x + delta_y * delta_y);
            if (distance < 0.75f)
                return;

            // Frame-rate aware exponential blend — removes the 8ms step stutter.
            static thread_local auto s_last = std::chrono::steady_clock::now();
            const auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - s_last).count();
            s_last = now;
            if (!std::isfinite(dt) || dt <= 0.f) dt = 1.f / 240.f;
            dt = std::clamp(dt, 1.f / 1000.f, 1.f / 30.f);

            const bool blatant = Globals::Settings::Aimbot_Mouse_Mode == 0;
            const float speed01 = std::clamp(Globals::Settings::Aimbot_Speed, 1.f, 100.f) / 100.f;
            const float sens = std::clamp(Globals::Settings::Aimbot_Mouse_Sensitivity, 0.2f, 2.f);

            float smooth = blatant ? 28.f : 12.f;
            if (Globals::Settings::Aimbot_Smooth)
            {
                const float sx = (std::max)(0.01f, Globals::Settings::Aimbot_Smooth_X);
                const float sy = (std::max)(0.01f, Globals::Settings::Aimbot_Smooth_Y);
                // Higher Smooth_X/Y => slower/softer tracking.
                const float soft = std::clamp(120.f / ((sx + sy) * 0.5f + 1.f), 4.f, 40.f);
                const float style = std::clamp(easing::style(Globals::Settings::Aimbot_Smooth_Style, 0.7f), 0.45f, 1.2f);
                if (blatant)
                {
                    // Blatant: Speed is the aggressiveness dial; smoothing still softens.
                    smooth = std::lerp(soft * 0.85f, 55.f, speed01) * style;
                }
                else
                {
                    // Smooth mouse mode: Soft X/Y dominate; Speed only nudges.
                    smooth = soft * style * (0.55f + 0.45f * speed01);
                }
            }
            else if (blatant)
            {
                // No smoothing checkbox: Speed alone = how blatant the lock is.
                smooth = std::lerp(10.f, 70.f, speed01);
            }
            else
            {
                smooth = std::lerp(6.f, 22.f, speed01);
            }
            smooth *= sens;

            const float alpha = 1.f - std::exp(-smooth * dt);
            delta_x *= alpha;
            delta_y *= alpha;

            const float step_len = std::sqrt(delta_x * delta_x + delta_y * delta_y);
            const float kMaxStep = blatant
                ? std::lerp(24.f, 96.f, speed01)
                : std::lerp(10.f, 28.f, speed01);
            if (step_len > kMaxStep)
            {
                const float scale = kMaxStep / step_len;
                delta_x *= scale;
                delta_y *= scale;
            }

            static thread_local float subpixel_x = 0.f;
            static thread_local float subpixel_y = 0.f;
            const float to_move_x = delta_x + subpixel_x;
            const float to_move_y = delta_y + subpixel_y;
            const int move_x = static_cast<int>(std::trunc(to_move_x));
            const int move_y = static_cast<int>(std::trunc(to_move_y));
            subpixel_x = to_move_x - static_cast<float>(move_x);
            subpixel_y = to_move_y - static_cast<float>(move_y);

            if (move_x == 0 && move_y == 0)
                return;

            INPUT input{};
            input.type = INPUT_MOUSE;
            input.mi.dx = move_x;
            input.mi.dy = move_y;
            input.mi.dwFlags = MOUSEEVENTF_MOVE;
            SendInput(1, &input, sizeof(INPUT));
        }

        void Mouse_Aimbot(const SDK::Player& player, const SDK::Vector2& dims, bool sticky_locked)
        {
            if (!player.Character.Address)
                return;

            SDK::Vector3 cam_pos{};
            if (Globals::Camera.Address)
                cam_pos = Globals::Camera.Get_CameraPos();

            const float world_distance = Get_World_Distance_To_Entity(player, cam_pos);
            if (world_distance == (std::numeric_limits<float>::max)())
                return;

            const int part_to_use = Resolve_Aim_Part(player);

            const bool check_fov = !sticky_locked &&
                (Globals::Settings::Aimbot_Use_Fov || Globals::Settings::Aimbot_Fov_Check);

            float distance{};
            SDK::Vector2 target_screen{};
            if (Get_Target_Point_For_Entity(
                player, dims, Globals::Settings::Aimbot_Fov,
                distance, target_screen, part_to_use,
                check_fov, cam_pos, sticky_locked))
            {
                Mouse_Aim(target_screen, dims);
            }
        }

        void Write_Camera_Rotation(const SDK::Matrix3& rot)
        {
            Hold_Camera_Type();
            Globals::Camera.Set_CameraRot(rot);
        }

        void Camera_Aimbot(const SDK::Player& player, bool sticky_locked)
        {
            if (!player.Character.Address)
                return;
            if (Globals::Camera.Address == 0)
                return;
            if (Globals::Settings::Freecam_Enabled && Globals::Settings::Freecam_Key_Active.load())
                return;

            auto& st = Cam_State();
            auto& hold = Camera_Hold();
            // Aim from the frozen Scriptable camera origin (not a reclaiming live pos).
            const SDK::Vector3 camera_pos = hold.held ? hold.frozen_pos : Globals::Camera.Get_CameraPos();

            auto pin_last = [&]()
            {
                if (!st.have_pos)
                    return;
                Write_Camera_Rotation(Look_At(camera_pos, st.filt_pos));
            };

            SDK::Vector3 target_pos;
            bool found_part = false;
            const int part_to_use = Resolve_Aim_Part(player);

            switch (part_to_use)
            {
            case 0:
                found_part = Get_Part_Position(player, XS("Head").c_str(), target_pos);
                if (found_part) Bias_Head(player, target_pos);
                break;
            case 1:
                found_part = Get_Part_Position(player, XS("Torso").c_str(), target_pos);
                if (!found_part)
                    found_part = Get_Part_Position(player, XS("UpperTorso").c_str(), target_pos);
                break;
            case 2:
                found_part = Get_Part_Position(player, XS("HumanoidRootPart").c_str(), target_pos);
                break;
            case 3:
                found_part = Get_Part_Position(player, XS("LeftArm").c_str(), target_pos);
                if (!found_part)
                    found_part = Get_Part_Position(player, XS("LeftUpperArm").c_str(), target_pos);
                break;
            case 4:
                found_part = Get_Part_Position(player, XS("RightArm").c_str(), target_pos);
                if (!found_part)
                    found_part = Get_Part_Position(player, XS("RightUpperArm").c_str(), target_pos);
                break;
            case 5:
                found_part = Get_Part_Position(player, XS("LeftLeg").c_str(), target_pos);
                if (!found_part)
                    found_part = Get_Part_Position(player, XS("LeftUpperLeg").c_str(), target_pos);
                break;
            case 6:
                found_part = Get_Part_Position(player, XS("RightLeg").c_str(), target_pos);
                if (!found_part)
                    found_part = Get_Part_Position(player, XS("RightUpperLeg").c_str(), target_pos);
                break;
            case 7:
            case 8:
                found_part = Closest_Bone_On_Screen(player, camera_pos, target_pos);
                break;
            default:
                found_part = Get_Part_Position(player, XS("Head").c_str(), target_pos);
                if (!found_part)
                    found_part = Get_Part_Position(player, XS("HumanoidRootPart").c_str(), target_pos);
                else
                    Bias_Head(player, target_pos);
                break;
            }

            if (!found_part)
            {
                pin_last();
                return;
            }

            const bool tracking = st.have_pos || sticky_locked;
            if (!tracking &&
                Globals::Settings::Aimbot_Wall_Check &&
                !MapParser::Is_Visible(camera_pos, target_pos))
                return;

            static thread_local auto s_cam_last = std::chrono::steady_clock::now();
            const auto cam_now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(cam_now - s_cam_last).count();
            s_cam_last = cam_now;
            if (!std::isfinite(dt) || dt <= 0.f) dt = 0.002f;
            dt = std::clamp(dt, 0.00035f, 0.016f);

            if (Globals::Settings::Aimbot_Prediction)
                target_pos = Apply_Prediction(player, target_pos, camera_pos);

            if (!tracking &&
                (Globals::Settings::Aimbot_Use_Fov || Globals::Settings::Aimbot_Fov_Check))
            {
                const SDK::Vector2 cam_dims = Globals::VisualEngine.Get_Dimensions();
                SDK::Vector2 cam_screen{};
                if (!World_To_Screen(target_pos, cam_screen))
                    return;
                if (Get_Distance_From_Center(cam_dims * 0.5f, cam_screen) > Globals::Settings::Aimbot_Fov)
                    return;
            }

            if ((target_pos - camera_pos).magnitude() < 0.1f)
            {
                pin_last();
                return;
            }

            // World-space aim point. Blatant = Speed-driven (can still soften); Smooth = Soft X/Y first.
            const bool blatant = Globals::Settings::Aimbot_Camera_Mode == 0;
            const float speed01 = std::clamp(Globals::Settings::Aimbot_Speed, 1.f, 100.f) / 100.f;
            const float sx = (std::max)(0.01f, Globals::Settings::Aimbot_Smooth_X);
            const float sy = (std::max)(0.01f, Globals::Settings::Aimbot_Smooth_Y);
            const float smooth_avg = (sx + sy) * 0.5f;

            float tau;
            if (blatant)
            {
                if (Globals::Settings::Aimbot_Smooth && smooth_avg >= 0.05f)
                {
                    const float t = std::clamp((smooth_avg - 0.01f) / 14.99f, 0.f, 1.f);
                    // Speed pulls toward snap; Smooth X/Y still lengthen tau.
                    const float soft_tau = 0.010f + t * t * 0.065f;
                    tau = std::lerp(soft_tau, 0.004f, speed01);
                }
                else
                {
                    tau = std::lerp(0.045f, 0.0035f, speed01);
                }
            }
            else
            {
                if (Globals::Settings::Aimbot_Smooth && smooth_avg >= 0.05f)
                {
                    const float t = std::clamp((smooth_avg - 0.01f) / 14.99f, 0.f, 1.f);
                    tau = 0.018f + t * t * 0.090f;
                    tau /= (0.55f + 0.45f * speed01);
                }
                else
                {
                    tau = std::lerp(0.055f, 0.016f, speed01);
                }
            }
            tau = std::clamp(tau, 0.003f, 0.14f);
            float a = std::clamp(1.f - std::exp(-dt / tau), 0.03f, blatant ? 0.95f : 0.75f);

            if (!st.have_pos)
            {
                const SDK::Vector3 fw = Camera_Forward(Globals::Camera.Get_CameraRot());
                const float dist = (std::max)(0.5f, (target_pos - camera_pos).magnitude());
                st.filt_pos = camera_pos + fw * dist;
                st.have_pos = true;
                // Blatant first lock snaps hard; Smooth eases in.
                a = blatant ? std::clamp(0.55f + 0.45f * speed01, 0.55f, 1.f) : 0.35f;
            }
            st.filt_pos.x += (target_pos.x - st.filt_pos.x) * a;
            st.filt_pos.y += (target_pos.y - st.filt_pos.y) * a;
            st.filt_pos.z += (target_pos.z - st.filt_pos.z) * a;

            SDK::Vector3 aim = st.filt_pos;
            if (Globals::Settings::Aimbot_Shake)
            {
                const float rx = (std::min)(0.08f, Globals::Settings::Aimbot_Shake_X * 0.002f);
                const float ry = (std::min)(0.08f, Globals::Settings::Aimbot_Shake_Y * 0.002f);
                static thread_local std::mt19937 rng{ std::random_device{}() };
                aim.x += std::uniform_real_distribution<float>(-rx, rx)(rng);
                aim.y += std::uniform_real_distribution<float>(-ry, ry)(rng);
            }

            // Sync owned angles for any pin_last / state readers.
            Angles_From_Dir(aim - camera_pos, st.yaw, st.pitch);
            st.have = true;
            Write_Camera_Rotation(Look_At(camera_pos, aim));
        }

        bool Same_Team(const SDK::Player& P)
        {
            const bool use_teamcheck =
                Globals::Settings::Team_Check || Globals::Settings::Aimbot_Team_Check;
            if (!use_teamcheck)
                return false;
            const std::uint64_t local_team = Globals::LocalPlayer.Team.Address;
            const std::uint64_t enemy_team = P.Team.Address;
            return local_team != 0 && enemy_team != 0 && local_team == enemy_team;
        }

        bool Local_Check(const SDK::Player& P)
        {
            if (Globals::LocalPlayer.Character.Address &&
                P.Character.Address == Globals::LocalPlayer.Character.Address)
                return false;
            if (Globals::LocalPlayer.UserID != 0 && P.UserID == Globals::LocalPlayer.UserID)
                return false;
            return true;
        }

        bool Is_Target_Valid(const SDK::Player& P)
        {
            if (!P.Character.Address)
                return false;

            if (!Local_Check(P))
                return false;

            if (Same_Team(P))
                return false;

            if (!Globals::Player_Targetable(P))
                return false;

            if (Globals::Settings::Aimbot_Knock_Check && P.KO)
                return false;

            if (Globals::Settings::Aimbot_Dead_Check)
            {
                if (P.Health <= 0.f)
                    return false;
                if (P.Humanoid.Address && SDK::Humanoid(P.Humanoid.Address).Get_State() == 14)
                    return false;
            }

            if (Globals::Settings::Aimbot_Health_Check && P.Health < Globals::Settings::Aimbot_Min_Health)
                return false;

            if (Globals::Settings::Aimbot_Forcefield_Check && P.Character.Address)
            {
                for (SDK::Instance ch : SDK::Instance(P.Character.Address).Children())
                {
                    if (!ch.Address)
                        continue;
                    const std::string cls = ch.Class();
                    const std::string nm = ch.Name();
                    if (cls == XS("ForceField").c_str() || nm == XS("ForceField").c_str())
                        return false;
                }
            }

            const bool ignore_friendly = (Globals::Settings::Aimbot_Priorities & (1 << 0)) != 0;
            if (ignore_friendly && Is_Friendly(P))
                return false;

            return true;
        }

        const SDK::Player* Find_Player_By_UID(std::uint64_t uid)
        {
            const auto Snapshot = Globals::Player_Cache.get();
            if (!Snapshot)
                return nullptr;
            for (const auto& P : *Snapshot)
            {
                if (P.UserID == uid)
                    return &P;
            }
            return nullptr;
        }

        SDK::Player Get_Closest_Player(const SDK::Vector2& dims)
        {
            SDK::Player best_player{};
            float closest = (std::numeric_limits<float>::max)();
            SDK::Player best_hostile_player{};
            float closest_hostile = (std::numeric_limits<float>::max)();
            SDK::Player sticky_candidate{};
            float sticky_dist = (std::numeric_limits<float>::max)();
            const std::uint64_t prefer_uid = Globals::Aim_Target_UserID.load();

            const bool prioritise_hostile = (Globals::Settings::Aimbot_Priorities & (1 << 1)) != 0;

            SDK::Vector3 cam_pos{};
            if (Globals::Camera.Address)
                cam_pos = Globals::Camera.Get_CameraPos();

            const auto Snapshot = Globals::Player_Cache.get();
            if (!Snapshot)
                return SDK::Player{};

            for (const auto& P : *Snapshot)
            {
                if (!Is_Target_Valid(P))
                    continue;

                const float world_distance = Get_World_Distance_To_Entity(P, cam_pos);
                if (world_distance == (std::numeric_limits<float>::max)())
                    continue;

                float distance{};
                SDK::Vector2 target_screen{};
                if (!Get_Target_Point_For_Entity(P, dims, Globals::Settings::Aimbot_Fov, distance, target_screen, -1, true, cam_pos))
                    continue;

                if (prefer_uid != 0 && P.UserID == prefer_uid)
                {
                    sticky_candidate = P;
                    sticky_dist = distance;
                }

                const bool friendly = Is_Friendly(P);
                if (prioritise_hostile)
                {
                    if (!friendly)
                    {
                        if (distance < closest_hostile)
                        {
                            closest_hostile = distance;
                            best_hostile_player = P;
                        }
                    }
                    else
                    {
                        if (distance < closest)
                        {
                            closest = distance;
                            best_player = P;
                        }
                    }
                }
                else
                {
                    if (distance < closest)
                    {
                        closest = distance;
                        best_player = P;
                    }
                }
            }

            if (prioritise_hostile && best_hostile_player.Character.Address)
            {
                best_player = best_hostile_player;
                closest = closest_hostile;
            }

            // Hysteresis: keep current target unless another is clearly closer on-screen.
            if (sticky_candidate.Character.Address &&
                sticky_dist < (std::numeric_limits<float>::max)() &&
                sticky_dist <= closest * 1.45f + 12.f)
                return sticky_candidate;

            return best_player;
        }

        void Update_Key_State()
        {
            if (Globals::Settings::Aimbot_Mode == 2)
            {
                Globals::Settings::Aimbot_Key_Active.store(true);
                return;
            }

            static bool s_prev = false;
            static DWORD s_toggle_arm_ms = 0;
            const int key = Globals::Settings::Aimbot_Key;
            const bool down = key > 0 && (GetAsyncKeyState(key) & 0x8000) != 0;
            const DWORD now = GetTickCount();

            if (Globals::Settings::Aimbot_Mode == 0)
            {
                Globals::Settings::Aimbot_Key_Active.store(down);
                s_prev = down;
                return;
            }

            if (down && !s_prev)
            {
                if (s_toggle_arm_ms == 0 || (now - s_toggle_arm_ms) >= 150u)
                {
                    Globals::Settings::Aimbot_Key_Active.store(
                        !Globals::Settings::Aimbot_Key_Active.load());
                    s_toggle_arm_ms = now;
                }
            }
            s_prev = down;
        }

        void Reset_Public_State(std::uint64_t owned_uid)
        {
            if (owned_uid == 0 || Globals::Aim_Target_UserID.load() == owned_uid)
                Globals::Aim_Target_UserID.store(0);
        }

        void Draw_Fov_Circle(float fov_radius, const float circle_colour[4], const float outline_colour[4],
            bool fill_fov, const float fill_colour[4])
        {
            if (fov_radius <= 0.f)
                return;

            ImDrawList* draw = ImGui::GetForegroundDrawList();
            if (!draw)
                return;

            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            if (dims.x < 1.f || dims.y < 1.f)
                return;

            const ImVec2 center(dims.x * 0.5f, dims.y * 0.5f);

            ImU32 fill_col = IM_COL32(
                static_cast<int>(fill_colour[0] * 255.f),
                static_cast<int>(fill_colour[1] * 255.f),
                static_cast<int>(fill_colour[2] * 255.f),
                static_cast<int>(fill_colour[3] * 255.f));

            if (fill_fov)
                draw->AddCircleFilled(center, fov_radius, fill_col, 64);

            ImU32 outline_col = IM_COL32(
                static_cast<int>(outline_colour[0] * 255.f),
                static_cast<int>(outline_colour[1] * 255.f),
                static_cast<int>(outline_colour[2] * 255.f),
                static_cast<int>(outline_colour[3] * 255.f));

            draw->AddCircle(center, fov_radius, outline_col, 64, 1.f);

            ImU32 circle_col = IM_COL32(
                static_cast<int>(circle_colour[0] * 255.f),
                static_cast<int>(circle_colour[1] * 255.f),
                static_cast<int>(circle_colour[2] * 255.f),
                static_cast<int>(circle_colour[3] * 255.f));

            draw->AddCircle(center, fov_radius, circle_col, 64, 1.5f);
        }
    }

    void Hold_Camera_Type()
    {
        auto& hold = Camera_Hold();
        if (!Globals::Camera.Address || !Offsets::Camera::CameraType)
            return;
        if (!hold.held)
        {
            const int cur = Driver->Read<int>(Globals::Camera.Address + Offsets::Camera::CameraType);
            hold.saved_type = (cur == 6) ? 5 : cur;
            hold.saved_subject = Offsets::Camera::CameraSubject
                ? Driver->Read<std::uintptr_t>(Globals::Camera.Address + Offsets::Camera::CameraSubject)
                : 0;
            hold.frozen_pos = Globals::Camera.Get_CameraPos();
            hold.held = true;
        }
        Driver->Write<int>(Globals::Camera.Address + Offsets::Camera::CameraType, 6);
        if (Offsets::Camera::CameraSubject)
            Driver->Write<std::uintptr_t>(Globals::Camera.Address + Offsets::Camera::CameraSubject, 0);
        Globals::Camera.Set_CameraPos(hold.frozen_pos);
    }

    void Release_Camera_Type()
    {
        auto& hold = Camera_Hold();
        Reset_Cam_State();
        if (!hold.held)
            return;
        if (Globals::Camera.Address)
        {
            if (Offsets::Camera::CameraSubject)
                Driver->Write<std::uintptr_t>(
                    Globals::Camera.Address + Offsets::Camera::CameraSubject, hold.saved_subject);
            if (Offsets::Camera::CameraType)
                Driver->Write<int>(Globals::Camera.Address + Offsets::Camera::CameraType, hold.saved_type);
        }
        hold.held = false;
        hold.saved_subject = 0;
        hold.frozen_pos = {};
    }

    void RunLoop()
    {
        timeBeginPeriod(1);

        std::uint64_t locked_uid = 0;
        std::uint64_t last_aimed_uid = 0;
        // After a kill / lost target, stay unlocked until the aim key is released.
        bool await_key_release = false;

        auto target_finished = [](const SDK::Player& P) -> bool
        {
            if (!P.Character.Address)
                return true;
            if (Globals::Settings::Aimbot_Dead_Check)
            {
                if (P.Health <= 0.f)
                    return true;
                if (P.Humanoid.Address && SDK::Humanoid(P.Humanoid.Address).Get_State() == 14)
                    return true;
            }
            if (Globals::Settings::Aimbot_Knock_Check && P.KO)
                return true;
            if (Globals::Settings::Aimbot_Health_Check &&
                P.Health < Globals::Settings::Aimbot_Min_Health)
                return true;
            return false;
        };

        while (true)
        {

            const bool enabled = Globals::Settings::Aimbot;
            if (!enabled)
            {
                const std::uint64_t was = locked_uid;
                locked_uid = 0;
                last_aimed_uid = 0;
                await_key_release = false;
                Reset_Public_State(was);
                Release_Camera_Type();
                Globals::Settings::Aimbot_Key_Active.store(false);
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
                continue;
            }

            
            Update_Key_State();
            const bool active = Globals::Settings::Aimbot_Key_Active.load();

            
            if (!active)
            {
                const std::uint64_t was = locked_uid;
                locked_uid = 0;
                last_aimed_uid = 0;
                await_key_release = false;
                Reset_Public_State(was);
                Release_Camera_Type();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }

            if (await_key_release)
            {
                Reset_Public_State(0);
                Release_Camera_Type();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }

            
            const bool menu_open = (Graphic && Graphic->Running);
            const bool can_aim =
                !menu_open &&
                Is_Roblox_Focused() &&
                Globals::Camera.Address != 0 &&
                Globals::LocalPlayer.Character.Address != 0;

            if (!can_aim)
            {
                Release_Camera_Type();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }

            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            if (dims.x < 1.f || dims.y < 1.f)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }

            SDK::Player player{};
            const bool sticky = Globals::Settings::Aimbot_Sticky;

            if (sticky && locked_uid != 0)
            {
                const auto Snapshot = Globals::Player_Cache.get();
                if (!Snapshot)
                {
                    
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    continue;
                }

                const SDK::Player* refreshed_target = Find_Player_By_UID(locked_uid);
                if (refreshed_target && refreshed_target->Character.Address &&
                    Local_Check(*refreshed_target))
                {
                    if (target_finished(*refreshed_target))
                    {
                        locked_uid = 0;
                        last_aimed_uid = 0;
                        await_key_release = true;
                        Reset_Public_State(0);
                        Release_Camera_Type();
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                        continue;
                    }
                    // Re-run checks every tick — sticky must not ignore Wall/Dead/FF/Team toggles.
                    if (Is_Target_Valid(*refreshed_target))
                    {
                        // Wall occluded: drop sticky so we can pick someone else in view.
                        if (Globals::Settings::Aimbot_Wall_Check && Globals::Camera.Address)
                        {
                            SDK::Vector3 bone{};
                            const SDK::Vector3 cam = Globals::Camera.Get_CameraPos();
                            const bool have_bone =
                                Get_Part_Position(*refreshed_target, XS("Head").c_str(), bone) ||
                                Get_Part_Position(*refreshed_target, XS("HumanoidRootPart").c_str(), bone);
                            if (have_bone && !MapParser::Is_Visible(cam, bone))
                            {
                                locked_uid = 0;
                                // Fall through to closest-player pick below.
                            }
                            else
                                player = *refreshed_target;
                        }
                        else
                            player = *refreshed_target;
                    }
                    else
                    {
                        locked_uid = 0;
                    }
                }
                else
                {
                    // Sticky target gone (died / left) — unlock until key release.
                    locked_uid = 0;
                    last_aimed_uid = 0;
                    await_key_release = true;
                    Reset_Public_State(0);
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    continue;
                }
            }

            // Non-sticky (or sticky not yet locked): if the last target just died,
            // do not snap onto someone else (often through a wall) this hold.
            if (!player.Character.Address && last_aimed_uid != 0)
            {
                const SDK::Player* prev = Find_Player_By_UID(last_aimed_uid);
                if (!prev || target_finished(*prev))
                {
                    locked_uid = 0;
                    last_aimed_uid = 0;
                    await_key_release = true;
                    Reset_Public_State(0);
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    continue;
                }
            }

            if (!player.Character.Address)
            {
                player = Get_Closest_Player(dims);
                if (sticky && player.Character.Address)
                    locked_uid = player.UserID;
            }

            if (!player.Character.Address)
            {
                Reset_Public_State(locked_uid);
                locked_uid = 0;
                Release_Camera_Type();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }

            if (target_finished(player))
            {
                if (Globals::Settings::Aimbot_Disable_On_Kill)
                    Globals::Settings::Aimbot = false;
                const std::uint64_t was = locked_uid;
                locked_uid = 0;
                last_aimed_uid = 0;
                await_key_release = true;
                Reset_Public_State(was);
                Release_Camera_Type();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }

            const bool sticky_locked = sticky && locked_uid != 0 && player.UserID == locked_uid;

            if (last_aimed_uid != 0 && player.UserID != last_aimed_uid)
                Reset_Cam_State();

            // Camera aim hidden — mouse only.
            Globals::Settings::Aimbot_Aim_Mode = 0;
            Release_Camera_Type();
            Mouse_Aimbot(player, dims, sticky_locked);

            last_aimed_uid = player.UserID;
            Globals::Aim_Target_UserID.store(player.UserID);

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        timeEndPeriod(1);
    }

    void RunService()
    {
        if (!Globals::Settings::Aimbot || !Globals::Settings::Aimbot_Fov_Vis)
            return;
        if (Graphic && Graphic->Running)
            return;

        const float circle_colour[4] = { 1.f, 1.f, 1.f, 1.f };
        const float outline_colour[4] = { 0.f, 0.f, 0.f, 1.f };
        const float fill_colour[4] = { 1.f, 1.f, 1.f, 0.15f };

        float fov_radius = Globals::Settings::Aimbot_Fov;

        if (Globals::Settings::Aimbot_Fov_Rainbow)
        {
            ImDrawList* draw = ImGui::GetForegroundDrawList();
            if (!draw)
                return;
            const SDK::Vector2 dims = Globals::VisualEngine.Get_Dimensions();
            const float t = static_cast<float>(
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count() % 1200) / 1200.f;
            float r = 0.f, g = 0.f, b = 0.f;
            ImGui::ColorConvertHSVtoRGB(t, 1.f, 1.f, r, g, b);
            const ImU32 col = IM_COL32(static_cast<int>(r * 255.f),
                static_cast<int>(g * 255.f),
                static_cast<int>(b * 255.f), 255);
            draw->AddCircle(ImVec2(dims.x * 0.5f, dims.y * 0.5f), fov_radius, col, 72, 1.5f);
            if (Globals::Settings::Aimbot_Fov_Fill)
                draw->AddCircleFilled(ImVec2(dims.x * 0.5f, dims.y * 0.5f), fov_radius, IM_COL32(255, 255, 255, 18), 72);
            return;
        }

        Draw_Fov_Circle(fov_radius, circle_colour, outline_colour, Globals::Settings::Aimbot_Fov_Fill, fill_colour);
    }
}

#pragma optimize("", on)
