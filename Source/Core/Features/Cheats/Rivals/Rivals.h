#pragma once

#include "Globals.hxx"

#include <cstdint>

namespace Rivals
{
    constexpr std::uint64_t kPlaceId = 17625359962ULL;

    bool IsRivals();
    void NotifyPlace(std::uint64_t placeId);
}
