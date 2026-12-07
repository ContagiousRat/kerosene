#include "InventorySorter.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "Globals.hxx"
#include "Engine/Offsets/Offsets.h"
#include "Driver/Driver.h"
#include "Core/Graphics/Graphics.h"
#include "Core/WebAuth/skStr.h"

#pragma optimize("", off)

namespace InventorySorter
{
namespace
{

bool Plausible(std::uint64_t address)
{
    return address > 0x10000ull && address < 0x00007FFFFFFFFFFFull;
}

bool Game_Focused()
{
    const HWND fg = GetForegroundWindow();
    if (!fg)
        return false;
    if (Graphic && Graphic->Detail && fg == Graphic->Detail->Window)
        return true;
    const std::string title = XS("Roblox");
    const HWND roblox = FindWindowA(nullptr, title.c_str());
    return roblox && (fg == roblox || IsChild(roblox, fg));
}

std::string NormalizeWeapon(std::string s)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '['))
        s.erase(s.begin());
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == ']'))
        s.pop_back();
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s)
    {
        if (c == ' ' || c == '_' || c == '-')
            continue;
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

bool SlotConfigured(const char* slot)
{
    if (!slot || !slot[0])
        return false;
    const std::string n = NormalizeWeapon(slot);
    return !n.empty() && n != "none" && n != "empty" && n != "-";
}

bool NameMatches(const std::string& tool_name, const char* want)
{
    if (!SlotConfigured(want))
        return false;
    const std::string a = NormalizeWeapon(tool_name);
    const std::string b = NormalizeWeapon(want);
    if (a.empty() || b.empty())
        return false;
    if (a == b)
        return true;
    return a.find(b) != std::string::npos || b.find(a) != std::string::npos;
}

bool CopySlot(std::uint64_t parent, std::uint64_t child,
    std::uint64_t* out_a, std::uint64_t* out_b, std::uint64_t* out_at)
{
    const std::uint64_t start = Driver->Read<std::uint64_t>(parent + Offsets::Instance::ChildrenStart);
    if (!Plausible(start))
        return false;
    const std::uint64_t begin = Driver->Read<std::uint64_t>(start);
    const std::uint64_t end = Driver->Read<std::uint64_t>(start + Offsets::Instance::ChildrenEnd);
    if (!Plausible(begin) || end < begin || (end - begin) > 0x200000ull)
        return false;
    for (std::uint64_t p = begin; p + 0x10 <= end; p += 0x10)
    {
        if (Driver->Read<std::uint64_t>(p) == child)
        {
            *out_a = Driver->Read<std::uint64_t>(p);
            *out_b = Driver->Read<std::uint64_t>(p + 8);
            *out_at = p;
            return true;
        }
    }
    return false;
}

bool RemoveChild(std::uint64_t parent, std::uint64_t at)
{
    const std::uint64_t start = Driver->Read<std::uint64_t>(parent + Offsets::Instance::ChildrenStart);
    if (!Plausible(start))
        return false;
    std::uint64_t end = Driver->Read<std::uint64_t>(start + Offsets::Instance::ChildrenEnd);
    if (at + 0x10 < end)
    {
        for (std::uint64_t p = at; p + 0x10 < end; p += 0x10)
        {
            Driver->Write<std::uint64_t>(p, Driver->Read<std::uint64_t>(p + 0x10));
            Driver->Write<std::uint64_t>(p + 8, Driver->Read<std::uint64_t>(p + 0x18));
        }
    }
    if (end >= 0x10)
        Driver->Write<std::uint64_t>(start + Offsets::Instance::ChildrenEnd, end - 0x10);
    return true;
}

bool AppendChild(std::uint64_t parent, std::uint64_t a, std::uint64_t b)
{
    const std::uint64_t start = Driver->Read<std::uint64_t>(parent + Offsets::Instance::ChildrenStart);
    if (!Plausible(start))
        return false;
    const std::uint64_t end = Driver->Read<std::uint64_t>(start + Offsets::Instance::ChildrenEnd);
    const std::uint64_t cap = Driver->Read<std::uint64_t>(start + 0x10);
    if (cap && end + 0x10 > cap)
        return false;
    Driver->Write<std::uint64_t>(end, a);
    Driver->Write<std::uint64_t>(end + 8, b);
    Driver->Write<std::uint64_t>(start + Offsets::Instance::ChildrenEnd, end + 0x10);
    return true;
}

bool SetParent(std::uint64_t child, std::uint64_t new_parent)
{
    if (!Plausible(child))
        return false;
    const std::uint64_t old = Driver->Read<std::uint64_t>(child + Offsets::Instance::Parent);
    if (old == new_parent)
        return true;

    std::uint64_t a = 0, b = 0, at = 0;
    const bool have = Plausible(old) && CopySlot(old, child, &a, &b, &at) && a;
    if (have)
        RemoveChild(old, at);
    if (new_parent && have)
        AppendChild(new_parent, a, b);

    for (int i = 0; i < 3; ++i)
        Driver->Write<std::uint64_t>(child + Offsets::Instance::Parent, new_parent);
    return true;
}

void CollectTools(std::uint64_t container, std::vector<std::uint64_t>& out)
{
    if (!Plausible(container))
        return;
    for (SDK::Instance child : SDK::Instance(container).Children())
    {
        if (!child.Address)
            continue;
        const std::string cls = child.Class();
        if (cls == XS("Tool").c_str() || cls == XS("HopperBin").c_str())
            out.push_back(child.Address);
    }
}

void UnequipAll(std::uint64_t character, std::uint64_t backpack)
{
    if (!Plausible(character) || !Plausible(backpack))
        return;
    std::vector<std::uint64_t> equipped;
    CollectTools(character, equipped);
    for (std::uint64_t tool : equipped)
        SetParent(tool, backpack);
    if (!equipped.empty())
        Sleep(40);
}

std::uint64_t FindMatchingTool(std::vector<std::uint64_t>& pool, const char* want,
    std::unordered_set<std::uint64_t>& used)
{
    if (!SlotConfigured(want))
        return 0;
    for (std::uint64_t tool : pool)
    {
        if (used.count(tool))
            continue;
        if (!NameMatches(SDK::Instance(tool).Name(), want))
            continue;
        used.insert(tool);
        return tool;
    }
    return 0;
}

void TapBackpackKey()
{
    INPUT inputs[2]{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = VK_OEM_3;
    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = VK_OEM_3;
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, inputs, sizeof(INPUT));
}

bool RewriteBackpackOrder(std::uint64_t backpack, const std::vector<std::uint64_t>& desired)
{
    if (!Plausible(backpack) || desired.empty() || !Driver)
        return false;

    const std::uint64_t start = Driver->Read<std::uint64_t>(backpack + Offsets::Instance::ChildrenStart);
    if (!Plausible(start))
        return false;
    const std::uint64_t begin = Driver->Read<std::uint64_t>(start);
    const std::uint64_t end = Driver->Read<std::uint64_t>(start + Offsets::Instance::ChildrenEnd);
    if (!Plausible(begin) || end < begin || (end - begin) > 0x200000ull)
        return false;

    // Snapshot every child slot (tool + non-tool) so we can rebuild in order.
    struct Slot { std::uint64_t a = 0; std::uint64_t b = 0; };
    std::vector<Slot> all;
    all.reserve(static_cast<size_t>((end - begin) / 0x10));
    for (std::uint64_t p = begin; p + 0x10 <= end; p += 0x10)
    {
        Slot s{};
        s.a = Driver->Read<std::uint64_t>(p);
        s.b = Driver->Read<std::uint64_t>(p + 8);
        if (s.a)
            all.push_back(s);
    }
    if (all.empty())
        return false;

    std::unordered_set<std::uint64_t> placed;
    std::vector<Slot> rebuilt;
    rebuilt.reserve(all.size());

    auto take = [&](std::uint64_t addr) -> bool {
        if (!addr || placed.count(addr))
            return false;
        for (const Slot& s : all)
        {
            if (s.a != addr)
                continue;
            rebuilt.push_back(s);
            placed.insert(addr);
            return true;
        }
        return false;
    };

    for (std::uint64_t tool : desired)
        take(tool);
    for (const Slot& s : all)
    {
        if (!placed.count(s.a))
            rebuilt.push_back(s);
    }

    if (rebuilt.size() != all.size())
        return false;

    for (size_t i = 0; i < rebuilt.size(); ++i)
    {
        const std::uint64_t p = begin + i * 0x10ull;
        Driver->Write<std::uint64_t>(p, rebuilt[i].a);
        Driver->Write<std::uint64_t>(p + 8, rebuilt[i].b);
    }
    Driver->Write<std::uint64_t>(start + Offsets::Instance::ChildrenEnd, begin + rebuilt.size() * 0x10ull);
    return true;
}

bool SortInventory()
{
    const std::uint64_t local = Globals::LocalPlayer.Player.Address;
    const std::uint64_t character = Globals::LocalPlayer.Character.Address;
    if (!Plausible(local) || !Driver)
        return false;

    const std::uint64_t backpack = SDK::Instance(local).Find_First_Child(XS("Backpack").c_str()).Address;
    if (!Plausible(backpack))
        return false;

    UnequipAll(character, backpack);

    std::vector<std::uint64_t> pool;
    CollectTools(backpack, pool);
    CollectTools(character, pool);
    if (pool.empty())
        return false;

    // Ensure every tool lives under Backpack before we rewrite child order.
    for (std::uint64_t tool : pool)
    {
        const std::uint64_t parent = Driver->Read<std::uint64_t>(tool + Offsets::Instance::Parent);
        if (parent != backpack)
            SetParent(tool, backpack);
    }
    Sleep(30);

    pool.clear();
    CollectTools(backpack, pool);
    if (pool.empty())
        return false;

    const char* slots[6] = {
        Globals::Settings::InvSort_Slot1, Globals::Settings::InvSort_Slot2, Globals::Settings::InvSort_Slot3,
        Globals::Settings::InvSort_Slot4, Globals::Settings::InvSort_Slot5, Globals::Settings::InvSort_Slot6
    };

    std::unordered_set<std::uint64_t> used;
    std::vector<std::uint64_t> ordered;
    ordered.reserve(6);
    for (const char* slot : slots)
    {
        if (const std::uint64_t tool = FindMatchingTool(pool, slot, used))
            ordered.push_back(tool);
    }

    std::vector<std::uint64_t> leftover;
    for (std::uint64_t tool : pool)
    {
        if (!used.count(tool))
            leftover.push_back(tool);
    }
    if (ordered.empty())
        return false;

    std::vector<std::uint64_t> desired = ordered;
    desired.insert(desired.end(), leftover.begin(), leftover.end());

    if (Game_Focused())
    {
        TapBackpackKey();
        Sleep(50);
    }

    // Prefer in-place children rewrite — Lighting park/reparent is fragile on live clients.
    bool ok = RewriteBackpackOrder(backpack, desired);
    if (!ok)
    {
        std::uint64_t lighting = Globals::Lighting.Address;
        if (!Plausible(lighting))
            lighting = Globals::Datamodel.Find_First_Child_Of_Class(XS("Lighting").c_str()).Address;
        if (Plausible(lighting))
        {
            for (std::uint64_t tool : desired)
            {
                SetParent(tool, lighting);
                Sleep(12);
            }
            Sleep(40);
            for (std::uint64_t tool : desired)
            {
                SetParent(tool, backpack);
                Sleep(40);
            }
            ok = true;
        }
    }

    UnequipAll(character, backpack);

    if (Game_Focused())
    {
        Sleep(30);
        TapBackpackKey();
    }
    return ok;
}

bool Key_Active(int mode, int key, bool& toggle, bool& was_down)
{
    // 0 = always. Also treat "toggle/hold with no key" as always so enable works out of the box.
    if (mode == 0 || key <= 0)
        return Game_Focused();
    const bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
    const bool focused = Game_Focused();
    if (mode == 2)
    {
        was_down = down;
        return focused && down;
    }
    if (focused && down && !was_down)
        toggle = !toggle;
    was_down = down;
    return toggle;
}

}

void RunService()
{
    bool toggle = false;
    bool was_down = false;
    bool was_active = false;

    while (true)
    {

        try
        {
            if (!Globals::Settings::InvSort_Enabled || !Driver || !Driver->Get_Handle())
            {
                was_active = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                continue;
            }

            const int mode = Globals::Settings::InvSort_Mode;
            const bool active = Key_Active(mode, Globals::Settings::InvSort_Key, toggle, was_down);

            if (mode == 0)
            {
                if (active)
                {
                    SortInventory();
                    std::this_thread::sleep_for(std::chrono::milliseconds(900));
                    continue;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
                continue;
            }

            if (active && !was_active)
                SortInventory();
            was_active = active;
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }

}
}

#pragma optimize("", on)
