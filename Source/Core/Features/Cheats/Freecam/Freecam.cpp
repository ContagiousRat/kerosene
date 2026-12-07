// Ported from RobloxExternal-base-main External/src/features/misc/freecam/freecam.cpp
#include "Freecam.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Graphics/Graphics.h"
#include "../../../../Driver/Driver.h"

#pragma comment(lib, "winmm.lib")

#pragma optimize("", off)

namespace Freecam
{
    namespace
    {
        bool s_active = false;
        SDK::Vector3 s_pos{};
        float s_yaw = 0.0f;
        float s_pitch = 0.0f;
        float s_savedWalkSpeed = 16.0f;
        bool s_speedLocked = false;
        std::chrono::steady_clock::time_point s_lastTick{};
        uint64_t s_tickCount = 0;
        bool s_haveWritten = false;
        bool s_keyPrev = false;
        bool s_keyToggled = false;
        float s_savedWalkSpeedCheck = 16.0f;
        uintptr_t s_savedSubject = 0;
        int s_savedCamType = 0;
        bool s_haveSavedCam = false;
        uintptr_t s_hrpPrim = 0;
        bool s_hrpWasAnchored = false;
        uintptr_t s_camAddr = 0;
        uintptr_t s_camPrim = 0;
        bool s_camIsPart = false;
        bool s_savedIsPart = false;
        std::chrono::steady_clock::time_point s_lastCamResolve{};
        POINT s_lastPt{};
        bool s_haveLastPt = false;

        static constexpr int kCamTypeScriptable = 6;

        void set_hrp_anchored(uintptr_t prim, bool anchored)
        {
            if (!prim || !Driver || !Driver->Get_Handle())
                return;
            uint8_t flags = Driver->Read<uint8_t>(prim + Offsets::Primitive::Flags);
            bool has = (flags & static_cast<uint8_t>(Offsets::PrimitiveFlags::Anchored)) != 0;
            if (has == anchored)
                return;
            uint8_t next = anchored
                ? static_cast<uint8_t>(flags | static_cast<uint8_t>(Offsets::PrimitiveFlags::Anchored))
                : static_cast<uint8_t>(flags & ~static_cast<uint8_t>(Offsets::PrimitiveFlags::Anchored));
            Driver->Write<uint8_t>(prim + Offsets::Primitive::Flags, next);
        }

        void zero_hrp_velocity(uintptr_t prim)
        {
            if (!prim || !Driver || !Driver->Get_Handle())
                return;
            SDK::Vector3 zero{};
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
        }

        uintptr_t resolve_hrp_prim()
        {
            SDK::Instance root(Globals::LocalPlayer.Character.Address);
            if (!root.Address)
                return 0;
            SDK::Part part(root.Address);
            return part.Get_Primitive().Address;
        }

        bool roblox_foreground()
        {
            if (!Driver || !Driver->Get_Handle())
                return false;
            HWND fg = GetForegroundWindow();
            if (!fg)
                return false;
            DWORD pid = 0;
            GetWindowThreadProcessId(fg, &pid);
            return pid != 0 && pid == Driver->Get_Process();
        }

        void read_yaw_pitch(float& yaw, float& pitch)
        {
            SDK::Matrix3 rot{};
            if (s_camIsPart && s_camPrim)
                rot = Driver->Read<SDK::Matrix3>(s_camPrim + Offsets::Primitive::Rotation);
            else if (Globals::Camera.Address)
                rot = Driver->Read<SDK::Matrix3>(Globals::Camera.Address + Offsets::Camera::Rotation);
            else
                return;

            SDK::Vector3 fwd{ -rot.data[2], -rot.data[5], -rot.data[8] };
            float len = fwd.magnitude();
            if (len < 0.000001f)
                return;
            fwd = fwd.normalize();
            pitch = asinf(std::clamp(fwd.y, -1.0f, 1.0f));
            yaw = atan2f(fwd.x, -fwd.z);
        }

        SDK::Vector3 read_cam_pos()
        {
            if (s_camIsPart && s_camPrim)
                return Driver->Read<SDK::Vector3>(s_camPrim + Offsets::Primitive::Position);
            if (Globals::Camera.Address)
                return Driver->Read<SDK::Vector3>(Globals::Camera.Address + Offsets::Camera::Position);
            return {};
        }

