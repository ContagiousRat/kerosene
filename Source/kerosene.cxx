#include <iostream>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cwctype>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <intrin.h>
#include <windows.h>
#include <winhttp.h>

#include "Driver/Driver.h"
#include "Core/RobloxClient.h"
#include "Globals.hxx"
#include "Miscellaneous/Output/Output.h"
#include "Core/Graphics/Graphics.h"
#include "Engine/Engine.h"
#include "Engine/Offsets/OffsetsAutoUpdate.h"
#include "Core/Features/Cache/Cache.h"
#include "Core/Features/Cheats/Visuals/Visuals.h"
#include "Core/Features/Cheats/WallCheck/MapParser.h"
#include "Core/Features/Cheats/SkinChanger/SkinChanger.h"
#include "Core/Features/Cheats/FOVChanger/FOVChanger.h"
#include "Core/Features/Cheats/Ambient/Ambient.h"
#include "Core/Features/Cheats/Shadows/Shadows.h"
#include "Core/Features/Cheats/Fog/Fog.h"
#include "Core/Features/Cheats/Exposure/Exposure.h"
#include "Core/Features/Cheats/Skybox/Skybox.h"
#include "Core/Features/Cheats/Tickrate/Tickrate.h"
#include "Core/Features/Cheats/MaxFPS/MaxFPS.h"
#include "Core/Features/Cheats/AnimChanger/AnimChanger.h"
#include "Core/Features/Cheats/Arsenal/Arsenal.h"
#include "Core/Features/Cheats/CounterBlox/CounterBlox.h"
#include "Core/Features/Cheats/MM2/MM2.h"
#include "Core/Features/Cheats/BladeBall/BladeBall.h"
#include "Core/Features/Cheats/Rivals/Rivals.h"
#include "Core/Features/Cheats/Rivals/SkinChanger/SkinChanger.h"
#include "Core/Features/Cheats/HipHeight/HipHeight.h"
#include "Core/Features/Cheats/HitboxExpander/HitboxExpander.h"
#include "Core/Features/Cheats/AntiAim/AntiAim.h"
#include "Core/Features/Cheats/Desync/Desync.h"
#include "Core/Features/Cheats/Aimbot/Aimbot.h"
#include "Core/Features/Cheats/TpBack/TpBack.h"
#include "Core/Features/Cheats/VoidHide/VoidHide.h"
#include "Core/Features/Cheats/Bloxstrike/Bloxstrike.h"
#include "Core/Features/Cheats/BushHide/BushHide.h"
#include "Core/Features/Cheats/TeleportTo/TeleportTo.h"
#include "Core/Features/Cheats/FreezePlayer/FreezePlayer.h"
#include "Core/Features/Cheats/Headless/Headless.h"
#include "Core/Features/Cheats/Korblox/Korblox.h"
#include "Core/Features/Cheats/AntiAFK/AntiAFK.h"
#include "Core/Features/Cheats/DaHood/AntiStomp.h"
#include "Core/Features/Cheats/DaHood/InventorySorter.h"
#include "Core/Features/Cheats/Visuals/WorldChams/WorldChams.h"
#include "Core/Features/Cheats/Visuals/NativeChams/NativeChams.h"
#include "Core/Features/Cheats/Visuals/EngineChams/EngineChams.h"
#include "Core/Features/Cheats/Visuals/SkyShader/SkyShader.h"
#include "Core/Features/Cheats/Notifications/Notifications.h"
#include "Core/Features/Cheats/Spinbot/Spinbot.h"
#include "Core/Features/Cheats/Orbit/Orbit.h"
#include "Core/Features/Cheats/Fly/Fly.h"
#include "Core/Features/Cheats/Noclip/Noclip.h"
#include "Core/Features/Cheats/Gravity/Gravity.h"
#include "Core/Features/Cheats/WalkSpeed/WalkSpeed.h"
#include "Core/Features/Cheats/JumpPower/JumpPower.h"
#include "Core/Features/Cheats/Freecam/Freecam.h"
#include "Core/Features/Cheats/InfJump/InfJump.h"
#include "Core/Features/Cheats/Macro/Macro.h"
#include "Core/Features/Cheats/HitSound/HitSound.h"
#include "Core/Features/Cheats/HitTracer/HitTracer.h"
#include "Core/Features/Cheats/RapidFire/RapidFire.h"
#include "Core/Features/Cheats/AutoShoot/AutoShoot.h"
#include "Core/Features/PlayerActions/PlayerActions.h"
#include "Core/Config.h"
#include "Core/WebAuth/skStr.h"


