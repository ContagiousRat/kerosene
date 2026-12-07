#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "LuaGc.h"

#include <Windows.h>
#include <algorithm>
#include <cstring>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "Core/WebAuth/skStr.h"

#pragma optimize("", off)

namespace LuaGc
{
namespace
{
    

    bool Valid_Ptr(std::uint64_t p)
    {
        return p >= 0x10000ull && p < 0x00007FFFFFFFFFFFull;
    }

    std::uint64_t Dummy_Node()
    {
        if (!Driver || !Offsets::LuauGlobal::DummyNodeRva)
            return 0;
        return Driver->Get_Module() + Offsets::LuauGlobal::DummyNodeRva;
    }

    bool Looks_Like_Lua_State(std::uint64_t L)
    {
        if (!Driver || !Valid_Ptr(L) || (L & 0xF))
        {
            return false;
        }

        const std::uint64_t top = Driver->Read<std::uint64_t>(L + Offsets::LuaState::Top);
        const std::uint64_t base = Driver->Read<std::uint64_t>(L + Offsets::LuaState::Base);
        const std::uint64_t G = Driver->Read<std::uint64_t>(L + Offsets::LuaState::Global);

        if (!Valid_Ptr(top) || !Valid_Ptr(base) || !Valid_Ptr(G))
        {
            return false;
        }
        if ((top | base) & 0xF)
        {
            return false;
        }
        if (top < base || (top - base) > 0x40000)
        {
            return false;
        }

        const std::uint64_t tb = Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::totalbytes);
        const std::uint8_t st = Driver->Read<std::uint8_t>(G + Offsets::LuauGlobal::gcstate);
        if (tb < 1024 || tb > (512ull << 20) || st > 4)
        {
            return false;
        }
        return true;
    }

    std::uint64_t Find_Script_Context()
    {
        std::uint64_t out = 0;
        if (Globals::Datamodel.Address && Driver)
        {
            SDK::Instance sc = Globals::Datamodel.Find_First_Child_Of_Class(XS("ScriptContext").c_str());
            if (!sc.Address)
                sc = Globals::Datamodel.Find_First_Child(XS("ScriptContext").c_str());
            out = sc.Address;
        }
        return out;
    }

    struct GameVm
    {
        std::uint64_t L = 0;
        std::uint64_t G = 0;
        std::uint64_t tb = 0;
        std::uint32_t wrap = 0;
    };

