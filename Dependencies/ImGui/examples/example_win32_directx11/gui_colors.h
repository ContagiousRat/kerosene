#pragma once
#include <imgui.h>

#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "imgui_internal.h"

#include <d3d11.h>


namespace ui {
    inline float UI_ALPHA = 1.0f;
    inline float dpi_scale = 1.f;
    inline ID3D11Device* g_pd3dDevice = nullptr;
    inline ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
    inline IDXGISwapChain* g_pSwapChain = nullptr;
    inline UINT            g_ResizeWidth = 0, g_ResizeHeight = 0;
    inline ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;

    // 0 Module, 1 Memory, 2 Glacier, 3 Carbon, 4 Ember, 5 Ink, 6 Sage, 7 Graphite, 8 Custom
    inline int current_theme = 0; // Module
    inline constexpr int k_theme_count = 9;

    namespace colors {
        // Defaults match Module (silver on black)
        inline ImVec4 background = ImColor(10, 10, 12, int(255 * UI_ALPHA));
        inline ImVec4 background_dark = ImColor(7, 7, 9, int(255 * UI_ALPHA));
        inline ImVec4 background_light = ImColor(14, 14, 17, int(255 * UI_ALPHA));
        inline ImVec4 outline = ImColor(34, 34, 34, int(255 * UI_ALPHA));
        inline ImVec4 main = ImColor(210, 214, 220, int(255 * UI_ALPHA));
        inline ImVec4 text = ImColor(235, 235, 240, int(255 * UI_ALPHA));
        inline ImVec4 text_disabled = ImColor(130, 130, 136, int(255 * UI_ALPHA));

        inline ImVec4 bg_deep = ImColor(10, 10, 12, int(255 * UI_ALPHA));
        inline ImVec4 bg_card = ImColor(10, 10, 12, int(255 * UI_ALPHA));
        inline ImVec4 bg_panel = ImColor(18, 18, 20, int(255 * UI_ALPHA));
        inline ImVec4 bg_header = ImColor(16, 16, 20, int(255 * UI_ALPHA));
        inline ImVec4 bg_tab_top = ImColor(22, 22, 24, int(255 * UI_ALPHA));
        inline ImVec4 bg_tab_bot = ImColor(10, 10, 12, int(255 * UI_ALPHA));
        inline ImVec4 bg_hover = ImColor(28, 28, 34, int(255 * UI_ALPHA));
        inline ImVec4 bg_active = ImColor(34, 34, 42, int(255 * UI_ALPHA));
        inline ImVec4 bg_band = ImColor(20, 20, 22, int(255 * UI_ALPHA));
        inline ImVec4 bg_band_hi0 = ImColor(24, 24, 26, int(255 * UI_ALPHA));
        inline ImVec4 bg_band_hi1 = ImColor(30, 30, 34, int(255 * UI_ALPHA));
        inline ImVec4 card_outline_dark = ImColor(5, 5, 5, int(255 * UI_ALPHA));
        inline ImVec4 card_outline = ImColor(38, 38, 40, int(255 * UI_ALPHA));
        inline ImVec4 sep = ImColor(0, 0, 0, int(255 * UI_ALPHA));
        inline ImVec4 text_muted = ImColor(130, 130, 136, int(255 * UI_ALPHA));
        inline ImVec4 text_off = ImColor(120, 120, 126, int(255 * UI_ALPHA));

        namespace child {
            inline ImVec4 top_background = ImColor(20, 20, 22, int(255 * UI_ALPHA));
            inline ImVec4 outline = ImColor(34, 34, 36, int(255 * UI_ALPHA));
        }

        namespace checkbox {
            inline ImVec4 circle_inactive = ImColor(16, 16, 16, int(255 * UI_ALPHA));
            inline ImVec4 background = ImColor(24, 24, 24, int(255 * UI_ALPHA));
            inline ImVec4 outline_background = ImColor(255, 255, 255, int(16 * UI_ALPHA));
            inline float   rounding = 0.0f;
        }

        namespace slider {
            inline ImVec4 background = ImColor(24, 24, 24, int(255 * UI_ALPHA));
            inline ImVec4 outline_background = ImColor(255, 255, 255, int(16 * UI_ALPHA));
            inline ImVec4 grabber = ImColor(210, 214, 220, int(255 * UI_ALPHA));
        }