#pragma optimize("", off)

#include <ShlObj.h>
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "advapi32.lib")

static bool s_Console_Visible = true;
static std::atomic<int> s_Console_Gen{ 0 };
static bool s_Tray_Active = true;
static std::mutex s_Console_Mutex;
static bool s_Console_Work_Pending = false;

static void Attach_Console_Streams()
{
    FILE* fp = nullptr;
    freopen_s(&fp, XS("CONIN$").c_str(), "r", stdin);
    freopen_s(&fp, XS("CONOUT$").c_str(), "w", stdout);
    freopen_s(&fp, XS("CONOUT$").c_str(), "w", stderr);
    std::ios::sync_with_stdio(true);
}

static void Kill_Console_Completely()
{
    
    s_Console_Gen.fetch_add(1);
    if (HWND console = GetConsoleWindow())
    {
        ShowWindow(console, SW_HIDE);
        FreeConsole();
    }
    
    if (GetConsoleWindow())
        FreeConsole();
}

static const char* k_Boot_Banner[] = {
    "        __                     _",
    "  _____/ /_  _________  ____  (_)____",
    " / ___/ __ \\/ ___/ __ \\/ __ \\/ / ___/",
    "/ /__/ / / / /  / /_/ / / / / / /__",
    "\\___/_/ /_/_/   \\____/_/ /_/_/\\___/",
};

static void Style_Boot_Console()
{
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut && hOut != INVALID_HANDLE_VALUE)
    {
        DWORD mode = 0;
        if (GetConsoleMode(hOut, &mode))
            SetConsoleMode(hOut, mode | 0x0004);
    }
    if (HWND cw = GetConsoleWindow())
    {
        // Solid black console, compact size like the reference (not transparent / not huge).
        LONG ex = GetWindowLongW(cw, GWL_EXSTYLE);
        SetWindowLongW(cw, GWL_EXSTYLE, (ex & ~WS_EX_LAYERED));
        if (hOut && hOut != INVALID_HANDLE_VALUE)
        {
            SMALL_RECT tiny{ 0, 0, 1, 1 };
            SetConsoleWindowInfo(hOut, TRUE, &tiny);
            COORD buf{ 68, 18 };
            SetConsoleScreenBufferSize(hOut, buf);
            SMALL_RECT win{ 0, 0, 67, 17 };
            SetConsoleWindowInfo(hOut, TRUE, &win);
            CONSOLE_SCREEN_BUFFER_INFO bi{};
            if (GetConsoleScreenBufferInfo(hOut, &bi))
            {
                COORD exact{
                    (SHORT)(bi.srWindow.Right - bi.srWindow.Left + 1),
                    (SHORT)(bi.srWindow.Bottom - bi.srWindow.Top + 1)
                };
                SetConsoleScreenBufferSize(hOut, exact);
            }
            ShowScrollBar(cw, SB_BOTH, FALSE);
            CONSOLE_FONT_INFOEX fi{};
            fi.cbSize = sizeof(fi);
            fi.dwFontSize.X = 0;
            fi.dwFontSize.Y = 16;
            fi.FontFamily = FF_DONTCARE;
            fi.FontWeight = FW_NORMAL;
            wcsncpy_s(fi.FaceName, LF_FACESIZE, XSWL(L"Consolas").c_str(), _TRUNCATE);
            SetCurrentConsoleFontEx(hOut, FALSE, &fi);
        }
        RECT rc{};
        if (GetWindowRect(cw, &rc))
        {
            const int ww = rc.right - rc.left;
            const int wh = rc.bottom - rc.top;
            SetWindowPos(cw, nullptr, 24, 24, ww, wh, SWP_NOZORDER);
        }
    }
}

