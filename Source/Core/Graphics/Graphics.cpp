

#include <dwmapi.h>
#include <cstdio>
#include <chrono>
#include <thread>
#include <d3d11.h>
#include <wincodec.h>
#include <vector>
#include <string>
#include <unordered_map>
#include <cmath>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

#include <algorithm>

#include "Graphics.h"
#include "NeverloseUI/NeverloseMenu.h"
#include "gui.hpp"
#include "../ShellUI/shell_win32.h"
#include "LogoOverlay.h"
#include "../../Globals.hxx"
#include "../../../resource.h"
#include "../WebAuth/skStr.h"
#include "../../Engine/Engine.h"
#include "../../Engine/Offsets/Offsets.h"
#include "../../Driver/Driver.h"

#include "gui.h"
#include "gui_colors.h"
#include "kerosene_bridge/JewsploitBridge.h"

#include "../Features/PlayerList/AvatarCache.h"
#include "features/visuals/ESPPreview.h"
#include "../Features/Cheats/Spotify/SpotifyOverlay.h"
#include "../Features/Cheats/Visuals/Visuals.h"
#include "../Features/Cheats/Visuals/Trail.h"
#include "../Features/Cheats/Visuals/Weather.h"
#include "../Features/Cheats/Visuals/ChinaHat.h"
#include "../Features/Cheats/Visuals/Sonar.h"
#include "../Features/Cheats/Visuals/Chams/Chams.h"
#include "../Features/Cheats/Rivals/SkinChanger/RivalsSkinChangerUI.h"
#include "../Features/Cheats/Radar/Radar.h"
#include "../Features/Cheats/Explorer/ExplorerFeatures.h"
#include "../Features/Cheats/Triggerbot/Triggerbot.h"
#include "../Features/Cheats/SilentAim/SilentAim.h"
#include "../Features/Cheats/Aimbot/Aimbot.h"
#include "../Features/Cheats/MM2/MM2.h"
#include "../Features/Cheats/BladeBall/BladeBall.h"
#include "../Features/Cheats/TpBack/TpBack.h"
#include "../Features/Cheats/Desync/Desync.h"
#include "../Features/Cheats/HitTracer/HitTracer.h"
#include "../WebAuth/skStr.h"
#include "../RobloxClient.h"


#pragma optimize("", off)

namespace
{
    // Prefer title/class, then the attached Roblox PID. Title-only FindWindow
    // misses builds whose caption is not exactly "Roblox" and leaves the overlay
    // forever SW_HIDE after Inject.
    HWND Find_Roblox_Hwnd()
    {
        HWND roblox = FindWindowA(nullptr, XS("Roblox").c_str());
        if (!roblox)
            roblox = FindWindowA(XS("WINDOWSCLIENT").c_str(), nullptr);
        if (roblox)
            return roblox;

        const DWORD pid = RobloxClient::Attached().pid;
        if (!pid)
            return nullptr;

        struct EnumCtx { DWORD pid; HWND hwnd; } ctx{ pid, nullptr };
        EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
            auto* c = reinterpret_cast<EnumCtx*>(lp);
            DWORD wpid = 0;
            GetWindowThreadProcessId(hwnd, &wpid);
            if (wpid != c->pid)
                return TRUE;
            if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER))
                return TRUE;
            char cls[64]{};
            GetClassNameA(hwnd, cls, sizeof(cls));
            // Skip our own overlay / tool windows.
            if (_stricmp(cls, "Module") == 0)
                return TRUE;
            c->hwnd = hwnd;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&ctx));
        return ctx.hwnd;
    }

    bool Is_Roblox_Or_Overlay_Fg(HWND overlay)
    {
        const HWND fg = GetForegroundWindow();
        if (!fg)
            return false;
        if (overlay && (fg == overlay || IsChild(overlay, fg)))
            return true;
        const HWND roblox = Find_Roblox_Hwnd();
        return roblox && (fg == roblox || IsChild(roblox, fg));
    }
}


extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND Hwnd, UINT Msg, WPARAM WParam, LPARAM LParam);

static bool        g_Tray_ShouldExit = false;
static bool        g_Tray_Rebind = false;
static bool        g_Tray_Rebind_Prev[256] = {};
static NOTIFYICONDATAA g_Tray_Nid  = {};
static constexpr UINT WM_TRAYICON  = WM_APP + 1;
static constexpr UINT TRAY_EXIT    = 2;
static constexpr UINT TRAY_REBIND  = 3;
static constexpr UINT TRAY_STREAM  = 4;
static constexpr UINT TRAY_CONSOLE = 5;