        void write_cam_rot(const float blob12[12])
        {
            uintptr_t base = 0;
            if (s_camIsPart && s_camPrim)
                base = s_camPrim + Offsets::Primitive::Rotation;
            else if (Globals::Camera.Address)
                base = Globals::Camera.Address + Offsets::Camera::Rotation;
            else
                return;

            for (int i = 0; i < 12; ++i)
                Driver->Write<float>(base + static_cast<uintptr_t>(i) * sizeof(float), blob12[i]);
        }

        bool resolve_cam_target(bool force)
        {
            auto now = std::chrono::steady_clock::now();
            if (!force && s_camAddr != 0 &&
                std::chrono::duration_cast<std::chrono::milliseconds>(now - s_lastCamResolve).count() < 2000)
                return true;

            s_lastCamResolve = now;
            s_camAddr = 0;
            s_camPrim = 0;
            s_camIsPart = false;

            uintptr_t camParent = 0;
            if (Globals::Workspace.Address)
            {
                for (auto& ch : Globals::Workspace.Children())
                {
                    if (ch.Class() == XS("Camera").c_str())
                    {
                        camParent = ch.Address;
                        break;
                    }
                }
            }
            if (!camParent && Globals::Camera.Address)
                camParent = Globals::Camera.Address;
            if (!camParent)
                return false;

            for (auto& ch : SDK::Instance{ camParent }.Children())
            {
                if (ch.Name() == XS("Part").c_str())
                {
                    SDK::Part part(ch.Address);
                    uintptr_t prim = part.Get_Primitive().Address;
                    if (prim)
                    {
                        s_camAddr = ch.Address;
                        s_camPrim = prim;
                        s_camIsPart = true;
                        return true;
                    }
                    break;
                }
            }

            s_camAddr = camParent;
            s_camIsPart = false;
            return true;
        }

        void consume_mouse_delta(long& rdx, long& rdy)
        {
            rdx = 0;
            rdy = 0;
            POINT pt{};
            if (!GetCursorPos(&pt))
                return;
            if (!s_haveLastPt)
            {
                s_lastPt = pt;
                s_haveLastPt = true;
                return;
            }
            rdx = pt.x - s_lastPt.x;
            rdy = pt.y - s_lastPt.y;
            s_lastPt = pt;
            if (rdx > 200 || rdx < -200 || rdy > 200 || rdy < -200)
            {
                rdx = 0;
                rdy = 0;
            }
        }

        // Key modes: 0=toggle, 1=hold, 2=always
        bool worker_want_active()
        {
            if (!Globals::Settings::Freecam_Enabled)
            {
                s_keyPrev = false;
                s_keyToggled = false;
                return false;
            }

            const int key = Globals::Settings::Freecam_Key;
            const int mode = Globals::Settings::Freecam_Mode;

            if (mode == 2)
                return true;
            if (key <= 0)
            {
                s_keyToggled = false;
                return false;
            }

            const bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
            const HWND fg = GetForegroundWindow();
            const std::string title = XS("Roblox");
            const HWND roblox = FindWindowA(nullptr, title.c_str());
            const bool focused = roblox && fg && (fg == roblox || IsChild(roblox, fg));
            if (!focused)
            {
                s_keyPrev = down;
                return mode == 0 ? s_keyToggled : false;
            }
            if (mode == 1)
                return down;

            if (down && !s_keyPrev)
                s_keyToggled = !s_keyToggled;
            s_keyPrev = down;
            return s_keyToggled;
        }

