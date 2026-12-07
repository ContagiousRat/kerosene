#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Macro.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <atomic>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <string>

#include "Globals.hxx"
#include "Core/Graphics/Graphics.h"
#include "Core/WebAuth/skStr.h"


#pragma optimize("", off)

// Da Hood movement macro.
//   third person: I down -> O down -> I up -> O up (loops, spams the camera keys)
//   first person: scroll wheel up -> down (loops)
// The per-step delay is user configurable (ms).
namespace Macro
{
namespace
{
    void Send_Key(WORD vk, bool down)
    {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = vk;
        in.ki.wScan = (WORD)MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
        in.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
        SendInput(1, &in, sizeof(INPUT));
    }

    void Send_Scroll(int amount)
    {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_WHEEL;
        in.mi.mouseData = (DWORD)amount;
        SendInput(1, &in, sizeof(INPUT));
    }

    // Resolve the Roblox player window. Title changes over client updates, so
    // fall back to the window class and finally to the process name.
    HWND Roblox_Window()
    {
        HWND hwnd = FindWindowA(nullptr, XS("Roblox").c_str());
        if (hwnd)
            return hwnd;

        hwnd = FindWindowA(XS("WINDOWSCLIENT").c_str(), nullptr);
        if (hwnd)
            return hwnd;

        struct Ctx { HWND found; };
        Ctx ctx{ nullptr };
        EnumWindows([](HWND h, LPARAM lp) -> BOOL
        {
            if (!IsWindowVisible(h))
                return TRUE;

            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            if (!pid)
                return TRUE;

            HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!proc)
                return TRUE;

            char path[MAX_PATH]{};
            DWORD len = sizeof(path);
            bool match = false;
            if (QueryFullProcessImageNameA(proc, 0, path, &len))
            {
                std::string lower(path);
                for (char& c : lower)
                    c = (char)tolower((unsigned char)c);
                match = lower.find(XS("roblox").c_str()) != std::string::npos;
            }
            CloseHandle(proc);

            if (match)
            {
                ((Ctx*)lp)->found = h;
                return FALSE;
            }
            return TRUE;
        }, (LPARAM)&ctx);

        return ctx.found;
    }

    // Strictly the game window - never the overlay, or injected keys would type into the menu.
    bool Roblox_Foreground()
    {
        bool ok = false;
        const HWND fg = GetForegroundWindow();
        if (fg && !(Graphic && Graphic->Detail && fg == Graphic->Detail->Window))
        {
            const HWND roblox = Roblox_Window();
            ok = roblox && (fg == roblox || IsChild(roblox, fg) || GetAncestor(fg, GA_ROOT) == roblox);
        }
        return ok;
    }
}

void RunService()
{

    bool key_active = false;
    bool prev_down = false;
    int last_key = 0;
    int last_mode = -1;

    while (true)
    {

        bool want = false;
        if (Globals::Settings::Macro_Enabled)
        {
            const int key = Globals::Settings::Macro_Key;
            const int mode = Globals::Settings::Macro_Mode; 

            if (key != last_key || mode != last_mode)
            {
                prev_down = (key > 0) && ((GetAsyncKeyState(key) & 0x8000) != 0);
                last_key = key;
                last_mode = mode;
                if (mode == 0)
                    key_active = false;
            }

            if (mode == 2)
            {
                want = true;
            }
            else if (key > 0)
            {
                const bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
                const bool focused = Roblox_Foreground();
                if (mode == 1)
                    want = focused && down;
                else
                {
                    if (focused && down && !prev_down)
                        key_active = !key_active;
                    want = key_active;
                }
                prev_down = down;
            }
        }
        else
        {
            key_active = false;
            prev_down = false;
        }

        Globals::Settings::Macro_Key_Active.store(want);

        if (!want || !Roblox_Foreground())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }

        float delay = Globals::Settings::Macro_Delay;
        if (!std::isfinite(delay))
            delay = 4.f;
        delay = (std::max)(0.f, (std::min)(1000.f, delay));
        const int step = (int)delay;
        const auto wait = [step]() { std::this_thread::sleep_for(std::chrono::milliseconds(step)); };

        if (Globals::Settings::Macro_Perspective == 1)
        {
            // third person
            Send_Key('I', true);  wait();
            Send_Key('O', true);  wait();
            Send_Key('I', false); wait();
            Send_Key('O', false); wait();
        }
        else
        {
            // first person
            Send_Scroll(WHEEL_DELTA);  wait();
            Send_Scroll(-WHEEL_DELTA); wait();
        }

        if (step <= 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

}
}

#pragma optimize("", on)
