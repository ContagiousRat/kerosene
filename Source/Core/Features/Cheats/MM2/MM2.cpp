#include "MM2.h"

#include <Windows.h>
#include <thread>
#include <chrono>
#include <string>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>
#include <unordered_map>
#include <vector>
#include <memory>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../Cache/Cache.h"
#include "../../../../Driver/Driver.h"
#include <Miscellaneous/Output/Output.h>
#include "Core/WebAuth/skStr.h"
#include "gui.h"


#pragma optimize("", off)

namespace MM2
{
    namespace
    {
        std::atomic<std::uint64_t> s_latched_game{ 0 };
        std::atomic<int> s_local_role{ 0 }; 

        
        bool s_aura_saved = false;
        SDK::Vector3 s_aura_home{};
        std::uint64_t s_aura_uid = 0;
        std::chrono::steady_clock::time_point s_aura_start{};
        float s_aura_angle = 0.f;
        std::chrono::steady_clock::time_point s_last_click{};
        bool s_had_victims = false;
        int s_not_murder_ticks = 0;
        std::chrono::steady_clock::time_point s_last_equip_try{};

        std::mutex s_roles_mutex;
        std::unordered_map<std::uint64_t, Role> s_roles;
        
        
        std::mutex s_esp_roles_mutex;
        std::unordered_map<std::uint64_t, Role> s_esp_roles;

