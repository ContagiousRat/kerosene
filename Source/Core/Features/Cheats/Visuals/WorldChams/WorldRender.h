// WorldRender — standalone "World Render / World Chams" module
//
// Restyles the whole world (every FastClusterEntity that is NOT a player
// character part) with 8 material styles:
//   0 = X-Ray, 1 = Ghost, 2 = Wireframe, 3 = Colored Frame, 4 = Colored,
//   5 = Smoke (no shadow), 6 = Smoke, 7 = Invisible
//
// Technique: find every FastClusterEntity (FCE) in the target process by
// vtable match, verify a writable RenderQueueId, then rewrite each part's
// render-queue id + material technique layers (FillMode / MatFlags / Param /
// Flags2 / ColorData). Player parts are excluded via 3 independent signals
// (direct pointer ref, spatial bbox match, binding backref).
//
// Host process IO (handle + module base) is implemented in WorldChams.cpp.

#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <string>

namespace world_render
{
    // ── Settings (drive these from your UI / config system) ─────────────────
    struct Settings
    {
        bool  enabled        = false;
        int   style          = 2;                        // see style list above
        float color[4]       = { 1.f, 1.f, 1.f, 1.f };   // picker for Ghost/Wireframe/Smoke
        int   palette_idx    = 3;                        // 0=red 1=green 2=orange 3=blue 4=pink 5=cyan 6=white (Colored/ColoredFrame)
    };

    // Fill this in from your menu; the loop reads it every tick.
    extern Settings g_settings;

    // ── Host-provided process IO (implement these, see README) ─────────────
    // Return INVALID_HANDLE_VALUE or nullptr on failure. Must stay valid for
    // the module's lifetime; the module never closes the handle.
    void*   host_get_process_handle();                 // HANDLE to the game process
    uint64_t host_get_module_base();                   // game module base address

    // ── Public API ─────────────────────────────────────────────────────────
    // Tell the module which part addresses belong to player characters (local
    // player + every tracked player) so it only restyles the world. Call this
    // every tick or two from your entity cache. positions_xyz is a flat list
    // of world positions (x,y,z per part, same order as part_addresses).
    // If your cheat doesn't track players, leave them empty — then EVERY
    // FCE found in the heap gets restyled, including player characters.
    void set_player_parts(const std::vector<uint64_t>& part_addresses,
                          const std::vector<float>&    positions_xyz);

    // Start/stop the background worker thread (start/stop is idempotent).
    void start();
    void stop();

    // Manually kick one apply/restore pass (rarely needed; the thread does it).
    void apply();
    void restore();
}
