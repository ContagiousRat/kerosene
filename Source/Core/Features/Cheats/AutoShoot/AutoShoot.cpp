#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "AutoShoot.h"

#include <Windows.h>
#include <chrono>
#include <string>
#include <thread>

#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"

#pragma optimize("", off)

namespace AutoShoot
{
namespace
{
    
    
    bool Roblox_Focused()
    {
        const HWND fg = GetForegroundWindow();
        if (!fg)
            return false;
        const std::string roblox_title = XS("Roblox");
        const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
        return roblox && (fg == roblox || IsChild(roblox, fg));
    }

    void Click()
    {
        INPUT in[2]{};
        in[0].type = INPUT_MOUSE;
        in[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        in[1].type = INPUT_MOUSE;
        in[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, in, sizeof(INPUT));
    }
}

void RunService()
{
    using clock = std::chrono::steady_clock;
    auto next_click = clock::now();
    bool key_active = false;
    bool prev_down = false;
    int last_key = 0;
    int last_mode = -1;

    while (true)
    {

        bool want_fire = false;
        if (Globals::Settings::AutoShoot_Enabled)
        {
            const int key = Globals::Settings::AutoShoot_Key;
            const int mode = Globals::Settings::AutoShoot_Mode; 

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
                want_fire = true;
            }
            else if (key > 0)
            {
                const bool down = (GetAsyncKeyState(key) & 0x8000) != 0;
                const bool focused = Roblox_Focused();
                if (mode == 1)
                    want_fire = focused && down;
                else
                {
                    if (focused && down && !prev_down)
                        key_active = !key_active;
                    want_fire = key_active;
                }
                prev_down = down;
            }
        }
        else
        {
            key_active = false;
            prev_down = false;
        }

        Globals::Settings::AutoShoot_Key_Active.store(want_fire);

        const auto now = clock::now();
        if (want_fire && now >= next_click)
        {
            float delay = Globals::Settings::AutoShoot_Delay;
            if (!(delay > 0.f) || !(delay < 5000.f))
                delay = 10.f;
            if (delay < 10.f)
                delay = 10.f;
            next_click = now + std::chrono::milliseconds((long long)delay);
            if (Roblox_Focused())
                Click();
        }
        if (!want_fire)
            next_click = now;

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
}

#pragma optimize("", on)