        std::string To_Lower(const std::string& s)
        {
            std::string out = s;
            std::transform(out.begin(), out.end(), out.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return out;
        }

        bool Contains(const std::string& haystack, const char* needle)
        {
            const bool hit = haystack.find(needle) != std::string::npos;
            return hit;
        }

        bool Tool_Is_Murderer(const std::string& tool_name)
        {
            const bool hit = Contains(tool_name, XS("knife").c_str()) ||
                Contains(tool_name, XS("sword").c_str()) ||
                Contains(tool_name, XS("murderer").c_str());
            return hit;
        }

        bool Tool_Is_Sheriff(const std::string& tool_name)
        {
            const bool hit = Contains(tool_name, XS("gun").c_str()) ||
                Contains(tool_name, "m9") ||
                Contains(tool_name, XS("python").c_str()) ||
                Contains(tool_name, XS("colt").c_str()) ||
                Contains(tool_name, XS("revolver").c_str()) ||
                Contains(tool_name, XS("pistol").c_str()) ||
                Contains(tool_name, XS("rifle").c_str()) ||
                Contains(tool_name, XS("sheriff").c_str());
            return hit;
        }

        
        Role Detect_Role(std::uint64_t player_addr, std::uint64_t character_addr,
            const std::string& player_name)
        {
            if ((!player_addr && !character_addr) || !Driver || !Driver->Get_Handle())
                return Role::Innocent;

            const std::string pname = To_Lower(player_name);
            bool is_murderer = false;
            bool is_sheriff = false;

            try
            {
                
                if (character_addr)
                {
                    for (SDK::Instance child : SDK::Instance(character_addr).Children())
                    {
                        if (!child.Address)
                            continue;
                        const std::string tool_name = To_Lower(child.Name());
                        if (Contains(tool_name, XS("knife").c_str()) ||
                            Contains(tool_name, XS("sword").c_str()) ||
                            Contains(tool_name, XS("murderer").c_str()))
                        {
                            is_murderer = true;
                        }
                        else if (Contains(tool_name, XS("gun").c_str()) ||
                            Contains(tool_name, "m9") ||
                            Contains(tool_name, XS("python").c_str()) ||
                            Contains(tool_name, XS("colt").c_str()) ||
                            Contains(tool_name, XS("revolver").c_str()) ||
                            Contains(tool_name, XS("pistol").c_str()) ||
                            Contains(tool_name, XS("rifle").c_str()) ||
                            Contains(tool_name, XS("sheriff").c_str()))
                        {
                            is_sheriff = true;
                        }
                    }
                }

                for (SDK::Instance child : SDK::Instance(player_addr).Children())
                {
                    if (!child.Address)
                        continue;
                    const std::string cname = To_Lower(child.Name());
                    const std::string cclass = To_Lower(child.Class());
                    
                    
                    if (cname == XS("backpack").c_str() || cname == XS("character").c_str() ||
                        cname == pname || cclass == XS("model").c_str() || cclass == XS("backpack").c_str())
                    {
                        for (SDK::Instance tool : child.Children())
                        {
                            if (!tool.Address)
                                continue;
                            const std::string tool_name = To_Lower(tool.Name());

                            if (Contains(tool_name, XS("knife").c_str()) ||
                                Contains(tool_name, XS("sword").c_str()) ||
                                Contains(tool_name, XS("murderer").c_str()))
                            {
                                is_murderer = true;
                            }
                            else if (Contains(tool_name, XS("gun").c_str()) ||
                                Contains(tool_name, "m9") ||
                                Contains(tool_name, XS("python").c_str()) ||
                                Contains(tool_name, XS("colt").c_str()) ||
                                Contains(tool_name, XS("revolver").c_str()) ||
                                Contains(tool_name, XS("pistol").c_str()) ||
                                Contains(tool_name, XS("rifle").c_str()) ||
                                Contains(tool_name, XS("sheriff").c_str()))
                            {
                                is_sheriff = true;
                            }
                        }
                    }
                }
            }
            catch (...)
            {
            }

            Role role_out = Role::Innocent;
            if (is_murderer)
                role_out = Role::Murderer;
            else if (is_sheriff)
                role_out = Role::Sheriff;
            return role_out;
        }

        SDK::Vector3 Part_Pos(std::uintptr_t part)
        {
            SDK::Vector3 pos{};
            if (part)
            {
                SDK::Part p(part);
                pos = p.Get_PartPosition();
                if (pos.x == 0.f && pos.y == 0.f && pos.z == 0.f)
                    pos = p.Get_Position();
            }
            return pos;
        }

        bool Is_Zero(const SDK::Vector3& v)
        {
            const bool zero = v.x == 0.f && v.y == 0.f && v.z == 0.f;
            return zero;
        }

        void Refresh_Roles()
        {
            std::unordered_map<std::uint64_t, Role> next;
            try
            {
                const auto snapshot = Globals::Player_Cache.get();
                if (snapshot)
                {
                    next.reserve(snapshot->size());
                    const std::uint64_t local_char = Globals::LocalPlayer.Character.Address;
                    for (const SDK::Player& p : *snapshot)
                    {
                        if (!p.Player.Address)
                            continue;
                        if (local_char != 0 && p.Character.Address == local_char)
                            continue;
                        next[p.UserID] = Detect_Role(p.Player.Address, p.Character.Address, p.Name);
                    }
                }
            }
            catch (...)
            {
            }
            std::lock_guard<std::mutex> lock(s_roles_mutex);
            s_roles.swap(next);
        }
        void Notify_MM2(const char* msg, bool good)
        {
            ui::add_notification_ex("A", msg,
                good ? ImVec4(0.5f, 1.f, 0.5f, 1.f) : ImVec4(1.f, 0.5f, 0.5f, 1.f),
                3.f, true,
                good ? ImVec4(0.09f, 0.32f, 0.09f, 0.92f) : ImVec4(0.32f, 0.09f, 0.09f, 0.92f));
        }

        bool Local_Alive()
        {
            if (!Globals::LocalPlayer.Character.Address)
                return false;
            if (!Globals::LocalPlayer.HumanoidRootPart.Address)
                return false;
            if (!Globals::LocalPlayer.Humanoid.Address)
                return false;
            return SDK::Humanoid(Globals::LocalPlayer.Humanoid.Address).Get_Health() > 0.f;
        }

        bool Victim_Alive(const SDK::Player& p)
        {
            if (!p.Character.Address || !p.HumanoidRootPart.Address || !p.Humanoid.Address)
                return false;
            if (p.KO)
                return false;
            return SDK::Humanoid(p.Humanoid.Address).Get_Health() > 0.f;
        }

        const SDK::Player* Find_Cached(std::uint64_t uid,
            const std::shared_ptr<const std::vector<SDK::Player>>& snap)
        {
            if (!snap || uid == 0)
                return nullptr;
            for (const auto& p : *snap)
            {
                if (p.UserID == uid)
                    return &p;
            }
            return nullptr;
        }

        const SDK::Player* Nearest_Alive(
            const std::shared_ptr<const std::vector<SDK::Player>>& snap,
            std::uint64_t ignore_uid)
        {
            if (!snap)
                return nullptr;
            const std::uint64_t local_char = Globals::LocalPlayer.Character.Address;
            const SDK::Player* best = nullptr;
            float best_d = 1e30f;
            for (const auto& p : *snap)
            {
                if (p.UserID == ignore_uid)
                    continue;
                if (local_char != 0 && p.Character.Address == local_char)
                    continue;
                if (!Victim_Alive(p))
                    continue;
                if (p.Distance < best_d)
                {
                    best_d = p.Distance;
                    best = &p;
                }
            }
            return best;
        }

        void Aura_Save_Home()
        {
            if (s_aura_saved)
                return;
            if (!Globals::LocalPlayer.HumanoidRootPart.Address)
                return;
            s_aura_home = Part_Pos(Globals::LocalPlayer.HumanoidRootPart.Address);
            s_aura_saved = !Is_Zero(s_aura_home);
        }

        void Aura_Restore_Home()
        {
            if (!s_aura_saved)
                return;
            s_aura_saved = false;
            if (!Driver || !Driver->Get_Handle())
                return;
            if (!Globals::LocalPlayer.HumanoidRootPart.Address)
                return;
            SDK::Part local(Globals::LocalPlayer.HumanoidRootPart.Address);
            for (int i = 0; i < 50; i++)
                local.Set_PartPosition(s_aura_home);
        }

        void Aura_Full_Stop()
        {
            Aura_Restore_Home();
            s_aura_uid = 0;
            s_had_victims = false;
        }

        bool Game_Foreground()
        {
            const HWND fg = GetForegroundWindow();
            const HWND roblox = FindWindowA(nullptr, XS("Roblox").c_str());
            const bool fg_ok = fg && roblox && (fg == roblox || IsChild(roblox, fg));
            return fg_ok;
        }

        bool Knife_Equipped(std::uint64_t character_addr)
        {
            if (!character_addr)
                return false;
            for (SDK::Instance child : SDK::Instance(character_addr).Children())
            {
                if (!child.Address)
                    continue;
                if (Tool_Is_Murderer(To_Lower(child.Name())))
                    return true;
            }
            return false;
        }

        
        int Knife_Backpack_Slot(std::uint64_t player_addr)
        {
            if (!player_addr)
                return -1;
            const SDK::Instance bp = SDK::Instance(player_addr).Find_First_Child(XS("Backpack").c_str());
            if (!bp.Address)
                return -1;
            int slot = 0;
            for (SDK::Instance child : bp.Children())
            {
                if (!child.Address)
                    continue;
                const std::string cls = child.Class();
                if (cls != XS("Tool").c_str() && cls != XS("HopperBin").c_str())
                    continue;
                if (Tool_Is_Murderer(To_Lower(child.Name())))
                    return slot;
                ++slot;
            }
            return -1;
        }

        void Press_Slot_Key(int slot)
        {
            if (slot < 0 || slot > 8)
                return;
            const WORD vk = static_cast<WORD>('1' + slot);
            INPUT dn{};
            dn.type = INPUT_KEYBOARD;
            dn.ki.wVk = vk;
            SendInput(1, &dn, sizeof(dn));
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            INPUT ku{};
            ku.type = INPUT_KEYBOARD;
            ku.ki.wVk = vk;
            ku.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &ku, sizeof(ku));
        }

        
        void Aura_Chase(const SDK::Player& victim)
        {
            if (!Driver || !Driver->Get_Handle())
                return;
            if (!Globals::LocalPlayer.HumanoidRootPart.Address)
                return;

            
            if (!Knife_Equipped(Globals::LocalPlayer.Character.Address))
            {
                const auto now_eq = std::chrono::steady_clock::now();
                if (now_eq - s_last_equip_try > std::chrono::milliseconds(500))
                {
                    s_last_equip_try = now_eq;
                    const int slot = Knife_Backpack_Slot(Globals::LocalPlayer.Player.Address);
                    if (slot >= 0 && Game_Foreground())
                        Press_Slot_Key(slot);
                }
            }

            SDK::Part vhrp(victim.HumanoidRootPart.Address);
            SDK::Vector3 tpos = vhrp.Get_PartPosition();
            if (Is_Zero(tpos))
                tpos = vhrp.Get_Position();
            if (Is_Zero(tpos))
                return;

            
            s_aura_angle += 0.05f;
            if (s_aura_angle > 6.2831853f)
                s_aura_angle -= 6.2831853f;
            constexpr float kR = 1.0f;
            const SDK::Vector3 final_pos = tpos + SDK::Vector3{
                kR * std::sin(s_aura_angle), 2.6f, kR * std::cos(s_aura_angle) };

            SDK::Vector3 forward = tpos - final_pos;
            const float len = forward.magnitude();
            if (len < 1e-4f)
                return;
            forward = forward / len;
            SDK::Vector3 right = SDK::Vector3{ -forward.z, 0.f, forward.x };
            const float rlen = right.magnitude();
            if (rlen < 1e-4f)
                return;
            right = right / rlen;
            const SDK::Vector3 up = SDK::Vector3{
                forward.y * right.z - forward.z * right.y,
                forward.z * right.x - forward.x * right.z,
                forward.x * right.y - forward.y * right.x };
            SDK::Matrix3 look{};
            look.data[0] = -right.x; look.data[1] = up.x; look.data[2] = -forward.x;
            look.data[3] = right.y;  look.data[4] = up.y; look.data[5] = -forward.y;
            look.data[6] = -right.z; look.data[7] = up.z; look.data[8] = -forward.z;

            SDK::Part local(Globals::LocalPlayer.HumanoidRootPart.Address);
            const SDK::Part prim = local.Get_Primitive();
            if (!prim.Address)
                return;
            for (int i = 0; i < 10 && Driver && Driver->Get_Handle(); i++)
            {
                local.Set_PartPosition(final_pos);
                local.Write_Velocity(SDK::Vector3{ 0.f, 0.f, 0.f });
                Driver->Write<SDK::Matrix3>(prim.Address + Offsets::Primitive::Rotation, look);
            }

            const auto now = std::chrono::steady_clock::now();
            if (now - s_last_click < std::chrono::milliseconds(250))
                return;
            s_last_click = now;

            
            if (!Game_Foreground())
                return;

            INPUT click_down{};
            click_down.type = INPUT_MOUSE;
            click_down.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
            SendInput(1, &click_down, sizeof(click_down));
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            INPUT click_up{};
            click_up.type = INPUT_MOUSE;
            click_up.mi.dwFlags = MOUSEEVENTF_LEFTUP;
            SendInput(1, &click_up, sizeof(click_up));
        }