        namespace combo {
            inline ImVec4 background = ImColor(24, 24, 24, int(255 * UI_ALPHA));
            inline ImVec4 outline_background = ImColor(255, 255, 255, int(16 * UI_ALPHA));
        }

        namespace keybind {
            inline ImVec4 background = ImColor(24, 24, 24, int(255 * UI_ALPHA));
            inline ImVec4 outline_background = ImColor(255, 255, 255, int(16 * UI_ALPHA));
        }

        namespace button {
            inline ImVec4 background = ImColor(24, 24, 24, int(255 * UI_ALPHA));
            inline ImVec4 background_light = ImColor(34, 34, 38, int(255 * UI_ALPHA));
            inline ImVec4 outline_background = ImColor(255, 255, 255, int(16 * UI_ALPHA));
        }

        namespace input {
            inline ImVec4 background = ImColor(24, 24, 24, int(255 * UI_ALPHA));
            inline ImVec4 background_light = ImColor(34, 34, 38, int(255 * UI_ALPHA));
            inline ImVec4 outline_background = ImColor(255, 255, 255, int(16 * UI_ALPHA));
        }

        namespace picker {
            inline ImVec4 background = ImColor(24, 24, 24, int(255 * UI_ALPHA));
            inline ImVec4 outline_background = ImColor(255, 255, 255, int(16 * UI_ALPHA));
        }
    };

    inline ImVec4 ThemeRGBA(int r, int g, int b, int a = 255)
    {
        return ImColor(r, g, b, int(a * UI_ALPHA));
    }

    inline int ThemeClamp(int v)
    {
        return v < 0 ? 0 : (v > 255 ? 255 : v);
    }

    inline void SyncImGuiStyleColors();

    inline void ApplyThemeSurfaces(int panel_r, int panel_g, int panel_b,
        int dark_r, int dark_g, int dark_b,
        int light_r, int light_g, int light_b,
        int child_r, int child_g, int child_b,
        int accent_r, int accent_g, int accent_b,
        int text_r = 224, int text_g = 224, int text_b = 229,
        int disabled_r = 160, int disabled_g = 160, int disabled_b = 168)
    {
        using namespace colors;

        background = ThemeRGBA(panel_r, panel_g, panel_b);
        background_dark = ThemeRGBA(dark_r, dark_g, dark_b);
        background_light = ThemeRGBA(light_r, light_g, light_b, 200);
        outline = ThemeRGBA(255, 255, 255, 10);
        main = ThemeRGBA(accent_r, accent_g, accent_b);
        text = ThemeRGBA(text_r, text_g, text_b);
        text_disabled = ThemeRGBA(disabled_r, disabled_g, disabled_b);

        bg_deep = ThemeRGBA(dark_r, dark_g, dark_b);
        bg_card = ThemeRGBA(panel_r, panel_g, panel_b);
        bg_panel = ThemeRGBA(child_r, child_g, child_b);
        bg_header = ThemeRGBA(child_r, child_g, child_b);
        bg_tab_top = ThemeRGBA(light_r, light_g, light_b);
        bg_tab_bot = ThemeRGBA(dark_r, dark_g, dark_b);
        bg_hover = ThemeRGBA(ThemeClamp(light_r + 6), ThemeClamp(light_g + 6), ThemeClamp(light_b + 8));
        bg_active = ThemeRGBA(ThemeClamp(light_r + 12), ThemeClamp(light_g + 12), ThemeClamp(light_b + 14));
        bg_band = ThemeRGBA(ThemeClamp(panel_r + 4), ThemeClamp(panel_g + 4), ThemeClamp(panel_b + 6));
        bg_band_hi0 = ThemeRGBA(ThemeClamp(light_r + 2), ThemeClamp(light_g + 2), ThemeClamp(light_b + 2));
        bg_band_hi1 = ThemeRGBA(ThemeClamp(light_r + 8), ThemeClamp(light_g + 8), ThemeClamp(light_b + 10));
        card_outline_dark = ThemeRGBA(ThemeClamp(dark_r - 6), ThemeClamp(dark_g - 6), ThemeClamp(dark_b - 6));
        card_outline = ThemeRGBA(ThemeClamp(light_r + 10), ThemeClamp(light_g + 10), ThemeClamp(light_b + 12));
        sep = ThemeRGBA(0, 0, 0);
        text_muted = ThemeRGBA(disabled_r, disabled_g, disabled_b);
        text_off = ThemeRGBA(ThemeClamp(disabled_r - 10), ThemeClamp(disabled_g - 10), ThemeClamp(disabled_b - 10));

        child::top_background = ThemeRGBA(child_r, child_g, child_b, 200);
        child::outline = ThemeRGBA(255, 255, 255, 10);

        checkbox::circle_inactive = ThemeRGBA(dark_r, dark_g, dark_b);
        checkbox::background = ThemeRGBA(child_r, child_g, child_b);
        checkbox::outline_background = ThemeRGBA(255, 255, 255, 10);

        slider::background = ThemeRGBA(child_r, child_g, child_b);
        slider::outline_background = ThemeRGBA(255, 255, 255, 10);
        slider::grabber = ThemeRGBA(accent_r, accent_g, accent_b);

        combo::background = ThemeRGBA(child_r, child_g, child_b);
        combo::outline_background = ThemeRGBA(255, 255, 255, 10);

        keybind::background = ThemeRGBA(child_r, child_g, child_b);
        keybind::outline_background = ThemeRGBA(255, 255, 255, 10);

        button::background = ThemeRGBA(ThemeClamp(dark_r + 4), ThemeClamp(dark_g + 4), ThemeClamp(dark_b + 6));
        button::background_light = ThemeRGBA(ThemeClamp(light_r + 6), ThemeClamp(light_g + 6), ThemeClamp(light_b + 8));
        button::outline_background = ThemeRGBA(255, 255, 255, 10);

        input::background = ThemeRGBA(child_r, child_g, child_b);
        input::background_light = ThemeRGBA(ThemeClamp(light_r + 8), ThemeClamp(light_g + 8), ThemeClamp(light_b + 10));
        input::outline_background = ThemeRGBA(255, 255, 255, 10);

        picker::background = ThemeRGBA(child_r, child_g, child_b);
        picker::outline_background = ThemeRGBA(255, 255, 255, 10);

        SyncImGuiStyleColors();
    }

