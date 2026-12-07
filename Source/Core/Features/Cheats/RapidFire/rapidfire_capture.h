// ============================================================
//  rapidfire_capture.h - Da Hood script capture + Rivals Luau table scanner
//  High-performance memory scanner for tropical.dll
// ============================================================
#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <windows.h>

namespace rapidfire::capture
{
    constexpr int         k_slots = 11, k_cooldown_slot = 1, k_tool_slot = 7, k_damage_slot = 10;
    constexpr std::size_t k_header = 0x20, k_slot = 16;
    constexpr std::size_t k_block = k_header + k_slots * k_slot;
    constexpr std::size_t k_instance_in_userdata = 0x10;
    constexpr std::size_t k_chunk = 4u << 20;

    struct Want
    {
        std::uint64_t tool{};
        std::uint64_t first{};      // out : address of the first captured value, 0 = not found
        double        cooldown{};   // out : what the script holds
        double        damage{};     // out : the damage it sends with every shot
        int           layout{ 0 };
    };

    inline std::uint32_t slot_tag(const std::uint8_t* slots, int i)
    {
        std::uint32_t t;
        std::memcpy(&t, slots + i * k_slot + 12, 4);
        return t;
    }

    inline std::uint64_t slot_bits(const std::uint8_t* slots, int i)
    {
        std::uint64_t v;
        std::memcpy(&v, slots + i * k_slot, 8);
        return v;
    }

    inline double slot_number(const std::uint8_t* slots, int i)
    {
        double v;
        std::memcpy(&v, slots + i * k_slot, 8);
        return v;
    }

    inline int tool_slot(int layout) { return layout == 1 ? 5 : 7; }
    inline int cooldown_slot(int layout) { return layout == 1 ? 0 : 1; }
    inline int damage_slot(int layout) { return layout == 1 ? 8 : 10; }

    inline int classify_block(const std::uint8_t* block)
    {
        if (block[0] == 0 || block[3] != 0) return 0;
        const std::uint8_t count = block[4];
        if (count == 11) {
            const std::uint8_t* s = block + k_header;
            const std::uint32_t num = slot_tag(s, 1), obj = slot_tag(s, 7);
            if (num != obj && num <= 64 && obj <= 64 && slot_tag(s, 10) == num) {
                bool ok = true;
                for (int i : { 2, 4, 5, 8, 9 }) if (slot_tag(s, i) != obj) { ok = false; break; }
                if (ok) {
                    const double cd = slot_number(s, 1), dmg = slot_number(s, 10);
                    if (std::isfinite(cd) && cd > -100.0 && cd < 100.0 && std::isfinite(dmg) && dmg > 0.0 && dmg < 1e7)
                        return 0; // standard 11-slot layout
                }
            }
        } else if (count >= 9 && count <= 14) {
            const std::uint8_t* s = block + k_header;
            const std::uint32_t num = slot_tag(s, 0), obj = slot_tag(s, 5);
            if (num != obj && num <= 64 && obj <= 64 && slot_tag(s, 8) == num) {
                const double cd = slot_number(s, 0), dmg = slot_number(s, 8);
                if (std::isfinite(cd) && cd > -100.0 && cd < 100.0 && std::isfinite(dmg) && dmg > 0.0 && dmg < 1e7)
                    return 1; // alternate shotgun/revised layout
            }
        }
        return -1;
    }

    inline int layout_of(const std::uint8_t* block) { return classify_block(block); }
    inline bool looks_right(const std::uint8_t* block) { return classify_block(block) >= 0; }
    inline std::uint64_t tool_userdata(const std::uint8_t* block, int layout = 0) {
        return slot_bits(block + k_header, tool_slot(layout));
    }

