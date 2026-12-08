
static void panel_misc(int side, float width)
{
  clamp_i(&Globals::Settings::Fly_Mode, 0, 2);
  clamp_i(&Globals::Settings::Fly_Type, 0, 2);
  clamp_i(&Globals::Settings::WalkSpeed_Mode, 0, 2);
  clamp_i(&Globals::Settings::WalkSpeed_Type, 0, 1);
  clamp_i(&Globals::Settings::Jump_Mode, 0, 2);
  clamp_i(&Globals::Settings::Noclip_Mode, 0, 2);
  Globals::Settings::Gravity_Key = 0;
  Globals::Settings::Gravity_Key_Mode = 2;
  Globals::Settings::TickRate_Key = 0;
  Globals::Settings::TickRate_Mode = 2;
  Globals::Settings::InfJump_Key = 0;
  Globals::Settings::InfJump_Mode = 2;
  clamp_i(&Globals::Settings::Freecam_Mode, 0, 2);
  clamp_i(&Globals::Settings::Spinbot_Mode, 0, 2);
  clamp_i(&Globals::Settings::Desync_Mode, 0, 2);
  clamp_i(&Globals::Settings::AntiAim_Mode, 0, 1);
  clamp_i(&Globals::Settings::RapidFire_Game, 0, 2);
  clamp_i(&Globals::Settings::Animation_Preset, 0, k_anim_count);

  if (side == 0) {
    begin_group("ms_l0", width);
    group_title("MOVEMENT");
    mod_checkbox_key("Fly", &Globals::Settings::Fly_Enabled, "kb_fly",
                     &Globals::Settings::Fly_Key, &Globals::Settings::Fly_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Settings::Fly_Enabled) {
      egui::combo("Fly Type", &Globals::Settings::Fly_Type, k_z_fly_type);
      egui::slider_float("Fly Speed", &Globals::Settings::Fly_Speed, 1.f, 500.f, "%.0f");
    }
    mod_checkbox_key("Walk Speed", &Globals::Settings::WalkSpeed_Enabled, "kb_ws",
                     &Globals::Settings::WalkSpeed_Key, &Globals::Settings::WalkSpeed_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Settings::WalkSpeed_Enabled) {
      egui::combo("Speed Type", &Globals::Settings::WalkSpeed_Type, k_z_ws_type);
      egui::slider_float("Speed", &Globals::Settings::WalkSpeed_Speed, 1.f, 500.f, "%.0f");
    }
    mod_checkbox_key("Jump Power", &Globals::Settings::Jump_Enabled, "kb_jump",
                     &Globals::Settings::Jump_Key, &Globals::Settings::Jump_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Settings::Jump_Enabled)
      egui::slider_float("Jump", &Globals::Settings::Jump_Value, 1.f, 500.f, "%.0f");
    egui::checkbox("No Jump Cooldown", &Globals::Settings::NoJumpCooldown_Enabled);
    egui::checkbox("Infinite Jump", &Globals::Settings::InfJump_Enabled);
    mod_checkbox_key("Noclip", &Globals::Settings::Noclip_Enabled, "kb_nc",
                     &Globals::Settings::Noclip_Key, &Globals::Settings::Noclip_Mode, KbOrder::ToggleHoldAlways);
    egui::checkbox("Gravity", &Globals::Settings::Gravity_Enabled);
    if (Globals::Settings::Gravity_Enabled)
      egui::slider_float("Gravity", &Globals::Settings::Gravity_Value, 0.f, 500.f, "%.1f");
    egui::checkbox("Hip Height", &Globals::Settings::HipHeight_Enabled);
    if (Globals::Settings::HipHeight_Enabled)
      egui::slider_float("Hip Height", &Globals::Settings::HipHeight_Value, 0.f, 20.f, "%.1f");
    egui::checkbox("Tickrate", &Globals::Settings::TickRate_Enabled);
    if (Globals::Settings::TickRate_Enabled)
      egui::slider_float("Tickrate", &Globals::Settings::TickRate_Value, 1.f, 500.f, "%.0f");
    mod_checkbox_key("Freecam", &Globals::Settings::Freecam_Enabled, "kb_fc",
                     &Globals::Settings::Freecam_Key, &Globals::Settings::Freecam_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Settings::Freecam_Enabled) {
      egui::slider_float("Freecam Speed", &Globals::Settings::Freecam_Speed, 1.f, 300.f, "%.0f");
      egui::slider_float("Freecam Sensitivity", &Globals::Settings::Freecam_Sensitivity, 0.001f, 0.05f, "%.3f");
    }
    end_group();
  }

  if (side == 1) {
    begin_group("ms_r0", width);
    group_title("MISC");
    const bool safe_misc = Globals::Settings::Safe_Mode;
    if (safe_misc) draw_safe_disabled_banner();
    ImGui::BeginDisabled(safe_misc);
    mod_checkbox_key("Spinbot", &Globals::Settings::Spinbot_Enabled, "kb_spin",
                     &Globals::Settings::Spinbot_Key, &Globals::Settings::Spinbot_Mode, KbOrder::HoldToggleAlways);
    if (Globals::Settings::Spinbot_Enabled)
      egui::slider_float("Spin Speed", &Globals::Settings::Spinbot_Speed, 0.01f, 1.f, "%.3f");
    egui::checkbox("Desync", &Globals::Settings::Desync_Enabled);
    {
      const float key_w = egui::key_pill_width(Globals::Settings::Desync_Key);
      egui::same_line_right(egui::layout.swatch + egui::dpi(6.f) + key_w);
      egui::color_button("##desync_col", Globals::Settings::Desync_Visualizer_Color, true);
      ImGui::SameLine(0.f, egui::dpi(6.f));
      mod_keybind("kb_desync", &Globals::Settings::Desync_Key, &Globals::Settings::Desync_Mode, KbOrder::HoldToggleAlways);
    }
    if (Globals::Settings::Desync_Enabled) {
      egui::checkbox("Desync Visualizer", &Globals::Settings::Desync_Visualizer);
      if (Globals::Settings::Desync_Visualizer) {
        egui::slider_float("Desync Thickness", &Globals::Settings::Desync_Visualizer_Thickness, 0.5f, 4.f, "%.1f");
        egui::checkbox("Desync Pulse", &Globals::Settings::Desync_Visualizer_Pulse);
      }
    }
    mod_checkbox_key("Anti Aim", &Globals::Settings::AntiAim_Enabled, "kb_aa",
                     &Globals::Settings::AntiAim_Key, &Globals::Settings::AntiAim_Mode, KbOrder::HoldToggle);
    egui::checkbox("Rapid Fire", &Globals::Settings::RapidFire_Enabled);
    if (Globals::Settings::RapidFire_Enabled) {
      egui::combo("Game", &Globals::Settings::RapidFire_Game, k_z_rf_game);
      egui::slider_float("Cooldown", &Globals::Settings::RapidFire_Cooldown, 0.0001f, 0.5f, "%.4f s");
      egui::checkbox("Hitbox Expand", &Globals::Settings::RapidFire_HitboxExp);
      egui::checkbox("No Spread", &Globals::Settings::RapidFire_NoSpread);
      egui::checkbox("Fast Reload", &Globals::Settings::RapidFire_FastReload);
      egui::checkbox("Auto Reload", &Globals::Settings::RapidFire_AutoReload);
      if (egui::button("Rescan"))
        RapidFire::ScanNow();
    }
    ImGui::EndDisabled();
    egui::checkbox("Headless", &Globals::Settings::Headless_Enabled);
    egui::checkbox("Korblox", &Globals::Settings::Korblox_Enabled);
    egui::checkbox("Anti AFK", &Globals::Settings::AntiAFK_Enabled);
    egui::checkbox("Anti Stomp", &Globals::Settings::AntiStomp);
    end_group();
  }
}

