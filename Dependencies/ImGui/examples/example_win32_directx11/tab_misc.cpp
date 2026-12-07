#include "gui.h"
#include "gui_colors.h"
#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"
#include <Windows.h>
#include <cstdio>
#include <cstring>

namespace {


#pragma optimize("", off)

    bool nc_key_awaiting = false;
    bool nc_key_prev[0x100] = {};
    bool jump_key_awaiting = false;
    bool jump_key_prev[0x100] = {};
    bool fly_key_awaiting = false;
    bool fly_key_prev[0x100] = {};
    bool ws_key_awaiting = false;
    bool ws_key_prev[0x100] = {};
    bool grav_key_awaiting = false;
    bool grav_key_prev[0x100] = {};
    bool tick_key_awaiting = false;
    bool tick_key_prev[0x100] = {};

    const char* Ws_Key_Name(int vk)
    {
        static char buf[128];
        const std::string name = ui::key_name(vk);
        std::snprintf(buf, sizeof(buf), "%s", name.c_str());
        return buf;
    }

    void Begin_Key_Await(bool* awaiting, bool* prev)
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

    void Update_Key_Input(bool* awaiting, bool* prev, int* out_key)
    {
        if (!*awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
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

    void Movement_Bind_Row(const char* checkbox_label, bool* enabled, const char* bind_id,
        const char* popup_id, bool* awaiting, bool* prev, int* key, int* mode,
        bool has_always)
    {
        if (!ui::feature_matches(checkbox_label))
            return;

        ImGui::AlignTextToFramePadding();
        ImGui::Checkbox(checkbox_label, enabled);

        const std::string shown = ui::keybind_label(*key, *awaiting, *mode, 2);
        if (ui::keybind_pill(bind_id, *awaiting, shown.c_str()))
        {
            if (*awaiting)
                *awaiting = false;
            else
                Begin_Key_Await(awaiting, prev);
        }

        if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
            ui::open_popup_left(popup_id);

        if (ui::begin_popup_boxed(popup_id))
        {
            if (ImGui::Selectable(XS("toggle").c_str(), *mode == 0))
                *mode = 0;
            if (ImGui::Selectable(XS("hold").c_str(), *mode == 1))
                *mode = 1;
            if (has_always && ImGui::Selectable(XS("always").c_str(), *mode == 2))
            {
                *mode = 2;
                *enabled = true;
            }
            ui::end_popup_boxed();
        }
    }
}

void ui::tabs::misc(const TabCategory tab)
{
    if (tab.name == XS("Misc").c_str())
    {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
        ui::draw_tab_toolbar(nullptr, 0, nullptr);

        // LEFT: movement — height tracks content (expands when options open).
        static int movement_h = 360;
        if (ui::begin_child_left(XS("movement").c_str(), movement_h, XS("misc_movement").c_str()))
        {
            Movement_Bind_Row(XS("fly").c_str(), &Globals::Settings::Fly_Enabled,
                XS("###fly_bind").c_str(), XS("##fly_mode").c_str(), &fly_key_awaiting, fly_key_prev,
                &Globals::Settings::Fly_Key, &Globals::Settings::Fly_Mode, true);
            if (Globals::Settings::Fly_Enabled)
            {
                static std::string fly_types_s[] = { XS("velocity"), XS("position"), XS("cframe") };
                static const char* fly_types[] = { fly_types_s[0].c_str(), fly_types_s[1].c_str(), fly_types_s[2].c_str() };
                ImGui::Combo(XS("Fly Mode").c_str(), &Globals::Settings::Fly_Type, fly_types, IM_ARRAYSIZE(fly_types));
                ImGui::SliderFloat(XS("Fly Speed").c_str(), &Globals::Settings::Fly_Speed, 1.f, 500.f, XS("%.0f").c_str());
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("WASD + SPACE/CTRL — bind a key (focus required)").c_str());
            }

            ui::section_divider();
            Movement_Bind_Row(XS("walkspeed").c_str(), &Globals::Settings::WalkSpeed_Enabled,
                XS("###ws_bind").c_str(), XS("##ws_mode").c_str(), &ws_key_awaiting, ws_key_prev,
                &Globals::Settings::WalkSpeed_Key, &Globals::Settings::WalkSpeed_Mode, true);
            if (Globals::Settings::WalkSpeed_Enabled)
            {
                static std::string ws_types_s[] = { XS("velocity"), XS("humanoid") };
                static const char* ws_types[] = { ws_types_s[0].c_str(), ws_types_s[1].c_str() };
                ImGui::Combo(XS("WS Mode").c_str(), &Globals::Settings::WalkSpeed_Type, ws_types, IM_ARRAYSIZE(ws_types));
                ImGui::SliderFloat(XS("Walk Speed").c_str(), &Globals::Settings::WalkSpeed_Speed, 1.f, 500.f, XS("%.0f").c_str());
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("velocity = AssemblyLinearVelocity; humanoid = WalkSpeed write").c_str());
            }

            ui::section_divider();
            Movement_Bind_Row(XS("gravity").c_str(), &Globals::Settings::Gravity_Enabled,
                XS("###grav_bind").c_str(), XS("##grav_mode").c_str(), &grav_key_awaiting, grav_key_prev,
                &Globals::Settings::Gravity_Key, &Globals::Settings::Gravity_Key_Mode, true);
            if (Globals::Settings::Gravity_Enabled)
            {
                ImGui::SliderFloat(XS("amount##gravity_val").c_str(), &Globals::Settings::Gravity_Value, 0.f, 500.f, XS("%.1f").c_str());
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("Lower gravity = floaty, higher = heavy. Default 196.2").c_str());
            }

            ui::section_divider();
            Movement_Bind_Row(XS("noclip").c_str(), &Globals::Settings::Noclip_Enabled,
                XS("###nc_bind").c_str(), XS("##nc_mode").c_str(), &nc_key_awaiting, nc_key_prev,
                &Globals::Settings::Noclip_Key, &Globals::Settings::Noclip_Mode, true);

            ui::section_divider();
            Movement_Bind_Row(XS("jump power").c_str(), &Globals::Settings::Jump_Enabled,
                XS("###jump_bind").c_str(), XS("##jump_mode").c_str(), &jump_key_awaiting, jump_key_prev,
                &Globals::Settings::Jump_Key, &Globals::Settings::Jump_Mode, true);
            if (Globals::Settings::Jump_Enabled)
            {
                ImGui::SliderFloat(XS("jump").c_str(), &Globals::Settings::Jump_Value, 1.f, 500.f, XS("%.0f").c_str());
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("humanoid JumpPower (game default 50)").c_str());
            }
            ui::section_divider();
            ImGui::AlignTextToFramePadding();
            ImGui::Checkbox(XS("no jump cooldown").c_str(), &Globals::Settings::NoJumpCooldown_Enabled);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("keeps JumpPower at 50 so games can't zero it after multi-jumps").c_str());

            ui::section_divider();
            Movement_Bind_Row(XS("tickrate").c_str(), &Globals::Settings::TickRate_Enabled,
                XS("###tick_bind").c_str(), XS("##tick_mode").c_str(), &tick_key_awaiting, tick_key_prev,
                &Globals::Settings::TickRate_Key, &Globals::Settings::TickRate_Mode, true);
            if (Globals::Settings::TickRate_Enabled)
            {
                ImGui::SliderFloat(XS("tickrate##tickrate").c_str(), &Globals::Settings::TickRate_Value, 1.f, 500.f, XS("%.0f").c_str());
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("misc_movement").c_str(), &movement_h, 300);

        // LEFT: hitbox
        static int hitbox_h = 160;
        if (ui::begin_child_left(XS("hitbox").c_str(), hitbox_h, XS("misc_hitbox").c_str()))
        {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
            if (ui::feature_matches(XS("hitbox expander").c_str()) || ui::feature_matches(XS("hitbox").c_str()))
            {
                ImGui::AlignTextToFramePadding();
                ImGui::Checkbox(XS("Hitbox Expander").c_str(), &Globals::Settings::Hitbox_Expander);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("expand enemy HRP / Fake parts for easier hits").c_str());
            }
            if (ui::feature_matches(XS("visualize hitbox").c_str()) || ui::feature_matches(XS("hitbox").c_str()))
            {
                ImGui::AlignTextToFramePadding();
                ImGui::Checkbox(XS("Visualize Hitbox").c_str(), &Globals::Settings::Hitbox_Visualize);
                // Right-align color like a keybind pill — plain SameLine was leaving a blank row.
                {
                    const float swatch = ImGui::GetFrameHeight();
                    ui::same_line_right(swatch);
                    ImGui::ColorEdit4(XS("##hb_col").c_str(), Globals::Settings::Hitbox_Color,
                        ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_AlphaBar);
                }
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("draw a 3D cube at hitbox size (works without ESP enabled)").c_str());
            }
            if (ui::feature_matches(XS("blood spoof").c_str()) || ui::feature_matches(XS("hitbox").c_str()) || ui::feature_matches(XS("blood").c_str()))
            {
                ImGui::AlignTextToFramePadding();
                ImGui::Checkbox(XS("Blood Spoof").c_str(), &Globals::Settings::Hitbox_Blood);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("reparent blood FX so Da Hood does not paint a giant blood cube").c_str());
            }
            if (Globals::Settings::Hitbox_Expander || Globals::Settings::Hitbox_Visualize || Globals::Settings::Hitbox_Blood)
            {
                if (ui::feature_matches(XS("hitbox size").c_str()) || ui::feature_matches(XS("hitbox").c_str()))
                    ImGui::SliderFloat(XS("Hitbox Size").c_str(), &Globals::Settings::Hitbox_Size, 5.f, 50.f, XS("%.0f").c_str());
                if (Globals::Settings::Hitbox_Blood &&
                    (ui::feature_matches(XS("blood mode").c_str()) || ui::feature_matches(XS("hitbox").c_str()) || ui::feature_matches(XS("blood").c_str())))
                {
                    if (Globals::Settings::Hitbox_Blood_Mode < 0 || Globals::Settings::Hitbox_Blood_Mode > 2)
                        Globals::Settings::Hitbox_Blood_Mode = 1;
                    ui::combo(XS("blood mode").c_str(), &Globals::Settings::Hitbox_Blood_Mode,
                        XS("Keep On Limb\0Torso\0Closest To Cursor\0").c_str());
                }
                if (Globals::Settings::Hitbox_Expander &&
                    (ui::feature_matches(XS("pass through").c_str()) || ui::feature_matches(XS("hitbox").c_str())))
                {
                    ImGui::Checkbox(XS("Pass Through").c_str(), &Globals::Settings::Hitbox_Pass_Through);
                    if (ImGui::IsItemHovered())
                        ui::tooltip(XS("disable collision on expanded HRP so you can walk through").c_str());
                }
                if (ui::feature_matches(XS("hb team").c_str()) || ui::feature_matches(XS("hitbox").c_str()) || ui::feature_matches(XS("team").c_str()))
                    ImGui::Checkbox(XS("HB Team Check").c_str(), &Globals::Settings::Hitbox_Team_Check);
                if (ui::feature_matches(XS("hb npc").c_str()) || ui::feature_matches(XS("hitbox").c_str()) || ui::feature_matches(XS("npc").c_str()))
                    ImGui::Checkbox(XS("HB NPC Check").c_str(), &Globals::Settings::Hitbox_NPC_Check);
            }
            ImGui::PopStyleVar();
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("misc_hitbox").c_str(), &hitbox_h, 90);

        // RIGHT: animation changer (own box)
        static int anim_h = 72;
        if (ui::begin_child_right(XS("animation").c_str(), anim_h, XS("misc_animation").c_str()))
        {
            ImGui::Checkbox(XS("animation changer").c_str(), &Globals::Settings::AnimationChanger_Enabled);
            if (Globals::Settings::AnimationChanger_Enabled)
            {
                const int prev_preset = Globals::Settings::Animation_Preset;
                ui::combo(XS("Preset").c_str(), &Globals::Settings::Animation_Preset,
                    "None\0Zombie\0Ninja\0Robot\0Levitation\0Cartoony\0"
                    "Superhero\0Elder\0Toy\0Old School\0Bubbly\0");
                if (Globals::Settings::Animation_Preset != prev_preset)
                {
                    Globals::Settings::Animation_Run = Globals::Settings::Animation_Preset;
                    Globals::Settings::Animation_Walk = Globals::Settings::Animation_Preset;
                    Globals::Settings::Animation_Jump = Globals::Settings::Animation_Preset;
                    Globals::Settings::Animation_Fall = Globals::Settings::Animation_Preset;
                    Globals::Settings::Animation_Idle1 = Globals::Settings::Animation_Preset;
                    Globals::Settings::Animation_Climb = Globals::Settings::Animation_Preset;
                    Globals::Settings::Animation_Swim = Globals::Settings::Animation_Preset;
                }
                static const char* kAnimItems =
                    "None\0Zombie\0Ninja\0Robot\0Levitation\0Cartoony\0"
                    "Superhero\0Elder\0Toy\0Old School\0Bubbly\0";
                ui::combo(XS("Run").c_str(), &Globals::Settings::Animation_Run, kAnimItems);
                ui::combo(XS("Walk").c_str(), &Globals::Settings::Animation_Walk, kAnimItems);
                ui::combo(XS("Jump").c_str(), &Globals::Settings::Animation_Jump, kAnimItems);
                ui::combo(XS("Fall").c_str(), &Globals::Settings::Animation_Fall, kAnimItems);
                ui::combo(XS("Idle 1").c_str(), &Globals::Settings::Animation_Idle1, kAnimItems);
                ui::combo(XS("Climb").c_str(), &Globals::Settings::Animation_Climb, kAnimItems);
                ui::combo(XS("Swim").c_str(), &Globals::Settings::Animation_Swim, kAnimItems);
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("misc_animation").c_str(), &anim_h, 60);

        ImGui::PopStyleVar();

        Update_Key_Input(&nc_key_awaiting, nc_key_prev, &Globals::Settings::Noclip_Key);
        Update_Key_Input(&jump_key_awaiting, jump_key_prev, &Globals::Settings::Jump_Key);
        Update_Key_Input(&fly_key_awaiting, fly_key_prev, &Globals::Settings::Fly_Key);
        Update_Key_Input(&ws_key_awaiting, ws_key_prev, &Globals::Settings::WalkSpeed_Key);
        Update_Key_Input(&grav_key_awaiting, grav_key_prev, &Globals::Settings::Gravity_Key);
        Update_Key_Input(&tick_key_awaiting, tick_key_prev, &Globals::Settings::TickRate_Key);
    }
}

#pragma optimize("", on)