LRESULT CALLBACK WndProc(HWND Hwnd, UINT Msg, WPARAM WParam, LPARAM LParam)
{
    if (ImGui_ImplWin32_WndProcHandler(Hwnd, Msg, WParam, LParam))
        return true;

    switch (Msg)
    {
    case WM_SYSCOMMAND:
        if ((WParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_MOUSEACTIVATE:
        // Clicks on the menu must not activate this window. Activating it
        // pulls focus off Roblox and the overlay hide/show loop looks like
        // the menu opening and closing on every click.
        // Exception: text fields / open search need activation so WM_CHAR arrives.
        if (ImGui::GetCurrentContext())
        {
            const ImGuiIO& io = ImGui::GetIO();
            if (io.WantTextInput || ui::feature_search_open)
                break;
            if (ImGui::IsAnyItemActive() && io.WantCaptureKeyboard)
                break;
        }
        return MA_NOACTIVATE;
    case WM_SYSKEYDOWN:
        if (WParam == VK_F4) { DestroyWindow(Hwnd); return 0; }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        break;
    case WM_CLOSE:
        return 0;
    case WM_TRAYICON:
        if (LOWORD(LParam) == WM_RBUTTONUP)
        {
            POINT Pt;
            GetCursorPos(&Pt);
            SetForegroundWindow(Hwnd);

            HMENU Menu = CreatePopupMenu();
            const std::string rebind_label = g_Tray_Rebind
                ? XS("Press a key...")
                : (XS("Change keybind") + std::string("  (") + ui::key_name(Globals::Settings::Menu_Key) + ")");
            const std::string stream_label = XS("Streamproof");
            const std::string console_label = XS("Show console");
            const std::string exit_label = XS("Exit");
            AppendMenuA(Menu, MF_STRING, TRAY_REBIND, rebind_label.c_str());
            AppendMenuA(Menu, MF_STRING | (Globals::Settings::Streamproof ? MF_CHECKED : 0),
                TRAY_STREAM, stream_label.c_str());
            AppendMenuA(Menu, MF_STRING | (Globals::Settings::Hide_Console ? 0 : MF_CHECKED),
                TRAY_CONSOLE, console_label.c_str());
            AppendMenuA(Menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuA(Menu, MF_STRING, TRAY_EXIT, exit_label.c_str());
            UINT Result = TrackPopupMenu(Menu, TPM_RETURNCMD | TPM_TOPALIGN | TPM_RIGHTBUTTON,
                Pt.x, Pt.y, 0, Hwnd, nullptr);
            DestroyMenu(Menu);

            if (Result == TRAY_REBIND)
            {
                g_Tray_Rebind = true;
                for (int vk = 1; vk < 256; ++vk)
                    g_Tray_Rebind_Prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
                ui::add_notification("A", XS("press a key for the menu").c_str(), ui::colors::main);
            }
            else if (Result == TRAY_STREAM)
            {
                Globals::Settings::Streamproof = !Globals::Settings::Streamproof;
            }
            else if (Result == TRAY_CONSOLE)
            {
                Globals::Settings::Hide_Console = !Globals::Settings::Hide_Console;
            }
            else if (Result == TRAY_EXIT)
            {
                g_Tray_ShouldExit = true;
            }
        }
        
        return 0;
    }
    return DefWindowProcA(Hwnd, Msg, WParam, LParam);
}


Graphics::Graphics() { Detail = std::make_unique<detail_t>(); }
Graphics::~Graphics() { Destroy_Imgui(); Destroy_Window(); Destroy_Device(); }

bool Graphics::Create_Window()
{
    static const std::string cls_name = XS("Module");
    Detail->WindowClass.cbSize = sizeof(Detail->WindowClass);
    Detail->WindowClass.style = CS_CLASSDC;
    Detail->WindowClass.lpszClassName = cls_name.c_str();
    Detail->WindowClass.hInstance = GetModuleHandleA(0);
    Detail->WindowClass.lpfnWndProc = WndProc;
    Detail->WindowClass.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    Detail->WindowClass.hIconSm = Detail->WindowClass.hIcon;
    RegisterClassExA(&Detail->WindowClass);

    Detail->Window = CreateWindowExA(
        WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        Detail->WindowClass.lpszClassName, cls_name.c_str(), WS_POPUP,
        0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
        0, 0, Detail->WindowClass.hInstance, 0);

    bool created = Detail->Window != nullptr;
    if (created)
    {
        // LWA_ALPHA alone makes the cleared backbuffer (0,0,0,0) composite as opaque
        // black. DwmExtendFrameIntoClientArea enables per-pixel alpha so only the
        // ImGui chrome is visible over the game. AntiAliasedFill is off in Create_Imgui
        // to avoid grey wedges in the rounded menu corners.
        SetLayeredWindowAttributes(Detail->Window, RGB(0, 0, 0), BYTE(255), LWA_ALPHA);
        const MARGINS margins{ -1, -1, -1, -1 };
        DwmExtendFrameIntoClientArea(Detail->Window, &margins);
        // Stay hidden until Roblox is the foreground window.
        ShowWindow(Detail->Window, SW_HIDE);
        UpdateWindow(Detail->Window);
    }
    return created;
}

bool Graphics::Create_Device()
{
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.OutputWindow = Detail->Window;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    sd.Windowed = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    // Neverlose blur samples the back buffer, so it has to be a shader resource too.
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_SHADER_INPUT;

    D3D_FEATURE_LEVEL fl;
    const D3D_FEATURE_LEVEL fll[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        fll, 2, D3D11_SDK_VERSION, &sd, &Detail->SwapChain, &Detail->Device, &fl, &Detail->DeviceContext);

    if (hr == DXGI_ERROR_UNSUPPORTED)
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            fll, 2, D3D11_SDK_VERSION, &sd, &Detail->SwapChain, &Detail->Device, &fl, &Detail->DeviceContext);

    if (hr != S_OK)
        MessageBoxA(nullptr, XS("This software can not run on your computer.").c_str(), XS("Critical Problem").c_str(), MB_ICONERROR | MB_OK);

    ID3D11Texture2D* bb = nullptr;
    Detail->SwapChain->GetBuffer(0, IID_PPV_ARGS(&bb));
    bool dev_ok = false;
    if (bb) {
        Detail->Device->CreateRenderTargetView(bb, nullptr, &Detail->GraphicsTargetView);
        bb->Release();
        Chams::Init(Detail->Device, Detail->DeviceContext);
        RivalsSkinUI::InitThumbs(Detail->Device);
        dev_ok = true;
    }
    return dev_ok;
}

bool Graphics::Create_Imgui()
{
    ImGui::CreateContext();

    ImGuiIO& IO = ImGui::GetIO();
    IO.IniFilename = nullptr;
    IO.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    IO.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

    ImGuiStyle& S = ImGui::GetStyle();
    // Soft edges for checkboxes / pills / cards. Menu chrome uses NoBackground +
    // opaque fills so AA fringes don't read as grey wedges on the DWM clear.
    S.AntiAliasedFill = true;
    S.AntiAliasedLines = true;
    S.WindowPadding = ImVec2(0, 0);
    S.WindowBorderSize = 0;
    S.ItemSpacing = ImVec2(8, 3);
    S.ItemInnerSpacing = ImVec2(6, 3);
    S.ScrollbarSize = 6.f;

    // ---- Memory / Titan style (rounded outer shell) ----
    S.WindowRounding = ui::rounding;
    S.ChildRounding = 4.f;
    S.FrameRounding = 3.f;
    S.PopupRounding = 6.f;
    S.ScrollbarRounding = 4.f;
    S.GrabRounding = 3.f;
    S.TabRounding = 4.f;
    S.ChildBorderSize = 0.f;
    S.FrameBorderSize = 1.f;
    S.PopupBorderSize = 1.f;
    S.WindowBorderSize = 0.f;
    S.FramePadding = ImVec2(8, 5);
    S.GrabMinSize = 8.f;

    const ImVec4 accent = ImVec4(186.f / 255.f, 145.f / 255.f, 253.f / 255.f, 1.f);
    const ImVec4 accent_soft = ImVec4(186.f / 255.f, 145.f / 255.f, 253.f / 255.f, 0.35f);
    const ImVec4 text = ImVec4(235.f / 255.f, 235.f / 255.f, 240.f / 255.f, 1.f);
    const ImVec4 text_dim = ImVec4(130.f / 255.f, 130.f / 255.f, 136.f / 255.f, 1.f);
    const ImVec4 frame = ImVec4(24.f / 255.f, 24.f / 255.f, 24.f / 255.f, 1.f);
    const ImVec4 frame_hover = ImVec4(30.f / 255.f, 30.f / 255.f, 34.f / 255.f, 1.f);
    const ImVec4 frame_active = ImVec4(34.f / 255.f, 34.f / 255.f, 40.f / 255.f, 1.f);

    S.Colors[ImGuiCol_Text] = text;
    S.Colors[ImGuiCol_TextDisabled] = text_dim;
    // Transparent — chrome is drawn rounded in render_background().
    S.Colors[ImGuiCol_WindowBg] = ImVec4(0.f, 0.f, 0.f, 0.f);
    S.Colors[ImGuiCol_ChildBg] = ImVec4(0.f, 0.f, 0.f, 0.f);
    S.Colors[ImGuiCol_PopupBg] = ImVec4(16.f / 255.f, 16.f / 255.f, 18.f / 255.f, 1.f);
    S.Colors[ImGuiCol_Border] = ImVec4(40.f / 255.f, 40.f / 255.f, 44.f / 255.f, 1.f);
    S.Colors[ImGuiCol_BorderShadow] = ImVec4(0.f, 0.f, 0.f, 0.f);
    S.Colors[ImGuiCol_FrameBg] = frame;
    S.Colors[ImGuiCol_FrameBgHovered] = frame_hover;
    S.Colors[ImGuiCol_FrameBgActive] = frame_active;
    S.Colors[ImGuiCol_TitleBg] = ImVec4(16.f / 255.f, 16.f / 255.f, 20.f / 255.f, 1.f);
    S.Colors[ImGuiCol_TitleBgActive] = ImVec4(16.f / 255.f, 16.f / 255.f, 20.f / 255.f, 1.f);
    S.Colors[ImGuiCol_TitleBgCollapsed] = ImVec4(16.f / 255.f, 16.f / 255.f, 16.f / 255.f, 1.f);
    S.Colors[ImGuiCol_MenuBarBg] = ImVec4(16.f / 255.f, 16.f / 255.f, 20.f / 255.f, 1.f);
    S.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0.f, 0.f, 0.f, 0.f);
    S.Colors[ImGuiCol_ScrollbarGrab] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
    S.Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(accent.x, accent.y, accent.z, 0.6f);
    S.Colors[ImGuiCol_ScrollbarGrabActive] = accent;
    S.Colors[ImGuiCol_CheckMark] = accent;
    S.Colors[ImGuiCol_SliderGrab] = accent;
    S.Colors[ImGuiCol_SliderGrabActive] = ImVec4(205.f / 255.f, 175.f / 255.f, 255.f / 255.f, 1.f);
    S.Colors[ImGuiCol_Button] = frame;
    S.Colors[ImGuiCol_ButtonHovered] = frame_hover;
    S.Colors[ImGuiCol_ButtonActive] = accent_soft;
    S.Colors[ImGuiCol_Header] = ImVec4(accent.x, accent.y, accent.z, 0.22f);
    S.Colors[ImGuiCol_HeaderHovered] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
    S.Colors[ImGuiCol_HeaderActive] = ImVec4(accent.x, accent.y, accent.z, 0.5f);
    S.Colors[ImGuiCol_Separator] = ImVec4(40.f / 255.f, 40.f / 255.f, 44.f / 255.f, 1.f);
    S.Colors[ImGuiCol_SeparatorHovered] = accent_soft;
    S.Colors[ImGuiCol_SeparatorActive] = accent;
    S.Colors[ImGuiCol_ResizeGrip] = ImVec4(0.f, 0.f, 0.f, 0.f);
    S.Colors[ImGuiCol_ResizeGripHovered] = accent_soft;
    S.Colors[ImGuiCol_ResizeGripActive] = accent;
    S.Colors[ImGuiCol_Tab] = frame;
    S.Colors[ImGuiCol_TabHovered] = ImVec4(accent.x, accent.y, accent.z, 0.35f);
    S.Colors[ImGuiCol_TabActive] = ImVec4(accent.x, accent.y, accent.z, 0.45f);
    S.Colors[ImGuiCol_TabUnfocused] = frame;
    S.Colors[ImGuiCol_TabUnfocusedActive] = ImVec4(accent.x, accent.y, accent.z, 0.28f);
    S.Colors[ImGuiCol_WindowShadow] = ImVec4(0.f, 0.f, 0.f, 0.f);
    S.Colors[ImGuiCol_PlotLines] = accent;
    S.Colors[ImGuiCol_PlotLinesHovered] = ImVec4(205.f / 255.f, 175.f / 255.f, 255.f / 255.f, 1.f);
    S.Colors[ImGuiCol_PlotHistogram] = accent;
    S.Colors[ImGuiCol_PlotHistogramHovered] = ImVec4(205.f / 255.f, 175.f / 255.f, 255.f / 255.f, 1.f);
    S.Colors[ImGuiCol_TableHeaderBg] = ImVec4(22.f / 255.f, 22.f / 255.f, 24.f / 255.f, 1.f);
    S.Colors[ImGuiCol_TableBorderStrong] = ImVec4(40.f / 255.f, 40.f / 255.f, 44.f / 255.f, 1.f);
    S.Colors[ImGuiCol_TableBorderLight] = ImVec4(28.f / 255.f, 28.f / 255.f, 30.f / 255.f, 1.f);
    S.Colors[ImGuiCol_TableRowBg] = ImVec4(0.f, 0.f, 0.f, 0.f);
    S.Colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.f, 1.f, 1.f, 0.02f);
    S.Colors[ImGuiCol_TextSelectedBg] = ImVec4(accent.x, accent.y, accent.z, 0.30f);
    S.Colors[ImGuiCol_NavHighlight] = accent;

    ui::initialize_tabs();

    if (!ImGui_ImplWin32_Init(Detail->Window))
        return false;
    if (!Detail->Device || !Detail->DeviceContext)
        return false;
    NeverloseMenu::SetFontDirectory(ui::AssetPath("assets/fonts/neverlose"));
    if (!ImGui_ImplDX11_Init(Detail->Device, Detail->DeviceContext))
        return false;
    NeverloseMenu::Init(Detail->Device, Detail->DeviceContext);
    NeverloseMenu::PrimeFonts();
    Tahoma_BoldXP = font.spacegrotesk_medium[1] ? font.spacegrotesk_medium[1] : ImGui::GetFont();
    JewsploitBridge::Initialize();
    LogoOverlay::StartPreload();
    return true;
}