    void Collect_Game_Vms(std::vector<GameVm>& out)
    {
        out.clear();
        const std::uint64_t sc = Find_Script_Context();
        if (!sc || !Driver)
        {
            return;
        }

        
        const uintptr_t wraps[3] = {
            Offsets::ScriptContext::VmWrapper,
            Offsets::ScriptContext::VmWrapperBig,
            Offsets::ScriptContext::VmWrapper2,
        };
        const uintptr_t loffs[3] = {
            Offsets::ScriptContext::LuaState,
            Offsets::ScriptContext::LuaStateAlt,
            Offsets::ScriptContext::VmEncryptedLuaState,
        };

        std::unordered_set<std::uint64_t> seen_g;
        for (int wi = 0; wi < 3; ++wi)
        {
            const std::uint64_t w = Driver->Read<std::uint64_t>(sc + wraps[wi]);
            if (!Valid_Ptr(w))
                continue;

            for (int li = 0; li < 3; ++li)
            {
                const std::uint64_t L = Driver->Read<std::uint64_t>(w + loffs[li]);
                if (!Looks_Like_Lua_State(L))
                    continue;

                const std::uint64_t G = Driver->Read<std::uint64_t>(L + Offsets::LuaState::Global);
                if (!Valid_Ptr(G) || !seen_g.insert(G).second)
                    continue;

                GameVm vm{};
                vm.L = L;
                vm.G = G;
                vm.tb = Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::totalbytes);
                vm.wrap = static_cast<std::uint32_t>(wraps[wi]);
                out.push_back(vm);
            }
        }
    }

    std::uint64_t Best_Global()
    {
        std::vector<GameVm> vms;
        Collect_Game_Vms(vms);
        std::uint64_t best = 0;
        std::uint64_t best_tb = 0;
        for (const GameVm& vm : vms)
        {
            if (vm.tb > best_tb)
            {
                best_tb = vm.tb;
                best = vm.G;
            }
        }
        return best;
    }

    unsigned int Luau_Str_Hash(const char* str, std::size_t len)
    {
        unsigned int h = static_cast<unsigned int>(len);
        for (std::size_t i = len; i > 0; --i)
            h ^= (h << 5) + (h >> 2) + static_cast<unsigned char>(str[i - 1]);
        return h;
    }

    bool Ts_Eq(std::uint64_t ts, const char* key, std::size_t klen)
    {
        if (!Valid_Ptr(ts) || (ts & 7) || !Driver)
        {
            return false;
        }
        if (Driver->Read<std::uint8_t>(ts + 1) != 6)
        {
            return false;
        }
        const std::uint32_t len = Driver->Read<std::uint32_t>(ts + 20);
        if (len != static_cast<std::uint32_t>(klen) || len > 512)
        {
            return false;
        }
        char buf[512]{};
        if (Driver->ReadRaw(ts + 24, buf, len) != len)
        {
            return false;
        }
        const bool ok = std::memcmp(buf, key, klen) == 0;
        return ok;
    }

    std::uint64_t Strt_Chain_Find(std::uint64_t hash_base, int bucket, const char* needle, std::size_t nlen)
    {
        std::uint64_t ts = Driver->Read<std::uint64_t>(hash_base + static_cast<std::uint64_t>(bucket) * 8ull);
        for (int k = 0; k < 100000 && ts; ++k)
        {
            if (!Valid_Ptr(ts) || (ts & 7))
                break;
            if (Ts_Eq(ts, needle, nlen))
            {
                return ts;
            }
            const std::uint64_t nxt = Driver->Read<std::uint64_t>(ts + 8);
            if (nxt == ts)
                break;
            ts = nxt;
        }
        return 0;
    }

    std::uint64_t Find_Strt_First(std::uint64_t G, const char* needle)
    {
        if (!needle || !G || !Driver)
        {
            return 0;
        }
        const int size = Driver->Read<std::int32_t>(G + Offsets::LuauGlobal::strt_size);
        const std::uint64_t hash = Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::strt_hash);
        if (size <= 0 || size > (1 << 22) || !Valid_Ptr(hash))
        {
            return 0;
        }
        const std::size_t nlen = std::strlen(needle);
        if ((size & (size - 1)) == 0)
        {
            const int buck = static_cast<int>(Luau_Str_Hash(needle, nlen) & static_cast<unsigned int>(size - 1));
            if (const std::uint64_t hit = Strt_Chain_Find(hash, buck, needle, nlen))
            {
                return hit;
            }
        }
        for (int i = 0; i < size; ++i)
        {
            if (const std::uint64_t hit = Strt_Chain_Find(hash, i, needle, nlen))
            {
                return hit;
            }
        }
        return 0;
    }

    bool Looks_Like_Table(std::uint64_t o)
    {
        if (!Valid_Ptr(o) || (o & 0x7) || !Driver)
        {
            return false;
        }
        if (Driver->Read<std::uint8_t>(o + 1) != 7)
        {
            return false;
        }
        const std::uint8_t lsz = Driver->Read<std::uint8_t>(o + 3);
        if (lsz == 0 || lsz > 18)
        {
            return false;
        }
        const std::int32_t sz = Driver->Read<std::int32_t>(o + 8);
        if (sz < 0 || sz > 1000000)
        {
            return false;
        }

        const std::uint64_t arr = Driver->Read<std::uint64_t>(o + 32);
        const std::uint64_t node = Driver->Read<std::uint64_t>(o + 24);
        if (arr && !Valid_Ptr(arr))
        {
            return false;
        }
        if (!Valid_Ptr(node))
        {
            return false;
        }

        const std::uint64_t empty = Dummy_Node();
        if (empty && node == empty)
        {
            return false;
        }
        return true;
    }

    std::uint64_t Gco_Next(std::uint64_t obj, int tt)
    {
        if (tt == 7)
            return Driver->Read<std::uint64_t>(obj + 40);
        return Driver->Read<std::uint64_t>(obj + 8);
    }

    int Walk_Gco_List(std::uint64_t head, int* by_tt, int by_n, int& total, std::uint64_t* samples, int* sample_tt, int& nsample, int sample_cap)
    {
        int n = 0;
        std::uint64_t cur = head;
        for (int i = 0; i < 80000; ++i)
        {
            if (!Valid_Ptr(cur) || (cur & 0x7))
                break;
            const int tt = static_cast<int>(Driver->Read<std::uint8_t>(cur + 1));
            if (tt < 0 || tt >= by_n)
                break;
            ++by_tt[tt];
            ++total;
            ++n;
            if (nsample < sample_cap)
            {
                samples[nsample] = cur;
                sample_tt[nsample] = tt;
                ++nsample;
            }
            const std::uint64_t nxt = Gco_Next(cur, tt);
            if (nxt == cur)
                break;
            cur = nxt;
        }
        return n;
    }

    int Count_Page_Chain(std::uint64_t head, std::uint64_t sentinel, int lim, int next_off)
    {
        int n = 0;
        std::uint64_t p = head;
        for (int i = 0; i < lim; ++i)
        {
            if (!p || p == sentinel)
                break;
            if (!Valid_Ptr(p))
                break;
            ++n;
            const std::uint64_t nxt = Driver->Read<std::uint64_t>(p + static_cast<std::uint64_t>(next_off));
            if (nxt == p)
                break;
            p = nxt;
        }
        return n;
    }

    int Count_Pages(std::uint64_t G)
    {
        if (!G || !Driver)
        {
            return 0;
        }
        int n = Count_Page_Chain(
            Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gcopages),
            G + Offsets::LuauGlobal::gcopages_end,
            200000,
            static_cast<int>(Offsets::LuauGlobal::page_next_free));
        n += Count_Page_Chain(
            Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gcopages_large),
            0,
            200000,
            static_cast<int>(Offsets::LuauGlobal::page_next_all));
        for (int sc = 0; sc < 48; ++sc)
        {
            const std::uint64_t head = Driver->Read<std::uint64_t>(
                G + Offsets::LuauGlobal::gcopages_sizeclass + static_cast<std::uint64_t>(sc) * 8ull);
            n += Count_Page_Chain(head, 0, 20000, static_cast<int>(Offsets::LuauGlobal::page_next_free));
        }
        return n;
    }

    void Collect_Tables_From_Vm(std::uint64_t G, int& n, int maxn, std::unordered_set<std::uint64_t>& seen)
    {
        if (!G || !Driver)
        {
            return;
        }

        auto try_table = [&](std::uint64_t obj)
        {
            if (n >= maxn)
                return;
            if (!Looks_Like_Table(obj))
                return;
            if (!seen.insert(obj).second)
                return;
            ++n;
        };

        auto walk_gco = [&](std::uint64_t head)
        {
            std::uint64_t cur = head;
            for (int i = 0; i < 80000 && n < maxn; ++i)
            {
                if (!Valid_Ptr(cur) || (cur & 0x7))
                    break;
                const int tt = static_cast<int>(Driver->Read<std::uint8_t>(cur + 1));
                if (tt < 0 || tt > 15)
                    break;
                if (tt == 7)
                    try_table(cur);
                const std::uint64_t nxt = Gco_Next(cur, tt);
                if (nxt == cur)
                    break;
                cur = nxt;
            }
        };

        auto walk_pages = [&](std::uint64_t head, std::uint64_t sentinel, int lim, int next_off)
        {
            std::uint64_t p = head;
            for (int pi = 0; pi < lim && n < maxn; ++pi)
            {
                if (!p || p == sentinel)
                    break;
                if (!Valid_Ptr(p))
                    break;
                const std::int32_t pageSize = Driver->Read<std::int32_t>(p + 32);
                const std::int32_t blockSize = Driver->Read<std::int32_t>(p + 36);
                if (blockSize >= 40 && blockSize <= 512 && pageSize >= 128 && pageSize <= 65536)
                {
                    const int cap = (pageSize - 64) / blockSize;
                    if (cap > 0 && cap < 20000)
                    {
                        for (int i = 0; i < cap && n < maxn; ++i)
                        {
                            const std::uint64_t obj =
                                p + 64ull + static_cast<std::uint64_t>(i) * static_cast<std::uint64_t>(blockSize);
                            try_table(obj);
                        }
                    }
                }
                const std::uint64_t nxt = Driver->Read<std::uint64_t>(p + static_cast<std::uint64_t>(next_off));
                if (nxt == p)
                    break;
                p = nxt;
            }
        };

        walk_gco(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gray));
        walk_gco(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::grayagain));
        walk_gco(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::weak));
        if (n < maxn)
            walk_pages(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gcopages_large), 0, 200000, static_cast<int>(Offsets::LuauGlobal::page_next_all));
    }

    
    bool Write_Cooldown_On_Table(std::uint64_t tbl, std::uint64_t key_ts, unsigned int key_hash, double delay)
    {
        if (!Looks_Like_Table(tbl) || !key_ts)
        {
            return false;
        }

        const std::uint8_t lsz = Driver->Read<std::uint8_t>(tbl + 3);
        const std::uint64_t node = Driver->Read<std::uint64_t>(tbl + 24);
        const int n = 1 << lsz;
        bool wrote = false;

        auto write_node = [&](std::uint64_t nd) -> bool
        {
            const int vtt = Driver->Read<std::int32_t>(nd + 12) & 0xF;
            if (vtt != 0 && vtt != 3)
                return false;
            Driver->Write<double>(nd + 0, delay);
            Driver->Write<std::int32_t>(nd + 12, 3);
            return true;
        };

        
        if (key_hash && n > 0)
        {
            int i = static_cast<int>(key_hash & static_cast<unsigned int>(n - 1));
            unsigned char nb[32];
            for (int hop = 0; hop < n && hop < 256; ++hop)
            {
                const std::uint64_t nd = node + static_cast<std::uint64_t>(i) * 32ull;
                if (Driver->ReadRaw(nd, nb, 32) != 32)
                    break;

                const std::uint32_t kw = static_cast<std::uint32_t>(nb[28])
                    | (static_cast<std::uint32_t>(nb[29]) << 8)
                    | (static_cast<std::uint32_t>(nb[30]) << 16)
                    | (static_cast<std::uint32_t>(nb[31]) << 24);
                const std::uint8_t ktt = static_cast<std::uint8_t>(kw & 0xF);
                if (ktt == 6)
                {
                    std::uint64_t ts = 0;
                    std::memcpy(&ts, nb + 16, 8);
                    if (ts == key_ts)
                    {
                        if (write_node(nd))
                            wrote = true;
                        return wrote;
                    }
                }

                const std::int32_t nx = static_cast<std::int32_t>(kw) >> 4;
                if (nx == 0)
                    break;
                i += nx;
                if (i < 0 || i >= n)
                    break;
            }
        }

        
        unsigned char buf[32 * 64];
        int off = 0;
        while (off < n)
        {
            int chunk = n - off;
            if (chunk > 64)
                chunk = 64;

            const std::size_t bytes = static_cast<std::size_t>(chunk) * 32ull;
            if (Driver->ReadRaw(node + static_cast<std::uint64_t>(off) * 32ull, buf, bytes) != bytes)
            {
                return wrote;
            }

            for (int i = 0; i < chunk; ++i)
            {
                const unsigned char* ndb = buf + static_cast<std::size_t>(i) * 32ull;
                if (static_cast<std::uint8_t>(ndb[28] & 0xF) != 6)
                    continue;

                std::uint64_t ts = 0;
                std::memcpy(&ts, ndb + 16, 8);
                if (ts != key_ts)
                    continue;

                const std::uint64_t nd = node + static_cast<std::uint64_t>(off + i) * 32ull;
                if (write_node(nd))
                    wrote = true;
            }
            off += chunk;
        }
        return wrote;
    }

    void Visit_All_Tables(std::uint64_t G, const std::function<void(std::uint64_t)>& fn)
    {
        
        auto walk_gco = [&](std::uint64_t head)
        {
            std::uint64_t cur = head;
            for (int i = 0; i < 80000; ++i)
            {
                if (!Valid_Ptr(cur) || (cur & 0x7))
                    break;
                const int tt = static_cast<int>(Driver->Read<std::uint8_t>(cur + 1));
                if (tt < 0 || tt > 15)
                    break;
                if (tt == 7)
                    fn(cur);
                const std::uint64_t nxt = Gco_Next(cur, tt);
                if (nxt == cur)
                    break;
                cur = nxt;
            }
        };

        walk_gco(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gray));
        walk_gco(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::grayagain));
        walk_gco(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::weak));

        auto walk_pages = [&](std::uint64_t head, std::uint64_t sentinel, int lim, int next_off)
        {
            std::uint64_t p = head;
            for (int pi = 0; pi < lim; ++pi)
            {
                if (!p || p == sentinel)
                    break;
                if (!Valid_Ptr(p))
                    break;

                const std::int32_t pageSize = Driver->Read<std::int32_t>(p + 32);
                const std::int32_t blockSize = Driver->Read<std::int32_t>(p + 36);
                if (blockSize >= 40 && blockSize <= 512 && pageSize >= 128 && pageSize <= 65536)
                {
                    const int cap = (pageSize - 64) / blockSize;
                    if (cap > 0 && cap < 20000)
                    {
                        for (int i = 0; i < cap; ++i)
                        {
                            const std::uint64_t obj =
                                p + 64ull + static_cast<std::uint64_t>(i) * static_cast<std::uint64_t>(blockSize);
                            fn(obj);
                        }
                    }
                }

                const std::uint64_t nxt = Driver->Read<std::uint64_t>(p + static_cast<std::uint64_t>(next_off));
                if (nxt == p)
                    break;
                p = nxt;
            }
        };

        walk_pages(
            Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gcopages),
            G + Offsets::LuauGlobal::gcopages_end,
            200000,
            static_cast<int>(Offsets::LuauGlobal::page_next_free));

        walk_pages(
            Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gcopages_large),
            0,
            200000,
            static_cast<int>(Offsets::LuauGlobal::page_next_all));

        for (int sc = 0; sc < 48; ++sc)
        {
            const std::uint64_t head = Driver->Read<std::uint64_t>(
                G + Offsets::LuauGlobal::gcopages_sizeclass + static_cast<std::uint64_t>(sc) * 8ull);
            walk_pages(head, 0, 20000, static_cast<int>(Offsets::LuauGlobal::page_next_free));
        }
    }

    int Pin_On_Vm(std::uint64_t G, double delay)
    {
        
        static std::string keys_s[] = { XS("ShootingCooldown"), XS("ToleranceCooldown"), XS("Cooldown"), XS("cooldown"), XS("ShootCooldown"), XS("FireCooldown"), XS("FireRate"), XS("ShootDelay"), XS("FireDelay") }; static const char* keys[] = { keys_s[0].c_str(), keys_s[1].c_str(), keys_s[2].c_str(), keys_s[3].c_str(), keys_s[4].c_str(), keys_s[5].c_str(), keys_s[6].c_str(), keys_s[7].c_str(), keys_s[8].c_str() };

        int wrote = 0;
        std::unordered_set<std::uint64_t> seen;
        seen.reserve(8192);

        for (const char* key : keys)
        {
            const std::uint64_t key_ts = Find_Strt_First(G, key);
            if (!key_ts)
                continue;

            unsigned int key_hash = Driver->Read<unsigned int>(key_ts + 16);
            if (!key_hash)
                key_hash = Luau_Str_Hash(key, std::strlen(key));

            Visit_All_Tables(G, [&](std::uint64_t obj)
            {
                if (!Looks_Like_Table(obj))
                    return;
                if (!seen.insert(obj).second)
                    return;
                if (Write_Cooldown_On_Table(obj, key_ts, key_hash, delay))
                    ++wrote;
            });
        }
        return wrote;
    }
}

