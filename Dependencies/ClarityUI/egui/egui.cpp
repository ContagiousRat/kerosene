// egui.cpp

#include "egui.h"
#include "egui_settings.h"
#include "egui_colors.h"
#include "egui_fonts.h"
#include "egui_glass.h"
#include "egui_images.h"
#include "egui_variables.h"
#include "egui_module_panels.h"
#include "Globals.hxx"
#include "model3d.h"
#include "egui_model.h"
#include "icomoon/icomoon.h"
#include "spotify.hpp"
#include "spotify_theme.hpp"
#include "shader_bg.hpp"
#include "hashes.hpp"
#include "EspPreview/Arsenal/EspPreview.h"
#include "kerosene_bridge/JewsploitBridge.h"
#include "gui.hpp"
#include <d3d11.h>
#include <imgui_freetype.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <Windows.h>
#include <wincodec.h>
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace egui {

    static const ImWchar icomoon_ranges[] = { 0xe000, 0xf8ff, 0 };

    // ──────────────────────────────────────────────────────────────────────────
    // Escala / DPI
    // ──────────────────────────────────────────────────────────────────────────

    static float scaled_px(float v, float s) { return ImFloor(v * s + 0.5f); }

    static bool g_atlas_full = false;

    static ID3D11ShaderResourceView* g_font_srv = nullptr;

    static void upload_font_texture()
    {
        if (!g_pd3dDevice) return;

        unsigned char* pixels = nullptr;
        int width = 0, height = 0;
        ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
        if (!pixels || width <= 0 || height <= 0) return;

        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA sub = {};
        sub.pSysMem = pixels;
        sub.SysMemPitch = (UINT)width * 4;

        ID3D11Texture2D* tex = nullptr;
        if (FAILED(g_pd3dDevice->CreateTexture2D(&desc, &sub, &tex)) || !tex)
            return;

        D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
        srv_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv_desc.Texture2D.MipLevels = 1;

        ID3D11ShaderResourceView* srv = nullptr;
        g_pd3dDevice->CreateShaderResourceView(tex, &srv_desc, &srv);
        tex->Release();
        if (!srv) return;

        if (g_font_srv) g_font_srv->Release();
        g_font_srv = srv;

        ImGui::GetIO().Fonts->SetTexID((ImTextureID)srv);

        // El atlas ya esta en la GPU: liberar la copia en RAM (son varios MB).
        ImGui::GetIO().Fonts->ClearTexData();
    }

    // ──────────────────────────────────────────────────────────────────────────
    // Imagenes empotradas
    // ──────────────────────────────────────────────────────────────────────────
    bool create_texture_from_memory(ID3D11Device* dev, const void* data, size_t size,
                                    ID3D11ShaderResourceView** out_srv, int* out_w, int* out_h)
    {
        if (!dev || !data || size == 0 || !out_srv) return false;
        *out_srv = nullptr;
        if (out_w) *out_w = 0;
        if (out_h) *out_h = 0;

        const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const bool co_owned = SUCCEEDED(co);

        IWICImagingFactory* factory = nullptr;
        IWICStream* stream = nullptr;
        IWICBitmapDecoder* decoder = nullptr;
        IWICBitmapFrameDecode* frame = nullptr;
        IWICFormatConverter* conv = nullptr;
        bool ok = false;

        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&factory))) &&
            SUCCEEDED(factory->CreateStream(&stream)) &&
            SUCCEEDED(stream->InitializeFromMemory((WICInProcPointer)const_cast<void*>(data), (DWORD)size)) &&
            SUCCEEDED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) &&
            SUCCEEDED(decoder->GetFrame(0, &frame)) &&
            SUCCEEDED(factory->CreateFormatConverter(&conv)) &&
            SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                       nullptr, 0.0, WICBitmapPaletteTypeCustom)))
        {
            UINT w = 0, h = 0;
            if (SUCCEEDED(conv->GetSize(&w, &h)) && w > 0 && h > 0) {
                std::vector<unsigned char> pixels((size_t)w * h * 4);
                if (SUCCEEDED(conv->CopyPixels(nullptr, w * 4, (UINT)pixels.size(), pixels.data()))) {
                    D3D11_TEXTURE2D_DESC desc = {};
                    desc.Width = w;
                    desc.Height = h;
                    desc.MipLevels = 1;
                    desc.ArraySize = 1;
                    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                    desc.SampleDesc.Count = 1;
                    desc.Usage = D3D11_USAGE_DEFAULT;
                    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

                    D3D11_SUBRESOURCE_DATA sub = {};
                    sub.pSysMem = pixels.data();
                    sub.SysMemPitch = w * 4;

                    ID3D11Texture2D* tex = nullptr;
                    if (SUCCEEDED(dev->CreateTexture2D(&desc, &sub, &tex)) && tex) {
                        ok = SUCCEEDED(dev->CreateShaderResourceView(tex, nullptr, out_srv));
                        tex->Release();
                        if (ok) {
                            if (out_w) *out_w = (int)w;
                            if (out_h) *out_h = (int)h;
                        }
                    }
                }
            }
        }

        auto rel = [](auto*& p) { if (p) { p->Release(); p = nullptr; } };
        rel(conv); rel(frame); rel(decoder); rel(stream); rel(factory);
        if (co_owned) CoUninitialize();
        return ok;
    }

    static std::vector<char> g_fa_solid;
    static std::vector<char> g_fa_brands;

    static bool load_font_file(const wchar_t* path, std::vector<char>& out)
    {
        out.clear();
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file)
            return false;
        const auto size = file.tellg();
        if (size <= 0 || size > 8 * 1024 * 1024)
            return false;
        out.resize(static_cast<size_t>(size));
        file.seekg(0);
        return (bool)file.read(out.data(), static_cast<std::streamsize>(size));
    }

    static void ensure_font_awesome_bytes()
    {
        if (!g_fa_solid.empty())
            return;
        wchar_t exe[32768];
        const DWORD n = GetModuleFileNameW(nullptr, exe, IM_ARRAYSIZE(exe));
        std::filesystem::path base;
        if (n && n < IM_ARRAYSIZE(exe))
            base = std::filesystem::path(exe).parent_path();
        const wchar_t* solid_rel[] = {
            L"assets\\fonts\\neverlose\\fa-solid-900.ttf",
            L"..\\kerosene\\assets\\fonts\\neverlose\\fa-solid-900.ttf",
            L"fa-solid-900.ttf",
        };
        for (const wchar_t* rel : solid_rel) {
            if (load_font_file((base / rel).c_str(), g_fa_solid))
                break;
        }
        const wchar_t* brand_rel[] = {
            L"assets\\fonts\\neverlose\\fa-brands-400.ttf",
            L"..\\kerosene\\assets\\fonts\\neverlose\\fa-brands-400.ttf",
            L"fa-brands-400.ttf",
        };
        for (const wchar_t* rel : brand_rel) {
            if (load_font_file((base / rel).c_str(), g_fa_brands))
                break;
        }
    }

    static void merge_font_awesome(float size_px)
    {
        ensure_font_awesome_bytes();
        ImGuiIO& io = ImGui::GetIO();
        static const ImWchar solid_ranges[] = { ICON_MIN_FA, ICON_MAX_FA, 0 };
        static const ImWchar brand_ranges[] = { 0xf392, 0xf392, 0 }; // Discord
        ImFontConfig cfg;
        cfg.MergeMode = true;
        cfg.PixelSnapH = true;
        cfg.GlyphMinAdvanceX = size_px;
        cfg.FontDataOwnedByAtlas = false;
        if (!g_fa_solid.empty())
            io.Fonts->AddFontFromMemoryTTF(g_fa_solid.data(), (int)g_fa_solid.size(), size_px, &cfg, solid_ranges);
        if (!g_fa_brands.empty())
            io.Fonts->AddFontFromMemoryTTF(g_fa_brands.data(), (int)g_fa_brands.size(), size_px, &cfg, brand_ranges);
    }

    static void load_fonts(float s, bool with_extras)
    {
        ImGuiIO& io = ImGui::GetIO();

        io.Fonts->Clear();
        io.FontDefault = nullptr;

        ImFontConfig inter_config;
        inter_config.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LoadColor;
        inter_config.FontDataOwnedByAtlas = false;

        auto px = [s](float v) { return (v + 1.5f) * s; };
        auto add_inter = [&](void* data, size_t bytes, float size) -> ImFont* {
            ImFont* f = io.Fonts->AddFontFromMemoryTTF(data, (int)bytes, size, &inter_config);
            merge_font_awesome(size);
            return f;
        };

        // Text12 first = default (popups / Spotify / inputs). FA merged so ICON_FA_* works.
        efonts.inter.Text12        = add_inter(inter_medium,    sizeof(inter_medium),    px(12.f));
        efonts.inter.Text10        = add_inter(inter_medium,    sizeof(inter_medium),    px(10.f));
        efonts.inter.Text11        = add_inter(inter_medium,    sizeof(inter_medium),    px(11.f));
        efonts.inter.Text13        = add_inter(inter_medium,    sizeof(inter_medium),    px(13.f));
        efonts.inter.Bold10        = add_inter(inter_semibold,  sizeof(inter_semibold),  px(10.f));
        efonts.inter.Bold11        = add_inter(inter_semibold,  sizeof(inter_semibold),  px(11.f));
        efonts.inter.Bold12        = add_inter(inter_semibold,  sizeof(inter_semibold),  px(12.f));
        efonts.inter.Bold13        = add_inter(inter_bold,      sizeof(inter_bold),      px(13.f));

        if (with_extras) {
            efonts.inter.Regular       = add_inter(inter_regular,   sizeof(inter_regular),   px(18.f));
            efonts.inter.Medium        = add_inter(inter_medium,    sizeof(inter_medium),    px(18.f));
            efonts.inter.MediumSmall   = add_inter(inter_medium,    sizeof(inter_medium),    px(14.f));
            efonts.inter.SemiBold      = add_inter(inter_semibold,  sizeof(inter_semibold),  px(16.f));
            efonts.inter.SemiBoldSmall = add_inter(inter_semibold,  sizeof(inter_semibold),  px(11.f));
            efonts.inter.SemiBold13    = add_inter(inter_semibold,  sizeof(inter_semibold),  px(13.f));
            efonts.inter.Bold          = add_inter(inter_bold,      sizeof(inter_bold),      px(18.f));
            efonts.inter.Black         = add_inter(inter_black,     sizeof(inter_black),     px(18.f));
            efonts.inter.ExtraBold     = add_inter(inter_extrabold, sizeof(inter_extrabold), px(18.f));

            ImFontConfig icomoon_config;
            icomoon_config.OversampleH = icomoon_config.OversampleV = 1;
            icomoon_config.FontBuilderFlags |= ImGuiFreeTypeBuilderFlags_LoadColor;

            efonts.icomoon.regular       = io.Fonts->AddFontFromMemoryCompressedBase85TTF(icomoon_compressed_data_base85, px(20.f), &icomoon_config, icomoon_ranges);
            efonts.icomoon.regular_small = io.Fonts->AddFontFromMemoryCompressedBase85TTF(icomoon_compressed_data_base85, px(16.f), &icomoon_config, icomoon_ranges);
            efonts.icomoon.regular_large = io.Fonts->AddFontFromMemoryCompressedBase85TTF(icomoon_compressed_data_base85, px(28.f), &icomoon_config, icomoon_ranges);
        }
        else {
            efonts.inter.Regular = efonts.inter.Medium = efonts.inter.MediumSmall = nullptr;
            efonts.inter.SemiBold = efonts.inter.SemiBoldSmall = efonts.inter.SemiBold13 = nullptr;
            efonts.inter.Bold = efonts.inter.Black = efonts.inter.ExtraBold = nullptr;
            efonts.icomoon.regular = efonts.icomoon.regular_small = efonts.icomoon.regular_large = nullptr;
        }
        g_atlas_full = with_extras;

        settings.scale_current = s;
    }

    float system_dpi_scale()
    {
        HDC dc = ::GetDC(nullptr);
        if (!dc) return 1.0f;
        const int dpi_x = ::GetDeviceCaps(dc, LOGPIXELSX);
        ::ReleaseDC(nullptr, dc);
        return dpi_x > 0 ? (float)dpi_x / 96.0f : 1.0f;
    }

    static void apply_style_colors();

    void apply_scale(float scale)
    {
        scale = ImClamp(scale, 0.5f, 4.0f);

        const float* src = reinterpret_cast<const float*>(&layout_design);
        float* dst = reinterpret_cast<float*>(&layout);
        for (size_t i = 0; i < sizeof(Layout) / sizeof(float); i++)
            dst[i] = scaled_px(src[i], scale);

        layout.border = ImMax(1.0f, layout.border); // el borde nunca desaparece

        settings.current_dpi_scale = scale;

        ImGuiStyle& style = ImGui::GetStyle();
        style.WindowPadding      = ImVec2(0.f, 0.f);
        style.WindowBorderSize   = 0.f;
        style.WindowRounding     = 0.f;
        style.ChildBorderSize    = 0.f;
        style.ChildRounding      = 0.f;
        style.PopupRounding      = layout.control_rounding;
        style.PopupBorderSize    = layout.border;
        style.FrameBorderSize    = layout.border;
        style.FrameRounding      = layout.control_rounding;
        style.FramePadding       = ImVec2(dpi(11.f), (layout.control_h - dpi(12.f)) * 0.5f);
        style.ItemSpacing        = ImVec2(0.f, layout.row_gap);
        style.ItemInnerSpacing   = ImVec2(dpi(8.f), dpi(4.f));
        style.ScrollbarSize      = dpi(6.f);
        style.ScrollbarRounding  = dpi(3.f);
        style.GrabRounding       = dpi(3.f);
        style.WindowMenuButtonPosition = ImGuiDir_None;

        apply_style_colors();
    }

    static void apply_style_colors()
    {
        ImVec4* c = ImGui::GetStyle().Colors;
        c[ImGuiCol_Text]                  = colors.text;
        c[ImGuiCol_TextDisabled]          = colors.text_muted;
        // Module overlay: keep the ImGui window fully clear so only the
        // rounded shell we draw shows — opaque WindowBg reads as a black slab
        // on the layered HWND.
        c[ImGuiCol_WindowBg]              = settings.host_controls_open
            ? ImVec4(0, 0, 0, 0) : colors.background;
        c[ImGuiCol_ChildBg]               = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_PopupBg]               = colors.surface_sec;
        c[ImGuiCol_Border]                = colors.control_border;
        c[ImGuiCol_BorderShadow]          = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_FrameBg]               = colors.control;
        c[ImGuiCol_FrameBgHovered]        = colors.control_hov;
        c[ImGuiCol_FrameBgActive]         = colors.control_hov;
        c[ImGuiCol_ScrollbarBg]           = ImVec4(0, 0, 0, 0);
        c[ImGuiCol_ScrollbarGrab]         = colors.scroll;
        c[ImGuiCol_ScrollbarGrabHovered]  = colors.surface_sel;
        c[ImGuiCol_ScrollbarGrabActive]   = colors.accent;
        c[ImGuiCol_CheckMark]             = colors.accent;
        c[ImGuiCol_SliderGrab]            = colors.accent;
        c[ImGuiCol_SliderGrabActive]      = colors.accent;
        c[ImGuiCol_Button]                = colors.control;
        c[ImGuiCol_ButtonHovered]         = colors.control_hov;
        c[ImGuiCol_ButtonActive]          = colors.control_hov;
        c[ImGuiCol_Header]                = colors.surface_sel;
        c[ImGuiCol_HeaderHovered]         = colors.surface_hov;
        c[ImGuiCol_HeaderActive]          = colors.surface_sel;
        c[ImGuiCol_Separator]             = colors.divider;
        c[ImGuiCol_TextSelectedBg]        = ImVec4(colors.accent.x, colors.accent.y, colors.accent.z, 0.35f);
        c[ImGuiCol_NavHighlight]          = ImVec4(0, 0, 0, 0);
    }

    // ──────────────────────────────────────────────────────────────────────────
    // Tema
    // ──────────────────────────────────────────────────────────────────────────

    void set_theme(Theme t) { settings.theme = t; }

    void update_theme()
    {
        const DesignTokens target = theme_tokens(settings.theme);

        const float* dst = reinterpret_cast<const float*>(&target);
        float* cur = reinterpret_cast<float*>(&colors);
        const int n = (int)(sizeof(DesignTokens) / sizeof(float));

        const float k = anim_step(fade_speed);
        bool moving = false;
        for (int i = 0; i < n; i++) {
            if (ImFabs(cur[i] - dst[i]) < 0.001f) { cur[i] = dst[i]; continue; }
            cur[i] = ImLerp(cur[i], dst[i], k);
            moving = true;
        }

        static bool was_moving = true;
        if (moving || was_moving)
            apply_style_colors();
        was_moving = moving;
    }

    static int font_signature(float s)
    {
        static const float bases[] = { 11.5f, 12.5f, 13.5f, 14.5f };
        int sig = 0;
        for (int i = 0; i < IM_ARRAYSIZE(bases); i++)
            sig = sig * 131 + (int)scaled_px(bases[i], s);
        return sig;
    }

    static ID3D11ShaderResourceView* menu_theme_texture = nullptr;
    static ID3D11ShaderResourceView* previous_menu_theme_texture = nullptr;
    static int menu_theme_width = 1, menu_theme_height = 1;
    static std::string menu_theme_loaded_key;
    static uint64_t menu_theme_live_token = 0;

    void release_previous_menu_theme()
    {
        if (previous_menu_theme_texture) previous_menu_theme_texture->Release();
        previous_menu_theme_texture = nullptr;
    }

    void shutdown_menu_theme()
    {
        release_previous_menu_theme();
        if (menu_theme_texture) menu_theme_texture->Release();
        menu_theme_texture = nullptr;
        menu_theme_loaded_key.clear();
        menu_theme_live_token = 0;
    }

    static void set_menu_theme_texture(ID3D11ShaderResourceView* texture, int w, int h, const std::string& key, uint64_t live_token = 0)
    {
        previous_menu_theme_texture = menu_theme_texture;
        menu_theme_texture = texture;
        menu_theme_width = (w > 0) ? w : 1;
        menu_theme_height = (h > 0) ? h : 1;
        menu_theme_loaded_key = key;
        menu_theme_live_token = live_token;
    }

    static bool load_menu_theme_bytes(const void* bytes, size_t size, const std::string& key, uint64_t live_token = 0)
    {
        if (!g_pd3dDevice || !bytes || size == 0)
            return false;
        ID3D11ShaderResourceView* texture = nullptr;
        int w = 0, h = 0;
        if (!create_texture_from_memory(g_pd3dDevice, bytes, size, &texture, &w, &h) || !texture)
            return false;
        set_menu_theme_texture(texture, w, h, key, live_token);
        return true;
    }

    static bool load_menu_theme_file(const std::wstring& path, const std::string& key)
    {
        // libstdc++ has no wide-character ifstream constructor (MSVC extension).
        const std::string narrow_path(path.begin(), path.end());
        std::ifstream file(narrow_path.c_str(), std::ios::binary | std::ios::ate);
        if (!file)
            return false;
        const auto size = file.tellg();
        if (size <= 0 || size > 16 * 1024 * 1024)
            return false;
        std::vector<char> data(static_cast<size_t>(size));
        file.seekg(0);
        if (!file.read(data.data(), static_cast<std::streamsize>(size)))
            return false;
        return load_menu_theme_bytes(data.data(), data.size(), key);
    }

    // Spotify_Menu_Theme → wash texture (named stem / live track art / none).
    static void sync_menu_theme_from_settings()
    {
        spotify_theme::StartRemoteSync();

        const char* theme = Globals::Settings::Spotify_Menu_Theme;
        if (spotify_theme::IsNone(theme) || !theme || !theme[0]) {
            if (menu_theme_texture || !menu_theme_loaded_key.empty())
                set_menu_theme_texture(nullptr, 1, 1, {});
            return;
        }

        if (spotify_theme::IsLive(theme)) {
            const spotify::snapshot_t& st = spotify::state();
            if (st.status != spotify::status_t::connected || st.art_token == 0) {
                if (menu_theme_loaded_key != "live")
                    set_menu_theme_texture(nullptr, 1, 1, "live", 0);
                return;
            }
            if (menu_theme_loaded_key == "live" && menu_theme_live_token == st.art_token && menu_theme_texture)
                return;
            std::vector<uint8_t> art;
            if (spotify::copy_art(art) && !art.empty())
                load_menu_theme_bytes(art.data(), art.size(), "live", st.art_token);
            return;
        }

        if (spotify_theme::IsNamed(theme)) {
            if (menu_theme_loaded_key == theme && menu_theme_texture)
                return;
            const std::wstring path = spotify_theme::PathForStem(theme);
            if (path.empty() || !load_menu_theme_file(path, theme))
                set_menu_theme_texture(nullptr, 1, 1, theme);
            return;
        }

        if (menu_theme_texture || !menu_theme_loaded_key.empty())
            set_menu_theme_texture(nullptr, 1, 1, {});
    }

    void update_dpi()
    {
        release_previous_menu_theme();
        IM_ASSERT((ImGui::GetCurrentContext() == nullptr || !ImGui::GetCurrentContext()->WithinFrameScope)
                  && "egui::update_dpi() debe llamarse fuera del frame, antes de NewFrame");

        ImGuiIO& io = ImGui::GetIO();
        const float target = ImClamp(settings.dpi_scale, 0.5f, 4.0f);
        settings.dpi_scale = target;

        if (settings.current_dpi_scale != target) {
            float cur = ImLerp(settings.current_dpi_scale, target, anim_step(fade_speed));
            if (ImFabs(cur - target) < 0.002f) cur = target;
            apply_scale(cur);
        }
        const bool settled = (settings.current_dpi_scale == target);

        const bool sizes_changed = font_signature(settings.current_dpi_scale) != font_signature(settings.scale_current);
        const bool extras_missing = settled && !g_atlas_full;
        if (!sizes_changed && !extras_missing)
            return;

        load_fonts(settings.current_dpi_scale, settled);
        io.Fonts->Build();
        upload_font_texture();
    }

    void initialize()
    {
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = NULL;

        ImGui::StyleColorsDark();

        apply_scale(settings.dpi_scale);
        load_fonts(settings.current_dpi_scale, true);

        create_texture_from_memory(g_pd3dDevice, sahur_png, sizeof(sahur_png),
                                   &eimages.character, &eimages.character_w, &eimages.character_h);

        create_texture_from_memory(g_pd3dDevice, backdrop_jpg, sizeof(backdrop_jpg),
                                   &eimages.background, &eimages.background_w, &eimages.background_h);

        // Los hotkeys del menu, apuntados de una vez: el overlay los lista aunque
        // no hayas abierto todavia la pestaña en la que vive cada uno.
        // Module key modes don't match egui's always/hold/toggle order — keybind
        // overlay is driven from Settings panels via Module's own key state.
        // Con modelo propio empotrado, el preview arranca ya en 3D.
        if (egui_model_embedded()) vars.gui.preview_mode = 1;
    }

    // Top strip — Silent/Trigger live as Aimbot mini-tabs (see panel_left).
    // Games sits before Settings.
    static const char* header_tabs[] = {
        "Aimbot", "Players", "World", "Misc", "Utility", "Rage", "Games", "Settings"
    };
    static constexpr int TAB_COUNT = IM_ARRAYSIZE(header_tabs);
    static constexpr int TAB_GAMES = 6;
    static constexpr int TAB_SETTINGS = 7;
    static_assert(TAB_COUNT == IM_ARRAYSIZE(vars.gui.active_subtab),
                  "header_tabs y c_variables::gui::active_subtab tienen que ir a la par");

    // UI tab → egui_module_panels tab index (Aimbot UI uses subtab 0..2).
    static int ui_to_module_tab(int ui_tab, int subtab)
    {
        if (ui_tab == 0)
            return ImClamp(subtab, 0, 2);
        // 1 Players→3, 2 World→4, 3 Misc→5, 4 Utility→6, 5 Rage→7, 6 Games→9, 7 Settings→8
        static const int k_map[] = { /*0*/0, /*1*/3, /*2*/4, /*3*/5, /*4*/6, /*5*/7, /*6*/9, /*7*/8 };
        if (ui_tab < 0 || ui_tab >= IM_ARRAYSIZE(k_map))
            return 0;
        return k_map[ui_tab];
    }

    static int shown_tab = 0;

    static bool g_scroll_reset_next = false;

    // ──────────────────────────────────────────────────────────────────────────
    // Tarjetas (grupos). El fondo se pinta en un canal aparte del draw list para
    // poder dibujarlo cuando ya se conoce el alto real del contenido.
    // ──────────────────────────────────────────────────────────────────────────
    struct GroupCtx {
        ImDrawListSplitter splitter;
        ImVec2 start = ImVec2(0, 0);
        float  width = 0.f;
    };
    static GroupCtx g_groups[8];
    static int      g_group_depth = 0;

    void begin_group(const char* id, float width) {
        IM_ASSERT(g_group_depth < IM_ARRAYSIZE(g_groups));
        GroupCtx& g = g_groups[g_group_depth++];

        ImDrawList* dl = ImGui::GetWindowDrawList();
        g.start = ImGui::GetCursorScreenPos();
        g.width = (width > 0.f) ? width : ImGui::GetContentRegionAvail().x;

        g.splitter.Split(dl, 2);
        g.splitter.SetCurrentChannel(dl, 1); // canal de contenido

        ImGui::PushID(id);
        ImGui::Indent(layout.card_pad_x);
        ImGui::BeginGroup();
        ImGui::PushItemWidth(g.width - layout.card_pad_x * 2.f);
        ImGui::Dummy(ImVec2(0.f, ImMax(0.f, layout.card_pad_t - ImGui::GetStyle().ItemSpacing.y)));
    }

    void end_group() {
        IM_ASSERT(g_group_depth > 0);
        GroupCtx& g = g_groups[--g_group_depth];

        ImGui::PopItemWidth();
        ImGui::EndGroup();
        ImGui::Unindent(layout.card_pad_x);
        ImGui::PopID();

        const ImVec2 p_min = g.start;
        const ImVec2 p_max(g.start.x + g.width, ImGui::GetItemRectMax().y + layout.card_pad_b);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        g.splitter.SetCurrentChannel(dl, 0); // canal de fondo
        if (!glass_pane(dl, p_min, p_max, layout.card_rounding, colors.card,
                        ImGui::GetStyle().Alpha, true))
            edraw.rect_filled(p_min, p_max, colors.card, layout.card_rounding);
        edraw.rect(p_min, p_max, colors.card_border, layout.card_rounding, 0, layout.border);
        g.splitter.Merge(dl);

        ImGuiWindow* window = ImGui::GetCurrentWindow();
        window->DC.CursorMaxPos.x = ImMax(window->DC.CursorMaxPos.x, p_max.x);
        window->DC.CursorMaxPos.y = ImMax(window->DC.CursorMaxPos.y, p_max.y);

        ImGui::SetCursorScreenPos(ImVec2(g.start.x, p_max.y + layout.card_gap));
    }

    void group_title(const char* text) {
        ImFont* f = fnt(efonts.inter.Bold11);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        draw_text(f, ImVec2(pos.x, pos.y - dpi(1.f)), colors.section_header, text);
        ImGui::Dummy(ImVec2(measure(f, text).x, fsize(f) + dpi(4.f)));
    }

    bool group_tabs(const char* id, const char* const* items, int count, int* current) {
        ImFont* f_on  = fnt(efonts.inter.Bold11);
        ImFont* f_off = fnt(efonts.inter.Text11);

        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float  h   = fsize(f_on);
        bool changed = false;
        float x = pos.x;

        ImGui::PushID(id);
        for (int i = 0; i < count; i++) {
            const ImVec2 ts_on  = measure(f_on,  items[i]);
            const ImVec2 ts_off = measure(f_off, items[i]);

            const float w = ts_on.x;

            ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
            ImGui::InvisibleButton(items[i], ImVec2(w, h));
            const bool hovered = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked()) { *current = i; changed = true; }

            const ImGuiID iid = ImGui::GetItemID();
            const float sel_t = anim(anim_value(iid), (*current == i) ? 1.f : 0.f, 14.f);
            const float hov_t = anim(anim_hover(iid), hovered ? 1.f : 0.f, 14.f);

            if (sel_t < 0.999f)
                draw_text(f_off, ImVec2(x, pos.y + (h - ts_off.y) * 0.5f - dpi(1.f)),
                          fade(ImLerp(colors.text_disabled, colors.text_sec, hov_t), 1.f - sel_t),
                          items[i]);
            if (sel_t > 0.001f)
                draw_text(f_on, ImVec2(x, pos.y + (h - ts_on.y) * 0.5f - dpi(1.f)),
                          fade(colors.accent, sel_t), items[i]);

            x += w + dpi(16.f);
        }
        ImGui::PopID();

        ImGui::SetCursorScreenPos(pos);
        ImGui::Dummy(ImVec2(ImMin(ImMax(0.f, x - pos.x - dpi(16.f)), ImGui::CalcItemWidth()), h + dpi(4.f)));
        return changed;
    }

    void section_label(const char* text, const char* text_end) {
        ImFont* f = fnt(efonts.inter.Text11);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        draw_text(f, pos, colors.section_header, text, text_end);
        ImGui::Dummy(ImVec2(measure(f, text, text_end).x, fsize(f)));
    }

    void gap(float height) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + height));
    }

    void same_line_right(float width) {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        const float row_w = ImGui::CalcItemWidth();
        const float row_l = window->Pos.x + window->DC.Indent.x + window->DC.ColumnsOffset.x;
        const ImVec2 last_min = ImGui::GetItemRectMin();
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(ImVec2(row_l + row_w - width, last_min.y));
    }

    // ──────────────────────────────────────────────────────────────────────────
    // Bandas de la ventana principal
    // ──────────────────────────────────────────────────────────────────────────

    static bool g_glass_frame = false;

    static void header_settings_popup()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(dpi(12.f), dpi(10.f)));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(dpi(8.f), dpi(8.f)));
        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.10f, 0.11f, 0.14f, 0.98f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, 0.08f));
        if (ImGui::BeginPopup("##egui_user_settings")) {
            ImGui::TextUnformatted("Quick settings");
            ImGui::Separator();
            egui::checkbox("Safe Mode", &Globals::Settings::Safe_Mode);
            egui::checkbox("Spotify Player", &gui.spotify_widget);
            egui::checkbox("Streamproof", &Globals::Settings::Streamproof);
            egui::checkbox("Watermark", &Globals::Settings::Visualize_Watermark);
            egui::checkbox("Keybinds List", &Globals::Settings::Show_Keybinds_List);
            ImGui::Separator();
            if (egui::button("Unload", ImVec2(-1.f, 0.f)))
                gui.request_exit = true;
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
    }

    static void header_bar(ImVec2 p, float width) {
        ImFont* f_logo = fnt(efonts.inter.Bold13);
        ImFont* f_txt  = fnt(efonts.inter.Text12);

        const float pad = dpi(16.f);
        const float cy = p.y + layout.header_h * 0.5f;

        const ImVec2 logo_sz = measure(f_logo, settings.project_name);
        draw_text(f_logo, ImVec2(p.x + pad, cy - logo_sz.y * 0.5f - dpi(1.f)),
                  colors.accent, settings.project_name);

        const float rx = p.x + width - pad;

        const ImVec2 user_sz = measure(f_txt, settings.user_tag);
        const ImVec2 user_pos(rx - user_sz.x, cy - user_sz.y * 0.5f);
        ImGui::SetCursorScreenPos(user_pos);
        if (ImGui::InvisibleButton("##user_settings", user_sz + ImVec2(dpi(8.f), dpi(6.f))))
            ImGui::OpenPopup("##egui_user_settings");
        const bool user_hov = ImGui::IsItemHovered();
        draw_text(f_txt, user_pos, user_hov ? colors.text_primary : colors.text_muted, settings.user_tag);
        header_settings_popup();
    }

    static void nav_bar(ImVec2 p, float width) {
        (void)width;
        ImFont* f = fnt(efonts.inter.Text12);
        const float h = layout.tab_h;
        const float y = p.y + (layout.tabbar_h - h) * 0.5f;
        float x = p.x + layout.tab_pad_x;

        for (int i = 0; i < TAB_COUNT; i++) {
            const ImVec2 ts = measure(f, header_tabs[i]);
            const float w = ts.x + layout.tab_pad_x * 2.f;

            ImGui::SetCursorScreenPos(ImVec2(x, y));
            ImGui::InvisibleButton(header_tabs[i], ImVec2(w, h));
            const bool hovered = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked()) vars.gui.active_tab = i;

            const ImGuiID id = ImGui::GetItemID();
            const float sel_t = anim(anim_value(id), (vars.gui.active_tab == i) ? 1.f : 0.f, 14.f);
            const float hov_t = anim(anim_hover(id), hovered ? 1.f : 0.f, 14.f);

            const float bg_a = ImMax(sel_t, hov_t * 0.6f);
            if (bg_a > 0.001f)
                edraw.rect_filled(ImVec2(x, y), ImVec2(x + w, y + h),
                                  fade(ImLerp(colors.surface_hov, colors.tab_sel, sel_t), bg_a),
                                  layout.control_rounding);

            const ImVec4 c_idle = g_glass_frame ? colors.text_sec     : colors.text_muted;
            const ImVec4 c_hov  = g_glass_frame ? colors.text_primary : colors.text_sec;
            const ImVec4 col = ImLerp(ImLerp(c_idle, c_hov, hov_t),
                                      colors.text_primary, sel_t);
            const ImVec2 tp(x + layout.tab_pad_x, y + (h - ts.y) * 0.5f - dpi(1.f));
            if (g_glass_frame)
                draw_text(f, ImVec2(tp.x + dpi(1.f), tp.y + dpi(1.f)),
                          ImVec4(0.f, 0.f, 0.f, 0.75f), header_tabs[i]);
            draw_text(f, tp, col, header_tabs[i]);
            x += w + layout.tab_gap;
        }
    }

    static const char* build_date() {
        static char buf[24] = {};
        if (!buf[0]) {
            const char* d = __DATE__;
            int j = 0;
            for (int i = 0; d[i] && j < (int)sizeof(buf) - 1; i++) {
                if (d[i] == ' ' && j > 0 && buf[j - 1] == ' ') continue;
                buf[j++] = d[i];
            }
            buf[j] = '\0';
        }
        return buf;
    }

    static void footer_bar(ImVec2 p, float width) {
        (void)p;
        (void)width;
        // Footer intentionally blank — no build stamp.
    }

    // ──────────────────────────────────────────────────────────────────────────
    // Shell
    // ──────────────────────────────────────────────────────────────────────────
    void template_shell() {
        // Antes de dibujar nada: la paleta en uso persigue al tema elegido.
        update_theme();
        sync_menu_theme_from_settings();
        release_previous_menu_theme();

        settings.overlay.watermark  = vars.gui.show_watermark;
        settings.overlay.keybinds   = vars.gui.show_active_hotkeys;
        settings.overlay.spectators = vars.gui.show_playerlist;
        vars.misc.explorer_enabled  = settings.overlay.explorer;

        if (vars.gui.dpi_changed) {
            settings.dpi_scale   = vars.gui.stored_dpi / 100.0f;
            vars.gui.dpi_changed = false;
        }
        vars.gui.dpi = settings.current_dpi_scale;

        ImGuiWindow* window = ImGui::GetCurrentWindow();
        const ImVec2 org(window->Pos.x + layout.shadow_pad, window->Pos.y + layout.shadow_pad);

        const float main_h = layout.header_h + layout.tabbar_h + layout.content_h + layout.footer_h;
        const ImVec2 m_min = org;
        const ImVec2 m_max(org.x + layout.main_w, org.y + main_h);

        edraw.shadow_rect(m_min, m_max, ImColor(0, 0, 0, 255), layout.shadow, layout.window_rounding);
        g_glass_frame = glass_pane(ImGui::GetWindowDrawList(), m_min, m_max, layout.window_rounding,
                                   colors.background, ImGui::GetStyle().Alpha);
        if (!g_glass_frame)
            edraw.rect_filled(m_min, m_max, colors.background, layout.window_rounding);

        // Shader effects only when Settings → Effect → Shader Background is on.
        {
            auto& sh = shader_bg::state();
            if (sh.enabled) {
                shader_bg::update(ImVec2(layout.main_w, main_h), m_min);
                shader_bg::draw_into(ImGui::GetWindowDrawList(), m_min, m_max,
                                     layout.window_rounding, ImGui::GetStyle().Alpha);
            }
        }

        if (menu_theme_texture) {
            // Cover-crop the album art and soften it with offset taps, as Module does.
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float aspect = layout.main_w / main_h;
            const float art_aspect = static_cast<float>(menu_theme_width) / menu_theme_height;
            const float drift = ImSin(static_cast<float>(ImGui::GetTime()) * 0.32f);
            const float zoom = 1.58f + 0.06f * drift;
            const ImVec2 half(ImMin(1.f, aspect / art_aspect) / (2.f * zoom),
                              ImMin(1.f, art_aspect / aspect) / (2.f * zoom));
            const float alpha = ImGui::GetStyle().Alpha;
            for (int y = -1; y <= 1; ++y) {
                for (int x = -1; x <= 1; ++x) {
                    const ImVec2 center(0.5f + drift * 0.025f + x * 0.035f,
                                        0.5f + y * 0.035f);
                    draw->AddImageRounded((ImTextureID)menu_theme_texture, m_min, m_max,
                        center - half, center + half, IM_COL32(255, 255, 255, int(50 * alpha)),
                        layout.window_rounding);
                }
            }
            draw->AddRectFilled(m_min, m_max, IM_COL32(6, 8, 14, int(145 * alpha)), layout.window_rounding);
        }
        edraw.rect(m_min, m_max, colors.window_border, layout.window_rounding, 0, layout.border);

        float y = m_min.y;

        const ImColor div = g_glass_frame ? fade(colors.divider, 0.55f)
                                          : ImColor(colors.divider);

        // Header.
        header_bar(ImVec2(m_min.x, y), layout.main_w);
        y += layout.header_h;
        edraw.line(ImVec2(m_min.x, y), ImVec2(m_max.x, y), div, layout.border);

        // Navegacion.
        nav_bar(ImVec2(m_min.x, y), layout.main_w);
        y += layout.tabbar_h;
        edraw.line(ImVec2(m_min.x, y), ImVec2(m_max.x, y), div, layout.border);

        {
            float& tab_alpha = vars.gui.tab_transition_alpha;
            const bool swapping = (shown_tab != vars.gui.active_tab);
            ramp_to(tab_alpha, !swapping);
            if (swapping && tab_alpha <= 0.0f) {
                shown_tab = vars.gui.active_tab;
                g_scroll_reset_next = true;
            }
        }

        ImGui::SetCursorScreenPos(ImVec2(m_min.x, y));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(layout.content_pad, layout.content_pad));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * vars.gui.tab_transition_alpha);
        begin_child("##content", ImVec2(layout.main_w, layout.content_h));
        {
            const float avail = ImGui::GetContentRegionAvail().x;
            const bool single_col = (shown_tab == TAB_GAMES);
            const float col_w = single_col ? avail : (avail - layout.col_gap) * 0.5f;
            // Explicit dual-column layout — SameLine breaks after begin_group's SetCursorScreenPos.
            const ImVec2 col0 = ImGui::GetCursorScreenPos();
            ImGui::BeginGroup();
            panel_left(col_w, layout.content_h);
            ImGui::EndGroup();

            if (!single_col) {
                ImGui::SetCursorScreenPos(ImVec2(col0.x + col_w + layout.col_gap, col0.y));
                ImGui::BeginGroup();
                panel_right(col_w, layout.content_h, "Indicators");
                ImGui::EndGroup();
            }

            // Keep scroll height covering the taller column.
            const float bottom = ImMax(ImGui::GetItemRectMax().y, col0.y);
            ImGui::SetCursorScreenPos(ImVec2(col0.x, bottom));
            ImGui::Dummy(ImVec2(1.f, 1.f));
        }
        end_child();
        ImGui::PopStyleVar(2);

        // Footer.
        const float footer_y = m_max.y - layout.footer_h;
        edraw.line(ImVec2(m_min.x, footer_y), ImVec2(m_max.x, footer_y), div, layout.border);
        footer_bar(ImVec2(m_min.x, footer_y), layout.main_w);

        // Panel de preview a la derecha — only when ESP Preview is enabled.
        if (Globals::Visuals::Esp_Preview_Enabled) {
            ImGui::SetCursorScreenPos(ImVec2(m_max.x + layout.panel_gap, m_min.y));
            panel_preview(layout.preview_w, layout.preview_h);
            Globals::Visuals::Esp_Preview_Embedded = true;
        } else {
            Globals::Visuals::Esp_Preview_Embedded = false;
        }
    }

    // ──────────────────────────────────────────────────────────────────────────
    // Sub-pestañas
    // ──────────────────────────────────────────────────────────────────────────
    static int g_shown_subtab[TAB_COUNT] = {};

    static int subtab_begin() {
        int&   shown = g_shown_subtab[shown_tab];
        const int want = vars.gui.active_subtab[shown_tab];
        float& a = vars.gui.subtab_transition_alpha;

        const bool swapping = (shown != want);
        ramp_to(a, !swapping);
        if (swapping && a <= 0.0f) shown = want;

        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * a);
        return shown;
    }
    static void subtab_end() { ImGui::PopStyleVar(); }

    // ──────────────────────────────────────────────────────────────────────────
    // Columna izquierda
    // ──────────────────────────────────────────────────────────────────────────
    void panel_left(float width, float height) {
        (void)height;
        int& sub = vars.gui.active_subtab[shown_tab];

        // Aimbot hosts Silent + Trigger as mini-tabs.
        if (shown_tab == 0) {
            static const char* aim_subs[] = { "Aimbot", "Silent", "Trigger" };
            begin_group("##aim_subs", width);
            group_tabs("##aim_subtabs", aim_subs, IM_ARRAYSIZE(aim_subs), &sub);
            end_group();
        } else if (shown_tab == TAB_GAMES) {
            static const char* game_subs[] = { "Arsenal", "CB", "Rivals", "Blade", "Blox", "MM2" };
            begin_group("##game_subs", width);
            group_tabs("##game_subtabs", game_subs, IM_ARRAYSIZE(game_subs), &sub);
            end_group();
        }

        const int mod_tab = ui_to_module_tab(shown_tab, sub);
        module_panel(mod_tab, 0, sub, width);
    }

    void panel_right(float width, float height, const char* title) {
        (void)height;
        (void)title;
        // Games is a single column.
        if (shown_tab == TAB_GAMES)
            return;
        const int sub = vars.gui.active_subtab[shown_tab];
        const int mod_tab = ui_to_module_tab(shown_tab, sub);
        module_panel(mod_tab, 1, sub, width);
    }

    void panel_preview(float width, float height) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 p_min = ImGui::GetCursorScreenPos();
        const ImVec2 p_max(p_min.x + width, p_min.y + height);

        edraw.shadow_rect(p_min, p_max, ImColor(0, 0, 0, 255), layout.shadow, layout.window_rounding);
        if (!glass_pane(dl, p_min, p_max, layout.window_rounding,
                        colors.background, ImGui::GetStyle().Alpha))
            edraw.rect_filled(p_min, p_max, colors.background, layout.window_rounding);
        edraw.rect(p_min, p_max, colors.window_border, layout.window_rounding, 0, layout.border);

        ImFont* f12 = fnt(efonts.inter.Text12);
        ImFont* fb12 = fnt(efonts.inter.Bold12);
        ImFont* f10 = fnt(efonts.inter.Text10);

        const float pad = dpi(16.f);
        const float head_y = p_min.y + layout.header_h * 0.5f;
        float x = p_min.x + pad;
        const ImVec2 t1 = measure(fb12, "ESP");
        draw_text(fb12, ImVec2(x, head_y - t1.y * 0.5f), colors.accent, "ESP");
        x += t1.x + pad;
        const ImVec2 t2 = measure(f12, "Preview");
        draw_text(f12, ImVec2(x, head_y - t2.y * 0.5f), colors.text_sec, "Preview");

        const float div_y = p_min.y + layout.header_h;
        edraw.line(ImVec2(p_min.x, div_y), ImVec2(p_max.x, div_y), colors.divider, layout.border);

        const float inner = dpi(12.f);
        const ImVec2 r_min(p_min.x + inner, div_y + inner);
        const ImVec2 r_max(p_max.x - inner, p_max.y - inner - dpi(22.f));
        edraw.rect_filled(r_min, r_max, ImColor(8, 9, 12, 255), layout.control_rounding);

        Globals::Visuals::Esp_Preview_Mode = 1;
        JewsploitBridge::SyncDeviceFromChronic();
        JewsploitBridge::SyncVisualSettingsFromChronic();

        ImGui::SetCursorScreenPos(r_min);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
        ImGui::BeginChild("##egui_arsenal_esp", ImVec2(r_max.x - r_min.x, r_max.y - r_min.y), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
        ArsenalEspPreview::RenderImGui(g_pd3dDevice, g_pd3dDeviceContext);
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();

        char fps[32];
        snprintf(fps, sizeof(fps), "fps %d", (int)ImGui::GetIO().Framerate);
        draw_text(f10, ImVec2(r_min.x, r_max.y + dpi(4.f)), colors.text_muted, fps);
        ImGui::SetCursorScreenPos(p_min);
        ImGui::Dummy(ImVec2(width, height));
    }

    void push_font_stretch() { ImGui::SetWindowFontScale(font_stretch()); }

    // ──────────────────────────────────────────────────────────────────────────
    // Scroll suave + barra propia
    // ──────────────────────────────────────────────────────────────────────────

    static void scroll_wheel_update() {
        ImGuiWindow* w = ImGui::GetCurrentWindow();
        ImGuiStorage* st = ImGui::GetStateStorage();
        const ImGuiID k_target = w->GetID("##egui_sc_target");
        const ImGuiID k_drag   = w->GetID("##egui_sc_drag");
        const ImGuiID k_snap   = w->GetID("##egui_sc_snap");

        const float max_y = ImMax(0.0f, w->ScrollMax.y);
        float target = st->GetFloat(k_target, w->Scroll.y);

        if (g_scroll_reset_next) {
            g_scroll_reset_next = false;
            target = 0.0f;
            st->SetBool(k_snap, true);
        }

        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
            const float wheel = ImGui::GetIO().MouseWheel;
            if (wheel != 0.0f)
                target -= wheel * ImGui::GetFontSize() * 8.0f; // snappier wheel steps
        }
        target = ImClamp(target, 0.0f, max_y);

        const bool dragging = st->GetBool(k_drag, false);
        const bool snap = st->GetBool(k_snap, false);
        st->SetBool(k_snap, false);
        // Instant while dragging; otherwise catch up fast so scroll doesn't feel gluey.
        const float speed = (dragging || snap) ? 1e9f : 42.0f;

        float cur = w->Scroll.y;
        if (ImFabs(cur - target) > 0.05f) {
            cur = ImLerp(cur, target, ImClamp(ImGui::GetIO().DeltaTime * speed, 0.0f, 1.0f));
            if (ImFabs(cur - target) < 0.5f) cur = target;
            ImGui::SetScrollY(cur);
        }
        st->SetFloat(k_target, target);
    }

    static void scroll_bar_draw() {
        ImGuiWindow* w = ImGui::GetCurrentWindow();
        ImGuiStorage* st = ImGui::GetStateStorage();
        const ImGuiID k_target = w->GetID("##egui_sc_target");
        const ImGuiID k_drag   = w->GetID("##egui_sc_drag");

        const float max_y = ImMax(0.0f, w->ScrollMax.y);
        st->SetBool(k_drag, false);
        if (max_y <= 0.0f) return;

        const float view_h = w->Size.y;
        const float track_x = w->Pos.x + w->Size.x - layout.scroll_margin - layout.scroll_w;
        const float track_y0 = w->Pos.y + layout.scroll_margin;
        const float track_y1 = w->Pos.y + view_h - layout.scroll_margin;
        const float track_h = ImMax(track_y1 - track_y0, 1.0f);

        const float thumb_h = ImClamp(track_h * (view_h / (view_h + max_y)), layout.scroll_min, track_h);
        const float thumb_y = track_y0 + (track_h - thumb_h) * ImClamp(w->Scroll.y / max_y, 0.0f, 1.0f);

        const ImVec2 backup_cursor = w->DC.CursorPos;
        const ImVec2 backup_max = w->DC.CursorMaxPos;

        const float grab_w = layout.scroll_w + dpi(6.0f);
        ImGui::SetCursorScreenPos(ImVec2(track_x - dpi(3.0f), track_y0));
        ImGui::InvisibleButton("##scrollbar", ImVec2(grab_w, track_h));

        const bool hovered = ImGui::IsItemHovered();
        const bool held = ImGui::IsItemActive();
        const ImGuiID id = ImGui::GetItemID();
        const ImGuiID k_grab = id ^ 0x5C0117B1u;

        if (ImGui::IsItemActivated()) {
            const float my = ImGui::GetIO().MousePos.y;
            const bool on_thumb = (my >= thumb_y && my <= thumb_y + thumb_h);
            st->SetFloat(k_grab, on_thumb ? (my - thumb_y) : thumb_h * 0.5f);
        }
        if (held) {
            const float grab = st->GetFloat(k_grab, thumb_h * 0.5f);
            const float ty = ImGui::GetIO().MousePos.y - grab;
            const float rel = ImClamp((ty - track_y0) / ImMax(track_h - thumb_h, 1.0f), 0.0f, 1.0f);
            st->SetFloat(k_target, rel * max_y);
            st->SetBool(k_drag, true);
        }

        w->DC.CursorPos = backup_cursor;
        w->DC.CursorMaxPos = backup_max;

        const float hv = anim(anim_hover(id), (hovered || held) ? 1.0f : 0.0f);
        const float r_track = layout.scroll_w * 0.5f;

        edraw.rect_filled(ImVec2(track_x, track_y0), ImVec2(track_x + layout.scroll_w, track_y1),
                          fade(colors.control, 0.35f + 0.45f * hv), r_track);
        edraw.rect_filled(ImVec2(track_x, thumb_y), ImVec2(track_x + layout.scroll_w, thumb_y + thumb_h),
                          ImLerp(colors.scroll, colors.text_muted, hv), r_track);
    }

    void begin_child(const char* name, const ImVec2& size) {
        ImGui::BeginChild(name, size, false,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysUseWindowPadding |
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        push_font_stretch();
        scroll_wheel_update();
    }

    void end_child() {
        scroll_bar_draw();
        ImGui::EndChild();
    }

} // namespace egui
