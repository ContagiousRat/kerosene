#include "AntiStomp.h"

#include <Windows.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>

#include "Globals.hxx"
#include "Engine/Offsets/Offsets.h"
#include "Driver/Driver.h"
#include "Core/WebAuth/skStr.h"

#pragma optimize("", off)

namespace AntiStomp
{
void RunService()
{

    while (true)
    {

        try
        {
            if (!Globals::Settings::AntiStomp || !Driver || !Driver->Get_Handle())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
                continue;
            }

            const std::uint64_t character = Globals::LocalPlayer.Character.Address;
            const std::uint64_t humanoid = Globals::LocalPlayer.Humanoid.Address;
            if (!character || !humanoid)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
                continue;
            }

            SDK::Instance effects = SDK::Instance(character).Find_First_Child(XS("BodyEffects").c_str());
            if (!effects.Address)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
                continue;
            }

            SDK::Instance ko = effects.Find_First_Child(XS("K.O").c_str());
            if (!ko.Address)
                ko = effects.Find_First_Child(XS("Knocked").c_str());
            const SDK::Instance dead = effects.Find_First_Child(XS("Dead").c_str());
            const SDK::Instance sdeath = effects.Find_First_Child(XS("SDeath").c_str());

            const bool ko_on = ko.Address
                && Driver->Read<std::uint8_t>(ko.Address + Offsets::Misc::Value) != 0;
            const float health = SDK::Humanoid(humanoid).Get_Health();
            if (ko_on || (std::isfinite(health) && health <= 0.f))
            {
                if (dead.Address)
                    Driver->Write<std::uint8_t>(dead.Address + Offsets::Misc::Value, 1);
                if (sdeath.Address)
                    Driver->Write<std::uint8_t>(sdeath.Address + Offsets::Misc::Value, 0);
                if (ko.Address)
                    Driver->Write<std::uint8_t>(ko.Address + Offsets::Misc::Value, 1);
                Driver->Write<float>(humanoid + Offsets::Humanoid::Health, 0.f);
            }
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

}
}

#pragma optimize("", on)
