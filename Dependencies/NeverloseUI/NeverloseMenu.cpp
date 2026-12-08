#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "NeverloseMenu.h"
#include "../../resource.h"

#include "gui.hpp"
#include "discord.h"
#include "hashes.hpp"
#include "blur.hpp"
#include "bytes.hpp"
#include "shader_bg.hpp"
#include "spotify.hpp"
#include "gifbg.hpp"
#include "spotify_theme.hpp"
#include "notification.hpp"

#include "gui.h"
#include "Globals.hxx"
#include "Core/Graphics/Graphics.h"
#include "Core/Features/Cheats/Skybox/Skybox.h"
#include "imgui_impl_dx11.h"

#include "Core/Config.h"
#include "Core/Features/Cache/Cache.h"
#include "Core/Features/PlayerList/AvatarCache.h"
#include "Core/Features/Cheats/MM2/MM2.h"
#include "Core/Features/Cheats/BladeBall/BladeBall.h"
#include "Core/Features/Cheats/RapidFire/RapidFire.h"
#include "Core/Features/Cheats/Arsenal/Arsenal.h"
#include "Core/Features/Cheats/CounterBlox/CounterBlox.h"
#include "Core/Features/Cheats/Rivals/Rivals.h"
#include "Core/Features/Cheats/Bloxstrike/Bloxstrike.h"
#include "Core/Features/Cheats/Rivals/SkinChanger/RivalsSkinChangerUI.h"
#include "Core/Features/Cheats/SkinChanger/SkinChanger.h"

#include <Windows.h>
#include <shellapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")

// Shader headers and spotify.cpp reach these by extern. The overlay owns the
// objects; this translation unit only publishes the pointers.
ID3D11Device*              g_pd3dDevice = nullptr;
ID3D11DeviceContext*       g_pd3dDeviceContext = nullptr;
ID3D11RenderTargetView*    g_mainRenderTargetView = nullptr;
IDXGISwapChain*            g_pSwapChain = nullptr;
UINT                       g_ResizeWidth = 0;
UINT                       g_ResizeHeight = 0;