static void Console_Type(const std::string& text, int gen, int ms)
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    for (unsigned char ch : text)
    {
        if (s_Console_Gen.load() != gen || !GetConsoleWindow())
            return;
        DWORD wr = 0;
        char c = (char)ch;
        WriteConsoleA(out, &c, 1, &wr, nullptr);
        Sleep((DWORD)ms);
    }
}

static std::string Console_HttpGet(const std::wstring& host, const std::wstring& path)
{
    std::string out;
    HINTERNET net = WinHttpOpen(
        L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0);
    if (!net)
        return out;
    DWORD prot = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(net, WINHTTP_OPTION_SECURE_PROTOCOLS, &prot, sizeof(prot));
    WinHttpSetTimeouts(net, 2000, 2000, 4000, 4000);
    HINTERNET con = WinHttpConnect(net, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!con)
    {
        WinHttpCloseHandle(net);
        return out;
    }
    HINTERNET req = WinHttpOpenRequest(con, L"GET", path.c_str(), 0, 0, 0, WINHTTP_FLAG_SECURE);
    if (!req)
    {
        WinHttpCloseHandle(con);
        WinHttpCloseHandle(net);
        return out;
    }
    if (WinHttpSendRequest(req, 0, 0, 0, 0, 0, 0) && WinHttpReceiveResponse(req, 0))
    {
        for (;;)
        {
            DWORD av = 0;
            if (!WinHttpQueryDataAvailable(req, &av) || !av)
                break;
            if (out.size() + av > 256 * 1024)
                break;
            const size_t at = out.size();
            out.resize(at + av);
            DWORD rd = 0;
            if (!WinHttpReadData(req, out.data() + at, av, &rd))
            {
                out.resize(at);
                break;
            }
            out.resize(at + rd);
        }
    }
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(net);
    return out;
}

static std::string Console_JsonString(const std::string& body, const char* key)
{
    const std::string pat = std::string("\"") + key + "\"";
    size_t p = body.find(pat);
    if (p == std::string::npos)
        return {};
    p += pat.size();
    while (p < body.size() && (body[p] == ' ' || body[p] == '\t' || body[p] == ':'))
        ++p;
    if (p >= body.size() || body[p] != '"')
        return {};
    ++p;
    std::string out;
    while (p < body.size() && body[p] != '"')
    {
        if (body[p] == '\\' && p + 1 < body.size())
        {
            out.push_back(body[p + 1]);
            p += 2;
            continue;
        }
        out.push_back(body[p++]);
    }
    return out;
}

static void Console_WriteRow(HANDLE out, SHORT row, const std::string& text, WORD attr)
{
    // Write cells in place. Moving the cursor every tick was the flicker.
    std::string line = text;
    if (line.size() > 67)
        line.resize(67);
    if (line.size() < 67)
        line.append(67 - line.size(), ' ');
    COORD c{ 0, row };
    DWORD wr = 0;
    WriteConsoleOutputCharacterA(out, line.c_str(), (DWORD)line.size(), c, &wr);
    FillConsoleOutputAttribute(out, attr, (DWORD)line.size(), c, &wr);
}

static std::string Console_SessionText(std::chrono::steady_clock::time_point start)
{
    if (start.time_since_epoch().count() == 0)
        return "0s";
    const auto secs = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - start).count();
    if (secs < 0)
        return "0s";
    const long long s = (long long)secs;
    const long long h = s / 3600;
    const long long m = (s % 3600) / 60;
    const long long r = s % 60;
    char buf[64]{};
    if (h > 0)
        std::snprintf(buf, sizeof(buf), "%lldh %lldm %llds", h, m, r);
    else if (m > 0)
        std::snprintf(buf, sizeof(buf), "%lldm %llds", m, r);
    else
        std::snprintf(buf, sizeof(buf), "%llds", r);
    return buf;
}

