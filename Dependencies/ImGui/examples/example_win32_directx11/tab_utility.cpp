#include "gui.h"
#include "gui_colors.h"
#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"
#include "Core/Features/Cheats/Arsenal/Arsenal.h"
#include "Core/Features/Cheats/CounterBlox/CounterBlox.h"
#include "Core/Features/Cheats/BladeBall/BladeBall.h"
#include "Core/Features/Cheats/Rivals/Rivals.h"
#include "Core/Features/Cheats/Rivals/SkinChanger/RivalsSkinChangerUI.h"
#include "Core/Features/Cheats/RapidFire/RapidFire.h"
#include "Core/Features/Cheats/Bloxstrike/Bloxstrike.h"
#include "Core/Features/Cheats/BushHide/BushHide.h"
#include "Core/Features/Cheats/TeleportTo/TeleportTo.h"
#include "Core/Features/Cheats/SkinChanger/SkinChanger.h"
#include <Windows.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <algorithm>
#include <vector>


#pragma optimize("", off)

namespace {

    bool aa_key_awaiting = false;
    bool aa_key_prev[0x100] = {};
    bool desync_key_awaiting = false;
    bool desync_key_prev[0x100] = {};
    bool tp_key_awaiting = false;
    bool tp_key_prev[0x100] = {};
    bool vh_key_awaiting = false;
    bool vh_key_prev[0x100] = {};
    bool vs_key_awaiting = false;
    bool vs_key_prev[0x100] = {};
    bool spin_key_awaiting = false;
    bool spin_key_prev[0x100] = {};
    bool ij_key_awaiting = false;
    bool ij_key_prev[0x100] = {};
    bool orbit_key_awaiting = false;
    bool orbit_key_prev[0x100] = {};
    bool bh_key_awaiting = false;
    bool bh_key_prev[0x100] = {};
    bool tt_key_awaiting = false;
    bool tt_key_prev[0x100] = {};
    bool fp_key_awaiting = false;
    bool fp_key_prev[0x100] = {};
    bool freecam_key_awaiting = false;
    bool freecam_key_prev[0x100] = {};
    bool macro_key_awaiting = false;
    bool macro_key_prev[0x100] = {};
    bool autoshoot_key_awaiting = false;
    bool autoshoot_key_prev[0x100] = {};
    bool inv_key_awaiting = false;
    bool inv_key_prev[0x100] = {};
    bool ragebot_key_awaiting = false;
    bool ragebot_key_prev[0x100] = {};

  // Selected skin index into GetSkinNamesForWeapon() list per weapon slot (0=none).
    int skin_sel[3] = {};
    bool skin_sel_synced = false;
    static constexpr int k_ui_weapon_idx[3] = { 15, 10, 2 };

    void Sync_Skin_Sel_From_Globals()
    {
        for (int ui = 0; ui < 3; ++ui)
        {
            skin_sel[ui] = 0;
            const int wi = k_ui_weapon_idx[ui];
            const char* want = Globals::Settings::Skin_Weapon_Name[wi];
            if (!want || !want[0])
                continue;
            const auto& tool = g_SkinChanger.GetWeaponName(wi);
            if (tool.empty())
                continue;
            const auto names = g_SkinChanger.GetSkinNamesForWeapon(tool);
            for (int n = 0; n < (int)names.size(); ++n)
            {
                if (_stricmp(names[n].c_str(), want) == 0)
                {
                    skin_sel[ui] = n + 1;
                    break;
                }
            }
        }
        skin_sel_synced = true;
    }

    void Util_Begin_Key_Await(bool* awaiting, bool* prev)
    {
        *awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                prev[vk] = false;
        }
    }

    void Util_Update_Key_Input(bool* awaiting, bool* prev, int* out_key)
    {
        if (!*awaiting)
            return;

        // ImGui receives mouse-button edges reliably even when the UI is disabled
        // during capture. Map its five supported buttons to Win32 virtual keys.
        const ImGuiIO& io = ImGui::GetIO();
        const int mouse_vk[5] = {
            VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2
        };
        for (int button = 0; button < 5; ++button)
        {
            if (io.MouseClicked[button])
            {
                *out_key = mouse_vk[button];
                *awaiting = false;
                return;
            }
        }

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            // Mouse buttons are handled from ImGui's click-edge data above.
            if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON ||
                vk == VK_XBUTTON1 || vk == VK_XBUTTON2)
                continue;

            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    *awaiting = false;
                    return;
                }
                *out_key = vk;
                *awaiting = false;
                return;
            }
            prev[vk] = down;
        }
    }

    bool Util_Is_Any_Key_Awaiting()
    {
        return aa_key_awaiting || desync_key_awaiting || tp_key_awaiting ||
            vh_key_awaiting || vs_key_awaiting || spin_key_awaiting ||
            ij_key_awaiting || orbit_key_awaiting || bh_key_awaiting ||
            tt_key_awaiting || fp_key_awaiting || freecam_key_awaiting ||
            macro_key_awaiting || autoshoot_key_awaiting || inv_key_awaiting ||
            (Globals::Settings::RageBot_Enabled && ragebot_key_awaiting);
    }

    const char* Orb_Key_Name(int vk)
    {
        static char buf[64];
        const std::string name = ui::key_name(vk);
        std::snprintf(buf, sizeof(buf), "%s", name.c_str());
        return buf;
    }

    void Orbit_Begin_Key_Await()
    {
        orbit_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                orbit_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                orbit_key_prev[vk] = false;
        }
    }

    void Bh_Begin_Key_Await()
    {
        bh_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                bh_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                bh_key_prev[vk] = false;
        }
    }

    void Bh_Update_Key_Input()
    {
        if (!bh_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !bh_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    bh_key_awaiting = false;
                    return;
                }
                Globals::Settings::BushHide_Key = vk;
                bh_key_awaiting = false;
                return;
            }
            bh_key_prev[vk] = down;
        }
    }

    void Orbit_Update_Key_Input()
    {
        if (!orbit_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !orbit_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    orbit_key_awaiting = false;
                    return;
                }
                Globals::Settings::Orbit_Key = vk;
                orbit_key_awaiting = false;
                return;
            }
            orbit_key_prev[vk] = down;
        }
    }

    void Tt_Begin_Key_Await()
    {
        tt_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                tt_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                tt_key_prev[vk] = false;
        }
    }

    void Tt_Update_Key_Input()
    {
        if (!tt_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !tt_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    tt_key_awaiting = false;
                    return;
                }
                Globals::Settings::TeleportTo_Key = vk;
                tt_key_awaiting = false;
                return;
            }
            tt_key_prev[vk] = down;
        }
    }

    void Fp_Begin_Key_Await()
    {
        fp_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                fp_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                fp_key_prev[vk] = false;
        }
    }

    void Fp_Update_Key_Input()
    {
        if (!fp_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !fp_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    fp_key_awaiting = false;
                    return;
                }
                Globals::Settings::FreezePlayer_Key = vk;
                fp_key_awaiting = false;
                return;
            }
            fp_key_prev[vk] = down;
        }
    }

    void Aa_Begin_Key_Await()
    {
        aa_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                aa_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                aa_key_prev[vk] = false;
        }
    }

    void Aa_Update_Key_Input()
    {
        if (!aa_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !aa_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    aa_key_awaiting = false;
                    return;
                }
                Globals::Settings::AntiAim_Key = vk;
                aa_key_awaiting = false;
                return;
            }
            aa_key_prev[vk] = down;
        }
    }

    void Desync_Begin_Key_Await()
    {
        desync_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                desync_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                desync_key_prev[vk] = false;
        }
    }

    void Desync_Update_Key_Input()
    {
        if (!desync_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !desync_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    desync_key_awaiting = false;
                    return;
                }
                Globals::Settings::Desync_Key = vk;
                desync_key_awaiting = false;
                return;
            }
            desync_key_prev[vk] = down;
        }
    }

    void Tp_Begin_Key_Await()
    {
        tp_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                tp_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                tp_key_prev[vk] = false;
        }
    }

    void Tp_Update_Key_Input()
    {
        if (!tp_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !tp_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    tp_key_awaiting = false;
                    return;
                }
                Globals::Settings::TpBack_Key = vk;
                tp_key_awaiting = false;
                return;
            }
            tp_key_prev[vk] = down;
        }
    }

    void Vh_Begin_Key_Await()
    {
        vh_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                vh_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                vh_key_prev[vk] = false;
        }
    }

    void Vh_Update_Key_Input()
    {
        if (!vh_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !vh_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    vh_key_awaiting = false;
                    return;
                }
                Globals::Settings::VoidHide_Key = vk;
                vh_key_awaiting = false;
                return;
            }
            vh_key_prev[vk] = down;
        }
    }

    void Vs_Begin_Key_Await()
    {
        vs_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                vs_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                vs_key_prev[vk] = false;
        }
    }

    void Vs_Update_Key_Input()
    {
        if (!vs_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !vs_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    vs_key_awaiting = false;
                    return;
                }
                Globals::Settings::VoidSpam_Key = vk;
                vs_key_awaiting = false;
                return;
            }
            vs_key_prev[vk] = down;
        }
    }

    void Spin_Begin_Key_Await()
    {
        spin_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                spin_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                spin_key_prev[vk] = false;
        }
    }

    void Spin_Update_Key_Input()
    {
        if (!spin_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !spin_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    spin_key_awaiting = false;
                    return;
                }
                Globals::Settings::Spinbot_Key = vk;
                spin_key_awaiting = false;
                return;
            }
            spin_key_prev[vk] = down;
        }
    }

    void Ij_Begin_Key_Await()
    {
        ij_key_awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                ij_key_prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                ij_key_prev[vk] = false;
        }
    }

    void Ij_Update_Key_Input()
    {
        if (!ij_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !ij_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    ij_key_awaiting = false;
                    return;
                }
                Globals::Settings::InfJump_Key = vk;
                ij_key_awaiting = false;
                return;
            }
            ij_key_prev[vk] = down;
        }
    }
}