namespace {

std::string g_font_dir;
bool        g_inited = false;
bool        g_services = false;
bool        g_style_ready = false;
bool        g_textures_tried = false;
float       g_built_scale = -1.f;
ImFont*     g_ui_font = nullptr;
ImGuiStyle  g_module_style{};
ImGuiStyle  g_menu_base{};

ID3D11ShaderResourceView* g_avatar = nullptr;
ID3D11ShaderResourceView* g_bg = nullptr;
ID3D11ShaderResourceView* g_brand_logo = nullptr;
int g_brand_logo_w = 0;
int g_brand_logo_h = 0;
ID3D11RenderTargetView*   g_held_rtv = nullptr;
Microsoft::WRL::ComPtr<IWICImagingFactory> g_wic;

struct ColorLink {
    float*      src = nullptr;
    color_value value{};
};
std::vector<std::unique_ptr<ColorLink>> g_colors;

std::string FontFile(const char* name)
{
    if (!name || !name[0])
        return {};
    if ((name[0] && name[1] == ':') || name[0] == '\\' || name[0] == '/')
        return name;
    std::string dir = g_font_dir;
    if (dir.empty())
        return name;
    const char last = dir.back();
    if (last != '\\' && last != '/')
        dir.push_back('\\');
    return dir + name;
}

bool FontExists(const char* path)
{
    return path && path[0] && ::GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

static bool LoadRcData(WORD id, const void** out_data, DWORD* out_size)
{
    if (out_data)
        *out_data = nullptr;
    if (out_size)
        *out_size = 0;
    if (!id)
        return false;
    const HMODULE mod = ::GetModuleHandleA(nullptr);
    const HRSRC res = ::FindResourceA(mod, MAKEINTRESOURCEA(id), RT_RCDATA);
    if (!res)
        return false;
    const HGLOBAL glob = ::LoadResource(mod, res);
    if (!glob)
        return false;
    const void* data = ::LockResource(glob);
    const DWORD size = ::SizeofResource(mod, res);
    if (!data || !size)
        return false;
    if (out_data)
        *out_data = data;
    if (out_size)
        *out_size = size;
    return true;
}

static WORD EmbeddedFontResourceId(const char* file)
{
    if (!file || !file[0])
        return 0;
    struct Entry {
        const char* name;
        WORD id;
    };
    static const Entry kMap[] = {
        { "Inter-Medium.ttf", IDR_NL_INTER_MED },
        { "Inter-SemiBold.ttf", IDR_FONT_SEMI },
        { "fa-solid-900.ttf", IDR_NL_FA_SOLID },
        { "fa-brands-400.ttf", IDR_NL_FA_BRANDS },
        { "SpaceGrotesk-SemiBold.ttf", IDR_NL_SPACE_GROTESK },
        { "MuseoSansCyrl-700.ttf", IDR_NL_MUSEO },
        { "SSTBold.TTF", IDR_NL_SST_BOLD },
        { "SSTBold.ttf", IDR_NL_SST_BOLD },
    };
    for (const Entry& e : kMap) {
        if (_stricmp(e.name, file) == 0)
            return e.id;
    }
    return 0;
}

static ImFont* AddFontFromEmbedded(ImGuiIO& io, WORD id, float size, const ImFontConfig& cfg,
    const ImWchar* ranges)
{
    const void* data = nullptr;
    DWORD bytes = 0;
    if (!LoadRcData(id, &data, &bytes) || !data || !bytes)
        return nullptr;
    ImFontConfig local = cfg;
    local.FontDataOwnedByAtlas = true;
    return io.Fonts->AddFontFromMemoryTTF(const_cast<void*>(data), static_cast<int>(bytes), size,
        &local, ranges);
}

ImFont* AddFontFile(ImGuiIO& io, const char* file, float size, const ImFontConfig& cfg, const ImWchar* ranges)
{
    ImFontConfig local = cfg;
    const std::string path = FontFile(file);
    if (FontExists(path.c_str())) {
        if (ImFont* added = io.Fonts->AddFontFromFileTTF(path.c_str(), size, &local, ranges))
            return added;
    }
    if (const WORD rc = EmbeddedFontResourceId(file)) {
        if (ImFont* added = AddFontFromEmbedded(io, rc, size, local, ranges))
            return added;
    }
    if (local.MergeMode)
        return nullptr;
    // Last resort: keep glyph index stable (body = [0]) with bundled Inter + icons.
    if (_stricmp(file, "SpaceGrotesk-SemiBold.ttf") != 0)
        return AddFontFromEmbedded(io, IDR_NL_INTER_MED, size, local, ranges);
    return io.Fonts->AddFontDefault(&local);
}

const char* FindRegularFont()
{
    const std::string ping = FontFile("PingFangSC-Regular.ttf");
    const std::string ping_sc = FontFile("PingFang SC Regular.ttf");
    const std::string ping_ttc = FontFile("PingFang.ttc");
    static std::string chosen;
    const char* candidates[] = {
        ping.c_str(),
        ping_sc.c_str(),
        ping_ttc.c_str(),
        "C:\\Windows\\Fonts\\PingFangSC-Regular.ttf",
        "C:\\Windows\\Fonts\\PingFang.ttc",
        "C:\\Windows\\Fonts\\seguisb.ttf"
    };
    for (const char* candidate : candidates) {
        if (FontExists(candidate)) {
            chosen = candidate;
            return chosen.c_str();
        }
    }
    return nullptr;
}

void RebuildFonts(float scale)
{
    if (!ImGui::GetCurrentContext())
        return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui_ImplDX11_InvalidateDeviceObjects();
    io.Fonts->Clear();
    g_ui_font = nullptr;

    ImFontConfig text_config;
    text_config.OversampleH = 3;
    text_config.OversampleV = 2;
    text_config.PixelSnapH = false; // smoother glyphs — PixelSnap made the UI look blocky
    text_config.RasterizerMultiply = 1.05f;
    text_config.FontBuilderFlags |= (1u << 3); // FreeType light hinting when that builder is on

    const ImWchar* text_ranges = io.Fonts->GetGlyphRangesChineseSimplifiedCommon();
    static const ImWchar ui_ranges[] = { 0x0020, 0x00FF, 0x0100, 0x017F, 0x0400, 0x052F, 0 };
    ImFontConfig ui_config = text_config;
    ui_config.OversampleH = 3;
    ui_config.OversampleV = 2;
    ui_config.RasterizerMultiply = 1.05f;

    const char* regular_font = FindRegularFont();
    AddFontFile(io, "Inter-Medium.ttf", 15.0f * scale, ui_config, ui_ranges);
    if (regular_font) {
        ImFontConfig pingfang_config;
        pingfang_config.MergeMode = true;
        pingfang_config.OversampleH = 3;
        pingfang_config.OversampleV = 2;
        pingfang_config.PixelSnapH = false;
        pingfang_config.RasterizerMultiply = 1.1f;
        pingfang_config.FontBuilderFlags |= (1u << 3);
        io.Fonts->AddFontFromFileTTF(regular_font, 15.0f * scale, &pingfang_config, text_ranges);
    }

    static const ImWchar icon_ranges[] = { ICON_MIN_FA, ICON_MAX_FA, 0 };
    static const ImWchar brand_ranges[] = { 0xf392, 0xf392, 0 };
    ImFontConfig icons_config;
    icons_config.MergeMode = true;
    icons_config.PixelSnapH = false;
    AddFontFile(io, "fa-solid-900.ttf", 14.0f * scale, icons_config, icon_ranges);
    AddFontFile(io, "fa-brands-400.ttf", 14.0f * scale, icons_config, brand_ranges);

    AddFontFile(io, "SSTBold.TTF", 30.0f * scale, text_config, ui_ranges);
    if (regular_font) {
        ImFontConfig pingfang_config;
        pingfang_config.MergeMode = true;
        pingfang_config.OversampleH = 3;
        pingfang_config.OversampleV = 2;
        pingfang_config.PixelSnapH = false;
        pingfang_config.RasterizerMultiply = 1.1f;
        io.Fonts->AddFontFromFileTTF(regular_font, 30.0f * scale, &pingfang_config, text_ranges);
    }

    ImFontConfig hexsync_config;
    hexsync_config.OversampleH = 3;
    hexsync_config.OversampleV = 2;
    hexsync_config.PixelSnapH = false;
    if (!AddFontFile(io, "SpaceGrotesk-SemiBold.ttf", 40.0f * scale, hexsync_config, nullptr))
        io.Fonts->AddFontDefault();

    AddFontFile(io, "Inter-Medium.ttf", 17.0f * scale, text_config, ui_ranges);
    AddFontFile(io, "Inter-SemiBold.ttf", 17.0f * scale, text_config, ui_ranges);
    AddFontFile(io, "MuseoSansCyrl-700.ttf", 17.0f * scale, text_config, ui_ranges);
    AddFontFile(io, "Inter-SemiBold.ttf", 12.5f * scale, text_config, ui_ranges);

    ImFontConfig caption_config = ui_config;
    AddFontFile(io, "Inter-Medium.ttf", 13.0f * scale, caption_config, ui_ranges);
    ImFontConfig caption_icons = icons_config;
    AddFontFile(io, "fa-solid-900.ttf", 13.0f * scale, caption_icons, icon_ranges);

    ImFontConfig lyrics_big = text_config;
    AddFontFile(io, "Inter-SemiBold.ttf", 22.0f * scale, lyrics_big, ui_ranges);
    ImFontConfig lyrics_small = text_config;
    AddFontFile(io, "Inter-Medium.ttf", 17.0f * scale, lyrics_small, ui_ranges);

    // Sidebar wordmark ("module") — Museo Sans / Inter SemiBold (smooth, not blocky).
    // Keep this pointer — ui::initialize_fonts() appends more fonts afterward.
    ImFontConfig brand_cfg = text_config;
    brand_cfg.OversampleH = 3;
    brand_cfg.OversampleV = 2;
    brand_cfg.PixelSnapH = false;
    brand_cfg.RasterizerMultiply = 1.1f;
    ImFont* brand_font = AddFontFile(io, "MuseoSansCyrl-700.ttf", 24.0f * scale, brand_cfg, ui_ranges);
    if (!brand_font)
        brand_font = AddFontFile(io, "Inter-SemiBold.ttf", 24.0f * scale, brand_cfg, ui_ranges);
    if (!brand_font)
        brand_font = AddFontFile(io, "SpaceGrotesk-SemiBold.ttf", 24.0f * scale, brand_cfg, ui_ranges);

    ui::initialize_fonts();
    io.Fonts->Build();
    ImGui_ImplDX11_CreateDeviceObjects();

    g_ui_font = io.Fonts->Fonts.empty() ? nullptr : io.Fonts->Fonts[0];
    if (g_ui_font)
        io.FontDefault = g_ui_font;
    Tahoma_BoldXP = font.spacegrotesk_medium[1] ? font.spacegrotesk_medium[1] : g_ui_font;
    gui.wordmark_font = brand_font;
    g_built_scale = scale;
}

void EnsureFonts()
{
    if (!g_inited || !ImGui::GetCurrentContext())
        return;
    ImGuiIO& io = ImGui::GetIO();
    const bool current = g_ui_font
        && io.Fonts->Fonts.Size > 8
        && io.Fonts->Fonts[0] == g_ui_font
        && fabsf(g_built_scale - gui.m_scale) < 0.001f;
    if (!current)
        RebuildFonts(gui.m_scale);
}

void ApplyStyle(bool menu_open)
{
    if (!g_style_ready || !ImGui::GetCurrentContext())
        return;
    ImGuiIO& io = ImGui::GetIO();
    if (menu_open) {
        ImGui::GetStyle() = g_menu_base;
        ImGui::GetStyle().ScaleAllSizes(gui.m_scale);
        gui.apply_style_colors();
        if (g_ui_font)
            io.FontDefault = g_ui_font;
    } else {
        ImGui::GetStyle() = g_module_style;
        if (font.spacegrotesk_medium[1])
            io.FontDefault = font.spacegrotesk_medium[1];
        else if (g_ui_font)
            io.FontDefault = g_ui_font;
    }
}

void CaptureRenderTarget()
{
    g_mainRenderTargetView = nullptr;
    if (!g_pd3dDeviceContext)
        return;
    ID3D11RenderTargetView* rtv = nullptr;
    g_pd3dDeviceContext->OMGetRenderTargets(1, &rtv, nullptr);
    if (g_held_rtv == rtv) {
        if (rtv)
            rtv->Release();
    } else {
        if (g_held_rtv)
            g_held_rtv->Release();
        g_held_rtv = rtv;
    }
    g_mainRenderTargetView = g_held_rtv;
}

void ReleaseRenderTarget()
{
    if (g_held_rtv) {
        g_held_rtv->Release();
        g_held_rtv = nullptr;
    }
    g_mainRenderTargetView = nullptr;
}

bool EnsureWIC()
{
    if (g_wic)
        return true;
    const HRESULT hr = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (hr == RPC_E_CHANGED_MODE)
        ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    return SUCCEEDED(::CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(g_wic.ReleaseAndGetAddressOf())));
}

bool CreateTextureFromDecoder(IWICBitmapDecoder* decoder, ID3D11ShaderResourceView** out)
{
    using Microsoft::WRL::ComPtr;
    if (!decoder || !out || !g_pd3dDevice || !g_pd3dDeviceContext)
        return false;

    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.GetAddressOf())))
        return false;

    ComPtr<IWICFormatConverter> converter;
    if (FAILED(g_wic->CreateFormatConverter(converter.GetAddressOf())))
        return false;
    if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
        return false;

    UINT w = 0, h = 0;
    if (FAILED(converter->GetSize(&w, &h)) || w == 0 || h == 0)
        return false;

    std::vector<unsigned char> pixels((size_t)w * h * 4);
    if (FAILED(converter->CopyPixels(nullptr, w * 4, (UINT)pixels.size(), pixels.data())))
        return false;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 0;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(g_pd3dDevice->CreateTexture2D(&desc, nullptr, tex.GetAddressOf())))
        return false;
    g_pd3dDeviceContext->UpdateSubresource(tex.Get(), 0, nullptr, pixels.data(), w * 4, 0);
    if (FAILED(g_pd3dDevice->CreateShaderResourceView(tex.Get(), nullptr, out)))
        return false;
    g_pd3dDeviceContext->GenerateMips(*out);
    return true;
}

