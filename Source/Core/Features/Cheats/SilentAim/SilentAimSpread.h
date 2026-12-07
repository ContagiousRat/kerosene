#pragma once

#include "Engine/Engine.h"
#include "Globals.hxx"

#include <algorithm>
#include <cmath>
#include <random>

namespace SilentAimSpread {

    // Da Hood shotgun spread helper (from genspread.txt).
    inline SDK::Vector3 GenerateSpread(float percent = 1.0f)
    {
        static thread_local std::mt19937 gen{ std::random_device{}() };
        static thread_local std::uniform_real_distribution<float> dis(0.0f, 1.0f);

        percent *= 0.8f;
        percent = std::clamp(percent, 0.1f, 0.7f);

        const auto axis = [&](float scale) {
            const float m = dis(gen) * scale;
            return (dis(gen) > 0.5f) ? m : -m;
        };

        return SDK::Vector3{
            axis(0.05f) * percent,
            axis(0.08f) * percent,
            axis(0.05f) * percent
        };
    }

    inline bool EquippedToolIsShotgun()
    {
        const std::uint64_t ch = Globals::LocalPlayer.Character.Address;
        if (!ch)
            return false;

        SDK::Instance character(ch);
        static const char* const k_shotguns[] = {
            "[Shotgun]", "[TacticalShotgun]", "[Double-Barrel SG]"
        };
        for (const char* name : k_shotguns)
        {
            if (character.Find_First_Child(name).Address)
                return true;
        }
        return false;
    }

}