bool Graphics::Create_Tray()
{
    g_Tray_Nid = {};
    g_Tray_Nid.cbSize = sizeof(NOTIFYICONDATAA);
    g_Tray_Nid.hWnd = Detail->Window;
    g_Tray_Nid.uID = 1;
    g_Tray_Nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_Tray_Nid.uCallbackMessage = WM_TRAYICON;
    g_Tray_Nid.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    lstrcpyA(g_Tray_Nid.szTip, XS("Module").c_str());
    const bool tray_ok = Shell_NotifyIconA(NIM_ADD, &g_Tray_Nid) != FALSE;
    return tray_ok;
}

void Graphics::Destroy_Tray()
{
    Shell_NotifyIconA(NIM_DELETE, &g_Tray_Nid);
}

bool Graphics::Should_Exit()
{
    const bool exiting = g_Tray_ShouldExit;
    return exiting;
}

void Graphics::Unload()
{
    g_Tray_ShouldExit = true;
}

void Graphics::Destroy_Device()
{
    LogoOverlay::Shutdown();
    Chams::Shutdown();
    if (Detail->GraphicsTargetView) Detail->GraphicsTargetView->Release();
    if (Detail->SwapChain)          Detail->SwapChain->Release();
    if (Detail->DeviceContext)      Detail->DeviceContext->Release();
    if (Detail->Device)             Detail->Device->Release();
}
void Graphics::Destroy_Window()
{
    DestroyWindow(Detail->Window);
    UnregisterClassA(Detail->WindowClass.lpszClassName, Detail->WindowClass.hInstance);
}
void Graphics::Destroy_Imgui()
{
    NeverloseMenu::Shutdown();
    JewsploitBridge::Shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
}