static void Console_Story(int gen)
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE)
        return;

    DWORD in_mode = 0;
    if (in && in != INVALID_HANDLE_VALUE && GetConsoleMode(in, &in_mode))
    {
        DWORD next = in_mode | ENABLE_MOUSE_INPUT | ENABLE_EXTENDED_FLAGS | ENABLE_PROCESSED_INPUT;
        next &= ~ENABLE_QUICK_EDIT_MODE;
        SetConsoleMode(in, next);
    }

    std::string who = "there";

    auto put = [&](const char* s) {
        DWORD wr = 0;
        WriteConsoleA(out, s, (DWORD)std::strlen(s), &wr, nullptr);
    };

    put("\033[97m");
    Console_Type(std::string("Welcome ") + who + " to Module.wtf", gen, 8);
    put("\033[0m\n");
    if (s_Console_Gen.load() != gen)
        return;

    put("\033[38;2;130;143;168m");
    const std::string prefix = "if any support is needed open a ticket at ";
    Console_Type(prefix, gen, 6);
    put("\033[97m");
    if (s_Console_Gen.load() != gen)
        return;

    CONSOLE_SCREEN_BUFFER_INFO link_info{};
    GetConsoleScreenBufferInfo(out, &link_info);
    const SHORT link_row = link_info.dwCursorPosition.Y;
    const SHORT link_col = link_info.dwCursorPosition.X;
    const char* link_label = "discord.gg/modulewtf";
    const int link_len = (int)std::strlen(link_label);

    put("\033]8;;https://discord.gg/modulewtf\033\\");
    Console_Type(link_label, gen, 6);
    put("\033]8;;\033\\\033[0m\n\n");
    if (s_Console_Gen.load() != gen)
        return;

    struct OffLine { const char* label; bool ok; unsigned long long value; bool hex; };
    const OffLine offs[] = {
        { "Process", true, (unsigned long long)Driver->Get_Process(), false },
        { "Attached", true, (unsigned long long)Driver->Get_Handle(), true },
        { "Base", true, (unsigned long long)Driver->Get_Module(), true },
        { "Datamodel", false, (unsigned long long)Globals::Datamodel.Address, true },
        { "VisualEngine", false, (unsigned long long)Globals::VisualEngine.Address, true },
        { "Players", false, (unsigned long long)Globals::Players.Address, true },
        { "LocalPlayer", false, (unsigned long long)Globals::LocalPlayer.Player.Address, true },
        { "Workspace", false, (unsigned long long)Globals::Workspace.Address, true },
        { "Camera", false, (unsigned long long)Globals::Camera.Address, true },
        { "Lighting", false, (unsigned long long)Globals::Lighting.Address, true },
    };
    for (const OffLine& e : offs)
    {
        if (s_Console_Gen.load() != gen || !GetConsoleWindow())
            return;
        char val[32]{};
        if (e.hex)
            std::snprintf(val, sizeof(val), "0x%llx", e.value);
        else
            std::snprintf(val, sizeof(val), "%llu", e.value);
        put(e.ok ? "\033[92m[" : "\033[38;2;210;214;220m[");
        put("\033[97m");
        Console_Type(e.label, gen, 2);
        put(e.ok ? "\033[92m] " : "\033[38;2;210;214;220m] ");
        Console_Type(val, gen, 2);
        put("\033[0m\n");
    }
    put("\n");
    if (s_Console_Gen.load() != gen)
        return;

    CONSOLE_SCREEN_BUFFER_INFO live_info{};
    GetConsoleScreenBufferInfo(out, &live_info);
    const SHORT live_row = live_info.dwCursorPosition.Y;
    // Reserve the status rows so later writes never scroll the typed offsets.
    put("\n\n\n");

    CONSOLE_CURSOR_INFO cursor{};
    cursor.dwSize = 1;
    cursor.bVisible = FALSE;
    SetConsoleCursorInfo(out, &cursor);

    const WORD col_name = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY;
    const WORD col_game = FOREGROUND_GREEN | FOREGROUND_INTENSITY;
    const WORD col_time = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;

    std::uint64_t shown_place = 0;
    std::string place_name;
    std::chrono::steady_clock::time_point joined{};
    std::string prev_who, prev_game, prev_time;

    auto lookup_place = [](std::uint64_t place) -> std::string {
        const std::wstring q = std::to_wstring(place);
        std::string body = Console_HttpGet(L"games.roblox.com",
            L"/v1/games/multiget-place-details?placeIds=" + q);
        std::string name = Console_JsonString(body, "name");
        if (name.empty())
            name = Console_JsonString(body, "sourceName");
        if (name.empty())
        {
            body = Console_HttpGet(L"www.roblox.com",
                L"/places/api-get-details?assetId=" + q);
            name = Console_JsonString(body, "Name");
            if (name.empty())
                name = Console_JsonString(body, "name");
        }
        if (name.empty())
        {
            body = Console_HttpGet(L"apis.roblox.com",
                L"/universes/v1/places/" + q + L"/universe");
            const std::string uni = Console_JsonString(body, "universeId");
            if (!uni.empty())
            {
                std::wstring uq(uni.begin(), uni.end());
                body = Console_HttpGet(L"games.roblox.com", L"/v1/games?universeIds=" + uq);
                name = Console_JsonString(body, "name");
            }
        }
        return name;
    };

    while (s_Console_Gen.load() == gen && GetConsoleWindow())
    {
        if (in && in != INVALID_HANDLE_VALUE)
        {
            DWORD avail = 0;
            while (GetNumberOfConsoleInputEvents(in, &avail) && avail > 0)
            {
                INPUT_RECORD rec{};
                DWORD read = 0;
                if (!ReadConsoleInputA(in, &rec, 1, &read) || !read)
                    break;
                if (rec.EventType == MOUSE_EVENT
                    && (rec.Event.MouseEvent.dwButtonState & FROM_LEFT_1ST_BUTTON_PRESSED)
                    && rec.Event.MouseEvent.dwEventFlags == 0)
                {
                    const SHORT mx = rec.Event.MouseEvent.dwMousePosition.X;
                    const SHORT my = rec.Event.MouseEvent.dwMousePosition.Y;
                    if (my == link_row && mx >= link_col && mx < link_col + link_len)
                        ShellExecuteW(nullptr, L"open", L"https://discord.gg/modulewtf", nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
        }

        std::uint64_t place = 0;
        if (Globals::Datamodel.Address)
            place = Globals::Datamodel.Get_PlaceID();
        if (!place)
            place = Globals::GameID;
        if (place != shown_place)
        {
            shown_place = place;
            joined = place ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
            place_name = place ? lookup_place(place) : std::string();
        }

        const std::string display = Globals::LocalPlayer.Display_Name.empty()
            ? Globals::LocalPlayer.Name : Globals::LocalPlayer.Display_Name;
        const std::string user = Globals::LocalPlayer.Name;
        std::string who_line = display.empty() ? std::string("-") : display;
        if (!user.empty() && user != display)
            who_line += " (" + user + ")";

        std::string game_line = "-";
        if (place)
        {
            game_line = place_name.empty() ? std::string("place") : place_name;
            game_line += " (" + std::to_string(place) + ")";
        }
        const std::string played = place ? Console_SessionText(joined) : std::string("-");

        if (who_line != prev_who)
        {
            Console_WriteRow(out, live_row, who_line, col_name);
            prev_who = who_line;
        }
        if (game_line != prev_game)
        {
            Console_WriteRow(out, (SHORT)(live_row + 1), game_line, col_game);
            prev_game = game_line;
        }
        if (played != prev_time)
        {
            Console_WriteRow(out, (SHORT)(live_row + 2), played, col_time);
            prev_time = played;
        }

        Sleep(500);
    }
}

static void Console_Title_Animator()
{
    static const std::string kAlphabet = XS("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
    std::uint32_t rng = (std::uint32_t)GetTickCount64() | 1u;
    char title[48]{};
    for (;;)
    {
        if (!GetConsoleWindow())
            return;
        // Full random strings in the title bar (not single letters).
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        const int len = 22 + (int)(rng % 11); // 22..32 chars
        for (int i = 0; i < len; ++i)
        {
            rng ^= rng << 13;
            rng ^= rng >> 17;
            rng ^= rng << 5;
            title[i] = kAlphabet[(size_t)(rng % kAlphabet.size())];
        }
        title[len] = '\0';
        SetConsoleTitleA(title);
        Sleep(80);
    }
}

static void Ensure_Tray()
{
    if (!s_Tray_Active && Graphic)
    {
        Graphic->Create_Tray();
        s_Tray_Active = true;
    }
}

static void Apply_Console_Visibility()
{
    Kill_Console_Completely();
    Ensure_Tray();
}

static void Show_Console_Window()
{
    if (!GetConsoleWindow())
    {
        if (AllocConsole())
            Attach_Console_Streams();
    }
    if (HWND cw = GetConsoleWindow())
    {
        Output::Enable_Vt();
        Style_Boot_Console();
        ShowWindow(cw, SW_SHOW);
        static bool title_anim_started = false;
        if (!title_anim_started)
        {
            title_anim_started = true;
            std::thread(Console_Title_Animator).detach();
        }
        const int gen = s_Console_Gen.fetch_add(1) + 1;
        std::thread([gen]() { Console_Story(gen); }).detach();
    }
    s_Console_Visible = true;
}

static void Queue_Console_Visibility()
{
    std::lock_guard<std::mutex> Lock(s_Console_Mutex);
    if (s_Console_Work_Pending)
        return;

    s_Console_Work_Pending = true;
    std::thread([]()
    {
        Apply_Console_Visibility();

        std::lock_guard<std::mutex> Lock(s_Console_Mutex);
        s_Console_Work_Pending = false;
    }).detach();
}

static bool Console_Still_Open()
{
    return GetConsoleWindow() != nullptr;
}

static std::wstring To_Lower(const wchar_t* name)
{
    std::wstring out;
    if (!name)
        return out;
    out.resize(wcslen(name));
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = static_cast<wchar_t>(towlower(name[i]));
    return out;
}

static std::string Wide_To_Utf8(const std::wstring& w)
{
    if (w.empty())
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n : 0, '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

static std::wstring Utf8_To_Wide(const std::string& s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(n > 1 ? n - 1 : 0, L'\0');
    if (n > 1)
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), n);
    return out;
}


static void Tear_Down_Graphics()
{
    try { Graphic.reset(); }
    catch (...) {}
}

static void Exit_After_Wipe_Session()
{
    WorldChams::Shutdown();
    EngineChams::Shutdown();
    SkyShader::Shutdown();
    NativeChams::Shutdown();
}

std::int32_t main(std::int32_t argc, char* argv[])
{
    // Windows subsystem + no AllocConsole at boot — avoids the half-second CMD flash.
    // Console is only created later if an error path or Settings → show console needs it.
    s_Console_Visible = false;

    ConfigManager::EnsureModuleFolders();

    (void)argc;
    (void)argv;

    Globals::Settings::Reset_Features();
    Globals::BladeBall::Reset();
    Globals::Visuals::Reset_Features();

    // Stock / Bloxstrap / Fishstrap / Voidstrap / Ansel (eurotrucks2) clients.
    for (;;)
    {
        const RobloxClient::Found client = RobloxClient::FindRunning();
        if (client.pid != 0 &&
            !client.exe.empty() &&
            Driver->Attach_Process(client.exe) &&
            Driver->Find_Module(client.exe) != 0)
        {
            RobloxClient::Attached() = client;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }

    {
        std::string detected_version;

        
        {
            char exe_path_buf[MAX_PATH]{};
            DWORD path_size = MAX_PATH;
            if (QueryFullProcessImageNameA(Driver->Get_Handle(), 0, exe_path_buf, &path_size))
            {
                std::string exe_path(exe_path_buf);
                auto last_sep = exe_path.find_last_of("\\/");
                if (last_sep != std::string::npos)
                {
                    std::string folder = exe_path.substr(0, last_sep);
                    auto prev_sep = folder.find_last_of("\\/");
                    if (prev_sep != std::string::npos)
                    {
                        std::string dirname = folder.substr(prev_sep + 1);
                        if (dirname.size() > 8 && dirname.substr(0, 8) == XS("version-").c_str())
                        {
                            auto is_hex_char = [](char c) -> bool {
                                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                            };
                            bool all_hex = true;
                            for (std::size_t i = 8; i < dirname.size(); ++i)
                            {
                                if (!is_hex_char(dirname[i]))
                                {
                                    all_hex = false;
                                    break;
                                }
                            }
                            if (all_hex && dirname.size() > 9)
                                detected_version = dirname;
                        }
                    }
                }
            }
        }

        // Offsets auto-update at runtime, so a build mismatch is only a warning.
        // Keep going and rely on the freshly applied offset table.
        if (!detected_version.empty() && detected_version != Offsets::ClientVersion)
        {
            std::printf(XS("[offsets] client build %s differs from compiled %s (continuing)\n").c_str(),
                detected_version.c_str(), Offsets::ClientVersion.c_str());
            std::fflush(stdout);
        }
    }

    
    // Now that we're attached we can fetch the live offsets and verify them
    // against this exact client before trusting them.
    const Offsets::AutoUpdate::Result offsets_update = Offsets::AutoUpdate::Refresh();

    auto FakeDataModel = Driver->Read<std::uint64_t>(Driver->Get_Module() + Offsets::FakeDataModel::Pointer);
    bool offsets_valid = true;
    if (!FakeDataModel)
    {
        offsets_valid = false;
    }
    else
    {
        const std::uint64_t dm_probe =
            Driver->Read<std::uint64_t>(FakeDataModel + Offsets::FakeDataModel::RealDataModel);
        // Only reject when we can positively prove the DataModel is wrong.
        if (dm_probe)
            offsets_valid = (SDK::Instance(dm_probe).Class() == XS("DataModel").c_str());
    }
    if (!offsets_valid && offsets_update.applied)
    {
        // The live table doesn't match this client; keep the known-good build.
        Offsets::AutoUpdate::RestoreDefaults();
        FakeDataModel = Driver->Read<std::uint64_t>(Driver->Get_Module() + Offsets::FakeDataModel::Pointer);
        std::printf(XS("[offsets] live table rejected for this client; restored compiled defaults\n").c_str());
        std::fflush(stdout);
    }
    if (!FakeDataModel)
    {
        std::printf(XS("%s\n").c_str(), XS("closed").c_str());
        std::fflush(stdout);
        MessageBoxA(nullptr,
            XS("Could not attach to Roblox. Join a game, then Inject again.").c_str(),
            XS("Module").c_str(), MB_OK | MB_ICONWARNING);
        ExitProcess(1);
    }
    Globals::Datamodel.Address = Driver->Read<std::uint64_t>(FakeDataModel + Offsets::FakeDataModel::RealDataModel);
    Globals::VisualEngine.Address = Driver->Read<std::uint64_t>(Driver->Get_Module() + Offsets::VisualEngine::Pointer);
    Globals::Players.Address = Globals::Datamodel.Find_First_Child_Of_Class(XS("Players").c_str()).Address;
    Globals::Workspace.Address = Globals::Datamodel.Find_First_Child_Of_Class(XS("Workspace").c_str()).Address;
    Globals::Camera.Address = Globals::Workspace.Find_First_Child_Of_Class(XS("Camera").c_str()).Address;
    auto Lightin = Globals::Datamodel.Find_First_Child_Of_Class(XS("Lighting").c_str());
    Globals::Lighting = SDK::Lighting(Lightin.Address);

    
    if (Globals::Datamodel.Address)
    {
        const std::uint64_t place = Driver->Read<std::uint64_t>(
            Globals::Datamodel.Address + Offsets::DataModel::PlaceId);
        Cache::SetPlaceId(place);
    }

    // Bring the overlay up before spawning feature threads so Inject → menu feels instant.
    ConfigManager::EnsureModuleFolders();
    ConfigManager::GetConfigDir();

    Graphic->Create_Window();
    Graphic->Create_Device();
    Graphic->Create_Imgui();
    Graphic->Create_Tray();
    Graphic->Running = true;
    if (Graphic->Detail && Graphic->Detail->Window)
        ShowWindow(Graphic->Detail->Window, SW_SHOWNA);
    // Focus Roblox so the overlay show/hide logic treats us as in-game immediately.
    if (HWND rb = FindWindowA(nullptr, "Roblox"))
    {
        SetForegroundWindow(rb);
    }
    else if (HWND rb = FindWindowA("WINDOWSCLIENT", nullptr))
    {
        SetForegroundWindow(rb);
    }

    s_Tray_Active = true;
    Globals::Settings::Hide_Console = true;
    Kill_Console_Completely();
    Ensure_Tray();

    std::thread(Cache::RunService).detach();
    std::thread(MapParser::RunService).detach();
    std::thread(FOVChanger::RunService).detach();
    std::thread(Ambient::RunService).detach();
    std::thread(Shadows::RunService).detach();
    std::thread(Fog::RunService).detach();
    std::thread(Exposure::RunService).detach();
    std::thread(Skybox::RunService).detach();
    std::thread(Tickrate::RunService).detach();
    std::thread(MaxFPS::RunService).detach();
    std::thread(AnimChanger::RunService).detach();
    std::thread(Arsenal::RunService).detach();
    std::thread(CounterBlox::RunService).detach();
    std::thread(MM2::RunService).detach();
    std::thread(BladeBall::RunService).detach();
    std::thread(skinchanger::run).detach();
    std::thread(Bloxstrike::RunService).detach();
    std::thread(Orbit::RunService).detach();
    std::thread(HipHeight::RunService).detach();
    std::thread(HitboxExpander::RunService).detach();
    std::thread(AntiAim::RunService).detach();
    std::thread(Desync::RunService).detach();
    std::thread(Aimbot::RunLoop).detach();
    std::thread(TpBack::RunService).detach();
    std::thread(VoidHide::RunService).detach();
    std::thread(BushHide::RunService).detach();
    std::thread(TeleportTo::RunService).detach();
    std::thread(FreezePlayer::RunService).detach();
    std::thread(Headless::RunService).detach();
    std::thread(Korblox::RunService).detach();
    std::thread(AntiAFK::RunService).detach();
    std::thread(AntiStomp::RunService).detach();
    std::thread(InventorySorter::RunService).detach();
    std::thread(WorldChams::RunService).detach();
    std::thread(NativeChams::RunService).detach();
    std::thread(EngineChams::RunService).detach();
    std::thread(SkyShader::RunService).detach();
    std::thread(Notifications::RunService).detach();
    std::thread(Spinbot::RunService).detach();
    std::thread(Noclip::RunService).detach();
    std::thread(Gravity::RunService).detach();
    std::thread(WalkSpeed::RunService).detach();
    std::thread(Fly::RunService).detach();
    std::thread(JumpPower::RunService).detach();
    std::thread(Freecam::RunService).detach();
    std::thread(InfJump::RunService).detach();
    std::thread(Macro::RunService).detach();
    std::thread(HitSound::RunService).detach();
    std::thread(HitTracer::RunService).detach();
    std::thread(RapidFire::RunService).detach();
    std::thread(AutoShoot::RunService).detach();
    std::thread(PlayerActions::RunService).detach();

    auto Roblox_Still_Running = []() -> bool
    {
        const HANDLE h = Driver->Get_Handle();
        if (!h || h == INVALID_HANDLE_VALUE)
            return false;

        DWORD code = 0;
        if (!GetExitCodeProcess(h, &code))
            return false;

        return code == STILL_ACTIVE;
    };

    for (;;)
    {
        if (!Roblox_Still_Running())
        {
            Graphic->Destroy_Tray();
            Kill_Console_Completely();
            Exit_After_Wipe_Session();
            Tear_Down_Graphics();
            ExitProcess(0);
        }

        
        if (Globals::Settings::Hide_Console)
        {
            if (Console_Still_Open() || s_Console_Visible)
            {
                s_Console_Visible = false;
                Queue_Console_Visibility();
            }
            else
            {
                Ensure_Tray();
            }
        }
        else if (!Console_Still_Open() || !s_Console_Visible)
        {
            Show_Console_Window();
            Ensure_Tray();
        }

        Graphic->Start_Render();
        Graphic->Render_Visuals();
        // Always tick the menu path so the Spotify widget (and notifications) can stay up
        // after the main GUI is closed — NeverloseMenu::Draw early-outs when !Running.
        Graphic->Render_Menu();
        g_SkinChanger.Update();
        Graphic->End_Render();

        if (Graphic->Should_Exit())
        {
            skinchanger::shutdown();
            Graphic->Destroy_Tray();
            Kill_Console_Completely();
            Exit_After_Wipe_Session();
            Tear_Down_Graphics();
            ExitProcess(0);
        }
    }

    Exit_After_Wipe_Session();
    return 0;
}

#pragma optimize("", on)
