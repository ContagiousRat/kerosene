#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "RapidFire.h"
#include "rapidfire_capture.h"
#include "hood_catalog.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Windows.h>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/Graphics/Graphics.h"
#include "Driver/Driver.h"
#include "Core/Features/Cheats/Rivals/Rivals.h"

#pragma optimize("", off)

namespace RapidFire
{
namespace rf_impl
{

    constexpr double        k_min_period_ms = 2.0;    // bottom of the slider : about 400 clicks a second
    constexpr double        k_hold_ms       = 130.0;  // a plain click (a button of the game) is shorter and stays one click
    constexpr std::uint64_t k_gun_fresh_ms  = 600;
    constexpr int           k_logged_bursts = 40;
    constexpr double        k_no_cooldown   = -1.0;   // "now - last shot < cooldown (+ a constant)" is then never true
    constexpr int           k_search_tries  = 6;

    inline std::atomic<bool>          s_started{ false };
    inline std::atomic<bool>          s_has_char{ false };
    inline std::atomic<int>           s_tools{ 0 };
    inline std::atomic<int>           s_values{ 0 };
    inline std::atomic<int>           s_scripts{ 0 };
    inline std::atomic<bool>          s_on{ false };
    inline std::atomic<float>         s_custom_cd{ 0.001f };
    inline std::atomic<int>           s_game_setting{ 2 }; // 0 = Auto, 1 = Da Hood, 2 = Rivals
    inline std::atomic<bool>          s_menu_open{ false };
    inline std::atomic<bool>          s_auto_reload{ false };
    inline std::atomic<bool>          s_hitbox_exp{ true };
    inline std::atomic<bool>          s_no_spread{ true };
    inline std::atomic<bool>          s_fast_reload{ true };

    inline std::atomic<bool>          s_hand_free{ false };  // the gun in hand has its script cooldown removed
    inline std::atomic<int>           s_ammo_used{ 0 };      // rounds the gun in hand lost : the shots the game really took
    inline std::atomic<int>           s_server_shots{ 0 };   // BodyEffects.GunShotChanges as last read
    inline std::atomic<int>           s_reloads{ 0 };        // reloads asked by Auto Reload
    inline std::atomic<std::uint64_t> s_gun_seen{ 0 };       // GetTickCount64 of the last scan with a gun in hand
    inline std::atomic<bool>          s_phys_down{ false };  // the real button, without our own clicks
    inline std::atomic<bool>          s_hook_ok{ false };
    inline std::atomic<bool>          s_hook_reset{ false };
    inline std::atomic<unsigned>      s_hook_injected{ 0 };

    inline std::atomic<int>           s_rv_held{ 0 };        // Rivals : weapon cooldown entries held
    inline std::atomic<int>           s_rv_tries{ 0 };       // Rivals : searches that found nothing so far

    inline bool good(std::uint64_t a) { return a >= 0x10000ULL && a < 0x7FFFFFFFFFFFULL; }
    inline HANDLE proc_handle()
    {
        return Driver ? Driver->Get_Handle() : nullptr;
    }
    inline std::uint64_t place_id()
    {
        return Globals::GameID;
    }
    inline std::uintptr_t value_offset()
    {
        const std::uint32_t custom = Globals::Settings::RapidFire_Value_Offset;
        if (custom >= 0x40u && custom <= 0x400u && !(custom & 3u))
            return custom;
        return Offsets::Misc::Value;
    }
    inline bool mem_read(std::uint64_t addr, void* out, std::size_t size)
    {
        if (!Driver || !addr || !out || !size)
            return false;
        return Driver->ReadRaw(addr, out, size) == size;
    }
    inline bool mem_write(std::uint64_t addr, const void* in, std::size_t size)
    {
        if (!Driver || !addr || !in || !size)
            return false;
        return Driver->WriteRaw(addr, in, size) == size;
    }


    constexpr std::uint64_t k_rivals_universe = 6035872082ULL;   // DataModel.GameId of Rivals
    inline std::atomic<bool> s_in_rivals{ false };

    // 0 = Da Hood (a Tool with values, a script that caches its cooldown), 1 = Rivals (weapon data tables).
    // The Game dropdown : 0 = Auto (by the game Roblox is in), 1 = Da Hood, 2 = Rivals.
    inline int mode()
    {
        const int g = s_game_setting.load();
        if (g == 1) return 0;
        if (g == 2) return 1;
        return s_in_rivals.load() ? 1 : 0;
    }

    inline void logf(const char*, ...) {}

    inline double cooldown()
    {
        const float v = s_custom_cd.load();
        if (!(v >= 0.0001f) || !(v <= 0.5f)) return 0.001;
        return (double)v;
    }

    inline double period_ms()
    {
        const double p = cooldown() * 1000.0;
        return p < k_min_period_ms ? k_min_period_ms : p;
    }

    constexpr double k_rivals_none        = 1e-7;
    inline bool rivals_clicks() { return true; }

    inline bool clicking() { return s_on.load(); }
template <typename T>
    inline T read_mem(std::uint64_t addr)
    {
        T val{};
        mem_read(addr, &val, sizeof(T));
        return val;
    }

    template <typename T>
    inline bool write_mem(std::uint64_t addr, const T& val)
    {
        return mem_write(addr, &val, sizeof(T));
    }

    inline bool read_buf(std::uint64_t addr, void* out, std::size_t size)
    {
        return mem_read(addr, out, size);
    }

    struct rbx_inst
    {
        std::uint64_t address{};

