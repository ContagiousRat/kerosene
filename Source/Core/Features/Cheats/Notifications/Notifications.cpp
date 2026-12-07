#include "Notifications.h"

#include <Windows.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#include "Globals.hxx"
#include "gui.h"
#include "gui_colors.h"
#include "Core/WebAuth/skStr.h"

#pragma optimize("", off)

namespace Notifications
{
namespace
{

void Push(const std::string& text)
{
    if (!Globals::Settings::Notify_Enabled || text.empty())
        return;
    float duration = Globals::Settings::Notify_Duration;
    if (!(duration > 0.5f))
        duration = 3.5f;
    if (duration > 20.f)
        duration = 20.f;
    const int pos = Globals::Settings::Notify_Position;
    const bool left = (pos == 1 || pos == 3);
    ui::add_notification_ex("A", text, ui::colors::main, duration, left, ui::colors::background_dark);
}

void OnDrop(const SDK::Player& player, float previous, float now)
{
    if (!Globals::Settings::Notify_Enabled)
        return;
    const float damage = previous - now;
    if (!(damage > 0.1f))
        return;

    const std::string name = !player.Name.empty() ? player.Name : XS("player");
    const bool dead = now <= 0.f;
    char buf[192]{};
    if (dead && Globals::Settings::Notify_Kill)
    {
        const std::string weapon = Globals::LocalPlayer.Tool_Name;
        if (!weapon.empty())
            std::snprintf(buf, sizeof(buf), XS("Killed %s with %s").c_str(), name.c_str(), weapon.c_str());
        else
            std::snprintf(buf, sizeof(buf), XS("Killed %s").c_str(), name.c_str());
        Push(buf);
        return;
    }
    if (!dead && Globals::Settings::Notify_Hit)
    {
        std::snprintf(buf, sizeof(buf), XS("Hit %s for %.0f dmg").c_str(), name.c_str(), damage);
        Push(buf);
    }
}

}

void RunService()
{

    std::unordered_map<std::uintptr_t, float> previous;
    std::uint64_t last_uid = 0;
    auto last_seen = std::chrono::steady_clock::now();

    while (true)
    {

        try
        {
            if (!Globals::Settings::Notify_Enabled || (!Globals::Settings::Notify_Hit && !Globals::Settings::Notify_Kill))
            {
                previous.clear();
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }

            const auto now_clock = std::chrono::steady_clock::now();
            const std::uint64_t aim = Globals::Aim_Target_UserID.load();
            if (aim != 0)
            {
                last_uid = aim;
                last_seen = now_clock;
            }
            const bool recent = last_uid != 0
                && std::chrono::duration<float>(now_clock - last_seen).count() < 1.5f;
            if (!aim && !recent)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
                continue;
            }

            const auto snapshot = Globals::Player_Cache.get();
            if (!snapshot)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
                continue;
            }

            const std::uint64_t want = aim ? aim : last_uid;
            std::unordered_set<std::uintptr_t> seen;
            for (const auto& player : *snapshot)
            {
                if (player.UserID != want)
                    continue;
                if (player.Local_Player)
                    continue;
                const std::uintptr_t key = player.Character.Address ? player.Character.Address : player.UserID;
                if (!key)
                    continue;
                seen.insert(key);

                float hp = player.Health;
                if (player.Humanoid.Address)
                    hp = SDK::Humanoid(player.Humanoid.Address).Get_Health();
                if (!std::isfinite(hp))
                    continue;

                auto it = previous.find(key);
                if (it == previous.end())
                {
                    previous[key] = hp;
                    continue;
                }
                if (hp < it->second)
                    OnDrop(player, it->second, hp);
                it->second = hp;
            }

            for (auto it = previous.begin(); it != previous.end();)
            {
                if (!seen.count(it->first))
                    it = previous.erase(it);
                else
                    ++it;
            }
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }

}
}

#pragma optimize("", on)