void Graphics::Start_Render()
{
    
    
    ui::apply_pending_font();
    MSG Msg;
    while (PeekMessage(&Msg, nullptr, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&Msg); DispatchMessage(&Msg);
    }

    static bool last_streamproof = false;
    static bool streamproof_init = false;
    if (!streamproof_init || last_streamproof != Globals::Settings::Streamproof)
    {
        SetWindowDisplayAffinity(Detail->Window,
            Globals::Settings::Streamproof ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
        last_streamproof = Globals::Settings::Streamproof;
        streamproof_init = true;
    }

    int menu_vk = Globals::Settings::Menu_Key;
    if (menu_vk <= 0)
    {
        menu_vk = VK_F4;
        Globals::Settings::Menu_Key = VK_F4;
    }
    // F4 + Insert always toggle; Menu_Key is also honored if rebound in Settings.
    if (g_Tray_Rebind)
    {
        for (int vk = 0x08; vk <= 0xA5; ++vk)
        {
            if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2)
                continue;
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !g_Tray_Rebind_Prev[vk])
            {
                g_Tray_Rebind = false;
                if (vk != VK_ESCAPE)
                {
                    Globals::Settings::Menu_Key = vk;
                    ui::add_notification("A",
                        (XS("successfully set menu key to ") + ui::key_name(vk)).c_str(),
                        ui::colors::main);
                }
                break;
            }
            g_Tray_Rebind_Prev[vk] = down;
        }
    }
    else
    {
        auto edge_press = [](int vk, bool& was_down) -> bool {
            if (vk <= 0)
                return false;
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            const bool pressed = down && !was_down;
            was_down = down;
            return pressed;
        };

        static int tracked_vk = 0;
        static bool was_menu_vk = false;
        static bool was_insert = false;
        if (tracked_vk != menu_vk)
        {
            tracked_vk = menu_vk;
            was_menu_vk = menu_vk > 0 && (GetAsyncKeyState(menu_vk) & 0x8000) != 0;
        }
        bool pressed = edge_press(menu_vk, was_menu_vk);
        // Insert stays a second toggle only while the menu key is still the default F4.
        if (menu_vk == VK_F4)
            pressed = edge_press(VK_INSERT, was_insert) || pressed;

        if (pressed && !Is_Roblox_Or_Overlay_Fg(Detail ? Detail->Window : nullptr))
            pressed = false;

        if (pressed)
        {
            // Only block while the menu is open and a text field has focus.
            // Closed-menu WantTextInput leftovers used to eat the reopen press.
            const bool typing = Running && (ImGui::GetCurrentContext() != nullptr) &&
                (ImGui::GetIO().WantTextInput || ui::feature_search_open);

            // A click on the menu must never toggle it. Only a real key edge does.
            const bool menu_is_mouse =
                menu_vk == VK_LBUTTON || menu_vk == VK_RBUTTON || menu_vk == VK_MBUTTON ||
                menu_vk == VK_XBUTTON1 || menu_vk == VK_XBUTTON2;
            const bool mouse_down = !menu_is_mouse && (
                (GetAsyncKeyState(VK_LBUTTON) & 0x8000) ||
                (GetAsyncKeyState(VK_RBUTTON) & 0x8000) ||
                (GetAsyncKeyState(VK_MBUTTON) & 0x8000));
            if (!typing && !mouse_down)
            {
                if (Running)
                {
                    Running = false;
                    if (ImGui::GetCurrentContext())
                    {
                        ImGui::ClearActiveID();
                        ImGuiIO& io = ImGui::GetIO();
                        io.WantTextInput = false;
                        // Drop any in-progress click so ImGui doesn't keep Win32 mouse capture.
                        for (int b = 0; b < IM_ARRAYSIZE(io.MouseDown); ++b)
                            io.MouseDown[b] = false;
                        io.MouseWheel = 0.f;
                        io.MouseWheelH = 0.f;
                        ui::feature_search_open = false;
                    }
                    if (Detail && Detail->Window && ::GetCapture() == Detail->Window)
                        ::ReleaseCapture();
                    // Return look/mouse to Roblox — leftover overlay focus freezes camera.
                    if (HWND roblox = Find_Roblox_Hwnd())
                    {
                        const DWORD me = GetCurrentThreadId();
                        const DWORD rtid = GetWindowThreadProcessId(roblox, nullptr);
                        const bool attach = rtid && rtid != me && AttachThreadInput(me, rtid, TRUE);
                        SetForegroundWindow(roblox);
                        BringWindowToTop(roblox);
                        if (attach)
                            AttachThreadInput(me, rtid, FALSE);
                    }
                }
                else
                {
                    Running = true;
                    if (Detail && Detail->Window)
                        ShowWindow(Detail->Window, SW_SHOWNA);
                }
            }
        }
    }

    
    static bool last_menu_open = false;
    static bool last_spotify_mouse = false;
    static bool style_init = false;
    static bool last_want_text = false;
    const bool spotify_mouse = SpotifyOverlay::WantsMouse() || gui.spotify_wants_mouse();
    const bool explorer_mouse = ExplorerFeatures::WantsMouse();
    static bool last_explorer_mouse = false;
    const bool want_text = Running && ImGui::GetCurrentContext() &&
        (ImGui::GetIO().WantTextInput || ui::feature_search_open);
    if (Running)
        ::ClipCursor(nullptr);
    if (!style_init || last_menu_open != Running || last_spotify_mouse != spotify_mouse
        || last_explorer_mouse != explorer_mouse || last_want_text != want_text)
    {
        LONG exStyle = WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_NOACTIVATE;
        // Accept clicks while the menu is open, or while hovering Spotify / explorer / server browser.
        // NOACTIVATE keeps Roblox foreground so a click on the menu doesn't hide it.
        if (!Running && !spotify_mouse && !explorer_mouse)
            exStyle |= WS_EX_TRANSPARENT;
        if (want_text)
            exStyle &= ~WS_EX_NOACTIVATE;
        SetWindowLong(Detail->Window, GWL_EXSTYLE, exStyle);
        // GWL_EXSTYLE is cached. Without this, WS_EX_NOACTIVATE stays on and
        // Config Name never receives WM_CHAR.
        SetWindowPos(Detail->Window, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        if (Running && !last_menu_open)
        {
            // Release game cursor clipping and make the cursor visible while the menu is open.
            ::ClipCursor(nullptr);
            for (int i = 0; i < 16 && ::ShowCursor(TRUE) < 0; ++i) {}
            if (::GetCapture() == Detail->Window)
                ::ReleaseCapture();

            // Instant shell — no fade-from-0 (that was ~0.7s of perceived open lag).
            ui::menu_shell_alpha = 1.f;
            ui::tab_page_alpha = 1.f;
            if (tab_lerp_values.size() != categories.size())
                tab_lerp_values.assign(categories.size(), 0.f);
            if (!tab_lerp_values.empty())
            {
                const int ti = selected_tab_index;
                if (ti >= 0 && ti < (int)tab_lerp_values.size())
                    tab_lerp_values[ti] = 1.f;
            }
        }
        else if (!Running && last_menu_open)
        {
            // Explorer / server browser ride with the main menu.
            Globals::Settings::Explorer = false;
            Globals::Settings::Explorer_Pinned = false;
            Globals::Settings::Server_Browser = false;
            if (Detail && Detail->Window && ::GetCapture() == Detail->Window)
                ::ReleaseCapture();
        }
        last_menu_open = Running;
        last_spotify_mouse = spotify_mouse;
        last_explorer_mouse = explorer_mouse;
        last_want_text = want_text;
        style_init = true;
    }

    // Focus overlay while an InputText is active so WM_CHAR reaches ImGui (config typing).
    static bool s_text_focus = false;
    if (want_text && Detail && Detail->Window)
    {
        if (!s_text_focus || GetForegroundWindow() != Detail->Window)
        {
            s_text_focus = true;
            HWND fg = GetForegroundWindow();
            const DWORD me = GetCurrentThreadId();
            const DWORD ftid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
            const bool attach = ftid && ftid != me && AttachThreadInput(me, ftid, TRUE);
            SetForegroundWindow(Detail->Window);
            SetFocus(Detail->Window);
            if (attach)
                AttachThreadInput(me, ftid, FALSE);
        }
    }
    else if (!want_text && s_text_focus)
    {
        s_text_focus = false;
        if (HWND roblox = Find_Roblox_Hwnd())
        {
            const DWORD me = GetCurrentThreadId();
            const DWORD rtid = GetWindowThreadProcessId(roblox, nullptr);
            const bool attach = rtid && rtid != me && AttachThreadInput(me, rtid, TRUE);
            SetForegroundWindow(roblox);
            if (attach)
                AttachThreadInput(me, rtid, FALSE);
        }
    }

    // If Roblox kept the foreground, type into the active field anyway.
    if (want_text && Detail && Detail->Window && GetForegroundWindow() != Detail->Window && ImGui::GetCurrentContext())
    {
        ImGuiIO& io = ImGui::GetIO();
        const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        io.AddKeyEvent(ImGuiMod_Ctrl, ctrl);
        io.AddKeyEvent(ImGuiMod_Shift, shift);
        static bool was_vk[256] = {};
        BYTE ks[256] = {};
        for (int i = 0; i < 256; ++i)
            if (GetAsyncKeyState(i) & 0x8000)
                ks[i] = 0x80;
        for (int vk = 8; vk < 256; ++vk)
        {
            const bool down = (ks[vk] & 0x80) != 0;
            const bool edge = down && !was_vk[vk];
            was_vk[vk] = down;
            if (!edge)
                continue;
            if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LSHIFT || vk == VK_RSHIFT
                || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_LMENU || vk == VK_RMENU)
                continue;
            auto tap = [&](ImGuiKey key) {
                io.AddKeyEvent(key, true);
                io.AddKeyEvent(key, false);
            };
            if (ctrl && vk == 'A') { tap(ImGuiKey_A); continue; }
            if (ctrl && vk == 'C') { tap(ImGuiKey_C); continue; }
            if (ctrl && vk == 'V') { tap(ImGuiKey_V); continue; }
            if (ctrl && vk == 'X') { tap(ImGuiKey_X); continue; }
            if (vk == VK_BACK) { tap(ImGuiKey_Backspace); continue; }
            if (vk == VK_DELETE) { tap(ImGuiKey_Delete); continue; }
            if (vk == VK_LEFT) { tap(ImGuiKey_LeftArrow); continue; }
            if (vk == VK_RIGHT) { tap(ImGuiKey_RightArrow); continue; }
            if (vk == VK_HOME) { tap(ImGuiKey_Home); continue; }
            if (vk == VK_END) { tap(ImGuiKey_End); continue; }
            if (ctrl)
                continue;
            wchar_t ch[4] = {};
            const UINT sc = MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC);
            const int n = ToUnicode((UINT)vk, sc, ks, ch, 4, 0);
            for (int i = 0; i < n; ++i)
                if (ch[i] >= 32)
                    io.AddInputCharacter((unsigned)ch[i]);
        }
    }

    if (Detail && Detail->Window)
    {
        const bool game_fg = Is_Roblox_Or_Overlay_Fg(Detail->Window);
        // Visible while Roblox/overlay is in front, while typing, or for a short
        // post-Inject window so the menu actually appears even if title detect lags.
        static const ULONGLONG s_boot = GetTickCount64();
        const bool boot_grace = Running && (GetTickCount64() - s_boot) < 20000ull;
        static ULONGLONG s_unfocused_at = 0;
        if (game_fg || want_text || boot_grace)
            s_unfocused_at = 0;
        else if (s_unfocused_at == 0)
            s_unfocused_at = GetTickCount64();
        const bool should_show = s_unfocused_at == 0 || (GetTickCount64() - s_unfocused_at) < 150;

        static bool was_shown = false;
        if (should_show && !was_shown)
        {
            ShowWindow(Detail->Window, SW_SHOWNA);
            was_shown = true;
        }
        else if (!should_show && was_shown)
        {
            ShowWindow(Detail->Window, SW_HIDE);
            was_shown = false;
        }
    }

    NeverloseMenu::BeginFrame(Running);
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (Detail && Detail->Device)
        LogoOverlay::Tick(Detail->Device);
    // Retry avatar fetches + upload textures; Cache warms full-body on join/leave.
    {
        const auto snap = Globals::Player_Cache.get();
        if (snap && !snap->empty())
        {
            std::vector<std::uint64_t> ids;
            ids.reserve(snap->size());
            for (const auto& p : *snap)
            {
                if (p.UserID && !(p.UserID & (1ULL << 63)))
                    ids.push_back(p.UserID);
            }
            if (!ids.empty())
                AvatarCache::Tick(ids.data(), (int)ids.size());
        }
        AvatarCache::Pump(Running ? 12 : 6);
    }
    {
        // Defer heavy ESP preview model/texture load a few frames after open.
        static int s_esp_preview_defer = 0;
        static bool s_was_running = false;
        if (Running && !s_was_running)
            s_esp_preview_defer = 2;
        if (!Running)
            s_esp_preview_defer = 0;
        s_was_running = Running;

        if (Running)
        {
            JewsploitBridge::SyncDeviceFromChronic();
            if (s_esp_preview_defer > 0)
                --s_esp_preview_defer;
            else
                Cheat::Visuals::ESPPreview::Initialize();
        }
    }
    JewsploitBridge::OnFrame(ImGui::GetIO().DeltaTime);
}

