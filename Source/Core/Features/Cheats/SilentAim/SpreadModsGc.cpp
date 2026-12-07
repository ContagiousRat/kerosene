#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "SpreadModsGc.h"

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

#pragma optimize("", off)

namespace SpreadModsGc
{
namespace
{
    // Stock Da Hood GunClientShotgun literals (Luau folds x/z onto one k).
    constexpr double kSpreadX = 0.05;
    constexpr double kSpreadY = 0.10;
    constexpr double kCooldownEps = 0.0095;
    constexpr double kConstEps = 0.0005;
    constexpr int kTValueSize = 16;
    constexpr int kTtOff = 0xC;
    constexpr int kTtAlt = 8;
    constexpr char kAnchor[] = "GUN_COMBAT_TOGGLE";
    constexpr std::uint64_t kStockDaHoodPlace = 2788229376ull;
    constexpr std::uint64_t kBits005 = 0x3FA999999999999Aull;
    constexpr std::uint64_t kBits010 = 0x3FB999999999999Aull;

    struct Layout
    {
        int kOff;
        int sizekOff;
    };

    constexpr Layout kLayouts[] = {
        { 0x70, 0xA8 },
        { 0x70, 0xAC },
        { 0x68, 0xA8 },
        { 0x78, 0xA8 },
        { 0x18, 0xA8 },
        { 0x60, 0xA8 },
        { 0x70, 0xB0 },
    };

    struct Slot
    {
        std::uint64_t proto = 0;
        std::uint64_t kArray = 0;
        std::uint64_t tv = 0;
        int index = -1;
        int sizek = 0;
        double original = 0.0;
        bool isY = false;
        std::uint8_t protoTt = 0;
    };

    struct KScan
    {
        bool hasX = false;
        bool hasY = false;
        bool hasCooldown = false;
        bool hasHalf = false;
        bool hasAnchor = false;
        std::vector<Slot> hits;
    };

    struct Job
    {
        std::uint64_t head = 0;
        std::uint64_t sentinel = 0;
        int nextOff = 0;
        int limit = 0;
    };

    struct Scan
    {
        bool started = false;
        bool done = false;
        bool committed = false;
        int phase = 0;
        std::vector<std::uint64_t> gco;
        std::size_t gcoJob = 0;
        std::uint64_t gcoCur = 0;
        int gcoSteps = 0;
        std::vector<Job> jobs;
        std::size_t job = 0;
        std::uint64_t page = 0;
        int pageI = 0;
        std::vector<std::uint8_t> buf;
        int objI = 0;
        int objCap = 0;
        int blockSize = 0;
        std::unordered_set<std::uint64_t> seen;
        std::vector<Slot> found;
        std::unordered_set<std::uint64_t> seenTv;
    };

    struct Vm
    {
        std::uint64_t L = 0;
        std::uint64_t G = 0;
        std::uint64_t sc = 0;
        std::uint64_t wrapper = 0;
        int wrapperOff = 0;
        std::uint64_t heap = 0;
    };

    std::mutex g_mu;
    std::vector<Slot> g_slots;
    Scan g_scan;
    Vm g_vm;
    std::unordered_set<std::uint64_t> g_anchors;
    bool g_wide = false;
    bool g_didWide = false;
    bool g_forceScan = true;
    std::uint64_t g_lastPlace = 0;
    std::uint64_t g_lastChar = 0;
    ULONGLONG g_scanDoneMs = 0;
    ULONGLONG g_nextVmProbe = 0;
    int g_liveK = 0x70;
    int g_liveSizek = 0xA8;

    std::atomic<bool> g_active{ false };
    std::atomic<bool> g_gcReady{ false };
    std::atomic<bool> g_walkOk{ false };
    std::atomic<bool> g_should{ false };
    std::atomic<int> g_slotCount{ 0 };
    std::atomic<int> g_slotIndex{ -1 };
    std::atomic<int> g_slotSizek{ 0 };
    std::atomic<int> g_writeMilli{ 0 };
    std::atomic<int> g_readMilli{ 0 };
    std::atomic<int> g_fnScanned{ 0 };
    std::atomic<int> g_fnTotal{ 0 };
    std::atomic<int> g_protoTotal{ 0 };
    std::atomic<int> g_tableTotal{ 0 };
    std::atomic<int> g_gunProtos{ 0 };
    std::atomic<int> g_anchorStrings{ 0 };
    std::atomic<int> g_protoCooldown{ 0 };
    std::atomic<int> g_protoPair{ 0 };
    std::atomic<int> g_protoAnchored{ 0 };
    std::atomic<int> g_anchorTag{ -1 };
    std::atomic<int> g_censusPages{ 0 };
    std::atomic<int> g_censusBlocks{ 0 };
    std::atomic<int> g_censusCollectable{ 0 };
    std::atomic<int> g_censusTables{ 0 };
    std::atomic<int> g_censusFunctions{ 0 };
    std::atomic<int> g_censusProtos{ 0 };
    std::atomic<int> g_gcObjects{ 0 };
    std::atomic<std::uint64_t> g_chainHead{ 0 };
    std::atomic<int> g_chainNext{ 0 };
    std::atomic<int> g_chainPages{ 0 };
    std::atomic<std::uint64_t> g_place{ 0 };
    std::atomic<std::uint64_t> g_game{ 0 };

