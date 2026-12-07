#include "gui.h"
#include "gui_colors.h"
#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"
#include "Core/Features/Cheats/WallCheck/MapParser.h"
#include <Windows.h>
#include <cstdio>
#include <cstring>
#include <string>


#pragma optimize("", off)

namespace {

    int combat_sub = 0; // 0 Silent, 1 Triggerbot


    bool trig_key_awaiting = false;
    bool trig_key_prev[0x100] = {};
    bool silent_key_awaiting = false;
    bool silent_target_key_awaiting = false;
    bool silent_key_prev[0x100] = {};
    bool silent_target_key_prev[0x100] = {};

    bool Is_Mouse_Vk(int vk)
    {
        return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON;
    }

    void Begin_Key_Await(bool* awaiting, bool* prev, bool allow_mouse)
    {
        *awaiting = true;
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5 && (allow_mouse || !Is_Mouse_Vk(vk)))
                prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                prev[vk] = false;
        }
    }

    void Update_Key_Await(bool* awaiting, bool* prev, int* out_key, bool allow_mouse)
    {
        if (!*awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            if (!allow_mouse && Is_Mouse_Vk(vk))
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

    
    void Bind_Key_Button(const char* id, bool* awaiting, bool* prev, int* key, bool allow_mouse, const char* tip,
        int mode = 0, int always_mode = 2)
    {
        const std::string klabel = ui::keybind_label(*key, *awaiting, mode, always_mode);
        if (ui::keybind_pill(id, *awaiting, klabel.c_str()))
        {
            if (*awaiting)
                *awaiting = false;
            else
                Begin_Key_Await(awaiting, prev, allow_mouse);
        }
        if (ImGui::IsItemHovered())
            ui::tooltip(tip);
    }

    void Key_Mode_Popup(int* value)
    {
        static const int order[] = { 2, 1, 0 };
        static std::string names_s[] = { XS("Always"), XS("Toggle"), XS("Hold") }; static const char* names[] = { names_s[0].c_str(), names_s[1].c_str(), names_s[2].c_str() };

        if (*value < 0 || *value > 2)
            *value = 0;

        if (ui::begin_popup_boxed(XS("##aim_kmode").c_str()))
        {
            for (int i = 0; i < 3; ++i)
            {
                if (ImGui::Selectable(names[i], *value == order[i]))
                {
                    *value = order[i];
                    ImGui::CloseCurrentPopup();
                }
            }
            ui::end_popup_boxed();
        }
    }

    // Silent_Aim_Key_Mode: 0=Toggle, 1=Hold, 2=Always
    void Silent_Key_Mode_Popup(int* value)
    {
        static const int order[] = { 2, 0, 1 };
        static std::string names_s[] = { XS("Always"), XS("Toggle"), XS("Hold") }; static const char* names[] = { names_s[0].c_str(), names_s[1].c_str(), names_s[2].c_str() };

        if (*value < 0 || *value > 2)
            *value = 2;

        if (ui::begin_popup_boxed(XS("##silent_kmode").c_str()))
        {
            for (int i = 0; i < 3; ++i)
            {
                if (ImGui::Selectable(names[i], *value == order[i]))
                {
                    *value = order[i];
                    ImGui::CloseCurrentPopup();
                }
            }
            ui::end_popup_boxed();
        }
    }

    // Triggerbot_Mode: 0=Hold, 1=Toggle, 2=Always
    void Trigger_Key_Mode_Popup(int* value)
    {
        static const int order[] = { 2, 1, 0 };
        static std::string names_s[] = { XS("Always"), XS("Toggle"), XS("Hold") }; static const char* names[] = { names_s[0].c_str(), names_s[1].c_str(), names_s[2].c_str() };

        if (*value < 0 || *value > 2)
            *value = 0;

        if (ui::begin_popup_boxed(XS("##trig_kmode").c_str()))
        {
            for (int i = 0; i < 3; ++i)
            {
                if (ImGui::Selectable(names[i], *value == order[i]))
                {
                    *value = order[i];
                    ImGui::CloseCurrentPopup();
                }
            }
            ui::end_popup_boxed();
        }
    }

    bool Feat(const char* label)
    {
        return ui::feature_matches(label);
    }

    void Draw_Combat_Subtabs()
    {
        static std::string labels_s[] = { XS("Silent"), XS("Triggerbot") }; static const char* labels[] = { labels_s[0].c_str(), labels_s[1].c_str() };
        if (combat_sub > 1) combat_sub = 0;
        ui::draw_tab_toolbar(labels, 2, &combat_sub);
    }

    void Draw_Silent()
    {
        const bool tgt_m = (Globals::Settings::Silent_Aim_Mode == 1);

        static int silent_h = 456;
        static int silent_checks_h = 156;
        static int silent_visuals_h = 110;

        if (ui::begin_child_left(XS("Main").c_str(), silent_h, XS("combat_silent_main").c_str()))
        {
            if (Feat(XS("Enabled").c_str()))
            {
                ui::align_toggle_row();
                ImGui::Checkbox(XS("Enabled").c_str(), &Globals::Settings::Silent_Aim);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("Masterswitch for silent aim\nright-click the keybind to change Hold/Toggle/Always").c_str());

                // Target mode uses its own pick-key; FOV mode uses the activation key.
                // Always keep the bind visible (incl. Always) so mode can be changed via right-click.
                if (tgt_m)
                {
                    Bind_Key_Button(XS("###silent_target_bind").c_str(), &silent_target_key_awaiting, silent_target_key_prev,
                        &Globals::Settings::Silent_Aim_Target_Key, false,
                        XS("Locks the silent target under your cursor\nright-click to change the key mode").c_str(),
                        Globals::Settings::Silent_Aim_Key_Mode, 2);
                }
                else
                {
                    Bind_Key_Button(XS("###silent_aim_bind").c_str(), &silent_key_awaiting, silent_key_prev,
                        &Globals::Settings::Silent_Aim_Key, false,
                        XS("Activates silent aim\nright-click to change the key mode").c_str(),
                        Globals::Settings::Silent_Aim_Key_Mode, 2);
                }

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##silent_kmode").c_str());

                Silent_Key_Mode_Popup(&Globals::Settings::Silent_Aim_Key_Mode);
                if (Globals::Settings::Silent_Aim_Key_Mode < 0 || Globals::Settings::Silent_Aim_Key_Mode > 2)
                    Globals::Settings::Silent_Aim_Key_Mode = 2;
                Globals::Settings::Silent_Aim_Target_Hold = (Globals::Settings::Silent_Aim_Key_Mode == 1);
            }

            if (Feat(XS("Silent Mode").c_str()))
            {
                ui::combo(XS("Silent Mode").c_str(), &Globals::Settings::Silent_Aim_Method, XS("Viewport\0Raycast\0").c_str());
                if (Globals::Settings::Silent_Aim_Method < 0 || Globals::Settings::Silent_Aim_Method > 1)
                    Globals::Settings::Silent_Aim_Method = 0;
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("Raycast: hooks Workspace:Raycast\nViewport: remaps camera only while shooting").c_str());
            }

            if (Globals::Settings::Silent_Aim_Method == 1
                && (Feat(XS("Wallbang").c_str()) || Feat(XS("Wall Bang").c_str())))
            {
                ImGui::Checkbox(XS("Wallbang").c_str(), &Globals::Settings::Silent_Aim_Wallbang);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("magic bullet: engine ray starts at target\nmethod Position Spoof also pulses your HRP").c_str());
                if (Globals::Settings::Silent_Aim_Wallbang)
                {
                    ui::combo(XS("Wallbang Method").c_str(), &Globals::Settings::Silent_Aim_Wallbang_Method,
                        XS("Engine Hook\0Position Spoof\0").c_str());
                    if (Globals::Settings::Silent_Aim_Wallbang_Method < 0 || Globals::Settings::Silent_Aim_Wallbang_Method > 1)
                        Globals::Settings::Silent_Aim_Wallbang_Method = 0;
                }
            }

            if (Feat(XS("Targeting Mode").c_str()))
            {
                ui::combo(XS("Targeting Mode").c_str(), &Globals::Settings::Silent_Aim_Mode, XS("FOV\0Target\0").c_str());
                if (Globals::Settings::Silent_Aim_Mode < 0 || Globals::Settings::Silent_Aim_Mode > 1)
                    Globals::Settings::Silent_Aim_Mode = 0;
            }

            if (Feat(XS("Hitpart").c_str()))
            {
                // 0 Closest Part (default), 1-5 bones, 6 Closest Point (bottom)
                ui::combo(XS("Hitpart").c_str(), &Globals::Settings::Silent_Aim_Part,
                    XS("Closest Part\0Head\0Torso\0HumanoidRootPart\0Left Leg\0Right Leg\0Closest Point\0").c_str());
                if (Globals::Settings::Silent_Aim_Part < 0 || Globals::Settings::Silent_Aim_Part > 6)
                    Globals::Settings::Silent_Aim_Part = 0;
            }

            if (Globals::Settings::Silent_Aim_Part == 6 && Feat(XS("Part Points").c_str()))
            {
                ImGui::SliderInt(XS("Part Points").c_str(), &Globals::Settings::Silent_Aim_Closest_Points, 1, 6);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("points per part grid + ray clamp on every limb (true closest)").c_str());
            }

            if (Feat(XS("Show FOV").c_str()) || Feat(XS("FOV").c_str()))
            {
                ImGui::Checkbox(XS("Show FOV").c_str(), &Globals::Settings::Silent_Aim_Fov_Vis);
                ImGui::SliderFloat(XS("FOV").c_str(), &Globals::Settings::Silent_Aim_Fov, 20.f, 1000.f, XS("%.0f px").c_str());
            }

            if (Feat(XS("Prediction").c_str()) || Feat(XS("Pred").c_str()))
            {
                ImGui::Checkbox(XS("Prediction").c_str(), &Globals::Settings::Silent_Aim_Prediction);
                if (Globals::Settings::Silent_Aim_Prediction)
                {
                    ImGui::SliderFloat(XS("Pred X").c_str(), &Globals::Settings::Silent_Aim_Prediction_X, 0.f, 3.f, XS("%.2f").c_str());
                    ImGui::SliderFloat(XS("Pred Y").c_str(), &Globals::Settings::Silent_Aim_Prediction_Y, 0.f, 3.f, XS("%.2f").c_str());
                    ImGui::SliderFloat(XS("Pred Z").c_str(), &Globals::Settings::Silent_Aim_Prediction_Z, 0.f, 3.f, XS("%.2f").c_str());
                }
            }

            if (Globals::Settings::Silent_Aim_Method == 1
                && (Feat(XS("Spread").c_str()) || Feat(XS("Hitchance").c_str())))
            {
                if (ImGui::Checkbox(XS("Spread").c_str(), &Globals::Settings::Silent_Aim_Spread))
                {
                    if (Globals::Settings::Silent_Aim_Spread && Globals::Settings::Silent_Aim_Hitchance >= 99.5f)
                        Globals::Settings::Silent_Aim_Hitchance = 80.f;
                }
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("pixel jitter on the silent point when the hitchance roll misses").c_str());
                if (Globals::Settings::Silent_Aim_Spread)
                {
                    ImGui::SliderFloat(XS("Hitchance").c_str(), &Globals::Settings::Silent_Aim_Hitchance, 0.f, 100.f, XS("%.0f").c_str());
                    ImGui::SliderFloat(XS("Spread X").c_str(), &Globals::Settings::Silent_Aim_Spread_X, 0.f, 64.f, XS("%.1f").c_str());
                    ImGui::SliderFloat(XS("Spread Y").c_str(), &Globals::Settings::Silent_Aim_Spread_Y, 0.f, 64.f, XS("%.1f").c_str());
                }
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("combat_silent_main").c_str(), &silent_h, 280);

        if (ui::begin_child_right(XS("Checks").c_str(), silent_checks_h, XS("combat_silent_checks").c_str()))
        {
            if (Feat(XS("Team Check").c_str()))
                ImGui::Checkbox(XS("Team Check").c_str(), &Globals::Settings::Team_Check);
            if (Feat(XS("Knocked Check").c_str()))
            {
                ImGui::Checkbox(XS("Knocked Check").c_str(), &Globals::Settings::KO_Check);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("skip knocked out players").c_str());
            }
            if (Feat(XS("Wall Check").c_str()))
            {
                ImGui::Checkbox(XS("Wall Check").c_str(), &Globals::Settings::Wall_Check);
                if (ImGui::IsItemHovered())
                {
                    char wall_tip[160];
                    std::snprintf(wall_tip, sizeof(wall_tip),
                        XS("skip targets behind collidable map geometry\nmap parts: %llu").c_str(),
                        (unsigned long long)MapParser::Count());
                    ui::tooltip("%s", wall_tip);
                }
            }
            // No Spread is always enabled (option hidden).
            Globals::Settings::Silent_Aim_No_Spread = true;
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("combat_silent_checks").c_str(), &silent_checks_h, 80);

        if (ui::begin_child_right(XS("Visuals").c_str(), silent_visuals_h, XS("combat_silent_visuals").c_str()))
        {
            if (Feat(XS("Tracer").c_str()))
            {
                ImGui::Checkbox(XS("Tracer").c_str(), &Globals::Settings::Silent_Aim_Tracer);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("draw a line to the silent aim target while locked").c_str());
                if (Globals::Settings::Silent_Aim_Tracer)
                {
                    ui::combo(XS("tracer origin").c_str(), &Globals::Settings::Silent_Aim_Tracer_Origin,
                        XS("Camera\0Mouse\0").c_str());
                    ImGui::Checkbox(XS("curvy tracer").c_str(), &Globals::Settings::Silent_Aim_Tracer_Curvy);
                }
            }

            if (Feat(XS("Highlight").c_str()))
            {
                ImGui::Checkbox(XS("Highlight").c_str(), &Globals::Settings::Silent_Aim_Highlight);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("white highlight on the player silent aim is locked onto").c_str());
            }

            if (Feat(XS("Target HUD").c_str()) || Feat(XS("HUD").c_str()))
            {
                ImGui::Checkbox(XS("Target HUD").c_str(), &Globals::Settings::Silent_Aim_HUD);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("avatar + green health / blue armor bars on the silent lock").c_str());
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("combat_silent_visuals").c_str(), &silent_visuals_h, 80);

        Update_Key_Await(&silent_key_awaiting, silent_key_prev, &Globals::Settings::Silent_Aim_Key, false);
        Update_Key_Await(&silent_target_key_awaiting, silent_target_key_prev, &Globals::Settings::Silent_Aim_Target_Key, false);
    }

    void Draw_Triggerbot()
    {
        static int trig_h = 220;
        static int trig_checks_h = 180;

        if (ui::begin_child_left(XS("Main").c_str(), trig_h, XS("combat_trig_main").c_str()))
        {
            if (Feat(XS("Enabled").c_str()))
            {
                ui::align_toggle_row();
                ImGui::Checkbox(XS("Enabled").c_str(), &Globals::Settings::Triggerbot);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("Masterswitch for the triggerbot\nright-click the keybind to change Hold/Toggle/Always").c_str());

                Bind_Key_Button(XS("###trig_bind").c_str(), &trig_key_awaiting, trig_key_prev,
                    &Globals::Settings::Triggerbot_Key, true,
                    XS("Activates the triggerbot\nright-click to change the key mode").c_str(),
                    Globals::Settings::Triggerbot_Mode, 2);

                if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                    ui::open_popup_left(XS("##trig_kmode").c_str());

                Trigger_Key_Mode_Popup(&Globals::Settings::Triggerbot_Mode);
                if (Globals::Settings::Triggerbot_Mode < 0 || Globals::Settings::Triggerbot_Mode > 2)
                    Globals::Settings::Triggerbot_Mode = 0;
            }

            if (Feat(XS("Delay").c_str()))
                ImGui::SliderFloat(XS("Delay").c_str(), &Globals::Settings::Triggerbot_Delay, 0.f, 500.f, XS("%.0f ms").c_str());

            if (Feat(XS("Cursor Range").c_str()))
                ImGui::SliderFloat(XS("Cursor Range").c_str(), &Globals::Settings::Triggerbot_Cursor_Threshold, 1.f, 100.f, XS("%.0f px").c_str());

            if (Feat(XS("Range Limit").c_str()) || Feat(XS("Max Range").c_str()))
            {
                ImGui::Checkbox(XS("Range Limit").c_str(), &Globals::Settings::Triggerbot_Range_Limit);
                if (Globals::Settings::Triggerbot_Range_Limit)
                    ImGui::SliderFloat(XS("Max Range").c_str(), &Globals::Settings::Triggerbot_Max_Range, 10.f, 1000.f, XS("%.0f").c_str());
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("combat_trig_main").c_str(), &trig_h, 160);

        if (ui::begin_child_right(XS("Checks").c_str(), trig_checks_h, XS("combat_trig_checks").c_str()))
        {
            if (Feat(XS("Team Check").c_str()))
                ImGui::Checkbox(XS("Team Check").c_str(), &Globals::Settings::Triggerbot_Team_Check);
            if (Feat(XS("Friend Check").c_str()) || Feat(XS("Friend").c_str()))
            {
                ImGui::Checkbox(XS("Friend Check").c_str(), &Globals::Settings::Triggerbot_Friend_Check);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("skip whitelisted players (friends)").c_str());
            }
            if (Feat(XS("NPC Check").c_str()))
                ImGui::Checkbox(XS("NPC Check").c_str(), &Globals::Settings::Triggerbot_NPC_Check);
            if (Feat(XS("Knocked Check").c_str()))
                ImGui::Checkbox(XS("Knocked Check").c_str(), &Globals::Settings::Triggerbot_Knocked_Check);
            if (Feat(XS("Wall Check").c_str()))
                ImGui::Checkbox(XS("Wall Check").c_str(), &Globals::Settings::Triggerbot_Wall_Check);
            if (Feat(XS("Knife Check").c_str()) || Feat(XS("Knife").c_str()))
            {
                ImGui::Checkbox(XS("Knife Check").c_str(), &Globals::Settings::Triggerbot_Knife_Check);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("don't click while holding a knife").c_str());
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("combat_trig_checks").c_str(), &trig_checks_h, 140);

        Update_Key_Await(&trig_key_awaiting, trig_key_prev, &Globals::Settings::Triggerbot_Key, true);
    }

}

void ui::tabs::combat(const TabCategory tab)
{
    if (tab.name != XS("Aiming").c_str())
    {
        return;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
    Draw_Combat_Subtabs();

    if (combat_sub == 0)
        Draw_Silent();
    else
        Draw_Triggerbot();

    ImGui::PopStyleVar();
}

#pragma optimize("", on)
