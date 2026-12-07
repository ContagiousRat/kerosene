#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Bloxstrike
{
    // https://www.roblox.com/games/114234929420007/BloxStrike
    constexpr std::uint64_t kPlaceId = 114234929420007ULL;

    bool IsBloxstrike();
    void NotifyPlace(std::uint64_t placeId);

    void RunService();

    // UI helpers — scan ReplicatedStorage.Assets.Skins
    void Get_Weapons(std::vector<std::string>& out);
    void Get_Skins(const std::string& weapon, std::vector<std::string>& out);
    void Get_Wears(const std::string& weapon, const std::string& skin, std::vector<std::string>& out);

    void Request_Rescan();
    void Request_Apply();   // apply selected skin to current viewmodel
    void Request_Reapply(); // force re-apply even if already applied
}