    bool OkPtr(std::uint64_t p)
    {
        return p > 0x10000ull && p < 0x00007FFFFFFFFFFFull;
    }

    bool Attached()
    {
        return Driver && Driver->Get_Process() != 0 && Driver->Get_Handle() != nullptr
            && Globals::Datamodel.Address != 0;
    }

    bool Match(double v, double t)
    {
        return std::fabs(v - t) <= kConstEps;
    }

    bool SettingsWanted()
    {
        return Globals::Settings::Silent_Aim
            && Globals::Settings::Silent_Aim_No_Spread
            && Globals::Settings::Silent_Aim_Method != 0;
    }

    std::uint64_t ReadPlace()
    {
        std::uint64_t live = 0;
        if (Driver && Globals::Datamodel.Address)
            live = Driver->Read<std::uint64_t>(Globals::Datamodel.Address + Offsets::DataModel::PlaceId);
        if (live)
            return live;
        return Globals::GameID;
    }

    std::uint64_t ReadGame()
    {
        if (!Driver || !Globals::Datamodel.Address)
            return 0;
        return Driver->Read<std::uint64_t>(Globals::Datamodel.Address + Offsets::DataModel::GameId);
    }

    bool IsStockPlace(std::uint64_t place, std::uint64_t game)
    {
        return place == kStockDaHoodPlace || game == kStockDaHoodPlace
            || Globals::GameID == kStockDaHoodPlace;
    }

    // Clone place list from the reference IsStockDaHoodSession is not in this tree.
    // Stock fingerprint (0.0095 + 0.05 + 0.10) is the real gate; any loaded place
    // is eligible when the feature is wanted. 2788229376 is always included.
    bool PlaceAllowed(std::uint64_t place, std::uint64_t game)
    {
        if (IsStockPlace(place, game))
            return true;
        return place != 0 || Globals::GameID != 0;
    }

    int TagAt(const std::uint8_t* p, int off)
    {
        std::uint32_t v = 0;
        std::memcpy(&v, p + off, sizeof(v));
        return static_cast<int>(v & 0xF);
    }

    int ReadTag(std::uint64_t tv, int off)
    {
        if (!Driver || !OkPtr(tv))
            return -1;
        return static_cast<int>(Driver->Read<std::uint32_t>(tv + static_cast<std::uint64_t>(off)) & 0xF);
    }

    bool TagNumeric(int tag)
    {
        return tag == 2 || tag == 3;
    }

    bool TvNumeric(std::uint64_t tv)
    {
        return TagNumeric(ReadTag(tv, kTtOff)) || TagNumeric(ReadTag(tv, kTtAlt));
    }

    bool ReadNumber(std::uint64_t tv, double& out)
    {
        if (!TvNumeric(tv))
            return false;
        const std::uint64_t bits = Driver->Read<std::uint64_t>(tv);
        if (bits == kBits005)
        {
            out = kSpreadX;
            return true;
        }
        if (bits == kBits010)
        {
            out = kSpreadY;
            return true;
        }
        double d = 0.0;
        std::memcpy(&d, &bits, sizeof(d));
        if (std::isfinite(d) && std::fabs(d) < 1.0e6)
        {
            out = d;
            return true;
        }
        // Integer is a separate tag on some builds. Only accept a small int
        // when the double interpretation is not a real number.
        const auto iv = static_cast<std::int64_t>(bits);
        if (iv < -1000000 || iv > 1000000)
            return false;
        out = static_cast<double>(iv);
        return true;
    }

    bool WriteNumber(std::uint64_t tv, double value)
    {
        if (!TvNumeric(tv))
            return false;
        Driver->Write<double>(tv, value);
        return true;
    }

    bool LooksLikeLuaState(std::uint64_t L)
    {
        if (!Driver || !OkPtr(L) || (L & 0xF))
            return false;
        const std::uint64_t top = Driver->Read<std::uint64_t>(L + Offsets::LuaState::Top);
        const std::uint64_t base = Driver->Read<std::uint64_t>(L + Offsets::LuaState::Base);
        const std::uint64_t G = Driver->Read<std::uint64_t>(L + Offsets::LuaState::Global);
        if (!OkPtr(top) || !OkPtr(base) || !OkPtr(G))
            return false;
        if ((top | base) & 0xF)
            return false;
        if (top < base || (top - base) > 0x40000)
            return false;
        const std::uint64_t tb = Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::totalbytes);
        const std::uint8_t st = Driver->Read<std::uint8_t>(G + Offsets::LuauGlobal::gcstate);
        return tb >= 1024 && tb <= (512ull << 20) && st <= 4;
    }

    std::uint64_t FindScriptContext()
    {
        if (!Globals::Datamodel.Address || !Driver)
            return 0;
        SDK::Instance sc = Globals::Datamodel.Find_First_Child_Of_Class(XS("ScriptContext").c_str());
        if (!sc.Address)
            sc = Globals::Datamodel.Find_First_Child(XS("ScriptContext").c_str());
        return sc.Address;
    }

