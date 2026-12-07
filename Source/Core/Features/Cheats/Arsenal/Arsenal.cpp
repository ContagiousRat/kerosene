#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Arsenal.h"

#include <Windows.h>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>
#include <string>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "Core/WebAuth/skStr.h"
#include "Core/Features/Cheats/CounterBlox/CounterBlox.h"


#pragma optimize("", off)

namespace Arsenal
{
namespace
{
    std::atomic<std::uint64_t> s_latched_game{ 0 };

    std::vector<std::uint64_t> s_fire_rate;
    std::vector<std::uint64_t> s_recoil;
    std::vector<std::uint64_t> s_auto;
    std::uint64_t s_curse_addr = 0;
    bool s_was_infinite = false;
    int s_scan_tick = 100;

    void Clear_Caches()
    {
        s_fire_rate.clear();
        s_recoil.clear();
        s_auto.clear();
        s_curse_addr = 0;
    }

    void Rescan_Weapons()
    {
        Clear_Caches();
        if (!Globals::Datamodel.Address || !Driver)
            return;

        SDK::Instance rs = Globals::Datamodel.Find_First_Child_Of_Class(XS("ReplicatedStorage").c_str());
        if (!rs.Address)
            rs = Globals::Datamodel.Find_First_Child(XS("ReplicatedStorage").c_str());
        if (!rs.Address)
            return;

        SDK::Instance weapons = rs.Find_First_Child(XS("Weapons").c_str());
        if (weapons.Address)
        {
            for (const SDK::Instance& weapon : weapons.Children())
            {
                if (!weapon.Address)
                    continue;
                const SDK::Instance fire = weapon.Find_First_Child(XS("FireRate").c_str());
                if (fire.Address)
                    s_fire_rate.push_back(fire.Address);
                const SDK::Instance recoil = weapon.Find_First_Child(XS("RecoilControl").c_str());
                if (recoil.Address)
                    s_recoil.push_back(recoil.Address);
                const SDK::Instance auto_v = weapon.Find_First_Child(XS("Auto").c_str());
                if (auto_v.Address)
                    s_auto.push_back(auto_v.Address);
            }
        }

        SDK::Instance wkspc = rs.Find_First_Child(XS("wkspc").c_str());
        if (wkspc.Address)
        {
            const SDK::Instance curse = wkspc.Find_First_Child(XS("CurrentCurse").c_str());
            if (curse.Address)
                s_curse_addr = curse.Address;
        }
    }
}

bool IsArsenal()
{
    const std::uint64_t latched = s_latched_game.load(std::memory_order_relaxed);
    const std::uint64_t live = Globals::GameID;

    
    if (live == CounterBlox::kPlaceId || latched == CounterBlox::kPlaceId)
    {
        return false;
    }

    const bool ok = latched == kPlaceId || live == kPlaceId;
    return ok;
}

void NotifyPlace(std::uint64_t placeId)
{
    s_latched_game.store(placeId, std::memory_order_relaxed);
}

void RunService()
{
    while (true)
    {

        const std::uint64_t id = Globals::GameID;
        
        if (id != s_latched_game.load(std::memory_order_relaxed))
            s_latched_game.store(id, std::memory_order_relaxed);

        const bool any =
            IsArsenal() &&
            (Globals::Settings::Arsenal_FastFire ||
             Globals::Settings::Arsenal_NoRecoil ||
             Globals::Settings::Arsenal_AllAuto ||
             Globals::Settings::Arsenal_InfiniteAmmo ||
             s_was_infinite);

        if (!any)
        {
            if (s_was_infinite && s_curse_addr && Driver)
                Driver->Write_String(s_curse_addr + Offsets::Misc::Value, std::string());
            Clear_Caches();
            s_was_infinite = false;
            s_scan_tick = 100;
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            continue;
        }

        if (++s_scan_tick >= 100)
        {
            s_scan_tick = 0;
            Rescan_Weapons();
        }

        if (Globals::Settings::Arsenal_FastFire)
        {
            for (std::uint64_t addr : s_fire_rate)
                Driver->Write<double>(addr + Offsets::Misc::Value, 0.01);
        }

        if (Globals::Settings::Arsenal_NoRecoil)
        {
            for (std::uint64_t addr : s_recoil)
                Driver->Write<double>(addr + Offsets::Misc::Value, 0.0);
        }

        if (Globals::Settings::Arsenal_AllAuto)
        {
            for (std::uint64_t addr : s_auto)
                Driver->Write<bool>(addr + Offsets::Misc::Value, true);
        }

        if (Globals::Settings::Arsenal_InfiniteAmmo && s_curse_addr)
        {
            s_was_infinite = true;
            Driver->Write_String(s_curse_addr + Offsets::Misc::Value, XS("Infinite Ammo").c_str());
        }
        else if (!Globals::Settings::Arsenal_InfiniteAmmo && s_was_infinite && s_curse_addr)
        {
            s_was_infinite = false;
            Driver->Write_String(s_curse_addr + Offsets::Misc::Value, std::string());
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}
}

#pragma optimize("", on)
