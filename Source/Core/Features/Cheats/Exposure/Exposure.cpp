#include "Exposure.h"
#include "Globals.hxx"
#include "Engine/Engine.h"
#include <Windows.h>
#include <chrono>
#include <cmath>
#include <thread>

#pragma optimize("", off)

namespace Exposure
{
    void RunService()
    {
        timeBeginPeriod(1);

        while (true)
        {

            if (Globals::Settings::Exposure_Enabled && Globals::Lighting.Address)
            {
                float value = Globals::Settings::Exposure_Value;
                if (!std::isfinite(value))
                    value = 0.f;
                if (value < -5.f) value = -5.f;
                if (value > 10.f) value = 10.f;

                SDK::Lighting::SetExposure(Globals::Lighting.Address, value);
                SDK::Renderview::InvalidateLighting();
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        timeEndPeriod(1);
    }
}

#pragma optimize("", on)
