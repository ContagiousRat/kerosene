#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "CounterBlox.h"

#include <Windows.h>
#include <atomic>
#include <chrono>
#include <thread>
#include <string>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "Core/WebAuth/skStr.h"
#include "Core/Features/Cheats/Arsenal/Arsenal.h"


#pragma optimize("", off)

namespace CounterBlox
{
namespace
{
    std::atomic<std::uint64_t> s_latched_game{ 0 };
    std::atomic<bool> s_detected{ false };

    bool Has_NoSpread_Tree()
    {
        if (!Globals::Datamodel.Address || !Driver)
        {
            return false;
        }

        SDK::Instance rs = Globals::Datamodel.Find_First_Child(XS("ReplicatedStorage").c_str());
        if (!rs.Address)
            rs = Globals::Datamodel.Find_First_Child_Of_Class(XS("ReplicatedStorage").c_str());
        if (!rs.Address)
        {
            return false;
        }

        SDK::Instance weapons = rs.Find_First_Child(XS("Weapons").c_str());
        if (!weapons.Address)
        {
            return false;
        }

        for (const SDK::Instance& weapon : weapons.Children())
        {
            if (!weapon.Address)
                continue;
            if (weapon.Find_First_Child(XS("Spread").c_str()).Address)
            {
                return true;
            }
        }
        return false;
    }

    bool Has_InfAmmo_Tree()
    {
        if (!Globals::Datamodel.Address || !Driver)
        {
            return false;
        }

        SDK::Instance ugc = Globals::Datamodel.Find_First_Child(XS("Ugc").c_str());
        if (!ugc.Address)
        {
            return false;
        }

        SDK::Instance rs = ugc.Find_First_Child(XS("ReplicatedStorage").c_str());
        if (!rs.Address)
        {
            return false;
        }

        SDK::Instance import_folder = rs.Find_First_Child(XS("Import").c_str());
        if (!import_folder.Address)
        {
            return false;
        }

        SDK::Instance guns = import_folder.Find_First_Child(XS("Guns").c_str());
        if (!guns.Address)
        {
            return false;
        }

        const bool ok = guns.Find_First_Child(XS("Weapons").c_str()).Address != 0;
        return ok;
    }

    std::uint64_t Read_Universe_Id()
    {
        if (!Globals::Datamodel.Address || !Driver)
        {
            return 0;
        }
        const std::uint64_t out = Driver->Read<std::uint64_t>(
            Globals::Datamodel.Address + Offsets::DataModel::GameId);
        return out;
    }

    void Refresh_Detection()
    {
        const std::uint64_t place = Globals::GameID;
        const std::uint64_t latched = s_latched_game.load(std::memory_order_relaxed);

        
        if (place == Arsenal::kPlaceId || latched == Arsenal::kPlaceId)
        {
            s_detected.store(false, std::memory_order_relaxed);
            return;
        }

        bool ok = (place == kPlaceId) || (latched == kPlaceId);

        if (!ok)
        {
            const std::uint64_t universe = Read_Universe_Id();
            if (universe == kUniverseId)
                ok = true;
        }

        
        if (!ok && Globals::Datamodel.Address)
            ok = Has_InfAmmo_Tree();

        s_detected.store(ok, std::memory_order_relaxed);
    }

    void Apply_NoSpread()
    {
        if (!Globals::Datamodel.Address || !Driver)
        {
            return;
        }

        SDK::Instance rs = Globals::Datamodel.Find_First_Child(XS("ReplicatedStorage").c_str());
        if (!rs.Address)
            rs = Globals::Datamodel.Find_First_Child_Of_Class(XS("ReplicatedStorage").c_str());
        if (!rs.Address)
        {
            return;
        }

        SDK::Instance weapons = rs.Find_First_Child(XS("Weapons").c_str());
        if (!weapons.Address)
        {
            return;
        }

        const float amount = Globals::Settings::CB_SpreadAmount;
        for (const SDK::Instance& weapon : weapons.Children())
        {
            if (!weapon.Address)
                continue;

            SDK::Instance spread = weapon.Find_First_Child(XS("Spread").c_str());
            if (!spread.Address)
                continue;

            for (const SDK::Instance& state : spread.Children())
            {
                if (!state.Address)
                    continue;

                const std::string cls = state.Class();
                if (cls == XS("NumberValue").c_str() || cls == XS("FloatValue").c_str())
                    Driver->Write<double>(state.Address + Offsets::Misc::Value, static_cast<double>(amount));
            }
        }
    }

    void Apply_InfAmmo()
    {
        if (!Globals::Datamodel.Address || !Driver)
        {
            return;
        }

        SDK::Instance ugc = Globals::Datamodel.Find_First_Child(XS("Ugc").c_str());
        if (!ugc.Address)
        {
            return;
        }

        SDK::Instance rs = ugc.Find_First_Child(XS("ReplicatedStorage").c_str());
        if (!rs.Address)
        {
            return;
        }

        SDK::Instance import_folder = rs.Find_First_Child(XS("Import").c_str());
        if (!import_folder.Address)
        {
            return;
        }

        SDK::Instance guns = import_folder.Find_First_Child(XS("Guns").c_str());
        if (!guns.Address)
        {
            return;
        }

        SDK::Instance weapons = guns.Find_First_Child(XS("Weapons").c_str());
        if (!weapons.Address)
        {
            return;
        }

        const int ammo = Globals::Settings::CB_AmmoValue;
        for (const SDK::Instance& weapon : weapons.Children())
        {
            if (!weapon.Address)
                continue;

            SDK::Instance ammo_v = weapon.Find_First_Child(XS("Ammo").c_str());
            if (!ammo_v.Address)
                continue;

            Driver->Write<int>(ammo_v.Address + Offsets::Misc::Value, ammo);
        }
    }
}

bool IsCounterBlox()
{
    const std::uint64_t place = Globals::GameID;
    const std::uint64_t latched = s_latched_game.load(std::memory_order_relaxed);

    
    if (place == Arsenal::kPlaceId || latched == Arsenal::kPlaceId)
    {
        s_detected.store(false, std::memory_order_relaxed);
        return false;
    }

    if (place == kPlaceId || latched == kPlaceId)
    {
        s_detected.store(true, std::memory_order_relaxed);
        return true;
    }

    
    if (Read_Universe_Id() == kUniverseId)
    {
        s_detected.store(true, std::memory_order_relaxed);
        return true;
    }

    const bool ok = s_detected.load(std::memory_order_relaxed);
    return ok;
}

void NotifyPlace(std::uint64_t placeId)
{
    s_latched_game.store(placeId, std::memory_order_relaxed);
    if (placeId == Arsenal::kPlaceId || placeId == 0)
        s_detected.store(false, std::memory_order_relaxed);
    else if (placeId == kPlaceId)
        s_detected.store(true, std::memory_order_relaxed);
    else
        s_detected.store(false, std::memory_order_relaxed);
}

void RunService()
{
    while (true)
    {

        try
        {
            const std::uint64_t id = Globals::GameID;
            if (id != s_latched_game.load(std::memory_order_relaxed))
                s_latched_game.store(id, std::memory_order_relaxed);

            Refresh_Detection();

            if (!IsCounterBlox())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                continue;
            }

            if (Globals::Settings::CB_NoSpread)
                Apply_NoSpread();
            if (Globals::Settings::CB_InfiniteAmmo)
                Apply_InfAmmo();
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}
}

#pragma optimize("", on)