void Graphics::End_Render()
{
    ImGui::Render();
    const float cc[4]{ 0.f, 0.f, 0.f, 0.f };
    Detail->DeviceContext->OMSetRenderTargets(1, &Detail->GraphicsTargetView, nullptr);
    Detail->DeviceContext->ClearRenderTargetView(Detail->GraphicsTargetView, cc);
    // Menu open: flush mesh chams BEFORE ImGui so the GUI covers ESP/chams.
    // Menu closed: flush AFTER so chams sit on top of the game view as usual.
    if (Running)
    {
        try { Chams::Flush(Detail->GraphicsTargetView); } catch (...) { }
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }
    else
    {
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        try { Chams::Flush(Detail->GraphicsTargetView); } catch (...) { }
    }

    // ESP must never wait on the display — vsync Present(1) is visible box lag.
    const bool need_fast = Running || Globals::Visuals::AnyPlayerEsp()
        || Globals::Visuals::Enabled;
    const bool use_vsync = Globals::Settings::Vsync && !need_fast;

    if (use_vsync)
    {
        Detail->SwapChain->Present(1, 0);
    }
    else
    {
        Detail->SwapChain->Present(0, 0);

        // Uncapped while ESP/menu needs frames — any sleep here shows up as box lag.
        // Idle-only soft cap (~90 Hz) when nothing is drawing fast.
        if (!need_fast)
        {
            static bool timer_res = false;
            if (!timer_res)
            {
                timeBeginPeriod(1);
                timer_res = true;
            }
            static auto next_frame = std::chrono::steady_clock::now();
            const auto frame_budget = std::chrono::microseconds(11111);

            next_frame += frame_budget;
            const auto now = std::chrono::steady_clock::now();
            if (next_frame > now)
                std::this_thread::sleep_until(next_frame);
            else
                next_frame = now;
        }
    }
}


void Graphics::Render_Menu()
{

    NeverloseMenu::Draw(Running);

    ImVec2 menu_pos = ui::menu_pos;
    ImVec2 menu_size = ui::size;
    if (ImGuiWindow* menu = ImGui::FindWindowByName("Module"))
    {
        menu_pos = menu->Pos;
        menu_size = menu->Size;
        ui::menu_pos = menu_pos;
        ui::size = menu_size;
    }

    if (NeverloseMenu::RequestExit())
        Unload();

    JewsploitBridge::OnMenuRender(Running, menu_pos, menu_size);
    ExplorerFeatures::Render();

}


namespace
{
    bool Is_Roblox_Focused()
    {
        const HWND overlay = (Graphic && Graphic->Detail) ? Graphic->Detail->Window : nullptr;
        const bool focused = Is_Roblox_Or_Overlay_Fg(overlay);
        return focused;
    }

    // Roblox client FPS (not the overlay/GUI framerate).
    float Read_Client_Fps()
    {
        static float smooth = 60.f;
        static auto last = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        if (now - last < std::chrono::milliseconds(250))
            return smooth;
        last = now;

        float sample = 0.f;
        if (Driver && Driver->Get_Handle() && Globals::Datamodel.Address)
        {
            auto Find_Named = [](SDK::Instance root, int depth, auto&& self) -> SDK::Instance
            {
                if (!root.Address || depth > 7)
                    return {};
                for (auto child : root.Children())
                {
                    if (!child.Address)
                        continue;
                    const std::string n = child.Name();
                    if (_stricmp(n.c_str(), XS("FPS").c_str()) == 0 ||
                        _stricmp(n.c_str(), XS("Frames Per Second").c_str()) == 0 ||
                        _stricmp(n.c_str(), XS("FramesPerSecond").c_str()) == 0 ||
                        _stricmp(n.c_str(), XS("RenderFPS").c_str()) == 0)
                        return child;
                    SDK::Instance nested = self(child, depth + 1, self);
                    if (nested.Address)
                        return nested;
                }
                return {};
            };

            SDK::Instance stats = Globals::Datamodel.Find_First_Child_Of_Class(XS("Stats").c_str());
            if (!stats.Address)
                stats = Globals::Datamodel.Find_First_Child(XS("Stats").c_str());
            SDK::Instance fps_inst = Find_Named(stats, 0, Find_Named);
            if (fps_inst.Address)
            {
                const double v = Driver->Read<double>(fps_inst.Address + Offsets::StatsItem::Value);
                if (std::isfinite(v) && v > 1.0 && v < 2000.0)
                    sample = static_cast<float>(v);
            }

            if (sample <= 1.f)
            {
                SDK::Instance rs = Globals::Datamodel.Find_First_Child_Of_Class(XS("RunService").c_str());
                if (!rs.Address)
                    rs = Globals::Datamodel.Find_First_Child(XS("RunService").c_str());
                if (rs.Address)
                {
                    const double hb = Driver->Read<double>(
                        rs.Address + Offsets::RunService::HeartbeatFPS);
                    if (std::isfinite(hb) && hb > 1.0 && hb < 2000.0)
                        sample = static_cast<float>(hb);
                }
            }

            if (sample <= 1.f)
            {
                const std::uintptr_t base = Driver->Get_Module();
                if (base)
                {
                    const std::uintptr_t ts = Driver->Read<std::uintptr_t>(
                        base + Offsets::TaskScheduler::Pointer);
                    if (ts > 0x10000)
                    {
                        const double period = Driver->Read<double>(
                            ts + Offsets::TaskScheduler::MaxFPS);
                        if (std::isfinite(period) && period > 0.0004 && period < 1.0)
                            sample = static_cast<float>(1.0 / period);
                    }
                }
            }
        }

        if (sample > 1.f)
            smooth = smooth * 0.7f + sample * 0.3f;
        return smooth;
    }

