
static void panel_settings(int side, float width)
{
  auto& sh = shader_bg::state();

  if (side == 0) {
    begin_group("set_l0", width);
    group_title("MENU");
    mod_key_only("kb_menu", &Globals::Settings::Menu_Key);
    egui::checkbox("Streamproof", &Globals::Settings::Streamproof);
    egui::checkbox("VSync", &Globals::Settings::Vsync);
    egui::checkbox("Hide Console", &Globals::Settings::Hide_Console);
    egui::checkbox("Safe Mode", &Globals::Settings::Safe_Mode);
    end_group();

    begin_group("set_l1", width);
    group_title("PERFORMANCE");
    egui::checkbox("FPS Cap", &Globals::Settings::MaxFPS_Enabled);
    if (Globals::Settings::MaxFPS_Enabled)
      mod_slider_int("Max FPS", &Globals::Settings::MaxFPS_Value, 30, 1000);
    clamp_i(&Globals::Settings::Optimization, 0, 2);
    egui::combo("Optimization", &Globals::Settings::Optimization, k_z_opt);
    end_group();

    begin_group("set_l2", width);
    group_title("CONFIGS");
    {
      static char cfg_name[64] = {};
      static std::vector<std::string> cfg_list;
      static int cfg_sel = 0;
      static bool cfg_ready = false;
      static std::string cfg_status;

      if (!cfg_ready) {
        ConfigManager::Refresh(cfg_list);
        const std::string last = ConfigManager::GetLastConfigName();
        if (!last.empty()) {
          strncpy_s(cfg_name, last.c_str(), _TRUNCATE);
          for (int i = 0; i < (int)cfg_list.size(); ++i) {
            if (_stricmp(cfg_list[(size_t)i].c_str(), last.c_str()) == 0) {
              cfg_sel = i;
              break;
            }
          }
        }
        cfg_ready = true;
      }

      egui::input_text("Config Name", "name", cfg_name, sizeof(cfg_name));

      if (!cfg_list.empty()) {
        std::vector<const char*> items;
        items.reserve(cfg_list.size());
        for (const auto& n : cfg_list)
          items.push_back(n.c_str());
        if (cfg_sel < 0 || cfg_sel >= (int)cfg_list.size())
          cfg_sel = 0;
        const std::string z = join_zstr_vec(items);
        if (egui::combo("Saved", &cfg_sel, z.c_str()))
          strncpy_s(cfg_name, cfg_list[(size_t)cfg_sel].c_str(), _TRUNCATE);
      } else {
        egui::section_label("No configs on disk");
      }

      if (egui::button("Save")) {
        if (cfg_name[0] && ConfigManager::Save(cfg_name)) {
          ConfigManager::Refresh(cfg_list);
          cfg_status = std::string("Saved ") + cfg_name;
          for (int i = 0; i < (int)cfg_list.size(); ++i) {
            if (_stricmp(cfg_list[(size_t)i].c_str(), cfg_name) == 0) {
              cfg_sel = i;
              break;
            }
          }
        } else {
          cfg_status = "Save failed";
        }
      }
      if (egui::button("Load")) {
        const char* name = cfg_name[0] ? cfg_name
            : ((!cfg_list.empty() && cfg_sel >= 0 && cfg_sel < (int)cfg_list.size())
                ? cfg_list[(size_t)cfg_sel].c_str() : "");
        if (name && name[0] && ConfigManager::Load(name, true)) {
          strncpy_s(cfg_name, name, _TRUNCATE);
          cfg_status = std::string("Loaded ") + name;
        } else {
          cfg_status = "Load failed";
        }
      }
      if (egui::button("Delete")) {
        const char* name = cfg_name[0] ? cfg_name
            : ((!cfg_list.empty() && cfg_sel >= 0 && cfg_sel < (int)cfg_list.size())
                ? cfg_list[(size_t)cfg_sel].c_str() : "");
        if (name && name[0] && ConfigManager::Delete(name)) {
          ConfigManager::Refresh(cfg_list);
          cfg_name[0] = '\0';
          cfg_sel = 0;
          cfg_status = std::string("Deleted ") + name;
        } else {
          cfg_status = "Delete failed";
        }
      }
      if (egui::button("Refresh")) {
        ConfigManager::Refresh(cfg_list);
        cfg_status = "Refreshed";
      }
      if (!cfg_status.empty())
        egui::section_label(cfg_status.c_str());
    }
    end_group();
  }

  if (side == 1) {
    begin_group("set_r0", width);
    group_title("OVERLAY");
    egui::checkbox("Watermark", &Globals::Settings::Visualize_Watermark);
    egui::checkbox("Keybinds List", &Globals::Settings::Show_Keybinds_List);
    egui::checkbox("Spotify Player", &gui.spotify_widget);
    Globals::Settings::Spotify_Overlay = gui.spotify_widget;
    {
      static std::vector<std::string> theme_labels;
      static std::vector<const char*> theme_items;
      static int theme_idx = 0;

      const auto stems = spotify_theme::List();
      theme_labels.clear();
      theme_labels.push_back("None");
      theme_labels.push_back("Live (current track)");
      for (const std::string& stem : stems)
        theme_labels.push_back(stem);

      theme_items.clear();
      theme_items.reserve(theme_labels.size());
      for (const std::string& label : theme_labels)
        theme_items.push_back(label.c_str());

      const char* cur = Globals::Settings::Spotify_Menu_Theme;
      theme_idx = 0;
      if (spotify_theme::IsLive(cur))
        theme_idx = 1;
      else if (spotify_theme::IsNamed(cur)) {
        for (int i = 0; i < (int)stems.size(); ++i) {
          if (_stricmp(stems[(size_t)i].c_str(), cur) == 0) {
            theme_idx = i + 2;
            break;
          }
        }
      }

      const std::string z = join_zstr_vec(theme_items);
      if (egui::combo("Menu Themes", &theme_idx, z.c_str())) {
        if (theme_idx <= 0)
          Globals::Settings::Spotify_Menu_Theme[0] = '\0';
        else if (theme_idx == 1)
          strncpy_s(Globals::Settings::Spotify_Menu_Theme, "live", _TRUNCATE);
        else {
          const size_t si = (size_t)(theme_idx - 2);
          if (si < stems.size())
            strncpy_s(Globals::Settings::Spotify_Menu_Theme, stems[si].c_str(), _TRUNCATE);
        }
      }
    }
    end_group();

    begin_group("set_r1", width);
    group_title("EFFECT");
    egui::checkbox("Shader Background", &sh.enabled);
    if (sh.enabled) {
      egui::checkbox("Blur", &sh.blur_enabled);
      for (int i = 0; i < shader_bg::count(); ++i) {
        const bool sel = (sh.selected == i);
        char label[96];
        ImFormatString(label, IM_ARRAYSIZE(label), "%s%s", sel ? "> " : "", shader_bg::name(i));
        if (egui::button(label))
          sh.selected = i;
      }
    } else {
      egui::section_label("Turn on Shader Background to pick an effect");
    }
    end_group();

    begin_group("set_r2", width);
    group_title("TOOLS");
    egui::checkbox("Explorer", &Globals::Settings::Explorer);
    egui::checkbox("Lua Executor", &Globals::Settings::Lua_Executor);
    egui::checkbox("Player List", &Globals::Settings::Playerlist_Enabled);
    egui::checkbox("Server Browser", &Globals::Settings::Server_Browser);
    end_group();
  }
}

