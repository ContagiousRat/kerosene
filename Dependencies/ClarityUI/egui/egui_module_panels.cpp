// Module menu panels — ported from NeverloseFeatureTabs.inl (Globals only, egui widgets).
#include "egui_module_panels.h"
#include "egui.h"
#include "egui_settings.h"
#include "Globals.hxx"

#include "Core/Features/Cheats/Skybox/Skybox.h"
#include "Core/Features/Cheats/RapidFire/RapidFire.h"
#include "Core/Features/Cheats/SkinChanger/SkinChanger.h"
#include "Core/Features/Cheats/BladeBall/BladeBall.h"
#include "Core/Features/Cheats/Bloxstrike/Bloxstrike.h"
#include "Core/Features/Cheats/Arsenal/Arsenal.h"
#include "Core/Features/Cheats/CounterBlox/CounterBlox.h"
#include "Core/Features/Cheats/Rivals/Rivals.h"
#include "Core/Features/Cheats/MM2/MM2.h"

#include "shader_bg.hpp"
#include "spotify_theme.hpp"
#include "gui.hpp"
#include "Core/Config.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {

enum class KbOrder { HoldToggleAlways, ToggleHoldAlways, HoldToggle };

static void clamp_i(int* v, int lo, int hi)
{
    if (!v)
        return;
  if (*v < lo)
    *v = lo;
  if (*v > hi)
    *v = hi;
}

static int mod_to_egui(int m, KbOrder o)
{
    switch (o) {
    case KbOrder::HoldToggleAlways:
      return (m == 0) ? 1 : (m == 1 ? 2 : 0);
    case KbOrder::ToggleHoldAlways:
      return (m == 0) ? 2 : (m == 1 ? 1 : 0);
    case KbOrder::HoldToggle:
      return (m == 0) ? 1 : 2;
    }
  return m;
}

static int egui_to_mod(int e, KbOrder o)
{
    switch (o) {
    case KbOrder::HoldToggleAlways:
      if (e == 1) return 0;
      if (e == 2) return 1;
      return 2;
    case KbOrder::ToggleHoldAlways:
      if (e == 2) return 0;
      if (e == 1) return 1;
      return 2;
    case KbOrder::HoldToggle:
      return (e == 1) ? 0 : 1;
    }
  return e;
}

static void mod_keybind(const char* id, int* key, int* mode, KbOrder order)
{
  int eg = mod_to_egui(*mode, order);
  if (egui::key_pill_mode(id, key, &eg))
    *mode = egui_to_mod(eg, order);
}

static void mod_key_only(const char* id, int* key)
{
  egui::key_pill(id, key);
}

static void mod_checkbox_key(const char* label, bool* v, const char* kid, int* key, int* mode, KbOrder order)
{
  egui::checkbox(label, v);
  egui::same_line_right(egui::key_pill_width(*key > 0 ? *key : 0));
  mod_keybind(kid, key, mode, order);
}

static void mod_checkbox_color(const char* label, bool* v, float* col)
{
  egui::checkbox(label, v);
  egui::same_line_right(egui::layout.swatch);
  char id[64];
  ImFormatString(id, IM_ARRAYSIZE(id), "##col_%s", label);
  egui::color_button(id, col, true);
}

static void mod_color_only(const char* label, float* col)
{
  egui::section_label(label);
  egui::same_line_right(egui::layout.swatch);
  egui::color_button(label, col, true);
}

static bool mod_slider_int(const char* label, int* v, int lo, int hi, const char* fmt = "%.0f")
{
  float f = (float)*v;
  const bool ch = egui::slider_float(label, &f, (float)lo, (float)hi, fmt);
  if (ch)
    *v = (int)std::lround(f);
  clamp_i(v, lo, hi);
  return ch;
}

static std::string join_zstr(const char* const items[], int count)
{
  std::string out;
  for (int i = 0; i < count; ++i) {
    out += items[i];
    out += '\0';
  }
  out += '\0';
  return out;
}

static std::string join_zstr_vec(const std::vector<const char*>& items)
{
  std::string out;
  for (const char* s : items) {
    out += s ? s : "";
    out += '\0';
  }
  out += '\0';
  return out;
}