std::wstring Widen(const std::string& text)
{
    if (text.empty())
        return {};
    const int size = ::MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
    if (size <= 0)
        return {};
    std::wstring wide(size, L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), wide.data(), size);
    return wide;
}

color_value* link_color(float* src)
{
    if (!src)
        return nullptr;
    for (auto& link : g_colors)
        if (link->src == src)
            return &link->value;
    auto link = std::make_unique<ColorLink>();
    link->src = src;
    link->value.a = ImVec4(src[0], src[1], src[2], src[3]);
    color_value* out = &link->value;
    g_colors.push_back(std::move(link));
    return out;
}

void pull_colors()
{
    for (auto& link : g_colors) {
        float* src = link->src;
        link->value.a = ImVec4(src[0], src[1], src[2], src[3]);
    }
}

void push_colors()
{
    for (auto& link : g_colors) {
        float* src = link->src;
        src[0] = link->value.a.x;
        src[1] = link->value.a.y;
        src[2] = link->value.a.z;
        src[3] = link->value.a.w;
    }
}

void clamp_i(int* value, int lo, int hi)
{
    if (!value)
        return;
    if (*value < lo) *value = lo;
    if (*value > hi) *value = hi;
}

void row_float(const char* label, float* value, float mn, float mx, const char* fmt)
{
    gui.row_begin();
    ImGui::SliderFloat(label, value, mn, mx, fmt);
    gui.info_tooltip(label, "Drag to adjust this value.");
}

void row_int(const char* label, int* value, int mn, int mx, const char* fmt)
{
    gui.row_begin();
    ImGui::SliderInt(label, value, mn, mx, fmt);
    gui.info_tooltip(label, "Drag to adjust this value.");
}


void row_combo(const char* label, int* value, const char* const* items, int count)
{
    gui.row_begin();
    ImGui::Combo(label, value, items, count);
    gui.info_tooltip(label, "Select one item from the list.");
}

void row_text(const char* label, char* buf, int buf_size)
{
    if (!buf || buf_size <= 0)
        return;
    gui.row_begin();
    ImGui::InputText(label, buf, (size_t)buf_size);
    gui.info_tooltip(label, "Type a value for this field.");
}

bool row_button(const char* label, const char* tip)
{
    gui.row_begin();
    const bool pressed = ImGui::Button(label, ImVec2(ImMax(80.f, gui.grid_width() - 20.f * gui.m_scale), 28.f * gui.m_scale));
    if (tip && tip[0])
        gui.info_tooltip(label, tip);
    return pressed;
}

static int& awaiting_key()
{
    static int id = -1;
    return id;
}

static const char* vk_name(int vk)
{
    if (vk <= 0)
        return "None";
    switch (vk) {
    case VK_LBUTTON: return "Mouse 1";
    case VK_RBUTTON: return "Mouse 2";
    case VK_MBUTTON: return "Mouse 3";
    case VK_XBUTTON1: return "Mouse 4";
    case VK_XBUTTON2: return "Mouse 5";
    case VK_BACK: return "Backspace";
    case VK_TAB: return "Tab";
    case VK_RETURN: return "Enter";
    case VK_SHIFT: return "Shift";
    case VK_CONTROL: return "Ctrl";
    case VK_MENU: return "Alt";
    case VK_PAUSE: return "Pause";
    case VK_CAPITAL: return "Caps";
    case VK_ESCAPE: return "Escape";
    case VK_SPACE: return "Space";
    case VK_PRIOR: return "Page Up";
    case VK_NEXT: return "Page Down";
    case VK_END: return "End";
    case VK_HOME: return "Home";
    case VK_LEFT: return "Left";
    case VK_UP: return "Up";
    case VK_RIGHT: return "Right";
    case VK_DOWN: return "Down";
    case VK_INSERT: return "Insert";
    case VK_DELETE: return "Delete";
    case VK_LSHIFT: return "LShift";
    case VK_RSHIFT: return "RShift";
    case VK_LCONTROL: return "LCtrl";
    case VK_RCONTROL: return "RCtrl";
    case VK_LMENU: return "LAlt";
    case VK_RMENU: return "RAlt";
    case VK_LWIN: return "LWin";
    case VK_RWIN: return "RWin";
    default: break;
    }
    static char buf[16];
    if (vk >= '0' && vk <= '9') {
        buf[0] = (char)vk;
        buf[1] = '\0';
        return buf;
    }
    if (vk >= 'A' && vk <= 'Z') {
        buf[0] = (char)vk;
        buf[1] = '\0';
        return buf;
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        ImFormatString(buf, IM_ARRAYSIZE(buf), "F%d", vk - VK_F1 + 1);
        return buf;
    }
    ImFormatString(buf, IM_ARRAYSIZE(buf), "Key %d", vk);
    return buf;
}

// Stored mode ints keep their existing meaning per feature.
enum class KbModeOrder : int {
    ToggleHoldAlways = 0, // 0 Toggle, 1 Hold, 2 Always
    HoldToggleAlways = 1, // 0 Hold, 1 Toggle, 2 Always
    HoldToggle = 2,       // 0 Hold, 1 Toggle
    AlwaysToggleHold = 3  // 0 Always, 1 Toggle, 2 Hold
};