    // Keep stock ImGui widgets (tabs / tree selection / grips) on the active accent.
    // Do NOT touch WindowBg/ChildBg — main menu chrome relies on those staying clear.
    inline void SyncImGuiStyleColors()
    {
        if (!GImGui)
            return;

        ImGuiStyle& S = ImGui::GetStyle();
        ImVec4 accent = colors::main;
        accent.w = 1.0f;
        const ImVec4 accent_soft(accent.x, accent.y, accent.z, 0.35f);
        const ImVec4 accent_mid(accent.x, accent.y, accent.z, 0.45f);
        const ImVec4 accent_hi(accent.x, accent.y, accent.z, 0.60f);
        const ImVec4 frame = ImVec4(colors::button::background.x, colors::button::background.y, colors::button::background.z, 1.0f);
        const ImVec4 frame_hover = ImVec4(colors::bg_hover.x, colors::bg_hover.y, colors::bg_hover.z, 1.0f);
        const ImVec4 frame_active = ImVec4(colors::bg_active.x, colors::bg_active.y, colors::bg_active.z, 1.0f);

        S.Colors[ImGuiCol_Text] = ImVec4(colors::text.x, colors::text.y, colors::text.z, 1.0f);
        S.Colors[ImGuiCol_TextDisabled] = ImVec4(colors::text_disabled.x, colors::text_disabled.y, colors::text_disabled.z, 1.0f);
        S.Colors[ImGuiCol_PopupBg] = ImVec4(colors::bg_panel.x, colors::bg_panel.y, colors::bg_panel.z, 1.0f);
        S.Colors[ImGuiCol_Border] = ImVec4(colors::card_outline.x, colors::card_outline.y, colors::card_outline.z, 1.0f);
        S.Colors[ImGuiCol_FrameBg] = frame;
        S.Colors[ImGuiCol_FrameBgHovered] = frame_hover;
        S.Colors[ImGuiCol_FrameBgActive] = frame_active;
        S.Colors[ImGuiCol_TitleBg] = ImVec4(colors::bg_header.x, colors::bg_header.y, colors::bg_header.z, 1.0f);
        S.Colors[ImGuiCol_TitleBgActive] = ImVec4(colors::bg_header.x, colors::bg_header.y, colors::bg_header.z, 1.0f);
        S.Colors[ImGuiCol_TitleBgCollapsed] = ImVec4(colors::bg_deep.x, colors::bg_deep.y, colors::bg_deep.z, 1.0f);
        S.Colors[ImGuiCol_MenuBarBg] = ImVec4(colors::bg_header.x, colors::bg_header.y, colors::bg_header.z, 1.0f);
        S.Colors[ImGuiCol_ScrollbarGrab] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
        S.Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(accent.x, accent.y, accent.z, 0.60f);
        S.Colors[ImGuiCol_ScrollbarGrabActive] = accent;
        S.Colors[ImGuiCol_CheckMark] = accent;
        S.Colors[ImGuiCol_SliderGrab] = accent;
        S.Colors[ImGuiCol_SliderGrabActive] = accent_hi;
        S.Colors[ImGuiCol_Button] = frame;
        S.Colors[ImGuiCol_ButtonHovered] = frame_hover;
        S.Colors[ImGuiCol_ButtonActive] = accent_soft;
        S.Colors[ImGuiCol_Header] = ImVec4(accent.x, accent.y, accent.z, 0.22f);
        S.Colors[ImGuiCol_HeaderHovered] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
        S.Colors[ImGuiCol_HeaderActive] = ImVec4(accent.x, accent.y, accent.z, 0.50f);
        S.Colors[ImGuiCol_Separator] = ImVec4(colors::card_outline.x, colors::card_outline.y, colors::card_outline.z, 1.0f);
        S.Colors[ImGuiCol_SeparatorHovered] = accent_soft;
        S.Colors[ImGuiCol_SeparatorActive] = accent;
        S.Colors[ImGuiCol_ResizeGripHovered] = accent_soft;
        S.Colors[ImGuiCol_ResizeGripActive] = accent;
        S.Colors[ImGuiCol_Tab] = frame;
        S.Colors[ImGuiCol_TabHovered] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
        S.Colors[ImGuiCol_TabActive] = accent_mid;
        S.Colors[ImGuiCol_TabUnfocused] = frame;
        S.Colors[ImGuiCol_TabUnfocusedActive] = ImVec4(accent.x, accent.y, accent.z, 0.28f);
        S.Colors[ImGuiCol_PlotLines] = accent;
        S.Colors[ImGuiCol_PlotLinesHovered] = accent_hi;
        S.Colors[ImGuiCol_PlotHistogram] = accent;
        S.Colors[ImGuiCol_PlotHistogramHovered] = accent_hi;
        S.Colors[ImGuiCol_TextSelectedBg] = ImVec4(accent.x, accent.y, accent.z, 0.30f);
        S.Colors[ImGuiCol_NavHighlight] = accent;
    }

