#include "Rivals.h"

#include <atomic>

namespace Rivals
{
namespace
{
    std::atomic<std::uint64_t> s_latched_game{ 0 };
}

bool IsRivals()
{
    const std::uint64_t live = Globals::GameID;
    const std::uint64_t latched = s_latched_game.load(std::memory_order_relaxed);
    return latched == kPlaceId || live == kPlaceId;
}

void NotifyPlace(std::uint64_t placeId)
{
    s_latched_game.store(placeId, std::memory_order_relaxed);
}
}
