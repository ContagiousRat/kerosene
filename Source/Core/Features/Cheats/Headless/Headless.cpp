#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Headless.h"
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

namespace Headless
{
namespace
{
    std::uint64_t Resolve_Head()
    {
        if (Globals::LocalPlayer.Head.Address)
        {
            const std::uint64_t out = Globals::LocalPlayer.Head.Address;
            return out;
        }
        const std::uint64_t character = Globals::LocalPlayer.Character.Address;
        if (!character)
        {
            return 0;
        }
        SDK::Instance inst(character);
        SDK::Instance head = inst.Find_First_Child(XS("Head").c_str());
        return head.Address;
    }
}

void RunService()
{
    while (true)
    {

        Globals::Settings::Head_Transparency_Enabled = true;

        try
        {
            if (!Globals::Settings::Headless_Enabled)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if (!Driver || !Driver->Get_Handle())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const std::uint64_t head = Resolve_Head();
            if (!head)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if (Globals::Settings::Headless_Enabled)
            {
                const std::uint64_t prim = Driver->Read<std::uint64_t>(head + Offsets::BasePart::Primitive);
                if (prim)
                {
                    const SDK::Vector3 zero_size{ 0.f, 0.f, 0.f };
                    Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Size, zero_size);
                }
            }

            if (Globals::Settings::Headless_Enabled && Globals::Settings::Head_Transparency_Enabled)
                Driver->Write<float>(head + Offsets::BasePart::Transparency, 1.0f);
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}
}

#pragma optimize("", on)