// Combo string tables (zero-separated where noted inline).
static const char k_z_aim_mode[] = "Mouse\0";
static const char k_z_lock_style[] = "Blatant\0Smooth\0";
static const char k_z_aim_parts[] =
    "Head\0Torso\0HumanoidRootPart\0Left Arm\0Right Arm\0Left Leg\0Right Leg\0All Parts\0";
static const char k_z_smooth_style[] =
    "Default\0Linear\0Ease In Quad\0Ease Out Quad\0Ease In/Out Quad\0"
    "Ease In Cubic\0Ease Out Cubic\0Ease In/Out Cubic\0Ease In Sine\0Ease Out Sine\0Ease In/Out Sine\0";
static const char k_z_silent_method[] = "Viewport\0Raycast\0";
static const char k_z_silent_mode[] = "FOV\0Target\0";
static const char k_z_silent_parts[] =
    "Closest Part\0Head\0Torso\0HumanoidRootPart\0Left Leg\0Right Leg\0Closest Point\0";
static const char k_z_wallbang[] = "Engine Hook\0Position Spoof\0";
static const char k_z_tracer_origin[] = "Camera\0Mouse\0";
static const char k_z_box_type[] = "Bounding\0Corners\0";
static const char k_z_fill_type[] = "Side\0Bottom\0Spin\0";
static const char k_z_name_type[] = "Username\0Display\0Both\0";
static const char k_z_bar_type[] = "Static\0Gradient\0";
static const char k_z_chams_shader[] = "ImGui\0GPU\0";
static const char k_z_chams_mode[] =
    "Flat\0Chrome\0Rainbow\0Pearl\0Glossy\0Holographic\0Fade\0Wireframe\0Glass\0Ropes\0"
    "Liquid Metal\0Neon Pulse\0Crystal\0Plasma\0Glitch\0Inferno\0Carbon Fiber\0Holo\0Magma\0Galaxy\0";
static const char k_z_native_shader[] = "Flat\0Lit\0Clay\0Glass\0Crystal\0Ice\0Prism\0Heat\0Core\0";
static const char k_z_theme[] = "Default\0Cold\0Warm\0Neon\0Noir\0";
static const char k_z_engine_style[] =
    "Wireframe Normal\0Wireframe Textured\0Character Wireframe\0Character Mesh\0";
static const char k_z_engine_mode[] = "Glow\0Invisible\0Always On Top\0Custom Queue\0";
static const char k_z_weapon_mode[] = "Glow\0Invisible\0Always On Top\0";
static const char k_z_crosshair[] = "Cross\0Dot\0Circle\0Cross + Dot\0T\0Box\0";
static const char k_z_fly_type[] = "Velocity\0Position\0CFrame\0";
static const char k_z_ws_type[] = "Velocity\0Humanoid\0";
static const char k_z_weather[] = "Snow\0Rain\0";
static const char k_z_sky_mode[] =
    "Nebula\0Aurora\0Starfield\0Galaxy\0Synthwave\0Sunset\0Plasma\0";
static const char k_z_hit_method[] = "On Damage\0On Click\0On Ammo\0";
static const char k_z_hitsound[] =
    "Among Us\0Skeet\0Beep\0Bonk\0Bubble\0COD\0CS:GO\0Fairy\0Fatality\0Osu\0Neverlose\0";
static const char k_z_notify_pos[] = "Top Right\0Top Left\0Bottom Right\0Bottom Left\0";
static const char k_z_world_style[] =
    "X-Ray\0Ghost\0Wireframe\0Colored Frame\0Colored\0Smoke (No Shadow)\0Smoke\0Invisible\0";
static const char k_z_world_palette[] = "Red\0Green\0Orange\0Blue\0Pink\0Cyan\0White\0";
static const char k_z_trail_part[] =
    "HumanoidRootPart\0Head\0UpperTorso\0LowerTorso\0Torso\0"
    "LeftHand\0RightHand\0LeftFoot\0RightFoot\0"
    "LeftUpperArm\0RightUpperArm\0LeftLowerArm\0RightLowerArm\0"
    "LeftUpperLeg\0RightUpperLeg\0LeftLowerLeg\0RightLowerLeg\0"
    "LeftArm\0RightArm\0LeftLeg\0RightLeg\0";
