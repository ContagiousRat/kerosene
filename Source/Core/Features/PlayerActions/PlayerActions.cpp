#include "PlayerActions.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <thread>
#include <chrono>
#include <atomic>
#include <string>
#include <cmath>
#include <unordered_set>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../Driver/Driver.h"
#include "Core/Graphics/Graphics.h"


#pragma optimize("", off)

namespace PlayerActions
{
    namespace
    {
        std::atomic<bool> s_busy{ false };
        std::atomic<std::uint64_t> s_autokill_uid{ 0 };

        bool Menu_Closed()
        {
            const bool closed = Graphic && !Graphic->Running;
            return closed;
        }

        bool Game_Focused()
        {
            bool focused = false;
            const HWND fg = GetForegroundWindow();
            if (fg)
            {
                if (Graphic && Graphic->Detail && fg == Graphic->Detail->Window)
                {
                    focused = true;
                }
                else
                {
                    const std::string roblox_title = XS("Roblox");
                    const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
                    focused = roblox && (fg == roblox || IsChild(roblox, fg));
                }
            }
            return focused;
        }

        bool Gates_Open()
        {
            const bool open = Game_Focused() && Menu_Closed() && Driver && Driver->Get_Handle();
            return open;
        }

        bool Roblox_Foreground()
        {
            const HWND fg = GetForegroundWindow();
            const std::string roblox_title = XS("Roblox");
            const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
            const bool ok = fg && roblox && (fg == roblox || IsChild(roblox, fg));
            return ok;
        }

        
        bool Exec_Gates()
        {
            // Allow overlay OR Roblox foreground — closing the menu often leaves
            // the overlay focused for a beat and used to abort kill/bring mid-run.
            const bool focused = Roblox_Foreground() ||
                (Graphic && Graphic->Detail && GetForegroundWindow() == Graphic->Detail->Window);
            const bool ok = Driver && Driver->Get_Handle() && focused &&
                Globals::LocalPlayer.HumanoidRootPart.Address != 0;
            return ok;
        }