    bool ResolveVm(Vm& out)
    {
        out = {};
        const std::uint64_t sc = FindScriptContext();
        if (!sc)
            return false;
        out.sc = sc;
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
        for (int wi = 0; wi < 3; ++wi)
        {
            const std::uint64_t w = Driver->Read<std::uint64_t>(sc + wraps[wi]);
            if (!OkPtr(w))
                continue;
            for (int li = 0; li < 3; ++li)
            {
                const std::uint64_t L = Driver->Read<std::uint64_t>(w + loffs[li]);
                if (!LooksLikeLuaState(L))
                    continue;
                const std::uint64_t G = Driver->Read<std::uint64_t>(L + Offsets::LuaState::Global);
                const std::uint64_t tb = Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::totalbytes);
                if (tb > out.heap)
                {
                    out.heap = tb;
                    out.L = L;
                    out.G = G;
                    out.wrapper = w;
                    out.wrapperOff = static_cast<int>(wraps[wi]);
                }
            }
        }
        return out.L != 0 && out.G != 0;
    }

    unsigned int LuauStrHash(const char* str, std::size_t len)
    {
        unsigned int h = static_cast<unsigned int>(len);
        for (std::size_t i = len; i > 0; --i)
            h ^= (h << 5) + (h >> 2) + static_cast<unsigned char>(str[i - 1]);
        return h;
    }

    bool TsEq(std::uint64_t ts, const char* key, std::size_t klen)
    {
        if (!OkPtr(ts) || (ts & 7) || !Driver)
            return false;
        if (Driver->Read<std::uint8_t>(ts + 1) != 6)
            return false;
        const std::uint32_t len = Driver->Read<std::uint32_t>(ts + 20);
        if (len != static_cast<std::uint32_t>(klen) || len > 512)
            return false;
        char buf[128]{};
        if (klen > sizeof(buf) || Driver->ReadRaw(ts + 24, buf, klen) != klen)
            return false;
        return std::memcmp(buf, key, klen) == 0;
    }

    std::uint64_t StrtFind(std::uint64_t hash, int bucket, const char* needle, std::size_t nlen)
    {
        std::uint64_t ts = Driver->Read<std::uint64_t>(hash + static_cast<std::uint64_t>(bucket) * 8ull);
        for (int k = 0; k < 100000 && ts; ++k)
        {
            if (!OkPtr(ts) || (ts & 7))
                break;
            if (TsEq(ts, needle, nlen))
                return ts;
            const std::uint64_t nxt = Driver->Read<std::uint64_t>(ts + 8);
            if (nxt == ts)
                break;
            ts = nxt;
        }
        return 0;
    }

    std::uint64_t FindStrt(std::uint64_t G, const char* needle)
    {
        if (!needle || !G || !Driver)
            return 0;
        const int size = Driver->Read<std::int32_t>(G + Offsets::LuauGlobal::strt_size);
        const std::uint64_t hash = Driver->Read<std::uint64_t>(G + Offsets::LuauGlobal::strt_hash);
        if (size <= 0 || size > (1 << 22) || !OkPtr(hash))
            return 0;
        const std::size_t nlen = std::strlen(needle);
        if ((size & (size - 1)) == 0)
        {
            const int buck = static_cast<int>(LuauStrHash(needle, nlen) & static_cast<unsigned int>(size - 1));
            if (const std::uint64_t hit = StrtFind(hash, buck, needle, nlen))
                return hit;
        }
        const int cap = size > 4096 ? 4096 : size;
        for (int i = 0; i < cap; ++i)
        {
            if (const std::uint64_t hit = StrtFind(hash, i, needle, nlen))
                return hit;
        }
        return 0;
    }

    std::string ReadTs(std::uint64_t ts)
    {
        if (!OkPtr(ts) || (ts & 7) || !Driver)
            return {};
        if (Driver->Read<std::uint8_t>(ts + 1) != 6)
            return {};
        const std::uint32_t len = Driver->Read<std::uint32_t>(ts + 20);
        if (!len || len > 64)
            return {};
        char buf[65]{};
        if (Driver->ReadRaw(ts + 24, buf, len) != len)
            return {};
        return std::string(buf, buf + len);
    }

    bool SlotLive(const Slot& slot)
    {
        if (slot.index < 0 || !OkPtr(slot.tv) || !OkPtr(slot.proto))
            return false;
        const std::uint8_t tt = Driver->Read<std::uint8_t>(slot.proto + 1);
        if (tt != slot.protoTt)
            return false;
        return TvNumeric(slot.tv);
    }

    void KeepOnePair(std::vector<Slot>& hits)
    {
        Slot x{};
        Slot y{};
        bool gotX = false;
        bool gotY = false;
        for (const Slot& slot : hits)
        {
            if (slot.isY)
            {
                if (!gotY)
                {
                    y = slot;
                    gotY = true;
                }
            }
            else if (!gotX)
            {
                x = slot;
                gotX = true;
            }
        }
        hits.clear();
        if (gotX)
            hits.push_back(x);
        if (gotY)
            hits.push_back(y);
    }

    bool ScanKArray(std::uint64_t kArray, int sizek, KScan& out)
    {
        out = {};
        if (!OkPtr(kArray) || (kArray & 0xF) || sizek < 4 || sizek > 512)
            return false;

        std::vector<std::uint8_t> buf(static_cast<std::size_t>(sizek) * static_cast<std::size_t>(kTValueSize));
        if (Driver->ReadRaw(kArray, buf.data(), buf.size()) != buf.size())
            return false;

        int strBudget = g_anchors.empty() ? 16 : 0;
        for (int i = 0; i < sizek; ++i)
        {
            const std::size_t base = static_cast<std::size_t>(i) * static_cast<std::size_t>(kTValueSize);
            const int tag = TagAt(buf.data() + base, kTtOff);
            const int alt = TagAt(buf.data() + base, kTtAlt);
            std::uint64_t raw = 0;
            std::memcpy(&raw, buf.data() + base, sizeof(raw));

            if (tag == 6 || alt == 6)
            {
                if (g_anchors.count(raw))
                {
                    out.hasAnchor = true;
                    g_anchorTag.store(tag == 6 ? tag : alt);
                }
                else if (strBudget > 0)
                {
                    --strBudget;
                    if (ReadTs(raw) == kAnchor)
                    {
                        out.hasAnchor = true;
                        g_anchors.insert(raw);
                        g_anchorTag.store(tag == 6 ? tag : alt);
                        g_anchorStrings.store(static_cast<int>(g_anchors.size()));
                    }
                }
            }

            if (!TagNumeric(tag) && !TagNumeric(alt))
                continue;

            double num = 0.0;
            if (raw == kBits005)
                num = kSpreadX;
            else if (raw == kBits010)
                num = kSpreadY;
            else
            {
                std::memcpy(&num, &raw, sizeof(num));
                if (!std::isfinite(num) || std::fabs(num) > 1.0e6)
                {
                    const auto iv = static_cast<std::int64_t>(raw);
                    if (iv < -1000000 || iv > 1000000)
                        continue;
                    num = static_cast<double>(iv);
                }
            }

            if (num > 0.0089 && num < 0.0106)
            {
                out.hasCooldown = true;
                continue;
            }
            if (std::fabs(num - 0.5) <= 0.0001)
            {
                out.hasHalf = true;
                continue;
            }

            const bool isY = Match(num, kSpreadY) && !Match(num, kSpreadX);
            const bool isX = Match(num, kSpreadX);
            if (!isX && !isY)
                continue;
            if (isX)
                out.hasX = true;
            if (isY)
                out.hasY = true;

            Slot slot{};
            slot.kArray = kArray;
            slot.tv = kArray + static_cast<std::uint64_t>(i) * static_cast<std::uint64_t>(kTValueSize);
            slot.index = i;
            slot.sizek = sizek;
            slot.original = isY ? kSpreadY : kSpreadX;
            slot.isY = isY;
            out.hits.push_back(slot);
        }

        if (out.hits.size() > 6)
        {
            out.hits.clear();
            out.hasX = false;
            out.hasY = false;
        }
        return true;
    }

    bool StockMatch(const KScan& scan)
    {
        if (!scan.hasX || !scan.hasY)
            return false;
        if (scan.hits.size() < 2)
            return false;
        // Cooldown + both spread literals is the stock gun fingerprint.
        // GUN_COMBAT_TOGGLE often lives on a different proto, so it is a bonus.
        return scan.hasCooldown || scan.hasAnchor;
    }

    int ScoreScan(const KScan& scan)
    {
        int score = 0;
        if (scan.hasAnchor)
            score += 40;
        if (scan.hasCooldown)
            score += 25;
        if (scan.hasHalf)
            score += 8;
        if (scan.hasX && scan.hasY)
            score += 10;
        if (scan.hits.size() <= 4)
            score += 4;
        return score;
    }

    void TryProto(std::uint64_t proto, const std::uint8_t* cached, int cachedLen)
    {
        if (!OkPtr(proto) || (proto & 7))
            return;
        if (!g_scan.seen.insert(proto).second)
            return;

        std::uint8_t hdr[0xC0]{};
        if (cached && cachedLen >= static_cast<int>(sizeof(hdr)))
            std::memcpy(hdr, cached, sizeof(hdr));
        else if (!Driver || Driver->ReadRaw(proto, hdr, sizeof(hdr)) != sizeof(hdr))
            return;

        const std::uint8_t tt = hdr[1];
        if (tt < 4 || tt > 15)
            return;

        KScan best{};
        int bestScore = 0;
        int bestSizek = 0;
        std::uint64_t triedK[8]{};
        int triedN = 0;

        auto consider = [&](int kOff, int sizekOff)
        {
            if (kOff < 0 || sizekOff < 0 || kOff + 8 > static_cast<int>(sizeof(hdr)) || sizekOff + 4 > static_cast<int>(sizeof(hdr)))
                return;
            std::int32_t sizek = 0;
            std::uint64_t kArray = 0;
            std::memcpy(&sizek, hdr + sizekOff, sizeof(sizek));
            std::memcpy(&kArray, hdr + kOff, sizeof(kArray));
            if (!OkPtr(kArray) || (kArray & 0xF) || sizek < 4 || sizek > 512)
                return;
            for (int i = 0; i < triedN; ++i)
            {
                if (triedK[i] == kArray)
                    return;
            }
            if (triedN < 8)
                triedK[triedN++] = kArray;

            KScan scan{};
            if (!ScanKArray(kArray, sizek, scan) || !StockMatch(scan))
                return;
            const int score = ScoreScan(scan);
            if (score <= bestScore)
                return;
            bestScore = score;
            best = std::move(scan);
            bestSizek = sizek;
            g_liveK = kOff;
            g_liveSizek = sizekOff;
        };

        consider(g_liveK, g_liveSizek);
        for (const Layout& lay : kLayouts)
            consider(lay.kOff, lay.sizekOff);

        if (bestScore <= 0)
            return;

        KeepOnePair(best.hits);
        if (best.hits.size() < 2)
            return;

        if (best.hasCooldown)
            g_protoCooldown.fetch_add(1);
        if (best.hasAnchor)
            g_protoAnchored.fetch_add(1);
        g_protoPair.fetch_add(1);
        g_gunProtos.fetch_add(1);
        g_slotIndex.store(best.hits.back().index);
        g_slotSizek.store(bestSizek);

        for (Slot& slot : best.hits)
        {
            slot.proto = proto;
            slot.protoTt = tt;
            slot.sizek = bestSizek;
            if (!g_scan.seenTv.insert(slot.tv).second)
                continue;
            g_scan.found.push_back(slot);
        }
    }

    bool Interesting(int tt)
    {
        if (tt == 8)
            return true;
        if (tt == 11 || tt == 12)
            return true;
        if (g_wide && (tt == 4 || tt == 10 || tt == 13 || tt == 9))
            return true;
        return false;
    }

    void NoteCensus(int tt)
    {
        g_censusBlocks.fetch_add(1);
        g_gcObjects.fetch_add(1);
        if (tt > 0 && tt <= 15)
            g_censusCollectable.fetch_add(1);
        if (tt == 7)
            g_censusTables.fetch_add(1);
        if (tt == 8)
            g_censusFunctions.fetch_add(1);
        if (tt == 11 || tt == 12)
            g_censusProtos.fetch_add(1);
    }

    void OnObject(std::uint64_t obj, int tt, const std::uint8_t* bytes, int avail, int& deepBudget)
    {
        if (deepBudget <= 0)
            return;
        --deepBudget;
        if (tt == 8 || (g_wide && tt == 9))
        {
            const std::uint8_t isC = (bytes && avail > 3) ? bytes[3] : Driver->Read<std::uint8_t>(obj + 3);
            if (isC != 0)
                return;
            g_fnScanned.fetch_add(1);
            g_fnTotal.fetch_add(1);
            static const int kProtoOffs[] = { 0x18, 0x10, 0x20 };
            for (int off : kProtoOffs)
            {
                std::uint64_t proto = 0;
                if (bytes && avail >= off + 8)
                    std::memcpy(&proto, bytes + off, sizeof(proto));
                else
                    proto = Driver->Read<std::uint64_t>(obj + static_cast<std::uint64_t>(off));
                TryProto(proto, nullptr, 0);
            }
            return;
        }

        TryProto(obj, bytes, avail);
    }

    std::uint64_t GcoNext(std::uint64_t obj, int tt)
    {
        if (tt == 7)
            return Driver->Read<std::uint64_t>(obj + 40);
        return Driver->Read<std::uint64_t>(obj + 8);
    }

    void AddJob(std::uint64_t head, std::uint64_t sentinel, int nextOff, int limit)
    {
        if (!OkPtr(head) || head == sentinel)
            return;
        Job job{};
        job.head = head;
        job.sentinel = sentinel;
        job.nextOff = nextOff;
        job.limit = limit;
        g_scan.jobs.push_back(job);
    }

    void BeginScan()
    {
        const ULONGLONG now = GetTickCount64();
        if (now < g_nextVmProbe)
            return;
        if (!ResolveVm(g_vm))
        {
            g_gcReady.store(false);
            g_nextVmProbe = now + 500;
            return;
        }
        g_nextVmProbe = 0;
        g_gcReady.store(true);
        g_scan = {};
        g_scan.started = true;
        g_anchors.clear();
        if (const std::uint64_t ts = FindStrt(g_vm.G, kAnchor))
            g_anchors.insert(ts);
        g_anchorStrings.store(static_cast<int>(g_anchors.size()));
        g_fnScanned.store(0);
        g_fnTotal.store(0);
        g_protoTotal.store(0);
        g_tableTotal.store(0);
        g_gunProtos.store(0);
        g_protoCooldown.store(0);
        g_protoPair.store(0);
        g_protoAnchored.store(0);
        g_censusPages.store(0);
        g_censusBlocks.store(0);
        g_censusCollectable.store(0);
        g_censusTables.store(0);
        g_censusFunctions.store(0);
        g_censusProtos.store(0);
        g_gcObjects.store(0);
        g_chainPages.store(0);

        g_scan.gco.push_back(Driver->Read<std::uint64_t>(g_vm.G + Offsets::LuauGlobal::gray));
        g_scan.gco.push_back(Driver->Read<std::uint64_t>(g_vm.G + Offsets::LuauGlobal::grayagain));
        g_scan.gco.push_back(Driver->Read<std::uint64_t>(g_vm.G + Offsets::LuauGlobal::weak));

        AddJob(
            Driver->Read<std::uint64_t>(g_vm.G + Offsets::LuauGlobal::gcopages),
            g_vm.G + Offsets::LuauGlobal::gcopages_end,
            static_cast<int>(Offsets::LuauGlobal::page_next_free),
            200000);
        AddJob(
            Driver->Read<std::uint64_t>(g_vm.G + Offsets::LuauGlobal::gcopages_large),
            0,
            static_cast<int>(Offsets::LuauGlobal::page_next_all),
            200000);
        for (int sc = 0; sc < 48; ++sc)
        {
            const std::uint64_t head = Driver->Read<std::uint64_t>(
                g_vm.G + Offsets::LuauGlobal::gcopages_sizeclass + static_cast<std::uint64_t>(sc) * 8ull);
            AddJob(head, 0, static_cast<int>(Offsets::LuauGlobal::page_next_free), 20000);
        }
        if (!g_scan.jobs.empty())
        {
            g_chainHead.store(g_scan.jobs.front().head);
            g_chainNext.store(g_scan.jobs.front().nextOff);
        }
        g_walkOk.store(g_scan.jobs.size() > 2);
    }

    void AdvancePage()
    {
        if (g_scan.job >= g_scan.jobs.size())
        {
            g_scan.page = 0;
            return;
        }
        const Job& job = g_scan.jobs[g_scan.job];
        std::uint64_t next = 0;
        if (g_scan.buf.size() >= static_cast<std::size_t>(job.nextOff + 8))
            std::memcpy(&next, g_scan.buf.data() + job.nextOff, sizeof(next));
        else if (g_scan.page)
            next = Driver->Read<std::uint64_t>(g_scan.page + static_cast<std::uint64_t>(job.nextOff));
        g_scan.buf.clear();
        g_scan.objI = 0;
        g_scan.objCap = 0;
        g_scan.blockSize = 0;
        if (!next || next == g_scan.page)
        {
            ++g_scan.job;
            g_scan.page = 0;
            g_scan.pageI = 0;
            return;
        }
        g_scan.page = next;
        ++g_scan.pageI;
    }

    bool LoadPage()
    {
        if (g_scan.job >= g_scan.jobs.size())
            return false;
        const Job& job = g_scan.jobs[g_scan.job];
        if (!g_scan.page)
        {
            g_scan.page = job.head;
            g_scan.pageI = 0;
        }
        if (!g_scan.page || g_scan.page == job.sentinel || !OkPtr(g_scan.page) || g_scan.pageI >= job.limit)
        {
            ++g_scan.job;
            g_scan.page = 0;
            g_scan.buf.clear();
            return true;
        }

        const std::int32_t pageSize = Driver->Read<std::int32_t>(g_scan.page + 32);
        const std::int32_t blockSize = Driver->Read<std::int32_t>(g_scan.page + 36);
        g_scan.buf.clear();
        g_scan.objI = 0;
        g_scan.objCap = 0;
        g_scan.blockSize = 0;
        g_censusPages.fetch_add(1);
        g_chainPages.fetch_add(1);
        if (blockSize >= 40 && blockSize <= 768 && pageSize >= 128 && pageSize <= 65536)
        {
            g_scan.buf.resize(static_cast<std::size_t>(pageSize));
            if (Driver->ReadRaw(g_scan.page, g_scan.buf.data(), g_scan.buf.size()) == g_scan.buf.size())
            {
                const int cap = (pageSize - 64) / blockSize;
                if (cap > 0 && cap < 20000)
                {
                    g_scan.objCap = cap;
                    g_scan.blockSize = blockSize;
                }
            }
            else
            {
                g_scan.buf.clear();
            }
        }
        g_walkOk.store(g_chainPages.load() > 2);
        return true;
    }

    void CommitFound()
    {
        std::lock_guard<std::mutex> lock(g_mu);
        std::unordered_set<std::uint64_t> have;
        have.reserve(g_slots.size() + g_scan.found.size());
        for (const Slot& slot : g_slots)
            have.insert(slot.tv);
        for (Slot& slot : g_scan.found)
        {
            if (!SlotLive(slot))
                continue;
            if (!have.insert(slot.tv).second)
                continue;
            g_slots.push_back(slot);
        }
        g_slotCount.store(static_cast<int>(g_slots.size()));
        g_protoTotal.store(g_censusProtos.load());
        g_tableTotal.store(g_censusTables.load());
        if (g_slots.size() >= 2 && g_protoAnchored.load() <= 0)
            g_protoAnchored.store(1);
    }

    void StepScan()
    {
        if (!g_scan.started)
            BeginScan();
        if (!g_scan.started || g_scan.done)
            return;

        int deep = 24;
        int pages = 0;
        int gcoBudget = 300;

        while (g_scan.phase == 0 && gcoBudget > 0 && deep > 0 && g_scan.gcoSteps < 80000)
        {
            if (!g_scan.gcoCur)
            {
                if (g_scan.gcoJob >= g_scan.gco.size())
                {
                    g_scan.phase = 1;
                    break;
                }
                g_scan.gcoCur = g_scan.gco[g_scan.gcoJob++];
            }
            if (!OkPtr(g_scan.gcoCur) || (g_scan.gcoCur & 7))
            {
                g_scan.gcoCur = 0;
                continue;
            }
            const int tt = static_cast<int>(Driver->Read<std::uint8_t>(g_scan.gcoCur + 1));
            if (tt <= 0 || tt > 15)
            {
                g_scan.gcoCur = 0;
                continue;
            }
            NoteCensus(tt);
            if (Interesting(tt))
            {
                if (deep <= 0)
                    break;
                OnObject(g_scan.gcoCur, tt, nullptr, 0, deep);
            }
            const std::uint64_t nxt = GcoNext(g_scan.gcoCur, tt);
            if (nxt == g_scan.gcoCur)
                g_scan.gcoCur = 0;
            else
                g_scan.gcoCur = nxt;
            ++g_scan.gcoSteps;
            --gcoBudget;
        }

        while (g_scan.phase == 1 && pages < 8 && deep > 0)
        {
            if (g_scan.job >= g_scan.jobs.size() && !g_scan.page)
                break;
            if (g_scan.buf.empty() && g_scan.objCap == 0)
            {
                if (!LoadPage())
                    break;
                if (g_scan.job >= g_scan.jobs.size() && !g_scan.page)
                    break;
                // LoadPage already moved to the next job when this page was unusable.
                if (!g_scan.page)
                {
                    ++pages;
                    continue;
                }
                if (g_scan.objCap == 0)
                {
                    AdvancePage();
                    ++pages;
                    continue;
                }
            }

            while (g_scan.objI < g_scan.objCap && deep > 0)
            {
                const int off = 64 + g_scan.objI * g_scan.blockSize;
                if (off < 0 || off + 2 >= static_cast<int>(g_scan.buf.size()))
                {
                    ++g_scan.objI;
                    continue;
                }
                const int tt = static_cast<int>(g_scan.buf[static_cast<std::size_t>(off) + 1]);
                NoteCensus(tt);
                if (Interesting(tt))
                {
                    if (deep <= 0)
                        break;
                    const int avail = (std::min)(g_scan.blockSize, static_cast<int>(g_scan.buf.size()) - off);
                    const std::uint64_t obj = g_scan.page + static_cast<std::uint64_t>(off);
                    OnObject(obj, tt, g_scan.buf.data() + off, avail, deep);
                }
                ++g_scan.objI;
            }
            if (g_scan.objI >= g_scan.objCap)
            {
                AdvancePage();
                ++pages;
            }
            else
            {
                break;
            }
        }

        if (g_scan.phase == 1 && g_scan.job >= g_scan.jobs.size() && !g_scan.page)
        {
            g_scan.done = true;
            g_scanDoneMs = GetTickCount64();
            if (!g_scan.committed)
            {
                g_scan.committed = true;
                CommitFound();
            }
            if (g_gunProtos.load() == 0 && !g_didWide && g_fnScanned.load() > 30)
            {
                g_wide = true;
                g_didWide = true;
                const Vm keep = g_vm;
                g_scan = {};
                g_vm = keep;
                g_forceScan = true;
            }
        }
    }

    void PruneUnlocked()
    {
        if (!Driver)
            return;
        g_slots.erase(
            std::remove_if(g_slots.begin(), g_slots.end(), [](const Slot& slot) { return !SlotLive(slot); }),
            g_slots.end());
        g_slotCount.store(static_cast<int>(g_slots.size()));
    }

    void ApplyZeroUnlocked()
    {
        bool wrote = false;
        for (const Slot& slot : g_slots)
        {
            if (!SlotLive(slot))
                continue;
            double cur = 0.0;
            if (!ReadNumber(slot.tv, cur))
                continue;
            if (cur > 0.0089 && cur < 0.0106)
                continue;
            if (std::fabs(cur) > 1.0e-8)
            {
                if (!WriteNumber(slot.tv, 0.0))
                    continue;
                wrote = true;
            }
            g_writeMilli.store(0);
            double back = 0.0;
            if (ReadNumber(slot.tv, back))
                g_readMilli.store(static_cast<int>(back * 10000.0));
        }
        g_active.store(!g_slots.empty());
        (void)wrote;
    }

    void RestoreUnlocked()
    {
        const bool canWrite = Attached();
        if (canWrite)
        {
            for (const Slot& slot : g_slots)
            {
                if (!SlotLive(slot))
                    continue;
                WriteNumber(slot.tv, slot.original);
            }
        }
        g_slots.clear();
        g_slotCount.store(0);
        g_active.store(false);
    }
}