    // Floating Explorer / Server Browser panels — solid chrome + padding (main menu uses clear WindowBg).
    inline int floating_panel_depth = 0;
    inline ImVec4 floating_saved_bg_light{};
    inline ImVec4 floating_saved_top_bg{};
    inline constexpr int k_floating_panel_colors = 12;
    inline constexpr int k_floating_panel_vars = 12;

    inline void PushFloatingPanelStyle()
    {
        if (floating_panel_depth++ == 0)
        {
            floating_saved_bg_light = colors::background_light;
            floating_saved_top_bg = colors::child::top_background;
            colors::background_light.w = 1.0f;
            colors::child::top_background.w = 1.0f;
        }

        SyncImGuiStyleColors();

        ImVec4 window_bg = colors::background;
        window_bg.w = 1.0f;
        ImVec4 child_bg = colors::bg_panel;
        child_bg.w = 1.0f;
        ImVec4 frame_bg = colors::button::background;
        frame_bg.w = 1.0f;
        ImVec4 popup_bg = colors::bg_panel;
        popup_bg.w = 1.0f;
        ImVec4 title_bg = colors::bg_header;
        title_bg.w = 1.0f;
        ImVec4 border = colors::card_outline;
        border.w = 1.0f;

        ImGui::PushStyleColor(ImGuiCol_WindowBg, window_bg);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, child_bg);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, popup_bg);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, frame_bg);
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(colors::bg_hover.x, colors::bg_hover.y, colors::bg_hover.z, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(colors::bg_active.x, colors::bg_active.y, colors::bg_active.z, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_TitleBg, title_bg);
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, title_bg);
        ImGui::PushStyleColor(ImGuiCol_TitleBgCollapsed, ImVec4(colors::bg_deep.x, colors::bg_deep.y, colors::bg_deep.z, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, border);
        ImGui::PushStyleColor(ImGuiCol_MenuBarBg, title_bg);
        ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0.f, 0.f, 0.f, 0.f));

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.f, 10.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16.f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.f, 6.f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 8.f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemInnerSpacing, ImVec2(6.f, 4.f));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.f);
        ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, 8.f);
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 8.f);
        ImGui::SetNextWindowBgAlpha(1.0f);
    }

    inline void PopFloatingPanelStyle()
    {
        ImGui::PopStyleVar(k_floating_panel_vars);
        ImGui::PopStyleColor(k_floating_panel_colors);
        if (--floating_panel_depth <= 0)
        {
            floating_panel_depth = 0;
            colors::background_light = floating_saved_bg_light;
            colors::child::top_background = floating_saved_top_bg;
        }
    }

    // Opaque body under the title bar. Title text is submitted during Begin, so this fill stays below it.
    inline void PaintFloatingPanelPlate()
    {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        if (!window)
            return;

        ImDrawList* dl = window->DrawList;
        const ImVec2 a = window->Pos;
        const ImVec2 b = window->Pos + window->Size;
        const float rounding = window->WindowRounding > 0.f ? window->WindowRounding : 16.f;
        const float title_h = window->TitleBarHeight();

        ImVec4 bg = colors::background;
        bg.w = 1.f;
        ImVec4 border = colors::card_outline;
        border.w = 1.f;

        const ImVec2 body_min(a.x, a.y + title_h);
        dl->AddRectFilled(body_min, b, ImGui::GetColorU32(bg), rounding,
            title_h > 0.f ? ImDrawFlags_RoundCornersBottom : ImDrawFlags_RoundCornersAll);
        dl->AddRect(a, b, ImGui::GetColorU32(border), rounding, 0, 1.f);
    }

    // Full-width field. This fork's InputTextEx right-aligns a fixed box to the host window,
    // which leaves a gap on the left; a child the width of the text lands the caret on the left.
    inline bool FloatingPanelInput(const char* id, const char* hint, char* buf, int buf_size)
    {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        if (!window || window->SkipItems || !buf || buf_size <= 0)
            return false;

        const float w = ImFloor(ImMax(1.f, ImGui::GetContentRegionAvail().x));
        const float h = ImGui::GetFrameHeight();
        const ImVec2 origin = window->DC.CursorPos;

        ImVec4 frame = colors::button::background;
        frame.w = 1.f;
        ImVec4 border = colors::card_outline;
        border.w = 1.f;
        window->DrawList->AddRectFilled(origin, ImVec2(origin.x + w, origin.y + h), ImGui::GetColorU32(frame), 8.f);
        window->DrawList->AddRect(origin, ImVec2(origin.x + w, origin.y + h), ImGui::GetColorU32(border), 8.f, 0, 1.f);

        const float pad_x = 10.f;
        const float text_w = ImFloor(ImMax(1.f, w - pad_x * 2.f));
        ImGui::SetCursorScreenPos(ImVec2(origin.x + pad_x, origin.y));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.f, 0.f, 0.f, 0.f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, ImMax(0.f, (h - ImGui::GetFontSize()) * 0.5f)));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.f, 0.f));
        ImGui::BeginChild(id, ImVec2(text_w, h), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        const bool edited = ImGui::InputTextEx("##floating_panel_input", hint, buf, buf_size, ImVec2(text_w, h),
            ImGuiInputTextFlags_None, nullptr, nullptr);
        ImGui::EndChild();
        ImGui::PopStyleVar(4);
        ImGui::PopStyleColor(2);
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + h + ImGui::GetStyle().ItemSpacing.y));
        return edited;
    }

    inline void ApplyCustomTheme(const float accent[4], const float background[4], const float panel[4])
    {
        const auto channel = [](float value) {
            return (int)ImClamp(value * 255.f, 0.f, 255.f);
        };
        const int panel_r = channel(background[0]);
        const int panel_g = channel(background[1]);
        const int panel_b = channel(background[2]);
        const int dark_r = (int)ImClamp(panel_r * 0.72f, 0.f, 255.f);
        const int dark_g = (int)ImClamp(panel_g * 0.72f, 0.f, 255.f);
        const int dark_b = (int)ImClamp(panel_b * 0.72f, 0.f, 255.f);
        const int light_r = (int)ImClamp(panel_r * 1.45f, 0.f, 255.f);
        const int light_g = (int)ImClamp(panel_g * 1.45f, 0.f, 255.f);
        const int light_b = (int)ImClamp(panel_b * 1.45f, 0.f, 255.f);
        ApplyThemeSurfaces(
            panel_r, panel_g, panel_b,
            dark_r, dark_g, dark_b,
            light_r, light_g, light_b,
            channel(panel[0]), channel(panel[1]), channel(panel[2]),
            channel(accent[0]), channel(accent[1]), channel(accent[2]));
    }

    // Preset packs: accent, background, panel (RGB 0-255). Used by Settings + UpdateMenuColors.
    struct ThemePreset {
        const char* name;
        int ar, ag, ab;
        int br, bg, bb;
        int pr, pg, pb;
    };

    inline const ThemePreset* ThemePresets(int* out_count = nullptr)
    {
        static const ThemePreset k[] = {
            { "Module",    45, 196, 176,  10, 10, 12,  18, 18, 20 }, // teal
            { "Rose",     248, 144, 184,  12, 10, 12,  24, 18, 22 },
            { "Ocean",    110, 168, 232,  10, 12, 16,  18, 22, 28 },
            { "Memory",    45, 196, 176,  16, 16, 16,  22, 22, 24 }, // was purple 186,145,253
            { "Glacier",  120, 170, 210,  14, 17, 22,  22, 26, 32 },
            { "Carbon",    90, 200, 180,  12, 14, 14,  20, 24, 24 },
            { "Ember",    232, 160,  88,  16, 13, 11,  26, 20, 16 },
            { "Ink",      180, 198, 230,  11, 14, 20,  18, 22, 30 },
        };
        if (out_count)
            *out_count = (int)(sizeof(k) / sizeof(k[0]));
        return k;
    }

    inline void FillColorsFromPreset(int theme, float accent[4], float background[4], float panel[4])
    {
        int n = 0;
        const ThemePreset* p = ThemePresets(&n);
        if (theme < 0 || theme >= n)
            theme = 0;
        const ThemePreset& t = p[theme];
        accent[0] = t.ar / 255.f; accent[1] = t.ag / 255.f; accent[2] = t.ab / 255.f; accent[3] = 1.f;
        background[0] = t.br / 255.f; background[1] = t.bg / 255.f; background[2] = t.bb / 255.f; background[3] = 1.f;
        panel[0] = t.pr / 255.f; panel[1] = t.pg / 255.f; panel[2] = t.pb / 255.f; panel[3] = 1.f;
    }

    inline void UpdateMenuColors()
    {
        int n = 0;
        const ThemePreset* p = ThemePresets(&n);
        if (current_theme >= 0 && current_theme < n)
        {
            const ThemePreset& t = p[current_theme];
            const int panel_r = t.br, panel_g = t.bg, panel_b = t.bb;
            const int dark_r = ThemeClamp((int)(panel_r * 0.72f));
            const int dark_g = ThemeClamp((int)(panel_g * 0.72f));
            const int dark_b = ThemeClamp((int)(panel_b * 0.72f));
            const int light_r = ThemeClamp((int)(panel_r * 1.40f));
            const int light_g = ThemeClamp((int)(panel_g * 1.40f));
            const int light_b = ThemeClamp((int)(panel_b * 1.40f));
            ApplyThemeSurfaces(
                panel_r, panel_g, panel_b,
                dark_r, dark_g, dark_b,
                light_r, light_g, light_b,
                t.pr, t.pg, t.pb,
                t.ar, t.ag, t.ab);
            return;
        }
        // Custom (or unknown) — caller should use ApplyCustomTheme with stored floats.
        ApplyThemeSurfaces(16, 16, 16, 12, 12, 14, 22, 22, 24, 20, 20, 22, 45, 196, 176,
            235, 235, 240, 130, 130, 136);
    }
};
