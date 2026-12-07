// WorldRender — standalone "World Render / World Chams" implementation
//
// Technique (all external, no injection required):
//   1. Resolve the FastClusterEntity (FCE) vtable: base + static RVA, and if
//      that goes stale after a game update, a structural heap-scan discovery
//      (signature-shape probe: queue id @ +0x10, technique array ptr @ +0x70,
//      stride-0x88 technique vector, backref @ +0x130, vtable inside image).
//   2. Walk committed, writable, non-image regions of the target process and
//      find every FCE instance by vtable match.
//   3. Classify each candidate: player character part or world part, via
//      three independent signals (first hit wins — a drift in any one signal
//      between builds only disables that signal, not the feature):
//        a) direct    — the FCE header references a cached player part ptr
//        b) spatial   — the FCE's AABB centre sits within R studs of a
//                       cached player body part position
//        c) binding   — the structure at +0x130 references a player part
//   4. World Render applies to every candidate that is NOT a player part:
//        - rewrite RenderQueueId (style-specific queue)
//        - rewrite each technique MaterialLayer: FillMode, MatFlags, Param,
//          Flags2, ColorData (originals backed up for restore)
//   5. Restore on disable: original queue id, alpha byte and all layers.
//
// Host process IO is defined in WorldChams.cpp.

#include "WorldRender.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Features/Cheats/Visuals/EngineChams/EngineChamsRva.h"

#include <windows.h>

#include <cstring>
#include <cstdio>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <chrono>

// Header fields live in Offsets::FastCluster*. The standalone RVA 0x6b3ec18
// does not match version-f0ea5da9412f4e35; discovery still covers a stale vtable.
namespace fce_offsets
{
    inline const auto& VTableRva           = Offsets::FastClusterEntity::VTableRva;
    inline const auto& RenderQueueId      = Offsets::FastClusterEntity::RenderQueueId;
    inline const auto& AlphaByte          = Offsets::FastClusterEntity::AlphaByte;
    inline const auto& TechniqueArrayPtr  = Offsets::FastClusterEntity::TechniqueArrayPtr;
    inline const auto& BasePartSubBackref = Offsets::FastClusterEntity::BasePartSubBackref;
}

namespace technique_array_offsets
{
    inline const auto& Begin  = Offsets::FastClusterTechnique::Begin;
    inline const auto& End    = Offsets::FastClusterTechnique::End;
    inline const auto& Stride = Offsets::FastClusterTechnique::Stride;
}

namespace material_layer_offsets
{
    inline const auto& FillModeByte = Offsets::FastClusterMaterial::FillModeByte;
    inline const auto& MatFlags     = Offsets::FastClusterMaterial::MatFlags;
    inline const auto& Param        = Offsets::FastClusterMaterial::Param;
    inline const auto& Flags2       = Offsets::FastClusterMaterial::Flags2;
    inline const auto& ColorData    = Offsets::FastClusterMaterial::ColorData;
}

namespace render_queue_ids
{
    inline constexpr uint32_t AlwaysOnTop     = 0x0d;
    inline constexpr uint32_t OnTopWithDepth  = 0x0b;
    inline constexpr uint32_t GlassTint       = 0x07;
    inline constexpr uint32_t Glass           = 0x08;
    inline constexpr uint32_t Transparent     = 0x09;
}

namespace chams_style
{
    inline constexpr int Default       = 0; // X-Ray
    inline constexpr int Ghost         = 1;
    inline constexpr int Wireframe     = 2;
    inline constexpr int ColoredFrame  = 3;
    inline constexpr int Colored       = 4;
    inline constexpr int SmokeNoShadow = 5;
    inline constexpr int Smoke         = 6;
    inline constexpr int Invisible     = 7;
    inline constexpr int Count         = 8;
}

namespace world_render
{
    Settings g_settings{};

    // ── Player part tracking ────────────────────────────────────────────────
    // World Render needs to know which FCEs belong to player characters so it
    // only restyles the world. Feed it the part addresses + world positions of
    // every tracked character (local player + all players). If your cheat
    // doesn't track players, leave this empty and everything gets restyled.
    std::mutex            g_player_mtx;      // protects the two vectors below
    std::vector<uint64_t> g_player_parts;    // BasePart instance addresses
    std::vector<float>    g_player_anchors;  // flat x,y,z world positions

    void set_player_parts(const std::vector<uint64_t>& part_addresses,
                          const std::vector<float>& positions_xyz)
    {
        std::lock_guard<std::mutex> lk(g_player_mtx);
        g_player_parts.assign(part_addresses.begin(), part_addresses.end());
        g_player_anchors.assign(positions_xyz.begin(), positions_xyz.end());
    }

    // ── Helpers ─────────────────────────────────────────────────────────────
    namespace
    {
        HANDLE proc() { return (HANDLE)host_get_process_handle(); }

        inline bool looks_valid(uint64_t addr)
        {
            return addr > 0x10000ull && addr < 0x7FFFFFFEFFFFull;
        }

