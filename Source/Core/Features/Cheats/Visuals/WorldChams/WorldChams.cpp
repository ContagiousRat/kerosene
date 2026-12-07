#include "WorldChams.h"
#include "WorldRender.h"

#include "Driver/Driver.h"
#include "Globals.hxx"
#include "Engine/Offsets/Offsets.h"

#include <Windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#pragma optimize("", off)

void* world_render::host_get_process_handle()
{
    return Driver ? static_cast<void*>(Driver->Get_Handle()) : nullptr;
}

uint64_t world_render::host_get_module_base()
{
    return Driver ? Driver->Get_Module() : 0ull;
}

namespace WorldChams
{
namespace
{

std::atomic<bool> g_stop{ false };
std::atomic<bool> g_started{ false };
std::atomic<bool> g_stopped{ false };

int ClampInt(int value, int lo, int hi)
{
    if (value < lo)
        return lo;
    if (value > hi)
        return hi;
    return value;
}

float Clamp01(float value)
{
    if (!std::isfinite(value) || value < 0.f)
        return 0.f;
    if (value > 1.f)
        return 1.f;
    return value;
}

void CopyColor(const float in[4], float out[4])
{
    for (int i = 0; i < 4; ++i)
    {
        float channel = in[i];
        if (!std::isfinite(channel))
            channel = 1.f;
        if (channel < 0.f)
            channel = 0.f;
        if (channel > 1.f)
            channel = 1.f;
        out[i] = channel;
    }
}

int MapPalette(int theme)
{
    switch (theme)
    {
    case 1: return 5; // Cold -> cyan
    case 2: return 2; // Warm -> orange
    case 3: return 4; // Neon -> pink
    case 4: return 6; // Noir -> white
    default: return 3;
    }
}

void ApplyMapChams(world_render::Settings& wr)
{
    float picked[4]{};
    CopyColor(Globals::Visuals::Colors::Map_Chams, picked);
    const float strength = Clamp01(Globals::Visuals::Map_Chams_Color_Strength);
    const float shine = Clamp01(Globals::Visuals::Map_Chams_Shine);
    const float reflect = Clamp01(Globals::Visuals::Map_Reflection_Strength);
    float fresnel = Globals::Visuals::Map_RTX_Fresnel;
    if (!std::isfinite(fresnel) || fresnel < 0.f)
        fresnel = 0.f;
    const float sharp = Clamp01(Globals::Visuals::Map_RTX_Sharpness);
    float boost = 0.75f + sharp * 0.2f;
    if (fresnel > 0.f)
        boost += (fresnel / 4.f) * 0.2f;
    if (Globals::Visuals::Map_Reflect_Sky)
        boost += 0.06f;
    if (Globals::Visuals::Map_Reflect_Objects)
        boost += 0.06f;
    for (int i = 0; i < 3; ++i)
        wr.color[i] = (picked[i] * strength + (1.f - strength) * 0.85f) * boost;
    wr.color[3] = 0.35f + shine * 0.65f;
    wr.palette_idx = MapPalette(ClampInt(Globals::Visuals::Map_Chams_Theme, 0, 4));
    if (reflect >= 0.45f)
        wr.style = 1; // Ghost
    else if (shine >= 0.55f)
        wr.style = 3; // Colored frame
    else
        wr.style = 4; // Solid colored
}

void PushAddress(std::vector<uint64_t>& parts, std::uintptr_t address)
{
    if (address > 0x10000ull)
        parts.push_back(address);
}

bool LivePartPos(std::uintptr_t part_addr, float out[3])
{
    if (part_addr <= 0x10000ull || !Driver || !Driver->Get_Handle())
        return false;
    const std::uintptr_t prim = Driver->Read<std::uintptr_t>(part_addr + Offsets::BasePart::Primitive);
    if (prim <= 0x10000ull)
        return false;
    const SDK::Vector3 pos = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
    if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z))
        return false;
    if (pos.x == 0.f && pos.y == 0.f && pos.z == 0.f)
        return false;
    out[0] = pos.x;
    out[1] = pos.y;
    out[2] = pos.z;
    return true;
}

void PushAnchor(std::vector<float>& anchors, std::uintptr_t part_addr)
{
    float p[3]{};
    if (!LivePartPos(part_addr, p))
        return;
    anchors.push_back(p[0]);
    anchors.push_back(p[1]);
    anchors.push_back(p[2]);
}