static const char k_z_blood[] = "Keep On Limb\0Torso\0Closest To Cursor\0";
static const char k_z_anim[] =
    "None\0Zombie\0Ninja\0Robot\0Levitation\0Cartoony\0"
    "Superhero\0Elder\0Toy\0Old School\0Bubbly\0";
static const char k_z_rf_game[] = "Auto\0Da Hood\0Rivals\0";
static const char k_z_orbit_type[] = "Circle (XZ)\0Y-Axis Circle\0Random\0";
static const char k_z_perspective[] = "First Person\0Third Person\0";
static const char k_z_opt[] = "Performance\0Balanced\0Smooth ESP\0";

constexpr int k_chams_count = 19;
constexpr int k_anim_count = 11;

static void draw_safe_disabled_banner()
{
  if (Globals::Settings::Safe_Mode)
    ImGui::TextDisabled("Disabled by Safe Mode");
}

} // namespace

namespace egui {

static const char* k_tab_names[] = {
    "Aimbot", "Silent", "Trigger", "Players", "World",
    "Miscellaneous", "Utility", "Rage", "Settings", "Games"
};

static const char* k_games_subtab_names[] = {
    "Arsenal", "Counter Blox", "Rivals", "Blade Ball", "Bloxstrike", "MM2"
};

int module_tab_count() { return IM_ARRAYSIZE(k_tab_names); }
const char* const* module_tab_names() { return k_tab_names; }

int module_subtab_count(int tab)
{
  return tab == 9 ? IM_ARRAYSIZE(k_games_subtab_names) : 0;
}

const char* const* module_subtab_names(int tab)
{
  return tab == 9 ? k_games_subtab_names : nullptr;
}

static void panel_aimbot(int side, float width)
{
  Globals::Settings::Aimbot_Aim_Mode = 0;
  clamp_i(&Globals::Settings::Aimbot_Mouse_Mode, 0, 1);
  clamp_i(&Globals::Settings::Aimbot_Part, 0, 7);
  clamp_i(&Globals::Settings::Aimbot_Air_Part, 0, 6);
  clamp_i(&Globals::Settings::Aimbot_Mode, 0, 2);
  clamp_i(&Globals::Settings::Aimbot_Smooth_Style, 0, 10);
  Globals::Settings::EnforceSafeModeRage();
  const bool safe = Globals::Settings::Safe_Mode;

  if (side == 0) {
    begin_group("aim_l0", width);
    group_title("AIMBOT");
    if (safe) draw_safe_disabled_banner();
    ImGui::BeginDisabled(safe);
    egui::checkbox("Aimbot", &Globals::Settings::Aimbot);
    mod_keybind("kb_aim", &Globals::Settings::Aimbot_Key, &Globals::Settings::Aimbot_Mode, KbOrder::HoldToggleAlways);
    egui::combo("Mode", &Globals::Settings::Aimbot_Aim_Mode, k_z_aim_mode);
    egui::combo("Mouse Mode", &Globals::Settings::Aimbot_Mouse_Mode, k_z_lock_style);
    egui::combo("Hitpart", &Globals::Settings::Aimbot_Part, k_z_aim_parts);
    egui::combo("Air Part", &Globals::Settings::Aimbot_Air_Part, k_z_aim_parts);
    egui::slider_float("Speed", &Globals::Settings::Aimbot_Speed, 1.f, 100.f, "%.0f");
    egui::checkbox("Smoothing", &Globals::Settings::Aimbot_Smooth);
    if (Globals::Settings::Aimbot_Smooth) {
      egui::combo("Smooth Style", &Globals::Settings::Aimbot_Smooth_Style, k_z_smooth_style);
      egui::slider_float("Smooth X", &Globals::Settings::Aimbot_Smooth_X, 0.f, 100.f, "%.1f");
      egui::slider_float("Smooth Y", &Globals::Settings::Aimbot_Smooth_Y, 0.f, 100.f, "%.1f");
    }
    egui::slider_float("Mouse Sens", &Globals::Settings::Aimbot_Mouse_Sensitivity, 0.2f, 2.f, "%.2f");
    egui::slider_float("FOV", &Globals::Settings::Aimbot_Fov, 10.f, 500.f, "%.0f px");
    egui::checkbox("Show FOV", &Globals::Settings::Aimbot_Fov_Vis);
    egui::checkbox("Sticky Aim", &Globals::Settings::Aimbot_Sticky);
    ImGui::EndDisabled();
    end_group();

    begin_group("aim_l1", width);
    group_title("PREDICTION");
    ImGui::BeginDisabled(safe);
    egui::checkbox("Prediction", &Globals::Settings::Aimbot_Prediction);
    if (Globals::Settings::Aimbot_Prediction) {
      egui::slider_float("Pred X", &Globals::Settings::Aimbot_Pred_X, 0.f, 3.f, "%.2f");
      egui::slider_float("Pred Y", &Globals::Settings::Aimbot_Pred_Y, 0.f, 3.f, "%.2f");
      egui::slider_float("Pred Z", &Globals::Settings::Aimbot_Pred_Z, 0.f, 3.f, "%.2f");
      egui::checkbox("Jump Prediction", &Globals::Settings::Aimbot_Jump_Prediction);
      if (Globals::Settings::Aimbot_Jump_Prediction)
        egui::slider_float("Jump Pred", &Globals::Settings::Aimbot_Jump_Prediction_Value, 0.f, 50.f, "%.1f");
      egui::checkbox("Fall Prediction", &Globals::Settings::Aimbot_Fall_Prediction);
      if (Globals::Settings::Aimbot_Fall_Prediction)
        egui::slider_float("Fall Pred", &Globals::Settings::Aimbot_Fall_Prediction_Value, 0.f, 50.f, "%.1f");
    }
    ImGui::EndDisabled();
    end_group();
  }

  if (side == 1) {
    begin_group("aim_r0", width);
    group_title("CHECKS");
    ImGui::BeginDisabled(safe);
    egui::checkbox("Wall Check", &Globals::Settings::Aimbot_Wall_Check);
    egui::checkbox("Dead Check", &Globals::Settings::Aimbot_Dead_Check);
    egui::checkbox("Team Check", &Globals::Settings::Aimbot_Team_Check);
    egui::checkbox("Forcefield Check", &Globals::Settings::Aimbot_Forcefield_Check);
    egui::checkbox("Knock Check", &Globals::Settings::Aimbot_Knock_Check);
    egui::checkbox("FOV Check", &Globals::Settings::Aimbot_Fov_Check);
    bool ignore_friends = (Globals::Settings::Aimbot_Priorities & 1) != 0;
    if (egui::checkbox("Friend Check", &ignore_friends)) {
      if (ignore_friends)
        Globals::Settings::Aimbot_Priorities |= 1;
      else
        Globals::Settings::Aimbot_Priorities &= ~1;
    }
    ImGui::EndDisabled();
    end_group();
  }
}

static void panel_silent(int side, float width)
{
  clamp_i(&Globals::Settings::Silent_Aim_Method, 0, 1);
  clamp_i(&Globals::Settings::Silent_Aim_Mode, 0, 1);
  clamp_i(&Globals::Settings::Silent_Aim_Part, 0, 6);
  clamp_i(&Globals::Settings::Silent_Aim_Key_Mode, 0, 2);
  clamp_i(&Globals::Settings::Silent_Aim_Wallbang_Method, 0, 1);
  clamp_i(&Globals::Settings::Silent_Aim_Tracer_Origin, 0, 1);
  Globals::Settings::Silent_Aim_Target_Hold = (Globals::Settings::Silent_Aim_Key_Mode == 1);
  Globals::Settings::EnforceSafeModeRage();
  const bool safe = Globals::Settings::Safe_Mode;

  if (side == 0) {
    begin_group("sil_l0", width);
    group_title("SILENT AIM");
    if (safe) draw_safe_disabled_banner();
    ImGui::BeginDisabled(safe);
    egui::checkbox("Silent Aim", &Globals::Settings::Silent_Aim);
    mod_keybind("kb_sil", &Globals::Settings::Silent_Aim_Key, &Globals::Settings::Silent_Aim_Key_Mode, KbOrder::ToggleHoldAlways);
    egui::combo("Targeting", &Globals::Settings::Silent_Aim_Mode, k_z_silent_mode);
    if (Globals::Settings::Silent_Aim_Mode == 1)
      mod_key_only("kb_sil_tgt", &Globals::Settings::Silent_Aim_Target_Key);
    Globals::Settings::Silent_Aim_Target_Hold = (Globals::Settings::Silent_Aim_Key_Mode == 1);
    egui::combo("Method", &Globals::Settings::Silent_Aim_Method, k_z_silent_method);
    egui::combo("Hitpart", &Globals::Settings::Silent_Aim_Part, k_z_silent_parts);
    if (Globals::Settings::Silent_Aim_Part == 6)
      mod_slider_int("Part Points", &Globals::Settings::Silent_Aim_Closest_Points, 1, 6);
    if (Globals::Settings::Silent_Aim_Method == 1) {
      egui::checkbox("Wallbang", &Globals::Settings::Silent_Aim_Wallbang);
      if (Globals::Settings::Silent_Aim_Wallbang)
        egui::combo("Wallbang Method", &Globals::Settings::Silent_Aim_Wallbang_Method, k_z_wallbang);
    }
    egui::checkbox("Show FOV", &Globals::Settings::Silent_Aim_Fov_Vis);
    egui::slider_float("FOV", &Globals::Settings::Silent_Aim_Fov, 20.f, 1000.f, "%.0f px");
    egui::slider_float("Hitchance", &Globals::Settings::Silent_Aim_Hitchance, 0.f, 100.f, "%.0f%%");
    egui::checkbox("Spread", &Globals::Settings::Silent_Aim_Spread);
    if (Globals::Settings::Silent_Aim_Spread) {
      egui::slider_float("Spread X", &Globals::Settings::Silent_Aim_Spread_X, 0.f, 64.f, "%.1f");
      egui::slider_float("Spread Y", &Globals::Settings::Silent_Aim_Spread_Y, 0.f, 64.f, "%.1f");
    }
    ImGui::EndDisabled();
    end_group();
  }

  if (side == 1) {
    begin_group("sil_r0", width);
    group_title("SILENT CHECKS");
    ImGui::BeginDisabled(safe);
    egui::checkbox("Prediction", &Globals::Settings::Silent_Aim_Prediction);
    if (Globals::Settings::Silent_Aim_Prediction) {
      egui::slider_float("Pred X", &Globals::Settings::Silent_Aim_Prediction_X, 0.f, 3.f, "%.2f");
      egui::slider_float("Pred Y", &Globals::Settings::Silent_Aim_Prediction_Y, 0.f, 3.f, "%.2f");
      egui::slider_float("Pred Z", &Globals::Settings::Silent_Aim_Prediction_Z, 0.f, 3.f, "%.2f");
    }
    egui::checkbox("Team Check", &Globals::Settings::Team_Check);
    egui::checkbox("Knocked Check", &Globals::Settings::KO_Check);
    egui::checkbox("Wall Check", &Globals::Settings::Wall_Check);
    egui::checkbox("NPC Check", &Globals::Settings::NPC_Check);
    egui::checkbox("Tracer", &Globals::Settings::Silent_Aim_Tracer);
    if (Globals::Settings::Silent_Aim_Tracer) {
      egui::combo("Tracer Origin", &Globals::Settings::Silent_Aim_Tracer_Origin, k_z_tracer_origin);
      egui::checkbox("Curvy Tracer", &Globals::Settings::Silent_Aim_Tracer_Curvy);
    }
    egui::checkbox("Highlight", &Globals::Settings::Silent_Aim_Highlight);
    egui::checkbox("Target HUD", &Globals::Settings::Silent_Aim_HUD);
    ImGui::EndDisabled();
    end_group();
  }
}

static void panel_trigger(int side, float width)
{
  clamp_i(&Globals::Settings::Triggerbot_Mode, 0, 2);
  clamp_i(&Globals::Settings::AutoShoot_Mode, 0, 2);
  clamp_i(&Globals::Settings::Hitbox_Blood_Mode, 0, 2);
  Globals::Settings::EnforceSafeModeRage();
  const bool safe = Globals::Settings::Safe_Mode;

  if (side == 0) {
    begin_group("trg_l0", width);
    group_title("TRIGGERBOT");
    if (safe) draw_safe_disabled_banner();
    ImGui::BeginDisabled(safe);
    egui::checkbox("Triggerbot", &Globals::Settings::Triggerbot);
    mod_keybind("kb_trg", &Globals::Settings::Triggerbot_Key, &Globals::Settings::Triggerbot_Mode, KbOrder::HoldToggleAlways);
    egui::slider_float("Delay", &Globals::Settings::Triggerbot_Delay, 0.f, 500.f, "%.0f ms");
    egui::slider_float("Cursor Range", &Globals::Settings::Triggerbot_Cursor_Threshold, 1.f, 100.f, "%.0f px");
    egui::checkbox("Range Limit", &Globals::Settings::Triggerbot_Range_Limit);
    if (Globals::Settings::Triggerbot_Range_Limit)
      egui::slider_float("Max Range", &Globals::Settings::Triggerbot_Max_Range, 10.f, 1000.f, "%.0f");
    ImGui::EndDisabled();
    end_group();

    begin_group("trg_l1", width);
    group_title("TRIGGER CHECKS");
    ImGui::BeginDisabled(safe);
    egui::checkbox("Team Check", &Globals::Settings::Triggerbot_Team_Check);
    egui::checkbox("Friend Check", &Globals::Settings::Triggerbot_Friend_Check);
    egui::checkbox("NPC Check", &Globals::Settings::Triggerbot_NPC_Check);
    egui::checkbox("Knocked Check", &Globals::Settings::Triggerbot_Knocked_Check);
    egui::checkbox("Wall Check", &Globals::Settings::Triggerbot_Wall_Check);
    egui::checkbox("Knife Check", &Globals::Settings::Triggerbot_Knife_Check);
    ImGui::EndDisabled();
    end_group();
  }

  if (side == 1) {
    begin_group("trg_r0", width);
    group_title("AUTO SHOOT");
    ImGui::BeginDisabled(safe);
    egui::checkbox("Auto Shoot", &Globals::Settings::AutoShoot_Enabled);
    mod_keybind("kb_as", &Globals::Settings::AutoShoot_Key, &Globals::Settings::AutoShoot_Mode, KbOrder::ToggleHoldAlways);
    egui::slider_float("Delay", &Globals::Settings::AutoShoot_Delay, 0.f, 500.f, "%.0f ms");
    ImGui::EndDisabled();
    end_group();

    begin_group("trg_r1", width);
    group_title("HITBOX");
    ImGui::BeginDisabled(safe);
    mod_checkbox_color("Hitbox Expander", &Globals::Settings::Hitbox_Expander, Globals::Settings::Hitbox_Color);
    if (Globals::Settings::Hitbox_Expander)
      egui::slider_float("Hitbox Size", &Globals::Settings::Hitbox_Size, 1.f, 100.f, "%.1f");
    egui::checkbox("Visualize Hitbox", &Globals::Settings::Hitbox_Visualize);
    egui::checkbox("Pass Through", &Globals::Settings::Hitbox_Pass_Through);
    egui::checkbox("Blood Spoof", &Globals::Settings::Hitbox_Blood);
    if (Globals::Settings::Hitbox_Blood)
      egui::combo("Blood Mode", &Globals::Settings::Hitbox_Blood_Mode, k_z_blood);
    egui::checkbox("HB Team Check", &Globals::Settings::Hitbox_Team_Check);
    egui::checkbox("HB NPC Check", &Globals::Settings::Hitbox_NPC_Check);
    ImGui::EndDisabled();
    end_group();
  }
}

#include "egui_module_panels_impl.inl"

} // namespace egui