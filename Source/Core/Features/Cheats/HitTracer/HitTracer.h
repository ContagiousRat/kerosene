#pragma once

#include <cstdint>
#include <vector>
#include <mutex>
#include <chrono>

#include "Engine/Engine.h"

namespace HitTracer
{
    struct Tracer_t
    {
        SDK::Vector3 Source;
        SDK::Vector3 Hit;
        std::chrono::steady_clock::time_point Timestamp;
    };

    void RunService();
    void Draw();
}
