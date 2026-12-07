#pragma once

#include <cstdint>

namespace SpreadModsGc
{
    struct DebugStatus
    {
        bool gc_ready = false;
        bool gc_walk_ok = false;
        bool stock_dh = false;
        bool zee_hood = false;
        int64_t place_id = 0;
        int64_t game_id = 0;
        bool feature_enabled = false;
        bool key_enabled = false;
        bool should_run = false;
        bool active = false;
        int slot_count = 0;
        int gun_switch_slot_count = 0;
        bool gun_switch_gc_enabled = false;
        int table_slot_count = 0;
        int slot_index = -1;
        int slot_sizek = 0;
        int write_milli = 0;
        int read_milli = 0;
        int percent_x = 0;
        int percent_y = 0;
        int gc_objects = 0;
        int dm_children = 0;
        int fn_scanned = 0;
        int fn_total = 0;
        int proto_total = 0;
        int table_total = 0;
        int gun_protos = 0;
        int anchor_strings = 0;
        int proto_cooldown = 0;
        int proto_stock_pair = 0;
        int proto_anchored = 0;
        int anchor_tag = -1;
        int census_pages = 0;
        int census_blocks = 0;
        int census_collectable = 0;
        int census_tables = 0;
        int census_functions = 0;
        int census_protos = 0;
        std::uint64_t chain_head = 0;
        int chain_next_off = 0;
        int chain_pages = 0;
        std::uint64_t global_state = 0;
        std::uint64_t heap_bytes = 0;
        std::uint64_t lua_state = 0;
        std::uint64_t script_context = 0;
        std::uint64_t vm_wrapper = 0;
        int vm_wrapper_off = 0;
        std::uint64_t wrapper_lua_state = 0;
        std::uint64_t data_model = 0;
        int whs_job_count = 0;
        std::uint64_t whs_primary_job = 0;
    };

    void init();
    bool IsActive();
    DebugStatus GetDebugStatus();

    // Puts every patched constant back to its stock value. Must run before the
    // process exits, otherwise the game keeps the scaled values and the next
    // session can no longer tell those protos apart from untouched ones.
    void RestoreAll();

    // Frame pump. Discovery is budgeted; known slots are rewritten every call.
    void Tick();
}