        void tick(bool want)
        {
            if (!want && !s_active)
                return;

            if (!Driver || !Driver->Get_Handle())
            {
                s_active = false;
                s_speedLocked = false;
                return;
            }

            if (!want)
            {
                if (s_speedLocked)
                {
                    SDK::Instance humanoid(Globals::LocalPlayer.Humanoid.Address);
                    if (humanoid.Address)
                    {
                        Driver->Write<float>(humanoid.Address + Offsets::Humanoid::Walkspeed, s_savedWalkSpeed);
                        Driver->Write<float>(humanoid.Address + Offsets::Humanoid::WalkspeedCheck, s_savedWalkSpeedCheck);
                    }
                    s_speedLocked = false;
                }
                if (s_hrpPrim)
                {
                    set_hrp_anchored(s_hrpPrim, s_hrpWasAnchored);
                    zero_hrp_velocity(s_hrpPrim);
                    s_hrpPrim = 0;
                }
                if (s_haveSavedCam && !s_savedIsPart && Globals::Camera.Address)
                {
                    if (Offsets::Camera::CameraType)
                        Driver->Write<int>(Globals::Camera.Address + Offsets::Camera::CameraType, s_savedCamType);
                    Driver->Write<uintptr_t>(Globals::Camera.Address + Offsets::Camera::CameraSubject, s_savedSubject);
                    s_haveSavedCam = false;
                }
                s_active = false;
                s_haveWritten = false;
                s_camAddr = 0;
                s_camPrim = 0;
                s_camIsPart = false;
                s_haveLastPt = false;
                return;
            }

            if (!Globals::Camera.Address)
                return;

            auto now = std::chrono::steady_clock::now();
            if (!s_active)
            {
                if (!resolve_cam_target(true))
                    return;
                s_pos = read_cam_pos();
                if (s_pos.x == 0.0f && s_pos.y == 0.0f && s_pos.z == 0.0f)
                    return;
                read_yaw_pitch(s_yaw, s_pitch);

                SDK::Instance humanoid(Globals::LocalPlayer.Humanoid.Address);
                if (humanoid.Address)
                {
                    float ws = Driver->Read<float>(humanoid.Address + Offsets::Humanoid::Walkspeed);
                    s_savedWalkSpeed = (ws > 0.0f && ws <= 500.0f) ? ws : 16.0f;
                    float wsc = Driver->Read<float>(humanoid.Address + Offsets::Humanoid::WalkspeedCheck);
                    s_savedWalkSpeedCheck = (wsc > 0.0f && wsc <= 500.0f) ? wsc : s_savedWalkSpeed;
                }

                s_haveSavedCam = false;
                s_savedIsPart = s_camIsPart;
                s_hrpPrim = 0;
                if (!s_camIsPart)
                {
                    s_savedSubject = Driver->Read<uintptr_t>(Globals::Camera.Address + Offsets::Camera::CameraSubject);
                    if (Offsets::Camera::CameraType)
                        s_savedCamType = Driver->Read<int>(Globals::Camera.Address + Offsets::Camera::CameraType);
                    s_haveSavedCam = true;
                }

                s_hrpPrim = resolve_hrp_prim();
                if (s_hrpPrim)
                {
                    uint8_t flags = Driver->Read<uint8_t>(s_hrpPrim + Offsets::Primitive::Flags);
                    s_hrpWasAnchored = (flags & static_cast<uint8_t>(Offsets::PrimitiveFlags::Anchored)) != 0;
                    set_hrp_anchored(s_hrpPrim, true);
                    zero_hrp_velocity(s_hrpPrim);
                }

                s_haveLastPt = false;
                s_lastTick = now;
                s_active = true;
            }

            float dt = std::chrono::duration<float>(now - s_lastTick).count();
            s_lastTick = now;
            if (dt > 0.05f) dt = 0.05f;
            if (dt <= 0.0f) dt = 0.000001f;
            ++s_tickCount;

            resolve_cam_target(false);

            if (!s_camIsPart && Globals::Camera.Address)
            {
                if (Offsets::Camera::CameraType)
                    Driver->Write<int>(Globals::Camera.Address + Offsets::Camera::CameraType, kCamTypeScriptable);
                Driver->Write<uintptr_t>(Globals::Camera.Address + Offsets::Camera::CameraSubject, 0);
            }

            if ((s_tickCount & 15) == 0 || !s_speedLocked)
            {
                SDK::Instance humanoid(Globals::LocalPlayer.Humanoid.Address);
                if (humanoid.Address)
                {
                    Driver->Write<float>(humanoid.Address + Offsets::Humanoid::Walkspeed, 0.0f);
                    Driver->Write<float>(humanoid.Address + Offsets::Humanoid::WalkspeedCheck, 0.0f);
                    s_speedLocked = true;
                }
                if (!s_hrpPrim)
                {
                    s_hrpPrim = resolve_hrp_prim();
                    if (s_hrpPrim)
                    {
                        uint8_t flags = Driver->Read<uint8_t>(s_hrpPrim + Offsets::Primitive::Flags);
                        s_hrpWasAnchored = (flags & static_cast<uint8_t>(Offsets::PrimitiveFlags::Anchored)) != 0;
                    }
                }
                if (s_hrpPrim)
                {
                    set_hrp_anchored(s_hrpPrim, true);
                    zero_hrp_velocity(s_hrpPrim);
                }
            }

            const bool menu_open = (Graphic && Graphic->Running);
            const bool canInput = roblox_foreground() && !menu_open;
            if (canInput)
            {
                long rdx = 0, rdy = 0;
                consume_mouse_delta(rdx, rdy);
                if (rdx != 0 || rdy != 0)
                {
                    float sens = std::clamp(Globals::Settings::Freecam_Sensitivity, 0.0005f, 0.01f) * 0.25f;
                    s_yaw += static_cast<float>(rdx) * sens;
                    s_pitch -= static_cast<float>(rdy) * sens;
                    s_pitch = std::clamp(s_pitch, -1.5f, 1.5f);
                }

                float fwdIn = 0.0f, sideIn = 0.0f, upIn = 0.0f;
                if (GetAsyncKeyState('W') & 0x8000) fwdIn += 1.0f;
                if (GetAsyncKeyState('S') & 0x8000) fwdIn -= 1.0f;
                if (GetAsyncKeyState('D') & 0x8000) sideIn += 1.0f;
                if (GetAsyncKeyState('A') & 0x8000) sideIn -= 1.0f;
                if (GetAsyncKeyState(VK_SPACE) & 0x8000) upIn += 1.0f;
                if ((GetAsyncKeyState(VK_LCONTROL) & 0x8000) || (GetAsyncKeyState(VK_RCONTROL) & 0x8000)) upIn -= 1.0f;

                if (fwdIn != 0.0f || sideIn != 0.0f || upIn != 0.0f)
                {
                    float cp = cosf(s_pitch);
                    SDK::Vector3 forward{ sinf(s_yaw) * cp, sinf(s_pitch), -cosf(s_yaw) * cp };
                    SDK::Vector3 right{ cosf(s_yaw), 0.0f, sinf(s_yaw) };
                    SDK::Vector3 up{ 0.0f, 1.0f, 0.0f };
                    SDK::Vector3 move = forward * fwdIn + right * sideIn + up * upIn;
                    float len = move.magnitude();
                    if (len > 0.000001f)
                    {
                        move = move / len;
                        float spd = std::clamp(Globals::Settings::Freecam_Speed, 5.0f, 500.0f);
                        s_pos = s_pos + move * (spd * dt);
                    }
                }
            }
            else
            {
                s_haveLastPt = false;
            }

            {
                float cp = cosf(s_pitch);
                SDK::Vector3 look{
                    sinf(s_yaw) * cp,
                    sinf(s_pitch),
                    -cosf(s_yaw) * cp
                };
                look = look.normalize();
                SDK::Vector3 worldUp{ 0.0f, 1.0f, 0.0f };
                SDK::Vector3 right{
                    look.y * worldUp.z - look.z * worldUp.y,
                    look.z * worldUp.x - look.x * worldUp.z,
                    look.x * worldUp.y - look.y * worldUp.x
                };
                float rightLen = right.magnitude();
                if (rightLen > 0.000001f)
                {
                    right = right / rightLen;
                    SDK::Vector3 up{
                        right.y * look.z - right.z * look.y,
                        right.z * look.x - right.x * look.z,
                        right.x * look.y - right.y * look.x
                    };
                    float upLen = up.magnitude();
                    if (upLen > 0.000001f)
                    {
                        up = up / upLen;
                        SDK::Vector3 back = look * -1.0f;
                        float blob[12] = {
                            right.x, up.x, back.x,
                            right.y, up.y, back.y,
                            right.z, up.z, back.z,
                            s_pos.x, s_pos.y, s_pos.z
                        };
                        write_cam_rot(blob);
                        s_haveWritten = true;
                    }
                }
            }
        }
    }

    void RunService()
    {
        HANDLE self = GetCurrentThread();
        SetThreadPriority(self, THREAD_PRIORITY_ABOVE_NORMAL);
        timeBeginPeriod(1);

        while (true)
        {

            const bool want = worker_want_active();
            Globals::Settings::Freecam_Key_Active.store(want);

            if (!want && !s_active)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                continue;
            }

            tick(want);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        timeEndPeriod(1);
        SetThreadPriority(self, THREAD_PRIORITY_NORMAL);
    }
}

#pragma optimize("", on)
