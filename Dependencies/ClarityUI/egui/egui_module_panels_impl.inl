
static void panel_players(int side, float width)
{
  clamp_i(&Globals::Visuals::Box_Type, 0, 1);
  clamp_i(&Globals::Visuals::Box_Fill_Type, 0, 2);
  clamp_i(&Globals::Visuals::Name_Type, 0, 2);
  clamp_i(&Globals::Visuals::Healthbar_Type, 0, 1);
  clamp_i(&Globals::Visuals::Snapline_Origin, 0, 1);
  clamp_i(&Globals::Visuals::Chams_Shader, 0, 1);
  clamp_i(&Globals::Visuals::Chams_Mode, 0, k_chams_count);
  clamp_i(&Globals::Visuals::Chams_OccludedMode, 0, k_chams_count);
  clamp_i(&Globals::Visuals::Crosshair_Style, 0, 5);
  clamp_i(&Globals::Visuals::Native_Chams_Shader, 0, 8);
  clamp_i(&Globals::Visuals::Native_Chams_Theme, 0, 4);
  clamp_i(&Globals::Visuals::Engine_Chams_Style, 0, 3);
  clamp_i(&Globals::Visuals::Engine_Chams_Mode, 0, 3);
  clamp_i(&Globals::Visuals::Engine_Chams_Weapons_Style, 0, 3);
  clamp_i(&Globals::Visuals::Engine_Chams_Weapons_Mode, 0, 2);
  if (Globals::Visuals::BoxFillSpeed < 1) Globals::Visuals::BoxFillSpeed = 1;
  if (Globals::Visuals::BoxFillSpeed > 8) Globals::Visuals::BoxFillSpeed = 8;
  Globals::Visuals::Enabled = false;
  Globals::Visuals::Highlight_Enabled = false;

  if (side == 0) {
    begin_group("pl_l0", width);
    group_title("ESP");
    mod_checkbox_color("Box", &Globals::Visuals::Box, Globals::Visuals::Colors::Box);
    if (Globals::Visuals::Box) {
      egui::combo("Box Type", &Globals::Visuals::Box_Type, k_z_box_type);
      mod_checkbox_color("Box Fill", &Globals::Visuals::Box_Fill, Globals::Visuals::Colors::BoxFill_Top);
      if (Globals::Visuals::Box_Fill) {
        egui::slider_float("Fill Transparency", &Globals::Visuals::Box_Fill_Transparency, 0.f, 1.f, "%.2f");
        egui::checkbox("Gradient Fill", &Globals::Visuals::Box_Fill_Gradient);
        if (Globals::Visuals::Box_Fill_Gradient) {
          mod_color_only("Fill Bottom", Globals::Visuals::Colors::BoxFill_Bottom);
          egui::checkbox("Rotate Fill", &Globals::Visuals::Box_Fill_Gradient_Rotate);
          egui::combo("Fill Type", &Globals::Visuals::Box_Fill_Type, k_z_fill_type);
          mod_slider_int("Fill Speed", &Globals::Visuals::BoxFillSpeed, 1, 8);
        }
      }
    } else {
      Globals::Visuals::Box_Fill = false;
    }
    mod_checkbox_color("Name", &Globals::Visuals::Name, Globals::Visuals::Colors::Name);
    if (Globals::Visuals::Name)
      egui::combo("Name Type", &Globals::Visuals::Name_Type, k_z_name_type);
    mod_checkbox_color("Health", &Globals::Visuals::Health, Globals::Visuals::Colors::Health);
    mod_checkbox_color("Healthbar", &Globals::Visuals::Healthbar, Globals::Visuals::Colors::Healthbar);
    if (Globals::Visuals::Healthbar)
      egui::combo("Bar Type", &Globals::Visuals::Healthbar_Type, k_z_bar_type);
    mod_checkbox_color("Distance", &Globals::Visuals::Distance, Globals::Visuals::Colors::Distance);
    mod_checkbox_color("Tool", &Globals::Visuals::Tool, Globals::Visuals::Colors::Tool);
    mod_checkbox_color("Rig Type", &Globals::Visuals::Rig_Type, Globals::Visuals::Colors::Rig_Type);
    mod_checkbox_color("Skeleton", &Globals::Visuals::Skeleton, Globals::Visuals::Colors::Skeleton);
    mod_checkbox_color("Head Dot", &Globals::Visuals::HeadDot, Globals::Visuals::HeadDot_Color);
    mod_checkbox_color("Snapline", &Globals::Visuals::Snapline, Globals::Visuals::Colors::Snapline);
    if (Globals::Visuals::Snapline) {
      egui::combo("Snapline Origin", &Globals::Visuals::Snapline_Origin, k_z_tracer_origin);
      egui::checkbox("Curvy Snapline", &Globals::Visuals::Snapline_Curvy);
    }
    mod_checkbox_color("Offscreen Arrows", &Globals::Visuals::OffscreenArrows, Globals::Visuals::Colors::OffscreenArrows);
    if (Globals::Visuals::OffscreenArrows) {
      egui::slider_float("Arrow Radius", &Globals::Visuals::OffscreenArrows_Radius, 40.f, 400.f, "%.0f");
      egui::slider_float("Arrow Size", &Globals::Visuals::OffscreenArrows_Size, 4.f, 40.f, "%.1f");
      egui::checkbox("Distance Text", &Globals::Visuals::OffscreenArrows_Distance);
    }
    mod_checkbox_color("Crosshair", &Globals::Visuals::Crosshair, Globals::Visuals::Colors::Crosshair);
    if (Globals::Visuals::Crosshair) {
      egui::combo("Crosshair Style", &Globals::Visuals::Crosshair_Style, k_z_crosshair);
      egui::slider_float("Crosshair Size", &Globals::Visuals::Crosshair_Size, 2.f, 40.f, "%.1f");
      egui::slider_float("Crosshair Gap", &Globals::Visuals::Crosshair_Gap, 0.f, 30.f, "%.1f");
      egui::slider_float("Crosshair Thickness", &Globals::Visuals::Crosshair_Thickness, 0.5f, 6.f, "%.1f");
      egui::checkbox("Crosshair Outline", &Globals::Visuals::Crosshair_Outline);
      if (Globals::Visuals::Crosshair_Outline)
        mod_color_only("Outline Color", Globals::Visuals::Colors::Crosshair_Outline);
    }
    mod_checkbox_color("View Angles", &Globals::Visuals::ViewAngles, Globals::Visuals::Colors::ViewAngles);
    if (Globals::Visuals::ViewAngles) {
      egui::slider_float("Angle Length", &Globals::Visuals::ViewAngles_Length, 2.f, 40.f, "%.1f");
      egui::slider_float("Angle Thickness", &Globals::Visuals::ViewAngles_Thickness, 0.5f, 6.f, "%.1f");
    }
    end_group();
  }

  if (side == 1) {
    begin_group("pl_r0", width);
    group_title("CHAMS");
    mod_checkbox_color("Chams", &Globals::Visuals::Chams, Globals::Visuals::Colors::Chams);
    if (Globals::Visuals::Chams) {
      egui::combo("Chams Shader", &Globals::Visuals::Chams_Shader, k_z_chams_shader);
      egui::combo("Chams Style", &Globals::Visuals::Chams_Mode, k_z_chams_mode);
      egui::checkbox("Chams Fill", &Globals::Visuals::Chams_Fill);
      if (Globals::Visuals::Chams_Fill)
        egui::slider_float("Fill Transparency", &Globals::Visuals::Chams_Fill_Transparency, 0.f, 1.f, "%.2f");
      mod_color_only("Fresnel", Globals::Visuals::Colors::ChamsFresnel);
      egui::slider_float("Fresnel Power", &Globals::Visuals::Chams_FresnelPower, 0.1f, 10.f, "%.2f");
      mod_checkbox_color("Occlusion", &Globals::Visuals::Chams_Occlusion, Globals::Visuals::Colors::ChamsOccluded);
      if (Globals::Visuals::Chams_Occlusion) {
        egui::combo("Occluded Style", &Globals::Visuals::Chams_OccludedMode, k_z_chams_mode);
        mod_color_only("Occluded Fresnel", Globals::Visuals::Colors::ChamsOccludedFresnel);
      }
      mod_checkbox_color("Chams Outline", &Globals::Visuals::Chams_Outline, Globals::Visuals::Colors::ChamsOutline);
      if (Globals::Visuals::Chams_Outline)
        egui::slider_float("Outline Fade", &Globals::Visuals::Chams_OutlineFade, 0.5f, 5.f, "%.2f");
      egui::checkbox("Chams Glow", &Globals::Visuals::Chams_Glow);
      if (Globals::Visuals::Chams_Glow)
        egui::slider_float("Glow Strength", &Globals::Visuals::Chams_Glow_Strength, 0.1f, 4.f, "%.2f");
      egui::slider_float("Head Scale", &Globals::Visuals::Chams_HeadScale, 0.1f, 3.f, "%.2f");
      egui::slider_float("Client Head Scale", &Globals::Visuals::Chams_ClientHeadScale, 0.1f, 3.f, "%.2f");
    }
    mod_checkbox_color("Native Chams", &Globals::Visuals::Native_Chams, Globals::Visuals::Colors::Native_Chams);
    if (Globals::Visuals::Native_Chams) {
      egui::combo("Native Shader", &Globals::Visuals::Native_Chams_Shader, k_z_native_shader);
      egui::checkbox("Through Walls", &Globals::Visuals::Native_Chams_Walls);
      mod_checkbox_color("Native Glow", &Globals::Visuals::Native_Chams_Glow, Globals::Visuals::Colors::Native_Glow);
      if (Globals::Visuals::Native_Chams_Glow)
        egui::slider_float("Glow Strength", &Globals::Visuals::Native_Chams_Glow_Strength, 0.1f, 4.f, "%.2f");
      egui::combo("Player Theme", &Globals::Visuals::Native_Chams_Theme, k_z_theme);
      egui::slider_float("Color Strength", &Globals::Visuals::Native_Chams_Color_Strength, 0.f, 1.f, "%.2f");
      egui::slider_float("Shine", &Globals::Visuals::Native_Chams_Shine, 0.f, 1.f, "%.2f");
      egui::slider_float("Fresnel", &Globals::Visuals::Native_Chams_Fresnel, 0.2f, 4.f, "%.2f");
    }
    mod_checkbox_color("Engine Chams", &Globals::Visuals::Engine_Chams, Globals::Visuals::Colors::Engine_Chams);
    if (Globals::Visuals::Engine_Chams) {
      egui::combo("Engine Style", &Globals::Visuals::Engine_Chams_Style, k_z_engine_style);
      egui::combo("Engine Mode", &Globals::Visuals::Engine_Chams_Mode, k_z_engine_mode);
      if (Globals::Visuals::Engine_Chams_Mode == 3)
        mod_slider_int("Queue Id", &Globals::Visuals::Engine_Chams_Queue_Id, 0, 16);
      mod_checkbox_color("Weapon Chams", &Globals::Visuals::Engine_Chams_Weapons, Globals::Visuals::Colors::Engine_Chams_Weapons);
      if (Globals::Visuals::Engine_Chams_Weapons) {
        egui::combo("Weapon Style", &Globals::Visuals::Engine_Chams_Weapons_Style, k_z_engine_style);
        egui::combo("Weapon Mode", &Globals::Visuals::Engine_Chams_Weapons_Mode, k_z_weapon_mode);
      }
    } else {
      Globals::Visuals::Engine_Chams_Weapons = false;
    }
    end_group();

    begin_group("pl_r1", width);
    group_title("ESP CHECKS");
    egui::checkbox("Client ESP", &Globals::Visuals::Client_Esp);
    egui::checkbox("Team Check", &Globals::Settings::Team_Check);
    egui::checkbox("Knocked Check", &Globals::Settings::KO_Check);
    egui::checkbox("NPC Check", &Globals::Settings::NPC_Check);
    egui::checkbox("Distance Limiter", &Globals::Settings::Distance_Limiter);
    if (Globals::Settings::Distance_Limiter)
      egui::slider_float("Limit Distance", &Globals::Settings::Limit_Distance, 50.f, 5000.f, "%.0f");
    egui::checkbox("ESP Preview", &Globals::Visuals::Esp_Preview_Enabled);
    Globals::Visuals::Esp_Preview_Spinning = true;
    Globals::Visuals::Esp_Preview_Freeze = false;
    if (Globals::Visuals::Esp_Preview_Spin_Speed < 0.4f || Globals::Visuals::Esp_Preview_Spin_Speed > 2.f)
      Globals::Visuals::Esp_Preview_Spin_Speed = 0.85f;
    end_group();
  }
}