bool SetGcStop()
{
    const std::uint64_t G = Best_Global();
    if (!G || !Driver)
    {
        return false;
    }
    const std::int64_t m1 = -1;
    Driver->Write<std::int64_t>(G + Offsets::LuauGlobal::GCthreshold, m1);
    return true;
}

bool SetGcRestart()
{
    const std::uint64_t G = Best_Global();
    if (!G || !Driver)
    {
        return false;
    }
    const std::uint64_t tb = Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::totalbytes);
    Driver->Write<std::uint64_t>(G + Offsets::LuauGlobal::GCthreshold, tb);
    return true;
}

bool IsGcRunning()
{
    const std::uint64_t G = Best_Global();
    if (!G || !Driver)
    {
        return false;
    }
    const std::int64_t thr = Driver->Read<std::int64_t>(G + Offsets::LuauGlobal::GCthreshold);
    const bool running = thr != -1;
    return running;
}

std::uint64_t GetGcKb()
{
    const std::uint64_t G = Best_Global();
    if (!G || !Driver)
    {
        return 0;
    }
    const std::uint64_t tb = Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::totalbytes);
    return tb >> 10;
}

bool SetGcPause(int value)
{
    const std::uint64_t G = Best_Global();
    if (!G || !Driver)
    {
        return false;
    }
    if (value < 0)
        value = 0;
    if (value > 1000)
        value = 1000;
    Driver->Write<std::int32_t>(G + Offsets::LuauGlobal::gcpause, value);
    return true;
}