// Left-click binds a key. Right-click opens a Neverlose-style checkmark mode card.
static bool row_keybind(const char* label, int* key, int* mode = nullptr,
    KbModeOrder order = KbModeOrder::ToggleHoldAlways)
{
    if (!label || !key)
        return false;
    gui.row_begin();

    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems)
        return false;

    const float scale = gui.m_scale;
    const float avail = ImMax(1.f, ImGui::GetContentRegionAvail().x);
    const float row_h = ImMax(19.f * scale, ImGui::GetFontSize()) + ImGui::GetStyle().FramePadding.y * 2.f;
    const ImVec2 origin = window->DC.CursorPos;
    const ImRect row(origin, origin + ImVec2(avail, row_h));
    const ImGuiID uid = window->GetID(label);
    const bool awaiting = awaiting_key() == (int)uid;

    char popup_id[96];
    ImFormatString(popup_id, IM_ARRAYSIZE(popup_id), "##kbmode_%08X", (unsigned)uid);

    char caption[48];
    ImFormatString(caption, IM_ARRAYSIZE(caption), "%s", awaiting ? "..." : vk_name(*key));
    const ImVec2 cap = ImGui::CalcTextSize(caption);
    const float btn_w = ImClamp(cap.x + 18.f * scale, 68.f * scale, 148.f * scale);
    const ImRect button(ImVec2(row.Max.x - btn_w, row.Min.y + 1.f * scale), ImVec2(row.Max.x, row.Max.y - 1.f * scale));

    ImGui::ItemSize(row);
    if (!ImGui::ItemAdd(row, uid))
        return false;

    bool hovered = false;
    const bool pressed = ImGui::ButtonBehavior(button, uid, &hovered, nullptr);
    // Right-click opens the mode menu only when not capturing. During capture it
    // is a valid Mouse 2 bind.
    const bool right_clicked = mode && hovered && !awaiting &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Right);

    ImDrawList* draw = window->DrawList;
    const float text_y = row.Min.y + (row_h - ImGui::GetFontSize()) * 0.5f;
    draw->AddText(ImVec2(row.Min.x, text_y), gui.text.to_im_color(), label);
    const ImU32 bg = (awaiting || hovered) ? gui.frame_active.to_im_color() : gui.frame_inactive.to_im_color();
    draw->AddRectFilled(button.Min, button.Max, bg, 4.f * scale);
    draw->AddRect(button.Min, button.Max, gui.border.to_im_color(), 4.f * scale);
    draw->AddText(ImVec2(button.Min.x + (button.GetWidth() - cap.x) * 0.5f,
                         button.Min.y + (button.GetHeight() - cap.y) * 0.5f),
                  awaiting ? gui.accent_color.to_im_color() : gui.text.to_im_color(), caption);

    static int armed_id = -2;
    static bool key_prev[256] = {};
    bool changed = false;
    if (pressed && !awaiting) {
        awaiting_key() = (int)uid;
        armed_id = -2;
    }

    if (mode) {
        const char* labels[3] = {};
        int count = 0;
        switch (order) {
        case KbModeOrder::HoldToggleAlways:
            labels[0] = "Hold"; labels[1] = "Toggle"; labels[2] = "Always";
            count = 3;
            break;
        case KbModeOrder::HoldToggle:
            labels[0] = "Hold"; labels[1] = "Toggle";
            count = 2;
            break;
        case KbModeOrder::AlwaysToggleHold:
            labels[0] = "Always"; labels[1] = "Toggle"; labels[2] = "Hold";
            count = 3;
            break;
        case KbModeOrder::ToggleHoldAlways:
        default:
            labels[0] = "Toggle"; labels[1] = "Hold"; labels[2] = "Always";
            count = 3;
            break;
        }
        clamp_i(mode, 0, count - 1);
        if (right_clicked)
            ImGui::OpenPopup(popup_id);

        // Neverlose-style checkmark choice card near the bind button.
        ImGui::SetNextWindowPos(ImVec2(button.Max.x + 6.f * scale, button.Min.y - 4.f * scale), ImGuiCond_Appearing);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.f * scale, 6.f * scale));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.f, 2.f * scale));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.f * scale);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, gui.popup_bg.to_vec4(0.98f, false));
        ImGui::PushStyleColor(ImGuiCol_Border, gui.border.to_vec4(0.85f, false));
        if (ImGui::BeginPopup(popup_id, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
            float widest = 0.f;
            for (int i = 0; i < count; ++i)
                widest = ImMax(widest, ImGui::CalcTextSize(labels[i]).x);
            const float row_w = ImMax(120.f * scale, widest + 48.f * scale);
            const float row_h_mode = 28.f * scale;
            ImDrawList* pdl = ImGui::GetWindowDrawList();
            for (int i = 0; i < count; ++i) {
                ImGui::PushID(i);
                const ImVec2 pos = ImGui::GetCursorScreenPos();
                const bool selected = (*mode == i);
                if (ImGui::InvisibleButton("##m", ImVec2(row_w, row_h_mode))) {
                    if (*mode != i) {
                        *mode = i;
                        changed = true;
                    }
                    ImGui::CloseCurrentPopup();
                }
                const bool hover = ImGui::IsItemHovered();
                if (hover)
                    pdl->AddRectFilled(pos, pos + ImVec2(row_w, row_h_mode), gui.frame_inactive.to_im_color(0.55f), 6.f * scale);
                const float check_sz = 9.f * scale;
                if (selected)
                    ImGui::RenderCheckMark(pdl, pos + ImVec2(10.f * scale, (row_h_mode - check_sz) * 0.5f),
                        gui.text.to_im_color(), check_sz);
                const ImVec2 tsz = ImGui::CalcTextSize(labels[i]);
                pdl->AddText(ImVec2(pos.x + (selected ? 28.f : 12.f) * scale,
                                    pos.y + (row_h_mode - tsz.y) * 0.5f),
                    selected ? gui.text.to_im_color() : gui.text_disabled.to_im_color(), labels[i]);
                ImGui::PopID();
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
    }

    if (awaiting_key() == (int)uid && !ImGui::GetIO().WantTextInput) {
        if (armed_id != (int)uid) {
            // Arm after the click that opened capture so that click is not
            // immediately assigned as Mouse 1.
            armed_id = (int)uid;
            for (int vk = 1; vk <= 254; ++vk)
                key_prev[vk] = (::GetAsyncKeyState(vk) & 0x8000) != 0;
        } else {
            const bool escape_down = (::GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
            if (escape_down && !key_prev[VK_ESCAPE]) {
                *key = 0;
                awaiting_key() = -1;
                armed_id = -2;
                changed = true;
            } else {
                for (int vk = 1; vk <= 254; ++vk) {
                    const bool down = (::GetAsyncKeyState(vk) & 0x8000) != 0;
                    const bool pressed_now = down && !key_prev[vk];
                    key_prev[vk] = down;
                    if (!pressed_now || vk == VK_ESCAPE)
                        continue;
                    *key = vk; // includes Mouse 1..5 (VK 1..6)
                    awaiting_key() = -1;
                    armed_id = -2;
                    changed = true;
                    break;
                }
            }
        }
    }

    gui.info_tooltip(label, mode
        ? "Left-click to bind. Right-click for Toggle/Hold/Always."
        : "Click, then press a key. Escape clears the bind.");
    return changed;
}

static bool pl_valid_pos(const SDK::Vector3& p)
{
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
        return false;
    return !(p.x == 0.f && p.y == 0.f && p.z == 0.f);
}

static SDK::Vector3 pl_read_pos(std::uintptr_t part_addr)
{
    SDK::Vector3 pos{};
    if (!part_addr)
        return pos;
    SDK::Part part(part_addr);
    pos = part.Get_PartPosition();
    if (!pl_valid_pos(pos))
        pos = part.Get_Position();
    return pos;
}

static void pl_teleport(const SDK::Player& target)
{
    if (!Driver || !Driver->Get_Handle())
        return;
    const std::uintptr_t hrp = Globals::LocalPlayer.HumanoidRootPart.Address;
    if (!hrp)
        return;

    SDK::Vector3 pos = pl_read_pos(target.HumanoidRootPart.Address);
    if (!pl_valid_pos(pos))
        pos = pl_read_pos(target.UpperTorso.Address ? target.UpperTorso.Address : target.Torso.Address);
    if (!pl_valid_pos(pos))
        pos = pl_read_pos(target.Head.Address);
    if (!pl_valid_pos(pos))
        return;

    const SDK::Vector3 dst{ pos.x, pos.y + 3.f, pos.z };
    std::thread([hrp, dst]() {
        const std::uint64_t prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
        if (!prim)
            return;
        const SDK::Vector3 zero{ 0.f, 0.f, 0.f };
        Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
        Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, dst);
    }).detach();
}

static void pl_spectate(std::uint64_t uid)
{
    if (!Driver || !Driver->Get_Handle() || Globals::Camera.Address == 0)
        return;
    const SDK::Camera cam(Globals::Camera.Address);
    if (uid == 0) {
        if (Globals::LocalPlayer.Humanoid.Address)
            cam.Set_Subject(Globals::LocalPlayer.Humanoid.Address);
        return;
    }
    const auto snapshot = Globals::Player_Cache.get();
    if (!snapshot)
        return;
    for (const auto& player : *snapshot) {
        if (Globals::Entity_Key(player) == uid || player.UserID == uid) {
            const std::uintptr_t subject = player.Humanoid.Address ? player.Humanoid.Address : player.Head.Address;
            if (subject)
                cam.Set_Subject(subject);
            break;
        }
    }
}

void DrawAmbience(bool& ambience_open)
{
    static int  map_sel = 0;
    static bool fx[11] = {};
    static color_value fx_cols[11] = {
        { ImVec4(0.66f, 0.62f, 0.86f, 1.f) }, { ImVec4(1.00f, 1.00f, 1.00f, 1.f) },
        { ImVec4(0.85f, 0.85f, 0.88f, 1.f) }, { ImVec4(0.88f, 0.88f, 0.92f, 1.f) },
        { ImVec4(1.00f, 1.00f, 1.00f, 1.f) }, { ImVec4(0.80f, 0.84f, 0.92f, 1.f) },
        { ImVec4(0.90f, 0.90f, 0.95f, 1.f) }, { ImVec4(1.00f, 1.00f, 1.00f, 1.f) },
        { ImVec4(0.86f, 0.88f, 0.95f, 1.f) }, { ImVec4(0.84f, 0.86f, 0.94f, 1.f) },
        { ImVec4(0.82f, 0.86f, 0.96f, 1.f) }
    };
    static int fx_mode[11] = {};
    static bool wind = false, wetness = false, thunder = false, rain = false, snow = false;
    static color_value thunder_c{ ImVec4(0.44f, 0.69f, 1.00f, 1.f) };
    static color_value rain_c{ ImVec4(0.86f, 0.91f, 1.00f, 1.f) };
    static color_value snow_c{ ImVec4(0.95f, 0.95f, 0.97f, 1.f) };
    const char* fx_labels[] = {
        "Nightmode", "Fullbright", "Exposure", "Sunlight", "Sky", "Fog",
        "Bloom", "Vignette", "Local Contrast", "Color Correction", "Depth of Field"
    };
    const bool fx_dots[] = { false, false, true, false, false, false, true, false, true, true, true };
    const char* fx_modes[] = { "Default", "Soft", "Strong" };

    // Seed Ambience toggles from live World settings so this overlay stays in sync.
    fx[0] = Globals::Settings::NightMode_Enabled;
    fx[2] = Globals::Settings::Exposure_Enabled;
    fx[4] = Globals::Settings::Skybox_Enabled;
    fx[5] = Globals::Visuals::Fog;
    rain = Globals::Visuals::Weather && Globals::Visuals::Weather_Mode == 1;
    snow = Globals::Visuals::Weather && Globals::Visuals::Weather_Mode != 1;

    if (!gui.overlay_begin("Ambience", &ambience_open))
        return;

    const float weights[] = { 0.454f, 0.546f };
    gui.begin_grid(2, weights);
    gui.grid_col(0);
    {
        gui.column_title("MAP SELECTION");
        bool dots_clicked = false, add_clicked = false;
        const float col_w = gui.grid_width();
        if (gui.framed_row("Global", map_sel == 0, ICON_FA_ELLIPSIS_H, nullptr, &dots_clicked, col_w))
            map_sel = 0;
        if (gui.framed_row("Main Menu", map_sel == 1, ICON_FA_FILE_IMPORT, "Add", &add_clicked, col_w))
            map_sel = 1;
        if (add_clicked)
            PushNotification(gui.tr("Ambience"), gui.tr("Added the current map"));
    }

    gui.grid_col(1);
    gui.row_spacing = 6.f;
    gui.box_pad_y = 6.f;
    gui.grid_box("EFFECTS", k_auto_height); {
        for (int i = 0; i < IM_ARRAYSIZE(fx_labels); ++i) {
            ImGui::PushID(i);
            gui.row_begin();
            // Nightmode / Exposure / Sky / Fog crash via broken LightingValid offsets.
            const bool crashy = (i == 0 || i == 2 || i == 4 || i == 5);
            if (fx_dots[i]) {
                if (gui.row_options_begin("##fx_opts")) {
                    gui.popup_option(ICON_FA_ADJUST, "Mode", fx_modes, IM_ARRAYSIZE(fx_modes), &fx_mode[i]);
                    gui.popup_separator();
                    gui.popup_section_begin("fx_amount", false); {
                        static int amount[11] = { 50, 50, 50, 50, 50, 50, 50, 50, 50, 50, 50 };
                        ImGui::SliderInt("Amount", &amount[i], 0, 100, "%d");
                    } gui.popup_section_end();
                    gui.row_options_end();
                }
            } else {
                gui.color_picker("##fx_col", &fx_cols[i]);
            }
            ImGui::BeginDisabled(crashy);
            ImGui::Checkbox(fx_labels[i], &fx[i]);
            ImGui::EndDisabled();
            ImGui::PopID();
        }

        if (gui.row_popup("Weather")) {
            gui.popup_section_begin("wx1", true); {
                if (gui.row_options_begin("##wind_opts")) {
                    gui.popup_toggle(ICON_FA_TREE, "Affect Foliage", &wetness);
                    gui.row_options_end();
                }
                ImGui::Checkbox(ICON_FA_WIND " Wind", &wind);
                if (gui.row_options_begin("##wet_opts")) {
                    gui.popup_toggle(ICON_FA_USER, "Players Only", &wetness);
                    gui.row_options_end();
                }
                ImGui::Checkbox(ICON_FA_TINT " Model Wetness", &wetness);
            } gui.popup_section_end();
            gui.popup_section_begin("wx2", true); {
                gui.color_picker("##thunder", &thunder_c);
                ImGui::Checkbox(ICON_FA_BOLT " Thunder", &thunder);
                gui.color_picker("##rain", &rain_c);
                ImGui::Checkbox(ICON_FA_CLOUD_SHOWERS " Rain", &rain);
                gui.color_picker("##snow", &snow_c);
                ImGui::Checkbox(ICON_FA_SNOWFLAKE " Snow", &snow);
            } gui.popup_section_end();
            gui.popup_end();
        }
        if (gui.row_popup("Removals")) {
            gui.popup_section_begin("rm", true); {
                static bool rm[3] = {};
                ImGui::Checkbox("Smoke", &rm[0]);
                ImGui::Checkbox("Flashbang", &rm[1]);
                ImGui::Checkbox("Scope Blur", &rm[2]);
            } gui.popup_section_end();
            gui.popup_end();
        }
    } gui.end_group_box();
    gui.row_spacing = 8.f;
    gui.box_pad_y = 8.f;
    gui.end_grid();
    gui.overlay_end();

    Globals::Settings::NightMode_Enabled = fx[0];
    Globals::Settings::Exposure_Enabled = fx[2];
    Globals::Settings::Skybox_Enabled = fx[4];
    Globals::Visuals::Fog = fx[5];
    if (rain) {
        Globals::Visuals::Weather = true;
        Globals::Visuals::Weather_Mode = 1;
    } else if (snow) {
        Globals::Visuals::Weather = true;
        Globals::Visuals::Weather_Mode = 0;
    } else {
        Globals::Visuals::Weather = false;
    }
}

} // namespace