        bool rpm(uint64_t addr, void* out, size_t size)
        {
            HANDLE h = proc();
            if (!h || h == INVALID_HANDLE_VALUE) return false;
            SIZE_T rd = 0;
            return ReadProcessMemory(h, (LPCVOID)addr, out, size, &rd) && rd == size;
        }

        template <typename T>
        T read_mem(uint64_t addr) { T v{}; rpm(addr, &v, sizeof(T)); return v; }

        template <typename T>
        bool write_mem(uint64_t addr, const T& v)
        {
            HANDLE h = proc();
            if (!h || h == INVALID_HANDLE_VALUE) return false;
            SIZE_T wr = 0;
            return WriteProcessMemory(h, (LPVOID)addr, &v, sizeof(T), &wr) && wr == sizeof(T);
        }

        // ── Shared worker state (declared early; helpers below use it) ──────
        uint64_t g_vt = 0;              // active FCE vtable address
        int      g_applied_style = -1;
        std::thread       g_thread;
        std::atomic<bool> g_run{ false };

        // ── Offset resolution (host override -> compile-time fallback) ──────
        uint64_t host_base() { return host_get_module_base(); }

        uintptr_t get_fce_vtable_rva()          { return fce_offsets::VTableRva; }
        uintptr_t get_tech_array_ptr_offset()   { return fce_offsets::TechniqueArrayPtr; }
        uintptr_t get_render_queue_id_offset()  { return fce_offsets::RenderQueueId; }
        uintptr_t get_alpha_byte_offset()       { return fce_offsets::AlphaByte; }
        uintptr_t get_tech_array_begin_offset() { return technique_array_offsets::Begin; }
        uintptr_t get_tech_array_end_offset()   { return technique_array_offsets::End; }
        uintptr_t get_tech_array_stride()       { return technique_array_offsets::Stride; }
        uintptr_t get_fillmode_offset()         { return material_layer_offsets::FillModeByte; }
        uintptr_t get_matflags_offset()         { return material_layer_offsets::MatFlags; }
        uintptr_t get_param_offset()            { return material_layer_offsets::Param; }
        uintptr_t get_flags2_offset()           { return material_layer_offsets::Flags2; }
        uintptr_t get_colordata_offset()        { return material_layer_offsets::ColorData; }

        // ── Validity checks ─────────────────────────────────────────────────
        bool EntAlive(uintptr_t ent)
        {
            if (!g_vt || !looks_valid(ent)) return false;
            HANDLE h = proc();
            if (!h || h == INVALID_HANDLE_VALUE) return false;

            uint64_t vt = 0;
            if (!rpm(ent, &vt, 8) || vt != g_vt) return false;

            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQueryEx(h, (LPCVOID)(ent + get_render_queue_id_offset()), &mbi, sizeof(mbi)))
                return false;