        std::string get_name() const
        {
            if (!good(address))
                return {};
            return SDK::Instance(address).Name();
        }

        std::string get_class_name() const
        {
            if (!good(address))
                return {};
            return SDK::Instance(address).Class();
        }

        std::vector<rbx_inst> get_children() const
        {
            std::vector<rbx_inst> out;
            if (!good(address))
                return out;
            for (const SDK::Instance& c : SDK::Instance(address).Children())
            {
                if (good(c.Address))
                    out.push_back({ c.Address });
            }
            return out;
        }

        rbx_inst find_first_child(const std::string& name) const
        {
            for (const auto& c : get_children())
            {
                if (c.get_name() == name) return c;
            }
            return { 0 };
        }
    };

    // ------------------------------------------------------------------ the gun's own values

    struct Rate
    {
        std::uint64_t addr{};
        double        original{};
    };

    struct Gun
    {
        std::uint64_t     tool{};
        std::uint64_t     resolved{};
        std::string       name;
        std::vector<Rate> rates;
        std::uint64_t     ammo{}, max_ammo{};
        bool              weapon{};
        double            damage{};
        double            shooting{};
        std::uint64_t     script_first{};
        double            script_original{};
        int               script_layout{};
        std::uint64_t     search_next{};
        int               search_tries{};
        int               last_ammo{ -1 };
    };

    inline bool is_rate_name(const std::string& n)
    {
        static const char* const k_names[] = {
            "ShootingCooldown", "ToleranceCooldown", "FireRate", "FireCooldown", "Cooldown",
            "ShootCooldown", "GunCooldown", "ShotCooldown", "Debounce",
        };
        for (const char* s : k_names)
            if (n == s) return true;
        return false;
    }

    inline bool is_cooldown(double v) { return std::isfinite(v) && v >= 1e-4 && v <= 5.0; }

    inline double read_value(std::uint64_t value)
    {
        const std::uintptr_t o = value_offset();
        return o ? read_mem<double>(value + o) : 0.0;
    }

    inline void resolve(Gun& g, std::uint64_t tool, std::uint64_t now)
    {
        const bool first = g.tool != tool;
        std::vector<Rate> rates;
        std::uint64_t ammo = 0, max_ammo = 0;
        bool weapon = false;
        double damage = 0.0, shooting = 0.0;
        std::string found;

        std::vector<std::uint64_t> stack{ tool };
        int nodes = 0;
        while (!stack.empty() && nodes < 400) {
            const std::uint64_t node = stack.back();
            stack.pop_back();
            ++nodes;
            std::vector<rbx_inst> kids;
            try { kids = rbx_inst{ node }.get_children(); } catch (...) { continue; }
            for (auto& k : kids) {
                if (!good(k.address)) continue;
                std::string nm, cls;
                try { nm = k.get_name(); cls = k.get_class_name(); } catch (...) { continue; }
                if (cls == "NumberValue" && is_rate_name(nm)) {
                    weapon = true;
                    double original = read_value(k.address);
                    if (!first)
                        for (const Rate& r : g.rates)
                            if (r.addr == k.address) original = r.original;
                    if (is_cooldown(original)) {
                        rates.push_back({ k.address, original });
                        if (nm == "ShootingCooldown") shooting = original;
                        char one[96];
                        std::snprintf(one, sizeof(one), " %s %.3f", nm.c_str(), original);
                        found += one;
                    }
                } else if (cls == "NumberValue" && nm == "Damage") {
                    const double d = read_value(k.address);
                    if (std::isfinite(d) && d > 0.0 && d < 1e6) damage = d;
                } else if (cls == "IntValue" && nm == "Ammo") {
                    ammo = k.address;
                    weapon = true;
                } else if (cls == "IntValue" && nm == "MaxAmmo") {
                    max_ammo = k.address;
                }
                stack.push_back(k.address);
            }
        }

        g.tool = tool;
        g.resolved = now;
        g.rates = std::move(rates);
        g.ammo = ammo;
        g.max_ammo = max_ammo;
        g.weapon = weapon;
        g.damage = damage;

        if (first) {
            g.shooting = shooting;
            g.script_first = 0;
            g.search_next = 0;
            g.search_tries = 0;
            try { g.name = rbx_inst{ tool }.get_name(); } catch (...) { g.name.clear(); }
            logf("tool '%s': %s%s%s", g.name.c_str(), weapon ? "gun" : "not a gun",
                found.empty() ? "" : ",", found.c_str());
        }
    }

    // ------------------------------------------------------------------ script cooldown & tables search

    inline std::mutex                            s_search_mtx;
    inline std::vector<rapidfire::capture::Want> s_search_todo, s_search_done;
    inline bool                                  s_search_busy = false;

    struct Held
    {
        rapidfire::tables::Entry e;
        bool                     repeat{};
    };
    inline bool              s_tables_ask = false, s_tables_ready = false;
    inline std::vector<Held> s_tables_done;
    inline std::vector<std::string> s_tables_names;
    inline const char* const k_repeat_fields[] = { "StartShooting", "StartAiming" };

    inline std::string rivals_keep(std::vector<rapidfire::tables::Entry>& entries, const std::vector<std::string>& names)
    {
        std::vector<rapidfire::tables::Entry> out;
        std::vector<int> per(names.size(), 0);
        for (const rapidfire::tables::Entry& e : entries) {
            if (e.which < 0 || e.which >= (int)names.size()) continue;
            ++per[e.which];
            out.push_back(e);
        }
        entries.swap(out);
        std::string told;
        for (std::size_t k = 0; k < names.size() && told.size() < 400; ++k)
            if (per[k]) told += (told.empty() ? "" : ", ") + names[k] + " " + std::to_string(per[k]);
        return told;
    }