static void draw_bloxstrike_skins()
{
  static std::vector<std::string> weps, skins, wears;
  static char wep_search[64] = {};
  Bloxstrike::Get_Weapons(weps);
  egui::input_text_hint("Search weapon", wep_search, sizeof(wep_search));
  if (Globals::Settings::Bloxstrike_Weapon < 0 || Globals::Settings::Bloxstrike_Weapon >= (int)weps.size())
    Globals::Settings::Bloxstrike_Weapon = 0;

  std::vector<const char*> wep_items;
  wep_items.reserve(weps.size());
  for (const auto& w : weps)
    wep_items.push_back(w.c_str());
  if (!wep_items.empty()) {
    const std::string zw = join_zstr_vec(wep_items);
    egui::combo("Weapon", &Globals::Settings::Bloxstrike_Weapon, zw.c_str());
  } else {
    egui::section_label("No weapons loaded");
  }

  const std::string wep_name = weps.empty() ? std::string() : weps[(size_t)Globals::Settings::Bloxstrike_Weapon];
  Bloxstrike::Get_Skins(wep_name, skins);
  if (Globals::Settings::Bloxstrike_Skin < 0 || Globals::Settings::Bloxstrike_Skin >= (int)skins.size())
    Globals::Settings::Bloxstrike_Skin = 0;
  std::vector<const char*> skin_items;
  for (const auto& s : skins)
    skin_items.push_back(s.c_str());
  if (!skin_items.empty()) {
  const std::string zs = join_zstr_vec(skin_items);
    egui::combo("Skin", &Globals::Settings::Bloxstrike_Skin, zs.c_str());
  }

  const std::string skin_name = skins.empty() ? std::string() : skins[(size_t)Globals::Settings::Bloxstrike_Skin];
  Bloxstrike::Get_Wears(wep_name, skin_name, wears);
  if (Globals::Settings::Bloxstrike_Wear < 0 || Globals::Settings::Bloxstrike_Wear >= (int)wears.size())
    Globals::Settings::Bloxstrike_Wear = 0;
  std::vector<const char*> wear_items;
  for (const auto& w : wears)
    wear_items.push_back(w.c_str());
  if (!wear_items.empty()) {
    const std::string zw2 = join_zstr_vec(wear_items);
    egui::combo("Wear", &Globals::Settings::Bloxstrike_Wear, zw2.c_str());
  }
  if (egui::button("Apply Skins"))
    Bloxstrike::Request_Apply();
  if (egui::button("Reapply Skins"))
    Bloxstrike::Request_Reapply();
  if (egui::button("Rescan Skins"))
    Bloxstrike::Request_Rescan();
  (void)wep_search;
}

