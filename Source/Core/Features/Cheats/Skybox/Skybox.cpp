// Skybox changer — maple lightinghelpers.h write path 1:1.
// Direct SSO/heap std::string writes to Sky faces (no CallGate / SetParent).
// Dirty: RenderView LightingValid + SkyValid via VisualEngine.
#include "Skybox.h"

#include <Windows.h>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Core/WebAuth/skStr.h"
#include "../../../../Driver/Driver.h"

#pragma optimize("", off)

namespace Skybox
{
namespace
{
struct SkyboxPreset
{
    const char* name;
    const char* bk;
    const char* dn;
    const char* ft;
    const char* lf;
    const char* rt;
    const char* up;
    int stars;
    float brightness;
    bool ambient;
    float ar, ag, ab;
    bool outdoor;
    float orr, og, ob;
    float clock_hours;
};

// Maple _world_apply_skybox_preset (Axis … Pink).
static const SkyboxPreset k_presets[] = {
    { "Axis",
      "rbxassetid://130664341191149", "rbxassetid://130664341191149", "rbxassetid://130664341191149",
      "rbxassetid://130664341191149", "rbxassetid://130664341191149", "rbxassetid://130664341191149",
      -1, -1.f, false, 0, 0, 0, false, 0, 0, 0, -1.f },
    { "Galaxy",
      "rbxassetid://15536110634", "rbxassetid://15536112543", "rbxassetid://15536116141",
      "rbxassetid://15536114370", "rbxassetid://15536118762", "rbxassetid://15536117282",
      10000, -1.f, false, 0, 0, 0, false, 0, 0, 0, -1.f },
    { "Heaven",
      "rbxassetid://7951826533", "rbxassetid://7951706908", "rbxassetid://7951694757",
      "rbxassetid://7951697216", "rbxassetid://7951700251", "rbxassetid://7951703855",
      -1, 1.5f, false, 0, 0, 0, false, 0, 0, 0, -1.f },
    { "Hell",
      "rbxassetid://128415603056471", "rbxassetid://128415603056471", "rbxassetid://128415603056471",
      "rbxassetid://128415603056471", "rbxassetid://128415603056471", "rbxassetid://128415603056471",
      -1, 0.6f, true, 0.4f, 0.1f, 0.05f, false, 0, 0, 0, -1.f },
    { "Matrix",
      "rbxassetid://16495688536", "rbxassetid://16495688536", "rbxassetid://16495688536",
      "rbxassetid://16495688536", "rbxassetid://16495688536", "rbxassetid://16495688536",
      -1, -1.f, true, 0.f, 0.15f, 0.f, true, 0.f, 0.2f, 0.f, -1.f },
    { "Storm",
      "rbxassetid://18703245834", "rbxassetid://18703243349", "rbxassetid://18703240532",
      "rbxassetid://18703237556", "rbxassetid://18703235430", "rbxassetid://18703232671",
      -1, 0.4f, false, 0, 0, 0, false, 0, 0, 0, -1.f },
    { "Sunset",
      "rbxassetid://653719502", "rbxassetid://653718790", "rbxassetid://653719067",
      "rbxassetid://653719190", "rbxassetid://653718931", "rbxassetid://653719321",
      -1, -1.f, false, 0, 0, 0, false, 0, 0, 0, -1.f },
    { "Night City",
      "rbxassetid://15502511288", "rbxassetid://15502508460", "rbxassetid://15502510289",
      "rbxassetid://15502507918", "rbxassetid://15502509398", "rbxassetid://15502511911",
      0, -1.f, false, 0, 0, 0, false, 0, 0, 0, -1.f },
    { "Aurora",
      "rbxassetid://159454286", "rbxassetid://159454299", "rbxassetid://159454296",
      "rbxassetid://159454293", "rbxassetid://159454290", "rbxassetid://159454283",
      8000, -1.f, false, 0, 0, 0, false, 0, 0, 0, 22.f },
    { "Pink",
      "rbxassetid://12216109205", "rbxassetid://12216109875", "rbxassetid://12216109489",
      "rbxassetid://12216110170", "rbxassetid://12216110471", "rbxassetid://12216108877",
      -1, -1.f, false, 0, 0, 0, false, 0, 0, 0, -1.f },
};

constexpr int k_preset_count = (int)(sizeof(k_presets) / sizeof(k_presets[0]));

bool addr_ok(std::uint64_t p)
{
    return p >= 0x10000 && p <= 0x00007FFFFFFFFFFFULL;
}

bool is_sky(std::uint64_t inst)
{
    if (!addr_ok(inst))
        return false;
    return SDK::Instance(inst).Class() == XS("Sky").c_str();
}

std::uint64_t resolve_lighting()
{
    if (Globals::Datamodel.Address)
    {
        const auto light = SDK::Instance(Globals::Datamodel.Address)
            .Find_First_Child_Of_Class(XS("Lighting").c_str());
        if (addr_ok(light.Address))
        {
            Globals::Lighting = SDK::Lighting(light.Address);
            return light.Address;
        }
    }
    return Globals::Lighting.Address;
}

// Force lighting/sky dirty flags when offsets are known. Writing rv+0 (theo leaves
// LightingValid/SkyValid at 0) corrupts RenderView and crashes the client.
void force_lighting_dirty()
{
    if (!Driver)
        return;

    const std::uint64_t lighting_off = Offsets::RenderView::LightingValid;
    const std::uint64_t sky_off = Offsets::RenderView::SkyValid;
    if (lighting_off == 0 && sky_off == 0)
        return;

    std::uint64_t rv = 0;
    if (Globals::VisualEngine.Address)
    {
        rv = Driver->Read<std::uint64_t>(
            Globals::VisualEngine.Address + Offsets::VisualEngine::RenderView);
    }
    if (!addr_ok(rv) && Globals::Datamodel.Address)
        rv = Globals::Renderview.GetRenderview();

    if (!addr_ok(rv))
        return;

    if (lighting_off != 0)
        Driver->Write<bool>(rv + lighting_off, false);
    if (sky_off != 0)
        Driver->Write<bool>(rv + sky_off, false);
}

std::int64_t hours_to_clock_us(float hours)
{
    if (hours < 0.f)
        hours = 0.f;
    if (hours > 24.f)
        hours = 24.f;
    const auto seconds = static_cast<std::int64_t>(hours * 3600.0f + 0.5f);
    return seconds * 1000000LL;
}

// Maple lightinghelpers _world_write_sky_string — exact SSO / heap layout.
bool write_sky_string(std::uint64_t sky, std::uint64_t offset, const char* value)
{
    if (!Driver || !addr_ok(sky) || !value || !value[0])
        return false;

    const std::size_t len = std::strlen(value);
    if (len == 0 || len > 200)
        return false;

    const std::uint64_t string_obj = sky + offset;
    const auto length = static_cast<std::int32_t>(len);
    auto capacity = Driver->Read<std::int32_t>(string_obj + 0x18);

    if (length < 16)
    {
        char inline_buffer[16]{};
        std::memcpy(inline_buffer, value, len);
        if (Driver->WriteRaw(string_obj, inline_buffer, sizeof(inline_buffer)) == 0)
            return false;
        Driver->Write<std::int32_t>(string_obj + 0x10, length);
        Driver->Write<std::int32_t>(string_obj + 0x18, 15);
        return true;
    }

    // Only rewrite into an existing heap buffer — never Alloc into Roblox's
    // string (game free of our pages crashes). Skip if capacity is too small.
    std::uint64_t data_addr = 0;
    if (capacity >= 16)
        data_addr = Driver->Read<std::uint64_t>(string_obj);

    if (!addr_ok(data_addr) || capacity < length)
        return false;

    char buffer[256]{};
    std::memcpy(buffer, value, len);
    if (Driver->WriteRaw(data_addr, buffer, static_cast<std::size_t>(length) + 1) == 0)
        return false;
    Driver->Write<std::int32_t>(string_obj + 0x10, length);
    return true;
}

void apply_skybox_faces(std::uint64_t sky, const SkyboxPreset& p)
{
    write_sky_string(sky, Offsets::Sky::SkyboxBk, p.bk);
    write_sky_string(sky, Offsets::Sky::SkyboxDn, p.dn);
    write_sky_string(sky, Offsets::Sky::SkyboxFt, p.ft);
    write_sky_string(sky, Offsets::Sky::SkyboxLf, p.lf);
    write_sky_string(sky, Offsets::Sky::SkyboxRt, p.rt);
    write_sky_string(sky, Offsets::Sky::SkyboxUp, p.up);
}

void apply_side_effects(std::uint64_t lighting, std::uint64_t sky, const SkyboxPreset& p)
{
    if (!Driver)
        return;

    if (p.stars >= 0 && addr_ok(sky))
        Driver->Write<std::int32_t>(sky + Offsets::Sky::StarCount, p.stars);

    if (p.brightness >= 0.f && addr_ok(lighting))
        Driver->Write<float>(lighting + Offsets::Lighting::Brightness, p.brightness);

    if (p.ambient && addr_ok(lighting))
    {
        const SDK::Vector3 color{ p.ar, p.ag, p.ab };
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::Ambient, color);
    }