        void Close_Menu_For_Execution()
        {
            if (Graphic && Graphic->Running)
                Graphic->Running = false;
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }

        
        bool Wait_Roblox_Focus(int timeout_ms = 8000)
        {
            const std::string roblox_title = XS("Roblox");
            const HWND roblox = FindWindowA(nullptr, roblox_title.c_str());
            if (roblox)
            {
                ShowWindow(roblox, SW_RESTORE);
                SetForegroundWindow(roblox);
                BringWindowToTop(roblox);
            }

            const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
            while (std::chrono::steady_clock::now() < end)
            {
                if (Driver && Driver->Get_Handle() && Roblox_Foreground())
                    return true;
                if (roblox)
                    SetForegroundWindow(roblox);
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            // Soft fail: still run if driver is live — mouse input may work under overlay focus.
            return Driver && Driver->Get_Handle() != nullptr;
        }

        
        std::chrono::steady_clock::time_point s_exec_deadline{};
        std::uint64_t s_exec_uid = 0;
        std::unordered_set<std::uint64_t> s_exec_prev_manual;
        bool s_exec_prev_silent = false;
        int s_exec_prev_keymode = 2;
        bool s_exec_prev_keyactive = false;
        bool s_exec_locked = false;

        void Execute_Lock_Begin(std::uint64_t uid)
        {
            s_exec_uid = uid;
            s_exec_prev_manual = Globals::Manual_Target_Snapshot();
            s_exec_prev_silent = Globals::Settings::Silent_Aim;
            s_exec_prev_keymode = Globals::Settings::Silent_Aim_Key_Mode;
            s_exec_prev_keyactive = Globals::Settings::Silent_Aim_Key_Active;
            Globals::Manual_Target_Replace(uid);
            Globals::Settings::Silent_Aim = true;
            Globals::Settings::Silent_Aim_Key_Mode = 2;
            Globals::Settings::Silent_Aim_Key_Active = true;
            s_exec_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
            s_exec_locked = true;
        }

        void Execute_Lock_End()
        {
            if (!s_exec_locked)
                return;
            s_exec_locked = false;
            s_exec_deadline = {};
            Globals::Manual_Target_Restore(s_exec_prev_manual, s_exec_uid);
            s_exec_uid = 0;
            Globals::Settings::Silent_Aim = s_exec_prev_silent;
            Globals::Settings::Silent_Aim_Key_Mode = s_exec_prev_keymode;
            Globals::Settings::Silent_Aim_Key_Active = s_exec_prev_keyactive;
        }

        bool Past_Deadline()
        {
            return s_exec_locked && std::chrono::steady_clock::now() > s_exec_deadline;
        }

        const SDK::Player* Find_Player(const std::shared_ptr<const std::vector<SDK::Player>>& snapshot,
            std::uint64_t uid)
        {
            const SDK::Player* out = nullptr;
            if (snapshot && uid != 0)
            {
                for (const auto& player : *snapshot)
                {
                    if (player.UserID == uid)
                    {
                        out = &player;
                        break;
                    }
                }
            }
            return out;
        }

        bool Target_Valid(const SDK::Player& player)
        {
            bool valid = player.Character.Address &&
                (player.Head.Address || player.HumanoidRootPart.Address);
            if (valid && player.KO)
                valid = false;
            if (valid && player.Humanoid.Address && player.Health <= 0.f)
                valid = false;
            return valid;
        }

        SDK::Vector3 Part_World(const SDK::Instance& part)
        {
            SDK::Vector3 out{};
            if (part.Address)
            {
                const SDK::Part p(part.Address);
                out = p.Get_PartPosition();
            }
            return out;
        }

        SDK::Matrix3 Look_At_Upright(const SDK::Vector3& from, const SDK::Vector3& to)
        {
            SDK::Matrix3 m{};
            m.data[0] = 1.f; m.data[4] = 1.f; m.data[8] = 1.f;
            SDK::Vector3 forward{ to.x - from.x, 0.f, to.z - from.z };
            const float flen = forward.magnitude();
            if (flen < 1e-4f)
                return m;
            forward = forward / flen;
            SDK::Vector3 right{ -forward.z, 0.f, forward.x };
            const float rlen = right.magnitude();
            if (rlen < 1e-4f)
                return m;
            right = right / rlen;
            const SDK::Vector3 up{ 0.f, 1.f, 0.f };
            m.data[0] = -right.x; m.data[1] = up.x; m.data[2] = -forward.x;
            m.data[3] = -right.y; m.data[4] = up.y; m.data[5] = -forward.y;
            m.data[6] = -right.z; m.data[7] = up.z; m.data[8] = -forward.z;
            return m;
        }

        SDK::Vector3 Local_HRP_Pos()
        {
            SDK::Vector3 pos{};
            if (Globals::LocalPlayer.HumanoidRootPart.Address)
            {
                SDK::Part hrp(Globals::LocalPlayer.HumanoidRootPart.Address);
                pos = hrp.Get_PartPosition();
                if (pos.x == 0.f && pos.y == 0.f && pos.z == 0.f)
                    pos = hrp.Get_Position();
            }
            return pos;
        }

        void Teleport_Local(const SDK::Vector3& pos)
        {
            if (!Globals::LocalPlayer.HumanoidRootPart.Address)
                return;
            if (pos.x == 0.f && pos.y == 0.f && pos.z == 0.f)
                return;
            SDK::Part local(Globals::LocalPlayer.HumanoidRootPart.Address);
            for (int i = 0; i < 50; i++)
                local.Set_PartPosition(pos);
        }

        void Restore_Local(const SDK::Vector3& pos)
        {
            if (!(pos.x == 0.f && pos.y == 0.f && pos.z == 0.f) &&
                Globals::LocalPlayer.HumanoidRootPart.Address)
            {
                SDK::Part local(Globals::LocalPlayer.HumanoidRootPart.Address);
                for (int i = 0; i < 5000; i++)
                    local.Set_PartPosition(pos);
            }
        }

        void Spectate_Head(const SDK::Player& target)
        {
            if (Globals::Camera.Address != 0)
            {
                std::uintptr_t subject = target.Humanoid.Address;
                if (!subject)
                    subject = target.Head.Address;
                if (subject)
                    SDK::Camera(Globals::Camera.Address).Set_Subject(subject);
            }
        }

        void Unspectate()
        {
            if (Globals::Camera.Address != 0 && Globals::LocalPlayer.Humanoid.Address)
                SDK::Camera(Globals::Camera.Address).Set_Subject(Globals::LocalPlayer.Humanoid.Address);
        }

        void Safe_Key_Press(char key, int hold_ms = 5, int cooldown_ms = 5)
        {
            static auto last_press = std::chrono::steady_clock::now();
            const auto now = std::chrono::steady_clock::now();
            if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_press).count() < 200)
                return;