void gui_open_url(const char* url)
{
    if (!url || !url[0])
        return;
    ::ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL);
}

bool LoadTextureFromMemory(const void* data, size_t size, ID3D11ShaderResourceView** out)
{
    if (!EnsureWIC() || !g_pd3dDevice || !data || size == 0 || !out)
        return false;

    Microsoft::WRL::ComPtr<IWICStream> stream;
    if (FAILED(g_wic->CreateStream(stream.GetAddressOf())))
        return false;
    if (FAILED(stream->InitializeFromMemory((WICInProcPointer)const_cast<void*>(data), (DWORD)size)))
        return false;

    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(g_wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand,
            decoder.GetAddressOf())))
        return false;
    return CreateTextureFromDecoder(decoder.Get(), out);
}

bool LoadTextureFromFile(const wchar_t* path, ID3D11ShaderResourceView** out)
{
    if (!EnsureWIC() || !g_pd3dDevice || !path || !out)
        return false;
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(g_wic->CreateDecoderFromFilename(path, nullptr, GENERIC_READ,
            WICDecodeMetadataCacheOnDemand, decoder.GetAddressOf())))
        return false;
    return CreateTextureFromDecoder(decoder.Get(), out);
}

namespace NeverloseMenu {

void Init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    g_pd3dDevice = device;
    g_pd3dDeviceContext = context;
    blur::device = device;
    blur::context = context;
    g_inited = device != nullptr && context != nullptr;

    if (ImGui::GetCurrentContext() && !g_style_ready) {
        g_module_style = ImGui::GetStyle();
        ImGui::StyleColorsDark();
        gui.apply_theme(c_gui::DarkGlass);
        g_menu_base = ImGui::GetStyle();
        ImGui::GetStyle() = g_module_style;
        g_style_ready = true;
    }

    if (!g_services && g_inited) {
        gui.theme_accent = reinterpret_cast<ImVec4*>(&Globals::Settings::UI_Accent[0]);
        gui.theme_bg = reinterpret_cast<ImVec4*>(&Globals::Settings::UI_Background[0]);
        gui.setting_safe_mode = &Globals::Settings::Safe_Mode;
        gui.setting_esp_scale = &Globals::Visuals::Esp_Scale;
        gui.setting_spotify_theme = Globals::Settings::Spotify_Menu_Theme;
        gui.theme_panel = reinterpret_cast<ImVec4*>(&Globals::Settings::UI_Panel[0]);
        gui.accent_color.r = Globals::Settings::UI_Accent[0];
        gui.accent_color.g = Globals::Settings::UI_Accent[1];
        gui.accent_color.b = Globals::Settings::UI_Accent[2];
        gui.accent_color.a = Globals::Settings::UI_Accent[3];
        if (gui.user_name.empty() || gui.user_name == "kdt255")
            gui.user_name = "Module";
        gui.user_status.clear();
        gui.user_till.clear();
        spotify::start();
        gifbg::start();
        spotify_theme::EnsureDir();
        spotify_theme::StartRemoteSync();
        g_services = true;
    }
}

void SetFontDirectory(const std::string& dir)
{
    g_font_dir = dir;
    g_built_scale = -1.f;
    g_ui_font = nullptr;
}

void PrimeFonts()
{
    EnsureFonts();
}

