// Ported from baserobloxexternal claudeai exploits/antiafk
#include "AntiAFK.h"

#include <Windows.h>
#include <chrono>
#include <cstdint>
#include <thread>

#include "Globals.hxx"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"

#pragma optimize("", off)

namespace AntiAFK
{
void RunService()
{

    bool used = false;

    while (true)
    {

        try
        {
            if (!Driver || !Driver->Get_Handle() || !Driver->Get_Module())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            const bool was = Globals::Settings::AntiAFK_Enabled;

            if (was != used)
            {
                const std::uint64_t base = Driver->Get_Module();
                if (base != 0)
                {
                    if (was)
                    {
                        Driver->Write<float>(
                            base + Offsets::FFlag::PartyPlayerInactivityTimeoutInSeconds, 86400.0f);
                        Driver->Write<bool>(
                            base + Offsets::FFlag::DebugDisableTimeoutDisconnect, true);
                    }
                    else
                    {
                        Driver->Write<float>(
                            base + Offsets::FFlag::PartyPlayerInactivityTimeoutInSeconds, 1200.0f);
                        Driver->Write<bool>(
                            base + Offsets::FFlag::DebugDisableTimeoutDisconnect, false);
                    }
                }

                used = was;
            }
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

}
}

#pragma optimize("", on)