    template <class ReadBytes, class ReadPtr>
    int find(HANDLE process, ReadBytes&& read_bytes, ReadPtr&& read_ptr, std::vector<Want>& wants,
        const std::atomic<bool>* keep_going = nullptr, std::uint64_t* scanned = nullptr)
    {
        constexpr std::size_t k_back = 0x100;
        constexpr std::uint64_t k_mask = 0x000000FF00000000ULL;
        std::vector<std::uint8_t> buf(k_chunk + k_back);
        int found = 0;
        std::uint64_t total = 0, a = 0x10000;
        MEMORY_BASIC_INFORMATION mbi{};
        while (a < 0x7FFFFFFF0000ULL && found < (int)wants.size()
            && VirtualQueryEx(process, reinterpret_cast<LPCVOID>(a), &mbi, sizeof(mbi)) == sizeof(mbi)) {
            const std::uint64_t base = reinterpret_cast<std::uint64_t>(mbi.BaseAddress), size = mbi.RegionSize;
            if (!size) break;
            a = base + size;
            if (mbi.State != MEM_COMMIT || mbi.Type != MEM_PRIVATE || mbi.Protect != PAGE_READWRITE) continue;
            for (std::uint64_t o = 0; o < size && found < (int)wants.size(); o += k_chunk) {
                if (keep_going && !keep_going->load()) return found;
                const std::uint64_t w0 = o >= k_back ? o - k_back : 0;
                const std::uint64_t w1 = o + k_chunk < size ? o + k_chunk : size;
                const std::size_t n = static_cast<std::size_t>(w1 - w0);
                if (n < k_block || !read_bytes(base + w0, buf.data(), n)) continue;
                total += w1 - o;
                std::size_t p = static_cast<std::size_t>(o - w0);
                p = p >= k_block ? (p - k_block) & ~std::size_t(7) : 0;
                for (; p + k_block <= n; p += 8) {
                    std::uint64_t v;
                    std::memcpy(&v, buf.data() + p, 8);
                    const std::uint8_t num_upvals = static_cast<std::uint8_t>(v >> 32);
                    if (num_upvals < 9 || num_upvals > 14 || !(v & 0xFF)) continue;
                    const std::uint8_t* block = buf.data() + p;
                    const int layout = classify_block(block);
                    if (layout < 0) continue;
                    const std::uint64_t tool = read_ptr(tool_userdata(block, layout) + k_instance_in_userdata);
                    for (Want& w : wants) {
                        if (w.first || w.tool != tool) continue;
                        const double cd = slot_number(block + k_header, cooldown_slot(layout));
                        const double dmg = slot_number(block + k_header, damage_slot(layout));
                        w.layout = layout;
                        w.first = base + w0 + p + k_header;
                        w.cooldown = cd;
                        w.damage = dmg;
                        ++found;
                    }
                }
            }
        }
        if (scanned) *scanned = total;
        return found;
    }
}

// ============================================================
//  Rivals : weapon data tables in Lua memory
// ============================================================
namespace rapidfire::tables
{
    constexpr std::size_t   k_node = 32, k_string_len = 0x14, k_string_text = 0x18;
    constexpr std::uint32_t k_number = 3;         // Luau LUA_TNUMBER
    constexpr std::uint32_t k_boolean = 1;        // Luau LUA_TBOOLEAN
    constexpr std::uint32_t k_string_tag = 6;     // Luau LUA_TSTRING
    constexpr std::uint32_t k_table_tag = 7;      // Luau LUA_TTABLE
    constexpr int           k_around = 40, k_need = 3;
    constexpr std::size_t   k_name_max = 48;
    constexpr std::size_t   k_chunk = 4u << 20, k_back = 0x100, k_again = 0x40;

    inline const char* const k_proof[] = {
        "WalkSpeedMultiplier", "CanEliminate", "ShootRecoil", "ShootSpread", "ShootPellets", "IsRaycast", "MaxAmmo",
        "AimSpeed", "ShootSpreadConsistent", "InputSpammingEnabled", "EquipCooldown", "ShootDamage", "ShootAccuracy",
        "QuickAttackInputsEasy", "RaycastBounceCount", "AimFOVOffset", "NumEmptyReloadFiles", "ShootExplosionDamage",
        "QuickAttackInputs", "MobileInputSettings", "AttackDamage", "AttackReach", "NeedsAmmoToAttack", "AttackMaxHits",
    };

    enum class Kind
    {
        Cooldown,
        RepeatDelay,
        Hitbox,
        NoSpread,
        FastReload,
        Other
    };

    struct Entry
    {
        std::uint64_t node{};
        std::uint64_t key{};
        std::uint32_t key_tag{ 6 };
        int           which{ -1 };
        double        original{};
        Kind          kind{ Kind::Cooldown };
        std::uint32_t vtag{ 3 };
    };

