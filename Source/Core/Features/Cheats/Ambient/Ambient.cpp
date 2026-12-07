#include "Ambient.h"
#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

#pragma optimize("", off)

namespace Ambient
{
    static void ApplyClockTime(uintptr_t lighting, float t)
    {
        if (!std::isfinite(t))
            t = 14.f;
        t = (std::max)(0.f, (std::min)(24.f, t));

        
        Driver->Write<float>(lighting + Offsets::Lighting::ClockTime, t);

        constexpr float PI = 3.14159265358979323846f;
        const float sun_angle = (t / 24.0f - 0.25f) * 2.0f * PI;
        const float sun_y = std::sin(sun_angle);
        const float sun_xz = -std::cos(sun_angle);
        
        const SDK::Vector3 sun_pos{ sun_xz, sun_y, 0.f };
        const SDK::Vector3 moon_pos{ -sun_xz, -sun_y, 0.f };

        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::SunPosition, sun_pos);
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::MoonPosition, moon_pos);
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::LightDirection, sun_pos);

        const float h = sun_y;
        SDK::Vector3 grad_top{};
        SDK::Vector3 grad_bot{};
        SDK::Vector3 outdoor{};
        SDK::Vector3 ambient{};
        SDK::Vector3 light_col{};
        float brightness = 1.5f;

        if (h > 0.15f)
        {
            
            grad_top = { 0.35f, 0.65f, 0.95f };
            grad_bot = { 0.75f, 0.85f, 0.95f };
            outdoor = { 0.70f, 0.70f, 0.72f };
            ambient = { 0.55f, 0.55f, 0.58f };
            light_col = { 1.f, 0.96f, 0.90f };
            brightness = 2.0f + h * 0.5f;
        }
        else if (h > 0.0f)
        {
            
            const float st = h / 0.15f;
            grad_top = { 0.15f + st * 0.2f, 0.15f + st * 0.5f, 0.25f + st * 0.7f };
            grad_bot = { 0.95f, 0.45f + st * 0.4f, 0.25f + st * 0.7f };
            outdoor = { 0.55f + st * 0.15f, 0.35f + st * 0.35f, 0.30f + st * 0.40f };
            ambient = { 0.40f + st * 0.15f, 0.28f + st * 0.25f, 0.25f + st * 0.30f };
            light_col = { 1.f, 0.55f + st * 0.40f, 0.35f + st * 0.50f };
            brightness = 1.2f + st * 0.8f;
        }
        else
        {
            
            float nt = (-h) / 0.3f;
            if (nt > 1.0f) nt = 1.0f;
            const float inv = 1.0f - nt;
            grad_top = { 0.05f + inv * 0.1f, 0.05f + inv * 0.1f, 0.12f + inv * 0.13f };
            grad_bot = { 0.08f + inv * 0.07f, 0.08f + inv * 0.07f, 0.15f + inv * 0.1f };
            outdoor = { 0.12f + inv * 0.20f, 0.12f + inv * 0.20f, 0.18f + inv * 0.22f };
            ambient = { 0.08f + inv * 0.15f, 0.08f + inv * 0.15f, 0.12f + inv * 0.18f };
            light_col = { 0.55f, 0.60f, 0.85f };
            brightness = 0.35f + inv * 0.9f;
        }

        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::GradientTop, grad_top);
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::GradientBottom, grad_bot);
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::OutdoorAmbient, outdoor);
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::Ambient, ambient);
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::ColorShift_Top, ambient);
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::ColorShift_Bottom, outdoor);
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::LightColor, light_col);
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::FogColor, grad_bot);
        Driver->Write<float>(lighting + Offsets::Lighting::Brightness, brightness);

        SDK::Renderview::InvalidateLighting();
        SDK::Renderview::ValidateSkybox();
    }

    void RunService()
    {
        timeBeginPeriod(1);

        bool has_ambient_orig = false;
        SDK::Vector3 orig_ambient{};
        SDK::Vector3 orig_outdoor{};
        float orig_brightness = 1.f;
        float orig_diffuse = 1.f;
        float orig_specular = 1.f;
        float orig_exposure = 0.f;

        bool has_clock_orig = false;
        float orig_clock = 14.f;
        SDK::Vector3 orig_sun{};
        SDK::Vector3 orig_moon{};
        SDK::Vector3 orig_light_dir{};
        SDK::Vector3 orig_grad_top{};
        SDK::Vector3 orig_grad_bot{};
        SDK::Vector3 orig_ambient_clock{};
        SDK::Vector3 orig_outdoor_clock{};
        SDK::Vector3 orig_shift_top{};
        SDK::Vector3 orig_shift_bot{};
        SDK::Vector3 orig_light_col{};
        SDK::Vector3 orig_fog{};
        float orig_clock_brightness = 1.f;

        while (true)
        {

            if (!Driver || !Driver->Get_Handle())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const uintptr_t lighting = Globals::Lighting.Address;
            if (!lighting)
            {
                has_ambient_orig = false;
                has_clock_orig = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
                continue;
            }

            // InvalidateLighting no-ops when LightingValid/SkyValid are still 0 — safe to apply.
            const bool ambient_on = Globals::Settings::Ambient_Enabled;
            const bool clock_on = Globals::Settings::ClockTime_Enabled;

            
            if (clock_on)
            {
                if (!has_clock_orig)
                {
                    orig_clock = Driver->Read<float>(lighting + Offsets::Lighting::ClockTime);
                    orig_sun = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::SunPosition);
                    orig_moon = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::MoonPosition);
                    orig_light_dir = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::LightDirection);
                    orig_grad_top = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::GradientTop);
                    orig_grad_bot = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::GradientBottom);
                    orig_ambient_clock = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::Ambient);
                    orig_outdoor_clock = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::OutdoorAmbient);
                    orig_shift_top = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::ColorShift_Top);
                    orig_shift_bot = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::ColorShift_Bottom);
                    orig_light_col = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::LightColor);
                    orig_fog = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::FogColor);
                    orig_clock_brightness = Driver->Read<float>(lighting + Offsets::Lighting::Brightness);
                    has_clock_orig = true;
                }

                ApplyClockTime(lighting, Globals::Settings::ClockTime_Value);
            }
            else if (has_clock_orig)
            {
                Driver->Write<float>(lighting + Offsets::Lighting::ClockTime, orig_clock);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::SunPosition, orig_sun);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::MoonPosition, orig_moon);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::LightDirection, orig_light_dir);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::GradientTop, orig_grad_top);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::GradientBottom, orig_grad_bot);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::LightColor, orig_light_col);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::FogColor, orig_fog);
                if (!ambient_on)
                {
                    Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::Ambient, orig_ambient_clock);
                    Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::OutdoorAmbient, orig_outdoor_clock);
                    Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::ColorShift_Top, orig_shift_top);
                    Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::ColorShift_Bottom, orig_shift_bot);
                    Driver->Write<float>(lighting + Offsets::Lighting::Brightness, orig_clock_brightness);
                }
                SDK::Renderview::InvalidateLighting();
                SDK::Renderview::ValidateSkybox();
                has_clock_orig = false;
            }

            
            if (ambient_on)
            {
                if (!has_ambient_orig)
                {
                    orig_ambient = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::Ambient);
                    orig_outdoor = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::OutdoorAmbient);
                    orig_brightness = Driver->Read<float>(lighting + Offsets::Lighting::Brightness);
                    orig_diffuse = Driver->Read<float>(lighting + Offsets::Lighting::EnvironmentDiffuseScale);
                    orig_specular = Driver->Read<float>(lighting + Offsets::Lighting::EnvironmentSpecularScale);
                    orig_exposure = Driver->Read<float>(lighting + Offsets::Lighting::ExposureCompensation);
                    has_ambient_orig = true;
                }

                float brightness = Globals::Settings::Ambient_Brightness;
                if (!std::isfinite(brightness))
                    brightness = 1.f;
                brightness = (std::max)(0.f, (std::min)(10.f, brightness));

                
                const SDK::Vector3 ambient{
                    Globals::Settings::Ambient_Color[0] * brightness,
                    Globals::Settings::Ambient_Color[1] * brightness,
                    Globals::Settings::Ambient_Color[2] * brightness
                };
                const SDK::Vector3 outdoor{
                    Globals::Settings::Outdoor_Ambient_Color[0] * brightness,
                    Globals::Settings::Outdoor_Ambient_Color[1] * brightness,
                    Globals::Settings::Outdoor_Ambient_Color[2] * brightness
                };

                
                float exposure = (brightness - 1.f) * 1.75f;
                exposure = (std::max)(-5.f, (std::min)(5.f, exposure));

                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::Ambient, ambient);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::OutdoorAmbient, outdoor);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::ColorShift_Top, ambient);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::ColorShift_Bottom, outdoor);
                Driver->Write<float>(lighting + Offsets::Lighting::Brightness, brightness);
                Driver->Write<float>(lighting + Offsets::Lighting::EnvironmentDiffuseScale, brightness);
                Driver->Write<float>(lighting + Offsets::Lighting::EnvironmentSpecularScale,
                    (std::max)(0.f, (std::min)(5.f, brightness * 0.65f)));
                if (!Globals::Settings::Exposure_Enabled)
                    Driver->Write<float>(lighting + Offsets::Lighting::ExposureCompensation, exposure);
                SDK::Renderview::InvalidateLighting();
            }
            else if (has_ambient_orig)
            {
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::Ambient, orig_ambient);
                Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::OutdoorAmbient, orig_outdoor);
                Driver->Write<float>(lighting + Offsets::Lighting::Brightness, orig_brightness);
                Driver->Write<float>(lighting + Offsets::Lighting::EnvironmentDiffuseScale, orig_diffuse);
                Driver->Write<float>(lighting + Offsets::Lighting::EnvironmentSpecularScale, orig_specular);
                if (!Globals::Settings::Exposure_Enabled)
                    Driver->Write<float>(lighting + Offsets::Lighting::ExposureCompensation, orig_exposure);
                SDK::Renderview::InvalidateLighting();
                has_ambient_orig = false;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(clock_on || ambient_on ? 2 : 40));
        }

        timeEndPeriod(1);
    }
}

#pragma optimize("", on)