        void Update_KillAura()
        {
            const bool want_kill = Globals::Settings::MM2_Kill;
            const bool want_all = Globals::Settings::MM2_KillAll;
            if (!want_kill && !want_all)
            {
                s_not_murder_ticks = 0;
                if (s_aura_saved || s_aura_uid != 0)
                    Aura_Full_Stop();
                return;
            }
            if (!Driver || !Driver->Get_Handle() || !Local_Alive())
                return;

            
            if (s_local_role.load(std::memory_order_relaxed) != 1)
            {
                if (++s_not_murder_ticks >= 3)
                {
                    s_not_murder_ticks = 0;
                    Globals::Settings::MM2_Kill = false;
                    Globals::Settings::MM2_KillAll = false;
                    Notify_MM2(XS("kill: you must be the murderer").c_str(), false);
                    Aura_Full_Stop();
                }
                return;
            }
            s_not_murder_ticks = 0;

            const auto snap = Globals::Player_Cache.get();
            const auto now = std::chrono::steady_clock::now();

            if (want_all)
            {
                const SDK::Player* v = Nearest_Alive(snap, 0);
                if (!v)
                {
                    if (s_had_victims)
                    {
                        s_had_victims = false;
                        Notify_MM2(XS("kill all: round cleared").c_str(), true);
                    }
                    Aura_Full_Stop();
                    return;
                }
                s_had_victims = true;
                if (v->UserID != s_aura_uid)
                {
                    s_aura_uid = v->UserID;
                    s_aura_start = now;
                    Aura_Save_Home();
                }
                else if (now - s_aura_start > std::chrono::seconds(6))
                {
                    
                    const SDK::Player* n = Nearest_Alive(snap, v->UserID);
                    if (!n)
                        return;
                    s_aura_uid = n->UserID;
                    s_aura_start = now;
                    Aura_Chase(*n);
                    return;
                }
                Aura_Chase(*v);
                return;
            }

            
            if (s_aura_uid == 0)
            {
                const std::vector<std::uint64_t> manuals = Globals::Manual_Target_List();
                const SDK::Player* v = nullptr;
                for (std::uint64_t uid : manuals)
                {
                    v = Find_Cached(uid, snap);
                    if (v && Victim_Alive(*v))
                        break;
                    v = nullptr;
                }
                if (!manuals.empty() && !v)
                {
                    Globals::Settings::MM2_Kill = false;
                    Notify_MM2(XS("kill: target invalid").c_str(), false);
                    Aura_Full_Stop();
                    return;
                }
                if (!v)
                {
                    v = Nearest_Alive(snap, 0);
                    if (!v)
                    {
                        Globals::Settings::MM2_Kill = false;
                        Notify_MM2(XS("kill: no target").c_str(), false);
                        Aura_Full_Stop();
                        return;
                    }
                }
                s_aura_uid = v->UserID;
                s_aura_start = now;
                Aura_Save_Home();
                Aura_Chase(*v);
                return;
            }

            const SDK::Player* v = Find_Cached(s_aura_uid, snap);
            if (!v || !Victim_Alive(*v))
            {
                Globals::Settings::MM2_Kill = false;
                Notify_MM2(XS("kill: target eliminated").c_str(), true);
                Aura_Full_Stop();
                return;
            }
            if (now - s_aura_start > std::chrono::seconds(6))
            {
                Globals::Settings::MM2_Kill = false;
                Notify_MM2(XS("kill: timed out").c_str(), false);
                Aura_Full_Stop();
                return;
            }
            Aura_Chase(*v);
        }
    }

