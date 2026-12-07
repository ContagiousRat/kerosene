#include <Windows.h>
#include <thread>
#include <chrono>
#include <cmath>

#include "FOVChanger.h"
#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace FOVChanger
{
    namespace
    {
        bool fov_key_prev = false;
        bool fov_key_toggled = false;
        bool fov_was_enabled = false;
        float fov_original_stored = 0.0f;
        bool fov_have_original = false;
        uintptr_t fov_last_camera = 0;

        bool zoom_key_prev = false;
        bool zoom_key_toggled = false;
        bool zoom_was_enabled = false;
        float zoom_original_stored = 0.0f;
        bool zoom_have_original = false;
        uintptr_t zoom_last_camera = 0;

        bool Key_Down(int vk)
        {
            return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        }

        bool Fov_Want_Active()
        {
            if (!Globals::Settings::FOV_Enabled)
            {
                fov_key_prev = false;
                fov_key_toggled = false;
                return false;
            }
            int key = Globals::Settings::FOV_Key;
            int mode = Globals::Settings::FOV_Key_Mode;
            if (mode == 2) return true;
            if (key <= 0) return false;
            bool down = Key_Down(key);
            if (mode == 1) return down;
            if (down && !fov_key_prev) fov_key_toggled = !fov_key_toggled;
            fov_key_prev = down;
            return fov_key_toggled;
        }

        bool Zoom_Want_Active()
        {
            if (!Globals::Settings::Zoom_Enabled)
            {
                zoom_key_prev = false;
                zoom_key_toggled = false;
                return false;
            }
            int key = Globals::Settings::Zoom_Key;
            int mode = Globals::Settings::Zoom_Key_Mode;
            if (mode == 2) return true; // always
            if (key <= 0) return false;
            bool down = Key_Down(key);
            if (mode == 1) return down; // hold
            // toggle: press once to zoom, press again to unzoom
            if (down && !zoom_key_prev) zoom_key_toggled = !zoom_key_toggled;
            zoom_key_prev = down;
            return zoom_key_toggled;
        }

        float Deg_To_Stored(float deg)
        {
            return std::tan((deg * 3.14159265358979323846f / 180.f) * 0.5f);
        }

        bool Capture_Original(uintptr_t cam, float& out_stored)
        {
            float cur_stored = Driver->Read<float>(cam + Offsets::Camera::FieldOfView);
            if (cur_stored > 0.05f && cur_stored < 5.0f)
            {
                out_stored = cur_stored;
                return true;
            }
            return false;
        }

        void Apply_Fov(uintptr_t cam, float desired_deg)
        {
            if (desired_deg < 30.f) desired_deg = 30.f;
            if (desired_deg > 120.f) desired_deg = 120.f;

            if (!fov_have_original)
            {
                fov_original_stored = Deg_To_Stored(70.f);
                fov_have_original = true;
            }

            if (cam != fov_last_camera)
            {
                fov_was_enabled = false;
                fov_last_camera = cam;
            }

            if (!fov_was_enabled)
            {
                float cur = 0.f;
                if (Capture_Original(cam, cur))
                {
                    fov_original_stored = cur;
                    fov_have_original = true;
                }
            }

            Driver->Write<float>(cam + Offsets::Camera::FieldOfView, Deg_To_Stored(desired_deg));
            fov_was_enabled = true;
        }

        void Apply_Zoom(uintptr_t cam, float target_deg)
        {
            if (target_deg < 5.0f) target_deg = 5.0f;
            if (target_deg > 60.0f) target_deg = 60.0f;

            if (cam != zoom_last_camera)
            {
                zoom_was_enabled = false;
                zoom_last_camera = cam;
            }

            if (!zoom_was_enabled)
            {
                float cur = 0.f;
                if (Capture_Original(cam, cur))
                {
                    zoom_original_stored = cur;
                    zoom_have_original = true;
                }
                else if (!zoom_have_original)
                {
                    zoom_original_stored = Deg_To_Stored(70.0f);
                    zoom_have_original = true;
                }
            }

            Driver->Write<float>(cam + Offsets::Camera::FieldOfView, Deg_To_Stored(target_deg));
            zoom_was_enabled = true;
        }

        void Restore_Camera(uintptr_t cam)
        {
            if (!cam)
                return;

            float restore = Deg_To_Stored(70.0f);
            if (zoom_have_original)
                restore = zoom_original_stored;
            else if (fov_have_original)
                restore = fov_original_stored;

            Driver->Write<float>(cam + Offsets::Camera::FieldOfView, restore);
        }
    }

    void RunService()
    {
        timeBeginPeriod(1);

        while (true)
        {

            bool zoom_want = Zoom_Want_Active();
            bool fov_want = Fov_Want_Active();
            Globals::Settings::Zoom_Key_Active.store(zoom_want);

            if (!Driver || !Driver->Get_Handle())
            {
                fov_was_enabled = false;
                zoom_was_enabled = false;
                Globals::Settings::Zoom_Key_Active.store(false);
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            uintptr_t cam = Globals::Camera.Address;

            // Zoom keybind takes priority while active (press again / release to unzoom).
            if (zoom_want && cam)
            {
                Apply_Zoom(cam, Globals::Settings::Zoom_Value);
                // FOV changer stays "armed" underneath; don't clear its original.
            }
            else if (fov_want && cam)
            {
                // Coming out of zoom into FOV: let FOV take over without restoring 70°.
                if (zoom_was_enabled)
                    zoom_was_enabled = false;
                Apply_Fov(cam, Globals::Settings::FOV_Value);
            }
            else
            {
                if ((zoom_was_enabled || fov_was_enabled) && cam)
                    Restore_Camera(cam);
                zoom_was_enabled = false;
                fov_was_enabled = false;
                fov_last_camera = 0;
                zoom_last_camera = 0;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        timeEndPeriod(1);
    }
}

#pragma optimize("", on)
