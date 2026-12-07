#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "HipHeight.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <cstdint>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace HipHeight
{
namespace
{
    std::uint64_t Resolve_Humanoid()
    {
        if (Globals::LocalPlayer.Humanoid.Address)
        {
            const std::uint64_t out = Globals::LocalPlayer.Humanoid.Address;
            return out;
        }

        const std::uint64_t character = Globals::LocalPlayer.Character.Address;
        if (!character)
        {
            return 0;
        }

        SDK::Instance inst(character);
        SDK::Instance h = inst.Find_First_Child_Of_Class(XS("Humanoid").c_str());
        if (!h.Address)
            h = inst.Find_First_Child(XS("Humanoid").c_str());
        return h.Address;
    }
}

void RunService()
{
    while (true)
    {

        try
        {
            if (!Globals::Settings::HipHeight_Enabled)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if (!Driver || !Driver->Get_Handle() || !Globals::Datamodel.Address)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            const std::uint64_t humanoid = Resolve_Humanoid();
            if (!humanoid)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }

            const float height = Globals::Settings::HipHeight_Value;
            Driver->Write<float>(humanoid + Offsets::Humanoid::HipHeight, height);

            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
        catch (...)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}
}

#pragma optimize("", on)
