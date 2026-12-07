#include "Highlight.h"

#include <Windows.h>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <thread>
#include <unordered_map>
#include <vector>

#include "Globals.hxx"
#include "Engine/Offsets/Offsets.h"
#include "Driver/Driver.h"
#include "features/lua/vm/InstanceCreate.h"
#include "Core/WebAuth/skStr.h"

#pragma optimize("", off)

namespace Highlight
{
namespace
{

struct Style
{
    float fill[3]{};
    float line[3]{};
    float ft = 0.5f;
    float ot = 0.f;
    std::int32_t depth = 1;
};

struct Rec
{
    std::uint64_t inst = 0;
    std::uint64_t character = 0;
    Style style{};
};

bool Ok(std::uint64_t address)
{
    return address > 0x10000ull && address < 0x00007FFFFFFFFFFFull;
}

Style StyleNow()
{
    Style style{};
    style.fill[0] = Globals::Visuals::Highlight_Fill[0];
    style.fill[1] = Globals::Visuals::Highlight_Fill[1];
    style.fill[2] = Globals::Visuals::Highlight_Fill[2];
    style.line[0] = Globals::Visuals::Highlight_Outline[0];
    style.line[1] = Globals::Visuals::Highlight_Outline[1];
    style.line[2] = Globals::Visuals::Highlight_Outline[2];
    float ft = Globals::Visuals::Highlight_Fill_Transparency;
    float ot = Globals::Visuals::Highlight_Outline_Transparency;
    if (!std::isfinite(ft)) ft = 0.5f;
    if (!std::isfinite(ot)) ot = 0.f;
    if (ft < 0.f) ft = 0.f;
    if (ft > 1.f) ft = 1.f;
    if (ot < 0.f) ot = 0.f;
    if (ot > 1.f) ot = 1.f;
    style.ft = ft;
    style.ot = ot;
    // Roblox HighlightDepthMode: AlwaysOnTop = 0, Occluded = 1.
    // UI 0 is Occluded, UI 1 is Always On Top.
    style.depth = Globals::Visuals::Highlight_Depth != 0 ? 0 : 1;
    return style;
}

std::uint64_t Folder()
{
    if (Globals::LocalPlayer.Player.Address)
    {
        const SDK::Instance gui = SDK::Instance(Globals::LocalPlayer.Player.Address)
            .Find_First_Child_Of_Class(XS("PlayerGui").c_str());
        if (Ok(gui.Address))
            return gui.Address;
    }
    if (Globals::Datamodel.Address)
    {
        const SDK::Instance core = Globals::Datamodel.Find_First_Child_Of_Class(XS("CoreGui").c_str());
        if (Ok(core.Address))
            return core.Address;
    }
    return 0;
}

void WriteStyle(std::uint64_t inst, const Style& style)
{
    Driver->Write<std::uint8_t>(inst + Offsets::Highlight::Enabled, 1);
    Driver->WriteRaw(inst + Offsets::Highlight::FillColor, style.fill, sizeof(style.fill));
    Driver->WriteRaw(inst + Offsets::Highlight::OutlineColor, style.line, sizeof(style.line));
    Driver->Write<float>(inst + Offsets::Highlight::FillTransparency, style.ft);
    Driver->Write<float>(inst + Offsets::Highlight::OutlineTransparency, style.ot);
    Driver->Write<std::int32_t>(inst + Offsets::Highlight::DepthMode, style.depth);
}

void WriteAdornee(std::uint64_t inst, std::uint64_t character)
{
    // This dump places OutlineColor 12 bytes after Adornee, so only the
    // instance pointer is stored. A second qword would overlap the color.
    Driver->Write<std::uint64_t>(inst + Offsets::Highlight::Adornee, character);
}

bool Aimed(std::uint64_t inst, std::uint64_t character)
{
    if (!Ok(inst) || !Ok(character))
        return false;
    const std::uint64_t parent = Driver->Read<std::uint64_t>(inst + Offsets::Instance::Parent);
    if (!Ok(parent))
        return false;
    const std::uint64_t adornee = Driver->Read<std::uint64_t>(inst + Offsets::Highlight::Adornee);
    return adornee == character;
}

void Drop(std::uint64_t inst)
{
    if (!Ok(inst))
        return;
    Cheat::Features::InstanceCreate::SetParent(inst, 0);
}

bool Spawn(std::uint64_t* out, const Style& style, std::uint64_t character, std::uint64_t folder)
{
    *out = 0;
    if (!Ok(folder) || !Ok(character))
        return false;
    std::uint64_t inst = 0;
    const std::string cls = XS("Highlight");
    if (!Cheat::Features::InstanceCreate::New(cls.c_str(), folder, &inst) || !Ok(inst))
        return false;
    WriteStyle(inst, style);
    WriteAdornee(inst, character);
    Cheat::Features::InstanceCreate::SetParent(inst, 0);
    if (!Cheat::Features::InstanceCreate::SetParent(inst, folder))
        return false;
    WriteAdornee(inst, character);
    WriteStyle(inst, style);
    *out = inst;
    return true;
}

bool SameTeam(const SDK::Player& player)
{
    if (!Globals::Settings::Team_Check)
        return false;
    const std::uint64_t local_team = Globals::LocalPlayer.Team.Address;
    const std::uint64_t team = player.Team.Address;
    return local_team != 0 && team != 0 && local_team == team;
}

}

void RunService()
{
    std::unordered_map<std::uint64_t, Rec> live;

    while (true)
    {

        try
        {
            if (!Globals::Visuals::Highlight_Enabled || !Driver || !Driver->Get_Handle())
            {
                for (auto& entry : live)
                    Drop(entry.second.inst);
                live.clear();
                std::this_thread::sleep_for(std::chrono::milliseconds(120));
                continue;
            }

            const std::uint64_t folder = Folder();
            const Style style = StyleNow();
            const auto snapshot = Globals::Player_Cache.get();
            std::vector<std::uint64_t> seen;
            if (snapshot && Ok(folder))
            {
                seen.reserve(snapshot->size());
                for (const SDK::Player& player : *snapshot)
                {
                    if (!player.Character.Address || player.Local_Player)
                        continue;
                    if (Globals::Is_Whitelisted(player))
                        continue;
                    if (Globals::Settings::NPC_Check && (player.UserID & (1ULL << 63)))
                        continue;
                    if (SameTeam(player))
                        continue;
                    if (player.Health <= 0.f && player.MaxHealth > 0.f)
                        continue;

                    const std::uint64_t key = player.UserID ? player.UserID : player.Character.Address;
                    seen.push_back(key);
                    auto it = live.find(key);
                    if (it != live.end() && it->second.character == player.Character.Address
                        && Aimed(it->second.inst, player.Character.Address))
                    {
                        if (std::memcmp(&style, &it->second.style, sizeof(style)) != 0)
                        {
                            WriteStyle(it->second.inst, style);
                            it->second.style = style;
                        }
                        continue;
                    }
                    if (it != live.end())
                    {
                        Drop(it->second.inst);
                        live.erase(it);
                    }

                    Rec rec{};
                    rec.character = player.Character.Address;
                    if (!Spawn(&rec.inst, style, player.Character.Address, folder))
                        continue;
                    rec.style = style;
                    live[key] = rec;
                }
            }

            for (auto it = live.begin(); it != live.end();)
            {
                bool keep = false;
                for (std::uint64_t id : seen)
                {
                    if (id == it->first)
                    {
                        keep = true;
                        break;
                    }
                }
                if (!keep)
                {
                    Drop(it->second.inst);
                    it = live.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }
        catch (...)
        {
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(80));
    }

}
}

#pragma optimize("", on)