    inline void search_worker()
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        for (;;) {
            std::vector<rapidfire::capture::Want> wants;
            bool want_tables = false;
            {
                std::lock_guard<std::mutex> lk(s_search_mtx);
                wants.swap(s_search_todo);
                want_tables = s_tables_ask;
                s_tables_ask = false;
                if (wants.empty() && !want_tables) s_search_busy = false;
            }
            if (wants.empty() && !want_tables) {
                Sleep(40);
                continue;
            }
            const HANDLE h = proc_handle();
            auto read_bytes = [h](std::uint64_t a, void* out, std::size_t n) {
                return mem_read(a, out, n);
            };
            if (!wants.empty()) {
                std::uint64_t scanned = 0;
                const std::uint64_t t0 = GetTickCount64();
                int found = 0;
                if (h) {
                    try {
                        auto read_ptr = [h](std::uint64_t a) {
                            uint64_t p = 0;
                            mem_read(a, &p, sizeof(p));
                            return p;
                        };
                        if (place_id() == 75882626617183ULL) {
                            std::vector<std::string> names;
                            for(auto&w:wants)names.push_back(rbx_inst{w.tool}.get_name());
                            found=rapidfire::catalog::find(h,read_bytes,names,wants,&s_on);
                        }else found = rapidfire::capture::find(h, read_bytes, read_ptr, wants, &s_on, &scanned);
                    } catch (...) {}
                }
                logf("script cooldown search: %d of %d gun(s) found, %.0f MB read in %llu ms", found, (int)wants.size(),
                    scanned / 1048576.0, (unsigned long long)(GetTickCount64() - t0));
                std::lock_guard<std::mutex> lk(s_search_mtx);
                s_search_done.insert(s_search_done.end(), wants.begin(), wants.end());
            }
            if (want_tables) {
                std::uint64_t scanned = 0;
                const std::uint64_t t0 = GetTickCount64();
                std::vector<Held> found;
                std::string told;
                int repeats = 0;
                std::vector<std::string> names;
                if (h) {
                    try {
                        rapidfire::tables::Inner repeat;
                        repeat.table_key = "InputSpammingEnabled";
                        repeat.fields = k_repeat_fields;
                        repeat.count = 2;
                        std::vector<rapidfire::tables::Entry> entries = rapidfire::tables::find(h, read_bytes, "", names, &s_on, &scanned, &repeat);
                        told = rivals_keep(entries, names);
                        for (const rapidfire::tables::Entry& e : entries) found.push_back({ e, false });
                        for (const rapidfire::tables::Entry& e : repeat.found) found.push_back({ e, true });
                        repeats = (int)repeat.found.size();
                    } catch (...) { found.clear(); }
                }
                logf("rivals: %d weapon entries and %d hold-repeat delays found, %.0f MB read in %llu ms (%s)",
                    (int)found.size() - repeats, repeats, scanned / 1048576.0, (unsigned long long)(GetTickCount64() - t0), told.c_str());
                std::lock_guard<std::mutex> lk(s_search_mtx);
                s_tables_done.swap(found);
                s_tables_names = names;
                s_tables_ready = true;
            }
        }
    }

    // ------------------------------------------------------------------ Rivals : weapon data tables

    struct Rivals
    {
        std::vector<Held>          entries;
        std::vector<std::string>   names;
        std::uint64_t              next_search{};
        std::uint64_t              look_again{};
        std::uint64_t              character{};
        int                        tries{};
        bool                       asked{};
    };

    inline bool rivals_read(const rapidfire::tables::Entry& e, double* now_value)
    {
        std::uint8_t node[rapidfire::tables::k_node] = {};
        read_buf(e.node, node, sizeof(node));
        return rapidfire::tables::still(node, e, now_value);
    }

    inline void rivals_give_back(Rivals& rv)
    {
        int n = 0;
        for (const Held& hd : rv.entries) {
            double cur = 0.0;
            if (!rivals_read(hd.e, &cur)) continue;
            if (hd.e.vtag == 1) {
                const uint8_t orig_b = (uint8_t)(hd.e.original > 0.5 ? 1 : 0);
                uint8_t cur_b = 0;
                read_buf(hd.e.node, &cur_b, 1);
                if (cur_b != orig_b) write_mem<uint8_t>(hd.e.node, orig_b);
            } else {
                if (std::fabs(cur - hd.e.original) > 1e-4) write_mem<double>(hd.e.node, hd.e.original);
            }
            ++n;
        }
        if (n) logf("rivals: %d weapon value(s) given back to the game", n);
        rv = Rivals{};
        s_rv_held.store(0);
        s_rv_tries.store(0);
    }

