#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "HitSound.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <mmsystem.h>
#include <chrono>
#include <thread>
#include <cmath>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <algorithm>
#include <cctype>

#pragma comment(lib, "winmm.lib")

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "Core/Graphics/Graphics.h"
#include "sounds.h"


#pragma optimize("", off)

namespace HitSound
{
namespace
{
    void Play()
    {
        switch (Globals::Settings::Hitsound_Type)
        {
        case 0: PlaySoundA(reinterpret_cast<char*>(amongus), NULL, SND_ASYNC | SND_MEMORY); break;
        case 1: PlaySoundA(reinterpret_cast<char*>(skeet_sound), NULL, SND_ASYNC | SND_MEMORY); break;
        case 2: PlaySoundA(reinterpret_cast<char*>(beep), NULL, SND_ASYNC | SND_MEMORY); break;
        case 3: PlaySoundA(reinterpret_cast<char*>(bonk), NULL, SND_ASYNC | SND_MEMORY); break;
        case 4: PlaySoundA(reinterpret_cast<char*>(bubble), NULL, SND_ASYNC | SND_MEMORY); break;
        case 5: PlaySoundA(reinterpret_cast<char*>(cod), NULL, SND_ASYNC | SND_MEMORY); break;
        case 6: PlaySoundA(reinterpret_cast<char*>(csgo), NULL, SND_ASYNC | SND_MEMORY); break;
        case 7: PlaySoundA(reinterpret_cast<char*>(fairy), NULL, SND_ASYNC | SND_MEMORY); break;
        case 8: PlaySoundA(reinterpret_cast<char*>(fatality), NULL, SND_ASYNC | SND_MEMORY); break;
        case 9: PlaySoundA(reinterpret_cast<char*>(osu), NULL, SND_ASYNC | SND_MEMORY); break;
        case 10: PlaySoundA(reinterpret_cast<char*>(neverlose_sound), NULL, SND_ASYNC | SND_MEMORY); break;
        default: break;
        }
    }

    bool Roblox_Focused()
    {
        bool focused = false;
        const HWND fg = GetForegroundWindow();
        if (fg)
        {
            const std::string roblox_title = XS("Roblox");
            const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
            focused = roblox && (fg == roblox || IsChild(roblox, fg));
        }
        return focused;
    }

    bool Detect_Health_Drop()
    {

        static std::unordered_map<std::uintptr_t, float> previous_healths;

        const auto snapshot = Globals::Player_Cache.get();
        if (!snapshot || snapshot->empty())
        {
            return false;
        }

        const std::uintptr_t local_character = Globals::LocalPlayer.Character.Address;
        const std::uint64_t local_uid = Globals::LocalPlayer.UserID;

        bool detected = false;
        std::unordered_set<std::uintptr_t> seen;
        for (const auto& player : *snapshot)
        {
            const std::uintptr_t char_addr = player.Character.Address;
            if (!char_addr)
                continue;
            if (char_addr == local_character)
                continue;
            if (local_uid != 0 && player.UserID == local_uid)
                continue;
            if (player.UserID != 0 && Globals::Is_Whitelisted(player.UserID))
                continue;

            const float hp = player.Humanoid.Address
                ? SDK::Humanoid(player.Humanoid.Address).Get_Health()
                : player.Health;
            if (!std::isfinite(hp))
                continue;

            seen.insert(char_addr);

            auto it = previous_healths.find(char_addr);
            if (it == previous_healths.end())
            {
                previous_healths[char_addr] = hp;
                continue;
            }

            if (hp < it->second && (it->second - hp) > 0.1f)
                detected = true;

            it->second = hp;
        }

        for (auto it = previous_healths.begin(); it != previous_healths.end();)
        {
            if (!seen.count(it->first))
                it = previous_healths.erase(it);
            else
                ++it;
        }

        return detected;
    }

    void Handle_Health_Detection()
    {
        if (Detect_Health_Drop())
            Play();
    }

    void Handle_Click_Detection()
    {

        static bool last_click_state = false;

        if (!Roblox_Focused())
        {
            last_click_state = false;
            return;
        }

        const bool is_clicking = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        if (is_clicking && !last_click_state)
            Play();
        last_click_state = is_clicking;

    }

    bool Is_Ammo_Name(const std::string& name)
    {
        std::string lower = name;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return lower.find(XS("ammo").c_str()) != std::string::npos ||
               lower.find(XS("mag").c_str()) != std::string::npos ||
               lower.find(XS("clip").c_str()) != std::string::npos ||
               lower.find(XS("bullet").c_str()) != std::string::npos ||
               lower.find(XS("round").c_str()) != std::string::npos ||
               lower == XS("currentammo").c_str() || lower == XS("ammoleft").c_str() || lower == XS("ammocount").c_str();
    }