    void Render_Watermark()
    {
        // FPS barcode watermark removed from the overlay.
        return;

        if (!Is_Roblox_Focused())
        {
            return;
        }

        ImDrawList* Draw = ImGui::GetForegroundDrawList();

        const float client_fps = Read_Client_Fps();
        const char* title = Globals::Settings::Watermark_Title;
        if (!title || !title[0])
            title = XS("Module").c_str();

        char text[96]{};
        std::snprintf(text, sizeof(text), XS("%s - fps - %d").c_str(), title, (int)(client_fps + 0.5f));

        ImFont* fnt = font.spacegrotesk_medium[1] ? font.spacegrotesk_medium[1] : ImGui::GetFont();
        const float font_sz = fnt ? fnt->FontSize : ImGui::GetFontSize();
        ImGui::PushFont(fnt);
        const ImVec2 text_sz = ImGui::CalcTextSize(text);
        ImGui::PopFont();

        const float pad_x = 14.f;
        const float pad_y = 8.f;
        const float dash_h = 10.f;
        const float box_w = text_sz.x + pad_x * 2.f;
        const float box_h = text_sz.y + pad_y * 2.f + dash_h;
        const ImVec2 disp = ImGui::GetIO().DisplaySize;

        float x = Globals::Settings::Watermark_X;
        float y = Globals::Settings::Watermark_Y;
        if (x < 0.f)
            x = (disp.x - box_w) * 0.5f;
        if (y < 0.f)
            y = 12.f;
        x = ImClamp(x, 4.f, ImMax(4.f, disp.x - box_w - 4.f));
        y = ImClamp(y, 4.f, ImMax(4.f, disp.y - box_h - 4.f));

        const bool menu_open = Graphic && Graphic->Running;
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        ImVec2 p0(x, y);
        ImVec2 p1(x + box_w, y + box_h);
        static bool wm_dragging = false;
        static ImVec2 wm_grab{};

        if (menu_open)
        {
            const bool over = mouse.x >= p0.x && mouse.x <= p1.x && mouse.y >= p0.y && mouse.y <= p1.y;
            if (wm_dragging)
            {
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
                {
                    x = mouse.x - wm_grab.x;
                    y = mouse.y - wm_grab.y;
                    x = ImClamp(x, 4.f, ImMax(4.f, disp.x - box_w - 4.f));
                    y = ImClamp(y, 4.f, ImMax(4.f, disp.y - box_h - 4.f));
                    Globals::Settings::Watermark_X = x;
                    Globals::Settings::Watermark_Y = y;
                    p0 = ImVec2(x, y);
                    p1 = ImVec2(x + box_w, y + box_h);
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
                }
                else
                {
                    wm_dragging = false;
                }
            }
            else if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                wm_dragging = true;
                wm_grab = ImVec2(mouse.x - x, mouse.y - y);
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            }
            else if (over)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            }
        }
        else
        {
            wm_dragging = false;
        }

        const ImU32 bg = IM_COL32(18, 18, 20, 220);
        const ImU32 border = IM_COL32(55, 55, 60, 255);

        Draw->AddRectFilled(p0, p1, bg, 5.f);
        Draw->AddRect(p0, p1, border, 5.f, 0, 1.f);
        if (menu_open && (wm_dragging ||
            (mouse.x >= p0.x && mouse.x <= p1.x && mouse.y >= p0.y && mouse.y <= p1.y)))
            Draw->AddRect(p0, p1, IM_COL32(180, 120, 210, wm_dragging ? 200 : 110), 5.f, 0, 1.4f);

        const ImVec2 tpos(x + pad_x, y + pad_y);
        const ImU32 outline = IM_COL32(0, 0, 0, 220);
        const ImU32 col = IM_COL32(255, 255, 255, 255);
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                if (dx || dy)
                    Draw->AddText(fnt, font_sz, ImVec2(tpos.x + dx, tpos.y + dy), outline, text);
        Draw->AddText(fnt, font_sz, tpos, col, text);

        const float dash_y = p1.y - 8.f;
        const float dash_x0 = p0.x + pad_x;
        const float dash_w = box_w - pad_x * 2.f;
        const int dashes = 22;
        const float gap = 2.f;
        const float dw = (dash_w - gap * (dashes - 1)) / dashes;
        const ImU32 dash_col = ImGui::ColorConvertFloat4ToU32(ui::colors::main);
        for (int i = 0; i < dashes; ++i)
        {
            const float bx = dash_x0 + i * (dw + gap);
            Draw->AddRectFilled(ImVec2(bx, dash_y - 3.f), ImVec2(bx + dw, dash_y), dash_col, 1.f);
        }

    }

    void Render_Display_FPS()
    {
        if (!Globals::Settings::DisplayFPS_Enabled)
        {
            return;
        }

        if (!Is_Roblox_Focused())
        {
            return;
        }

        const float client_fps = Read_Client_Fps();

        char fps_buf[32]{};
        std::snprintf(fps_buf, sizeof(fps_buf), XS("%d fps").c_str(), (int)(client_fps + 0.5f));

        const float scale = ImClamp(Globals::Settings::DisplayFPS_Size, 0.4f, 3.f);

        // Sits above the keybinds overlay (both anchored around the vertical
        // centre); draggable anywhere and the position is remembered.
        ImGui::SetNextWindowPos(ImVec2(15.f, ImGui::GetIO().DisplaySize.y * 0.5f - 150.f),
            ImGuiCond_FirstUseEver, ImVec2(0.f, 0.f));

        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoFocusOnAppearing;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.f, 3.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.f, 0.f, 0.f, 0.f));

        if (ImGui::Begin(XS("DisplayFPS_Overlay").c_str(), nullptr, flags))
        {
            ImFont* fnt = font.spacegrotesk_medium[1] ? font.spacegrotesk_medium[1] : ImGui::GetFont();
            const float font_sz = (fnt ? fnt->FontSize : ImGui::GetFontSize()) * scale;
            const ImVec2 txt_sz = fnt
                ? fnt->CalcTextSizeA(font_sz, FLT_MAX, 0.f, fps_buf)
                : ImGui::CalcTextSize(fps_buf);

            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::Dummy(txt_sz);

            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImU32 outline = IM_COL32(0, 0, 0, 220);
            const ImU32 col = ImGui::ColorConvertFloat4ToU32(ui::colors::main);
            for (int dx = -1; dx <= 1; ++dx)
                for (int dy = -1; dy <= 1; ++dy)
                    if (dx || dy)
                        dl->AddText(fnt, font_sz, ImVec2(p.x + dx, p.y + dy), outline, fps_buf);
            dl->AddText(fnt, font_sz, p, col, fps_buf);
        }
        ImGui::End();

        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
    }

    void Render_Features_List()
    {
        Globals::Settings::Show_Features_List = false;
        if (!Globals::Settings::Show_Features_List)
        {
            return;
        }

        // Default: right side of the screen (matches typical in-game placement).
        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(screen.x - 128.f, screen.y * 0.32f), ImGuiCond_FirstUseEver);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f, 6.f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f, 2.f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.04f, 0.04f, 0.05f, 0.82f));
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoFocusOnAppearing;

        const std::string window_id = XS("Features_Overlay");
        const std::string title = XS("features");
        if (ImGui::Begin(window_id.c_str(), nullptr, flags))
        {
            std::vector<std::string> rows;
            auto add = [&](const std::string& name, bool on)
            {
                if (on)
                    rows.push_back(name);
            };
            add(XS("aimbot"), Globals::Settings::Aimbot);
            add(XS("silent"), Globals::Settings::Silent_Aim);
            add(XS("trigger"), Globals::Settings::Triggerbot);
            add(XS("autoshoot"), Globals::Settings::AutoShoot_Enabled);
            add(XS("hit sound"), Globals::Settings::Hitsound);
            add(XS("hit tracers"), Globals::Settings::Hit_Tracers);
            add(XS("box"), Globals::Visuals::Box);
            add(XS("name"), Globals::Visuals::Name);
            add(XS("skeleton"), Globals::Visuals::Skeleton);
            add(XS("chams"), Globals::Visuals::Chams);
            add(XS("world chams"), Globals::Visuals::World_Chams);
            add(XS("map chams"), Globals::Visuals::Map_Chams);
            add(XS("china hat"), Globals::Visuals::ChinaHat);
            add(XS("sonar"), Globals::Visuals::Sonar);
            add(XS("radar"), Globals::Visuals::Radar);
            add(XS("trail"), Globals::Visuals::Trail);
            add(XS("fly"), Globals::Settings::Fly_Enabled);
            add(XS("walkspeed"), Globals::Settings::WalkSpeed_Enabled);
            const std::string none = XS("none");
            float line_w = ImGui::CalcTextSize(title.c_str()).x;
            if (rows.empty())
                line_w = ImMax(line_w, ImGui::CalcTextSize(none.c_str()).x);
            else
            {
                for (const std::string& row : rows)
                    line_w = ImMax(line_w, ImGui::CalcTextSize(row.c_str()).x);
            }

            ImGui::TextUnformatted(title.c_str());
            const ImVec2 title_min = ImGui::GetItemRectMin();
            const ImVec2 title_max = ImGui::GetItemRectMax();
            ImGui::Dummy(ImVec2(line_w, 3.f));
            const float line_y = title_max.y + 2.f;
            ImGui::GetWindowDrawList()->AddLine(
                ImVec2(title_min.x, line_y),
                ImVec2(title_min.x + line_w, line_y),
                IM_COL32(255, 255, 255, 70), 1.f);

            if (rows.empty())
                ImGui::TextUnformatted(none.c_str());
            else
            {
                for (const std::string& row : rows)
                    ImGui::TextUnformatted(row.c_str());
            }
        }
        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(3);
    }

    // Ported from blabla draw_keybind_list — "[ Mode ] Name - Key" rows.
    void Render_Keybinds()
    {

        enum class ModeOrder : int { ToggleHoldAlways, HoldToggleAlways, HoldToggle };

        auto mode_label = [](int mode, ModeOrder order) -> const char*
        {
            switch (order)
            {
            case ModeOrder::HoldToggleAlways:
                return mode == 0 ? "Hold" : (mode == 1 ? "Toggle" : "Always");
            case ModeOrder::HoldToggle:
                return mode == 0 ? "Hold" : "Toggle";
            case ModeOrder::ToggleHoldAlways:
            default:
                return mode == 0 ? "Toggle" : (mode == 1 ? "Hold" : "Always");
            }
        };

        // Neverlose-style: only rows that are currently on (active / Always).
        // Always-mode counts as active whenever the feature is enabled.
        struct Row { std::string mode; std::string name; std::string key; };
        std::vector<Row> rows;

        auto Push = [&](const std::string& name, bool enabled, bool active, int mode,
            ModeOrder order, int vk)
        {
            if (!enabled)
                return;
            const bool always = (order != ModeOrder::HoldToggle && mode == 2);
            if (!active && !always)
                return;
            const char* ml = mode_label(mode, order);
            std::string key = always ? XS("always") : ui::key_name(vk);
            if (!always && key.empty())
                key = XS("none");
            rows.push_back({ ml ? ml : "Hold", name, key });
        };

        const bool silent_target = Globals::Settings::Silent_Aim_Mode == 1;
        const int silent_vk = silent_target
            ? Globals::Settings::Silent_Aim_Target_Key
            : Globals::Settings::Silent_Aim_Key;

        Push(XS("Silent"), Globals::Settings::Silent_Aim, Globals::Settings::Silent_Aim_Key_Active,
            Globals::Settings::Silent_Aim_Key_Mode, ModeOrder::ToggleHoldAlways, silent_vk);
        Push(XS("Aimbot"), Globals::Settings::Aimbot, Globals::Settings::Aimbot_Key_Active.load(),
            Globals::Settings::Aimbot_Mode, ModeOrder::HoldToggleAlways, Globals::Settings::Aimbot_Key);
        Push(XS("Trigger"), Globals::Settings::Triggerbot, Globals::Settings::Triggerbot_Key_Active,
            Globals::Settings::Triggerbot_Mode, ModeOrder::HoldToggleAlways, Globals::Settings::Triggerbot_Key);
        Push(XS("Autoshoot"), Globals::Settings::AutoShoot_Enabled, Globals::Settings::AutoShoot_Key_Active.load(),
            Globals::Settings::AutoShoot_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::AutoShoot_Key);
        Push(XS("Orbit"), Globals::Settings::Orbit_Enabled, Globals::Settings::Orbit_Key_Active.load(),
            Globals::Settings::Orbit_Mode, ModeOrder::HoldToggle, Globals::Settings::Orbit_Key);
        Push(XS("Fly"), Globals::Settings::Fly_Enabled, Globals::Settings::Fly_Key_Active.load(),
            Globals::Settings::Fly_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::Fly_Key);
        Push(XS("Noclip"), Globals::Settings::Noclip_Enabled, Globals::Settings::Noclip_Key_Active.load(),
            Globals::Settings::Noclip_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::Noclip_Key);
        Push(XS("Jump"), Globals::Settings::Jump_Enabled, Globals::Settings::Jump_Key_Active.load(),
            Globals::Settings::Jump_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::Jump_Key);
        Push(XS("Freecam"), Globals::Settings::Freecam_Enabled, Globals::Settings::Freecam_Key_Active.load(),
            Globals::Settings::Freecam_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::Freecam_Key);
        Push(XS("Walkspeed"), Globals::Settings::WalkSpeed_Enabled, Globals::Settings::WalkSpeed_Key_Active.load(),
            Globals::Settings::WalkSpeed_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::WalkSpeed_Key);
        Push(XS("Gravity"), Globals::Settings::Gravity_Enabled, Globals::Settings::Gravity_Key_Active.load(),
            Globals::Settings::Gravity_Key_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::Gravity_Key);
        Push(XS("Zoom"), Globals::Settings::Zoom_Enabled, Globals::Settings::Zoom_Key_Active.load(),
            Globals::Settings::Zoom_Key_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::Zoom_Key);
        Push(XS("Trail"), Globals::Visuals::Trail, Globals::Visuals::Trail_Key_Active.load(),
            Globals::Visuals::Trail_Mode, ModeOrder::ToggleHoldAlways, Globals::Visuals::Trail_Key);
        Push(XS("Inf Jump"), Globals::Settings::InfJump_Enabled, Globals::Settings::InfJump_Key_Active.load(),
            Globals::Settings::InfJump_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::InfJump_Key);
        Push(XS("Macro"), Globals::Settings::Macro_Enabled, Globals::Settings::Macro_Key_Active.load(),
            Globals::Settings::Macro_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::Macro_Key);
        Push(XS("Teleport"), Globals::Settings::TeleportTo_Enabled, Globals::Settings::TeleportTo_Key_Active.load(),
            Globals::Settings::TeleportTo_Mode, ModeOrder::HoldToggle, Globals::Settings::TeleportTo_Key);
        Push(XS("TP Back"), Globals::Settings::TpBack_Enabled, Globals::Settings::TpBack_Key_Active.load(),
            Globals::Settings::TpBack_Mode, ModeOrder::ToggleHoldAlways, Globals::Settings::TpBack_Key);
        Push(XS("Void Hide"), Globals::Settings::VoidHide_Enabled, Globals::Settings::VoidHide_Key_Active.load(),
            Globals::Settings::VoidHide_Mode, ModeOrder::HoldToggle, Globals::Settings::VoidHide_Key);
        Push(XS("Void Spam"), Globals::Settings::VoidSpam_Enabled, Globals::Settings::VoidSpam_Key_Active.load(),
            Globals::Settings::VoidSpam_Mode, ModeOrder::HoldToggle, Globals::Settings::VoidSpam_Key);
        Push(XS("Bush Hide"), Globals::Settings::BushHide_Enabled, Globals::Settings::BushHide_Key_Active.load(),
            Globals::Settings::BushHide_Mode, ModeOrder::HoldToggle, Globals::Settings::BushHide_Key);
        Push(XS("Freeze"), Globals::Settings::FreezePlayer_Enabled, Globals::Settings::FreezePlayer_Key_Active.load(),
            Globals::Settings::FreezePlayer_Mode, ModeOrder::HoldToggle, Globals::Settings::FreezePlayer_Key);
        Push(XS("Anti Aim"), Globals::Settings::AntiAim_Enabled, Globals::Settings::AntiAim_Key_Active.load(),
            Globals::Settings::AntiAim_Mode, ModeOrder::HoldToggle, Globals::Settings::AntiAim_Key);
        Push(XS("Desync"), Globals::Settings::Desync_Enabled, Globals::Settings::Desync_Key_Active.load(),
            Globals::Settings::Desync_Mode, ModeOrder::HoldToggleAlways, Globals::Settings::Desync_Key);
        Push(XS("Spinbot"), Globals::Settings::Spinbot_Enabled, Globals::Settings::Spinbot_Key_Active.load(),
            Globals::Settings::Spinbot_Mode, ModeOrder::HoldToggleAlways, Globals::Settings::Spinbot_Key);

        // No empty "nothing enabled" card — hide until something is actually on.
        if (rows.empty())
        {
            return;
        }

        ImFont* font_ui = ImGui::GetFont();
        if (font.spacegrotesk_medium[1])
            font_ui = font.spacegrotesk_medium[1];
        const float title_sz = font_ui ? font_ui->FontSize : 14.f;
        const float row_sz = font_ui ? ImMax(13.f, font_ui->FontSize) : 14.f;

        constexpr float list_w = 250.f;
        constexpr float header_h = 32.f;
        constexpr float pad = 12.f;
        constexpr float rounding = 10.f;
        constexpr float icon_size = 14.f;
        const float row_h = row_sz + 10.f;
        const float list_h = header_h + 10.f + row_h * (float)rows.size() + 10.f;

        const ImVec2 screen = ImGui::GetIO().DisplaySize;
        float def_y = 14.f;
        {
            float sx0 = 0.f, sy0 = 0.f, sx1 = 0.f, sy1 = 0.f;
            if (SpotifyOverlay::PanelRect(sx0, sy0, sx1, sy1))
            {
                def_y = sy0 - 14.f - list_h;
                if (def_y < 8.f)
                    def_y = sy1 + 14.f;
            }
        }
        ImGui::SetNextWindowPos(ImVec2(14.f, def_y), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(list_w, list_h), ImGuiCond_Always);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, rounding);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.06f, 0.06f, 0.07f, 0.96f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, 0.22f));

        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
            ImGuiWindowFlags_NoNav;

        if (ImGui::Begin(XS("##keybind_list").c_str(), nullptr, flags))
        {
            ImGui::InvisibleButton(XS("##kb_drag").c_str(), ImVec2(list_w, list_h));
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
            {
                const ImVec2 delta = ImGui::GetIO().MouseDelta;
                ImGui::SetWindowPos(ImGui::GetWindowPos() + delta);
            }

            ImDrawList* draw = ImGui::GetForegroundDrawList();
            const ImVec2 origin = ImGui::GetWindowPos();
            const float width = ImGui::GetWindowSize().x;

            const ImU32 col_panel = IM_COL32(12, 12, 14, 245);
            const ImU32 col_header_bg = IM_COL32(22, 22, 26, 255);
            const ImU32 col_divider = IM_COL32(255, 255, 255, 40);
            const ImU32 col_border = IM_COL32(255, 255, 255, 55);
            const ImU32 col_title = IM_COL32(255, 255, 255, 255);
            const ImU32 col_active = IM_COL32(255, 255, 255, 255);
            const ImU32 col_mode = IM_COL32(166, 204, 214, 255);

            draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + list_h), col_panel, rounding);
            draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + header_h),
                col_header_bg, rounding, ImDrawFlags_RoundCornersTop);
            draw->AddRect(origin, ImVec2(origin.x + width, origin.y + list_h), col_border, rounding, 0, 1.2f);

            const float icon_y = origin.y + (header_h - icon_size) * 0.5f;
            const ImVec2 ik0(origin.x + pad, icon_y);
            const ImVec2 ik1(ik0.x + icon_size, ik0.y + icon_size);
            draw->AddRect(ik0, ik1, col_title, 2.f, 0, 1.4f);
            draw->AddLine(ImVec2(ik0.x + 2.5f, ik0.y + 4.5f), ImVec2(ik1.x - 2.5f, ik0.y + 4.5f), col_title, 1.2f);
            draw->AddLine(ImVec2(ik0.x + 2.5f, ik0.y + 7.5f), ImVec2(ik1.x - 2.5f, ik0.y + 7.5f), col_title, 1.2f);
            draw->AddRectFilled(ImVec2(ik0.x + 3.5f, ik0.y + 10.f), ImVec2(ik1.x - 3.5f, ik0.y + 12.f), col_title, 1.f);

            const float title_x = origin.x + pad + icon_size + 7.f;
            const std::string title = XS("Keybind List");
            draw->AddText(font_ui, title_sz,
                ImVec2(title_x, origin.y + (header_h - title_sz) * 0.5f),
                col_title, title.c_str());

            draw->AddLine(
                ImVec2(origin.x + pad, origin.y + header_h),
                ImVec2(origin.x + width - pad, origin.y + header_h),
                col_divider, 1.f);

            float y = origin.y + header_h + 10.f;
            for (const Row& r : rows)
            {
                char mode_buf[32];
                std::snprintf(mode_buf, sizeof(mode_buf), "[ %s ]", r.mode.c_str());
                draw->AddText(font_ui, row_sz, ImVec2(origin.x + pad, y), col_mode, mode_buf);

                const ImVec2 mode_size = font_ui->CalcTextSizeA(row_sz, FLT_MAX, 0.f, mode_buf);
                char rest[96];
                std::snprintf(rest, sizeof(rest), "%s - %s", r.name.c_str(), r.key.c_str());
                draw->AddText(font_ui, row_sz,
                    ImVec2(origin.x + pad + mode_size.x + 6.f, y),
                    col_active, rest);

                y += row_h;
            }
        }
        ImGui::End();

        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);
    }
}