    inline void rivals_hold(Rivals& rv, std::uint64_t now, double cd, std::uint64_t character)
    {
        if (good(character) && character != rv.character) {
            rv.character = character;
            rv.look_again = now + 2500;
        }
        {
            std::lock_guard<std::mutex> lk(s_search_mtx);
            if (s_tables_ready) {
                s_tables_ready = false;
                if (rv.asked) {
                    for (const Held& hd : s_tables_done) {
                        bool known = false;
                        for (const Held& x : rv.entries) known = known || x.e.node == hd.e.node;
                        if (!known) rv.entries.push_back(hd);
                    }
                    rv.names = s_tables_names;
                    rv.asked = false;
                    if (!rv.entries.empty()) rv.tries = 0;
                }
                s_tables_done.clear();
            }
            const bool due = rv.entries.empty() ? now >= rv.next_search : (rv.look_again && now >= rv.look_again);
            if (due && !rv.asked && !s_search_busy) {
                s_search_busy = true;
                s_tables_ask = true;
                rv.asked = true;
                rv.look_again = 0;
                if (rv.entries.empty()) rv.next_search = now + (++rv.tries <= 3 ? 3000 : 15000);
            }
        }
        int held = 0;
        const bool none = rivals_clicks();
        const bool hitbox_on = s_hitbox_exp.load();
        const bool no_spread_on = s_no_spread.load();
        const bool fast_reload_on = s_fast_reload.load();

        for (std::size_t i = 0; i < rv.entries.size();) {
            const rapidfire::tables::Entry& e = rv.entries[i].e;
            double cur = 0.0;
            if (!rivals_read(e, &cur)) {
                rv.entries.erase(rv.entries.begin() + i);
                continue;
            }
            if (rv.entries[i].repeat) {
                if (cur != 0.0) write_mem<double>(e.node, 0.0);
            } else if (e.kind == rapidfire::tables::Kind::Cooldown) {
                const double want = (none ? k_rivals_none : (cd < e.original ? cd : e.original));
                const double final_want = (want < 1e-6 ? 1e-7 : want);
                if (std::fabs(cur - final_want) > 1e-9) write_mem<double>(e.node, final_want);
            } else if (e.kind == rapidfire::tables::Kind::Hitbox) {
                double want = e.original;
                if (hitbox_on) {
                    const std::string& kn = (e.which >= 0 && e.which < (int)rv.names.size()) ? rv.names[e.which] : "";
                    if (kn == "ProjectileRaycastRadius") want = 10.0;
                    else if (kn == "AttackReach") want = 35.0;
                    else if (kn == "AttackConeAngle") want = 180.0;
                    else if (kn == "ProjectileMaxHits" || kn == "RaycastPierceCount") want = 12.0;
                    else if (kn == "ShootPellets") want = (e.original > 1.0 ? e.original * 2.0 : 8.0);
                    else if (kn == "ShootExplosionRadius") want = 50.0;
                }
                if (std::fabs(cur - want) > 1e-4) write_mem<double>(e.node, want);
            } else if (e.kind == rapidfire::tables::Kind::NoSpread) {
                if (e.vtag == 1) {
                    const std::string& kn = (e.which >= 0 && e.which < (int)rv.names.size()) ? rv.names[e.which] : "";
                    uint8_t want_b = (uint8_t)(e.original > 0.5 ? 1 : 0);
                    if (no_spread_on) {
                        if (kn == "ProjectileWallClipPreventionEnabled") want_b = 0;
                        else if (kn == "ShootSpreadConsistent") want_b = 1;
                    }
                    uint8_t cur_b = 0;
                    read_buf(e.node, &cur_b, 1);
                    if (cur_b != want_b) write_mem<uint8_t>(e.node, want_b);
                } else {
                    const std::string& kn = (e.which >= 0 && e.which < (int)rv.names.size()) ? rv.names[e.which] : "";
                    double want = e.original;
                    if (no_spread_on) {
                        if (kn == "ShootSpread" || kn == "ShootRecoil" || kn == "AimSpreadMultiplier") want = 0.0;
                        else if (kn == "ShootAccuracy") want = 1.0;
                    }
                    if (std::fabs(cur - want) > 1e-4) write_mem<double>(e.node, want);
                }
            } else if (e.kind == rapidfire::tables::Kind::FastReload) {
                double want = e.original;
                if (fast_reload_on) {
                    const std::string& kn = (e.which >= 0 && e.which < (int)rv.names.size()) ? rv.names[e.which] : "";
                    if (kn == "ChargeReleaseReloadTime") want = 0.001;
                }
                if (std::fabs(cur - want) > 1e-4) write_mem<double>(e.node, want);
            }
            ++held;
            ++i;
        }
        const int before = s_rv_held.load();
        if (held != before && held)
            logf("rivals: %d weapon value(s) held (cooldowns at %.3f s%s, hitbox: %s, no spread: %s)",
                held, cd, none ? " = none, clicks added" : "",
                hitbox_on ? "ON" : "OFF", no_spread_on ? "ON" : "OFF");
        if (!held && before) {
            logf("rivals: the weapon data is no longer where it was (new server ?), looking for it again");
            rv.next_search = now + 1000;
        }
        s_rv_held.store(held);
        s_rv_tries.store(held ? 0 : rv.tries - (rv.asked ? 1 : 0));
    }

    inline bool script_block(const Gun& g, std::uint8_t* block)
    {
        if (!g.script_first) return false;
        std::memset(block, 0, rapidfire::capture::k_block);
        read_buf(g.script_first - rapidfire::capture::k_header, block, rapidfire::capture::k_block);
        const int layout = rapidfire::capture::layout_of(block);
        const auto tool = layout >= 0 ? read_mem<std::uint64_t>(rapidfire::capture::tool_userdata(block) + rapidfire::capture::k_instance_in_userdata) : 0;
        if (layout != g.script_layout || tool != g.tool) {
            logf("capture expired '%s': layout %d/%d tool %llX/%llX header %02X%02X%02X%02X%02X cd %.6g damage %.6g",
                g.name.c_str(), layout, g.script_layout, (unsigned long long)tool, (unsigned long long)g.tool,
                block[0],block[1],block[2],block[3],block[4],
                rapidfire::capture::slot_number(block+rapidfire::capture::k_header,rapidfire::capture::cooldown_slot(g.script_layout)),
                rapidfire::capture::slot_number(block+rapidfire::capture::k_header,rapidfire::capture::damage_slot(g.script_layout)));
            return false;
        }
        return true;
    }