static void draw_primary_skin_row(int weapon_index, const char* label, const char* tool)
{
  const auto names = g_SkinChanger.GetSkinNamesForWeapon(tool);
  std::vector<std::string> storage;
  storage.reserve(names.size() + 1);
  storage.emplace_back("None");
  for (const auto& n : names)
    storage.push_back(n);
  std::vector<const char*> items;
  items.reserve(storage.size());
  for (const auto& s : storage)
    items.push_back(s.c_str());

  static int row_sel[SkinChanger::k_dahood_weapon_slots] = {};
  if (row_sel[weapon_index] < 0 || row_sel[weapon_index] >= (int)items.size()) {
    row_sel[weapon_index] = 0;
    const char* want = Globals::Settings::Skin_Weapon_Name[weapon_index];
    if (want && want[0]) {
      for (int n = 0; n < (int)names.size(); ++n) {
        if (_stricmp(names[(size_t)n].c_str(), want) == 0) {
          row_sel[weapon_index] = n + 1;
          break;
        }
      }
    }
  }
  const int prev = row_sel[weapon_index];
  const std::string z = join_zstr_vec(items);
  egui::combo(label, &row_sel[weapon_index], z.c_str());
  if (row_sel[weapon_index] != prev) {
    if (row_sel[weapon_index] <= 0) {
      Globals::Settings::Skin_Weapon_Name[weapon_index][0] = '\0';
      row_sel[weapon_index] = 0;
    } else {
      const std::string& pick = names[(size_t)(row_sel[weapon_index] - 1)];
      strncpy_s(Globals::Settings::Skin_Weapon_Name[weapon_index],
                sizeof(Globals::Settings::Skin_Weapon_Name[weapon_index]),
                pick.c_str(), _TRUNCATE);
      g_SkinChanger.RequestApply(tool, pick.c_str());
    }
  }
}