void Graphics::Render_Visuals()
{
    try { SilentAim::Begin_Esp_Draw(); } catch (...) { }
    try { Visuals::RunService(); } catch (...) { }
    try { ChinaHat::RunService(); } catch (...) { }
    try { Sonar::RunService(); } catch (...) { }
    try { Chams::Render(); } catch (...) { }
    try { Trail::RunService(); } catch (...) { }
    try { Weather::RunService(); } catch (...) { }
    try { Radar::RunService(); } catch (...) { }
    try { SilentAim::End_Esp_Draw(); } catch (...) { }
    try { Triggerbot::RunService(); } catch (...) { }
    try { SilentAim::RunService(); } catch (...) { }
    try { Aimbot::RunService(); } catch (...) { }
    try { HitTracer::Draw(); } catch (...) { }
    try { MM2::OnRenderFrame(); } catch (...) { }
    try { BladeBall::RenderEsp(); } catch (...) { }
    try { TpBack::OnRenderFrame(); } catch (...) { }
    try { Desync::OnRenderFrame(); } catch (...) { }
    // Spotify player is the menu widget (Settings → Spotify Player); no separate overlay.

    // Keybinds before Safe Mode wipe so Always/active rows still reflect what the menu has on.
    if (Globals::Settings::Show_Keybinds_List)
        Render_Keybinds();

    Globals::Settings::EnforceSafeModeRage();

    try { Render_Features_List(); } catch (...) { }
    try { Render_Watermark(); } catch (...) { }
    {
        const bool game_fg = Is_Roblox_Or_Overlay_Fg(Detail ? Detail->Window : nullptr);
        try { LogoOverlay::Render(game_fg || Running, Running); }
        catch (...) { }
    }
    Globals::Settings::DisplayFPS_Enabled = false;
    if (!Running)
        ui::render_notification(); 
}

#pragma optimize("", on)