int GetGcPause()
{
    const std::uint64_t G = Best_Global();
    if (!G || !Driver)
    {
        return 0;
    }
    const int v = Driver->Read<std::int32_t>(G + Offsets::LuauGlobal::gcpause);
    return v;
}

bool SetGcStepMul(int value)
{
    const std::uint64_t G = Best_Global();
    if (!G || !Driver)
    {
        return false;
    }
    if (value < 0)
        value = 0;
    if (value > 10000)
        value = 10000;
    Driver->Write<std::int32_t>(G + Offsets::LuauGlobal::gcstepmul, value);
    return true;
}

int GetGcStepMul()
{
    const std::uint64_t G = Best_Global();
    if (!G || !Driver)
    {
        return 0;
    }
    const int v = Driver->Read<std::int32_t>(G + Offsets::LuauGlobal::gcstepmul);
    return v;
}

GcInfo GetGcInfo()
{
    GcInfo info{};
    const std::uint64_t G = Best_Global();
    if (!G || !Driver)
    {
        return info;
    }
    info.G = G;

    std::vector<GameVm> vms;
    Collect_Game_Vms(vms);
    for (const GameVm& vm : vms)
    {
        if (vm.G == G)
        {
            info.L = vm.L;
            break;
        }
    }

    const std::uint64_t tb = Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::totalbytes);
    const std::int64_t thr = Driver->Read<std::int64_t>(G + Offsets::LuauGlobal::GCthreshold);
    info.kb = tb >> 10;
    info.gcstate = Driver->Read<std::uint8_t>(G + Offsets::LuauGlobal::gcstate);
    info.is_running = thr != -1;
    info.pause = Driver->Read<std::int32_t>(G + Offsets::LuauGlobal::gcpause);
    info.stepmul = Driver->Read<std::int32_t>(G + Offsets::LuauGlobal::gcstepmul);
    info.pages = Count_Pages(G);

    int by_tt[16] = {};
    int total = 0;
    std::uint64_t samples[24] = {};
    int sample_tt[24] = {};
    int nsample = 0;

    info.gray = Walk_Gco_List(
        Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gray),
        by_tt, 16, total, samples, sample_tt, nsample, 24);
    info.grayagain = Walk_Gco_List(
        Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::grayagain),
        by_tt, 16, total, samples, sample_tt, nsample, 24);
    info.weak = Walk_Gco_List(
        Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::weak),
        by_tt, 16, total, samples, sample_tt, nsample, 24);
    info.total = total;

    for (int i = 0; i < 16; ++i)
        info.by_type[i] = by_tt[i];
    for (int i = 0; i < nsample; ++i)
    {
        info.samples[i] = samples[i];
        info.sample_tt[i] = sample_tt[i];
    }
    info.sample_count = nsample;
    return info;
}