    if (p.outdoor && addr_ok(lighting))
    {
        const SDK::Vector3 color{ p.orr, p.og, p.ob };
        Driver->Write<SDK::Vector3>(lighting + Offsets::Lighting::OutdoorAmbient, color);
    }

    if (p.clock_hours >= 0.f && addr_ok(lighting))
    {
        Driver->Write<std::int64_t>(
            lighting + Offsets::Lighting::ClockTime,
            hours_to_clock_us(p.clock_hours));
    }
}

bool skybox_do_work(int preset)
{
    if (preset < 0 || preset >= k_preset_count)
        preset = 0;

    if (!Driver)
        return false;

    const std::uint64_t lighting = resolve_lighting();
    if (!addr_ok(lighting))
        return false;

    // Maple: find existing Sky child — no CallGate unparent/create for face writes.
    std::uint64_t sky = Driver->Read<std::uint64_t>(lighting + Offsets::Lighting::Sky);
    if (!is_sky(sky))
        sky = SDK::Instance(lighting).Find_First_Child_Of_Class(XS("Sky").c_str()).Address;
    if (!is_sky(sky))
        return false;

    const SkyboxPreset& p = k_presets[preset];
    apply_skybox_faces(sky, p);
    apply_side_effects(lighting, sky, p);
    force_lighting_dirty();
    return true;
}
}

