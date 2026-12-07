#include "Fog.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"

#pragma optimize("", off)

namespace Fog
{
    void RunService()
    {

        bool has_original = false;
        float orig_start = 0.f;
        float orig_end = 1000.f;
        SDK::Vector3 orig_color{};
        float rainbow_time = 0.f;

        while (true)
        {

            if (!Driver || !Driver->Get_Handle() || !Globals::Lighting.Address)
            {
                has_original = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                continue;
            }

            const std::uintptr_t lighting = Globals::Lighting.Address;

            if (!Globals::Visuals::Fog)
            {
                if (has_original)
                {
                    Driver->Write<float>(lighting + Offsets::Lighting::FogStart, orig_start);
                    Driver->Write<float>(lighting + Offsets::Lighting::FogEnd, orig_end);
                    Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::FogColor, orig_color);
                    SDK::Renderview::InvalidateLighting();
                    has_original = false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if (!has_original)
            {
                orig_start = Driver->Read<float>(lighting + Offsets::Lighting::FogStart);
                orig_end = Driver->Read<float>(lighting + Offsets::Lighting::FogEnd);
                orig_color = Driver->Read<SDK::Vector3>(lighting + Offsets::Lighting::FogColor);
                has_original = true;
            }

            Driver->Write<float>(lighting + Offsets::Lighting::FogStart, Globals::Visuals::Fog_Start);
            Driver->Write<float>(lighting + Offsets::Lighting::FogEnd, Globals::Visuals::Fog_End);

            SDK::Vector3 fog_color_vec{};

            if (Globals::Visuals::Fog_Rainbow)
            {
                rainbow_time += Globals::Visuals::Fog_Rainbow_Speed * 0.01f;
                if (rainbow_time > 1.f)
                    rainbow_time -= 1.f;

                const float hue = rainbow_time * 360.f;
                const float h = hue / 60.f;
                const int i = (int)h;
                const float f = h - (float)i;
                const float p = 0.f;
                const float q = 1.f - f;
                const float t = f;

                switch (i % 6)
                {
                case 0: fog_color_vec = SDK::Vector3(1.f, t, p); break;
                case 1: fog_color_vec = SDK::Vector3(q, 1.f, p); break;
                case 2: fog_color_vec = SDK::Vector3(p, 1.f, t); break;
                case 3: fog_color_vec = SDK::Vector3(p, q, 1.f); break;
                case 4: fog_color_vec = SDK::Vector3(t, p, 1.f); break;
                case 5: fog_color_vec = SDK::Vector3(1.f, p, q); break;
                default: fog_color_vec = SDK::Vector3(1.f, 0.f, 0.f); break;
                }
            }
            else if (Globals::Visuals::Colors::Fog[0] >= 0.f &&
                     Globals::Visuals::Colors::Fog[1] >= 0.f &&
                     Globals::Visuals::Colors::Fog[2] >= 0.f)
            {
                fog_color_vec = SDK::Vector3(
                    Globals::Visuals::Colors::Fog[0],
                    Globals::Visuals::Colors::Fog[1],
                    Globals::Visuals::Colors::Fog[2]);
            }
            else
            {
                fog_color_vec = SDK::Vector3(0.5f, 0.5f, 0.5f);
            }

            if (Globals::Visuals::Fog_Glow)
            {
                const SDK::Vector3 glow_color(
                    Globals::Visuals::Colors::Fog_Glow[0],
                    Globals::Visuals::Colors::Fog_Glow[1],
                    Globals::Visuals::Colors::Fog_Glow[2]);

                const float glow_strength = Globals::Visuals::Fog_Glow_Intensity * 0.8f;

                fog_color_vec.x = fog_color_vec.x * (1.f - glow_strength) + glow_color.x * glow_strength;
                fog_color_vec.y = fog_color_vec.y * (1.f - glow_strength) + glow_color.y * glow_strength;
                fog_color_vec.z = fog_color_vec.z * (1.f - glow_strength) + glow_color.z * glow_strength;

                const float glow_brightness = 1.f + (Globals::Visuals::Fog_Glow_Intensity * 2.5f);
                const float max_component = (std::max)({ fog_color_vec.x, fog_color_vec.y, fog_color_vec.z });
                if (max_component > 0.001f)
                {
                    fog_color_vec.x = (std::min)(1.f, fog_color_vec.x * glow_brightness);
                    fog_color_vec.y = (std::min)(1.f, fog_color_vec.y * glow_brightness);
                    fog_color_vec.z = (std::min)(1.f, fog_color_vec.z * glow_brightness);

                    if (Globals::Visuals::Fog_Glow_Intensity > 2.f)
                    {
                        const float white_boost = (Globals::Visuals::Fog_Glow_Intensity - 2.f) * 0.3f;
                        fog_color_vec.x = (std::min)(1.f, fog_color_vec.x + (1.f - fog_color_vec.x) * white_boost);
                        fog_color_vec.y = (std::min)(1.f, fog_color_vec.y + (1.f - fog_color_vec.y) * white_boost);
                        fog_color_vec.z = (std::min)(1.f, fog_color_vec.z + (1.f - fog_color_vec.z) * white_boost);
                    }
                }

                const float original_fog_end = Globals::Visuals::Fog_End;
                const float glow_fog_adjustment =
                    original_fog_end * (0.15f * Globals::Visuals::Fog_Glow_Intensity / 5.f);
                Driver->Write<float>(lighting + Offsets::Lighting::FogEnd,
                    original_fog_end - glow_fog_adjustment);
            }
            else
            {
                Driver->Write<float>(lighting + Offsets::Lighting::FogEnd, Globals::Visuals::Fog_End);
            }

            Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::FogColor, fog_color_vec);
            SDK::Renderview::InvalidateLighting();

            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }

    }
}

#pragma optimize("", on)