void init()
{
    std::lock_guard<std::mutex> lock(g_mu);
    g_forceScan = true;
    g_scan = {};
    g_wide = false;
    g_didWide = false;
}

bool IsActive()
{
    return g_active.load();
}

void RestoreAll()
{
    std::lock_guard<std::mutex> lock(g_mu);
    RestoreUnlocked();
}

DebugStatus GetDebugStatus()
{
    DebugStatus dbg{};
    dbg.gc_ready = g_gcReady.load();
    dbg.gc_walk_ok = g_walkOk.load();
    dbg.place_id = static_cast<int64_t>(g_place.load() ? g_place.load() : Globals::GameID);
    dbg.game_id = static_cast<int64_t>(g_game.load());
    dbg.stock_dh = IsStockPlace(static_cast<std::uint64_t>(dbg.place_id), static_cast<std::uint64_t>(dbg.game_id));
    dbg.zee_hood = false;
    dbg.feature_enabled = Globals::Settings::Silent_Aim_No_Spread;
    dbg.key_enabled = Globals::Settings::Silent_Aim && Globals::Settings::Silent_Aim_Method != 0;
    dbg.should_run = g_should.load();
    dbg.active = g_active.load();
    dbg.slot_count = g_slotCount.load();
    dbg.slot_index = g_slotIndex.load();
    dbg.slot_sizek = g_slotSizek.load();
    dbg.write_milli = g_writeMilli.load();
    dbg.read_milli = g_readMilli.load();
    dbg.percent_x = g_active.load() ? 0 : 100;
    dbg.percent_y = dbg.percent_x;
    dbg.gc_objects = g_gcObjects.load();
    dbg.fn_scanned = g_fnScanned.load();
    dbg.fn_total = g_fnTotal.load();
    dbg.proto_total = g_protoTotal.load();
    dbg.table_total = g_tableTotal.load();
    dbg.gun_protos = g_gunProtos.load();
    dbg.anchor_strings = g_anchorStrings.load();
    dbg.proto_cooldown = g_protoCooldown.load();
    dbg.proto_stock_pair = g_protoPair.load();
    dbg.proto_anchored = g_protoAnchored.load();
    dbg.anchor_tag = g_anchorTag.load();
    dbg.census_pages = g_censusPages.load();
    dbg.census_blocks = g_censusBlocks.load();
    dbg.census_collectable = g_censusCollectable.load();
    dbg.census_tables = g_censusTables.load();
    dbg.census_functions = g_censusFunctions.load();
    dbg.census_protos = g_censusProtos.load();
    dbg.chain_head = g_chainHead.load();
    dbg.chain_next_off = g_chainNext.load();
    dbg.chain_pages = g_chainPages.load();
    dbg.global_state = g_vm.G;
    dbg.heap_bytes = g_vm.heap;
    dbg.lua_state = g_vm.L;
    dbg.script_context = g_vm.sc;
    dbg.vm_wrapper = g_vm.wrapper;
    dbg.vm_wrapper_off = g_vm.wrapperOff;
    dbg.wrapper_lua_state = g_vm.L;
    dbg.data_model = Globals::Datamodel.Address;
    return dbg;
}