    inline bool match_target_key(const char* t, std::size_t len, Kind& kind, std::uint32_t& vtag)
    {
        vtag = 3;
        // Cooldown keys
        if (len >= 8 && std::memcmp(t + len - 8, "Cooldown", 8) == 0) {
            if (len == 13 && std::memcmp(t, "EquipCooldown", 13) == 0) return false;
            kind = Kind::Cooldown; return true;
        }
        if (len == 11 && std::memcmp(t, "AttackDelay", 11) == 0) {
            kind = Kind::Cooldown; return true;
        }
        // Hitbox expansion keys
        if (len == 22 && std::memcmp(t, "ProjectileRaycastRadius", 22) == 0) {
            kind = Kind::Hitbox; return true;
        }
        if (len == 11 && std::memcmp(t, "AttackReach", 11) == 0) {
            kind = Kind::Hitbox; return true;
        }
        if (len == 15 && std::memcmp(t, "AttackConeAngle", 15) == 0) {
            kind = Kind::Hitbox; return true;
        }
        if (len == 17 && std::memcmp(t, "ProjectileMaxHits", 17) == 0) {
            kind = Kind::Hitbox; return true;
        }
        if (len == 18 && std::memcmp(t, "RaycastPierceCount", 18) == 0) {
            kind = Kind::Hitbox; return true;
        }
        // No Spread / No Recoil keys
        if (len == 11 && std::memcmp(t, "ShootSpread", 11) == 0) {
            kind = Kind::NoSpread; return true;
        }
        if (len == 11 && std::memcmp(t, "ShootRecoil", 11) == 0) {
            kind = Kind::NoSpread; return true;
        }
        if (len == 13 && std::memcmp(t, "ShootAccuracy", 13) == 0) {
            kind = Kind::NoSpread; return true;
        }
        if (len == 21 && std::memcmp(t, "ShootSpreadConsistent", 21) == 0) {
            kind = Kind::NoSpread; vtag = 1; return true;
        }
        // Fast Instant Reload keys
        if (len == 23 && std::memcmp(t, "ChargeReleaseReloadTime", 23) == 0) {
            kind = Kind::FastReload; return true;
        }
        return false;
    }

    inline bool still(const std::uint8_t* node, const Entry& e, double* value)
    {
        std::uint64_t key;
        std::uint32_t vtag, ktag;
        std::memcpy(&key, node + 16, 8);
        std::memcpy(&vtag, node + 12, 4);
        std::memcpy(&ktag, node + 28, 4);
        if (key != e.key || (ktag & 0xF) != 6) return false;
        if (e.vtag == 3) {
            std::memcpy(value, node, 8);
            return vtag == 3 && std::isfinite(*value);
        } else if (e.vtag == 1) {
            *value = (double)(node[0] ? 1.0 : 0.0);
            return vtag == 1;
        }
        return false;
    }

    template <class ReadBytes, class Fn>
    std::uint64_t walk(HANDLE process, ReadBytes&& read_bytes, const std::atomic<bool>* keep_going, Fn&& fn)
    {
        std::vector<std::uint8_t> buf(k_chunk + k_back);
        std::uint64_t total = 0, a = 0x10000;
        MEMORY_BASIC_INFORMATION mbi{};
        while (a < 0x7FFFFFFF0000ULL && VirtualQueryEx(process, reinterpret_cast<LPCVOID>(a), &mbi, sizeof(mbi)) == sizeof(mbi)) {
            const std::uint64_t base = reinterpret_cast<std::uint64_t>(mbi.BaseAddress), size = mbi.RegionSize;
            if (!size) break;
            a = base + size;
            if (mbi.State != MEM_COMMIT || mbi.Protect != PAGE_READWRITE) continue;
            for (std::uint64_t o = 0; o < size; o += k_chunk) {
                if (keep_going && !keep_going->load()) return total;
                const std::uint64_t w0 = o >= k_back ? o - k_back : 0;
                const std::uint64_t w1 = o + k_chunk < size ? o + k_chunk : size;
                const std::size_t n = static_cast<std::size_t>(w1 - w0);
                if (n < 0x40 || !read_bytes(base + w0, buf.data(), n)) continue;
                total += w1 - o;
                const std::size_t from = static_cast<std::size_t>(o - w0);
                fn(base + w0, buf.data(), n, from >= k_again ? from - k_again : 0);
            }
        }
        return total;
    }

    struct Inner
    {
        const char*        table_key{};
        const char* const* fields{};
        int                count{};
        std::vector<Entry> found;
    };
    constexpr std::uint32_t k_table = 7;
    constexpr std::size_t   k_table_log2 = 6, k_table_entries = 0x18;

