// Included from NeverloseMenu::Draw. Binds Module settings with Neverlose rows.
// Expects helpers in the enclosing function: link_color, row_float, row_int,
// row_combo, row_text, row_button, row_keybind, clamp_i, pl_teleport, pl_spectate,
// and bool ambience_open plus the config popup's configs / selected_cfg.

            const auto draw_tab = [&](int tab) {
            static const char* tab_names[] = {
                "Aimbot", "Silent", "Trigger", "Visuals", "Players", "World",
                "Miscellaneous", "Utility", "Rage", "MM2", "Player List", "Config", "Settings",
                "Arsenal", "Counter Blox", "Rivals", "Blade Ball", "Bloxstrike"
            };
            gui.search_scope_begin(tab, tab >= 0 && tab < IM_ARRAYSIZE(tab_names) ? tab_names[tab] : "");

            static const char* k_hold_toggle_always[] = { "Hold", "Toggle", "Always" };
            static const char* k_toggle_hold_always[] = { "Toggle", "Hold", "Always" };
            static const char* k_hold_toggle[] = { "Hold", "Toggle" };
            static const char* k_always_toggle_hold[] = { "Always", "Toggle", "Hold" };
            static const char* k_aim_mode[] = { "Mouse" };
            static const char* k_lock_style[] = { "Blatant", "Smooth" };
            static const char* k_aim_parts[] = {
                "Head", "Torso", "HumanoidRootPart", "Left Arm", "Right Arm", "Left Leg", "Right Leg", "All Parts"
            };
            static const char* k_smooth_style[] = {
                "Default", "Linear", "Ease In Quad", "Ease Out Quad", "Ease In/Out Quad",
                "Ease In Cubic", "Ease Out Cubic", "Ease In/Out Cubic", "Ease In Sine", "Ease Out Sine", "Ease In/Out Sine"
            };
            static const char* k_silent_method[] = { "Viewport", "Raycast" };
            static const char* k_silent_mode[] = { "FOV", "Target" };
            static const char* k_silent_parts[] = {
                "Closest Part", "Head", "Torso", "HumanoidRootPart", "Left Leg", "Right Leg", "Closest Point"
            };
            static const char* k_wallbang[] = { "Engine Hook", "Position Spoof" };
            static const char* k_tracer_origin[] = { "Camera", "Mouse" };
            static const char* k_box_type[] = { "Bounding", "Corners" };
            static const char* k_fill_type[] = { "Side", "Bottom", "Spin" };
            static const char* k_name_type[] = { "Username", "Display", "Both" };
            static const char* k_bar_type[] = { "Static", "Gradient" };
            static const char* k_fly_type[] = { "Velocity", "Position", "CFrame" };
            static const char* k_ws_type[] = { "Velocity", "Humanoid" };
            static const char* k_weather[] = { "Snow", "Rain" };
            static const char* k_chams_shader[] = { "ImGui", "GPU" };
            static const char* k_chams_mode[] = {
                "Flat", "Chrome", "Rainbow", "Pearl", "Glossy", "Holographic", "Fade", "Wireframe", "Glass", "Ropes",
                "Liquid Metal", "Neon Pulse", "Crystal", "Plasma", "Glitch", "Inferno", "Carbon Fiber", "Holo", "Magma", "Galaxy"
            };
            static const char* k_native_shader[] = { "Flat", "Lit", "Clay", "Glass", "Crystal", "Ice", "Prism", "Heat", "Core" };
            static const char* k_theme[] = { "Default", "Cold", "Warm", "Neon", "Noir" };
            static const char* k_engine_style[] = { "Wireframe Normal", "Wireframe Textured", "Character Wireframe", "Character Mesh" };
            static const char* k_engine_mode[] = { "Glow", "Invisible", "Always On Top", "Custom Queue" };
            static const char* k_weapon_mode[] = { "Glow", "Invisible", "Always On Top" };
            static const char* k_crosshair[] = { "Cross", "Dot", "Circle", "Cross + Dot", "T", "Box" };
            static const char* k_radar_style[] = { "Dot", "Box", "Box + Dot" };
            static const char* k_sky_mode[] = { "Nebula", "Aurora", "Starfield", "Galaxy", "Synthwave", "Sunset", "Plasma" };
            static const char* k_hit_method[] = { "On Damage", "On Click", "On Ammo" };
            static const char* k_hitsound[] = {
                "Among Us", "Skeet", "Beep", "Bonk", "Bubble", "COD", "CS:GO", "Fairy", "Fatality", "Osu", "Neverlose"
            };
            static const char* k_notify_pos[] = { "Top Right", "Top Left", "Bottom Right", "Bottom Left" };
            static const char* k_world_style[] = {
                "X-Ray", "Ghost", "Wireframe", "Colored Frame", "Colored", "Smoke (No Shadow)", "Smoke", "Invisible"
            };
            static const char* k_world_palette[] = { "Red", "Green", "Orange", "Blue", "Pink", "Cyan", "White" };
            static const char* k_trail_part[] = {
                "HumanoidRootPart", "Head", "UpperTorso", "LowerTorso", "Torso",
                "LeftHand", "RightHand", "LeftFoot", "RightFoot",
                "LeftUpperArm", "RightUpperArm", "LeftLowerArm", "RightLowerArm",
                "LeftUpperLeg", "RightUpperLeg", "LeftLowerLeg", "RightLowerLeg",
                "LeftArm", "RightArm", "LeftLeg", "RightLeg"
            };
            static const char* k_blood[] = { "Keep On Limb", "Torso", "Closest To Cursor" };
            static const char* k_anim[] = {
                "None", "Zombie", "Ninja", "Robot", "Levitation", "Cartoony",
                "Superhero", "Elder", "Toy", "Old School", "Bubbly"
            };
            static const char* k_rf_game[] = { "Auto", "Da Hood", "Rivals" };
            static const char* k_orbit_type[] = { "Circle (XZ)", "Y-Axis Circle", "Random" };
            static const char* k_perspective[] = { "First Person", "Third Person" };
            static const char* k_opt[] = { "Performance", "Balanced", "Smooth ESP" };
            static const char* k_inv_weapons[] = {
                "None",
                "[Double-Barrel SG]", "[Revolver]", "[TacticalShotgun]", "[Knife]",
                "[Shotgun]", "[Silencer]", "[SilencerAR]", "[SMG]", "[AK47]", "[AR]", "[AUG]",
                "[Glock]", "[Rifle]", "[DrumShotgun]", "[DrumGun]", "[P90]", "[Vector]", "[LMG]",
                "[Flamethrower]", "[RPG]", "[GrenadeLauncher]", "[Taser]",
                "[Bat]", "[Crowbar]", "[Katana]", "[Pencil]", "[StopSign]", "[Pitchfork]", "[SledgeHammer]",
                "[Fists]", "[AmmoBox]", "[Medkit]", "[LockPicker]"
            };

            Globals::Settings::Silent_Aim_Target_Hold = (Globals::Settings::Silent_Aim_Key_Mode == 1);

            switch (tab) {

            case 0: {
                Globals::Settings::Aimbot_Aim_Mode = 0;
                clamp_i(&Globals::Settings::Aimbot_Mouse_Mode, 0, 1);
                clamp_i(&Globals::Settings::Aimbot_Part, 0, 7);
                clamp_i(&Globals::Settings::Aimbot_Air_Part, 0, 6);
                clamp_i(&Globals::Settings::Aimbot_Mode, 0, 2);
                clamp_i(&Globals::Settings::Aimbot_Smooth_Style, 0, 10);

                Globals::Settings::EnforceSafeModeRage();
                const bool safe0 = Globals::Settings::Safe_Mode;
                if (safe0)
                    ImGui::TextDisabled("%s", gui.tr("Disabled by Safe Mode"));
                ImGui::BeginDisabled(safe0);

                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("AIMBOT", k_auto_height); {
                    gui.row_checkbox("Aimbot", &Globals::Settings::Aimbot, "Master switch for the aimbot.");
                    row_keybind("Aimbot Key", &Globals::Settings::Aimbot_Key, &Globals::Settings::Aimbot_Mode, KbModeOrder::HoldToggleAlways);
                    row_combo("Mode", &Globals::Settings::Aimbot_Aim_Mode, k_aim_mode, IM_ARRAYSIZE(k_aim_mode));
                    row_combo("Mouse Mode", &Globals::Settings::Aimbot_Mouse_Mode, k_lock_style, IM_ARRAYSIZE(k_lock_style));
                    row_combo("Hitpart", &Globals::Settings::Aimbot_Part, k_aim_parts, IM_ARRAYSIZE(k_aim_parts));
                    row_combo("Air Part", &Globals::Settings::Aimbot_Air_Part, k_aim_parts, 7);
                    row_float("Speed", &Globals::Settings::Aimbot_Speed, 1.f, 100.f, "%.0f");
                    gui.row_checkbox("Smoothing", &Globals::Settings::Aimbot_Smooth, "Ease onto the target instead of stepping.");
                    if (Globals::Settings::Aimbot_Smooth) {
                        row_combo("Smooth Style", &Globals::Settings::Aimbot_Smooth_Style, k_smooth_style, IM_ARRAYSIZE(k_smooth_style));
                        row_float("Smooth X", &Globals::Settings::Aimbot_Smooth_X, 0.f, 100.f, "%.1f");
                        row_float("Smooth Y", &Globals::Settings::Aimbot_Smooth_Y, 0.f, 100.f, "%.1f");
                    }
                    row_float("Mouse Sens", &Globals::Settings::Aimbot_Mouse_Sensitivity, 0.2f, 2.f, "%.2f");
                    row_float("FOV", &Globals::Settings::Aimbot_Fov, 10.f, 500.f, "%.0f px");
                    gui.row_checkbox("Show FOV", &Globals::Settings::Aimbot_Fov_Vis);
                    gui.row_checkbox("Sticky Aim", &Globals::Settings::Aimbot_Sticky, "Stay on the locked player until you release aim.");
                } gui.end_group_box();

                gui.grid_box("PREDICTION", k_auto_height); {
                    gui.row_checkbox("Prediction", &Globals::Settings::Aimbot_Prediction, "Lead the target using their velocity.");
                    if (Globals::Settings::Aimbot_Prediction) {
                        row_float("Pred X", &Globals::Settings::Aimbot_Pred_X, 0.f, 3.f, "%.2f");
                        row_float("Pred Y", &Globals::Settings::Aimbot_Pred_Y, 0.f, 3.f, "%.2f");
                        row_float("Pred Z", &Globals::Settings::Aimbot_Pred_Z, 0.f, 3.f, "%.2f");
                        gui.row_checkbox("Jump Prediction", &Globals::Settings::Aimbot_Jump_Prediction);
                        if (Globals::Settings::Aimbot_Jump_Prediction)
                            row_float("Jump Pred", &Globals::Settings::Aimbot_Jump_Prediction_Value, 0.f, 50.f, "%.1f");
                        gui.row_checkbox("Fall Prediction", &Globals::Settings::Aimbot_Fall_Prediction);
                        if (Globals::Settings::Aimbot_Fall_Prediction)
                            row_float("Fall Pred", &Globals::Settings::Aimbot_Fall_Prediction_Value, 0.f, 50.f, "%.1f");
                    }
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("CHECKS", k_auto_height); {
                    gui.row_checkbox("Wall Check", &Globals::Settings::Aimbot_Wall_Check, "Skip targets behind map geometry.");
                    gui.row_checkbox("Dead Check", &Globals::Settings::Aimbot_Dead_Check, "Skip players with no health.");
                    gui.row_checkbox("Team Check", &Globals::Settings::Aimbot_Team_Check, "Skip players on your team.");
                    gui.row_checkbox("Forcefield Check", &Globals::Settings::Aimbot_Forcefield_Check, "Skip players with a ForceField.");
                    gui.row_checkbox("Knock Check", &Globals::Settings::Aimbot_Knock_Check, "Skip knocked players.");
                    gui.row_checkbox("FOV Check", &Globals::Settings::Aimbot_Fov_Check, "Only aim inside the FOV circle.");
                    bool ignore_friends = (Globals::Settings::Aimbot_Priorities & 1) != 0;
                    if (gui.row_checkbox("Friend Check", &ignore_friends, "Skip whitelisted players.")) {
                        if (ignore_friends)
                            Globals::Settings::Aimbot_Priorities |= 1;
                        else
                            Globals::Settings::Aimbot_Priorities &= ~1;
                    }
                } gui.end_group_box();
                gui.end_grid();
                ImGui::EndDisabled();
            } break;

            case 1: {
                clamp_i(&Globals::Settings::Silent_Aim_Method, 0, 1);
                clamp_i(&Globals::Settings::Silent_Aim_Mode, 0, 1);
                clamp_i(&Globals::Settings::Silent_Aim_Part, 0, 6);
                clamp_i(&Globals::Settings::Silent_Aim_Key_Mode, 0, 2);
                clamp_i(&Globals::Settings::Silent_Aim_Wallbang_Method, 0, 1);
                clamp_i(&Globals::Settings::Silent_Aim_Tracer_Origin, 0, 1);
                Globals::Settings::Silent_Aim_Target_Hold = (Globals::Settings::Silent_Aim_Key_Mode == 1);

                Globals::Settings::EnforceSafeModeRage();
                const bool safe1 = Globals::Settings::Safe_Mode;
                if (safe1)
                    ImGui::TextDisabled("%s", gui.tr("Disabled by Safe Mode"));
                ImGui::BeginDisabled(safe1);

                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("SILENT AIM", k_auto_height); {
                    gui.row_checkbox("Silent Aim", &Globals::Settings::Silent_Aim, "Master switch for silent aim.");
                    row_keybind("Silent Key", &Globals::Settings::Silent_Aim_Key, &Globals::Settings::Silent_Aim_Key_Mode, KbModeOrder::ToggleHoldAlways);
                    row_combo("Targeting", &Globals::Settings::Silent_Aim_Mode, k_silent_mode, IM_ARRAYSIZE(k_silent_mode));
                    // Target Key only when Targeting = Target.
                    if (Globals::Settings::Silent_Aim_Mode == 1)
                        row_keybind("Target Key", &Globals::Settings::Silent_Aim_Target_Key);
                    Globals::Settings::Silent_Aim_Target_Hold = (Globals::Settings::Silent_Aim_Key_Mode == 1);
                    row_combo("Method", &Globals::Settings::Silent_Aim_Method, k_silent_method, IM_ARRAYSIZE(k_silent_method));
                    row_combo("Hitpart", &Globals::Settings::Silent_Aim_Part, k_silent_parts, IM_ARRAYSIZE(k_silent_parts));
                    if (Globals::Settings::Silent_Aim_Part == 6)
                        row_int("Part Points", &Globals::Settings::Silent_Aim_Closest_Points, 1, 6, "%d");
                    if (Globals::Settings::Silent_Aim_Method == 1) {
                        gui.row_checkbox("Wallbang", &Globals::Settings::Silent_Aim_Wallbang, "Start the engine ray at the target.");
                        if (Globals::Settings::Silent_Aim_Wallbang)
                            row_combo("Wallbang Method", &Globals::Settings::Silent_Aim_Wallbang_Method, k_wallbang, IM_ARRAYSIZE(k_wallbang));
                    }
                    gui.row_checkbox("Show FOV", &Globals::Settings::Silent_Aim_Fov_Vis);
                    row_float("FOV", &Globals::Settings::Silent_Aim_Fov, 20.f, 1000.f, "%.0f px");
                    row_float("Hitchance", &Globals::Settings::Silent_Aim_Hitchance, 0.f, 100.f, "%.0f%%");
                    gui.row_checkbox("Spread", &Globals::Settings::Silent_Aim_Spread);
                    if (Globals::Settings::Silent_Aim_Spread) {
                        row_float("Spread X", &Globals::Settings::Silent_Aim_Spread_X, 0.f, 64.f, "%.1f");
                        row_float("Spread Y", &Globals::Settings::Silent_Aim_Spread_Y, 0.f, 64.f, "%.1f");
                    }
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("SILENT CHECKS", k_auto_height); {
                    gui.row_checkbox("Prediction", &Globals::Settings::Silent_Aim_Prediction);
                    if (Globals::Settings::Silent_Aim_Prediction) {
                        row_float("Pred X", &Globals::Settings::Silent_Aim_Prediction_X, 0.f, 3.f, "%.2f");
                        row_float("Pred Y", &Globals::Settings::Silent_Aim_Prediction_Y, 0.f, 3.f, "%.2f");
                        row_float("Pred Z", &Globals::Settings::Silent_Aim_Prediction_Z, 0.f, 3.f, "%.2f");
                    }
                    gui.row_checkbox("Team Check", &Globals::Settings::Team_Check);
                    gui.row_checkbox("Knocked Check", &Globals::Settings::KO_Check);
                    gui.row_checkbox("Wall Check", &Globals::Settings::Wall_Check);
                    gui.row_checkbox("NPC Check", &Globals::Settings::NPC_Check);
                    gui.row_checkbox("Tracer", &Globals::Settings::Silent_Aim_Tracer);
                    if (Globals::Settings::Silent_Aim_Tracer) {
                        row_combo("Tracer Origin", &Globals::Settings::Silent_Aim_Tracer_Origin, k_tracer_origin, IM_ARRAYSIZE(k_tracer_origin));
                        gui.row_checkbox("Curvy Tracer", &Globals::Settings::Silent_Aim_Tracer_Curvy);
                    }
                    gui.row_checkbox("Highlight", &Globals::Settings::Silent_Aim_Highlight);
                    gui.row_checkbox("Target HUD", &Globals::Settings::Silent_Aim_HUD);
                } gui.end_group_box();
                gui.end_grid();
                ImGui::EndDisabled();
            } break;

            case 2: {
                clamp_i(&Globals::Settings::Triggerbot_Mode, 0, 2);
                clamp_i(&Globals::Settings::AutoShoot_Mode, 0, 2);
                clamp_i(&Globals::Settings::Hitbox_Blood_Mode, 0, 2);

                Globals::Settings::EnforceSafeModeRage();
                const bool safe2 = Globals::Settings::Safe_Mode;
                if (safe2)
                    ImGui::TextDisabled("%s", gui.tr("Disabled by Safe Mode"));
                ImGui::BeginDisabled(safe2);

                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("TRIGGERBOT", k_auto_height); {
                    gui.row_checkbox("Triggerbot", &Globals::Settings::Triggerbot, "Fire when the cursor is on a target.");
                    row_keybind("Trigger Key", &Globals::Settings::Triggerbot_Key, &Globals::Settings::Triggerbot_Mode, KbModeOrder::HoldToggleAlways);
                    row_float("Delay##trigger", &Globals::Settings::Triggerbot_Delay, 0.f, 500.f, "%.0f ms");
                    row_float("Cursor Range", &Globals::Settings::Triggerbot_Cursor_Threshold, 1.f, 100.f, "%.0f px");
                    gui.row_checkbox("Range Limit", &Globals::Settings::Triggerbot_Range_Limit);
                    if (Globals::Settings::Triggerbot_Range_Limit)
                        row_float("Max Range", &Globals::Settings::Triggerbot_Max_Range, 10.f, 1000.f, "%.0f");
                } gui.end_group_box();

                gui.grid_box("TRIGGER CHECKS", k_auto_height); {
                    gui.row_checkbox("Team Check", &Globals::Settings::Triggerbot_Team_Check);
                    gui.row_checkbox("Friend Check", &Globals::Settings::Triggerbot_Friend_Check);
                    gui.row_checkbox("NPC Check", &Globals::Settings::Triggerbot_NPC_Check);
                    gui.row_checkbox("Knocked Check", &Globals::Settings::Triggerbot_Knocked_Check);
                    gui.row_checkbox("Wall Check", &Globals::Settings::Triggerbot_Wall_Check);
                    gui.row_checkbox("Knife Check", &Globals::Settings::Triggerbot_Knife_Check);
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("AUTO SHOOT", k_auto_height); {
                    gui.row_checkbox("Auto Shoot", &Globals::Settings::AutoShoot_Enabled);
                    row_keybind("Auto Shoot Key", &Globals::Settings::AutoShoot_Key, &Globals::Settings::AutoShoot_Mode, KbModeOrder::ToggleHoldAlways);
                    row_float("Delay##autoshoot", &Globals::Settings::AutoShoot_Delay, 0.f, 500.f, "%.0f ms");
                } gui.end_group_box();

                gui.grid_box("HITBOX", k_auto_height); {
                    gui.row_checkbox("Hitbox Expander", &Globals::Settings::Hitbox_Expander, link_color(Globals::Settings::Hitbox_Color));
                    if (Globals::Settings::Hitbox_Expander)
                        row_float("Hitbox Size", &Globals::Settings::Hitbox_Size, 1.f, 100.f, "%.1f");
                    gui.row_checkbox("Visualize Hitbox", &Globals::Settings::Hitbox_Visualize);
                    gui.row_checkbox("Pass Through", &Globals::Settings::Hitbox_Pass_Through);
                    gui.row_checkbox("Blood Spoof", &Globals::Settings::Hitbox_Blood);
                    if (Globals::Settings::Hitbox_Blood)
                        row_combo("Blood Mode", &Globals::Settings::Hitbox_Blood_Mode, k_blood, IM_ARRAYSIZE(k_blood));
                    gui.row_checkbox("HB Team Check", &Globals::Settings::Hitbox_Team_Check);
                    gui.row_checkbox("HB NPC Check", &Globals::Settings::Hitbox_NPC_Check);
                } gui.end_group_box();
                gui.end_grid();
                ImGui::EndDisabled();
            } break;

            case 3:
                break;

            case 4: {
                clamp_i(&Globals::Visuals::Box_Type, 0, 1);
                clamp_i(&Globals::Visuals::Box_Fill_Type, 0, 2);
                clamp_i(&Globals::Visuals::Name_Type, 0, 2);
                clamp_i(&Globals::Visuals::Healthbar_Type, 0, 1);
                clamp_i(&Globals::Visuals::Snapline_Origin, 0, 1);
                clamp_i(&Globals::Visuals::Chams_Shader, 0, 1);
                clamp_i(&Globals::Visuals::Chams_Mode, 0, IM_ARRAYSIZE(k_chams_mode) - 1);
                clamp_i(&Globals::Visuals::Chams_OccludedMode, 0, IM_ARRAYSIZE(k_chams_mode) - 1);
                clamp_i(&Globals::Visuals::Crosshair_Style, 0, IM_ARRAYSIZE(k_crosshair) - 1);
                clamp_i(&Globals::Visuals::Native_Chams_Shader, 0, IM_ARRAYSIZE(k_native_shader) - 1);
                clamp_i(&Globals::Visuals::Native_Chams_Theme, 0, IM_ARRAYSIZE(k_theme) - 1);
                clamp_i(&Globals::Visuals::Engine_Chams_Style, 0, IM_ARRAYSIZE(k_engine_style) - 1);
                clamp_i(&Globals::Visuals::Engine_Chams_Mode, 0, IM_ARRAYSIZE(k_engine_mode) - 1);
                clamp_i(&Globals::Visuals::Engine_Chams_Weapons_Style, 0, IM_ARRAYSIZE(k_engine_style) - 1);
                clamp_i(&Globals::Visuals::Engine_Chams_Weapons_Mode, 0, IM_ARRAYSIZE(k_weapon_mode) - 1);
                clamp_i(&Globals::Visuals::Radar_Player_Style, 0, IM_ARRAYSIZE(k_radar_style) - 1);
                if (Globals::Visuals::BoxFillSpeed < 1) Globals::Visuals::BoxFillSpeed = 1;
                if (Globals::Visuals::BoxFillSpeed > 8) Globals::Visuals::BoxFillSpeed = 8;

                // Dead master ESP / Highlight path — features are toggled individually.
                Globals::Visuals::Enabled = false;
                Globals::Visuals::Highlight_Enabled = false;

                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("ESP", k_auto_height); {
                    gui.row_checkbox("Box", &Globals::Visuals::Box, link_color(Globals::Visuals::Colors::Box));
                    if (Globals::Visuals::Box) {
                        row_combo("Box Type", &Globals::Visuals::Box_Type, k_box_type, IM_ARRAYSIZE(k_box_type));
                        gui.row_checkbox("Box Fill", &Globals::Visuals::Box_Fill, link_color(Globals::Visuals::Colors::BoxFill_Top));
                        if (Globals::Visuals::Box_Fill) {
                            row_float("Fill Transparency##box", &Globals::Visuals::Box_Fill_Transparency, 0.f, 1.f, "%.2f");
                            gui.row_checkbox("Gradient Fill", &Globals::Visuals::Box_Fill_Gradient);
                            if (Globals::Visuals::Box_Fill_Gradient) {
                                gui.row_color("Fill Bottom", link_color(Globals::Visuals::Colors::BoxFill_Bottom), "Bottom color of the box gradient.");
                                gui.row_checkbox("Rotate Fill", &Globals::Visuals::Box_Fill_Gradient_Rotate);
                                row_combo("Fill Type", &Globals::Visuals::Box_Fill_Type, k_fill_type, IM_ARRAYSIZE(k_fill_type));
                                row_int("Fill Speed", &Globals::Visuals::BoxFillSpeed, 1, 8, "%d");
                            }
                        }
                    } else {
                        Globals::Visuals::Box_Fill = false;
                    }
                    gui.row_checkbox("Name", &Globals::Visuals::Name, link_color(Globals::Visuals::Colors::Name));
                    if (Globals::Visuals::Name)
                        row_combo("Name Type", &Globals::Visuals::Name_Type, k_name_type, IM_ARRAYSIZE(k_name_type));
                    gui.row_checkbox("Health", &Globals::Visuals::Health, link_color(Globals::Visuals::Colors::Health));
                    gui.row_checkbox("Healthbar", &Globals::Visuals::Healthbar, link_color(Globals::Visuals::Colors::Healthbar));
                    if (Globals::Visuals::Healthbar)
                        row_combo("Bar Type", &Globals::Visuals::Healthbar_Type, k_bar_type, IM_ARRAYSIZE(k_bar_type));
                    gui.row_checkbox("Distance", &Globals::Visuals::Distance, link_color(Globals::Visuals::Colors::Distance));
                    gui.row_checkbox("Tool", &Globals::Visuals::Tool, link_color(Globals::Visuals::Colors::Tool));
                    gui.row_checkbox("Rig Type", &Globals::Visuals::Rig_Type, link_color(Globals::Visuals::Colors::Rig_Type));
                    gui.row_checkbox("Skeleton", &Globals::Visuals::Skeleton, link_color(Globals::Visuals::Colors::Skeleton));
                    gui.row_checkbox("Head Dot", &Globals::Visuals::HeadDot, link_color(Globals::Visuals::HeadDot_Color));
                    gui.row_checkbox("Snapline", &Globals::Visuals::Snapline, link_color(Globals::Visuals::Colors::Snapline));
                    if (Globals::Visuals::Snapline) {
                        row_combo("Snapline Origin", &Globals::Visuals::Snapline_Origin, k_tracer_origin, IM_ARRAYSIZE(k_tracer_origin));
                        gui.row_checkbox("Curvy Snapline", &Globals::Visuals::Snapline_Curvy);
                    }
                    gui.row_checkbox("Offscreen Arrows", &Globals::Visuals::OffscreenArrows, link_color(Globals::Visuals::Colors::OffscreenArrows));
                    if (Globals::Visuals::OffscreenArrows) {
                        row_float("Arrow Radius", &Globals::Visuals::OffscreenArrows_Radius, 40.f, 400.f, "%.0f");
                        row_float("Arrow Size", &Globals::Visuals::OffscreenArrows_Size, 4.f, 40.f, "%.1f");
                        gui.row_checkbox("Distance Text", &Globals::Visuals::OffscreenArrows_Distance,
                            link_color(Globals::Visuals::Colors::Distance));
                    }
                    gui.row_checkbox("Crosshair", &Globals::Visuals::Crosshair, link_color(Globals::Visuals::Colors::Crosshair));
                    if (Globals::Visuals::Crosshair) {
                        row_combo("Crosshair Style", &Globals::Visuals::Crosshair_Style, k_crosshair, IM_ARRAYSIZE(k_crosshair));
                        row_float("Crosshair Size", &Globals::Visuals::Crosshair_Size, 2.f, 40.f, "%.1f");
                        row_float("Crosshair Gap", &Globals::Visuals::Crosshair_Gap, 0.f, 30.f, "%.1f");
                        row_float("Crosshair Thickness", &Globals::Visuals::Crosshair_Thickness, 0.5f, 6.f, "%.1f");
                        gui.row_checkbox("Crosshair Outline", &Globals::Visuals::Crosshair_Outline);
                        if (Globals::Visuals::Crosshair_Outline)
                            gui.row_color("Outline Color", link_color(Globals::Visuals::Colors::Crosshair_Outline));
                    }
                    gui.row_checkbox("View Angles", &Globals::Visuals::ViewAngles, link_color(Globals::Visuals::Colors::ViewAngles));
                    if (Globals::Visuals::ViewAngles) {
                        row_float("Angle Length", &Globals::Visuals::ViewAngles_Length, 2.f, 40.f, "%.1f");
                        row_float("Angle Thickness", &Globals::Visuals::ViewAngles_Thickness, 0.5f, 6.f, "%.1f");
                    }
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("CHAMS", k_auto_height); {
                    gui.row_checkbox("Chams", &Globals::Visuals::Chams, link_color(Globals::Visuals::Colors::Chams));
                    if (Globals::Visuals::Chams) {
                        row_combo("Chams Shader", &Globals::Visuals::Chams_Shader, k_chams_shader, IM_ARRAYSIZE(k_chams_shader));
                        row_combo("Chams Style", &Globals::Visuals::Chams_Mode, k_chams_mode, IM_ARRAYSIZE(k_chams_mode));
                        gui.row_checkbox("Chams Fill", &Globals::Visuals::Chams_Fill);
                        if (Globals::Visuals::Chams_Fill)
                            row_float("Fill Transparency##chams", &Globals::Visuals::Chams_Fill_Transparency, 0.f, 1.f, "%.2f");
                        gui.row_color("Fresnel", link_color(Globals::Visuals::Colors::ChamsFresnel), "Fresnel tint on the mesh.");
                        row_float("Fresnel Power", &Globals::Visuals::Chams_FresnelPower, 0.1f, 10.f, "%.2f");
                        gui.row_checkbox("Occlusion", &Globals::Visuals::Chams_Occlusion, link_color(Globals::Visuals::Colors::ChamsOccluded));
                        if (Globals::Visuals::Chams_Occlusion) {
                            row_combo("Occluded Style", &Globals::Visuals::Chams_OccludedMode, k_chams_mode, IM_ARRAYSIZE(k_chams_mode));
                            gui.row_color("Occluded Fresnel", link_color(Globals::Visuals::Colors::ChamsOccludedFresnel));
                        }
                        gui.row_checkbox("Chams Outline", &Globals::Visuals::Chams_Outline, link_color(Globals::Visuals::Colors::ChamsOutline));
                        if (Globals::Visuals::Chams_Outline)
                            row_float("Outline Fade", &Globals::Visuals::Chams_OutlineFade, 0.5f, 5.f, "%.2f");
                        gui.row_checkbox("Chams Glow", &Globals::Visuals::Chams_Glow);
                        if (Globals::Visuals::Chams_Glow)
                            row_float("Glow Strength##chams", &Globals::Visuals::Chams_Glow_Strength, 0.1f, 4.f, "%.2f");
                        row_float("Head Scale", &Globals::Visuals::Chams_HeadScale, 0.1f, 3.f, "%.2f");
                        row_float("Client Head Scale", &Globals::Visuals::Chams_ClientHeadScale, 0.1f, 3.f, "%.2f");
                    }
                    gui.row_checkbox("Native Chams", &Globals::Visuals::Native_Chams, link_color(Globals::Visuals::Colors::Native_Chams));
                    if (Globals::Visuals::Native_Chams) {
                        row_combo("Native Shader", &Globals::Visuals::Native_Chams_Shader, k_native_shader, IM_ARRAYSIZE(k_native_shader));
                        gui.row_checkbox("Through Walls", &Globals::Visuals::Native_Chams_Walls);
                        gui.row_checkbox("Native Glow", &Globals::Visuals::Native_Chams_Glow, link_color(Globals::Visuals::Colors::Native_Glow));
                        if (Globals::Visuals::Native_Chams_Glow)
                            row_float("Glow Strength##native", &Globals::Visuals::Native_Chams_Glow_Strength, 0.1f, 4.f, "%.2f");
                        row_combo("Player Theme", &Globals::Visuals::Native_Chams_Theme, k_theme, IM_ARRAYSIZE(k_theme));
                        row_float("Color Strength", &Globals::Visuals::Native_Chams_Color_Strength, 0.f, 1.f, "%.2f");
                        row_float("Shine", &Globals::Visuals::Native_Chams_Shine, 0.f, 1.f, "%.2f");
                        row_float("Fresnel##native", &Globals::Visuals::Native_Chams_Fresnel, 0.2f, 4.f, "%.2f");
                    }
                    gui.row_checkbox("Engine Chams", &Globals::Visuals::Engine_Chams, link_color(Globals::Visuals::Colors::Engine_Chams));
                    if (Globals::Visuals::Engine_Chams) {
                        row_combo("Engine Style", &Globals::Visuals::Engine_Chams_Style, k_engine_style, IM_ARRAYSIZE(k_engine_style));
                        row_combo("Engine Mode", &Globals::Visuals::Engine_Chams_Mode, k_engine_mode, IM_ARRAYSIZE(k_engine_mode));
                        if (Globals::Visuals::Engine_Chams_Mode == 3)
                            row_int("Queue Id", &Globals::Visuals::Engine_Chams_Queue_Id, 0, 16, "%d");
                    }
                    if (Globals::Visuals::Engine_Chams) {
                        gui.row_checkbox("Weapon Chams", &Globals::Visuals::Engine_Chams_Weapons, link_color(Globals::Visuals::Colors::Engine_Chams_Weapons));
                        if (Globals::Visuals::Engine_Chams_Weapons) {
                            row_combo("Weapon Style", &Globals::Visuals::Engine_Chams_Weapons_Style, k_engine_style, IM_ARRAYSIZE(k_engine_style));
                            row_combo("Weapon Mode", &Globals::Visuals::Engine_Chams_Weapons_Mode, k_weapon_mode, IM_ARRAYSIZE(k_weapon_mode));
                        }
                    } else {
                        Globals::Visuals::Engine_Chams_Weapons = false;
                    }
                } gui.end_group_box();

                gui.grid_box("ESP CHECKS", k_auto_height); {
                    gui.row_checkbox("Client ESP", &Globals::Visuals::Client_Esp, "Draw ESP on the local player.");
                    gui.row_checkbox("Team Check", &Globals::Settings::Team_Check);
                    gui.row_checkbox("Knocked Check", &Globals::Settings::KO_Check);
                    gui.row_checkbox("NPC Check", &Globals::Settings::NPC_Check);
                    gui.row_checkbox("Distance Limiter", &Globals::Settings::Distance_Limiter);
                    if (Globals::Settings::Distance_Limiter)
                        row_float("Limit Distance", &Globals::Settings::Limit_Distance, 50.f, 5000.f, "%.0f");
                    gui.row_checkbox("ESP Preview", &Globals::Visuals::Esp_Preview_Enabled, "Floating ESP layout beside the menu.");
                    // Always spin — no freeze / speed controls.
                    Globals::Visuals::Esp_Preview_Spinning = true;
                    Globals::Visuals::Esp_Preview_Freeze = false;
                    if (Globals::Visuals::Esp_Preview_Spin_Speed < 0.4f || Globals::Visuals::Esp_Preview_Spin_Speed > 2.f)
                        Globals::Visuals::Esp_Preview_Spin_Speed = 0.85f;
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 5: {
                clamp_i(&Globals::Visuals::Weather_Mode, 0, 1);
                clamp_i(&Globals::Visuals::Sky_Shader_Mode, 0, IM_ARRAYSIZE(k_sky_mode) - 1);
                clamp_i(&Globals::Settings::NightMode_Key_Mode, 0, 2);
                clamp_i(&Globals::Settings::FOV_Key_Mode, 0, 2);
                clamp_i(&Globals::Settings::Zoom_Key_Mode, 0, 2);
                clamp_i(&Globals::Visuals::Trail_Mode, 0, 2);
                clamp_i(&Globals::Visuals::Trail_Follow_Part, 0, IM_ARRAYSIZE(k_trail_part) - 1);
                clamp_i(&Globals::Settings::Hitsound_Type, 0, IM_ARRAYSIZE(k_hitsound) - 1);
                clamp_i(&Globals::Settings::Hitsound_Method, 0, 2);
                clamp_i(&Globals::Settings::Hit_Tracers_Method, 0, 2);
                clamp_i(&Globals::Settings::Notify_Position, 0, 3);
                clamp_i(&Globals::Visuals::World_Chams_Style, 0, IM_ARRAYSIZE(k_world_style) - 1);
                clamp_i(&Globals::Visuals::World_Chams_Palette, 0, IM_ARRAYSIZE(k_world_palette) - 1);
                clamp_i(&Globals::Visuals::Map_Chams_Theme, 0, IM_ARRAYSIZE(k_theme) - 1);
                const int sky_n = Skybox::PresetCount();
                if (sky_n > 0)
                    clamp_i(&Globals::Settings::Skybox_Preset, 0, sky_n - 1);

                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("LIGHTING", k_auto_height); {
                    gui.row_checkbox("Ambient", &Globals::Settings::Ambient_Enabled, link_color(Globals::Settings::Ambient_Color));
                    if (Globals::Settings::Ambient_Enabled)
                        row_float("Brightness", &Globals::Settings::Ambient_Brightness, 0.f, 10.f, "%.2f");
                    gui.row_color("Outdoor Ambient", link_color(Globals::Settings::Outdoor_Ambient_Color));
                    gui.row_checkbox("Night Mode", &Globals::Settings::NightMode_Enabled);
                    row_keybind("Night Key", &Globals::Settings::NightMode_Key, &Globals::Settings::NightMode_Key_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Settings::NightMode_Enabled)
                        row_float("Night Level", &Globals::Settings::NightMode_Level, 0.f, 1.f, "%.2f");
                    gui.row_checkbox("Disable Shadows", &Globals::Settings::Disable_Shadows);
                    gui.row_checkbox("Clock Time", &Globals::Settings::ClockTime_Enabled);
                    if (Globals::Settings::ClockTime_Enabled)
                        row_float("Time", &Globals::Settings::ClockTime_Value, 0.f, 24.f, "%.1f");
                    gui.row_checkbox("Exposure", &Globals::Settings::Exposure_Enabled);
                    if (Globals::Settings::Exposure_Enabled)
                        row_float("Exposure", &Globals::Settings::Exposure_Value, -5.f, 10.f, "%.2f");
                    gui.row_checkbox("Skybox", &Globals::Settings::Skybox_Enabled);
                    if (Globals::Settings::Skybox_Enabled && sky_n > 0)
                        row_combo("Skybox Preset", &Globals::Settings::Skybox_Preset, Skybox::PresetNames(), sky_n);
                    gui.row_checkbox("Sky Shader", &Globals::Visuals::Sky_Shader_Enabled, link_color(Globals::Visuals::Sky_Shader_Tint_Color));
                    if (Globals::Visuals::Sky_Shader_Enabled) {
                        row_combo("Sky Mode", &Globals::Visuals::Sky_Shader_Mode, k_sky_mode, IM_ARRAYSIZE(k_sky_mode));
                        gui.row_checkbox("Sky Tint", &Globals::Visuals::Sky_Shader_Tint, "Tint the procedural sky.");
                        gui.row_checkbox("Pause Sky", &Globals::Visuals::Sky_Shader_Paused);
                    }
                } gui.end_group_box();

                gui.grid_box("CAMERA", k_auto_height); {
                    gui.row_checkbox("FOV Changer", &Globals::Settings::FOV_Enabled);
                    row_keybind("FOV Key", &Globals::Settings::FOV_Key, &Globals::Settings::FOV_Key_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Settings::FOV_Enabled)
                        row_float("FOV", &Globals::Settings::FOV_Value, 20.f, 120.f, "%.0f");
                    gui.row_checkbox("Zoom", &Globals::Settings::Zoom_Enabled);
                    row_keybind("Zoom Key", &Globals::Settings::Zoom_Key, &Globals::Settings::Zoom_Key_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Settings::Zoom_Enabled)
                        row_float("Zoom FOV", &Globals::Settings::Zoom_Value, 5.f, 70.f, "%.0f");
                } gui.end_group_box();

                gui.grid_box("WORLD CHAMS", k_auto_height); {
                    gui.row_checkbox("World Chams", &Globals::Visuals::World_Chams, link_color(Globals::Visuals::Colors::World_Chams));
                    if (Globals::Visuals::World_Chams) {
                        row_combo("Style", &Globals::Visuals::World_Chams_Style, k_world_style, IM_ARRAYSIZE(k_world_style));
                        row_combo("Palette", &Globals::Visuals::World_Chams_Palette, k_world_palette, IM_ARRAYSIZE(k_world_palette));
                    }
                    gui.row_checkbox("Map Chams", &Globals::Visuals::Map_Chams, link_color(Globals::Visuals::Colors::Map_Chams));
                    if (Globals::Visuals::Map_Chams) {
                        row_combo("Theme", &Globals::Visuals::Map_Chams_Theme, k_theme, IM_ARRAYSIZE(k_theme));
                        row_float("Color Strength", &Globals::Visuals::Map_Chams_Color_Strength, 0.f, 1.f, "%.2f");
                        row_float("Shine", &Globals::Visuals::Map_Chams_Shine, 0.f, 1.f, "%.2f");
                        row_float("Reflection", &Globals::Visuals::Map_Reflection_Strength, 0.f, 1.f, "%.2f");
                        gui.row_checkbox("Reflect Sky", &Globals::Visuals::Map_Reflect_Sky);
                        gui.row_checkbox("Reflect Objects", &Globals::Visuals::Map_Reflect_Objects);
                    }
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("ATMOSPHERE", k_auto_height); {
                    gui.row_checkbox("Fog", &Globals::Visuals::Fog, link_color(Globals::Visuals::Colors::Fog));
                    if (Globals::Visuals::Fog) {
                        row_float("Fog Start", &Globals::Visuals::Fog_Start, 0.f, 5000.f, "%.0f");
                        row_float("Fog End", &Globals::Visuals::Fog_End, 0.f, 10000.f, "%.0f");
                        gui.row_checkbox("Rainbow Fog", &Globals::Visuals::Fog_Rainbow);
                        if (Globals::Visuals::Fog_Rainbow)
                            row_float("Rainbow Speed", &Globals::Visuals::Fog_Rainbow_Speed, 0.1f, 5.f, "%.1f");
                        gui.row_checkbox("Fog Glow", &Globals::Visuals::Fog_Glow, link_color(Globals::Visuals::Colors::Fog_Glow));
                        if (Globals::Visuals::Fog_Glow)
                            row_float("Glow Intensity", &Globals::Visuals::Fog_Glow_Intensity, 0.1f, 5.f, "%.1f");
                    }
                    gui.row_checkbox("Weather", &Globals::Visuals::Weather, link_color(Globals::Visuals::Colors::Weather_Rain));
                    if (Globals::Visuals::Weather) {
                        row_combo("Weather Mode", &Globals::Visuals::Weather_Mode, k_weather, IM_ARRAYSIZE(k_weather));
                        if (Globals::Visuals::Weather_Mode == 0) {
                            row_int("Flakes", &Globals::Visuals::Weather_Snow_Count, 50, 2000, "%d");
                            row_float("Fall Speed", &Globals::Visuals::Weather_Snow_Speed, 2.f, 40.f, "%.1f");
                        } else {
                            row_int("Drops", &Globals::Visuals::Weather_Rain_Count, 50, 3000, "%d");
                            row_float("Fall Speed", &Globals::Visuals::Weather_Rain_Speed, 10.f, 120.f, "%.1f");
                            row_float("Thickness##rain", &Globals::Visuals::Weather_Rain_Thickness, 0.4f, 6.f, "%.1f");
                        }
                    }
                } gui.end_group_box();

                gui.grid_box("RADAR", k_auto_height); {
                    gui.row_checkbox("Radar", &Globals::Visuals::Radar, link_color(Globals::Visuals::Colors::Radar));
                    if (Globals::Visuals::Radar) {
                        row_float("Size", &Globals::Visuals::Radar_Size, 120.f, 360.f, "%.0f");
                        row_float("Range", &Globals::Visuals::Radar_Range, 50.f, 1000.f, "%.0f");
                        gui.row_checkbox("Names", &Globals::Visuals::Radar_Show_Names);
                        gui.row_checkbox("Distance", &Globals::Visuals::Radar_Show_Distance);
                        gui.row_color("Team", link_color(Globals::Visuals::Colors::Radar_Team));
                        gui.row_color("You", link_color(Globals::Visuals::Colors::Radar_Local));
                        // Keep radar clean — force sensible defaults for removed options.
                        Globals::Visuals::Radar_Show_Rings = true;
                        Globals::Visuals::Radar_Outline = true;
                        Globals::Visuals::Radar_Show_Map = false;
                        Globals::Visuals::Radar_Player_Style = 0;
                        if (Globals::Visuals::Radar_Marker_Size < 3.f || Globals::Visuals::Radar_Marker_Size > 7.f)
                            Globals::Visuals::Radar_Marker_Size = 4.5f;
                    }
                } gui.end_group_box();

                gui.grid_box("EFFECTS", k_auto_height); {
                    gui.row_checkbox("Trail", &Globals::Visuals::Trail, link_color(Globals::Visuals::Colors::Trail));
                    row_keybind("Trail Key", &Globals::Visuals::Trail_Key, &Globals::Visuals::Trail_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Visuals::Trail) {
                        row_combo("Follow Point", &Globals::Visuals::Trail_Follow_Part, k_trail_part, IM_ARRAYSIZE(k_trail_part));
                        row_float("Trail Time", &Globals::Visuals::Trail_Duration, 0.1f, 8.f, "%.1f s");
                        row_float("Thickness##trail", &Globals::Visuals::Trail_Thickness, 0.5f, 8.f, "%.1f");
                        row_float("Spacing", &Globals::Visuals::Trail_Min_Distance, 0.1f, 2.f, "%.2f");
                        gui.row_checkbox("Trail Fade", &Globals::Visuals::Trail_Fade);
                        gui.row_checkbox("Trail Glow", &Globals::Visuals::Trail_Glow);
                        gui.row_checkbox("Trail Rainbow", &Globals::Visuals::Trail_Rainbow);
                    }
                    gui.row_checkbox("Hit Sound", &Globals::Settings::Hitsound);
                    if (Globals::Settings::Hitsound) {
                        row_combo("Sound", &Globals::Settings::Hitsound_Type, k_hitsound, IM_ARRAYSIZE(k_hitsound));
                        row_combo("Sound Trigger", &Globals::Settings::Hitsound_Method, k_hit_method, IM_ARRAYSIZE(k_hit_method));
                    }
                    gui.row_checkbox("Hit Tracers", &Globals::Settings::Hit_Tracers, link_color(Globals::Settings::Hit_Tracers_Color));
                    if (Globals::Settings::Hit_Tracers) {
                        row_combo("Tracer Trigger", &Globals::Settings::Hit_Tracers_Method, k_hit_method, IM_ARRAYSIZE(k_hit_method));
                        row_float("Tracer Duration", &Globals::Settings::Hit_Tracers_Duration, 0.2f, 5.f, "%.1f s");
                        gui.row_checkbox("Curvy Tracers", &Globals::Settings::Hit_Tracers_Curvy);
                    }
                    gui.row_checkbox("China Hat", &Globals::Visuals::ChinaHat, link_color(Globals::Visuals::Colors::ChinaHat), "Cone above other players' heads.");
                    if (Globals::Visuals::ChinaHat)
                        gui.row_checkbox("Rainbow Hat", &Globals::Visuals::ChinaHat_Rainbow);
                    gui.row_checkbox("Sonar", &Globals::Visuals::Sonar, link_color(Globals::Visuals::Colors::Sonar), "Expanding ring with dots on nearby players.");
                    if (Globals::Visuals::Sonar) {
                        row_float("Sonar Range", &Globals::Visuals::Sonar_Range, 10.f, 400.f, "%.0f");
                        row_float("Sonar Thickness", &Globals::Visuals::Sonar_Thickness, 0.5f, 6.f, "%.1f");
                        gui.row_color("Sonar Dots", link_color(Globals::Visuals::Colors::Sonar_Dot));
                    }
                    gui.row_checkbox("Hit Notifications", &Globals::Settings::Notify_Enabled);
                    if (Globals::Settings::Notify_Enabled) {
                        gui.row_checkbox("Notify Hits", &Globals::Settings::Notify_Hit);
                        gui.row_checkbox("Notify Kills", &Globals::Settings::Notify_Kill);
                        row_float("Notify Duration", &Globals::Settings::Notify_Duration, 1.f, 12.f, "%.1f s");
                        row_combo("Notify Side", &Globals::Settings::Notify_Position, k_notify_pos, IM_ARRAYSIZE(k_notify_pos));
                    }
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 6: {
                clamp_i(&Globals::Settings::Fly_Mode, 0, 2);
                clamp_i(&Globals::Settings::Fly_Type, 0, 2);
                clamp_i(&Globals::Settings::WalkSpeed_Mode, 0, 2);
                clamp_i(&Globals::Settings::WalkSpeed_Type, 0, 1);
                clamp_i(&Globals::Settings::Jump_Mode, 0, 2);
                clamp_i(&Globals::Settings::Noclip_Mode, 0, 2);
                // Gravity / Tickrate / Inf Jump: checkbox-only (no keybinds).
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
                clamp_i(&Globals::Settings::Animation_Preset, 0, IM_ARRAYSIZE(k_anim) - 1);
                clamp_i(&Globals::Settings::Animation_Run, 0, IM_ARRAYSIZE(k_anim) - 1);
                clamp_i(&Globals::Settings::Animation_Walk, 0, IM_ARRAYSIZE(k_anim) - 1);
                clamp_i(&Globals::Settings::Animation_Jump, 0, IM_ARRAYSIZE(k_anim) - 1);
                clamp_i(&Globals::Settings::Animation_Fall, 0, IM_ARRAYSIZE(k_anim) - 1);
                clamp_i(&Globals::Settings::Animation_Idle1, 0, IM_ARRAYSIZE(k_anim) - 1);
                clamp_i(&Globals::Settings::Animation_Climb, 0, IM_ARRAYSIZE(k_anim) - 1);
                clamp_i(&Globals::Settings::Animation_Swim, 0, IM_ARRAYSIZE(k_anim) - 1);

                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("MOVEMENT", k_auto_height); {
                    gui.row_checkbox("Fly", &Globals::Settings::Fly_Enabled);
                    row_keybind("Fly Key", &Globals::Settings::Fly_Key, &Globals::Settings::Fly_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Settings::Fly_Enabled) {
                        row_combo("Fly Type", &Globals::Settings::Fly_Type, k_fly_type, IM_ARRAYSIZE(k_fly_type));
                        row_float("Fly Speed", &Globals::Settings::Fly_Speed, 1.f, 500.f, "%.0f");
                    }
                    gui.row_checkbox("Walk Speed", &Globals::Settings::WalkSpeed_Enabled);
                    row_keybind("Speed Key", &Globals::Settings::WalkSpeed_Key, &Globals::Settings::WalkSpeed_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Settings::WalkSpeed_Enabled) {
                        row_combo("Speed Type", &Globals::Settings::WalkSpeed_Type, k_ws_type, IM_ARRAYSIZE(k_ws_type));
                        row_float("Speed", &Globals::Settings::WalkSpeed_Speed, 1.f, 500.f, "%.0f");
                    }
                    gui.row_checkbox("Jump Power", &Globals::Settings::Jump_Enabled);
                    row_keybind("Jump Key", &Globals::Settings::Jump_Key, &Globals::Settings::Jump_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Settings::Jump_Enabled)
                        row_float("Jump", &Globals::Settings::Jump_Value, 1.f, 500.f, "%.0f");
                    gui.row_checkbox("No Jump Cooldown", &Globals::Settings::NoJumpCooldown_Enabled);
                    gui.row_checkbox("Infinite Jump", &Globals::Settings::InfJump_Enabled);
                    gui.row_checkbox("Noclip", &Globals::Settings::Noclip_Enabled);
                    row_keybind("Noclip Key", &Globals::Settings::Noclip_Key, &Globals::Settings::Noclip_Mode, KbModeOrder::ToggleHoldAlways);
                    gui.row_checkbox("Gravity", &Globals::Settings::Gravity_Enabled);
                    if (Globals::Settings::Gravity_Enabled)
                        row_float("Gravity", &Globals::Settings::Gravity_Value, 0.f, 500.f, "%.1f");
                    gui.row_checkbox("Hip Height", &Globals::Settings::HipHeight_Enabled);
                    if (Globals::Settings::HipHeight_Enabled)
                        row_float("Hip Height", &Globals::Settings::HipHeight_Value, 0.f, 20.f, "%.1f");
                    gui.row_checkbox("Tickrate", &Globals::Settings::TickRate_Enabled);
                    if (Globals::Settings::TickRate_Enabled)
                        row_float("Tickrate", &Globals::Settings::TickRate_Value, 1.f, 500.f, "%.0f");
                    gui.row_checkbox("Freecam", &Globals::Settings::Freecam_Enabled);
                    row_keybind("Freecam Key", &Globals::Settings::Freecam_Key, &Globals::Settings::Freecam_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Settings::Freecam_Enabled) {
                        row_float("Freecam Speed", &Globals::Settings::Freecam_Speed, 1.f, 300.f, "%.0f");
                        row_float("Freecam Sensitivity", &Globals::Settings::Freecam_Sensitivity, 0.001f, 0.05f, "%.3f");
                    }
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("MISC", k_auto_height); {
                    const bool safe_misc = Globals::Settings::Safe_Mode;
                    if (safe_misc)
                        ImGui::TextDisabled("%s", gui.tr("Disabled by Safe Mode"));
                    ImGui::BeginDisabled(safe_misc);
                    gui.row_checkbox("Spinbot", &Globals::Settings::Spinbot_Enabled);
                    row_keybind("Spin Key", &Globals::Settings::Spinbot_Key, &Globals::Settings::Spinbot_Mode, KbModeOrder::HoldToggleAlways);
                    if (Globals::Settings::Spinbot_Enabled)
                        row_float("Spin Speed", &Globals::Settings::Spinbot_Speed, 0.01f, 1.f, "%.3f");
                    gui.row_checkbox("Desync", &Globals::Settings::Desync_Enabled, link_color(Globals::Settings::Desync_Visualizer_Color));
                    row_keybind("Desync Key", &Globals::Settings::Desync_Key, &Globals::Settings::Desync_Mode, KbModeOrder::HoldToggleAlways);
                    if (Globals::Settings::Desync_Enabled) {
                        gui.row_checkbox("Desync Visualizer", &Globals::Settings::Desync_Visualizer);
                        if (Globals::Settings::Desync_Visualizer) {
                            row_float("Desync Thickness", &Globals::Settings::Desync_Visualizer_Thickness, 0.5f, 4.f, "%.1f");
                            gui.row_checkbox("Desync Pulse", &Globals::Settings::Desync_Visualizer_Pulse);
                        }
                    }
                    gui.row_checkbox("Anti Aim", &Globals::Settings::AntiAim_Enabled);
                    row_keybind("Anti Aim Key", &Globals::Settings::AntiAim_Key, &Globals::Settings::AntiAim_Mode, KbModeOrder::HoldToggle);
                    gui.row_checkbox("Rapid Fire", &Globals::Settings::RapidFire_Enabled);
                    if (Globals::Settings::RapidFire_Enabled) {
                        row_combo("Game", &Globals::Settings::RapidFire_Game, k_rf_game, IM_ARRAYSIZE(k_rf_game));
                        gui.row_begin();
                        ImGui::SliderFloat("Cooldown", &Globals::Settings::RapidFire_Cooldown, 0.0001f, 0.5f, "%.4f s", ImGuiSliderFlags_Logarithmic);
                        gui.info_tooltip("Cooldown", "Minimum time between shots.");
                        gui.row_checkbox("Hitbox Expand", &Globals::Settings::RapidFire_HitboxExp);
                        gui.row_checkbox("No Spread", &Globals::Settings::RapidFire_NoSpread);
                        gui.row_checkbox("Fast Reload", &Globals::Settings::RapidFire_FastReload);
                        gui.row_checkbox("Auto Reload", &Globals::Settings::RapidFire_AutoReload);
                        if (row_button("Rescan", "Rescan weapon tables for rapid fire."))
                            RapidFire::ScanNow();
                    }
                    ImGui::EndDisabled();
                    gui.row_checkbox("Headless", &Globals::Settings::Headless_Enabled);
                    gui.row_checkbox("Korblox", &Globals::Settings::Korblox_Enabled);
                    gui.row_checkbox("Anti AFK", &Globals::Settings::AntiAFK_Enabled);
                    gui.row_checkbox("Anti Stomp", &Globals::Settings::AntiStomp);
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 7: {
                // Game-specific panels live on their own sidebar tabs (13–17) and
                // only appear while that place is active — same pattern as MM2.
                const bool live = !gui.search_index_pass();
                if (live && !Arsenal::IsArsenal()) {
                    Globals::Settings::Arsenal_FastFire = false;
                    Globals::Settings::Arsenal_NoRecoil = false;
                    Globals::Settings::Arsenal_AllAuto = false;
                    Globals::Settings::Arsenal_InfiniteAmmo = false;
                }
                if (live && !CounterBlox::IsCounterBlox()) {
                    Globals::Settings::CB_NoSpread = false;
                    Globals::Settings::CB_InfiniteAmmo = false;
                }
                if (live && !BladeBall::IsBladeBall()) {
                    Globals::BladeBall::AutoParry = false;
                    Globals::BladeBall::BallEsp = false;
                    Globals::BladeBall::DrawParryRange = false;
                }
                if (live && !Rivals::IsRivals())
                    Globals::Settings::Rivals_Skin_Changer = false;
                if (live && !Bloxstrike::IsBloxstrike())
                    Globals::Settings::Bloxstrike_Skin_Changer = false;

                clamp_i(&Globals::Settings::Animation_Preset, 0, IM_ARRAYSIZE(k_anim) - 1);
                clamp_i(&Globals::Settings::TpBack_Mode, 0, 2);
                clamp_i(&Globals::Settings::Macro_Mode, 0, 2);
                clamp_i(&Globals::Settings::Macro_Perspective, 0, 1);

                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("SKIN CHANGER", k_auto_height); {
                    gui.row_checkbox("Skin Changer", &Globals::Settings::Skin_Changer, "Da Hood weapon skins (character, backpack, gear).");
                    if (Globals::Settings::Skin_Changer) {
                        gui.row_checkbox("Bullet Beams", &Globals::Settings::Skin_Bullet_Beams,
                            "Tracer colors from ReplicatedStorage SkinAssets.");
                        static const int k_primary_idx[] = { 15, 10, 2 };
                        static const char* k_primary_tools[] = {
                            "[Double-Barrel SG]", "[Revolver]", "[TacticalShotgun]"
                        };
                        static const char* k_primary_labels[] = {
                            "Double-Barrel", "Revolver", "Tactical Shotgun"
                        };
                        static int skin_sel[3] = {};
                        static bool skin_sel_synced = false;
                        static bool show_all_weapons = false;

                        auto sync_skin_sel = [&]() {
                            for (int u = 0; u < 3; ++u) {
                                skin_sel[u] = 0;
                                const int wi = k_primary_idx[u];
                                const char* want = Globals::Settings::Skin_Weapon_Name[wi];
                                if (!want || !want[0])
                                    continue;
                                const auto names = g_SkinChanger.GetSkinNamesForWeapon(k_primary_tools[u]);
                                for (int n = 0; n < (int)names.size(); ++n) {
                                    if (_stricmp(names[(size_t)n].c_str(), want) == 0) {
                                        skin_sel[u] = n + 1;
                                        break;
                                    }
                                }
                            }
                            skin_sel_synced = true;
                        };
                        if (!skin_sel_synced)
                            sync_skin_sel();

                        auto draw_skin_row = [&](int weapon_index, const char* label, const char* tool) {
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
                            row_combo(label, &row_sel[weapon_index], items.data(), (int)items.size());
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
                        };

                        for (int u = 0; u < 3; ++u) {
                            const int wi = k_primary_idx[u];
                            const int prev = skin_sel[u];
                            const auto names = g_SkinChanger.GetSkinNamesForWeapon(k_primary_tools[u]);
                            std::vector<std::string> storage;
                            storage.emplace_back("None");
                            for (const auto& n : names)
                                storage.push_back(n);
                            std::vector<const char*> items;
                            for (const auto& s : storage)
                                items.push_back(s.c_str());
                            if (skin_sel[u] < 0 || skin_sel[u] >= (int)items.size())
                                skin_sel[u] = 0;
                            row_combo(k_primary_labels[u], &skin_sel[u], items.data(), (int)items.size());
                            if (skin_sel[u] != prev) {
                                if (skin_sel[u] <= 0) {
                                    Globals::Settings::Skin_Weapon_Name[wi][0] = '\0';
                                    skin_sel[u] = 0;
                                } else {
                                    const std::string& pick = names[(size_t)(skin_sel[u] - 1)];
                                    strncpy_s(Globals::Settings::Skin_Weapon_Name[wi],
                                        sizeof(Globals::Settings::Skin_Weapon_Name[wi]),
                                        pick.c_str(), _TRUNCATE);
                                    g_SkinChanger.RequestApply(k_primary_tools[u], pick.c_str());
                                }
                            }
                        }

                        gui.row_checkbox("All Weapons", &show_all_weapons, "Per-gun skins for full Da Hood arsenal.");
                        if (show_all_weapons) {
                            static const char* k_extra_labels[SkinChanger::k_dahood_weapon_slots] = {
                                "Silencer AR", "SMG", "Tactical SG", "AK-47", "AUG", "AR", "Glock", "Shotgun",
                                "Silencer", "P90", "Revolver", "RPG", "LMG", "Flamethrower", "Drum Gun", "Double-Barrel"
                            };
                            ImGui::BeginChild("dh_skin_scroll", ImVec2(0.f, 180.f), false);
                            for (int i = 0; i < SkinChanger::k_dahood_weapon_slots; ++i) {
                                const auto& tool = g_SkinChanger.GetWeaponName(i);
                                if (tool.empty())
                                    continue;
                                draw_skin_row(i, k_extra_labels[i], tool.c_str());
                            }
                            ImGui::EndChild();
                        }
                    } else {
                        g_SkinChanger.RestoreBulletBeams();
                    }
                } gui.end_group_box();

                Globals::Settings::InvSort_Enabled = false;
                gui.grid_box("ANIMATION CHANGER", k_auto_height); {
                    gui.row_checkbox("Animation Changer", &Globals::Settings::AnimationChanger_Enabled);
                    if (Globals::Settings::AnimationChanger_Enabled) {
                        static int prev_preset_util = -1;
                        if (prev_preset_util < 0)
                            prev_preset_util = Globals::Settings::Animation_Preset;
                        row_combo("Preset", &Globals::Settings::Animation_Preset, k_anim, IM_ARRAYSIZE(k_anim));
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
                        row_combo("Run", &Globals::Settings::Animation_Run, k_anim, IM_ARRAYSIZE(k_anim));
                        row_combo("Walk", &Globals::Settings::Animation_Walk, k_anim, IM_ARRAYSIZE(k_anim));
                        row_combo("Jump", &Globals::Settings::Animation_Jump, k_anim, IM_ARRAYSIZE(k_anim));
                        row_combo("Fall", &Globals::Settings::Animation_Fall, k_anim, IM_ARRAYSIZE(k_anim));
                        row_combo("Idle", &Globals::Settings::Animation_Idle1, k_anim, IM_ARRAYSIZE(k_anim));
                        row_combo("Climb", &Globals::Settings::Animation_Climb, k_anim, IM_ARRAYSIZE(k_anim));
                        row_combo("Swim", &Globals::Settings::Animation_Swim, k_anim, IM_ARRAYSIZE(k_anim));
                    }
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("WAYPOINT", k_auto_height); {
                    gui.row_checkbox("Waypoint", &Globals::Settings::TpBack_Enabled, "Press the bind to drop a marker.");
                    row_keybind("Waypoint Key", &Globals::Settings::TpBack_Key, &Globals::Settings::TpBack_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Settings::TpBack_Enabled) {
                        gui.row_checkbox("Teleport Back", &Globals::Settings::TpBack_Teleport, "Press the bind again to return to the marker.");
                        gui.row_checkbox("Auto Clear", &Globals::Settings::TpBack_Auto_Clear);
                        gui.row_checkbox("Show Marker", &Globals::Settings::TpBack_Show_Marker);
                        row_float("Y Offset", &Globals::Settings::TpBack_Y_Offset, -20.f, 20.f, "%.1f");
                    }
                } gui.end_group_box();

                gui.grid_box("MACRO", k_auto_height); {
                    gui.row_checkbox("Macro", &Globals::Settings::Macro_Enabled, "Da Hood camera macro.");
                    row_keybind("Macro Key", &Globals::Settings::Macro_Key, &Globals::Settings::Macro_Mode, KbModeOrder::ToggleHoldAlways);
                    if (Globals::Settings::Macro_Enabled) {
                        row_combo("Perspective", &Globals::Settings::Macro_Perspective, k_perspective, IM_ARRAYSIZE(k_perspective));
                        row_float("Delay", &Globals::Settings::Macro_Delay, 0.f, 1000.f, "%.0f ms");
                    }
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 8: {
                clamp_i(&Globals::Settings::Orbit_Mode, 0, 1);
                clamp_i(&Globals::Settings::Orbit_Type, 0, 2);
                clamp_i(&Globals::Settings::VoidHide_Mode, 0, 1);
                clamp_i(&Globals::Settings::VoidSpam_Mode, 0, 1);
                clamp_i(&Globals::Settings::BushHide_Mode, 0, 1);
                clamp_i(&Globals::Settings::TeleportTo_Mode, 0, 1);
                clamp_i(&Globals::Settings::FreezePlayer_Mode, 0, 1);

                Globals::Settings::EnforceSafeModeRage();
                const bool safe = Globals::Settings::Safe_Mode;

                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("ORBIT", k_auto_height); {
                    if (safe)
                        ImGui::TextDisabled("%s", gui.tr("Disabled by Safe Mode"));
                    ImGui::BeginDisabled(safe);
                    gui.row_checkbox("Orbit", &Globals::Settings::Orbit_Enabled);
                    row_keybind("Orbit Key", &Globals::Settings::Orbit_Key, &Globals::Settings::Orbit_Mode, KbModeOrder::HoldToggle);
                    if (Globals::Settings::Orbit_Enabled) {
                        row_combo("Orbit Type", &Globals::Settings::Orbit_Type, k_orbit_type, IM_ARRAYSIZE(k_orbit_type));
                        row_float("Radius", &Globals::Settings::Orbit_Radius, 1.f, 50.f, "%.1f");
                        row_float("Speed", &Globals::Settings::Orbit_Speed, 0.5f, 20.f, "%.1f");
                        row_float("Height", &Globals::Settings::Orbit_Height, -10.f, 20.f, "%.1f");
                        row_float("Max Distance", &Globals::Settings::Orbit_MaxDistance, 0.f, 10000.f,
                            Globals::Settings::Orbit_MaxDistance <= 0.f ? "inf" : "%.0f");
                        gui.row_checkbox("Spectate", &Globals::Settings::Orbit_Spectate, "Camera follows the orbit target.");
                        gui.row_checkbox("Return To Origin", &Globals::Settings::Orbit_Return_To_Origin, "Snap back when the bind turns off.");
                    }
                    ImGui::EndDisabled();
                } gui.end_group_box();

                gui.grid_box("VOID", k_auto_height); {
                    if (safe)
                        ImGui::TextDisabled("%s", gui.tr("Disabled by Safe Mode"));
                    ImGui::BeginDisabled(safe);
                    gui.row_checkbox("Void Hide", &Globals::Settings::VoidHide_Enabled);
                    row_keybind("Void Hide Key", &Globals::Settings::VoidHide_Key, &Globals::Settings::VoidHide_Mode, KbModeOrder::HoldToggle);
                    gui.row_checkbox("Void Spam", &Globals::Settings::VoidSpam_Enabled);
                    row_keybind("Void Spam Key", &Globals::Settings::VoidSpam_Key, &Globals::Settings::VoidSpam_Mode, KbModeOrder::HoldToggle);
                    if (Globals::Settings::VoidSpam_Enabled) {
                        row_float("Cycle Interval (ms)", &Globals::Settings::VoidSpam_Interval, 100.f, 5000.f, "%.0f");
                        row_float("Click Interval (ms)", &Globals::Settings::VoidSpam_Click_Interval, 10.f, 250.f, "%.0f");
                        row_float("Attack Duration (ms)", &Globals::Settings::VoidSpam_Attack_Duration, 50.f, 1000.f, "%.0f");
                        row_float("Target Height", &Globals::Settings::VoidSpam_Target_Height, -20.f, 20.f, "%.1f");
                    }
                    gui.row_checkbox("Bush Hide", &Globals::Settings::BushHide_Enabled);
                    row_keybind("Bush Hide Key", &Globals::Settings::BushHide_Key, &Globals::Settings::BushHide_Mode, KbModeOrder::HoldToggle);
                    if (Globals::Settings::BushHide_Enabled) {
                        row_float("Saved X", &Globals::Settings::BushHide_Saved_X, -2000.f, 2000.f, "%.1f");
                        row_float("Saved Y", &Globals::Settings::BushHide_Saved_Y, -200.f, 500.f, "%.1f");
                        row_float("Saved Z", &Globals::Settings::BushHide_Saved_Z, -2000.f, 2000.f, "%.1f");
                    }
                    ImGui::EndDisabled();
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("TELEPORT", k_auto_height); {
                    if (safe)
                        ImGui::TextDisabled("%s", gui.tr("Disabled by Safe Mode"));
                    ImGui::BeginDisabled(safe);
                    gui.row_checkbox("Teleport To", &Globals::Settings::TeleportTo_Enabled);
                    row_keybind("Teleport Key", &Globals::Settings::TeleportTo_Key, &Globals::Settings::TeleportTo_Mode, KbModeOrder::HoldToggle);
                    if (Globals::Settings::TeleportTo_Enabled) {
                        row_float("Y Offset", &Globals::Settings::TeleportTo_Y_Offset, -10.f, 20.f, "%.1f");
                        row_float("Stick Smoothness", &Globals::Settings::TeleportTo_Speed, 1.f, 100.f, "%.0f");
                    }
                    gui.row_checkbox("Freeze Player", &Globals::Settings::FreezePlayer_Enabled);
                    row_keybind("Freeze Key", &Globals::Settings::FreezePlayer_Key, &Globals::Settings::FreezePlayer_Mode, KbModeOrder::HoldToggle);
                    ImGui::EndDisabled();
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 9: {
                if (!gui.search_index_pass() && !MM2::IsMM2()) {
                    Globals::Settings::MM2_MurderCheck = false;
                    Globals::Settings::MM2_SheriffCheck = false;
                    Globals::Settings::MM2_TeamESP = false;
                    Globals::Settings::MM2_Kill = false;
                    Globals::Settings::MM2_KillAll = false;
                }
                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("MM2 CHECKS", k_auto_height); {
                    gui.row_checkbox("Murder Check", &Globals::Settings::MM2_MurderCheck, "Prefer the murderer.");
                    gui.row_checkbox("Sheriff Check", &Globals::Settings::MM2_SheriffCheck, "Prefer the sheriff.");
                    gui.row_checkbox("Team ESP", &Globals::Settings::MM2_TeamESP, "Color players by MM2 role.");
                } gui.end_group_box();
                gui.grid_col(1);
                gui.grid_box("MM2 ACTIONS", k_auto_height); {
                    gui.row_checkbox("Kill", &Globals::Settings::MM2_Kill, "Kill the current MM2 target.");
                    gui.row_checkbox("Kill All", &Globals::Settings::MM2_KillAll, "Kill every listed player.");
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 10: {
                static std::uint64_t selected_key = 0;
                static std::uint64_t spectate_uid = 0;
                static char player_search[64] = {};

                auto contains_ci = [](const std::string& hay, const char* needle) {
                    if (!needle || !needle[0])
                        return true;
                    std::string h = hay, n = needle;
                    auto lower = [](unsigned char c) { return (char)std::tolower(c); };
                    std::transform(h.begin(), h.end(), h.begin(), lower);
                    std::transform(n.begin(), n.end(), n.begin(), lower);
                    return h.find(n) != std::string::npos;
                };

                const auto snapshot = Globals::Player_Cache.get();
                if (spectate_uid != 0 && !gui.search_index_pass()) {
                    bool still_here = false;
                    if (snapshot) {
                        for (const auto& player : *snapshot) {
                            if (Globals::Entity_Key(player) == spectate_uid || player.UserID == spectate_uid) {
                                still_here = true;
                                break;
                            }
                        }
                    }
                    if (!still_here) {
                        spectate_uid = 0;
                        pl_spectate(0);
                    }
                }

                struct Row {
                    const SDK::Player* player = nullptr;
                    std::uint64_t key = 0;
                    std::uint64_t avatar_uid = 0;
                    bool is_local = false;
                };
                std::vector<Row> rows;
                std::vector<std::uint64_t> avatar_uids;
                bool selected_here = (selected_key == 0);
                if (snapshot) {
                    rows.reserve(snapshot->size());
                    for (const auto& player : *snapshot) {
                        if (player.Name.empty())
                            continue;
                        if (player.UserID & (1ULL << 63))
                            continue;
                        if (player_search[0] &&
                            !contains_ci(player.Name, player_search) &&
                            !contains_ci(player.Display_Name, player_search))
                            continue;
                        const std::uint64_t key = Globals::Entity_Key(player);
                        if (key == 0)
                            continue;
                        Row row{};
                        row.player = &player;
                        row.key = key;
                        row.avatar_uid = (player.UserID && !(player.UserID & (1ULL << 63))) ? player.UserID : 0;
                        row.is_local = player.Local_Player ||
                            (Globals::LocalPlayer.Character.Address &&
                             player.Character.Address == Globals::LocalPlayer.Character.Address);
                        if (row.avatar_uid)
                            avatar_uids.push_back(row.avatar_uid);
                        if (selected_key != 0 && key == selected_key)
                            selected_here = true;
                        rows.push_back(row);
                    }
                }
                if (!selected_here)
                    selected_key = 0;
                if (!avatar_uids.empty()) {
                    AvatarCache::Preload(avatar_uids.data(), (int)avatar_uids.size(), true);
                    AvatarCache::Tick(avatar_uids.data(), (int)avatar_uids.size());
                }

                const SDK::Player* selected = nullptr;
                if (snapshot && selected_key != 0) {
                    for (const auto& player : *snapshot) {
                        if (Globals::Entity_Key(player) == selected_key) {
                            selected = &player;
                            break;
                        }
                    }
                }

                const float s = gui.m_scale;
                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("PLAYERS", k_auto_height); {
                    gui.row_begin();
                    {
                        const float field_w = ImFloor(ImMax(1.f, ImGui::GetContentRegionAvail().x));
                        const float field_h = ImMax(ImGui::GetFrameHeight(), 32.f * s);
                        const float round = 8.f * s;
                        const ImVec2 field_pos = ImGui::GetCursorScreenPos();
                        ImDrawList* field_dl = ImGui::GetWindowDrawList();
                        field_dl->AddRectFilled(field_pos, ImVec2(field_pos.x + field_w, field_pos.y + field_h), gui.frame_inactive.to_im_color(0.9f), round);
                        field_dl->AddRect(field_pos, ImVec2(field_pos.x + field_w, field_pos.y + field_h), gui.border.to_im_color(0.65f), round, 0, 1.f);

                        const float pad_x = 10.f * s;
                        const float text_w = ImFloor(ImMax(1.f, field_w - pad_x * 2.f));
                        ImGui::SetCursorScreenPos(ImVec2(field_pos.x + pad_x, field_pos.y));
                        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.f, 0.f, 0.f, 0.f));
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
                        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, ImMax(0.f, (field_h - ImGui::GetFontSize()) * 0.5f)));
                        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, round);
                        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.f, 0.f));
                        ImGui::BeginChild("##pl_search_host", ImVec2(text_w, field_h), false,
                            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                        ImGui::InputTextEx("##pl_search", "Search player", player_search, IM_ARRAYSIZE(player_search),
                            ImVec2(text_w, field_h), ImGuiInputTextFlags_None, nullptr, nullptr);
                        ImGui::EndChild();
                        ImGui::PopStyleVar(4);
                        ImGui::PopStyleColor(2);
                        ImGui::SetCursorScreenPos(ImVec2(field_pos.x, field_pos.y + field_h + ImGui::GetStyle().ItemSpacing.y));
                    }

                    // Stable height so smooth-scroll doesn't crawl when avail.y flickers.
                    const float list_h = 360.f * s;
                    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f * s, 4.f * s));
                    ImGui::BeginChild("##pl_rows", ImVec2(0.f, list_h), false);
                    if (rows.empty()) {
                        ImGui::TextDisabled("No players nearby");
                    } else {
                            const float row_h = 46.f * s;
                            const float avatar_sz = 28.f * s;
                        for (int i = 0; i < (int)rows.size(); ++i) {
                            const Row& row = rows[(size_t)i];
                            const SDK::Player& player = *row.player;
                            const std::string& label = player.Display_Name.empty() ? player.Name : player.Display_Name;
                            char line[160];
                            if (row.is_local)
                                ImFormatString(line, IM_ARRAYSIZE(line), "%s  (you)", label.c_str());
                            else if (player.KO)
                                ImFormatString(line, IM_ARRAYSIZE(line), "%s  downed  %.0fm", label.c_str(), player.Distance);
                            else
                                ImFormatString(line, IM_ARRAYSIZE(line), "%s  %.0fm", label.c_str(), player.Distance);

                            ImGui::PushID(i);
                            const ImVec2 row_pos = ImGui::GetCursorScreenPos();
                            const float row_w = ImMax(1.f, ImGui::GetContentRegionAvail().x);
                            const bool selected_row = (selected_key == row.key);
                            const bool clicked = ImGui::InvisibleButton("##pl_row", ImVec2(row_w, row_h));
                            const bool hovered = ImGui::IsItemHovered();
                            if (clicked && !row.is_local)
                                selected_key = row.key;

                            ImDrawList* dl = ImGui::GetWindowDrawList();
                            if (selected_row || hovered) {
                                const ImU32 fill = selected_row
                                    ? gui.accent_color.to_im_color(0.28f)
                                    : gui.frame_active.to_im_color(0.55f);
                                dl->AddRectFilled(row_pos, ImVec2(row_pos.x + row_w, row_pos.y + row_h), fill, 10.f * s);
                            }

                            ID3D11ShaderResourceView* avatar = row.avatar_uid ? AvatarCache::Get(row.avatar_uid) : nullptr;
                            const ImVec2 av_min(row_pos.x + 6.f * s, row_pos.y + 6.f * s);
                            const ImVec2 av_max(av_min.x + avatar_sz, av_min.y + avatar_sz);
                            if (avatar)
                                dl->AddImageRounded((ImTextureID)avatar, av_min, av_max, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, avatar_sz * 0.5f);
                            else
                                dl->AddRectFilled(av_min, av_max, gui.frame_inactive.to_im_color(), avatar_sz * 0.5f);

                            dl->AddText(ImVec2(av_max.x + 8.f * s, row_pos.y + 4.f * s), gui.text.to_im_color(), line);
                            const float max_hp = player.MaxHealth > 1.f ? player.MaxHealth : 100.f;
                            const float frac = ImClamp(player.Health / max_hp, 0.f, 1.f);
                            const ImVec2 bar0(av_max.x + 8.f * s, row_pos.y + 26.f * s);
                            const ImVec2 bar1(row_pos.x + row_w - 8.f * s, row_pos.y + 34.f * s);
                            dl->AddRectFilled(bar0, bar1, gui.frame_inactive.to_im_color(), 4.f * s);
                            dl->AddRectFilled(bar0, ImVec2(bar0.x + (bar1.x - bar0.x) * frac, bar1.y), IM_COL32(72, 196, 92, 255), 4.f * s);
                            ImGui::PopID();
                        }
                    }
                    ImGui::EndChild();
                    ImGui::PopStyleVar();
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("ACTIONS", k_auto_height); {
                    if (!selected) {
                        gui.row_begin();
                        ImGui::TextDisabled("Select a player");
                    } else {
                        const bool targeted = Globals::Is_Manual_Target(*selected);
                        const bool whitelisted = Globals::Is_Whitelisted(*selected);
                        const bool spectating = spectate_uid != 0 && spectate_uid == Globals::Entity_Key(*selected);

                        gui.row_begin();
                        ImGui::PushID("pl_actions");
                        if (row_button(targeted ? "Untarget" : "Target", "Manual aim priority for this player.")) {
                            const std::uint64_t key = Globals::Entity_Key(*selected);
                            if (targeted)
                                Globals::Clear_Manual_Target(key);
                            else
                                Globals::Toggle_Manual_Target(key);
                        }
                        // Stable id so Whitelist <-> Unwhitelist label swap doesn't eat the click.
                        ImGui::PushID("wl");
                        if (row_button(whitelisted ? "Unwhitelist" : "Whitelist", "Ignore this player in aim / ESP friend checks."))
                            Globals::Set_Whitelisted(*selected, !whitelisted);
                        ImGui::PopID();
                        if (row_button("Teleport", "Move to this player."))
                            pl_teleport(*selected);
                        if (row_button(spectating ? "Unspectate" : "Spectate", "Attach the camera to this player.")) {
                            if (spectating) {
                                spectate_uid = 0;
                                pl_spectate(0);
                            } else {
                                spectate_uid = Globals::Entity_Key(*selected);
                                pl_spectate(spectate_uid);
                            }
                        }
                        ImGui::PopID();

                        if (spectating && !gui.search_index_pass()) {
                            static float spectate_refresh = 0.f;
                            spectate_refresh += ImGui::GetIO().DeltaTime;
                            if (spectate_refresh >= 0.25f) {
                                spectate_refresh = 0.f;
                                pl_spectate(spectate_uid);
                            }
                        }
                    }
                } gui.end_group_box();

                gui.grid_box("PREVIEW", 280.f); {
                    const ImVec2 avail = ImGui::GetContentRegionAvail();
                    const ImVec2 origin = ImGui::GetCursorScreenPos();
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    if (!selected) {
                        const char* hint = "Select a player";
                        const ImVec2 ts = ImGui::CalcTextSize(hint);
                        dl->AddText(ImVec2(origin.x + (avail.x - ts.x) * 0.5f, origin.y + avail.y * 0.45f),
                            gui.text_disabled.to_im_color(), hint);
                    } else {
                        const std::uint64_t preview_uid =
                            (selected->UserID && !(selected->UserID & (1ULL << 63))) ? selected->UserID : 0;
                        ID3D11ShaderResourceView* full = nullptr;
                        if (preview_uid) {
                            full = AvatarCache::GetFull(preview_uid);
                            if (!full)
                                full = AvatarCache::Get(preview_uid);
                        }
                        const float side = ImMin(avail.x - 8.f * s, avail.y - 8.f * s);
                        const float draw_sz = side * 0.90f;
                        const ImVec2 center(origin.x + avail.x * 0.5f, origin.y + avail.y * 0.5f);
                        if (full) {
                            const float h = draw_sz * 0.5f;
                            dl->AddImage((ImTextureID)full,
                                ImVec2(center.x - h, center.y - h),
                                ImVec2(center.x + h, center.y + h));
                        } else {
                            const char* loading = preview_uid ? "Loading avatar..." : "No avatar";
                            const ImVec2 ts = ImGui::CalcTextSize(loading);
                            dl->AddText(ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f),
                                gui.text_disabled.to_im_color(), loading);
                        }
                    }
                    ImGui::Dummy(ImVec2(avail.x, ImMax(220.f * s, avail.y)));
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 11: {
                // Config tab removed — use the top-bar preset picker instead.
                gui.begin_grid(1);
                gui.grid_col(0);
                gui.grid_box("CONFIG", k_auto_height); {
                    gui.row_begin();
                    ImGui::TextDisabled("%s", gui.tr("Use the config picker at the top of the menu."));
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 12: {
                auto& sh = shader_bg::state();
                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("MENU", k_auto_height); {
                    row_keybind("Menu Key", &Globals::Settings::Menu_Key);
                    gui.row_checkbox("Streamproof", &Globals::Settings::Streamproof, "Hide the overlay from capture.");
                    gui.row_checkbox("VSync", &Globals::Settings::Vsync);
                    gui.row_checkbox("Hide Console", &Globals::Settings::Hide_Console);
                } gui.end_group_box();

                gui.grid_box("PERFORMANCE", k_auto_height); {
                    gui.row_checkbox("FPS Cap", &Globals::Settings::MaxFPS_Enabled);
                    if (Globals::Settings::MaxFPS_Enabled)
                        row_int("Max FPS", &Globals::Settings::MaxFPS_Value, 30, 1000, "%d");
                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("OVERLAY", k_auto_height); {
                    gui.row_checkbox("Watermark", &Globals::Settings::Visualize_Watermark);
                    gui.row_checkbox("Keybinds List", &Globals::Settings::Show_Keybinds_List);
                    {
                        // Dropdown of saved Spotify themes for the main menu wash.
                        static std::vector<std::string> theme_stems;
                        static std::vector<std::string> theme_labels;
                        static std::vector<const char*> theme_items;
                        static int theme_idx = 0;

                        theme_stems = spotify_theme::List();
                        theme_labels.clear();
                        theme_labels.push_back("None");
                        theme_labels.push_back("Live (current track)");
                        for (const std::string& stem : theme_stems)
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
                            for (int i = 0; i < (int)theme_stems.size(); ++i) {
                                if (_stricmp(theme_stems[(size_t)i].c_str(), cur) == 0) {
                                    theme_idx = i + 2;
                                    break;
                                }
                            }
                        }

                        gui.row_begin();
                        if (ImGui::Combo("Themes", &theme_idx, theme_items.data(), (int)theme_items.size())) {
                            if (theme_idx <= 0)
                                Globals::Settings::Spotify_Menu_Theme[0] = '\0';
                            else if (theme_idx == 1)
                                strncpy_s(Globals::Settings::Spotify_Menu_Theme, "live", _TRUNCATE);
                            else {
                                const size_t si = (size_t)(theme_idx - 2);
                                if (si < theme_stems.size())
                                    strncpy_s(Globals::Settings::Spotify_Menu_Theme, theme_stems[si].c_str(), _TRUNCATE);
                            }
                        }
                        gui.info_tooltip("Themes", "Saved art in %APPDATA%\\Module\\spotify_themes or spotify_gif next to the exe. Live follows the current track.");
                    }
                } gui.end_group_box();

                gui.grid_box("EFFECT", 280.f, true); {
                    ImGui::Checkbox("Enabled", &sh.enabled);
                    gui.info_tooltip("Enabled", "Draw the selected theme behind the menu.");
                    ImGui::Checkbox("Blur", &sh.blur_enabled);
                    for (int i = 0; i < shader_bg::count(); ++i) {
                        char label[64];
                        ImFormatString(label, IM_ARRAYSIZE(label), "%s  %s",
                            shader_bg::icon(i), shader_bg::name(i));
                        if (gui.framed_row(label, sh.selected == i && sh.enabled)) {
                            sh.selected = i;
                            sh.enabled = true;
                        }
                    }
                } gui.end_group_box();

                gui.grid_box("TOOLS", k_auto_height); {
                    gui.row_checkbox("Explorer", &Globals::Settings::Explorer);
                    gui.row_checkbox("Lua Executor", &Globals::Settings::Lua_Executor, "Open the script window.");
                    gui.row_checkbox("Player List", &Globals::Settings::Playerlist_Enabled, "Open the floating player list.");
                    gui.row_checkbox("Server Browser", &Globals::Settings::Server_Browser);
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 13: { // Arsenal — sidebar only while in Arsenal
                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("ARSENAL", k_auto_height); {
                    gui.row_checkbox("Fast Fire", &Globals::Settings::Arsenal_FastFire);
                    gui.row_checkbox("No Recoil", &Globals::Settings::Arsenal_NoRecoil);
                    gui.row_checkbox("All Auto", &Globals::Settings::Arsenal_AllAuto);
                    gui.row_checkbox("Infinite Ammo", &Globals::Settings::Arsenal_InfiniteAmmo);
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 14: { // Counter Blox
                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("COUNTER BLOX", k_auto_height); {
                    gui.row_checkbox("No Spread", &Globals::Settings::CB_NoSpread);
                    if (Globals::Settings::CB_NoSpread)
                        row_float("Spread Amount", &Globals::Settings::CB_SpreadAmount, 0.f, 1.f, "%.2f");
                    gui.row_checkbox("Infinite Ammo", &Globals::Settings::CB_InfiniteAmmo);
                    if (Globals::Settings::CB_InfiniteAmmo)
                        row_int("Ammo", &Globals::Settings::CB_AmmoValue, 1, 9999, "%d");
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 15: { // Rivals
                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("RIVALS", k_auto_height); {
                    RivalsSkinUI::DrawUtilityPanel();
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 16: { // Blade Ball
                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("BLADE BALL", k_auto_height); {
                    gui.row_checkbox("Auto Parry", &Globals::BladeBall::AutoParry);
                    if (row_button("Best Settings", "Tune distance, timing, and cooldown from your ping.")) {
                        BladeBall::ApplyBestSettings();
                        Globals::BladeBall::AutoParry = true;
                    }
                    gui.row_checkbox("Clash Mode", &Globals::BladeBall::ClashMode);
                    gui.row_checkbox("Press F", &Globals::BladeBall::PressF);
                    gui.row_checkbox("Predict Timing", &Globals::BladeBall::PredictTiming);
                    gui.row_checkbox("Ball ESP", &Globals::BladeBall::BallEsp, link_color(Globals::BladeBall::BallEspColor));
                    gui.row_checkbox("Parry Range", &Globals::BladeBall::DrawParryRange, link_color(Globals::BladeBall::ParryRangeColor));
                    row_float("Parry Distance", &Globals::BladeBall::ParryDistance, 1.f, 80.f, "%.1f");
                    row_float("Min Ball Speed", &Globals::BladeBall::MinBallSpeed, 1.f, 80.f, "%.1f");
                    row_float("Timing", &Globals::BladeBall::ParryTimingMs, 80.f, 420.f, "%.0f ms");
                    row_float("Cooldown", &Globals::BladeBall::ParryCooldownMs, 1.f, 200.f, "%.0f ms");
                } gui.end_group_box();
                gui.end_grid();
            } break;

            case 17: { // Bloxstrike
                gui.begin_grid(2);
                gui.grid_col(0);
                gui.grid_box("BLOXSTRIKE", k_auto_height); {
                    gui.row_checkbox("Bloxstrike Skins", &Globals::Settings::Bloxstrike_Skin_Changer, "Equip the gun, then apply a skin.");
                    if (Globals::Settings::Bloxstrike_Skin_Changer) {
                        static std::vector<std::string> weps, skins, wears;
                        static char wep_search[64] = {};
                        Bloxstrike::Get_Weapons(weps);
                        gui.row_begin();
                        ImGui::InputTextWithHint("##bs_search", "Search weapon", wep_search, sizeof(wep_search));
                        if (Globals::Settings::Bloxstrike_Weapon < 0 || Globals::Settings::Bloxstrike_Weapon >= (int)weps.size())
                            Globals::Settings::Bloxstrike_Weapon = 0;
                        const char* wep_preview = weps.empty() ? "None" : weps[(size_t)Globals::Settings::Bloxstrike_Weapon].c_str();
                        gui.row_begin();
                        if (ImGui::BeginCombo("Weapon", wep_preview)) {
                            for (int i = 0; i < (int)weps.size(); ++i) {
                                if (wep_search[0]) {
                                    std::string a = weps[(size_t)i], b = wep_search;
                                    std::transform(a.begin(), a.end(), a.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                                    std::transform(b.begin(), b.end(), b.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                                    if (a.find(b) == std::string::npos)
                                        continue;
                                }
                                if (ImGui::Selectable(weps[(size_t)i].c_str(), i == Globals::Settings::Bloxstrike_Weapon)) {
                                    Globals::Settings::Bloxstrike_Weapon = i;
                                    Globals::Settings::Bloxstrike_Skin = 0;
                                    Globals::Settings::Bloxstrike_Wear = 0;
                                }
                            }
                            ImGui::EndCombo();
                        }
                        const std::string wep_name = weps.empty() ? std::string() : weps[(size_t)Globals::Settings::Bloxstrike_Weapon];
                        Bloxstrike::Get_Skins(wep_name, skins);
                        if (Globals::Settings::Bloxstrike_Skin < 0 || Globals::Settings::Bloxstrike_Skin >= (int)skins.size())
                            Globals::Settings::Bloxstrike_Skin = 0;
                        const char* skin_preview = skins.empty() ? "None" : skins[(size_t)Globals::Settings::Bloxstrike_Skin].c_str();
                        gui.row_begin();
                        if (ImGui::BeginCombo("Skin", skin_preview)) {
                            for (int i = 0; i < (int)skins.size(); ++i) {
                                if (ImGui::Selectable(skins[(size_t)i].c_str(), i == Globals::Settings::Bloxstrike_Skin)) {
                                    Globals::Settings::Bloxstrike_Skin = i;
                                    Globals::Settings::Bloxstrike_Wear = 0;
                                }
                            }
                            ImGui::EndCombo();
                        }
                        const std::string skin_name = skins.empty() ? std::string() : skins[(size_t)Globals::Settings::Bloxstrike_Skin];
                        Bloxstrike::Get_Wears(wep_name, skin_name, wears);
                        if (Globals::Settings::Bloxstrike_Wear < 0 || Globals::Settings::Bloxstrike_Wear >= (int)wears.size())
                            Globals::Settings::Bloxstrike_Wear = 0;
                        const char* wear_preview = wears.empty() ? "Factory New" : wears[(size_t)Globals::Settings::Bloxstrike_Wear].c_str();
                        gui.row_begin();
                        if (ImGui::BeginCombo("Wear", wear_preview)) {
                            for (int i = 0; i < (int)wears.size(); ++i) {
                                if (ImGui::Selectable(wears[(size_t)i].c_str(), i == Globals::Settings::Bloxstrike_Wear))
                                    Globals::Settings::Bloxstrike_Wear = i;
                            }
                            ImGui::EndCombo();
                        }
                        if (row_button("Apply Skins", "Paint the selected skin onto your current viewmodel."))
                            Bloxstrike::Request_Apply();
                        if (row_button("Reapply Skins", "Force re-apply after switching guns or rounds."))
                            Bloxstrike::Request_Reapply();
                        if (row_button("Rescan Skins", "Reload weapon and skin lists from the game."))
                            Bloxstrike::Request_Rescan();
                    }
                } gui.end_group_box();
                gui.end_grid();
            } break;

            default:
                break;
            }

            gui.search_scope_end();
            };