    bool IsMM2()
    {
        const std::uint64_t latched = s_latched_game.load(std::memory_order_relaxed);
        const std::uint64_t live = Globals::GameID;
        const bool mm2 = latched == kPlaceId || live == kPlaceId;
        return mm2;
    }

    void NotifyPlace(std::uint64_t placeId)
    {
        s_latched_game.store(placeId, std::memory_order_relaxed);
    }

    Role GetRole(std::uint64_t userId)
    {
        std::lock_guard<std::mutex> lock(s_roles_mutex);
        const auto it = s_roles.find(userId);
        const Role role = it != s_roles.end() ? it->second : Role::Innocent;
        return role;
    }

    Role RoleFromEsp(std::uint64_t userId, const std::string& toolName)
    {
        
        
        Role confirmed = Role::Innocent;
        if (!toolName.empty())
        {
            const std::string lower = To_Lower(toolName);
            if (Tool_Is_Murderer(lower))
                confirmed = Role::Murderer;
            else if (Tool_Is_Sheriff(lower))
                confirmed = Role::Sheriff;
        }

        if (confirmed != Role::Innocent && userId != 0)
        {
            std::lock_guard<std::mutex> lock(s_esp_roles_mutex);
            
            for (auto it = s_esp_roles.begin(); it != s_esp_roles.end(); )
            {
                if (it->first != userId && it->second == confirmed)
                    it = s_esp_roles.erase(it);
                else
                    ++it;
            }
            s_esp_roles[userId] = confirmed;
            return confirmed;
        }

        if (userId != 0)
        {
            std::lock_guard<std::mutex> lock(s_esp_roles_mutex);
            const auto it = s_esp_roles.find(userId);
            if (it != s_esp_roles.end() &&
                (it->second == Role::Murderer || it->second == Role::Sheriff))
            {
                const Role latched = it->second;
                return latched;
            }
        }

        return Role::Innocent;
    }