static void panel_games(int side, int subtab, float width)
{
  if (side != 0)
    return;

  begin_group("game", width);
  switch (subtab) {
  case 0:
    group_title("ARSENAL");
    egui::checkbox("Fast Fire", &Globals::Settings::Arsenal_FastFire);
    egui::checkbox("No Recoil", &Globals::Settings::Arsenal_NoRecoil);
    egui::checkbox("All Auto", &Globals::Settings::Arsenal_AllAuto);
    egui::checkbox("Infinite Ammo", &Globals::Settings::Arsenal_InfiniteAmmo);
    break;
  case 1:
    group_title("COUNTER BLOX");
    egui::checkbox("No Spread", &Globals::Settings::CB_NoSpread);
    if (Globals::Settings::CB_NoSpread)
      egui::slider_float("Spread Amount", &Globals::Settings::CB_SpreadAmount, 0.f, 1.f, "%.2f");
    egui::checkbox("Infinite Ammo", &Globals::Settings::CB_InfiniteAmmo);
    if (Globals::Settings::CB_InfiniteAmmo)
      mod_slider_int("Ammo", &Globals::Settings::CB_AmmoValue, 1, 9999);
    break;
  case 2:
    group_title("RIVALS");
    egui::checkbox("Skin Changer", &Globals::Settings::Rivals_Skin_Changer);
    egui::checkbox("Reapply After Respawn", &Globals::Settings::Rivals_Skin_Reapply);
    egui::checkbox("Strip Unmatched", &Globals::Settings::Rivals_Skin_Strip);
    egui::checkbox("Follow Held Weapon", &Globals::Settings::Rivals_Skin_Follow);
    egui::checkbox("Allow Mismatched Skins", &Globals::Settings::Rivals_Skin_Misfit);
    egui::checkbox("Wrap Changer", &Globals::Settings::Rivals_Wrap_Enabled);
    egui::checkbox("Apply Wrap To All", &Globals::Settings::Rivals_Wrap_ApplyAll);
    egui::input_text("Wrap Name", "Wrap name", Globals::Settings::Rivals_Wrap_AllName,
                     sizeof(Globals::Settings::Rivals_Wrap_AllName));
    egui::section_label("Full Rivals catalog: open the Rivals skin window in-game.");
    break;
  case 3:
    group_title("BLADE BALL");
    egui::checkbox("Auto Parry", &Globals::BladeBall::AutoParry);
    if (egui::button("Best Settings")) {
      BladeBall::ApplyBestSettings();
      Globals::BladeBall::AutoParry = true;
    }
    egui::checkbox("Clash Mode", &Globals::BladeBall::ClashMode);
    egui::checkbox("Press F", &Globals::BladeBall::PressF);
    egui::checkbox("Predict Timing", &Globals::BladeBall::PredictTiming);
    mod_checkbox_color("Ball ESP", &Globals::BladeBall::BallEsp, Globals::BladeBall::BallEspColor);
    mod_checkbox_color("Parry Range", &Globals::BladeBall::DrawParryRange, Globals::BladeBall::ParryRangeColor);
    egui::slider_float("Parry Distance", &Globals::BladeBall::ParryDistance, 1.f, 80.f, "%.1f");
    egui::slider_float("Min Ball Speed", &Globals::BladeBall::MinBallSpeed, 1.f, 80.f, "%.1f");
    egui::slider_float("Timing", &Globals::BladeBall::ParryTimingMs, 80.f, 420.f, "%.0f ms");
    egui::slider_float("Cooldown", &Globals::BladeBall::ParryCooldownMs, 1.f, 200.f, "%.0f ms");
    break;
  case 4:
    group_title("BLOXSTRIKE");
    egui::checkbox("Bloxstrike Skins", &Globals::Settings::Bloxstrike_Skin_Changer);
    if (Globals::Settings::Bloxstrike_Skin_Changer)
      draw_bloxstrike_skins();
    break;
  case 5:
    group_title("MM2");
    if (!MM2::IsMM2()) {
      Globals::Settings::MM2_MurderCheck = false;
      Globals::Settings::MM2_SheriffCheck = false;
      Globals::Settings::MM2_TeamESP = false;
      Globals::Settings::MM2_Kill = false;
      Globals::Settings::MM2_KillAll = false;
    }
    egui::checkbox("Murder Check", &Globals::Settings::MM2_MurderCheck);
    egui::checkbox("Sheriff Check", &Globals::Settings::MM2_SheriffCheck);
    egui::checkbox("Team ESP", &Globals::Settings::MM2_TeamESP);
    egui::checkbox("Kill", &Globals::Settings::MM2_Kill);
    egui::checkbox("Kill All", &Globals::Settings::MM2_KillAll);
    break;
  default:
    group_title("GAMES");
    egui::section_label("Select a game sub-tab.");
    break;
  }
  end_group();
}

void module_panel(int tab, int side, int subtab, float width)
{
  switch (tab) {
  case 0: panel_aimbot(side, width); break;
  case 1: panel_silent(side, width); break;
  case 2: panel_trigger(side, width); break;
  case 3: panel_players(side, width); break;
  case 4: panel_world(side, width); break;
  case 5: panel_misc(side, width); break;
  case 6: panel_utility(side, width); break;
  case 7: panel_rage(side, width); break;
  case 8: panel_settings(side, width); break;
  case 9: panel_games(side, subtab, width); break;
  default: break;
  }
}