    inline bool set_script_cooldown(Gun& g, double value)
    {
        if(g.script_layout==2){
            uint8_t node[32]{};if(!read_buf(g.script_first,node,32))return false;
            uint32_t vt,kt;uint64_t key;double current;
            memcpy(&vt,node+12,4);memcpy(&kt,node+28,4);memcpy(&key,node+16,8);memcpy(&current,node,8);
            auto rd=[](uint64_t a,void*b,size_t n){return read_buf(a,b,n);};
            if(vt!=3||(kt&15)!=6||rapidfire::catalog::text(rd,key)!="Cooldown"||!std::isfinite(current)||current<0||current>5)return false;
            const double target=value<0?cooldown():value;
            return current==target||write_mem<double>(g.script_first,target);
        }
        std::uint8_t block[rapidfire::capture::k_block];
        if (!script_block(g, block)) {
            g.script_first = 0;
            return false;
        }
        if (rapidfire::capture::slot_number(block + rapidfire::capture::k_header, rapidfire::capture::cooldown_slot(g.script_layout)) != value)
            return write_mem<double>(g.script_first + rapidfire::capture::cooldown_slot(g.script_layout) * rapidfire::capture::k_slot, value);
        return true;
    }

    inline int hold_rates(const Gun& g, double cd)
    {
        const std::uintptr_t o = value_offset();
        if (!o) return 0;
        int n = 0;
        for (const Rate& r : g.rates) {
            const double want = cd < r.original ? cd : r.original;
            const double cur = read_mem<double>(r.addr + o);
            if (!is_cooldown(cur)) continue;
            if (std::fabs(cur - want) > 1e-9) write_mem<double>(r.addr + o, want);
            ++n;
        }
        return n;
    }

    inline void give_back(std::unordered_map<std::uint64_t, Gun>& guns)
    {
        const std::uintptr_t o = value_offset();
        int n = 0, scripts = 0;
        for (auto& entry : guns) {
            Gun& g = entry.second;
            if (g.script_first && set_script_cooldown(g, g.script_original)) ++scripts;
            g.script_first = 0;
            g.search_next = 0;
            g.search_tries = 0;
            if (!o) continue;
            for (const Rate& r : g.rates) {
                const double cur = read_mem<double>(r.addr + o);
                if (!is_cooldown(cur) || std::fabs(cur - r.original) <= 1e-9) continue;
                write_mem<double>(r.addr + o, r.original);
                ++n;
            }
        }
        if (n || scripts) logf("rapid fire off: %d fire-rate value(s) and %d script cooldown(s) given back to the game", n, scripts);
    }

    // ------------------------------------------------------------------ Body / Auto reload

    struct Body
    {
        std::uint64_t character{}, resolved{};
        std::uint64_t reload{};
        std::uint64_t shots{};
    };

    inline void resolve_body(Body& b, std::uint64_t ch, std::uint64_t now)
    {
        if (b.character == ch && now - b.resolved < 2000) return;
        b = Body{};
        b.character = ch;
        b.resolved = now;
        if (!good(ch)) return;
        try {
            const rbx_inst effects = rbx_inst{ ch }.find_first_child("BodyEffects");
            if (!good(effects.address)) return;
            const rbx_inst reload = effects.find_first_child("Reload");
            if (good(reload.address) && reload.get_class_name() == "BoolValue") b.reload = reload.address;
            const rbx_inst shots = effects.find_first_child("GunShotChanges");
            if (good(shots.address) && shots.get_class_name() == "IntValue") b.shots = shots.address;
        } catch (...) {}
    }

    inline bool game_in_front()
    {
        if (s_menu_open.load()) return false;
        const HWND fg = GetForegroundWindow();
        DWORD pid = 0;
        if (fg) GetWindowThreadProcessId(fg, &pid);
        return pid && Driver && pid == Driver->Get_Process();
    }

    inline void press_key(WORD vk)
    {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = vk;
        in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
        SendInput(1, &in, sizeof(INPUT));
        Sleep(25);
        in.ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(1, &in, sizeof(INPUT));
    }

    inline std::uint64_t resolve_lp()
    {
        if (Globals::LocalPlayer.Player.Address)
            return Globals::LocalPlayer.Player.Address;
        const uintptr_t pls = Globals::Players.Address;
        if (good(pls))
        {
            const uintptr_t lp = Globals::Players.Get_Local_Player().Address;
            if (good(lp))
                return lp;
        }
        return 0;
    }

    inline std::uint64_t resolve_char(std::uint64_t lp)
    {
        if (good(lp))
        {
            const uintptr_t ch = SDK::Instance(lp).Character().Address;
            if (good(ch))
                return ch;
        }
        if (Globals::LocalPlayer.Character.Address)
            return Globals::LocalPlayer.Character.Address;
        return 0;
    }

