#pragma once

#include <cstdint>

namespace PlayerActions
{
    void RunService();

    
    void Bring(std::uint64_t uid);
    void Kill(std::uint64_t uid);

    
    void SetAutoKill(std::uint64_t uid);
    std::uint64_t AutoKillTarget();
    bool IsBusy();
}
