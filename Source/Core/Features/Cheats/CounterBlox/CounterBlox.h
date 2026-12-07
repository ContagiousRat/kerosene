#pragma once

#include <cstdint>

namespace CounterBlox
{
    
    constexpr std::uint64_t kPlaceId = 301549746ULL;
    constexpr std::uint64_t kUniverseId = 115797356ULL;

    bool IsCounterBlox();
    void NotifyPlace(std::uint64_t placeId);
    void RunService();
}