    SDK::Instance Find_Ammo_Recursive(const SDK::Instance& parent, int depth)
    {
        if (depth > 3 || !parent.Address)
            return SDK::Instance(0);

        std::vector<SDK::Instance> children = parent.Children();

        for (const auto& child : children)
        {
            if (!child.Address)
                continue;
            const std::string cls = child.Class();
            if (cls == XS("IntValue").c_str() || cls == XS("NumberValue").c_str())
            {
                if (Is_Ammo_Name(child.Name()))
                    return child;
            }
        }

        for (const auto& child : children)
        {
            if (!child.Address)
                continue;
            const std::string cls = child.Class();
            const std::string name = child.Name();
            if (cls == XS("Script").c_str() || cls == XS("LocalScript").c_str() || cls == XS("ModuleScript").c_str() ||
                cls == XS("Folder").c_str() || cls == XS("Configuration").c_str() ||
                name == XS("Settings").c_str() || name == XS("Config").c_str() || name == XS("Data").c_str())
            {
                SDK::Instance result = Find_Ammo_Recursive(child, depth + 1);
                if (result.Address)
                    return result;
            }
        }

        return SDK::Instance(0);
    }

    void Handle_Ammo_Detection()
    {

        static int last_ammo = -1;
        static std::uint64_t last_tool_addr = 0;

        const std::uintptr_t character_addr = Globals::LocalPlayer.Character.Address;
        if (!character_addr)
        {
            last_ammo = -1;
            last_tool_addr = 0;
            return;
        }

        try
        {
            SDK::Instance character(character_addr);
            SDK::Instance tool = character.Find_First_Child_Of_Class(XS("Tool").c_str());
            if (!tool.Address)
            {
                last_ammo = -1;
                last_tool_addr = 0;
                return;
            }

            if (tool.Address != last_tool_addr)
            {
                last_tool_addr = tool.Address;
                last_ammo = -1;
            }

            SDK::Instance ammo(0);
            ammo = tool.Find_First_Child(XS("Ammo").c_str());
            if (!ammo.Address) ammo = tool.Find_First_Child(XS("CurrentAmmo").c_str());
            if (!ammo.Address) ammo = tool.Find_First_Child(XS("AmmoLeft").c_str());
            if (!ammo.Address) ammo = tool.Find_First_Child(XS("Magazine").c_str());
            if (!ammo.Address) ammo = tool.Find_First_Child(XS("Mag").c_str());

            if (!ammo.Address)
            {
                SDK::Instance script = tool.Find_First_Child(XS("Script").c_str());
                if (script.Address)
                {
                    ammo = script.Find_First_Child(XS("Ammo").c_str());
                    if (!ammo.Address) ammo = script.Find_First_Child(XS("CurrentAmmo").c_str());
                }
            }

            if (!ammo.Address)
            {
                SDK::Instance local_script = tool.Find_First_Child(XS("LocalScript").c_str());
                if (local_script.Address)
                {
                    ammo = local_script.Find_First_Child(XS("Ammo").c_str());
                    if (!ammo.Address) ammo = local_script.Find_First_Child(XS("CurrentAmmo").c_str());
                }
            }

            if (!ammo.Address)
            {
                const char* containers[] = { XS("Settings").c_str(), XS("Config").c_str(), XS("Configuration").c_str(), XS("Data").c_str(), XS("Values").c_str() };
                for (const char* name : containers)
                {
                    SDK::Instance container = tool.Find_First_Child(name);
                    if (container.Address)
                    {
                        ammo = container.Find_First_Child(XS("Ammo").c_str());
                        if (!ammo.Address) ammo = container.Find_First_Child(XS("CurrentAmmo").c_str());
                        if (ammo.Address) break;
                    }
                }
            }

            if (!ammo.Address)
                ammo = Find_Ammo_Recursive(tool, 0);

            if (!ammo.Address)
            {
                return;
            }

            const std::string cls = ammo.Class();
            if (cls != XS("IntValue").c_str() && cls != XS("NumberValue").c_str())
            {
                return;
            }

            const int current_ammo = Driver->Read<int>(ammo.Address + 0xD0);
            if (last_ammo != -1 && current_ammo < last_ammo)
                Play();
            last_ammo = current_ammo;
        }
        catch (...)
        {
            last_ammo = -1;
            last_tool_addr = 0;
        }

    }
}

void RunService()
{
    while (true)
    {

        if (!Globals::Settings::Hitsound || !Driver || !Driver->Get_Handle())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }

        const int method = Globals::Settings::Hitsound_Method;
        try
        {
            if (method == 0)
                Handle_Health_Detection();
            else if (method == 1)
                Handle_Click_Detection();
            else if (method == 2)
                Handle_Ammo_Detection();
        }
        catch (...) {}

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}
}

#pragma optimize("", on)