int CountGameTables()
{
    std::vector<GameVm> vms;
    Collect_Game_Vms(vms);
    std::sort(vms.begin(), vms.end(), [](const GameVm& a, const GameVm& b)
    {
        return a.tb < b.tb;
    });

    std::unordered_set<std::uint64_t> seen;
    seen.reserve(8192);
    int n = 0;
    const int maxn = 120000;
    for (const GameVm& vm : vms)
    {
        if (n >= maxn)
            break;
        Collect_Tables_From_Vm(vm.G, n, maxn, seen);
    }
    return n;
}

int PinCooldownTables(double delay)
{
    std::vector<GameVm> vms;
    Collect_Game_Vms(vms);

    
    std::sort(vms.begin(), vms.end(), [](const GameVm& a, const GameVm& b)
    {
        return a.tb < b.tb;
    });

    int total = 0;
    for (const GameVm& vm : vms)
        total += Pin_On_Vm(vm.G, delay);
    return total;
}

namespace {
    int Gc_Type_Filter(const char* filter)
    {
        if (!filter || !filter[0] || _stricmp(filter, "all") == 0)
            return -1;
        if (_stricmp(filter, "string") == 0) return 6;
        if (_stricmp(filter, "table") == 0) return 7;
        if (_stricmp(filter, "function") == 0) return 8;
        if (_stricmp(filter, "userdata") == 0) return 9;
        if (_stricmp(filter, "thread") == 0) return 10;
        return -2;
    }
}