    void RunService()
    {
        int tick = 0;

        while (true)
        {

            
            const std::uint64_t id = Globals::GameID;
            if (id != s_latched_game.load(std::memory_order_relaxed))
            {
                s_latched_game.store(id, std::memory_order_relaxed);
                Output::Info(XS("[mm2] place id %llu%s").c_str(), (unsigned long long)id,
                    id == kPlaceId ? XS(" (MM2)").c_str() : "");
            }

            if (IsMM2())
            {
                if (++tick >= 10)
                {
                    tick = 0;
                    Refresh_Roles();
                    const std::uint64_t lp = Globals::LocalPlayer.Player.Address;
                    s_local_role.store(
                        Detect_Role(lp, Globals::LocalPlayer.Character.Address,
                            Globals::LocalPlayer.Name) == Role::Murderer ? 1 : 0,
                        std::memory_order_relaxed);
                }

                Update_KillAura();
            }
            else
            {
                tick = 0;
                if (s_aura_saved || s_aura_uid != 0)
                    Aura_Full_Stop();
                {
                    std::lock_guard<std::mutex> lock(s_roles_mutex);
                    if (!s_roles.empty())
                        s_roles.clear();
                }
                {
                    std::lock_guard<std::mutex> elock(s_esp_roles_mutex);
                    if (!s_esp_roles.empty())
                        s_esp_roles.clear();
                }
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }

    void OnRenderFrame()
    {
        static bool was_mm2 = false;
        const bool is_mm2 = IsMM2();

        if (is_mm2 && !was_mm2)
        {
            {
                std::lock_guard<std::mutex> elock(s_esp_roles_mutex);
                s_esp_roles.clear();
            }
            Globals::Settings::MM2_MurderCheck = true;
            Globals::Settings::MM2_SheriffCheck = true;
            ui::add_notification_ex("A", XS("Detected game: Murder Mystery 2").c_str(),
                ImVec4(0.5f, 1.f, 0.5f, 1.f), 3.f, true,
                ImVec4(0.09f, 0.32f, 0.09f, 0.92f));
        }
        was_mm2 = is_mm2;
    }
}

#pragma optimize("", on)