    template <class ReadBytes>
    std::vector<Entry> find(HANDLE process, ReadBytes&& read_bytes, const char* suffix, std::vector<std::string>& names,
        const std::atomic<bool>* keep_going = nullptr, std::uint64_t* scanned = nullptr, Inner* inner = nullptr)
    {
        struct Str { std::uint64_t obj; int which; Kind kind; std::uint32_t vtag; bool is_inner; };
        std::vector<Str> strings;
        const std::size_t slen = suffix ? std::strlen(suffix) : 0, ilen = inner ? std::strlen(inner->table_key) : 0;
        names.clear();
        if (inner) inner->found.clear();

        // Pass 1: String harvest
        std::uint64_t total = walk(process, read_bytes, keep_going, [&](std::uint64_t at, const std::uint8_t* b, std::size_t n, std::size_t from) {
            std::size_t p = from < k_string_text ? k_string_text : from;
            p = (p + 7) & ~std::size_t(7);
            for (; p + 8 <= n; p += 8) {
                std::uint32_t len;
                std::memcpy(&len, b + p - 4, 4);
                if (len < 4 || len > k_name_max || p + len + 1 > n) continue;
                const std::uint8_t* t = b + p;
                if (t[len] != 0 || t[0] < 'A' || t[0] > 'Z') continue;

                const bool is_inner = inner && len == ilen && std::memcmp(t, inner->table_key, ilen) == 0;
                Kind str_kind = Kind::Other;
                std::uint32_t str_vtag = 3;

                if (!is_inner) {
                    if (!match_target_key(reinterpret_cast<const char*>(t), len, str_kind, str_vtag)) {
                        if (slen && len >= slen && std::memcmp(t + len - slen, suffix, slen) == 0) {
                            str_kind = Kind::Cooldown;
                        } else {
                            continue;
                        }
                    }
                }

                bool word = true;
                for (std::uint32_t i = 0; i < len && word; ++i)
                    word = (t[i] >= 'A' && t[i] <= 'Z') || (t[i] >= 'a' && t[i] <= 'z') || (t[i] >= '0' && t[i] <= '9');
                if (!word) continue;

                const std::uint64_t obj = at + p - k_string_text;
                bool known = false;
                for (const Str& x : strings) known = known || x.obj == obj;
                if (known) continue;

                int which = -1;
                if (!is_inner) {
                    const std::string name(reinterpret_cast<const char*>(t), len);
                    for (std::size_t k = 0; k < names.size(); ++k)
                        if (names[k] == name) which = static_cast<int>(k);
                    if (which < 0) {
                        which = static_cast<int>(names.size());
                        names.push_back(name);
                    }
                }
                strings.push_back({ obj, which, str_kind, str_vtag, is_inner });
            }
        });

        std::sort(strings.begin(), strings.end(), [](const Str& x, const Str& y) { return x.obj < y.obj; });
        const std::uint64_t lo = strings.empty() ? 0 : strings.front().obj, hi = strings.empty() ? 0 : strings.back().obj;

        // Pass 2: Table node harvest
        struct Holder { std::uint64_t node, table; };
        std::vector<Entry> seen;
        std::vector<Holder> holders;
        if (!strings.empty()) {
            total += walk(process, read_bytes, keep_going, [&](std::uint64_t at, const std::uint8_t* b, std::size_t n, std::size_t from) {
                std::size_t p = from < 16 ? 16 : from;
                p = (p + 7) & ~std::size_t(7);
                for (; p + 16 <= n; p += 8) {
                    std::uint64_t v;
                    std::memcpy(&v, b + p, 8);
                    if (v < lo || v > hi) continue;
                    const auto it = std::lower_bound(strings.begin(), strings.end(), v, [](const Str& x, std::uint64_t y) { return x.obj < y; });
                    if (it == strings.end() || it->obj != v) continue;
                    const std::uint8_t* node = b + p - 16;

                    if (it->is_inner) {
                        std::uint64_t table;
                        std::uint32_t vtag, ktag;
                        std::memcpy(&table, node, 8);
                        std::memcpy(&vtag, node + 12, 4);
                        std::memcpy(&ktag, node + 28, 4);
                        if (vtag != k_table || (ktag & 0xF) != 6) continue;
                        bool known = false;
                        for (const Holder& x : holders) known = known || x.node == at + p - 16;
                        if (!known) holders.push_back({ at + p - 16, table });
                        continue;
                    }

                    Entry e;
                    e.node = at + p - 16;
                    e.key = it->obj;
                    e.key_tag = 6;
                    e.which = it->which;
                    e.kind = it->kind;
                    e.vtag = it->vtag;
                    if (!still(node, e, &e.original)) continue;
                    if (e.vtag == 3 && (e.original <= 0.0 || e.original > 20000.0)) continue;
                    bool known = false;
                    for (const Entry& x : seen) known = known || x.node == e.node;
                    if (!known) seen.push_back(e);
                }
            });
        }
        if (scanned) *scanned = total;

        // Pass 3: Verification with proved()
        std::vector<std::pair<std::uint64_t, std::string>> text_cache;
        const auto text_of = [&](std::uint64_t str) -> const std::string& {
            for (const auto& c : text_cache)
                if (c.first == str) return c.second;
            std::uint8_t s[k_string_text + k_name_max + 1] = {};
            std::string text;
            if (str >= 0x10000 && str < 0x7FFFFFFFFFFFULL && read_bytes(str, s, sizeof(s))) {
                std::uint32_t len;
                std::memcpy(&len, s + k_string_len, 4);
                if (len <= k_name_max) text.assign(reinterpret_cast<const char*>(s + k_string_text), len);
            }
            text_cache.push_back({ str, text });
            return text_cache.back().second;
        };

        const auto is_proof = [&](std::uint64_t str) {
            const std::string& text = text_of(str);
            for (const char* name : k_proof)
                if (text == name) return true;
            return false;
        };

        std::vector<std::uint8_t> side(k_around * k_node);
        const auto proved = [&](std::uint64_t node) {
            int proofs = 0;
            for (int dir = 0; dir < 2 && proofs < k_need; ++dir) {
                const std::uint64_t start = dir ? node + k_node : node - k_around * k_node;
                if (!read_bytes(start, side.data(), side.size())) continue;
                for (int i = 0; i < k_around && proofs < k_need; ++i) {
                    const std::uint8_t* nd = side.data() + i * k_node;
                    std::uint64_t key;
                    std::uint32_t vtag, ktag;
                    std::memcpy(&key, nd + 16, 8);
                    std::memcpy(&vtag, nd + 12, 4);
                    std::memcpy(&ktag, nd + 28, 4);
                    if ((ktag & 0xF) != 6 || vtag == 0 || vtag == 6) continue;
                    if (is_proof(key)) ++proofs;
                }
            }
            return proofs >= k_need;
        };

        std::vector<Entry> out;
        for (const Entry& e : seen) {
            if (proved(e.node)) out.push_back(e);
        }

        // Inner table fields (e.g. InputSpammingEnabled.StartShooting, StartAiming, etc.)
        for (const Holder& hd : holders) {
            if (!inner || !proved(hd.node)) continue;
            std::uint8_t tb[0x20] = {};
            if (hd.table < 0x10000 || !read_bytes(hd.table, tb, sizeof(tb)) || tb[k_table_log2] > 6) continue;
            std::uint64_t entries;
            std::memcpy(&entries, tb + k_table_entries, 8);
            const std::size_t count = std::size_t(1) << tb[k_table_log2];
            std::vector<std::uint8_t> nodes(count * k_node);
            if (entries < 0x10000 || !read_bytes(entries, nodes.data(), nodes.size())) continue;
            for (std::size_t i = 0; i < count; ++i) {
                const std::uint8_t* nd = nodes.data() + i * k_node;
                Entry e;
                std::uint32_t ktag;
                std::memcpy(&e.key, nd + 16, 8);
                std::memcpy(&ktag, nd + 28, 4);
                e.key_tag = 6;
                e.node = entries + i * k_node;
                e.kind = Kind::RepeatDelay;
                e.vtag = 3;
                if ((ktag & 0xF) != 6 || !still(nd, e, &e.original) || e.original < 0.0 || e.original > 60.0) continue;
                const std::string& text = text_of(e.key);
                for (int k = 0; k < inner->count; ++k) {
                    if (text == inner->fields[k]) {
                        e.which = k;
                        inner->found.push_back(e);
                    }
                }
            }
        }

        return out;
    }
}