static void panel_utility(int side, float width)
{
  if (!Arsenal::IsArsenal()) {
    Globals::Settings::Arsenal_FastFire = false;
    Globals::Settings::Arsenal_NoRecoil = false;
    Globals::Settings::Arsenal_AllAuto = false;
    Globals::Settings::Arsenal_InfiniteAmmo = false;
  }
  if (!CounterBlox::IsCounterBlox()) {
    Globals::Settings::CB_NoSpread = false;
    Globals::Settings::CB_InfiniteAmmo = false;
  }
  if (!BladeBall::IsBladeBall()) {
    Globals::BladeBall::AutoParry = false;
    Globals::BladeBall::BallEsp = false;
    Globals::BladeBall::DrawParryRange = false;
  }
  // Don't force-clear game toggles here — Games tab owns enable state;
  // feature code no-ops when not in the matching place.

  clamp_i(&Globals::Settings::Animation_Preset, 0, k_anim_count);
  clamp_i(&Globals::Settings::TpBack_Mode, 0, 2);
  clamp_i(&Globals::Settings::Macro_Mode, 0, 2);
  clamp_i(&Globals::Settings::Macro_Perspective, 0, 1);

  static const int k_primary_idx[] = { 15, 10, 2 };
  static const char* k_primary_tools[] = { "[Double-Barrel SG]", "[Revolver]", "[TacticalShotgun]" };
  static const char* k_primary_labels[] = { "Double-Barrel", "Revolver", "Tactical Shotgun" };

  if (side == 0) {
    begin_group("ut_l0", width);
    group_title("SKIN CHANGER");
    egui::checkbox("Skin Changer", &Globals::Settings::Skin_Changer);
    if (Globals::Settings::Skin_Changer) {
      egui::checkbox("Bullet Beams", &Globals::Settings::Skin_Bullet_Beams);
      for (int u = 0; u < 3; ++u) {
        const int wi = k_primary_idx[u];
        draw_primary_skin_row(wi, k_primary_labels[u], k_primary_tools[u]);
        (void)wi;
      }
      static bool show_all_weapons = false;
      egui::checkbox("All Weapons", &show_all_weapons);
      if (show_all_weapons) {
        // Close the splitter card before listing — nested BeginChild inside
        // begin_group's draw-list splitter corrupts channels (invisible GUI / overflow).
        end_group();

        begin_group("ut_l0_all", width);
        group_title("ALL WEAPONS");
        static const char* k_extra_labels[SkinChanger::k_dahood_weapon_slots] = {
            "Silencer AR", "SMG", "Tactical SG", "AK-47", "AUG", "AR", "Glock", "Shotgun",
            "Silencer", "P90", "Revolver", "RPG", "LMG", "Flamethrower", "Drum Gun", "Double-Barrel"
        };
        const float list_w = ImMax(1.f, width - layout.card_pad_x * 2.f);
        ImGui::BeginChild("##dh_skin_scroll", ImVec2(list_w, egui::dpi(220.f)), false,
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysUseWindowPadding);
        ImGui::PushItemWidth(ImMax(1.f, ImGui::GetContentRegionAvail().x));
        for (int i = 0; i < SkinChanger::k_dahood_weapon_slots; ++i) {
          const auto& tool = g_SkinChanger.GetWeaponName(i);
          if (tool.empty())
            continue;
          draw_primary_skin_row(i, k_extra_labels[i], tool.c_str());
        }
        ImGui::PopItemWidth();
        ImGui::EndChild();
        end_group();
      } else {
        end_group();
      }
    } else {
      g_SkinChanger.RestoreBulletBeams();
      end_group();
    }

    begin_group("ut_l1", width);
    group_title("ANIMATION CHANGER");
    egui::checkbox("Animation Changer", &Globals::Settings::AnimationChanger_Enabled);
    if (Globals::Settings::AnimationChanger_Enabled) {
      static int prev_preset_util = -1;
      if (prev_preset_util < 0)
        prev_preset_util = Globals::Settings::Animation_Preset;
      egui::combo("Preset", &Globals::Settings::Animation_Preset, k_z_anim);
      if (Globals::Settings::Animation_Preset != prev_preset_util) {
        prev_preset_util = Globals::Settings::Animation_Preset;
        Globals::Settings::Animation_Run = prev_preset_util;
        Globals::Settings::Animation_Walk = prev_preset_util;
        Globals::Settings::Animation_Jump = prev_preset_util;
        Globals::Settings::Animation_Fall = prev_preset_util;
        Globals::Settings::Animation_Idle1 = prev_preset_util;
        Globals::Settings::Animation_Climb = prev_preset_util;
        Globals::Settings::Animation_Swim = prev_preset_util;
      }
      egui::combo("Run", &Globals::Settings::Animation_Run, k_z_anim);
      egui::combo("Walk", &Globals::Settings::Animation_Walk, k_z_anim);
      egui::combo("Jump", &Globals::Settings::Animation_Jump, k_z_anim);
      egui::combo("Fall", &Globals::Settings::Animation_Fall, k_z_anim);
      egui::combo("Idle", &Globals::Settings::Animation_Idle1, k_z_anim);
      egui::combo("Climb", &Globals::Settings::Animation_Climb, k_z_anim);
      egui::combo("Swim", &Globals::Settings::Animation_Swim, k_z_anim);
    }
    end_group();
  }

  Globals::Settings::InvSort_Enabled = false;

  if (side == 1) {
    begin_group("ut_r0", width);
    group_title("WAYPOINT");
    egui::checkbox("Waypoint", &Globals::Settings::TpBack_Enabled);
    mod_keybind("kb_wp", &Globals::Settings::TpBack_Key, &Globals::Settings::TpBack_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Settings::TpBack_Enabled) {
      egui::checkbox("Teleport Back", &Globals::Settings::TpBack_Teleport);
      egui::checkbox("Auto Clear", &Globals::Settings::TpBack_Auto_Clear);
      egui::checkbox("Show Marker", &Globals::Settings::TpBack_Show_Marker);
      egui::slider_float("Y Offset", &Globals::Settings::TpBack_Y_Offset, -20.f, 20.f, "%.1f");
    }
    end_group();

    begin_group("ut_r1", width);
    group_title("MACRO");
    egui::checkbox("Macro", &Globals::Settings::Macro_Enabled);
    mod_keybind("kb_macro", &Globals::Settings::Macro_Key, &Globals::Settings::Macro_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Settings::Macro_Enabled) {
      egui::combo("Perspective", &Globals::Settings::Macro_Perspective, k_z_perspective);
      egui::slider_float("Delay", &Globals::Settings::Macro_Delay, 0.f, 1000.f, "%.0f ms");
    }
    end_group();
  }
}