    inline void list_tools(std::uint64_t parent, bool in_hand, std::vector<std::pair<std::uint64_t, bool>>& out)
    {
        if (!good(parent)) return;
        std::vector<rbx_inst> kids;
        try { kids = rbx_inst{ parent }.get_children(); } catch (...) { return; }
        for (auto& k : kids) {
            if (!good(k.address) || out.size() >= 64) continue;
            try {
                if (k.get_class_name() == "Tool") out.push_back({ k.address, in_hand });
            } catch (...) {}
        }
    }

    inline void scan_worker()
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        logf("rapid fire: started (Value offset 0x%zX)", (std::size_t)value_offset());
        std::unordered_map<std::uint64_t, Gun> guns;
        std::vector<std::pair<std::uint64_t, bool>> found;
        std::vector<rapidfire::capture::Want> ask, done;
        Rivals rv;
        Body body;
        std::uint64_t reload_next = 0;
        bool was_on = false, was_rv = false, had_gun = false;
        for (;;) {
            Sleep(30);
            try {
                const bool on = s_on.load();
                {
                    const std::uintptr_t go = Offsets::DataModel::GameId;
                    const uintptr_t dm = Globals::Datamodel.Address;
                    const bool rivals_place = ::Rivals::IsRivals()
                        || Globals::GameID == ::Rivals::kPlaceId;
                    const bool rivals_universe = go && good(dm)
                        && read_mem<std::uint64_t>(dm + go) == k_rivals_universe;
                    s_in_rivals.store(on && (rivals_place || rivals_universe));
                }
                const bool want_cd = on && mode() == 0;
                const bool want_rv = on && mode() == 1;
                const bool want_reload = want_cd && s_auto_reload.load();
                if (was_on && !want_cd) give_back(guns);
                if (was_rv && !want_rv) rivals_give_back(rv);
                was_on = want_cd;
                was_rv = want_rv;
                if (want_rv && good(Globals::Datamodel.Address))
                    rivals_hold(rv, GetTickCount64(), cooldown(), resolve_char(resolve_lp()));
                if ((!want_cd && !want_reload) || !good(Globals::Datamodel.Address)) {
                    s_gun_seen.store(0);
                    s_values.store(0);
                    s_scripts.store(0);
                    s_hand_free.store(false);
                    guns.clear();
                    had_gun = false;
                    Sleep(100);
                    continue;
                }

                const std::uint64_t lp = resolve_lp();
                const std::uint64_t ch = resolve_char(lp);
                s_has_char.store(good(ch));

                found.clear();
                if (good(lp)) {
                    std::uint64_t backpack = 0;
                    try { backpack = rbx_inst{ lp }.find_first_child("Backpack").address; } catch (...) {}
                    list_tools(backpack, false, found);
                }
                list_tools(ch, true, found);

                const std::uint64_t now = GetTickCount64();
                const double cd = cooldown();

                done.clear();
                {
                    std::lock_guard<std::mutex> lk(s_search_mtx);
                    done.swap(s_search_done);
                }
                for (const rapidfire::capture::Want& w : done) {
                    const auto it = guns.find(w.tool);
                    if (it == guns.end() || it->second.script_first) continue;
                    Gun& g = it->second;
                    if (!w.first) {
                        logf("tool '%s': the script's cooldown was not found (try %d of %d)", g.name.c_str(), g.search_tries, k_search_tries);
                        continue;
                    }
                    g.script_first = w.first;
                    g.script_layout = w.layout;
                    g.script_original = is_cooldown(w.cooldown) ? w.cooldown : (is_cooldown(g.shooting) ? g.shooting : 0.1);
                    logf("tool '%s': the script keeps a cooldown of %.3f at 0x%llX, removed", g.name.c_str(), w.cooldown,
                        (unsigned long long)(w.first + (g.script_layout == 2 ? 0 : rapidfire::capture::cooldown_slot(g.script_layout) * rapidfire::capture::k_slot)));
                }

                resolve_body(body, ch, now);
                const std::uintptr_t vo = value_offset();
                const bool reloading = body.reload && vo && read_mem<std::uint8_t>(body.reload + vo) != 0;
                if (body.shots && vo) s_server_shots.store(read_mem<std::int32_t>(body.shots + vo));

                bool gun_in_hand = false, hand_free = false;
                const Gun* empty = nullptr;
                int held = 0, scripts = 0;
                ask.clear();
                for (const auto& [addr, in_hand] : found) {
                    Gun& g = guns[addr];
                    if (g.tool != addr || now - g.resolved > 2000) resolve(g, addr, now);
                    if (want_cd) {
                        held += hold_rates(g, cd);
                        const bool free_now = g.script_first && set_script_cooldown(g, k_no_cooldown);
                        if (!free_now && g.weapon && g.search_tries < k_search_tries && now >= g.search_next) {
                            rapidfire::capture::Want w;
                            w.tool = addr;
                            w.cooldown = g.shooting;
                            w.damage = g.damage;
                            ask.push_back(w);
                        }
                        if (free_now) ++scripts;
                        if (in_hand && free_now) hand_free = true;
                    }
                    if (in_hand && g.ammo && vo) {
                        const int a = read_mem<std::int32_t>(g.ammo + vo);
                        if (g.last_ammo > a && g.last_ammo - a <= 64) s_ammo_used.fetch_add(g.last_ammo - a);
                        g.last_ammo = a;
                        if (a == 0 && g.max_ammo && read_mem<std::int32_t>(g.max_ammo + vo) > 0) empty = &g;
                    } else {
                        g.last_ammo = -1;
                    }
                    if (in_hand && g.weapon) gun_in_hand = true;
                }

                if (want_reload && empty && !reloading && now >= reload_next && game_in_front()) {
                    reload_next = now + 600;
                    press_key('R');
                    if (s_reloads.fetch_add(1) < 30)
                        logf("auto reload: '%s' is empty, R pressed", empty->name.c_str());
                }
                if (!ask.empty()) {
                    std::lock_guard<std::mutex> lk(s_search_mtx);
                    if (!s_search_busy) {
                        s_search_busy = true;
                        s_search_todo = ask;
                        for (const rapidfire::capture::Want& w : ask) {
                            Gun& g = guns[w.tool];
                            g.search_next = now + (++g.search_tries <= 3 ? 2000 : 15000);
                        }
                    }
                }
                for (auto it = guns.begin(); it != guns.end();) {
                    bool alive = false;
                    for (const auto& f : found)
                        if (f.first == it->first) { alive = true; break; }
                    it = alive ? std::next(it) : guns.erase(it);
                }

                s_tools.store((int)found.size());
                s_values.store(held);
                s_scripts.store(scripts);
                s_hand_free.store(hand_free);
                s_gun_seen.store(gun_in_hand ? now : 0);
                if (gun_in_hand != had_gun) {
                    had_gun = gun_in_hand;
                    logf(gun_in_hand ? "gun in hand (%d tools, %d fire-rate values held at %.3f)" : "no gun in hand (%d tools, %d fire-rate values held at %.3f)",
                        (int)found.size(), held, cd);
                }
            } catch (...) {}
        }
    }

    // ------------------------------------------------------------------ the real state of the left button

    inline LRESULT CALLBACK mouse_hook(int code, WPARAM wp, LPARAM lp)
    {
        if (code == HC_ACTION && lp && (wp == WM_LBUTTONDOWN || wp == WM_LBUTTONUP)) {
            const MSLLHOOKSTRUCT* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
            if (m->flags & LLMHF_INJECTED) s_hook_injected.fetch_add(1);
            else s_phys_down.store(wp == WM_LBUTTONDOWN);
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }

    inline void hook_worker()
    {
        HHOOK hook = nullptr;
        bool said = false;
        for (;;) {
            const bool want = clicking();
            const bool reset = s_hook_reset.exchange(false);
            if (hook && (!want || reset)) {
                UnhookWindowsHookEx(hook);
                hook = nullptr;
                s_hook_ok.store(false);
                s_phys_down.store(false);
            }
            if (want && !hook) {
                s_phys_down.store((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
                hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_hook, GetModuleHandleW(nullptr), 0);
                s_hook_ok.store(hook != nullptr);
                if (!hook && !said) {
                    said = true;
                    logf("auto-fire: the mouse hook could not be installed (error %lu)", GetLastError());
                }
            }
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            MsgWaitForMultipleObjects(0, nullptr, FALSE, hook ? 25 : (want ? 2000 : 100), QS_ALLINPUT);
        }
    }

    // ------------------------------------------------------------------ the clicks

    inline double now_ms()
    {
        static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000.0 / (double)f.QuadPart; }();
        LARGE_INTEGER c;
        QueryPerformanceCounter(&c);
        return (double)c.QuadPart * k;
    }

    inline void wait_ms(HANDLE timer, double ms)
    {
        if (ms <= 0.0) return;
        if (timer) {
            LARGE_INTEGER due;
            due.QuadPart = -(LONGLONG)(ms * 10000.0);
            if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) {
                WaitForSingleObject(timer, (DWORD)ms + 20);
                return;
            }
        }
        Sleep(ms < 1.0 ? 1 : (DWORD)(ms + 0.5));
    }

    inline bool is_down()
    {
        if (s_hook_ok.load() && s_phys_down.load()) return true;
        return (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    }

    inline bool wait_held(HANDLE timer, double until)
    {
        for (;;) {
            if (!is_down()) return false;
            const double left = until - now_ms();
            if (left <= 0.0) return true;
            wait_ms(timer, left > 3.0 ? 3.0 : left);
        }
    }

    inline void click(bool down)
    {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
        SendInput(1, &in, sizeof(INPUT));
    }

    inline const char* blocked()
    {
        if (s_menu_open.load()) return "the menu is open";
        if (mode() == 0) {
            const std::uint64_t seen = s_gun_seen.load();
            if (!seen || GetTickCount64() - seen > k_gun_fresh_ms) return "no gun in hand";
        }
        if (!game_in_front()) return "Roblox is not the window in front";
        return nullptr;
    }

    inline void fire_worker()
    {
        constexpr DWORD k_high_resolution = 0x00000002;
        const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, k_high_resolution, TIMER_ALL_ACCESS);
        double held_since = 0.0;
        bool was_down = false;
        const char* said = nullptr;
        int bursts = 0;
        struct Told { bool wait; int clicks; double took, period; bool free_gun; int ammo0, shots0; double at; bool rivals; } told{};
        const auto tell = [&](bool at_once) {
            if (!told.wait || (!at_once && now_ms() - told.at < 200.0)) return;
            told.wait = false;
            if (told.rivals)
                logf("auto-fire (rivals): %d clicks in %.0f ms (one every %.0f ms)%s", told.clicks, told.took, told.period,
                    bursts == k_logged_bursts ? " - later bursts are not logged" : "");
            else
                logf("auto-fire: %d clicks in %.0f ms (one every %.0f ms), gun cooldown %s, ammo used %d%s", told.clicks, told.took,
                    told.period, told.free_gun ? "removed" : "still on", s_ammo_used.load() - told.ammo0,
                    bursts == k_logged_bursts ? " - later bursts are not logged" : "");
        };
        for (;;) {
            tell(false);
            if (!clicking()) {
                was_down = false;
                Sleep(15);
                continue;
            }
            if (!is_down()) {
                was_down = false;
                wait_ms(timer, 2.0);
                continue;
            }
            if (!was_down) {
                was_down = true;
                held_since = now_ms();
            }
            const double start_after = (mode() == 1 ? 0.0 : (period_ms() >= 10.0 ? k_hold_ms : 50.0 + (period_ms() - k_min_period_ms) * 10.0));
            if (start_after > 0.0 && now_ms() - held_since < start_after) {
                wait_ms(timer, 2.0);
                continue;
            }
            if (const char* why = blocked()) {
                if (why != said) {
                    said = why;
                    logf("hold ignored: %s", why);
                }
                wait_ms(timer, 5.0);
                continue;
            }
            said = nullptr;
            tell(true);

            const double period = period_ms();
            const double gap = period * 0.4 < 0.7 ? 0.7 : (period * 0.4 > 8.0 ? 8.0 : period * 0.4);
            const double t0 = now_ms();
            const int ammo0 = s_ammo_used.load();
            const int shots0 = s_server_shots.load();
            const bool free_gun = s_hand_free.load();
            double next = t0;
            int clicks = 0;
            while (clicking() && is_down() && !blocked()) {
                click(false);
                wait_ms(timer, gap);
                if (!is_down()) break;
                click(true);
                ++clicks;
                next += period;
                if (next < now_ms() + 1.0) next = now_ms() + 1.0;
                if (!wait_held(timer, next)) break;
            }
            click(false);
            if (bursts < k_logged_bursts) {
                ++bursts;
                told = { true, clicks, now_ms() - t0, period, free_gun, ammo0, shots0, now_ms(), mode() == 1 };
            }
        }
    }

    inline void ensure_started()
    {
        if (!s_started.exchange(true)) {
            try {
                std::thread(scan_worker).detach();
                std::thread(search_worker).detach();
                std::thread(hook_worker).detach();
                std::thread(fire_worker).detach();
            } catch (...) {}
        }
    }
} // namespace rf_impl