void Tick()
{
    if (!Attached())
    {
        std::lock_guard<std::mutex> lock(g_mu);
        g_slots.clear();
        g_slotCount.store(0);
        g_active.store(false);
        g_should.store(false);
        g_gcReady.store(false);
        g_scan = {};
        g_vm = {};
        return;
    }

    const std::uint64_t place = ReadPlace();
    const std::uint64_t game = ReadGame();
    g_place.store(place);
    g_game.store(game);
    if (place != g_lastPlace)
    {
        {
            std::lock_guard<std::mutex> lock(g_mu);
            RestoreUnlocked();
        }
        g_lastPlace = place;
        g_scan = {};
        g_vm = {};
        g_anchors.clear();
        g_wide = false;
        g_didWide = false;
        g_forceScan = true;
    }

    const bool want = SettingsWanted() && PlaceAllowed(place, game);
    g_should.store(want);
    if (!want)
    {
        std::lock_guard<std::mutex> lock(g_mu);
        RestoreUnlocked();
        return;
    }

    const std::uint64_t character = Globals::LocalPlayer.Character.Address;
    if (character && character != g_lastChar)
    {
        g_lastChar = character;
        g_forceScan = true;
        g_scan = {};
        g_wide = false;
        g_didWide = false;
    }

    if (g_forceScan)
    {
        g_forceScan = false;
        if (g_scan.started)
            g_scan = {};
    }

    if (!g_scan.started || !g_scan.done)
        StepScan();
    else if (g_slotCount.load() == 0 && GetTickCount64() - g_scanDoneMs > 2000)
    {
        g_scan = {};
        g_wide = false;
        g_didWide = false;
        StepScan();
    }

    {
        std::lock_guard<std::mutex> lock(g_mu);
        PruneUnlocked();
        if (!g_slots.empty())
            ApplyZeroUnlocked();
        else
            g_active.store(false);
    }
}
}

#pragma optimize("", on)