            return (mbi.State == MEM_COMMIT) &&
                (mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY));
        }

        bool EntKnown(uintptr_t ent)
        {
            if (!g_vt || !looks_valid(ent)) return false;
            return read_mem<uint64_t>(ent) == g_vt;
        }

        bool LayerWritable(uintptr_t layer)
        {
            HANDLE h = proc();
            if (!h || h == INVALID_HANDLE_VALUE) return false;

            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQueryEx(h, (LPCVOID)(layer + get_fillmode_offset()), &mbi, sizeof(mbi)))
                return false;

            return (mbi.State == MEM_COMMIT) &&
                (mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY));
        }

        // ── Structural FCE vtable discovery (stale-RVA fallback) ────────────
        // Finds the FastClusterEntity vtable when the static RVA no longer
        // matches (client updated). Heuristic shape:
        //   +0x10  render-queue id (small int)
        //   +0x70  pointer to technique vector { begin, end }
        //   stride 0x88, (end-begin) % 0x88 == 0, span <= 64 KiB
        //   +0x130 back-reference into the game heap
        //   first qword (the vtable itself) inside the game image
        // The correct vtable is the value shared by the most instances.
        uint64_t DiscoverFceVtable(uint64_t base)
        {
            if (!base) return 0;
            HANDLE h = proc();
            if (!h || h == INVALID_HANDLE_VALUE) return 0;

            // Full-shape probe. All header fields (queue id, technique-array
            // ptr, backref) come from the region buffer; only the technique
            // vector itself lives outside the region and is read via RPM.
            auto probe = [&](const uint8_t* p) -> bool {
                uint32_t qid = 0;
                std::memcpy(&qid, p + fce_offsets::RenderQueueId, 4);
                if (qid > 0x4000) return false;

                uint64_t arr = 0;
                std::memcpy(&arr, p + fce_offsets::TechniqueArrayPtr, 8);
                if (arr < 0x10000 || arr > 0x7FFFFFFEFFFFull) return false;

                uint64_t begin = 0, end = 0;
                if (!rpm(arr + technique_array_offsets::Begin, &begin, 8) ||
                    !rpm(arr + technique_array_offsets::End, &end, 8))
                    return false;
                if (begin < 0x10000 || end <= begin) return false;
                const uint64_t bytes = end - begin;
                const uint64_t stride = technique_array_offsets::Stride ? technique_array_offsets::Stride : 0x88;
                if (bytes > 64ull * 1024ull || (bytes % stride) != 0) return false;

                uint64_t back = 0;
                std::memcpy(&back, p + fce_offsets::BasePartSubBackref, 8);
                if (back < 0x10000 || back > 0x7FFFFFFEFFFFull) return false;
                return true;
                };

            std::unordered_map<uint64_t, uint32_t> counts;
            SYSTEM_INFO si{};
            GetSystemInfo(&si);
            uintptr_t addr = (uintptr_t)si.lpMinimumApplicationAddress;
            const uintptr_t max_addr = (uintptr_t)si.lpMaximumApplicationAddress;

            static std::vector<uint8_t> buf;
            MEMORY_BASIC_INFORMATION mbi{};

            while (addr < max_addr)
            {
                if (!g_run.load(std::memory_order_relaxed))
                    return 0;
                if (!VirtualQueryEx(h, (LPCVOID)addr, &mbi, sizeof(mbi))) break;
                const bool ok = mbi.State == MEM_COMMIT && mbi.Type != MEM_IMAGE &&
                    (mbi.Protect == PAGE_READWRITE || mbi.Protect == PAGE_EXECUTE_READWRITE ||
                     mbi.Protect == PAGE_WRITECOPY || mbi.Protect == PAGE_EXECUTE_WRITECOPY);
                if (ok && mbi.RegionSize > 0 && mbi.RegionSize <= 32ull * 1024ull * 1024ull)
                {
                    const uintptr_t reg = (uintptr_t)mbi.BaseAddress;
                    const SIZE_T sz = mbi.RegionSize;
                    if (buf.size() < sz) buf.resize(sz);
                    SIZE_T got = 0;
                    if (ReadProcessMemory(h, (LPCVOID)reg, buf.data(), sz, &got) &&
                        got > fce_offsets::BasePartSubBackref + 8)
                    {
                        for (SIZE_T i = 0; i + fce_offsets::BasePartSubBackref + 8 <= got; i += 8)
                        {
                            if ((i & 0xFFF) == 0 && !g_run.load(std::memory_order_relaxed))
                                return 0;
                            const uint64_t maybe_vt = *reinterpret_cast<const uint64_t*>(buf.data() + i);
                            if (maybe_vt < base || maybe_vt - base > 0x20000000ull)
                                continue; // skip junk sites cheaply
                            if (probe(buf.data() + i))
                                counts[maybe_vt]++;
                        }
                    }
                }
                const uintptr_t next = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
                if (next <= addr) break;
                addr = next;
            }

            uint64_t best = 0;
            uint32_t best_count = 0;
            for (const auto& [vt, n] : counts)
                if (n > best_count) { best_count = n; best = vt; }
            // Require a stronger consensus — weak matches rewrite the wrong class and crash the client.
            return (best_count >= 12) ? best : 0;
        }

        // ── Queue selection ─────────────────────────────────────────────────
        uint32_t StyleQueue(int style)
        {
            switch (style)
            {
            case chams_style::SmokeNoShadow: return render_queue_ids::GlassTint;
            case chams_style::Smoke:         return render_queue_ids::Glass;
            case chams_style::Invisible:     return render_queue_ids::OnTopWithDepth;
            default:                         return render_queue_ids::AlwaysOnTop;
            }
        }

        // ── Color palette ───────────────────────────────────────────────────
        static const float k_palette[7][3] = {
            { 1.f, 0.f,   0.f   }, // 0 red
            { 0.f, 1.f,   0.f   }, // 1 green
            { 1.f, 0.50f, 0.f   }, // 2 orange
            { 0.f, 0.50f, 1.f   }, // 3 blue
            { 1.f, 0.f,   1.f   }, // 4 pink
            { 0.f, 1.f,   1.f   }, // 5 cyan
            { 1.f, 1.f,   1.f   }, // 6 white
        };

        uint32_t ColorParam(int idx)
        {
            idx = (idx < 0) ? 0 : (idx > 6 ? 6 : idx);
            return (uint32_t)(idx + 1);
        }

        int NearestColorIdx(const float c[4])
        {
            float best = 1.0e30f;
            int   bi = 6;
            for (int i = 0; i < 7; ++i)
            {
                float dr = c[0] - k_palette[i][0];
                float dg = c[1] - k_palette[i][1];
                float db = c[2] - k_palette[i][2];
                float d = dr * dr + dg * dg + db * db;
                if (d < best) { best = d; bi = i; }
            }
            return bi;
        }

        // ── Layer operations ────────────────────────────────────────────────
        struct LayerBackup
        {
            uint8_t  fillmode = 0;
            uint32_t matflags = 0;
            uint32_t param    = 0;
            uint32_t flags2   = 0;
            uint32_t color    = 0;
        };

        std::mutex g_mtx;
        std::unordered_map<uintptr_t, uint32_t>               g_saved;      // ent -> queue id
        std::unordered_map<uintptr_t, uint8_t>                g_alpha;      // ent -> alpha byte
        std::unordered_map<uintptr_t, LayerBackup>            g_layers;     // layer -> backup
        std::unordered_map<uintptr_t, std::vector<uintptr_t>> g_ent_layers; // ent -> layers
        std::unordered_map<uintptr_t, int>                    g_miss;       // ent -> consecutive misses

        // Fallback: when the compile-time FCE vtable RVA is stale for the
        // running client (post-update), store the structurally discovered
        // vtable here for the rest of the session.
        uint64_t g_discovered_vt = 0;
        int      g_empty_scans = 0;

        // Entities whose header matched the active vtable on the most recent
        // scan tick. Empty => the vtable is stale.
        std::unordered_set<uintptr_t> g_known;

        constexpr int kEmptyBeforeDiscovery = 3;
        constexpr int kDiscoveryRetryEvery  = 60; // scans (~30s at ~500ms/scan)

        void DropLayersLocked(uintptr_t ent)
        {
            auto lit = g_ent_layers.find(ent);
            if (lit == g_ent_layers.end()) return;
            for (uintptr_t layer : lit->second)
                g_layers.erase(layer);
            g_ent_layers.erase(lit);
        }

        void RestoreLayersLocked(uintptr_t ent)
        {
            auto lit = g_ent_layers.find(ent);
            if (lit == g_ent_layers.end()) return;
            const bool alive = EntAlive(ent);
            for (uintptr_t layer : lit->second)
            {
                auto bit = g_layers.find(layer);
                if (bit == g_layers.end()) continue;
                if (alive && LayerWritable(layer))
                {
                    const auto& b = bit->second;
                    write_mem<uint8_t>(layer + get_fillmode_offset(),  b.fillmode);
                    write_mem<uint32_t>(layer + get_matflags_offset(), b.matflags);
                    write_mem<uint32_t>(layer + get_param_offset(),    b.param);
                    write_mem<uint32_t>(layer + get_flags2_offset(),   b.flags2);
                    write_mem<uint32_t>(layer + get_colordata_offset(),b.color);
                }
                g_layers.erase(bit);
            }
            g_ent_layers.erase(lit);
        }

        void RestoreOne(uintptr_t ent)
        {
            if (!EntAlive(ent))
            {
                std::lock_guard<std::mutex> lk(g_mtx);
                g_saved.erase(ent);
                g_alpha.erase(ent);
                DropLayersLocked(ent);
                return;
            }

            std::lock_guard<std::mutex> lk(g_mtx);
            uintptr_t rq_offset = get_render_queue_id_offset();
            uintptr_t alpha_offset = get_alpha_byte_offset();

            auto it = g_saved.find(ent);
            if (it != g_saved.end())
            {
                write_mem<uint32_t>(ent + rq_offset, it->second);
                g_saved.erase(it);
            }

            auto ait = g_alpha.find(ent);
            if (ait != g_alpha.end())
            {
                write_mem<uint8_t>(ent + alpha_offset, ait->second);
                g_alpha.erase(ait);
            }

            RestoreLayersLocked(ent);
        }

        void RestoreAll()
        {
            std::unordered_map<uintptr_t, uint32_t>               saved;
            std::unordered_map<uintptr_t, uint8_t>                alpha;
            std::unordered_map<uintptr_t, std::vector<uintptr_t>> ent_layers;
            std::unordered_map<uintptr_t, LayerBackup>            layers;
            {
                std::lock_guard<std::mutex> lk(g_mtx);
                saved.swap(g_saved);
                alpha.swap(g_alpha);
                ent_layers.swap(g_ent_layers);
                layers.swap(g_layers);
                g_miss.clear();
                g_applied_style = -1;
            }

            uintptr_t rq_offset = get_render_queue_id_offset();
            uintptr_t alpha_offset = get_alpha_byte_offset();

            for (const auto& [ent, id] : saved)
            {
                if (!EntAlive(ent)) continue;
                write_mem<uint32_t>(ent + rq_offset, id);

                auto ait = alpha.find(ent);
                if (ait != alpha.end())
                    write_mem<uint8_t>(ent + alpha_offset, ait->second);

                auto lit = ent_layers.find(ent);
                if (lit == ent_layers.end()) continue;

                for (uintptr_t layer : lit->second)
                {
                    auto bit = layers.find(layer);
                    if (bit == layers.end() || !LayerWritable(layer)) continue;

                    const auto& b = bit->second;
                    write_mem<uint8_t>(layer + get_fillmode_offset(),  b.fillmode);
                    write_mem<uint32_t>(layer + get_matflags_offset(), b.matflags);
                    write_mem<uint32_t>(layer + get_param_offset(),    b.param);
                    write_mem<uint32_t>(layer + get_flags2_offset(),   b.flags2);
                    write_mem<uint32_t>(layer + get_colordata_offset(),b.color);
                }
            }
        }

        void ApplyLayers(uintptr_t ent, uint8_t fill,
                         uint32_t param, uint32_t flags2, uint32_t color)
        {
            if (!EntAlive(ent)) return;

            uintptr_t off_tech  = get_tech_array_ptr_offset();
            uintptr_t off_begin = get_tech_array_begin_offset();
            uintptr_t off_end   = get_tech_array_end_offset();
            uintptr_t stride    = get_tech_array_stride();
            if (stride == 0) stride = technique_array_offsets::Stride;

            uintptr_t off_fill = get_fillmode_offset();
            uintptr_t off_mf   = get_matflags_offset();
            uintptr_t off_param = get_param_offset();
            uintptr_t off_f2   = get_flags2_offset();
            uintptr_t off_cd   = get_colordata_offset();

            uint64_t arr = read_mem<uint64_t>(ent + off_tech);
            if (!looks_valid(arr)) return;

            uint64_t begin = read_mem<uint64_t>(arr + off_begin);
            uint64_t end   = read_mem<uint64_t>(arr + off_end);
            if (!looks_valid(begin) || end <= begin) return;
            size_t bytes = (size_t)(end - begin);
            if (bytes > 16ull * 1024ull) return;
            if ((bytes % stride) != 0) return;
            size_t count = bytes / stride;
            // Real FCEs rarely carry huge technique lists; oversized spans are usually false matches.
            if (count == 0 || count > 48) return;

            if (!EntAlive(ent)) return;

            for (size_t i = 0; i < count; ++i)
            {
                uintptr_t layer = begin + i * stride;
                if (!looks_valid(layer) || !LayerWritable(layer)) continue;

                {
                    std::lock_guard<std::mutex> lk(g_mtx);
                    if (!g_layers.count(layer))
                    {
                        LayerBackup b{};
                        b.fillmode = read_mem<uint8_t>(layer + off_fill);
                        b.matflags = read_mem<uint32_t>(layer + off_mf);
                        b.param    = read_mem<uint32_t>(layer + off_param);
                        b.flags2   = read_mem<uint32_t>(layer + off_f2);
                        b.color    = read_mem<uint32_t>(layer + off_cd);
                        // Refuse layers that already look corrupt / non-material.
                        if (b.fillmode > 3)
                            continue;
                        g_layers[layer] = b;
                        g_ent_layers[ent].push_back(layer);
                    }
                }

                if (!EntAlive(ent) || !LayerWritable(layer))
                    break;

                write_mem<uint8_t>(layer + off_fill, fill);
                write_mem<uint32_t>(layer + off_mf, 0u);
                write_mem<uint32_t>(layer + off_param, param);
                write_mem<uint32_t>(layer + off_f2, flags2);
                write_mem<uint32_t>(layer + off_cd, color);
            }
        }

        bool ApplyStyleLayers(uintptr_t ent, int style)
        {
            // World Render mode maps 1:1 onto the per-part styles; the colour
            // drives the tint (Colored/Colored Frame snap to the nearest
            // palette entry).
            const float* pc = g_settings.color;
            const int di = g_settings.palette_idx;

            switch (style)
            {
            case chams_style::Ghost:
                ApplyLayers(ent, 0, ColorParam(NearestColorIdx(pc)), 0u, 0xFFFFFFFFu);
                return true;
            case chams_style::Wireframe:
                ApplyLayers(ent, 1, ColorParam(NearestColorIdx(pc)), 0u, 0xFFFFFFFFu);
                return true;
            case chams_style::ColoredFrame:
                ApplyLayers(ent, 1, ColorParam(di), 7u, 0xFFFFFFFFu);
                return true;
            case chams_style::Colored:
                ApplyLayers(ent, 0, ColorParam(di), 15u, 0xFFFFFFFFu);
                return true;
            case chams_style::SmokeNoShadow:
                ApplyLayers(ent, 0, ColorParam(NearestColorIdx(pc)), 0u, 0xFFFFFFFFu);
                return true;
            case chams_style::Smoke:
                ApplyLayers(ent, 0, ColorParam(NearestColorIdx(pc)), 0u, 0xFFFFFFFFu);
                return true;
            case chams_style::Invisible:
                ApplyLayers(ent, 0, ColorParam(6), 0u, 0xFFFFFFFFu);
                return true;
            default: return false;
            }
        }

        int ActiveStyle()
        {
            int s = g_settings.style;
            return (s < 0) ? 0 : (s >= chams_style::Count ? chams_style::Count - 1 : s);
        }

        void ApplyEntity(uintptr_t ent)
        {
            if (!EntAlive(ent)) return;

            HANDLE h = proc();
            if (!h || h == INVALID_HANDLE_VALUE) return;

            uintptr_t rq_offset = get_render_queue_id_offset();
            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQueryEx(h, (LPCVOID)(ent + rq_offset), &mbi, sizeof(mbi))) return;

            bool writable = (mbi.State == MEM_COMMIT) &&
                (mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY));
            if (!writable) return;

            uintptr_t alpha_offset = get_alpha_byte_offset();
            const uint32_t cur_qid = read_mem<uint32_t>(ent + rq_offset);
            // Refuse unknown/huge queue ids — usually means a bad vtable match.
            if (cur_qid > 0x4000)
                return;

            {
                std::lock_guard<std::mutex> lk(g_mtx);
                if (!g_saved.count(ent))
                {
                    g_saved[ent]   = cur_qid;
                    g_alpha[ent]   = read_mem<uint8_t>(ent + alpha_offset);
                }
            }

            int style = ActiveStyle();
            // Invisible / smoke styles rewrite queues + layers aggressively and are the
            // most common crash sources on live clients — keep them but re-check alive.
            if (!EntAlive(ent)) return;
            write_mem<uint32_t>(ent + rq_offset, StyleQueue(style));

            {
                std::lock_guard<std::mutex> lk(g_mtx);
                auto ait = g_alpha.find(ent);
                if (ait != g_alpha.end())
                    write_mem<uint8_t>(ent + alpha_offset, ait->second);
            }

            if (ApplyStyleLayers(ent, style))
                return;

            // Default style 0: restore any old layers
            std::lock_guard<std::mutex> lk(g_mtx);
            if (g_ent_layers.count(ent))
                RestoreLayersLocked(ent);
        }

        void DropDeadLocked(uintptr_t ent)
        {
            g_saved.erase(ent);
            g_alpha.erase(ent);
            DropLayersLocked(ent);
            g_miss.erase(ent);
        }

        void RefreshKnown()
        {
            int style = ActiveStyle();
            std::vector<uintptr_t> ents;
            {
                std::lock_guard<std::mutex> lk(g_mtx);
                ents.reserve(g_saved.size());
                for (const auto& [ent, _] : g_saved)
                    ents.push_back(ent);
            }

            const bool had_layers = (g_applied_style >= 1 && g_applied_style <= chams_style::Count - 1);
            const bool want_layers = (style >= 1 && style <= chams_style::Count - 1);
            if (had_layers && !want_layers)
            {
                for (uintptr_t ent : ents)
                {
                    if (!EntKnown(ent)) continue;
                    std::lock_guard<std::mutex> lk(g_mtx);
                    RestoreLayersLocked(ent);
                }
            }

            for (uintptr_t ent : ents)
            {
                if (!EntKnown(ent))
                {
                    std::lock_guard<std::mutex> lk(g_mtx);
                    int& n = g_miss[ent];
                    ++n;
                    if (n >= 25)
                        DropDeadLocked(ent);
                    continue;
                }
                {
                    std::lock_guard<std::mutex> lk(g_mtx);
                    g_miss[ent] = 0;
                }
                ApplyEntity(ent);
            }
            g_applied_style = style;
        }

        // ── Entity ownership: player character vs world ─────────────────────
        // A heap-scan FCE can belong to a character part or a world part.
        // Three independent runtime signals identify player-owned entities
        // (first hit wins):
        //   1) direct  — the FCE object's own header stores a pointer to one
        //                of the tracked player part instances (offset-agnostic
        //                scan of the object's first 0x300 bytes, from the
        //                region buffer, so zero extra reads),
        //   2) spatial — the entity's world-space centre (bbox transformed
        //                through its primitive-pool record) sits within ~7
        //                studs of a tracked player body part,
        //   3) binding — the structure pointed at by +0x130 references a
        //                tracked player part (only probed when spatial data
        //                is unusable).
        constexpr float kChamsRadius = 7.0f;

        // Signal 1 — the object header itself stores a tracked player part ptr.
        bool DirectRefsPlayer(const uint8_t* buf_ent,
                              const std::unordered_set<uintptr_t>& parts)
        {
            if (parts.empty()) return false;
            for (uintptr_t off = 0; off + 8 <= 0x300; off += 8)
            {
                uintptr_t q = 0;
                std::memcpy(&q, buf_ent + off, sizeof(q));
                if (q > 0x10000u && q < 0x7FFFFFFEFFFFull && parts.count(q))
                    return true;
            }
            return false;
        }

        // Signal 2 — find the part's position embedded in the entity itself.
        // Instead of trusting one bbox field offset, scan the entity header
        // for a sane world-space AABB (six finite floats, min <= max, sane
        // span) and compare its centre to the tracked player part positions.
        // The bbox field moved between builds (0x98 on older ones, ~0xb8 on
        // this one), so an offset-agnostic scan is the robust choice.
        //   returns +1 player, 0 world, -1 no anchors, -10 no sane AABB found
        int SpatialClassify(const uint8_t* buf_ent,
                            const std::vector<float>& anchors)
        {
            if (anchors.empty()) return -1;

            const float r2 = kChamsRadius * kChamsRadius;
            float best2 = r2;
            bool any = false;

            for (uintptr_t f0 = 0x40; f0 + 24 <= 0x300; f0 += 4)
            {
                float mn[3] = {}, mx[3] = {};
                for (int a = 0; a < 3; ++a)
                {
                    std::memcpy(&mn[a], buf_ent + f0 + (size_t)a * 8, 4);
                    std::memcpy(&mx[a], buf_ent + f0 + (size_t)a * 8 + 4, 4);
                }
                if (!std::isfinite(mn[0]) || !std::isfinite(mn[1]) || !std::isfinite(mn[2]) ||
                    !std::isfinite(mx[0]) || !std::isfinite(mx[1]) || !std::isfinite(mx[2]))
                    continue;

                bool sane = true;
                for (int a = 0; a < 3; ++a)
                {
                    const float span = mx[a] - mn[a];
                    if (span < 0.02f || span > 3000.f)
                    {
                        sane = false;
                        break;
                    }
                }
                if (!sane) continue;

                const float cx = (mn[0] + mx[0]) * 0.5f;
                const float cy = (mn[1] + mx[1]) * 0.5f;
                const float cz = (mn[2] + mx[2]) * 0.5f;

                float d2 = 1.0e30f;
                for (size_t i = 0; i + 2 < anchors.size(); i += 3)
                {
                    const float dx = cx - anchors[i];
                    const float dy = cy - anchors[i + 1];
                    const float dz = cz - anchors[i + 2];
                    const float q = dx * dx + dy * dy + dz * dz;
                    if (q < d2) d2 = q;
                }
                if (d2 < best2)
                {
                    best2 = d2;
                    any = true;
                }
            }

            if (!any) return -10;
            return (best2 <= r2) ? 1 : 0;
        }

        // Signal 3 — the binding structure at +0x130 references a player part.
        bool BindingRefsPlayer(const uint8_t* buf_ent, HANDLE h,
                               const std::unordered_set<uintptr_t>& parts)
        {
            if (parts.empty()) return false;
            uintptr_t bind = 0;
            std::memcpy(&bind, buf_ent + fce_offsets::BasePartSubBackref, sizeof(bind));
            if (bind <= 0x10000u || bind >= 0x7FFFFFFEFFFFull) return false;

            uint8_t bbuf[0x400]{};
            SIZE_T rd = 0;
            if (!ReadProcessMemory(h, (LPCVOID)bind, bbuf, sizeof(bbuf), &rd) || rd < 8)
                return false;
            for (SIZE_T o = 0; o + 8 <= rd; o += 8)
            {
                uintptr_t q = 0;
                std::memcpy(&q, bbuf + o, sizeof(q));
                if (q > 0x10000u && q < 0x7FFFFFFEFFFFull && parts.count(q))
                    return true;
            }
            return false;
        }

        // ── Scan ────────────────────────────────────────────────────────────
        void ScanOnce(uintptr_t vt)
        {
            g_known.clear();
            HANDLE h = proc();
            if (!h || h == INVALID_HANDLE_VALUE) return;
            g_vt = vt;

            // Snapshot the tracked player parts (world mode excludes these).
            std::unordered_set<uintptr_t> player_parts;
            std::vector<float> anchors;
            {
                std::lock_guard<std::mutex> lk(g_player_mtx);
                player_parts.insert(g_player_parts.begin(), g_player_parts.end());
                anchors = g_player_anchors;
            }

            // Without a player exclude set we restyle character FCEs too — that
            // corrupts live character materials and is a common crash path.
            // Wait until the entity cache has fed parts.
            if (player_parts.empty())
                return;

            SYSTEM_INFO si{};
            GetSystemInfo(&si);
            uintptr_t max_va = (uintptr_t)si.lpMaximumApplicationAddress;
            uintptr_t addr = (uintptr_t)si.lpMinimumApplicationAddress;

            static std::vector<uint8_t> buf;
            MEMORY_BASIC_INFORMATION mbi{};
            size_t applied = 0;
            constexpr size_t kMaxApplyPerScan = 1200;

            while (addr < max_va)
            {
                if (!g_run.load(std::memory_order_relaxed))
                    return;
                if (!VirtualQueryEx(h, (LPCVOID)addr, &mbi, sizeof(mbi))) break;
                bool readable = (mbi.Protect == PAGE_READWRITE ||
                                 mbi.Protect == PAGE_EXECUTE_READWRITE ||
                                 mbi.Protect == PAGE_WRITECOPY ||
                                 mbi.Protect == PAGE_EXECUTE_WRITECOPY);
                bool ok = mbi.State == MEM_COMMIT && mbi.Type != MEM_IMAGE && readable;
                constexpr SIZE_T kMaxRegion = 32ull * 1024ull * 1024ull;
                if (ok && mbi.RegionSize > 0 && mbi.RegionSize <= kMaxRegion)
                {
                    uintptr_t base = (uintptr_t)mbi.BaseAddress;
                    SIZE_T sz = mbi.RegionSize;
                    try
                    {
                        if (buf.size() < sz) buf.resize(sz);
                    }
                    catch (...)
                    {
                        break;
                    }
                    SIZE_T got = 0;
                    if (ReadProcessMemory(h, (LPCVOID)base, buf.data(), sz, &got) && got >= 16)
                    {
                        for (SIZE_T i = 0; i + 0x300 <= got; i += 8)
                        {
                            if ((i & 0xFFF) == 0 && !g_run.load(std::memory_order_relaxed))
                                return;
                            if (*reinterpret_cast<const uintptr_t*>(buf.data() + i) != vt) continue;
                            uintptr_t node = *reinterpret_cast<const uintptr_t*>(buf.data() + i + 8);
                            if (node < 0x10000u || node >= 0x7FFFFFFEFFFFull) continue;
                            uintptr_t ent = base + i;

                            g_known.insert(ent);

                            bool is_player = DirectRefsPlayer(buf.data() + i, player_parts);
                            int sc = -1;
                            if (!is_player)
                                sc = SpatialClassify(buf.data() + i, anchors);
                            if (!is_player && sc > 0)
                                is_player = true;
                            // Unknown ownership (no AABB / no anchors) is not world geometry.
                            // Stamping those used to blow the material maps and crash the external.
                            if (!is_player && sc < 0)
                            {
                                if (BindingRefsPlayer(buf.data() + i, h, player_parts))
                                    is_player = true;
                                else
                                    continue;
                            }
                            if (is_player)
                                continue;
                            if (g_known.size() > 4000)
                                return;
                            if (applied >= kMaxApplyPerScan)
                                continue;
                            ApplyEntity(ent);
                            ++applied;
                        }
                    }
                }
                uintptr_t next = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
                if (next <= addr) break;
                addr = next;
            }
        }

        void ScanOnceSafe(uintptr_t vt)
        {
            try { ScanOnce(vt); }
            catch (...) {}
        }

        // ── Worker loop ─────────────────────────────────────────────────────
        void Loop()
        {
            bool was_on = false;
            int  tick = 0;

            while (g_run.load(std::memory_order_relaxed))
            {
                try
                {
                bool on = g_settings.enabled && proc() != nullptr && proc() != INVALID_HANDLE_VALUE;

                if (on)
                {
                    if (!was_on)
                    {
                        std::lock_guard<std::mutex> lk(g_mtx);
                        g_saved.clear();
                        g_layers.clear();
                        g_ent_layers.clear();
                        g_miss.clear();
                        g_applied_style = -1;
                        g_empty_scans = 0;
                        was_on = true;
                        tick = 0;
                    }

                    // Scan + re-apply every ~500ms (a faster full-heap walk
                    // would hammer the process). Style changes propagate on
                    // the next tick; toggling off restores within ~15ms.
                    if ((tick % 34) == 0)
                    {
                        uint64_t base = host_base();
                        if (base)
                        {
                            // Prefer discovered, then primary + mesh/render-entity alternates
                            // (EngineChams already treats these as the same family).
                            uint64_t candidates[5]{};
                            int n_cand = 0;
                            auto push_cand = [&](uint64_t vt) {
                                if (!vt) return;
                                for (int i = 0; i < n_cand; ++i)
                                    if (candidates[i] == vt) return;
                                if (n_cand < 5) candidates[n_cand++] = vt;
                            };
                            if (g_discovered_vt)
                                push_cand(g_discovered_vt);
                            else
                                push_cand(base + get_fce_vtable_rva());

                            if (n_cand > 0)
                            {
                                g_vt = candidates[0];
                                RefreshKnown();
                                ScanOnceSafe(g_vt);
                            }

                            if (g_known.empty() && !g_discovered_vt)
                            {
                                const int n = ++g_empty_scans;
                                const bool attempt =
                                    (n == kEmptyBeforeDiscovery) ||
                                    (n > kEmptyBeforeDiscovery &&
                                     (n - kEmptyBeforeDiscovery) % kDiscoveryRetryEvery == 0);
                                if (attempt)
                                {
                                    const uint64_t found = DiscoverFceVtable(base);
                                    if (found)
                                    {
                                        g_discovered_vt = found;
                                        g_vt = found;
                                        ScanOnceSafe(g_vt);
                                        g_empty_scans = 0;
                                    }
                                }
                            }
                            else if (!g_known.empty())
                            {
                                g_empty_scans = 0;
                            }
                        }
                    }

                    ++tick;
                }
                else if (was_on)
                {
                    RestoreAll();
                    was_on = false;
                    tick = 0;
                }

                std::this_thread::sleep_for(std::chrono::milliseconds(on ? 1 : 16));
                }
                catch (...)
                {
                    g_settings.enabled = false;
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
            }

            if (was_on) RestoreAll();
        }
    } // anonymous namespace

    // ── Public API ──────────────────────────────────────────────────────────
    void apply()
    {
        if (!g_vt) {
            uint64_t base = host_base();
            if (base) g_vt = base + get_fce_vtable_rva();
        }
        if (g_vt) RefreshKnown();
    }

    void restore() { RestoreAll(); }

    void start()
    {
        if (g_run.exchange(true)) return;
        g_thread = std::thread(Loop);
    }

    void stop()
    {
        if (!g_run.exchange(false)) return;
        if (g_thread.joinable()) g_thread.join();
    }

} // namespace world_render