static std::string skybox_presets_zstr()
{
  const int n = Skybox::PresetCount();
  if (n <= 0)
    return std::string("\0", 1);
  std::string out;
  const char* const* names = Skybox::PresetNames();
  for (int i = 0; i < n; ++i) {
    out += names[i];
    out += '\0';
  }
  out += '\0';
  return out;
}

static void panel_world(int side, float width)
{
  clamp_i(&Globals::Visuals::Weather_Mode, 0, 1);
  clamp_i(&Globals::Visuals::Sky_Shader_Mode, 0, 6);
  clamp_i(&Globals::Settings::NightMode_Key_Mode, 0, 2);
  clamp_i(&Globals::Settings::FOV_Key_Mode, 0, 2);
  clamp_i(&Globals::Settings::Zoom_Key_Mode, 0, 2);
  clamp_i(&Globals::Visuals::Trail_Mode, 0, 2);
  clamp_i(&Globals::Visuals::Trail_Follow_Part, 0, 20);
  clamp_i(&Globals::Settings::Hitsound_Type, 0, 10);
  clamp_i(&Globals::Settings::Hitsound_Method, 0, 2);
  clamp_i(&Globals::Settings::Hit_Tracers_Method, 0, 2);
  clamp_i(&Globals::Settings::Notify_Position, 0, 3);
  clamp_i(&Globals::Visuals::World_Chams_Style, 0, 7);
  clamp_i(&Globals::Visuals::World_Chams_Palette, 0, 6);
  clamp_i(&Globals::Visuals::Map_Chams_Theme, 0, 4);
  const int sky_n = Skybox::PresetCount();
  if (sky_n > 0)
    clamp_i(&Globals::Settings::Skybox_Preset, 0, sky_n - 1);

  if (side == 0) {
    begin_group("wr_l0", width);
    group_title("LIGHTING");
    mod_checkbox_color("Ambient", &Globals::Settings::Ambient_Enabled, Globals::Settings::Ambient_Color);
    if (Globals::Settings::Ambient_Enabled)
      egui::slider_float("Brightness", &Globals::Settings::Ambient_Brightness, 0.f, 10.f, "%.2f");
    mod_color_only("Outdoor Ambient", Globals::Settings::Outdoor_Ambient_Color);
    egui::checkbox("Night Mode", &Globals::Settings::NightMode_Enabled);
    mod_keybind("kb_night", &Globals::Settings::NightMode_Key, &Globals::Settings::NightMode_Key_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Settings::NightMode_Enabled)
      egui::slider_float("Night Level", &Globals::Settings::NightMode_Level, 0.f, 1.f, "%.2f");
    egui::checkbox("Disable Shadows", &Globals::Settings::Disable_Shadows);
    egui::checkbox("Clock Time", &Globals::Settings::ClockTime_Enabled);
    if (Globals::Settings::ClockTime_Enabled)
      egui::slider_float("Time", &Globals::Settings::ClockTime_Value, 0.f, 24.f, "%.1f");
    egui::checkbox("Exposure", &Globals::Settings::Exposure_Enabled);
    if (Globals::Settings::Exposure_Enabled)
      egui::slider_float("Exposure", &Globals::Settings::Exposure_Value, -5.f, 10.f, "%.2f");
    egui::checkbox("Skybox", &Globals::Settings::Skybox_Enabled);
    if (Globals::Settings::Skybox_Enabled && sky_n > 0) {
      static std::string sky_z = skybox_presets_zstr();
      sky_z = skybox_presets_zstr();
      egui::combo("Skybox Preset", &Globals::Settings::Skybox_Preset, sky_z.c_str());
    }
    mod_checkbox_color("Sky Shader", &Globals::Visuals::Sky_Shader_Enabled, Globals::Visuals::Sky_Shader_Tint_Color);
    if (Globals::Visuals::Sky_Shader_Enabled) {
      egui::combo("Sky Mode", &Globals::Visuals::Sky_Shader_Mode, k_z_sky_mode);
      egui::checkbox("Sky Tint", &Globals::Visuals::Sky_Shader_Tint);
      egui::checkbox("Pause Sky", &Globals::Visuals::Sky_Shader_Paused);
    }
    end_group();

    begin_group("wr_l1", width);
    group_title("CAMERA");
    egui::checkbox("FOV Changer", &Globals::Settings::FOV_Enabled);
    mod_keybind("kb_fov", &Globals::Settings::FOV_Key, &Globals::Settings::FOV_Key_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Settings::FOV_Enabled)
      egui::slider_float("FOV", &Globals::Settings::FOV_Value, 20.f, 120.f, "%.0f");
    egui::checkbox("Zoom", &Globals::Settings::Zoom_Enabled);
    mod_keybind("kb_zoom", &Globals::Settings::Zoom_Key, &Globals::Settings::Zoom_Key_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Settings::Zoom_Enabled)
      egui::slider_float("Zoom FOV", &Globals::Settings::Zoom_Value, 5.f, 70.f, "%.0f");
    end_group();

    begin_group("wr_l2", width);
    group_title("WORLD CHAMS");
    mod_checkbox_color("World Chams", &Globals::Visuals::World_Chams, Globals::Visuals::Colors::World_Chams);
    if (Globals::Visuals::World_Chams) {
      egui::combo("Style", &Globals::Visuals::World_Chams_Style, k_z_world_style);
      egui::combo("Palette", &Globals::Visuals::World_Chams_Palette, k_z_world_palette);
    }
    mod_checkbox_color("Map Chams", &Globals::Visuals::Map_Chams, Globals::Visuals::Colors::Map_Chams);
    if (Globals::Visuals::Map_Chams) {
      egui::combo("Theme", &Globals::Visuals::Map_Chams_Theme, k_z_theme);
      egui::slider_float("Color Strength", &Globals::Visuals::Map_Chams_Color_Strength, 0.f, 1.f, "%.2f");
      egui::slider_float("Shine", &Globals::Visuals::Map_Chams_Shine, 0.f, 1.f, "%.2f");
      egui::slider_float("Reflection", &Globals::Visuals::Map_Reflection_Strength, 0.f, 1.f, "%.2f");
      egui::checkbox("Reflect Sky", &Globals::Visuals::Map_Reflect_Sky);
      egui::checkbox("Reflect Objects", &Globals::Visuals::Map_Reflect_Objects);
    }
    end_group();
  }

  if (side == 1) {
    begin_group("wr_r0", width);
    group_title("ATMOSPHERE");
    mod_checkbox_color("Fog", &Globals::Visuals::Fog, Globals::Visuals::Colors::Fog);
    if (Globals::Visuals::Fog) {
      egui::slider_float("Fog Start", &Globals::Visuals::Fog_Start, 0.f, 5000.f, "%.0f");
      egui::slider_float("Fog End", &Globals::Visuals::Fog_End, 0.f, 10000.f, "%.0f");
      egui::checkbox("Rainbow Fog", &Globals::Visuals::Fog_Rainbow);
      if (Globals::Visuals::Fog_Rainbow)
        egui::slider_float("Rainbow Speed", &Globals::Visuals::Fog_Rainbow_Speed, 0.1f, 5.f, "%.1f");
      mod_checkbox_color("Fog Glow", &Globals::Visuals::Fog_Glow, Globals::Visuals::Colors::Fog_Glow);
      if (Globals::Visuals::Fog_Glow)
        egui::slider_float("Glow Intensity", &Globals::Visuals::Fog_Glow_Intensity, 0.1f, 5.f, "%.1f");
    }
    mod_checkbox_color("Weather", &Globals::Visuals::Weather, Globals::Visuals::Colors::Weather_Rain);
    if (Globals::Visuals::Weather) {
      egui::combo("Weather Mode", &Globals::Visuals::Weather_Mode, k_z_weather);
      if (Globals::Visuals::Weather_Mode == 0) {
        mod_slider_int("Flakes", &Globals::Visuals::Weather_Snow_Count, 50, 2000);
        egui::slider_float("Fall Speed", &Globals::Visuals::Weather_Snow_Speed, 2.f, 40.f, "%.1f");
      } else {
        mod_slider_int("Drops", &Globals::Visuals::Weather_Rain_Count, 50, 3000);
        egui::slider_float("Fall Speed", &Globals::Visuals::Weather_Rain_Speed, 10.f, 120.f, "%.1f");
        egui::slider_float("Thickness", &Globals::Visuals::Weather_Rain_Thickness, 0.4f, 6.f, "%.1f");
      }
    }
    end_group();

    begin_group("wr_r1", width);
    group_title("RADAR");
    mod_checkbox_color("Radar", &Globals::Visuals::Radar, Globals::Visuals::Colors::Radar);
    if (Globals::Visuals::Radar) {
      egui::slider_float("Size", &Globals::Visuals::Radar_Size, 120.f, 360.f, "%.0f");
      egui::slider_float("Range", &Globals::Visuals::Radar_Range, 50.f, 1000.f, "%.0f");
      egui::checkbox("Names", &Globals::Visuals::Radar_Show_Names);
      egui::checkbox("Distance", &Globals::Visuals::Radar_Show_Distance);
      mod_color_only("Team", Globals::Visuals::Colors::Radar_Team);
      mod_color_only("You", Globals::Visuals::Colors::Radar_Local);
      Globals::Visuals::Radar_Show_Rings = true;
      Globals::Visuals::Radar_Outline = true;
      Globals::Visuals::Radar_Show_Map = false;
      Globals::Visuals::Radar_Player_Style = 0;
      if (Globals::Visuals::Radar_Marker_Size < 3.f || Globals::Visuals::Radar_Marker_Size > 7.f)
        Globals::Visuals::Radar_Marker_Size = 4.5f;
    }
    end_group();

    begin_group("wr_r2", width);
    group_title("EFFECTS");
    mod_checkbox_color("Trail", &Globals::Visuals::Trail, Globals::Visuals::Colors::Trail);
    mod_keybind("kb_trail", &Globals::Visuals::Trail_Key, &Globals::Visuals::Trail_Mode, KbOrder::ToggleHoldAlways);
    if (Globals::Visuals::Trail) {
      egui::combo("Follow Point", &Globals::Visuals::Trail_Follow_Part, k_z_trail_part);
      egui::slider_float("Trail Time", &Globals::Visuals::Trail_Duration, 0.1f, 8.f, "%.1f s");
      egui::slider_float("Thickness", &Globals::Visuals::Trail_Thickness, 0.5f, 8.f, "%.1f");
      egui::slider_float("Spacing", &Globals::Visuals::Trail_Min_Distance, 0.1f, 2.f, "%.2f");
      egui::checkbox("Trail Fade", &Globals::Visuals::Trail_Fade);
      egui::checkbox("Trail Glow", &Globals::Visuals::Trail_Glow);
      egui::checkbox("Trail Rainbow", &Globals::Visuals::Trail_Rainbow);
    }
    egui::checkbox("Hit Sound", &Globals::Settings::Hitsound);
    if (Globals::Settings::Hitsound) {
      egui::combo("Sound", &Globals::Settings::Hitsound_Type, k_z_hitsound);
      egui::combo("Sound Trigger", &Globals::Settings::Hitsound_Method, k_z_hit_method);
    }
    mod_checkbox_color("Hit Tracers", &Globals::Settings::Hit_Tracers, Globals::Settings::Hit_Tracers_Color);
    if (Globals::Settings::Hit_Tracers) {
      egui::combo("Tracer Trigger", &Globals::Settings::Hit_Tracers_Method, k_z_hit_method);
      egui::slider_float("Tracer Duration", &Globals::Settings::Hit_Tracers_Duration, 0.2f, 5.f, "%.1f s");
      egui::checkbox("Curvy Tracers", &Globals::Settings::Hit_Tracers_Curvy);
    }
    mod_checkbox_color("China Hat", &Globals::Visuals::ChinaHat, Globals::Visuals::Colors::ChinaHat);
    if (Globals::Visuals::ChinaHat)
      egui::checkbox("Rainbow Hat", &Globals::Visuals::ChinaHat_Rainbow);
    mod_checkbox_color("Sonar", &Globals::Visuals::Sonar, Globals::Visuals::Colors::Sonar);
    if (Globals::Visuals::Sonar) {
      egui::slider_float("Sonar Range", &Globals::Visuals::Sonar_Range, 10.f, 400.f, "%.0f");
      egui::slider_float("Sonar Thickness", &Globals::Visuals::Sonar_Thickness, 0.5f, 6.f, "%.1f");
      mod_color_only("Sonar Dots", Globals::Visuals::Colors::Sonar_Dot);
    }
    egui::checkbox("Hit Notifications", &Globals::Settings::Notify_Enabled);
    if (Globals::Settings::Notify_Enabled) {
      egui::checkbox("Notify Hits", &Globals::Settings::Notify_Hit);
      egui::checkbox("Notify Kills", &Globals::Settings::Notify_Kill);
      egui::slider_float("Notify Duration", &Globals::Settings::Notify_Duration, 1.f, 12.f, "%.1f s");
      egui::combo("Notify Side", &Globals::Settings::Notify_Position, k_z_notify_pos);
    }
    end_group();
  }
}

#include "egui_module_panels_impl2.inl"