int PresetCount()
{
    return k_preset_count;
}

const char* const* PresetNames()
{
    static const char* names[k_preset_count] = {};
    static bool built = false;
    if (!built)
    {
        for (int i = 0; i < k_preset_count; ++i)
            names[i] = k_presets[i].name;
        built = true;
    }
    return names;
}

void RunService()
{
    timeBeginPeriod(1);

    bool was_enabled = false;
    int last_preset = -1;
    auto fail_until = std::chrono::steady_clock::time_point{};
    auto next_reapply = std::chrono::steady_clock::time_point{};

    while (true)
    {

        if (!Globals::Settings::Skybox_Enabled)
        {
            was_enabled = false;
            last_preset = -1;
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            continue;
        }

        int preset = Globals::Settings::Skybox_Preset;
        if (preset < 0 || preset >= k_preset_count)
            preset = 0;
        Globals::Settings::Skybox_Preset = preset;

        const auto now = std::chrono::steady_clock::now();
        const bool due = !was_enabled || preset != last_preset || now >= next_reapply;
        if (!due)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }

        if (now < fail_until)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }

        if (!Driver || !Driver->Get_Handle())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            continue;
        }

        bool ok = false;
        try
        {
            ok = skybox_do_work(preset);
        }
        catch (...)
        {
            ok = false;
        }

        if (ok)
        {
            was_enabled = true;
            last_preset = preset;
            next_reapply = now + std::chrono::seconds(2);
        }
        else
        {
            was_enabled = false;
            last_preset = -1;
            fail_until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }

    timeEndPeriod(1);
}
}

#pragma optimize("", on)