void OnDeviceReset()
{
    blur::on_device_reset();
    shader_bg::shutdown();
    if (g_avatar) { g_avatar->Release(); g_avatar = nullptr; }
    if (g_bg) { g_bg->Release(); g_bg = nullptr; }
    if (g_brand_logo) { g_brand_logo->Release(); g_brand_logo = nullptr; }
    g_brand_logo_w = 0;
    g_brand_logo_h = 0;
    gui.brand_logo_tex = nullptr;
    gui.brand_logo_w = 0;
    gui.brand_logo_h = 0;
    ReleaseRenderTarget();
    g_textures_tried = false;
    g_ui_font = nullptr;
    g_built_scale = -1.f;
}

void Shutdown()
{
    if (g_services) {
        spotify::stop();
        gifbg::stop();
        discord_stop();
        g_services = false;
    }
    OnDeviceReset();
    blur::shutdown();
    g_wic.Reset();
    g_inited = false;
    g_pd3dDevice = nullptr;
    g_pd3dDeviceContext = nullptr;
    blur::device = nullptr;
    blur::context = nullptr;
}

void BeginFrame(bool menu_open)
{
    if (!g_inited)
        return;
    blur::device = g_pd3dDevice;
    blur::context = g_pd3dDeviceContext;
    EnsureFonts();
    ApplyStyle(menu_open);
}

bool RequestExit()
{
    return gui.request_exit;
}