void ui::tabs::utility(const TabCategory tab)
{
    if (tab.name != XS("Utility").c_str())
        return;

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));

    static int utility_sub = 0; // 0 Utility, 1 Rage
    static std::string utility_subtabs_s[] = { XS("Utility"), XS("Rage") }; static const char* utility_subtabs[] = { utility_subtabs_s[0].c_str(), utility_subtabs_s[1].c_str() };
    ui::draw_tab_toolbar(utility_subtabs, 2, &utility_sub);
    const bool key_capture_block_ui = Util_Is_Any_Key_Awaiting();
    ImGui::BeginDisabled(key_capture_block_ui);

    if (utility_sub == 0)
    {
    static int anim_h = 72;
    static int arsenal_h = 130;
    static int cb_h = 130;
    static int blade_h = 400;
    static int rivals_h = 210;
    static int bloxstrike_h = 320;
    static int util_h = 390;
    static int char_h = 130;

    const bool arsenal = Arsenal::IsArsenal();
    const bool cb = !arsenal && CounterBlox::IsCounterBlox();
    const bool blade = !arsenal && !cb && BladeBall::IsBladeBall();
    const bool rivals = !arsenal && !cb && !blade && Rivals::IsRivals();
    const bool bloxstrike = Bloxstrike::IsBloxstrike();
    if (!arsenal)
    {
        Globals::Settings::Arsenal_FastFire = false;
        Globals::Settings::Arsenal_NoRecoil = false;
        Globals::Settings::Arsenal_AllAuto = false;
        Globals::Settings::Arsenal_InfiniteAmmo = false;
    }
    if (!cb)
    {
        Globals::Settings::CB_NoSpread = false;
        Globals::Settings::CB_InfiniteAmmo = false;
    }
    if (!blade)
    {
        Globals::BladeBall::AutoParry = false;
        Globals::BladeBall::BallEsp = false;
        Globals::BladeBall::DrawParryRange = false;
    }
    if (!rivals)
    {
        Globals::Settings::Rivals_Skin_Changer = false;
    }
    if (!bloxstrike)
    {
        Globals::Settings::Bloxstrike_Skin_Changer = false;
    }

    // Hip height removed from UI.
    Globals::Settings::HipHeight_Enabled = false;

    // Skin changer sits where animation changer used to be.
    if (ui::begin_child_left(XS("dahood skin changer").c_str(), anim_h, XS("utility_main").c_str()))
    {
        if (ui::feature_matches(XS("skin changer").c_str()) || ui::feature_matches(XS("skin").c_str()) || ui::feature_matches(XS("dahood").c_str()))
        {
            ImGui::Checkbox(XS("skin changer").c_str(), &Globals::Settings::Skin_Changer);
            if (Globals::Settings::Skin_Changer)
            {
                ImGui::Checkbox(XS("bullet beams").c_str(), &Globals::Settings::Skin_Bullet_Beams);
                if (!skin_sel_synced)
                    Sync_Skin_Sel_From_Globals();

                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));

                auto draw_skin_combo = [&](int ui, const std::string& label, int weapon_idx)
                {
                    const auto& tool = g_SkinChanger.GetWeaponName(weapon_idx);
                    if (tool.empty())
                        return;
                    const auto names = g_SkinChanger.GetSkinNamesForWeapon(tool);
                    std::string combo_items = XS("None");
                    combo_items.push_back('\0');
                    for (const auto& n : names)
                    {
                        combo_items += n;
                        combo_items.push_back('\0');
                    }
                    combo_items.push_back('\0');

                    if (skin_sel[ui] < 0 || skin_sel[ui] > (int)names.size())
                        skin_sel[ui] = 0;

                    char combo_id[80];
                    std::snprintf(combo_id, sizeof(combo_id), "%s##skin_dd_%d", label.c_str(), weapon_idx);
                    ImGui::SetNextItemWidth(-1.f);
                    if (ui::combo(combo_id, &skin_sel[ui], combo_items.c_str()))
                    {
                        if (skin_sel[ui] <= 0 || skin_sel[ui] > (int)names.size())
                        {
                            Globals::Settings::Skin_Weapon_Name[weapon_idx][0] = '\0';
                            skin_sel[ui] = 0;
                        }
                        else
                        {
                            const std::string& pick = names[static_cast<size_t>(skin_sel[ui] - 1)];
                            strncpy_s(Globals::Settings::Skin_Weapon_Name[weapon_idx],
                                sizeof(Globals::Settings::Skin_Weapon_Name[weapon_idx]),
                                pick.c_str(), _TRUNCATE);
                            g_SkinChanger.RequestApply(tool.c_str(), pick.c_str());
                        }
                    }
                };

                draw_skin_combo(0, XS("Double-Barrel SG"), 15);
                draw_skin_combo(1, XS("Revolver"), 10);
                draw_skin_combo(2, XS("Tactical Shotgun"), 2);

                ImGui::PopStyleVar();
            }
        }
    }
    ImGui::EndChild();
    ui::autofit_child_height(XS("utility_main").c_str(), &anim_h, 40);

    if (ui::begin_child_left(XS("character").c_str(), char_h, XS("utility_character").c_str()))
    {
        ImGui::Checkbox(XS("headless").c_str(), &Globals::Settings::Headless_Enabled);
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("zero the local character's Head size (no head hitbox / headless look)\nhead transparency is always on and applies while headless is enabled").c_str());
        ImGui::Checkbox(XS("korblox").c_str(), &Globals::Settings::Korblox_Enabled);
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("komodo leg: transparent RightFoot/RightLowerLeg + korblox mesh on RightUpperLeg").c_str());
    }
    ImGui::EndChild();
    ui::autofit_child_height(XS("utility_character").c_str(), &char_h, 40);

    static int invsort_h = 80;
    if (ui::begin_child_left(XS("inventory sorter").c_str(), invsort_h, XS("utility_invsort").c_str()))
    {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
        ui::align_toggle_row();
        ImGui::Checkbox(XS("enable").c_str(), &Globals::Settings::InvSort_Enabled);
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("reorders the backpack into slots 1-6").c_str());
        {
            const std::string shown = ui::keybind_label(Globals::Settings::InvSort_Key, inv_key_awaiting, Globals::Settings::InvSort_Mode, 0);
            if (ui::keybind_pill("inv_bind", inv_key_awaiting, shown.c_str()))
            {
                if (inv_key_awaiting)
                    inv_key_awaiting = false;
                else
                    Util_Begin_Key_Await(&inv_key_awaiting, inv_key_prev);
            }
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("right-click for always / toggle / hold").c_str());
            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                ui::open_popup_left(XS("##inv_mode").c_str());
            if (ui::begin_popup_boxed(XS("##inv_mode").c_str()))
            {
                if (Globals::Settings::InvSort_Mode < 0 || Globals::Settings::InvSort_Mode > 2)
                    Globals::Settings::InvSort_Mode = 1;
                if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::InvSort_Mode == 0))
                    Globals::Settings::InvSort_Mode = 0;
                if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::InvSort_Mode == 1))
                    Globals::Settings::InvSort_Mode = 1;
                if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::InvSort_Mode == 2))
                    Globals::Settings::InvSort_Mode = 2;
                ui::end_popup_boxed();
            }

            ui::section_divider();
            static const char* kInvWeapons[] = {
                "None",
                "[Double-Barrel SG]", "[Revolver]", "[TacticalShotgun]", "[Knife]",
                "[Shotgun]", "[Silencer]", "[SilencerAR]", "[SMG]", "[AK47]", "[AR]", "[AUG]",
                "[Glock]", "[Rifle]", "[DrumShotgun]", "[DrumGun]", "[P90]", "[Vector]", "[LMG]",
                "[Flamethrower]", "[RPG]", "[GrenadeLauncher]", "[Taser]",
                "[Bat]", "[Crowbar]", "[Katana]", "[Pencil]", "[StopSign]", "[Pitchfork]", "[SledgeHammer]",
                "[Fists]", "[AmmoBox]", "[Medkit]", "[LockPicker]"
            };
            static const int kInvWeaponCount = (int)(sizeof(kInvWeapons) / sizeof(kInvWeapons[0]));
            static std::string inv_combo_items;
            if (inv_combo_items.empty())
            {
                for (int i = 0; i < kInvWeaponCount; ++i)
                {
                    inv_combo_items += kInvWeapons[i];
                    inv_combo_items.push_back('\0');
                }
                inv_combo_items.push_back('\0');
            }
            auto inv_slot_combo = [&](const char* label, char* slot, size_t slot_n)
            {
                int sel = 0;
                for (int i = 0; i < kInvWeaponCount; ++i)
                {
                    if (_stricmp(slot, kInvWeapons[i]) == 0)
                    {
                        sel = i;
                        break;
                    }
                }
                ImGui::SetNextItemWidth(-1.f);
                if (ui::combo(label, &sel, inv_combo_items.c_str()))
                {
                    if (sel < 0) sel = 0;
                    if (sel >= kInvWeaponCount) sel = 0;
                    strncpy_s(slot, slot_n, kInvWeapons[sel], _TRUNCATE);
                }
            };
            inv_slot_combo(XS("slot 1").c_str(), Globals::Settings::InvSort_Slot1, sizeof(Globals::Settings::InvSort_Slot1));
            inv_slot_combo(XS("slot 2").c_str(), Globals::Settings::InvSort_Slot2, sizeof(Globals::Settings::InvSort_Slot2));
            inv_slot_combo(XS("slot 3").c_str(), Globals::Settings::InvSort_Slot3, sizeof(Globals::Settings::InvSort_Slot3));
            inv_slot_combo(XS("slot 4").c_str(), Globals::Settings::InvSort_Slot4, sizeof(Globals::Settings::InvSort_Slot4));
            inv_slot_combo(XS("slot 5").c_str(), Globals::Settings::InvSort_Slot5, sizeof(Globals::Settings::InvSort_Slot5));
            inv_slot_combo(XS("slot 6").c_str(), Globals::Settings::InvSort_Slot6, sizeof(Globals::Settings::InvSort_Slot6));
        }
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();
    ui::autofit_child_height(XS("utility_invsort").c_str(), &invsort_h, 40);

    if (arsenal)
    {
        if (ui::begin_child_left(XS("arsenal Only").c_str(), arsenal_h, XS("utility_arsenal").c_str()))
        {
            ImGui::Checkbox(XS("fast fire rate").c_str(), &Globals::Settings::Arsenal_FastFire);
            ImGui::Checkbox(XS("no recoil").c_str(), &Globals::Settings::Arsenal_NoRecoil);
            ImGui::Checkbox(XS("all auto").c_str(), &Globals::Settings::Arsenal_AllAuto);
            ImGui::Checkbox(XS("infinite ammo").c_str(), &Globals::Settings::Arsenal_InfiniteAmmo);
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("utility_arsenal").c_str(), &arsenal_h, 40);
    }

    if (cb)
    {
        if (ui::begin_child_left(XS("counter blox Only").c_str(), cb_h, XS("utility_cb").c_str()))
        {
            ImGui::Checkbox(XS("no spread").c_str(), &Globals::Settings::CB_NoSpread);
            ImGui::Checkbox(XS("infinite ammo").c_str(), &Globals::Settings::CB_InfiniteAmmo);
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("utility_cb").c_str(), &cb_h, 40);
    }

    if (blade)
    {
        if (ui::begin_child_left(XS("blade ball Only").c_str(), blade_h, XS("utility_bladeball").c_str()))
        {
            ImGui::Checkbox(XS("auto parry").c_str(), &Globals::BladeBall::AutoParry);
            if (ImGui::Button(XS("auto set best settings").c_str(), ImVec2(-1.f, 0.f)))
            {
                BladeBall::ApplyBestSettings();
                Globals::BladeBall::AutoParry = true;
            }
            if (ImGui::IsItemHovered())
            {
                const float ping = BladeBall::ReadPingMs();
                if (ping >= 0.f)
                    ui::tooltip((XS("tunes distance / timing / cooldown from your ping (").c_str() +
                        std::to_string((int)(ping + 0.5f)) + XS(" ms)").c_str()).c_str());
                else
                    ui::tooltip(XS("tunes distance / timing / cooldown from your ping (using 70 ms fallback)").c_str());
            }

            ImGui::Checkbox(XS("clash mode").c_str(), &Globals::BladeBall::ClashMode);
            ImGui::Checkbox(XS("press F").c_str(), &Globals::BladeBall::PressF);
            ImGui::Checkbox(XS("predict timing").c_str(), &Globals::BladeBall::PredictTiming);
            ImGui::Checkbox(XS("ball esp").c_str(), &Globals::BladeBall::BallEsp);
            ImGui::Checkbox(XS("draw parry range").c_str(), &Globals::BladeBall::DrawParryRange);

            ImGui::SliderFloat(XS("parry distance").c_str(), &Globals::BladeBall::ParryDistance, 1.f, 80.f, XS("%.1f").c_str());
            ImGui::SliderFloat(XS("min ball speed").c_str(), &Globals::BladeBall::MinBallSpeed, 1.f, 80.f, XS("%.1f").c_str());
            ImGui::SliderFloat(XS("timing ms").c_str(), &Globals::BladeBall::ParryTimingMs, 80.f, 420.f, XS("%.0f").c_str());
            ImGui::SliderFloat(XS("cooldown ms").c_str(), &Globals::BladeBall::ParryCooldownMs, 1.f, 200.f, XS("%.0f").c_str());

            ImGui::ColorEdit4(XS("range color").c_str(), Globals::BladeBall::ParryRangeColor,
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar);
            ImGui::ColorEdit4(XS("ball color").c_str(), Globals::BladeBall::BallEspColor,
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar);
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("utility_bladeball").c_str(), &blade_h, 40);
    }

    if (rivals)
    {
        if (ui::begin_child_left(XS("rivals Only").c_str(), rivals_h, XS("utility_rivals").c_str()))
        {
            RivalsSkinUI::DrawUtilityPanel();
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("utility_rivals").c_str(), &rivals_h, 40);
    }

    if (bloxstrike)
    {
        if (ui::begin_child_left(XS("bloxstrike Only").c_str(), bloxstrike_h, XS("utility_bloxstrike").c_str()))
        {
            ImGui::Checkbox(XS("skin changer").c_str(), &Globals::Settings::Bloxstrike_Skin_Changer);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("equip the gun in-game, then press apply skins\nknives apply to CT / T Knife").c_str());

            if (Globals::Settings::Bloxstrike_Skin_Changer)
            {
                static std::vector<std::string> weps, skins, wears;
                static char wep_search[64] = {};
                Bloxstrike::Get_Weapons(weps);

                ImGui::SetNextItemWidth(-1.f);
                ImGui::InputTextWithHint(XS("##bs_wep_search").c_str(), XS("search weapon...").c_str(), wep_search, sizeof(wep_search));

                auto wep_match = [](const std::string& name, const char* q) -> bool
                {
                    if (!q || !q[0])
                        return true;
                    std::string a = name, b = q;
                    for (char& c : a) c = (char)std::tolower((unsigned char)c);
                    for (char& c : b) c = (char)std::tolower((unsigned char)c);
                    return a.find(b) != std::string::npos;
                };

                if (Globals::Settings::Bloxstrike_Weapon < 0 ||
                    Globals::Settings::Bloxstrike_Weapon >= (int)weps.size())
                    Globals::Settings::Bloxstrike_Weapon = 0;

                const char* wep_preview = weps.empty() ? XS("none").c_str() : weps[Globals::Settings::Bloxstrike_Weapon].c_str();
                if (ImGui::BeginCombo(XS("weapon").c_str(), wep_preview))
                {
                    for (int i = 0; i < (int)weps.size(); ++i)
                    {
                        if (!wep_match(weps[i], wep_search))
                            continue;
                        if (ImGui::Selectable(weps[i].c_str(), i == Globals::Settings::Bloxstrike_Weapon))
                        {
                            Globals::Settings::Bloxstrike_Weapon = i;
                            Globals::Settings::Bloxstrike_Skin = 0;
                            Globals::Settings::Bloxstrike_Wear = 0;
                        }
                    }
                    ImGui::EndCombo();
                }

                const std::string wep_name = weps.empty() ? std::string() : weps[Globals::Settings::Bloxstrike_Weapon];
                Bloxstrike::Get_Skins(wep_name, skins);
                if (Globals::Settings::Bloxstrike_Skin < 0 ||
                    Globals::Settings::Bloxstrike_Skin >= (int)skins.size())
                    Globals::Settings::Bloxstrike_Skin = 0;

                const char* skin_preview = skins.empty() ? XS("none").c_str() : skins[Globals::Settings::Bloxstrike_Skin].c_str();
                if (ImGui::BeginCombo(XS("skin").c_str(), skin_preview))
                {
                    for (int i = 0; i < (int)skins.size(); ++i)
                    {
                        if (ImGui::Selectable(skins[i].c_str(), i == Globals::Settings::Bloxstrike_Skin))
                        {
                            Globals::Settings::Bloxstrike_Skin = i;
                            Globals::Settings::Bloxstrike_Wear = 0;
                        }
                    }
                    ImGui::EndCombo();
                }

                const std::string skin_name = skins.empty() ? std::string() : skins[Globals::Settings::Bloxstrike_Skin];
                Bloxstrike::Get_Wears(wep_name, skin_name, wears);
                if (Globals::Settings::Bloxstrike_Wear < 0 ||
                    Globals::Settings::Bloxstrike_Wear >= (int)wears.size())
                    Globals::Settings::Bloxstrike_Wear = 0;

                const char* wear_preview = wears.empty() ? XS("Factory New").c_str() : wears[Globals::Settings::Bloxstrike_Wear].c_str();
                if (ImGui::BeginCombo(XS("wear").c_str(), wear_preview))
                {
                    for (int i = 0; i < (int)wears.size(); ++i)
                    {
                        if (ImGui::Selectable(wears[i].c_str(), i == Globals::Settings::Bloxstrike_Wear))
                            Globals::Settings::Bloxstrike_Wear = i;
                    }
                    ImGui::EndCombo();
                }

                if (ImGui::Button(XS("apply skins").c_str(), ImVec2(-1.f, 0.f)))
                    Bloxstrike::Request_Apply();
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("paint the selected skin onto your current viewmodel").c_str());

                if (ImGui::Button(XS("reapply skins").c_str(), ImVec2(-1.f, 0.f)))
                    Bloxstrike::Request_Reapply();
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("force re-apply (use after switching guns / rounds)").c_str());

                if (ImGui::Button(XS("rescan skins").c_str(), ImVec2(-1.f, 0.f)))
                    Bloxstrike::Request_Rescan();
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("reload weapon / skin lists from the game").c_str());

                if (weps.empty())
                    ui::text_line(XS("no skins found yet � join a round").c_str(), ui::colors::text_muted);
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("utility_bloxstrike").c_str(), &bloxstrike_h, 40);
    }

    if (ui::begin_child_right(XS("utilities").c_str(), util_h, XS("utility_utilities").c_str()))
    {
        if (ui::feature_matches(XS("anti stomp").c_str()) || ui::feature_matches(XS("antistomp").c_str()))
        {
            ui::align_toggle_row();
        ImGui::Checkbox(XS("anti stomp").c_str(), &Globals::Settings::AntiStomp);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("force Dead / K.O when you drop so you cannot be stomped").c_str());
            ui::section_divider();
        }

        ui::align_toggle_row();
        ImGui::Checkbox(XS("waypoint").c_str(), &Globals::Settings::TpBack_Enabled);
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("press bind to set a waypoint marker\nright-click bind: toggle / hold / always").c_str());

        {
            const std::string shown = ui::keybind_label(Globals::Settings::TpBack_Key, tp_key_awaiting, Globals::Settings::TpBack_Mode, 2);
            if (ui::keybind_pill("tp_bind", tp_key_awaiting, shown.c_str()))
            {
                if (tp_key_awaiting)
                    tp_key_awaiting = false;
                else
                    Tp_Begin_Key_Await();
            }

            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                ui::open_popup_left(XS("##tp_mode").c_str());

            if (ui::begin_popup_boxed(XS("##tp_mode").c_str()))
            {
                if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::TpBack_Mode == 0))
                    Globals::Settings::TpBack_Mode = 0;
                if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::TpBack_Mode == 1))
                    Globals::Settings::TpBack_Mode = 1;
                if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::TpBack_Mode == 2))
                    Globals::Settings::TpBack_Mode = 2;
                ui::end_popup_boxed();
            }
        }

        if (Globals::Settings::TpBack_Enabled)
        {
            ImGui::Checkbox(XS("teleport back").c_str(), &Globals::Settings::TpBack_Teleport);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("off by default � when on, press bind again to teleport to the waypoint").c_str());
            ImGui::Checkbox(XS("auto clear marker").c_str(), &Globals::Settings::TpBack_Auto_Clear);
            ImGui::Checkbox(XS("show marker").c_str(), &Globals::Settings::TpBack_Show_Marker);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("circle ESP marker at the waypoint").c_str());
        }

        
        ui::section_divider();
        ui::align_toggle_row();
        ImGui::Checkbox(XS("spinbot").c_str(), &Globals::Settings::Spinbot_Enabled);
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("spin local character on the Y axis\nright-click bind: hold/toggle").c_str());

        {
            const std::string shown_s = ui::keybind_label(
                Globals::Settings::Spinbot_Key, spin_key_awaiting, Globals::Settings::Spinbot_Mode, 2);
            const char* shown = shown_s.c_str();
            if (ui::keybind_pill("spin_bind", spin_key_awaiting, shown))
            {
                if (spin_key_awaiting)
                    spin_key_awaiting = false;
                else
                    Spin_Begin_Key_Await();
            }

            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                ui::open_popup_left(XS("##spin_mode").c_str());

            if (ui::begin_popup_boxed(XS("##spin_mode").c_str()))
            {
                if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::Spinbot_Mode == 2))
                {
                    Globals::Settings::Spinbot_Mode = 2;
                    Globals::Settings::Spinbot_Enabled = true;
                }
                if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::Spinbot_Mode == 0))
                    Globals::Settings::Spinbot_Mode = 0;
                if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::Spinbot_Mode == 1))
                    Globals::Settings::Spinbot_Mode = 1;
                ui::end_popup_boxed();
            }
        }

        if (Globals::Settings::Spinbot_Enabled)
            ImGui::SliderFloat(XS("spin speed").c_str(), &Globals::Settings::Spinbot_Speed, 0.01f, 0.5f, XS("%.3f").c_str());

        
        ui::section_divider();
        ui::align_toggle_row();
        ImGui::Checkbox(XS("infinite jump").c_str(), &Globals::Settings::InfJump_Enabled);
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("hold space while the bind is active to jump (uses JumpPower)\nright-click bind: toggle / hold / always").c_str());

        {
            const std::string shown = ui::keybind_label(Globals::Settings::InfJump_Key, ij_key_awaiting, Globals::Settings::InfJump_Mode, 2);
            if (ui::keybind_pill("ij_bind", ij_key_awaiting, shown.c_str()))
            {
                if (ij_key_awaiting)
                    ij_key_awaiting = false;
                else
                    Ij_Begin_Key_Await();
            }

            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                ui::open_popup_left(XS("##ij_mode").c_str());

            if (ui::begin_popup_boxed(XS("##ij_mode").c_str()))
            {
                if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::InfJump_Mode == 0))
                    Globals::Settings::InfJump_Mode = 0;
                if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::InfJump_Mode == 1))
                    Globals::Settings::InfJump_Mode = 1;
                if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::InfJump_Mode == 2))
                {
                    Globals::Settings::InfJump_Mode = 2;
                    Globals::Settings::InfJump_Enabled = true;
                }
                ui::end_popup_boxed();
            }
        }

        
        ui::section_divider();
        ui::align_toggle_row();
        ImGui::Checkbox(XS("freecam").c_str(), &Globals::Settings::Freecam_Enabled);
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("WASD move, space/ctrl up/down, mouse look\nright-click bind: toggle / hold / always").c_str());
        {
            const std::string shown = ui::keybind_label(Globals::Settings::Freecam_Key, freecam_key_awaiting, Globals::Settings::Freecam_Mode, 2);
            if (ui::keybind_pill("fc_bind", freecam_key_awaiting, shown.c_str()))
            {
                if (freecam_key_awaiting)
                    freecam_key_awaiting = false;
                else
                    Util_Begin_Key_Await(&freecam_key_awaiting, freecam_key_prev);
            }

            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                ui::open_popup_left(XS("##fc_mode").c_str());

            if (ui::begin_popup_boxed(XS("##fc_mode").c_str()))
            {
                if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::Freecam_Mode == 0))
                    Globals::Settings::Freecam_Mode = 0;
                if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::Freecam_Mode == 1))
                    Globals::Settings::Freecam_Mode = 1;
                if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::Freecam_Mode == 2))
                    Globals::Settings::Freecam_Mode = 2;
                ui::end_popup_boxed();
            }
        }
        if (Globals::Settings::Freecam_Enabled)
        {
            ImGui::SliderFloat(XS("fc speed").c_str(), &Globals::Settings::Freecam_Speed, 1.f, 500.f, XS("%.0f").c_str());
            ImGui::SliderFloat(XS("fc sens").c_str(), &Globals::Settings::Freecam_Sensitivity, 0.001f, 0.05f, XS("%.3f").c_str());
        }

        ui::section_divider();
        ui::align_toggle_row();
        ImGui::Checkbox(XS("macro").c_str(), &Globals::Settings::Macro_Enabled);
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("da hood movement macro\n3rd person: spams the I/O camera keys\n1st person: flicks the scroll wheel\nright-click bind: toggle / hold / always").c_str());
        {
            const std::string key_label = ui::keybind_label(Globals::Settings::Macro_Key, macro_key_awaiting, Globals::Settings::Macro_Mode, 2);
            if (ui::keybind_pill("macro_bind", macro_key_awaiting, key_label.c_str()))
            {
                if (macro_key_awaiting)
                    macro_key_awaiting = false;
                else
                    Util_Begin_Key_Await(&macro_key_awaiting, macro_key_prev);
            }

            if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                ui::open_popup_left(XS("##macro_mode").c_str());

            if (ui::begin_popup_boxed(XS("##macro_mode").c_str()))
            {
                if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::Macro_Mode == 0))
                    Globals::Settings::Macro_Mode = 0;
                if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::Macro_Mode == 1))
                    Globals::Settings::Macro_Mode = 1;
                if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::Macro_Mode == 2))
                    Globals::Settings::Macro_Mode = 2;
                ui::end_popup_boxed();
            }
        }

        // Options only when macro is enabled (don't auto-show).
        if (Globals::Settings::Macro_Enabled)
        {
            ui::combo(XS("perspective").c_str(), &Globals::Settings::Macro_Perspective,
                XS("First Person\0Third Person\0").c_str());
            if (Globals::Settings::Macro_Perspective < 0 || Globals::Settings::Macro_Perspective > 1)
                Globals::Settings::Macro_Perspective = 1;
            ImGui::SliderFloat(XS("delay").c_str(), &Globals::Settings::Macro_Delay, 0.f, 1000.f, XS("%.0f ms").c_str());
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("ms between each step - lower is faster (default 4)").c_str());
        }
    }
    ImGui::EndChild();
        ui::autofit_child_height(XS("utility_utilities").c_str(), &util_h, 40);
    }
    else
    {
        static int rage_h = 200;
        static int rage_opt_h = 80;

        if (ui::begin_child_left(XS("options").c_str(), rage_opt_h, XS("utility_rage_options").c_str()))
        {
            if (Globals::Settings::Orbit_Enabled)
            {
                ui::combo(XS("orbit type").c_str(), &Globals::Settings::Orbit_Type,
                    XS("Circle (XZ)\0Y-Axis Circle\0Random\0").c_str());
                ImGui::SliderFloat(XS("orbit radius").c_str(), &Globals::Settings::Orbit_Radius, 1.f, 50.f, XS("%.1f").c_str());
                ImGui::SliderFloat(XS("orbit speed").c_str(), &Globals::Settings::Orbit_Speed, 0.5f, 20.f, XS("%.1f").c_str());
                ImGui::SliderFloat(XS("orbit height").c_str(), &Globals::Settings::Orbit_Height, -10.f, 20.f, XS("%.1f").c_str());
                ImGui::SliderFloat(XS("max distance").c_str(), &Globals::Settings::Orbit_MaxDistance, 0.f, 10000.f,
                    Globals::Settings::Orbit_MaxDistance <= 0.f ? XS("inf").c_str() : XS("%.0f").c_str());
                ImGui::Checkbox(XS("spectate").c_str(), &Globals::Settings::Orbit_Spectate);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("camera subject follows the orbit target until the bind releases").c_str());
                ImGui::Checkbox(XS("return to origin").c_str(), &Globals::Settings::Orbit_Return_To_Origin);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("snap back to where orbit started when the bind turns off").c_str());
            }
            else
            {
                ui::text_line(XS("enable a rage feature").c_str(), ui::colors::text_disabled);
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("utility_rage_options").c_str(), &rage_opt_h, 40);

        if (ui::begin_child_right(XS("features").c_str(), rage_h, XS("utility_rage_main").c_str()))
        {
            if (ui::feature_matches(XS("rapid fire").c_str()) || ui::feature_matches(XS("rapidfire").c_str()))
            {
                ui::align_toggle_row();
        ImGui::Checkbox(XS("rapid fire").c_str(), &Globals::Settings::RapidFire_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("Da Hood script capture + Rivals weapon tables + auto click").c_str());
                if (Globals::Settings::RapidFire_Enabled)
                {
                    const char* game_modes[] = { "Auto", "Da Hood", "Rivals" };
                    if (Globals::Settings::RapidFire_Game < 0 || Globals::Settings::RapidFire_Game > 2)
                        Globals::Settings::RapidFire_Game = 0;
                    ImGui::Combo(XS("game").c_str(), &Globals::Settings::RapidFire_Game, game_modes, 3);
                    ImGui::SliderFloat(XS("cooldown (s)").c_str(), &Globals::Settings::RapidFire_Cooldown, 0.0001f, 0.5f, "%.4f", ImGuiSliderFlags_Logarithmic);
                    if (ImGui::IsItemHovered())
                        ui::tooltip(XS("minimum time between auto clicks / held cooldown target").c_str());
                    const bool rivals_mode = Globals::Settings::RapidFire_Game == 2
                        || (Globals::Settings::RapidFire_Game == 0 && Rivals::IsRivals());
                    if (rivals_mode)
                    {
                        ImGui::Checkbox(XS("hitbox expand").c_str(), &Globals::Settings::RapidFire_HitboxExp);
                        ImGui::Checkbox(XS("no spread").c_str(), &Globals::Settings::RapidFire_NoSpread);
                        ImGui::Checkbox(XS("fast reload").c_str(), &Globals::Settings::RapidFire_FastReload);
                        if (ImGui::Button(XS("rescan rivals tables").c_str()))
                            RapidFire::ScanNow();
                    }
                    else
                    {
                        ImGui::Checkbox(XS("auto reload").c_str(), &Globals::Settings::RapidFire_AutoReload);
                    }
                }
            }

            if (ui::feature_matches(XS("auto shoot").c_str()) || ui::feature_matches(XS("autoshoot").c_str()))
            {
                ui::align_toggle_row();
        ImGui::Checkbox(XS("auto shoot").c_str(), &Globals::Settings::AutoShoot_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("clicks while the bind is active\nright-click the key for toggle / hold / always").c_str());
                {
                    const std::string key_label = ui::keybind_label(Globals::Settings::AutoShoot_Key, autoshoot_key_awaiting, Globals::Settings::AutoShoot_Mode, 2);
                    if (ui::keybind_pill("autoshoot_bind", autoshoot_key_awaiting, key_label.c_str()))
                    {
                        if (autoshoot_key_awaiting)
                            autoshoot_key_awaiting = false;
                        else
                            Util_Begin_Key_Await(&autoshoot_key_awaiting, autoshoot_key_prev);
                    }
                    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                        ui::open_popup_left(XS("##autoshoot_mode").c_str());
                    if (ui::begin_popup_boxed(XS("##autoshoot_mode").c_str()))
                    {
                        if (Globals::Settings::AutoShoot_Mode < 0 || Globals::Settings::AutoShoot_Mode > 2)
                            Globals::Settings::AutoShoot_Mode = 1;
                        if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::AutoShoot_Mode == 0))
                            Globals::Settings::AutoShoot_Mode = 0;
                        if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::AutoShoot_Mode == 1))
                            Globals::Settings::AutoShoot_Mode = 1;
                        if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::AutoShoot_Mode == 2))
                            Globals::Settings::AutoShoot_Mode = 2;
                        ui::end_popup_boxed();
                    }
                }
                if (Globals::Settings::AutoShoot_Enabled)
                    ImGui::SliderFloat(XS("click delay").c_str(), &Globals::Settings::AutoShoot_Delay, 10.f, 500.f, XS("%.0f ms").c_str());
            }

            ui::align_toggle_row();
        ImGui::Checkbox(XS("orbit").c_str(), &Globals::Settings::Orbit_Enabled);
            {
            const char* shown = orbit_key_awaiting ? XS("press key...").c_str() : Orb_Key_Name(Globals::Settings::Orbit_Key);
            if (ui::keybind_pill("orbit_bind", orbit_key_awaiting, shown))
            {
                if (orbit_key_awaiting)
                    orbit_key_awaiting = false;
                else
                    Orbit_Begin_Key_Await();
            }

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##orbit_mode").c_str());

                if (ui::begin_popup_boxed(XS("##orbit_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::Orbit_Mode == 0))
                        Globals::Settings::Orbit_Mode = 0;
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::Orbit_Mode == 1))
                        Globals::Settings::Orbit_Mode = 1;
                    ui::end_popup_boxed();
                }
            }

            ui::align_toggle_row();
        ImGui::Checkbox(XS("void hide").c_str(), &Globals::Settings::VoidHide_Enabled);
            {
            const char* shown = vh_key_awaiting ? XS("press key...").c_str() : Orb_Key_Name(Globals::Settings::VoidHide_Key);
            if (ui::keybind_pill("vh_bind", vh_key_awaiting, shown))
            {
                if (vh_key_awaiting)
                    vh_key_awaiting = false;
                else
                    Vh_Begin_Key_Await();
            }

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##vh_mode").c_str());

                if (ui::begin_popup_boxed(XS("##vh_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::VoidHide_Mode == 0))
                        Globals::Settings::VoidHide_Mode = 0;
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::VoidHide_Mode == 1))
                        Globals::Settings::VoidHide_Mode = 1;
                    ui::end_popup_boxed();
                }
            }

            ui::align_toggle_row();
        ImGui::Checkbox(XS("void spam").c_str(), &Globals::Settings::VoidSpam_Enabled);
            {
            const char* shown = vs_key_awaiting ? XS("press key...").c_str() : Orb_Key_Name(Globals::Settings::VoidSpam_Key);
            if (ui::keybind_pill("vs_bind", vs_key_awaiting, shown))
            {
                if (vs_key_awaiting)
                    vs_key_awaiting = false;
                else
                    Vs_Begin_Key_Await();
            }

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##vs_mode").c_str());

                if (ui::begin_popup_boxed(XS("##vs_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::VoidSpam_Mode == 0))
                        Globals::Settings::VoidSpam_Mode = 0;
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::VoidSpam_Mode == 1))
                        Globals::Settings::VoidSpam_Mode = 1;
                    ui::end_popup_boxed();
                }
            }
            if (Globals::Settings::VoidSpam_Enabled)
                ImGui::SliderFloat(XS("void spam speed").c_str(), &Globals::Settings::VoidSpam_Speed, 1.f, 100.f, XS("%.0f").c_str());

            ui::align_toggle_row();
        ImGui::Checkbox(XS("ragebot").c_str(), &Globals::Settings::RageBot_Enabled);
            {
                const char* shown = ragebot_key_awaiting ? XS("press key...").c_str() : Orb_Key_Name(Globals::Settings::RageBot_Key);
                if (ui::keybind_pill("ragebot_bind", ragebot_key_awaiting, shown))
                {
                    if (ragebot_key_awaiting)
                        ragebot_key_awaiting = false;
                    else
                        Util_Begin_Key_Await(&ragebot_key_awaiting, ragebot_key_prev);
                }
                Util_Update_Key_Input(&ragebot_key_awaiting, ragebot_key_prev, &Globals::Settings::RageBot_Key);
                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##ragebot_mode").c_str());
                if (ui::begin_popup_boxed(XS("##ragebot_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::RageBot_Mode == 0))
                        Globals::Settings::RageBot_Mode = 0;
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::RageBot_Mode == 1))
                        Globals::Settings::RageBot_Mode = 1;
                    ui::end_popup_boxed();
                }
            }
            if (Globals::Settings::RageBot_Enabled)
            {
                ImGui::SliderFloat(XS("click interval").c_str(), &Globals::Settings::RageBot_Click_Interval, 10.f, 250.f, XS("%.0f ms").c_str());
                ImGui::SliderFloat(XS("attack duration").c_str(), &Globals::Settings::RageBot_Attack_Duration, 50.f, 1000.f, XS("%.0f ms").c_str());
                ImGui::SliderFloat(XS("target height").c_str(), &Globals::Settings::RageBot_Target_Height, -10.f, 10.f, XS("%.1f").c_str());
            }

            ui::align_toggle_row();
        ImGui::Checkbox(XS("bush hide").c_str(), &Globals::Settings::BushHide_Enabled);
            {
            const char* shown = bh_key_awaiting ? XS("press key...").c_str() : Orb_Key_Name(Globals::Settings::BushHide_Key);
            if (ui::keybind_pill("bh_bind", bh_key_awaiting, shown))
            {
                if (bh_key_awaiting)
                    bh_key_awaiting = false;
                else
                    Bh_Begin_Key_Await();
            }

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##bh_mode").c_str());

                if (ui::begin_popup_boxed(XS("##bh_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::BushHide_Mode == 0))
                        Globals::Settings::BushHide_Mode = 0;
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::BushHide_Mode == 1))
                        Globals::Settings::BushHide_Mode = 1;
                    ui::end_popup_boxed();
                }
            }

            ui::align_toggle_row();
        ImGui::Checkbox(XS("teleport to").c_str(), &Globals::Settings::TeleportTo_Enabled);
            {
            const char* shown = tt_key_awaiting ? XS("press key...").c_str() : Orb_Key_Name(Globals::Settings::TeleportTo_Key);
            if (ui::keybind_pill("tt_bind", tt_key_awaiting, shown))
            {
                if (tt_key_awaiting)
                    tt_key_awaiting = false;
                else
                    Tt_Begin_Key_Await();
            }

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##tt_mode").c_str());

                if (ui::begin_popup_boxed(XS("##tt_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::TeleportTo_Mode == 0))
                        Globals::Settings::TeleportTo_Mode = 0;
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::TeleportTo_Mode == 1))
                        Globals::Settings::TeleportTo_Mode = 1;
                    ui::end_popup_boxed();
                }
            }
            if (Globals::Settings::TeleportTo_Enabled)
                ImGui::SliderFloat(XS("stick smoothness").c_str(), &Globals::Settings::TeleportTo_Speed, 1.f, 100.f, XS("%.0f").c_str());

            ui::align_toggle_row();
        ImGui::Checkbox(XS("freeze player").c_str(), &Globals::Settings::FreezePlayer_Enabled);
            {
            const char* shown = fp_key_awaiting ? XS("press key...").c_str() : Orb_Key_Name(Globals::Settings::FreezePlayer_Key);
            if (ui::keybind_pill("fp_bind", fp_key_awaiting, shown))
            {
                if (fp_key_awaiting)
                    fp_key_awaiting = false;
                else
                    Fp_Begin_Key_Await();
            }

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##fp_mode").c_str());

                if (ui::begin_popup_boxed(XS("##fp_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::FreezePlayer_Mode == 0))
                        Globals::Settings::FreezePlayer_Mode = 0;
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::FreezePlayer_Mode == 1))
                        Globals::Settings::FreezePlayer_Mode = 1;
                    ui::end_popup_boxed();
                }
            }

            ui::align_toggle_row();
        ImGui::Checkbox(XS("anti aim").c_str(), &Globals::Settings::AntiAim_Enabled);
            {
            const char* shown = aa_key_awaiting ? XS("press key...").c_str() : Orb_Key_Name(Globals::Settings::AntiAim_Key);
            if (ui::keybind_pill("aa_bind", aa_key_awaiting, shown))
            {
                if (aa_key_awaiting)
                    aa_key_awaiting = false;
                else
                    Aa_Begin_Key_Await();
            }

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##aa_mode").c_str());

                if (ui::begin_popup_boxed(XS("##aa_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::AntiAim_Mode == 0))
                        Globals::Settings::AntiAim_Mode = 0;
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::AntiAim_Mode == 1))
                        Globals::Settings::AntiAim_Mode = 1;
                    ui::end_popup_boxed();
                }
            }

            ui::align_toggle_row();
        ImGui::Checkbox(XS("desync").c_str(), &Globals::Settings::Desync_Enabled);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("multi-FFlag desync (NextGen + physics/data sender) � others freeze your last pos").c_str());
            {
            const std::string shown = ui::keybind_label(Globals::Settings::Desync_Key, desync_key_awaiting, Globals::Settings::Desync_Mode, 2);
            if (ui::keybind_pill("ds_bind", desync_key_awaiting, shown.c_str()))
            {
                if (desync_key_awaiting)
                    desync_key_awaiting = false;
                else
                    Desync_Begin_Key_Await();
            }

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##desync_mode").c_str());

                if (ui::begin_popup_boxed(XS("##desync_mode").c_str()))
                {
                    if (ImGui::Selectable(XS("hold").c_str(), Globals::Settings::Desync_Mode == 0))
                        Globals::Settings::Desync_Mode = 0;
                    if (ImGui::Selectable(XS("toggle").c_str(), Globals::Settings::Desync_Mode == 1))
                        Globals::Settings::Desync_Mode = 1;
                    if (ImGui::Selectable(XS("always").c_str(), Globals::Settings::Desync_Mode == 2))
                        Globals::Settings::Desync_Mode = 2;
                    ui::end_popup_boxed();
                }
            }
            if (Globals::Settings::Desync_Enabled)
            {
                ImGui::Checkbox(XS("desync visualizer").c_str(), &Globals::Settings::Desync_Visualizer);
                if (Globals::Settings::Desync_Visualizer)
                {
                    ImGui::ColorEdit4(XS("desync color").c_str(), Globals::Settings::Desync_Visualizer_Color,
                        ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar);
                    ImGui::SliderFloat(XS("desync thickness").c_str(), &Globals::Settings::Desync_Visualizer_Thickness, 0.5f, 4.f, XS("%.1f").c_str());
                    ImGui::Checkbox(XS("desync pulse").c_str(), &Globals::Settings::Desync_Visualizer_Pulse);
                }
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("utility_rage_main").c_str(), &rage_h, 40);
    }
    ImGui::PopStyleVar();

    ImGui::EndDisabled();

    Aa_Update_Key_Input();
    Desync_Update_Key_Input();
    Orbit_Update_Key_Input();
    Tp_Update_Key_Input();
    Vh_Update_Key_Input();
    Vs_Update_Key_Input();
    Bh_Update_Key_Input();
    Tt_Update_Key_Input();
    Fp_Update_Key_Input();
    Spin_Update_Key_Input();
    Ij_Update_Key_Input();
    Util_Update_Key_Input(&freecam_key_awaiting, freecam_key_prev, &Globals::Settings::Freecam_Key);
    Util_Update_Key_Input(&macro_key_awaiting, macro_key_prev, &Globals::Settings::Macro_Key);
    Util_Update_Key_Input(&autoshoot_key_awaiting, autoshoot_key_prev, &Globals::Settings::AutoShoot_Key);
    Util_Update_Key_Input(&inv_key_awaiting, inv_key_prev, &Globals::Settings::InvSort_Key);
}

#pragma optimize("", on)
