#include "Shadows.h"
#include "Core/WebAuth/skStr.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"

#pragma optimize("", off)

namespace Shadows
{
    static std::uintptr_t Resolve_Lighting()
    {
        if (Globals::Lighting.Address)
            return Globals::Lighting.Address;
        if (!Globals::Datamodel.Address)
            return 0;
        const auto light = Globals::Datamodel.Find_First_Child_Of_Class(XS("Lighting").c_str());
        if (light.Address)
            Globals::Lighting = SDK::Lighting(light.Address);
        return Globals::Lighting.Address;
    }

    void RunService()
    {
        bool has_original = false;
        std::uint8_t original = 1;
        float orig_softness = 0.5f;

        while (true)
        {

            if (!Driver || !Driver->Get_Handle())
            {
                has_original = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                continue;
            }

            const std::uintptr_t lighting = Resolve_Lighting();
            if (!lighting)
            {
                has_original = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                continue;
            }

            if (!Globals::Settings::Disable_Shadows)
            {
                if (has_original)
                {
                    Driver->Write<std::uint8_t>(lighting + Offsets::Lighting::GlobalShadows, original);
                    Driver->Write<float>(lighting + Offsets::Lighting::ShadowSoftness, orig_softness);
                    SDK::Renderview::InvalidateLighting();
                    has_original = false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if (!has_original)
            {
                original = Driver->Read<std::uint8_t>(lighting + Offsets::Lighting::GlobalShadows);
                orig_softness = Driver->Read<float>(lighting + Offsets::Lighting::ShadowSoftness);
                has_original = true;
            }

            
            Driver->Write<std::uint8_t>(lighting + Offsets::Lighting::GlobalShadows, 0);
            Driver->Write<float>(lighting + Offsets::Lighting::ShadowSoftness, 0.f);

            
            const float clock = Driver->Read<float>(lighting + Offsets::Lighting::ClockTime);
            if (std::isfinite(clock))
                Driver->Write<float>(lighting + Offsets::Lighting::ClockTime, clock);

            SDK::Renderview::InvalidateLighting();
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    }
}

#pragma optimize("", on)