void Draw(bool menu_open)
{
    if (!g_inited || !ImGui::GetCurrentContext())
        return;

    EnsureFonts();
    ApplyStyle(menu_open);
    if (Graphic && Graphic->Detail)
        g_pSwapChain = Graphic->Detail->SwapChain;
    CaptureRenderTarget();
    blur::device = g_pd3dDevice;
    blur::context = g_pd3dDeviceContext;

    ImGuiIO& io = ImGui::GetIO();

    if (!g_textures_tried && g_pd3dDevice) {
        g_textures_tried = true;
        LoadTextureFromMemory(esliboganet, sizeof esliboganet, &g_avatar);
        const std::wstring background = Widen(FontFile("background.png"));
        if (!background.empty())
            LoadTextureFromFile(background.c_str(), &g_bg);
        // Purple Module wordmark for the sidebar nameplate — never the sparkle.
        // Font dir is assets/fonts/neverlose; logo lives at assets/logo.png.
        std::string brand_a;
        {
            std::string dir = g_font_dir;
            const std::size_t fonts_at = dir.find("fonts");
            if (fonts_at != std::string::npos)
                brand_a = dir.substr(0, fonts_at) + "logo.png";
            else
                brand_a = FontFile("logo.png");
        }
        const std::wstring brand = Widen(brand_a);
        if (!brand.empty() && LoadTextureFromFile(brand.c_str(), &g_brand_logo) && g_brand_logo) {
            Microsoft::WRL::ComPtr<ID3D11Resource> res;
            g_brand_logo->GetResource(res.GetAddressOf());
            Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
            if (res && SUCCEEDED(res.As(&tex)) && tex) {
                D3D11_TEXTURE2D_DESC desc{};
                tex->GetDesc(&desc);
                g_brand_logo_w = static_cast<int>(desc.Width);
                g_brand_logo_h = static_cast<int>(desc.Height);
            }
        }
    }
    gui.brand_logo_tex = g_brand_logo;
    gui.brand_logo_w = g_brand_logo_w;
    gui.brand_logo_h = g_brand_logo_h;

    discord_start();
    if (discord_ready()) {
        const std::string display_name = discord_username();
        if (!display_name.empty())
            gui.user_name = display_name;
        const auto bytes = discord_take_image();
        if (!bytes.empty()) {
            ID3D11ShaderResourceView* updated = nullptr;
            if (LoadTextureFromMemory(bytes.data(), bytes.size(), &updated)) {
                if (g_avatar)
                    g_avatar->Release();
                g_avatar = updated;
            }
        }
    }

    if (!menu_open) {
        // Keep Spotify alive with the menu closed: tick SMTC/GIF, then draw the widget.
        if (gui.spotify_widget || gui.spotify_gif || gui.menu_spotify_background())
            gui.spotify_tick();
        if (gui.spotify_widget)
            gui.spotify_widget_draw();
        DrawNotifications();
        return;
    }

    static bool ambience_open = false;
    static bool visuals_expanded = false;
    static bool utility_expanded = false;
    static std::vector<config_entry> configs;
    static int selected_cfg = 0;
    static bool configs_ready = false;
    if (!configs_ready) {
        std::vector<std::string> names;
        ConfigManager::Refresh(names);
        int stamp = 1;
        for (const std::string& name : names) {
            config_entry entry;
            entry.name = name;
            entry.created = stamp;
            entry.modified = stamp;
            ++stamp;
            configs.push_back(std::move(entry));
        }
        if (configs.empty()) {
            config_entry entry;
            entry.name = "Default";
            entry.created = 1;
            entry.modified = 1;
            configs.push_back(std::move(entry));
            // Create an empty Default file so the folder exists — do not treat it as loaded.
            ConfigManager::EnsureModuleFolders();
            ConfigManager::Save("Default");
        }
        // No preset is active until the user picks one (avoids applying ESP/etc. at open).
        selected_cfg = -1;
        configs_ready = true;
    }

    PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));

    static bool   menu_pos_ready = false;
    static bool   menu_dragging = false;
    static ImVec2 menu_pos, menu_target, menu_grab;
    if (menu_pos_ready) {
        if (menu_dragging) {
            if (io.MouseDown[0])
                menu_target = io.MousePos - menu_grab;
            else
                menu_dragging = false;
            // Follow the cursor the same frame. Lerping here leaves a gap and the window looks cut.
            menu_pos = menu_target;
        } else {
            menu_pos = menu_target;
        }
        ImGui::SetNextWindowPos(menu_pos, ImGuiCond_Always);
    }

    ImGui::SetNextWindowSize(ImVec2(800.f * gui.m_scale, 600.f * gui.m_scale), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20.f * gui.m_scale);
    ImGui::Begin("Module", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
    {
        auto window = GetCurrentWindow();
        auto draw   = window->DrawList;
        auto pos    = window->Pos;
        auto size   = window->Size;
        gui.m_anim = 1.f;
        const float s = gui.m_scale;
        const float side_w = 170.f * s;
        const float top_h = 61.f * s;

        if (g_bg)
            GetBackgroundDrawList()->AddImage((ImTextureID)g_bg, ImVec2(0, 0), io.DisplaySize);

        const float rounding = 20.f * s;
        menu_paint_root_chrome(draw, pos, pos + size, rounding);
        if (gui.menu_spotify_background())
            gui.draw_track_backdrop(draw, pos, pos + size, rounding, 1.f, true, true);
        shader_bg::update(size, pos);
        if (shader_bg::state().enabled)
            shader_bg::draw_into(draw, pos, pos + size, rounding, 1.f);

        gui.name_plate(pos, side_w);

        gui.theme_accent = reinterpret_cast<ImVec4*>(&Globals::Settings::UI_Accent[0]);
        gui.theme_bg = reinterpret_cast<ImVec4*>(&Globals::Settings::UI_Background[0]);
        gui.setting_safe_mode = &Globals::Settings::Safe_Mode;
        gui.setting_esp_scale = &Globals::Visuals::Esp_Scale;
        gui.setting_spotify_theme = Globals::Settings::Spotify_Menu_Theme;
        gui.theme_panel = reinterpret_cast<ImVec4*>(&Globals::Settings::UI_Panel[0]);
        // Keep Globals in sync with the live Neverlose palette so ESP preview / floating
        // cards match Dark, Light, Glass, and custom accent plates.
        {
            auto push4 = [](float* dst, const color_t& c) {
                dst[0] = c.r; dst[1] = c.g; dst[2] = c.b; dst[3] = c.a;
            };
            push4(Globals::Settings::UI_Background, gui.panel_body);
            push4(Globals::Settings::UI_Panel, gui.group_box_bg);
            push4(Globals::Settings::UI_Accent, gui.accent_color);
        }
        if (gui.m_tab == 11)
            gui.m_tab = 12;

        {
            draw->AddLine(window->Pos + ImVec2(185.f * s, top_h - 1.f * s),
                window->Pos + ImVec2(window->Size.x - 15.f * s, top_h), gui.border.to_im_color());
            draw->AddLine(window->Pos + ImVec2(10.f * s, top_h - 1.f * s),
                window->Pos + ImVec2(side_w - 10.f * s, top_h - 1.f * s), gui.border.to_im_color());
            // Profile strip: avatar + name + Till line + chevron.
            gui.user_profile(pos + ImVec2(8.f * s, size.y - 52.f * s),
                pos + ImVec2(164.f * s, size.y - 2.f * s), g_avatar);
        }

        SetCursorPos(ImVec2(10.f * s, 70.f * s));
        BeginChild("##tabs", ImVec2(150.f * s, size.y - 134.f * s), false,
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.f);
        BeginDisabled(ambience_open);

        auto leave_groups = [&](int tab) {
            if (gui.m_tab != tab) {
                gui.m_tab = tab;
                visuals_expanded = false;
                utility_expanded = false;
            }
        };

        gui.group_title("COMBAT");
        if (gui.tab(ICON_FA_CROSSHAIRS, "Aimbot", gui.m_tab == 0) && gui.m_tab != 0)
            leave_groups(0);
        if (gui.tab(ICON_FA_BULLSEYE, "Silent", gui.m_tab == 1) && gui.m_tab != 1)
            leave_groups(1);
        if (gui.tab(ICON_FA_BOLT, "Trigger", gui.m_tab == 2) && gui.m_tab != 2)
            leave_groups(2);

        Spacing(); Spacing(); Spacing();
        gui.group_title("COMMON");

        static float visuals_anim = 0.f;
        const bool visuals_active = (gui.m_tab == 3 || gui.m_tab == 4 || gui.m_tab == 5);
        if (gui.tab(ICON_FA_EYE, "Visuals", visuals_active)) {
            if (!visuals_expanded) {
                visuals_expanded = true;
                utility_expanded = false;
                if (gui.m_tab != 4 && gui.m_tab != 5)
                    gui.m_tab = 4;
            }
        }
        visuals_anim = ImLerp(visuals_anim, visuals_expanded ? 1.f : 0.f, io.DeltaTime * 12.f);
        if (visuals_anim > 0.01f) {
            auto tabs_window = GetCurrentWindow();
            ImVec2 cursor_before = tabs_window->DC.CursorPos;
            const float total_height = 2.f * (30.f * s + ImGui::GetStyle().ItemSpacing.y);
            tabs_window->DrawList->PushClipRect(cursor_before, cursor_before + ImVec2(GetWindowWidth(), total_height * visuals_anim), true);
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * visuals_anim);
            if (gui.tab(ICON_FA_USER, "Players", gui.m_tab == 4, 10.f * s) && gui.m_tab != 4)
                gui.m_tab = 4;
            if (gui.tab(ICON_FA_GLOBE, "World", gui.m_tab == 5, 10.f * s) && gui.m_tab != 5)
                gui.m_tab = 5;
            ImGui::PopStyleVar();
            tabs_window->DrawList->PopClipRect();
            tabs_window->DC.CursorPos.y = cursor_before.y + (total_height * visuals_anim);
        }

        if (gui.tab(ICON_FA_SLIDERS_H, "Miscellaneous", gui.m_tab == 6) && gui.m_tab != 6)
            leave_groups(6);

        static float utility_anim = 0.f;
        const bool utility_active = (gui.m_tab == 7 || gui.m_tab == 8);
        if (gui.tab(ICON_FA_WRENCH, "Utility", utility_active)) {
            if (!utility_expanded) {
                utility_expanded = true;
                visuals_expanded = false;
                if (gui.m_tab != 7 && gui.m_tab != 8)
                    gui.m_tab = 7;
            }
        }
        utility_anim = ImLerp(utility_anim, utility_expanded ? 1.f : 0.f, io.DeltaTime * 12.f);
        if (utility_anim > 0.01f) {
            auto tabs_window = GetCurrentWindow();
            ImVec2 cursor_before = tabs_window->DC.CursorPos;
            const float total_height = 1.f * (30.f * s + ImGui::GetStyle().ItemSpacing.y);
            tabs_window->DrawList->PushClipRect(cursor_before, cursor_before + ImVec2(GetWindowWidth(), total_height * utility_anim), true);
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * utility_anim);
            if (gui.tab(ICON_FA_FIRE, "Rage", gui.m_tab == 8, 10.f * s) && gui.m_tab != 8)
                gui.m_tab = 8;
            ImGui::PopStyleVar();
            tabs_window->DrawList->PopClipRect();
            tabs_window->DC.CursorPos.y = cursor_before.y + (total_height * utility_anim);
        }

        if (MM2::IsMM2()) {
            if (gui.tab(ICON_FA_SKULL, "MM2", gui.m_tab == 9) && gui.m_tab != 9)
                leave_groups(9);
        }
        if (Arsenal::IsArsenal()) {
            if (gui.tab(ICON_FA_CROSSHAIRS, "Arsenal", gui.m_tab == 13) && gui.m_tab != 13)
                leave_groups(13);
        }
        if (CounterBlox::IsCounterBlox()) {
            if (gui.tab(ICON_FA_BULLSEYE, "Counter Blox", gui.m_tab == 14) && gui.m_tab != 14)
                leave_groups(14);
        }
        if (Rivals::IsRivals()) {
            if (gui.tab(ICON_FA_FIRE, "Rivals", gui.m_tab == 15) && gui.m_tab != 15)
                leave_groups(15);
        }
        if (BladeBall::IsBladeBall()) {
            if (gui.tab(ICON_FA_BOLT, "Blade Ball", gui.m_tab == 16) && gui.m_tab != 16)
                leave_groups(16);
        }
        if (Bloxstrike::IsBloxstrike()) {
            if (gui.tab(ICON_FA_SKULL, "Bloxstrike", gui.m_tab == 17) && gui.m_tab != 17)
                leave_groups(17);
        }
        if (gui.tab(ICON_FA_USERS, "Player List", gui.m_tab == 10) && gui.m_tab != 10)
            leave_groups(10);
        if (gui.tab(ICON_FA_COG, "Settings", gui.m_tab == 12) && gui.m_tab != 12)
            leave_groups(12);

        EndDisabled();
        PopStyleVar();
        EndChild();

        if (gui.m_tab == 3)
            gui.m_tab = 4;
        if (gui.m_tab == 11)
            gui.m_tab = 12;
        // Leave a game tab when you are no longer in that place.
        if (gui.m_tab == 9 && !MM2::IsMM2())
            gui.m_tab = 6;
        if (gui.m_tab == 13 && !Arsenal::IsArsenal())
            gui.m_tab = 7;
        if (gui.m_tab == 14 && !CounterBlox::IsCounterBlox())
            gui.m_tab = 7;
        if (gui.m_tab == 15 && !Rivals::IsRivals())
            gui.m_tab = 7;
        if (gui.m_tab == 16 && !BladeBall::IsBladeBall())
            gui.m_tab = 7;
        if (gui.m_tab == 17 && !Bloxstrike::IsBloxstrike())
            gui.m_tab = 7;
        if (gui.m_tab < 0 || gui.m_tab > 17)
            gui.m_tab = 0;

        const bool has_cfg = !configs.empty() && selected_cfg >= 0 && selected_cfg < (int)configs.size();
        std::string current_cfg_name = has_cfg ? configs[selected_cfg].name : "None";

        SetCursorPos(ImVec2(190.f * s, 15.f * s));
        ImVec2 preset_btn_pos = ImGui::GetCursorScreenPos();
        const ImVec2 cfg_text_sz = ImGui::CalcTextSize(current_cfg_name.c_str());
        const float chevron_w = ImGui::CalcTextSize(ICON_FA_CHEVRON_DOWN).x;
        const float drop_w = ImClamp(cfg_text_sz.x + chevron_w + 40.f * s, 80.f * s, 300.f * s);
        const float save_w = 35.f * s;
        const float btn_h = 30.f * s;
        const float btn_w = save_w + drop_w;

        ImGui::SetCursorScreenPos(preset_btn_pos);
        const bool save_clicked = ImGui::InvisibleButton("##top_save_btn", ImVec2(save_w, btn_h));
        const bool save_hovered = ImGui::IsItemHovered();
        ImGui::SetCursorScreenPos(preset_btn_pos + ImVec2(save_w, 0));
        const bool drop_clicked = ImGui::InvisibleButton("##top_drop_btn", ImVec2(drop_w, btn_h));
        const bool drop_hovered = ImGui::IsItemHovered();
        if (save_clicked && has_cfg) {
            if (ConfigManager::Save(current_cfg_name))
                PushNotification(gui.tr("Config Saved"), gui.trf("Saved changes to %s", current_cfg_name.c_str()), 3.0f, true, ICON_FA_SAVE);
            else
                PushNotification(gui.tr("Config"), gui.tr("Could not save that config."), 3.0f, true, ICON_FA_SAVE);
        }

        const bool preset_hovered = save_hovered || drop_hovered;
        static float preset_btn_anim = 0.f;
        preset_btn_anim = ImLerp(preset_btn_anim, preset_hovered ? 1.f : 0.f, io.DeltaTime * 15.f);
        draw->AddRectFilled(preset_btn_pos, preset_btn_pos + ImVec2(btn_w, btn_h),
            gui.frame_inactive.to_im_color(0.5f + preset_btn_anim * 0.3f), 6.f * s);

        const float save_icon_y = (btn_h - ImGui::CalcTextSize(ICON_FA_SAVE).y) * 0.5f;
        draw->AddText(preset_btn_pos + ImVec2(12.f * s, save_icon_y),
            save_hovered ? gui.accent_color.to_im_color() : gui.text.to_im_color(), ICON_FA_SAVE);
        draw->AddLine(preset_btn_pos + ImVec2(save_w, 0), preset_btn_pos + ImVec2(save_w, btn_h), gui.divider.to_im_color(1.f, false));

        const float label_area = drop_w - chevron_w - 24.f * s;
        const float text_x = save_w + 12.f * s + (label_area - ImMin(cfg_text_sz.x, label_area)) * 0.5f;
        const float text_y = (btn_h - cfg_text_sz.y) * 0.5f;
        draw->PushClipRect(preset_btn_pos + ImVec2(save_w, 0), preset_btn_pos + ImVec2(save_w + 12.f * s + label_area, btn_h), true);
        draw->AddText(preset_btn_pos + ImVec2(text_x, text_y), gui.text.to_im_color(), current_cfg_name.c_str());
        draw->PopClipRect();
        draw->AddText(preset_btn_pos + ImVec2(btn_w - chevron_w - 12.f * s, text_y + 2.f * s),
            gui.text_disabled.to_im_color(), ICON_FA_CHEVRON_DOWN);
        const int cfg_sel_before = selected_cfg;
        gui.config_popup("PresetPopupAnim", drop_clicked, configs, selected_cfg, preset_btn_pos + ImVec2(save_w, btn_h + 6.f * s));
        // Apply disk ops requested by the presets popup (create/rename/delete).
        if (!gui.m_config_disk_save.empty()) {
            ConfigManager::EnsureModuleFolders();
            ConfigManager::Save(gui.m_config_disk_save);
            gui.m_config_disk_save.clear();
        }
        if (!gui.m_config_disk_rename_to.empty()) {
            ConfigManager::EnsureModuleFolders();
            if (ConfigManager::Save(gui.m_config_disk_rename_to)
                && !gui.m_config_disk_rename_from.empty()
                && _stricmp(gui.m_config_disk_rename_from.c_str(), gui.m_config_disk_rename_to.c_str()) != 0)
                ConfigManager::Delete(gui.m_config_disk_rename_from);
            gui.m_config_disk_rename_from.clear();
            gui.m_config_disk_rename_to.clear();
        }
        if (!gui.m_config_disk_delete.empty()) {
            ConfigManager::Delete(gui.m_config_disk_delete);
            gui.m_config_disk_delete.clear();
        }
        if (selected_cfg != cfg_sel_before && selected_cfg >= 0 && selected_cfg < (int)configs.size())
            ConfigManager::Load(configs[(size_t)selected_cfg].name, true);

        int search_tab = gui.search_bar(pos + ImVec2(size.x - 15.f * s, 15.f * s));
        if (search_tab == 3)
            search_tab = 4;
        if (search_tab == 11)
            search_tab = 12;
        if (search_tab == 9 && !MM2::IsMM2())
            search_tab = -1;
        if (search_tab == 13 && !Arsenal::IsArsenal())
            search_tab = -1;
        if (search_tab == 14 && !CounterBlox::IsCounterBlox())
            search_tab = -1;
        if (search_tab == 15 && !Rivals::IsRivals())
            search_tab = -1;
        if (search_tab == 16 && !BladeBall::IsBladeBall())
            search_tab = -1;
        if (search_tab == 17 && !Bloxstrike::IsBloxstrike())
            search_tab = -1;
        if (search_tab >= 0 && search_tab != gui.m_tab) {
            gui.m_tab = search_tab;
            visuals_expanded = (search_tab == 4 || search_tab == 5);
            utility_expanded = (search_tab == 7 || search_tab == 8);
        }

        PushStyleVar(ImGuiStyleVar_Alpha, gui.m_anim);
        PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f * s, 8.f * s));
        SetCursorPos(ImVec2(185.f * s, 81.f * s - (5.f * s * gui.m_anim)));
        // Tab body scrolls when expanded options push content past the viewport.
        BeginChild("##childs", ImVec2(size.x - 200.f * s, size.y - 96.f * s), false,
            ImGuiWindowFlags_NoBackground);

        Globals::Settings::Skin_Input_Active = false;