void ScanNow()
{
    std::lock_guard<std::mutex> lk(rf_impl::s_search_mtx);
    rf_impl::s_tables_ask = true;
    rf_impl::s_search_busy = false;
}

void GetStatus(char* out, int cap)
{
    if (!out || cap <= 0)
        return;
    char buf[200] = {};
    if (rf_impl::mode() == 1) {
        const int held = rf_impl::s_rv_held.load();
        if (held > 0) {
            std::snprintf(buf, sizeof(buf), "Rivals: %d values held | Full Rapid (%d cps)%s%s",
                held, (int)(1000.0 / rf_impl::period_ms() + 0.5),
                rf_impl::s_hitbox_exp.load() ? " + Hitbox" : "",
                rf_impl::s_no_spread.load() ? " + NoSpread" : "");
        } else if (rf_impl::s_rv_tries.load() > 0) {
            std::snprintf(buf, sizeof(buf), "Rivals: scanning memory...");
        } else {
            std::snprintf(buf, sizeof(buf), "Rivals: looking for weapon data...");
        }
    } else {
        const int rate = (int)(1000.0 / rf_impl::period_ms() + 0.5);
        const std::uint64_t seen = rf_impl::s_gun_seen.load();
        const bool gun = seen && GetTickCount64() - seen <= rf_impl::k_gun_fresh_ms;
        if (!rf_impl::s_has_char.load())
            std::snprintf(buf, sizeof(buf), "Waiting for character");
        else if (!rf_impl::s_hook_ok.load())
            std::snprintf(buf, sizeof(buf), "Mouse hook not installed: no auto fire");
        else if (gun && rf_impl::s_hand_free.load())
            std::snprintf(buf, sizeof(buf), "Gun in hand: hold left click (%d clicks/s, gun cooldown removed)", rate);
        else if (gun)
            std::snprintf(buf, sizeof(buf), "Gun in hand: hold left click (%d clicks/s, gun cooldown still on)", rate);
        else
            std::snprintf(buf, sizeof(buf), "No gun equipped (%d tools, %d cached cooldowns held)", (int)rf_impl::s_tools.load(), (int)rf_impl::s_scripts.load());
    }
    strncpy_s(out, cap, buf, _TRUNCATE);
}

void RunService()
{
    rf_impl::ensure_started();
    while (true)
    {
        const bool attached = Driver && Driver->Get_Handle() && Globals::Datamodel.Address;
        rf_impl::s_on.store(Globals::Settings::RapidFire_Enabled && attached);
        rf_impl::s_custom_cd.store(Globals::Settings::RapidFire_Cooldown);
        rf_impl::s_game_setting.store(Globals::Settings::RapidFire_Game);
        rf_impl::s_menu_open.store(Graphic && Graphic->Running);
        rf_impl::s_hitbox_exp.store(Globals::Settings::RapidFire_HitboxExp);
        rf_impl::s_no_spread.store(Globals::Settings::RapidFire_NoSpread);
        rf_impl::s_fast_reload.store(Globals::Settings::RapidFire_FastReload);
        rf_impl::s_auto_reload.store(Globals::Settings::RapidFire_AutoReload);
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
}

} // namespace RapidFire

#pragma optimize("", on)