void PushPlayerParts()
{
    std::vector<uint64_t> parts;
    std::vector<float> anchors;
    const auto players = Globals::Player_Cache.get();
    if (players && !players->empty())
    {
        parts.reserve(players->size() * 24u);
        anchors.reserve(players->size() * 48u);
        for (const SDK::Player& player : *players)
        {
            PushAddress(parts, player.Character.Address);
            PushAddress(parts, player.Humanoid.Address);

            for (const SDK::CachedPrimitive& slot : player.Cached_Prims)
            {
                if (slot.Address <= 0x10000ull)
                    continue;
                parts.push_back(slot.Address);
                const bool finite = std::isfinite(slot.Position.x)
                    && std::isfinite(slot.Position.y)
                    && std::isfinite(slot.Position.z);
                const bool nonzero = slot.Position.x != 0.f || slot.Position.y != 0.f || slot.Position.z != 0.f;
                const bool sized = slot.Size.x != 0.f || slot.Size.y != 0.f || slot.Size.z != 0.f;
                if (finite && (nonzero || sized))
                {
                    anchors.push_back(slot.Position.x);
                    anchors.push_back(slot.Position.y);
                    anchors.push_back(slot.Position.z);
                }
            }

            PushAddress(parts, player.Head.Address);
            PushAddress(parts, player.HumanoidRootPart.Address);
            PushAddress(parts, player.Torso.Address);
            PushAddress(parts, player.UpperTorso.Address);
            PushAddress(parts, player.LowerTorso.Address);
            PushAddress(parts, player.LeftArm.Address);
            PushAddress(parts, player.RightArm.Address);
            PushAddress(parts, player.LeftLeg.Address);
            PushAddress(parts, player.RightLeg.Address);
            PushAddress(parts, player.LeftHand.Address);
            PushAddress(parts, player.RightHand.Address);
            PushAddress(parts, player.LeftLowerArm.Address);
            PushAddress(parts, player.RightLowerArm.Address);
            PushAddress(parts, player.LeftUpperArm.Address);
            PushAddress(parts, player.RightUpperArm.Address);
            PushAddress(parts, player.LeftFoot.Address);
            PushAddress(parts, player.RightFoot.Address);
            PushAddress(parts, player.LeftUpperLeg.Address);
            PushAddress(parts, player.RightUpperLeg.Address);
            PushAddress(parts, player.LeftLowerLeg.Address);
            PushAddress(parts, player.RightLowerLeg.Address);
            for (const SDK::Instance& bone : player.Bones)
                PushAddress(parts, bone.Address);

            // Live anchors — Cached_Prims alone often left SpatialClassify empty.
            PushAnchor(anchors, player.HumanoidRootPart.Address);
            PushAnchor(anchors, player.Head.Address);
            PushAnchor(anchors, player.UpperTorso.Address);
            PushAnchor(anchors, player.Torso.Address);
        }
    }
    else
    {
        // Cache not ready yet — still feed local character so ScanOnce can run.
        PushAddress(parts, Globals::LocalPlayer.Character.Address);
        PushAddress(parts, Globals::LocalPlayer.Humanoid.Address);
        PushAddress(parts, Globals::LocalPlayer.Head.Address);
        PushAddress(parts, Globals::LocalPlayer.HumanoidRootPart.Address);
        PushAddress(parts, Globals::LocalPlayer.Torso.Address);
        PushAddress(parts, Globals::LocalPlayer.UpperTorso.Address);
        PushAnchor(anchors, Globals::LocalPlayer.HumanoidRootPart.Address);
        PushAnchor(anchors, Globals::LocalPlayer.Head.Address);
        PushAnchor(anchors, Globals::LocalPlayer.UpperTorso.Address);
        PushAnchor(anchors, Globals::LocalPlayer.Torso.Address);
    }
    world_render::set_player_parts(parts, anchors);
}

bool Attached()
{
    if (!Driver)
        return false;
    const HANDLE handle = Driver->Get_Handle();
    return handle && handle != INVALID_HANDLE_VALUE && Globals::Datamodel.Address != 0;
}

}

void RunService()
{
    g_started.store(true);
    if (g_stop.load())
    {
        g_stopped.store(true);
        return;
    }

    world_render::start();

    std::uintptr_t last_dm = 0;

    while (!g_stop.load())
    {
        try
        {
            world_render::Settings& wr = world_render::g_settings;
            const bool attached = Attached();
            // Map Chams is the same FCE restyle path with map-tuned colors —
            // prefer World Chams settings when both are on.
            const bool world = attached && Globals::Visuals::World_Chams;
            const bool map = attached && Globals::Visuals::Map_Chams && !world;
            wr.enabled = world || map;

            // Place / datamodel swap — drop patched entities so we don't write
            // stale FCE pointers into a new instance (common crash).
            const std::uintptr_t dm = Globals::Datamodel.Address;
            if (last_dm != 0 && dm != 0 && dm != last_dm)
            {
                wr.enabled = false;
                world_render::restore();
                Sleep(200);
                wr.enabled = world || map;
            }
            if (dm != 0)
                last_dm = dm;

            if (world)
            {
                wr.style = ClampInt(Globals::Visuals::World_Chams_Style, 0, 7);
                wr.palette_idx = ClampInt(Globals::Visuals::World_Chams_Palette, 0, 6);
                CopyColor(Globals::Visuals::Colors::World_Chams, wr.color);
            }
            else if (map)
            {
                ApplyMapChams(wr);
            }

            if (wr.enabled)
                PushPlayerParts();
            else
                world_render::set_player_parts({}, {});
        }
        catch (...)
        {
            world_render::g_settings.enabled = false;
        }

        Sleep(world_render::g_settings.enabled ? 1 : 16);
    }

    world_render::g_settings.enabled = false;
    world_render::stop();
    g_stopped.store(true);
}

void Shutdown()
{
    g_stop.store(true);
    if (!g_started.load())
        return;
    for (int i = 0; i < 40 && !g_stopped.load(); ++i)
        Sleep(5);
}

}

#pragma optimize("", on)