int CollectGc(GcRecord* out, int cap, const char* type_filter)
{
    if (!out || cap <= 0 || !Driver)
        return 0;
    const int want = Gc_Type_Filter(type_filter);
    if (want == -2)
        return 0;
    const std::uint64_t G = Best_Global();
    if (!G)
        return 0;

    int n = 0;
    auto push = [&](std::uint64_t obj)
    {
        if (n >= cap || !Valid_Ptr(obj) || (obj & 0x7))
            return;
        const int tt = static_cast<int>(Driver->Read<std::uint8_t>(obj + 1));
        if (tt <= 0 || tt > 15)
            return;
        if (want >= 0 && tt != want)
            return;
        for (int i = 0; i < n; ++i)
        {
            if (out[i].address == obj)
                return;
        }
        out[n].address = obj;
        out[n].type = tt;
        ++n;
    };

    auto walk_gco = [&](std::uint64_t head)
    {
        std::uint64_t cur = head;
        for (int i = 0; i < 80000 && n < cap; ++i)
        {
            if (!Valid_Ptr(cur) || (cur & 0x7))
                break;
            const int tt = static_cast<int>(Driver->Read<std::uint8_t>(cur + 1));
            if (tt < 0 || tt > 15)
                break;
            push(cur);
            const std::uint64_t nxt = Gco_Next(cur, tt);
            if (nxt == cur)
                break;
            cur = nxt;
        }
    };

    walk_gco(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gray));
    walk_gco(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::grayagain));
    walk_gco(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::weak));

    auto walk_pages = [&](std::uint64_t head, std::uint64_t sentinel, int lim, int next_off)
    {
        std::uint64_t p = head;
        for (int pi = 0; pi < lim && n < cap; ++pi)
        {
            if (!p || p == sentinel || !Valid_Ptr(p))
                break;
            const std::int32_t pageSize = Driver->Read<std::int32_t>(p + 32);
            const std::int32_t blockSize = Driver->Read<std::int32_t>(p + 36);
            if (blockSize >= 40 && blockSize <= 512 && pageSize >= 128 && pageSize <= 65536)
            {
                const int slots = (pageSize - 64) / blockSize;
                if (slots > 0 && slots < 20000)
                {
                    for (int i = 0; i < slots && n < cap; ++i)
                        push(p + 64ull + static_cast<std::uint64_t>(i) * static_cast<std::uint64_t>(blockSize));
                }
            }
            const std::uint64_t nxt = Driver->Read<std::uint64_t>(p + static_cast<std::uint64_t>(next_off));
            if (nxt == p)
                break;
            p = nxt;
        }
    };

    walk_pages(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gcopages), G, 400, static_cast<int>(Offsets::LuauGlobal::page_next_free));
    walk_pages(Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::gcopages_large), 0, 200, static_cast<int>(Offsets::LuauGlobal::page_next_all));
    return n;
}