static void panel_rage(int side, float width)
{
  clamp_i(&Globals::Settings::Orbit_Mode, 0, 1);
  clamp_i(&Globals::Settings::Orbit_Type, 0, 2);
  clamp_i(&Globals::Settings::VoidHide_Mode, 0, 1);
  clamp_i(&Globals::Settings::VoidSpam_Mode, 0, 1);
  clamp_i(&Globals::Settings::BushHide_Mode, 0, 1);
  clamp_i(&Globals::Settings::TeleportTo_Mode, 0, 1);
  clamp_i(&Globals::Settings::FreezePlayer_Mode, 0, 1);
  Globals::Settings::EnforceSafeModeRage();
  const bool safe = Globals::Settings::Safe_Mode;

  if (side == 0) {
    begin_group("rg_l0", width);
    group_title("ORBIT");
    if (safe) draw_safe_disabled_banner();
    ImGui::BeginDisabled(safe);
    egui::checkbox("Orbit", &Globals::Settings::Orbit_Enabled);
    mod_keybind("kb_orbit", &Globals::Settings::Orbit_Key, &Globals::Settings::Orbit_Mode, KbOrder::HoldToggle);
    if (Globals::Settings::Orbit_Enabled) {
      egui::combo("Orbit Type", &Globals::Settings::Orbit_Type, k_z_orbit_type);
      egui::slider_float("Radius", &Globals::Settings::Orbit_Radius, 1.f, 50.f, "%.1f");
      egui::slider_float("Speed", &Globals::Settings::Orbit_Speed, 0.5f, 20.f, "%.1f");
      egui::slider_float("Height", &Globals::Settings::Orbit_Height, -10.f, 20.f, "%.1f");
      egui::slider_float("Max Distance", &Globals::Settings::Orbit_MaxDistance, 0.f, 10000.f, "%.0f");
      egui::checkbox("Spectate", &Globals::Settings::Orbit_Spectate);
      egui::checkbox("Return To Origin", &Globals::Settings::Orbit_Return_To_Origin);
    }
    ImGui::EndDisabled();
    end_group();

    begin_group("rg_l1", width);
    group_title("VOID");
    if (safe) draw_safe_disabled_banner();
    ImGui::BeginDisabled(safe);
    egui::checkbox("Void Hide", &Globals::Settings::VoidHide_Enabled);
    mod_keybind("kb_vh", &Globals::Settings::VoidHide_Key, &Globals::Settings::VoidHide_Mode, KbOrder::HoldToggle);
    egui::checkbox("Void Spam", &Globals::Settings::VoidSpam_Enabled);
    mod_keybind("kb_vs", &Globals::Settings::VoidSpam_Key, &Globals::Settings::VoidSpam_Mode, KbOrder::HoldToggle);
    if (Globals::Settings::VoidSpam_Enabled) {
      egui::slider_float("Cycle Interval (ms)", &Globals::Settings::VoidSpam_Interval, 100.f, 5000.f, "%.0f");
      egui::slider_float("Click Interval (ms)", &Globals::Settings::VoidSpam_Click_Interval, 10.f, 250.f, "%.0f");
      egui::slider_float("Attack Duration (ms)", &Globals::Settings::VoidSpam_Attack_Duration, 50.f, 1000.f, "%.0f");
      egui::slider_float("Target Height", &Globals::Settings::VoidSpam_Target_Height, -20.f, 20.f, "%.1f");
    }
    egui::checkbox("Bush Hide", &Globals::Settings::BushHide_Enabled);
    mod_keybind("kb_bh", &Globals::Settings::BushHide_Key, &Globals::Settings::BushHide_Mode, KbOrder::HoldToggle);
    if (Globals::Settings::BushHide_Enabled) {
      egui::slider_float("Saved X", &Globals::Settings::BushHide_Saved_X, -2000.f, 2000.f, "%.1f");
      egui::slider_float("Saved Y", &Globals::Settings::BushHide_Saved_Y, -200.f, 500.f, "%.1f");
      egui::slider_float("Saved Z", &Globals::Settings::BushHide_Saved_Z, -2000.f, 2000.f, "%.1f");
    }
    ImGui::EndDisabled();
    end_group();
  }

  if (side == 1) {
    begin_group("rg_r0", width);
    group_title("TELEPORT");
    if (safe) draw_safe_disabled_banner();
    ImGui::BeginDisabled(safe);
    egui::checkbox("Teleport To", &Globals::Settings::TeleportTo_Enabled);
    mod_keybind("kb_tp", &Globals::Settings::TeleportTo_Key, &Globals::Settings::TeleportTo_Mode, KbOrder::HoldToggle);
    if (Globals::Settings::TeleportTo_Enabled) {
      egui::slider_float("Y Offset", &Globals::Settings::TeleportTo_Y_Offset, -10.f, 20.f, "%.1f");
      egui::slider_float("Stick Smoothness", &Globals::Settings::TeleportTo_Speed, 1.f, 100.f, "%.0f");
    }
    egui::checkbox("Freeze Player", &Globals::Settings::FreezePlayer_Enabled);
    mod_keybind("kb_frz", &Globals::Settings::FreezePlayer_Key, &Globals::Settings::FreezePlayer_Mode, KbOrder::HoldToggle);
    ImGui::EndDisabled();
    end_group();
  }
}

#include "egui_module_panels_impl3.inl"