#include "JewsploitBridge.h"

#include "app/Graphics.h"
#include "app/Settings.h"
#include "Core/Graphics/Graphics.h"
#include "Globals.hxx"
#include "gui/esp_preview_window.h"
#include "gui/lua_window.h"
#include "features/lua/LuaExecutor.h"
#include "features/lua/vm/LuaVM.h"
#include "features/lua/vm/LuaDrawing.h"
#include "features/visuals/ESPPreview.h"
#include "EspPreview/Arsenal/EspPreview.h"

#include <cstring>

namespace {

void CopyColor4(float* dst, const float* src)
{
    if (!dst || !src)
        return;
    std::memcpy(dst, src, sizeof(float) * 4);
}

} // namespace

namespace JewsploitBridge {

void SyncDeviceFromChronic()
{
    if (!Graphic || !Graphic->Detail)
        return;
    Cheat::Core::g_Device = Graphic->Detail->Device;
    Cheat::Core::g_DeviceContext = Graphic->Detail->DeviceContext;
    Cheat::Core::g_RenderTargetView = Graphic->Detail->GraphicsTargetView;
    Cheat::Core::g_SwapChain = Graphic->Detail->SwapChain;
}

void SyncVisualSettingsFromChronic()
{
    using namespace Globals::Visuals;
    auto& esp = Cheat::g_Settings.esp;

    esp.enabled = Enabled;
    esp.box = Box;
    esp.box_fill = Box_Fill;
    esp.name = Name;
    esp.distance = Distance;
    esp.tool = Tool;
    esp.healthbar = Healthbar;
    esp.health_text = Health;
    esp.skeleton = Skeleton;
    esp.chams = Chams;
    esp.flags = Flags;
    esp.rig_type = Rig_Type;
    esp.circle_esp = CircleESP;
    esp.circle_esp_box = CircleESP_Box;
    esp.tracer = Snapline;
    esp.tracer_curvy = Snapline_Curvy;
    // Chronic: 0 camera/bottom, 1 mouse → preview origins 0 / 2
    esp.tracer_origin = (Snapline_Origin == 1) ? 2 : 0;
    esp.preview = true;

    esp.box_mode = Box_Type;
    esp.name_mode = Name_Type;
    esp.box_thickness = (float)Thickness;
    esp.skeleton_thickness = (float)Thickness;
    // Chronic chams → preview: filled body parts + wire AABB, or animated ShaderChams.
    // Also mirror Native / Engine toggles so the floating preview stays useful.
    const bool preview_chams = Chams || Native_Chams || Engine_Chams;
    esp.chams = preview_chams;
    if (preview_chams)
    {
        // Mode 3 = ShaderChams gradient fill + wire edges (matches Arsenal preview look).
        esp.chams_mode = 3;
        esp.mesh_chams_style = 1;
        if (Chams)
        {
            esp.mesh_chams_dx_mode = Chams_Mode;
            esp.chams_shader = Chams_Mode;
            esp.mesh_chams_occlusion = Chams_Occlusion;
            esp.mesh_chams_occluded_dx_mode = Chams_OccludedMode;
            esp.mesh_chams_outline = Chams_Outline;
            esp.mesh_chams_outline_style = Chams_OutlineStyle;
            esp.mesh_chams_outline_fade = Chams_OutlineFade;
        }
        else if (Native_Chams)
        {
            // Map native shader index into a preview shader family.
            static const int kNativeToPreview[] = { 0, 4, 1, 8, 12, 5, 17, 11, 10 };
            const int ni = (Native_Chams_Shader >= 0 && Native_Chams_Shader < 9)
                ? Native_Chams_Shader : 0;
            esp.chams_shader = kNativeToPreview[ni];
            esp.mesh_chams_dx_mode = esp.chams_shader;
            esp.mesh_chams_outline = Native_Chams_Glow;
        }
        else // Engine_Chams
        {
            // Wireframe styles → wire+fill preview; mesh styles → solid gradient.
            esp.chams_shader = (Engine_Chams_Style <= 2) ? 7 : 4;
            esp.mesh_chams_dx_mode = esp.chams_shader;
            esp.mesh_chams_outline = true;
        }
    }
    else
    {
        esp.chams_mode = 0;
    }

    CopyColor4(esp.box_color, Colors::Box);
    CopyColor4(esp.name_color, Colors::Name);
    CopyColor4(esp.skeleton_color, Colors::Skeleton);
    CopyColor4(esp.distance_color, Colors::Distance);
    CopyColor4(esp.tool_color, Colors::Tool);
    if (Native_Chams && !Chams)
        CopyColor4(esp.chams_fill_color, Colors::Native_Chams);
    else
        CopyColor4(esp.chams_fill_color, Colors::Chams);
    // Rim uses fresnel in the Chronic UI; fall back to outline if needed.
    if (Native_Chams && !Chams)
        CopyColor4(esp.chams_outline_color, Colors::Native_Glow);
    else
        CopyColor4(esp.chams_outline_color, Colors::ChamsFresnel);
    CopyColor4(esp.mesh_chams_outline_color, Colors::ChamsOutline);
    CopyColor4(esp.mesh_chams_occluded_color, Colors::ChamsOccluded);
    CopyColor4(esp.mesh_chams_occluded_outline_color, Colors::ChamsOccludedFresnel);
    CopyColor4(esp.box_fill_color, Colors::BoxFill_Top);
    CopyColor4(esp.tracer_color, Colors::Snapline);
    CopyColor4(esp.circle_color, Colors::CircleESP);
    CopyColor4(esp.rig_type_color, Colors::Rig_Type);

    if (Chams && Chams_Fill)
    {
        float t = Chams_Fill_Transparency;
        if (t < 0.f) t = 0.f;
        if (t > 0.95f) t = 0.95f;
        esp.chams_fill_color[3] = 1.f - t;
    }
    else if (preview_chams)
    {
        // Always show a readable fill in the Arsenal preview (wire + gradient).
        float a = Native_Chams ? (0.35f + Native_Chams_Shine * 0.55f) : 0.55f;
        if (a < 0.25f) a = 0.25f;
        if (a > 0.95f) a = 0.95f;
        esp.chams_fill_color[3] = a;
    }
    else
    {
        esp.chams_fill_color[3] = 0.15f;
    }
    {
        float t = Box_Fill_Transparency;
        if (t < 0.f) t = 0.f;
        if (t > 0.95f) t = 0.95f;
        esp.box_fill_color[3] = 1.f - t;
    }
}

void Initialize()
{
    SyncDeviceFromChronic();
}

void Shutdown()
{
    if (Cheat::g_Settings.lua.executor)
        Cheat::Features::LuaExecutor::Shutdown();
    Cheat::Visuals::ESPPreview::Shutdown();
    ArsenalEspPreview::Shutdown();
}

static bool s_lua_was_enabled = false;

void OnFrame(float dt)
{
    SyncDeviceFromChronic();
    SyncVisualSettingsFromChronic();

    // Lua executor removed from UI — keep it shut down.
    Cheat::g_Settings.lua.executor = false;
    const bool lua_on = false;
    if (s_lua_was_enabled)
        Cheat::Features::LuaExecutor::Shutdown();
    s_lua_was_enabled = lua_on;
    (void)lua_on;

    (void)dt;
}

void OnMenuRender(bool menu_open, ImVec2 menu_pos, ImVec2 menu_size)
{
    SyncDeviceFromChronic();
    SyncVisualSettingsFromChronic();

    static bool preview_open = false;
    static bool was_open = false;
    static bool was_enabled = false;

    // Clarity shell embeds ArsenalEspPreview; skip the floating Neverlose dock.
    if (!menu_open || !Globals::Visuals::Esp_Preview_Enabled || Globals::Visuals::Esp_Preview_Embedded)
    {
        was_open = false;
        was_enabled = Globals::Visuals::Esp_Preview_Enabled;
        preview_open = false;
        return;
    }

    Globals::Visuals::Esp_Preview_Opt_Out = true;

    if (!was_open || !was_enabled)
    {
        preview_open = true;
        gui::reset_esp_preview_dock();
        was_open = true;
        was_enabled = true;
    }

    preview_open = true;
    gui::render_esp_preview_window(&preview_open, menu_pos, menu_size);
}

} // namespace JewsploitBridge
