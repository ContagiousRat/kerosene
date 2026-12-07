#pragma once

#include <cstdint>

namespace RaycastSilent {

    void Ensure(bool want = true);
    void Arm(std::uintptr_t prim, float aim_x, float aim_y, float aim_z);
    void Passthrough();
    // Wallbang position-spoof pulse (method 1) — called from Arm/Passthrough.
    void SetPositionSpoof(bool on, std::uintptr_t local_hrp_prim, float x, float y, float z);

}