            const BYTE vk = static_cast<BYTE>(MapVirtualKeyA(key, 0));
            keybd_event(0, vk, KEYEVENTF_SCANCODE, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(hold_ms));
            keybd_event(0, vk, KEYEVENTF_KEYUP, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(cooldown_ms));
            last_press = now;
        }

        bool Is_KO(const SDK::Player& player)
        {
            bool ko = player.KO;
            if (!ko && player.Humanoid.Address && player.MaxHealth > 0.f && player.Health <= 0.f)
                ko = true;
            return ko;
        }

        
        void Orbit_Setup(const SDK::Player& target)
        {
            static float angle = 0.f;
            constexpr float kTwoPi = 6.28318530718f;
            constexpr float kRadius = 4.5f;

            angle += 0.12f;
            if (angle > kTwoPi)
                angle -= kTwoPi;

            Spectate_Head(target);

            SDK::Vector3 center = Part_World(target.Head.Address ? target.Head
                : (target.UpperTorso.Address ? target.UpperTorso
                    : (target.Torso.Address ? target.Torso : target.HumanoidRootPart)));
            if (center.x == 0.f && center.y == 0.f && center.z == 0.f)
                return;

            const SDK::Vector3 final_pos{
                center.x + kRadius * std::sin(angle),
                center.y + 1.2f,
                center.z + kRadius * std::cos(angle)
            };

            if (!Globals::LocalPlayer.HumanoidRootPart.Address)
                return;
            SDK::Part local(Globals::LocalPlayer.HumanoidRootPart.Address);
            const SDK::Part prim = local.Get_Primitive();
            if (!prim.Address)
                return;

            const SDK::Matrix3 look = Look_At_Upright(final_pos, center);
            // Position + upright yaw only (no pitch) — silent aim handles shot direction.
            for (int i = 0; i < 80 && Driver && Driver->Get_Handle() && !Past_Deadline(); i++)
            {
                local.Set_PartPosition(final_pos);
                local.Write_Velocity(SDK::Vector3{ 0.f, 0.f, 0.f });
                if (prim.Address)
                    Driver->Write<SDK::Matrix3>(prim.Address + Offsets::Primitive::Rotation, look);
            }
        }

        
        void Rekt(std::uint64_t uid)
        {
            static std::string kGuns_s[] = { XS("[Revolver]"), XS("[Shotgun]"), XS("[Double-Barrel SG]"), XS("[TacticalShotgun]") }; static const char* kGuns[] = { kGuns_s[0].c_str(), kGuns_s[1].c_str(), kGuns_s[2].c_str(), kGuns_s[3].c_str() };

            while (Exec_Gates() && !Past_Deadline())
            {
                const auto snap = Globals::Player_Cache.get();
                const SDK::Player* target = Find_Player(snap, uid);
                if (!target || !Target_Valid(*target))
                    break;
                if (Is_KO(*target))
                    break;

                Orbit_Setup(*target);

                const auto snap2 = Globals::Player_Cache.get();
                target = Find_Player(snap2, uid);
                if (!target || Is_KO(*target))
                    break;

                // Fire cadence must follow OUR tool, not the target's.
                const std::string weapon = Globals::LocalPlayer.Tool_Name;

                INPUT input{};
                input.type = INPUT_MOUSE;
                input.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
                SendInput(1, &input, sizeof(input));

                bool single = false;
                for (const char* gun : kGuns)
                {
                    if (weapon == gun)
                    {
                        single = true;
                        break;
                    }
                }
                if (single)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(70));
                    input.mi.dwFlags = MOUSEEVENTF_LEFTUP;
                    SendInput(1, &input, sizeof(input));
                    std::this_thread::sleep_for(std::chrono::milliseconds(40));
                }
                else
                {
                    // Automatics: short hold then release so the next orbit tick can re-fire.
                    std::this_thread::sleep_for(std::chrono::milliseconds(90));
                    input.mi.dwFlags = MOUSEEVENTF_LEFTUP;
                    SendInput(1, &input, sizeof(input));
                }
            }

            INPUT up{};
            up.type = INPUT_MOUSE;
            up.mi.dwFlags = MOUSEEVENTF_LEFTUP;
            SendInput(1, &up, sizeof(up));
        }

        SDK::Vector3 Above_Lower_Torso(const SDK::Player& target)
        {
            SDK::Vector3 base = Part_World(target.LowerTorso.Address
                ? target.LowerTorso : target.Torso);
            if (!(base.x == 0.f && base.y == 0.f && base.z == 0.f))
                base.y += 2.5f;
            return base;
        }

        
        void Stomp(std::uint64_t uid)
        {
            int attempts = 0;
            while (attempts < 20 && Exec_Gates() && !Past_Deadline())
            {
                attempts++;
                const auto snap = Globals::Player_Cache.get();
                const SDK::Player* target = Find_Player(snap, uid);
                if (!target || !Target_Valid(*target))
                    break;
                if (!Is_KO(*target))
                    break;

                const SDK::Vector3 stomp_pos = Above_Lower_Torso(*target);
                if (stomp_pos.x == 0.f && stomp_pos.y == 0.f && stomp_pos.z == 0.f)
                    break;

                for (int i = 0; i < 5000 && Exec_Gates() && !Past_Deadline(); i++)
                    Teleport_Local(stomp_pos);

                Safe_Key_Press('E', 30, 150);
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
        }

        
        void Bring_To(std::uint64_t uid)
        {
            int attempts = 0;
            while (attempts < 20 && Exec_Gates() && !Past_Deadline())
            {
                attempts++;
                const auto snap = Globals::Player_Cache.get();
                const SDK::Player* target = Find_Player(snap, uid);
                if (!target || !Target_Valid(*target))
                    break;
                if (!Is_KO(*target))
                    break;

                const SDK::Vector3 bring_pos = Above_Lower_Torso(*target);
                if (bring_pos.x == 0.f && bring_pos.y == 0.f && bring_pos.z == 0.f)
                    break;

                for (int i = 0; i < 5000 && Exec_Gates() && !Past_Deadline(); i++)
                    Teleport_Local(bring_pos);

                Safe_Key_Press('G', 30, 150);
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
        }

        void Finish_Restore(const SDK::Vector3& saved)
        {
            Restore_Local(saved);
            Unspectate();
        }

        void Run_Bring(std::uint64_t uid)
        {
            Close_Menu_For_Execution();
            if (!Wait_Roblox_Focus())
            {
                return;
            }
            const SDK::Vector3 saved = Local_HRP_Pos();
            Execute_Lock_Begin(uid);
            Rekt(uid);
            if (Exec_Gates() && !Past_Deadline())
            {
                const auto snap = Globals::Player_Cache.get();
                const SDK::Player* target = Find_Player(snap, uid);
                if (target && Is_KO(*target))
                    Bring_To(uid);
            }
            Execute_Lock_End();
            Finish_Restore(saved);
        }

        void Run_Kill(std::uint64_t uid)
        {
            Close_Menu_For_Execution();
            if (!Wait_Roblox_Focus())
            {
                return;
            }
            const SDK::Vector3 saved = Local_HRP_Pos();
            Execute_Lock_Begin(uid);
            Rekt(uid);
            if (Exec_Gates() && !Past_Deadline())
            {
                const auto snap = Globals::Player_Cache.get();
                const SDK::Player* target = Find_Player(snap, uid);
                if (target && Is_KO(*target))
                    Stomp(uid);
            }
            Execute_Lock_End();
            Finish_Restore(saved);
        }

        bool Has_ForceField(const SDK::Player& player)
        {
            bool has = false;
            if (player.Character.Address)
            {
                SDK::Instance character(player.Character.Address);
                for (SDK::Instance child : character.Children())
                {
                    if (!child.Address)
                        continue;
                    if (child.Name() == XS("ForceField").c_str())
                    {
                        has = true;
                        break;
                    }
                }
            }
            return has;
        }

        void Run_AutoKill_Cycle(std::uint64_t uid)
        {
            auto snap = Globals::Player_Cache.get();
            const SDK::Player* target = Find_Player(snap, uid);
            bool proceed = (target != nullptr);

            while (proceed && Has_ForceField(*target))
            {
                if (s_autokill_uid.load() != uid || !Exec_Gates() || Past_Deadline())
                    proceed = false;
                else
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    snap = Globals::Player_Cache.get();
                    target = Find_Player(snap, uid);
                    if (!target)
                        proceed = false;
                }
            }

            if (proceed && (s_autokill_uid.load() != uid || !Exec_Gates()))
                proceed = false;

            if (proceed)
            {
                const SDK::Vector3 saved = Local_HRP_Pos();
                Execute_Lock_Begin(uid);
                Rekt(uid);

                if (s_autokill_uid.load() != uid || !Exec_Gates() || Past_Deadline())
                {
                    Execute_Lock_End();
                    Finish_Restore(saved);
                    proceed = false;
                }
                else
                {
                    snap = Globals::Player_Cache.get();
                    target = Find_Player(snap, uid);
                    if (target && Is_KO(*target))
                        Stomp(uid);

                    Execute_Lock_End();
                    Finish_Restore(saved);
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
            }
        }
    }

    void Bring(std::uint64_t uid)
    {
        if (uid != 0)
        {
            bool expected = false;
            if (s_busy.compare_exchange_strong(expected, true))
            {
                std::thread([uid] {
                    Run_Bring(uid);
                    s_busy.store(false);
                }).detach();
            }
        }
    }

    void Kill(std::uint64_t uid)
    {
        if (uid != 0)
        {
            bool expected = false;
            if (s_busy.compare_exchange_strong(expected, true))
            {
                std::thread([uid] {
                    Run_Kill(uid);
                    s_busy.store(false);
                }).detach();
            }
        }
    }

    void SetAutoKill(std::uint64_t uid)
    {
        s_autokill_uid.store(uid);
        if (uid != 0)
            Close_Menu_For_Execution();
    }

    std::uint64_t AutoKillTarget()
    {
        const std::uint64_t uid = s_autokill_uid.load();
        return uid;
    }

    bool IsBusy()
    {
        const bool busy = s_busy.load();
        return busy;
    }

    void RunService()
    {
        while (true)
        {
            const std::uint64_t uid = s_autokill_uid.load();
            if (uid == 0)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            bool expected = false;
            if (!s_busy.compare_exchange_strong(expected, true))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            if (s_autokill_uid.load() == uid && (Gates_Open() || Exec_Gates()))
            {
                Close_Menu_For_Execution();
                Wait_Roblox_Focus(2000);
                Run_AutoKill_Cycle(uid);
            }

            s_busy.store(false);
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

#pragma optimize("", on)
