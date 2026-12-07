// Ported from baserobloxexternal claudeai exploits/korblox
#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Korblox.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <cstdint>
#include <string>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "features/lua/vm/InstanceCreate.h"

#pragma optimize("", off)

namespace Korblox
{
namespace
{
    void Write_MeshId(std::uint64_t part, const std::string& mesh)
    {
        if (!part || mesh.empty() || !Driver || !Driver->Get_Handle())
            return;

        const std::uint64_t addr = part + Offsets::MeshPart::MeshId;

        // Prefer Content-aware write (handles heap alloc via CallGate).
        if (Cheat::Features::InstanceCreate::SetContent(addr, mesh.c_str()))
            return;

        // Fallback: reuse existing heap buffer when capacity allows (base write_string).
        const auto str = Driver->Read<RbxString>(addr);
        const std::int64_t cur_len = static_cast<std::int64_t>(str.Length);
        const std::int64_t new_len = static_cast<std::int64_t>(mesh.size());
        if (new_len >= 16)
        {
            if (cur_len < 16)
                return;
            if (new_len > static_cast<std::int64_t>(str.Capacity))
                return;
        }
        Driver->Write_String(addr, mesh);
    }
}

void RunService()
{

    std::uint64_t last_character = 0;
    static const std::string k_mesh =
        XS("https://assetdelivery.roblox.com/v1/asset/?id=9598310133");

    while (true)
    {

        try
        {
            if (!Globals::Datamodel.Address)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(85));
                continue;
            }

            if (!Globals::Settings::Korblox_Enabled)
            {
                last_character = 0;
                std::this_thread::sleep_for(std::chrono::milliseconds(85));
                continue;
            }

            if (!Driver || !Driver->Get_Handle())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const std::uint64_t character = Globals::LocalPlayer.Character.Address;
            if (!character)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(85));
                continue;
            }

            if (character != last_character)
                last_character = character;

            SDK::Instance character_inst(character);

            SDK::Instance right_foot = Globals::LocalPlayer.RightFoot.Address
                ? Globals::LocalPlayer.RightFoot
                : character_inst.Find_First_Child(XS("RightFoot").c_str());
            SDK::Instance right_lower_leg = Globals::LocalPlayer.RightLowerLeg.Address
                ? Globals::LocalPlayer.RightLowerLeg
                : character_inst.Find_First_Child(XS("RightLowerLeg").c_str());
            SDK::Instance right_upper_leg = Globals::LocalPlayer.RightUpperLeg.Address
                ? Globals::LocalPlayer.RightUpperLeg
                : character_inst.Find_First_Child(XS("RightUpperLeg").c_str());

            if (right_foot.Address)
                Driver->Write<float>(right_foot.Address + Offsets::BasePart::Transparency, 1.0f);

            if (right_lower_leg.Address)
                Driver->Write<float>(right_lower_leg.Address + Offsets::BasePart::Transparency, 1.0f);

            if (right_upper_leg.Address)
                Write_MeshId(right_upper_leg.Address, k_mesh);
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(85));
    }

}
}

#pragma optimize("", on)
