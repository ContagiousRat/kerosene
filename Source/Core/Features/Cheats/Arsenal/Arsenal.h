#pragma once

#include <cstdint>

namespace Arsenal
{
    
    constexpr std::uint64_t kPlaceId = 286090429ULL;

    bool IsArsenal();
    
    void NotifyPlace(std::uint64_t placeId);
    void RunService();
}
