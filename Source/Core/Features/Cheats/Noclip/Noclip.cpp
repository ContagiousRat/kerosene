#include "Noclip.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <thread>
#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_map>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"


#pragma optimize("", off)

namespace Noclip
{
    namespace
    {
        std::unordered_map<std::uintptr_t, std::uint8_t> g_original_flags;
        std::uint64_t g_last_character = 0;

        bool Is_Character_Part(const std::string& cls)
        {
            const bool is_part = cls == XS("Part").c_str() || cls == XS("MeshPart").c_str() || cls == XS("WedgePart").c_str()
                || cls == XS("CylinderPart").c_str() || cls == XS("TrussPart").c_str()
                || cls.find(XS("Part").c_str()) != std::string::npos;
            return is_part;
        }

        void Apply_Character_Noclip()
        {
            SDK::Instance character(Globals::LocalPlayer.Character.Address);
            if (character.Address && Driver && Driver->Get_Handle())
            {
                if (character.Address != g_last_character)
                {
                    g_original_flags.clear();
                    g_last_character = character.Address;
                }

                for (SDK::Instance child : character.Children())
                {
                    if (!child.Address)
                        continue;
                    if (!Is_Character_Part(child.Class()))
                        continue;

                    const std::uintptr_t primitive =
                        Driver->Read<std::uintptr_t>(child.Address + Offsets::BasePart::Primitive);
                    if (!primitive)
                        continue;

                    if (g_original_flags.find(child.Address) == g_original_flags.end())
                        g_original_flags[child.Address] =
                            Driver->Read<std::uint8_t>(primitive + Offsets::Primitive::Flags);

                    std::uint8_t flags = Driver->Read<std::uint8_t>(primitive + Offsets::Primitive::Flags);
                    flags &= static_cast<std::uint8_t>(~Offsets::PrimitiveFlags::CanCollide);
                    Driver->Write<std::uint8_t>(primitive + Offsets::Primitive::Flags, flags);
                }
            }
        }

        void Restore_Noclip()
        {
            if (g_original_flags.empty() || !Driver || !Driver->Get_Handle())
            {
                g_original_flags.clear();
                g_last_character = 0;
            }
            else
            {
                for (const auto& [addr, flags] : g_original_flags)
                {
                    const std::uintptr_t primitive =
                        Driver->Read<std::uintptr_t>(addr + Offsets::BasePart::Primitive);
                    if (primitive)
                        Driver->Write<std::uint8_t>(primitive + Offsets::Primitive::Flags, flags);
                }

                g_original_flags.clear();
                g_last_character = 0;
            }
        }

        bool Key_Down(int vk)
        {
            const bool down = vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
            return down;
        }

        bool Roblox_Focused()
        {
            const HWND fg = GetForegroundWindow();
            if (!fg)
                return false;
            const std::string title = XS("Roblox");
            const HWND roblox = FindWindowA(nullptr, title.c_str());
            return roblox && (fg == roblox || IsChild(roblox, fg));
        }
    }

    void RunService()
    {
        bool was_active = false;
        bool tog_on = false;
        bool key_prev = false;

        while (true)
        {

            const int key = Globals::Settings::Noclip_Key;
            const int mode = Globals::Settings::Noclip_Mode;
            const bool down = Key_Down(key);
            const bool focused = Roblox_Focused();
            bool key_active = false;
            if (!Globals::Settings::Noclip_Enabled)
            {
                tog_on = false;
            }
            else if (mode == 2 || key <= 0)
            {
                key_active = Globals::Settings::Noclip_Enabled;
            }
            else if (mode == 1)
            {
                key_active = focused && down;
            }
            else
            {
                if (focused && down && !key_prev)
                    tog_on = !tog_on;
                key_active = tog_on;
            }
            key_prev = down;
            Globals::Settings::Noclip_Key_Active.store(
                key_active && Globals::Settings::Noclip_Enabled);

            if (!key_active)
            {
                if (was_active)
                {
                    Restore_Noclip();
                    was_active = false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
                continue;
            }

            Apply_Character_Noclip();
            was_active = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    }
}

#pragma optimize("", on)