bool WriteGc(std::uint64_t address, const char* type, double number, const void* bytes, std::size_t size)
{
    if (!Driver || !type || !Valid_Ptr(address))
        return false;
    if (_stricmp(type, "u8") == 0 || _stricmp(type, "i8") == 0)
    {
        Driver->Write<std::uint8_t>(address, static_cast<std::uint8_t>(number));
        return true;
    }
    if (_stricmp(type, "u16") == 0 || _stricmp(type, "i16") == 0)
    {
        Driver->Write<std::uint16_t>(address, static_cast<std::uint16_t>(number));
        return true;
    }
    if (_stricmp(type, "u32") == 0 || _stricmp(type, "i32") == 0)
    {
        Driver->Write<std::uint32_t>(address, static_cast<std::uint32_t>(number));
        return true;
    }
    if (_stricmp(type, "u64") == 0 || _stricmp(type, "i64") == 0 || _stricmp(type, "ptr") == 0)
    {
        Driver->Write<std::uint64_t>(address, static_cast<std::uint64_t>(number));
        return true;
    }
    if (_stricmp(type, "f32") == 0 || _stricmp(type, "float") == 0)
    {
        Driver->Write<float>(address, static_cast<float>(number));
        return true;
    }
    if (_stricmp(type, "f64") == 0 || _stricmp(type, "double") == 0)
    {
        Driver->Write<double>(address, number);
        return true;
    }
    if ((_stricmp(type, "bytes") == 0 || _stricmp(type, "string") == 0 || _stricmp(type, "cstring") == 0) && bytes && size)
    {
        const auto* src = static_cast<const std::uint8_t*>(bytes);
        const std::size_t n = size > 4096 ? 4096 : size;
        for (std::size_t i = 0; i < n; ++i)
            Driver->Write<std::uint8_t>(address + i, src[i]);
        if (_stricmp(type, "cstring") == 0)
            Driver->Write<std::uint8_t>(address + n, 0);
        return true;
    }
    return false;
}
}

#pragma optimize("", on)
