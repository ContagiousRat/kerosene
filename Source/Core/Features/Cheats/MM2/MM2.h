#pragma once

#include <cstdint>
#include <string>

namespace MM2
{
    
    constexpr std::uint64_t kPlaceId = 142823291ULL;

    enum class Role : int
    {
        Innocent = 0,
        Murderer = 1,
        Sheriff = 2,
    };

    
    bool IsMM2();

    
    void NotifyPlace(std::uint64_t placeId);

    
    Role GetRole(std::uint64_t userId);

    
    
    Role RoleFromEsp(std::uint64_t userId, const std::string& toolName);

    
    void RunService();

    
    void OnRenderFrame();
}
