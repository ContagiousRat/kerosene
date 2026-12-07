#pragma once

#include <cstdint>

namespace BladeBall
{
    
    constexpr std::uint64_t kPlaceId = 13772394625ULL;
    constexpr std::uint64_t kUniverseId = 4777817887ULL;

    bool IsBladeBall();
    void NotifyPlace(std::uint64_t placeId);
    void RunService();
    void RenderEsp();

    
    float ReadPingMs();
    
    void ApplyBestSettings();
}