#include "NeverloseFeatureTabs.inl"
        pull_colors();
        draw_tab(gui.m_tab);
        Globals::Settings::Silent_Aim_Target_Hold = (Globals::Settings::Silent_Aim_Key_Mode == 1);
        EndChild();

        DrawAmbience(ambience_open);

        if (gui.search_index_pass()) {
            const ImVec2 saved_cursor = window->DC.CursorPos;
            const ImVec2 saved_cursor_max = window->DC.CursorMaxPos;
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.f);
            ImGui::BeginDisabled();
            for (int tab = 0; tab < 18; ++tab) {
                if (tab == gui.m_tab || tab == 3)
                    continue;
                if (tab == 9 && !MM2::IsMM2())
                    continue;
                if (tab == 13 && !Arsenal::IsArsenal())
                    continue;
                if (tab == 14 && !CounterBlox::IsCounterBlox())
                    continue;
                if (tab == 15 && !Rivals::IsRivals())
                    continue;
                if (tab == 16 && !BladeBall::IsBladeBall())
                    continue;
                if (tab == 17 && !Bloxstrike::IsBloxstrike())
                    continue;
                ImGui::PushID(tab);
                ImGui::SetCursorScreenPos(window->Pos - ImVec2(10000.f, 10000.f));
                ImGui::BeginChild("##search_index", ImVec2(size.x - 200.f * s, size.y - 96.f * s), false,
                    ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
                draw_tab(tab);
                ImGui::EndChild();
                ImGui::PopID();
            }
            ImGui::EndDisabled();
            ImGui::PopStyleVar();
            window->DC.CursorPos = saved_cursor;
            window->DC.CursorMaxPos = saved_cursor_max;
        }
        push_colors();
        gui.accent_color.r = Globals::Settings::UI_Accent[0];
        gui.accent_color.g = Globals::Settings::UI_Accent[1];
        gui.accent_color.b = Globals::Settings::UI_Accent[2];
        gui.accent_color.a = Globals::Settings::UI_Accent[3];

        PopStyleVar(2);

        if (!menu_pos_ready) {
            menu_pos = menu_target = window->Pos;
            menu_pos_ready = true;
        }
        if (!menu_dragging && ImGui::IsMouseClicked(0) && !ImGui::IsAnyItemHovered() &&
            ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_NoPopupHierarchy)) {
            menu_dragging = true;
            menu_grab = io.MousePos - window->Pos;
        }
        if (menu_dragging && io.MouseDown[0]) {
            menu_target = io.MousePos - menu_grab;
            menu_pos = menu_target;
            ImGui::SetWindowPos(menu_pos);
        }

        ui::menu_pos = window->Pos;
        ui::size = window->Size;
    }
    ImGui::PopStyleColor();
    ImGui::End();
    PopStyleVar();

    gui.spotify_widget_draw();
    DrawNotifications();
}

} // namespace NeverloseMenu
