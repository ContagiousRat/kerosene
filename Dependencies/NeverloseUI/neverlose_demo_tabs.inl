// Restored Neverlose demo tab bodies (pre Module-pages port).
// Static demo state only — same role as the previous inline switch in main.cpp.

            const auto draw_tab = [&](int tab) {
            static const char* tab_names[] = { "Rage", "Legit", "Visuals", "Players", "World", "Miscellaneous", "Modules" };
            gui.search_scope_begin(tab, tab >= 0 && tab < IM_ARRAYSIZE(tab_names) ? tab_names[tab] : "");
            switch ( tab ) {

            case 0: {

                gui.begin_grid(2);

                gui.grid_col(0);
                gui.grid_box("MAIN", k_auto_height); {

                    gui.row_checkbox( "Enabled", &bools[0] );
                    gui.row_checkbox("Silent Aim", &bools[1]);
                    gui.row_checkbox("Automatic Fire", &bools[2]);
                    gui.row_checkbox("Aim Through Walls", &bools[3]);
                    gui.row_begin(); SliderInt("Field Of View", &ints[0], 0, 180);
                    gui.info_tooltip("Field Of View", "Adjust the field of view in degrees.");

                } gui.end_group_box( );

                gui.grid_box("SELECTION", k_auto_height); {

                    for (int i = 1; i < 7; ++i)
                        gui.row_checkbox(std::to_string(i).c_str(), &bools[i]);

                } gui.end_group_box();

                gui.grid_col(1);
                gui.grid_box("OTHER", k_auto_height); {

                    for ( int i = 1; i < 7; ++i )
                        gui.row_checkbox( std::to_string( i ).c_str( ), &bools[ i ] );

                } gui.end_group_box( );

                gui.grid_box("ANTI-AIM", k_auto_height); {

                    gui.row_checkbox("Enabled", &bools[15]);

                    auto sub_menu_content = [&] {
                        gui.popup_section_begin("sec1", true); {
                            ImGui::Checkbox("Checkbox", &bools[20]);
                            gui.info_tooltip("Checkbox", "Click to enable or disable this option.");
                            ImGui::Combo("Combo", &combo, items.data(), (int)items.size());
                            gui.info_tooltip("Combo", "Select one item from the list.");
                            static bool multi_selected[4] = { false, false, false, false };
                            ImGui::MultiCombo("Multi", multi_selected, items.data(), static_cast<int>(items.size()));
                            gui.info_tooltip("Multi", "Select one or more items. Click a selected item again to remove it.");
                        } gui.popup_section_end();

                        gui.popup_section_begin("sec2", true); {
                            ImGui::Checkbox(ICON_FA_RUNNING "Checkbox", &bools[21]);
                            gui.info_tooltip("Checkbox", "Click to enable or disable this option.");
                            ImGui::Checkbox(ICON_FA_AWARD "Checkbox", &bools[22]);
                            gui.info_tooltip("Info", "Hello, this is info box!");
                            ImGui::Checkbox("Checkbox", &bools[23]);
                            gui.info_tooltip("Checkbox", "Click to enable or disable this option.");
                            ImGui::SliderInt("Slider", &ints[0], 0, 100, "%d");
                            gui.info_tooltip("Slider", "Drag the bar to adjust the value from 0 to 100.");
                        } gui.popup_section_end();
                    };

                    if ( gui.row_popup( "Pitch" ) )          { sub_menu_content(); gui.popup_end(); }
                    if ( gui.row_popup( "Yaw" ) )            { sub_menu_content(); gui.popup_end(); }
                    if ( gui.row_popup( "Freestanding" ) )   { sub_menu_content(); gui.popup_end(); }
                    if ( gui.row_popup( "Mouse Override" ) ) { sub_menu_content(); gui.popup_end(); }

                } gui.end_group_box( );

                gui.end_grid();
            }
            break;

            case 1: {

                static color_value kill_col   { ImVec4( 0.96f, 0.22f, 0.30f, 1.f ) };
                static color_value extra_col  { ImVec4( 1.00f, 0.22f, 0.30f, 1.f ), ImVec4( 1.00f, 0.58f, 0.66f, 1.f ), true };
                static color_value glow_col   { ImVec4( 0.32f, 0.49f, 0.99f, 1.f ) };
                static color_value thunder_col{ ImVec4( 0.66f, 0.80f, 1.00f, 1.f ) };
                static color_value rain_col   { ImVec4( 0.86f, 0.91f, 1.00f, 1.f ) };
                static color_value snow_col   { ImVec4( 0.95f, 0.95f, 0.97f, 1.f ) };
                static color_value layout_cols[ 5 ] = {
                    { ImVec4( 0.08f, 0.08f, 0.08f, 1.f ) }, { ImVec4( 0.00f, 0.00f, 0.00f, 1.f ) },
                    { ImVec4( 0.16f, 0.17f, 0.21f, 1.f ) }, { ImVec4( 0.32f, 0.49f, 0.99f, 1.f ) },
                    { ImVec4( 0.55f, 0.56f, 0.60f, 1.f ) } };
                static int spread_force = 20, device_speed = 45;
                static bool traj = false;

                gui.begin_grid(2);

                gui.grid_col(0);
                gui.grid_box("GENERAL", k_auto_height); {
                    gui.row_checkbox( "Kill Effect", &bools[ 30 ], &kill_col );
                    if ( gui.row_popup( "Extra" ) ) {
                        gui.popup_section_begin( "glow_fx", false ); {
                            gui.color_picker( "##extra", &extra_col );
                        } gui.popup_section_end( );
                        gui.popup_end( );
                    }
                    gui.row_begin( );
                    gui.color_picker( "##glow", &glow_col );
                    ImGui::Checkbox( "Glow", &bools[ 31 ] );
                    gui.row_begin( );
                    ImGui::SliderInt( "Spread Force", &spread_force, 0, 100 );
                    gui.row_begin( );
                    ImGui::SliderInt( "Device Speed", &device_speed, 0, 100 );
                    gui.row_checkbox( "Name", &bools[ 37 ] );
                    if ( gui.row_popup( "Trajectory" ) ) {
                        gui.popup_section_begin( "traj_fx", false ); {
                            ImGui::TextDisabled( "Trajectory options" );
                        } gui.popup_section_end( );
                        gui.popup_end( );
                    }
                    ImGui::Checkbox( "Grenade Trajectory", &traj );
                    if ( gui.row_popup( "Weather" ) ) {
                        gui.popup_section_begin( "wx_a", true ); {
                            ImGui::Checkbox( ICON_FA_WIND " Wind", &bools[ 32 ] );
                            ImGui::Checkbox( ICON_FA_TINT " Model Wetness", &bools[ 33 ] );
                        } gui.popup_section_end( );
                        gui.popup_section_begin( "wx_b", true ); {
                            gui.color_picker( "##thunder_l", &thunder_col );
                            ImGui::Checkbox( ICON_FA_BOLT " Thunder", &bools[ 34 ] );
                            gui.color_picker( "##rain_l", &rain_col );
                            ImGui::Checkbox( ICON_FA_CLOUD_SHOWERS " Rain", &bools[ 35 ] );
                            gui.color_picker( "##snow_l", &snow_col );
                            ImGui::Checkbox( ICON_FA_SNOWFLAKE " Snow", &bools[ 36 ] );
                        } gui.popup_section_end( );
                        gui.popup_end( );
                    }
                } gui.end_group_box( );

                gui.grid_col(1);
                gui.grid_box("COLORS", k_auto_height); {
                    for ( int i = 0; i < 5; ++i ) {
                        ImGui::PushID( i );
                        gui.row_begin( );
                        gui.color_picker( "##lc", &layout_cols[ i ] );
                        ImGui::TextUnformatted( i == 0 ? "Layout" : i == 1 ? "Background" : i == 2 ? "Border" : i == 3 ? "Accent" : "Text" );
                        ImGui::PopID( );
                    }
                } gui.end_group_box( );

                gui.end_grid();
            }
            break;

            case 3: { // Visuals -> Players (Neverlose ESP layout)
                static int  side = 0; // 0 enemies, 1 friends
                static bool enemy_on = false, offscreen = false, sounds = false, kill_fx = false, glow_on = false;
                static color_value off_col  { ImVec4( 1.00f, 1.00f, 1.00f, 1.f ) };
                static color_value snd_col  { ImVec4( 1.00f, 0.29f, 0.47f, 1.f ) };
                static color_value kill_col2{ ImVec4( 0.96f, 0.22f, 0.30f, 1.f ) };
                static color_value glow_col2{ ImVec4( 0.72f, 0.73f, 0.98f, 1.f ) };
                static color_value model_col{ ImVec4( 0.45f, 0.45f, 0.95f, 1.f ) };
                static color_value walls_col{ ImVec4( 0.36f, 0.90f, 0.90f, 1.f ) };
                static color_value shot_col { ImVec4( 0.80f, 0.86f, 0.86f, 1.f ) };
                static color_value hist_col { ImVec4( 0.85f, 0.85f, 0.87f, 1.f ) };
                static color_value rag_col  { ImVec4( 0.69f, 0.66f, 0.85f, 1.f ) };
                static int model_mode = 0, walls_mode = 0, shot_mode = 0, hist_mode = 0, rag_mode = 0;
                const char* model_modes[] = { "Disabled", "Flat", "Glow", "Chams" };

                const char* seg_icons[]  = { ICON_FA_USER, ICON_FA_USER_MINUS, ICON_FA_LIST_ALT };
                const char* seg_labels[] = { "Enemies", "Friends", "ESP Items" };
                const ImVec2 content_min = ImGui::GetCursorScreenPos( );
                const float  content_w   = ImGui::GetContentRegionAvail( ).x;
                static bool esp_open = false;
                int seg_active = side;
                const int seg_clicked = gui.icon_tabs( "##players_side", seg_icons, seg_labels,
                                                       IM_ARRAYSIZE( seg_icons ), &seg_active,
                                                       content_min + ImVec2( content_w, 0.f ), ICON_FA_EXPAND_ALT,
                                                       esp_open ? 2 : -1 );
                if ( seg_clicked == 0 || seg_clicked == 1 )
                    side = seg_clicked;

                gui.begin_grid( 2 );

                gui.grid_col( 0 );
                gui.grid_box( "ENEMY", k_auto_height ); {
                    gui.row_checkbox( "Enabled", &enemy_on );
                    gui.row_checkbox( "Offscreen Arrow", &offscreen, &off_col );
                    gui.row_checkbox( "Sounds", &sounds, &snd_col );
                } gui.end_group_box( );

                gui.grid_box( "ENEMY MODEL", k_auto_height ); {
                    gui.row_combo( "Player",       &model_col, &model_mode, model_modes, IM_ARRAYSIZE( model_modes ) );
                    gui.row_combo( "Behind Walls", &walls_col, &walls_mode, model_modes, IM_ARRAYSIZE( model_modes ) );
                    gui.row_combo( "On Shot",      &shot_col,  &shot_mode,  model_modes, IM_ARRAYSIZE( model_modes ) );
                    gui.row_combo( "History",      &hist_col,  &hist_mode,  model_modes, IM_ARRAYSIZE( model_modes ) );
                    gui.row_combo( "Ragdolls",     &rag_col,   &rag_mode,   model_modes, IM_ARRAYSIZE( model_modes ) );
                    gui.row_checkbox( "Kill Effect", &kill_fx, &kill_col2 );
                    gui.row_checkbox( "Glow", &glow_on, &glow_col2 );
                } gui.end_group_box( );

                gui.grid_col( 1 );
                const float  esp_w   = gui.grid_width( );
                const ImVec2 esp_min = ImGui::GetCursorScreenPos( );
                gui.end_grid( );

                { // ESP Items card — rises from bottom handle / header list button
                    static bool main_items[ 2 ][ 6 ]   = {};
                    static bool flag_items[ 2 ][ 15 ]  = {};
                    static bool weapon_items[ 2 ][ 6 ] = {};
                    static bool aim_items[ 2 ][ 2 ]    = {};
                    const char* main_labels[]   = { "Bounding Box", "Name", "Distance", "Health Bar", "Ammo Bar", "Skeleton" };
                    const char* flag_labels[]   = { "Unarmored", "Defuser", "Blind", "Scoped", "Reload", "Immunity",
                                                    "Slowed", "Vulnerable", "Bomb", "Hostage", "Defuse", "Pin Pulled",
                                                    "Money", "Order Priority", "Delay" };
                    const char* weapon_labels[] = { "Text", "Icon", "Readiness Bar", "Bomb", "Defuser", "Taser" };
                    const char* aim_labels[]    = { "Hit Chance", "Hitboxes" };

                    const float content_h = ImGui::GetWindowHeight( ) - ( content_min.y - ImGui::GetWindowPos( ).y );
                    const ImVec2 handle_size( 46.f * s, 18.f * s );
                    const ImVec2 handle_pos( IM_ROUND( esp_min.x + ( esp_w - handle_size.x ) * 0.5f ),
                                             IM_ROUND( content_min.y + content_h - handle_size.y ) );
                    ImGui::SetCursorScreenPos( handle_pos );
                    const ImGuiID handle_id = ImGui::GetID( "##esp_handle" );
                    const bool handle_clicked = ImGui::InvisibleButton( "##esp_handle", handle_size );
                    gui.chevron_handle( handle_id, handle_pos, handle_size, esp_open );

                    bool esp_wants = false;
                    const float esp_anim = gui.popup_animation( "##esp_items", seg_clicked == 2 || handle_clicked, esp_wants );
                    if ( gui.begin_popup_card_at( "##esp_items", esp_wants, esp_anim,
                                                  ImVec2( esp_min.x, content_min.y + 34.f * s ),
                                                  ImVec2( 0.f, 0.f ), esp_w / s, 12.f ) ) {
                        ImGui::PushID( side );
                        ImFont* bold = ImGui::GetIO( ).Fonts->Fonts[ 4 ];
                        ImGui::PushFont( bold );
                        ImGui::TextUnformatted( gui.tr( "ESP Items" ) );
                        ImGui::PopFont( );
                        {
                            ImGui::Dummy( ImVec2( 0.f, 5.f * s ) );
                            const ImVec2 sp = ImGui::GetCursorScreenPos( );
                            const float  lw = ImGui::GetContentRegionAvail( ).x;
                            ImGui::GetWindowDrawList( )->AddLine( sp, sp + ImVec2( lw, 0.f ),
                                gui.popup_border.to_im_color( 0.55f ), 1.f * s );
                            ImGui::Dummy( ImVec2( lw, 11.f * s ) );
                        }

                        auto esp_section = [ & ]( const char* id, const char* title, const char* const* labels,
                                                  bool* values, int count ) {
                            gui.popup_section_begin( id, true, 10.f ); {
                                ImGui::PushStyleColor( ImGuiCol_Text, gui.text.to_vec4( 1.f, false ) );
                                ImGui::TextUnformatted( gui.tr( title ) );
                                ImGui::PopStyleColor( );
                                ImGui::Dummy( ImVec2( 0.f, 12.f * s ) );
                                gui.chips( id, labels, values, count );
                            } gui.popup_section_end( );
                        };

                        esp_section( "##esp_main",   "Main",   main_labels,   main_items[ side ],   IM_ARRAYSIZE( main_labels ) );
                        esp_section( "##esp_flags",  "Flags",  flag_labels,   flag_items[ side ],   IM_ARRAYSIZE( flag_labels ) );
                        esp_section( "##esp_weapon", "Weapon", weapon_labels, weapon_items[ side ], IM_ARRAYSIZE( weapon_labels ) );
                        esp_section( "##esp_aim",    "Aimbot", aim_labels,    aim_items[ side ],    IM_ARRAYSIZE( aim_labels ) );

                        ImGui::PopID( );
                        gui.end_popup_card( );
                    }

                    esp_open = ImGui::IsPopupOpen( ImGui::GetID( "##esp_items" ), ImGuiPopupFlags_None );
                }

                break;
            }

            case 4: { // Visuals -> World (Neverlose layout)
                static int  unlock_spec = 0, visual_recoil = 0, radar = 0, scope_overlay = 0;
                static bool inacc = false, prox_warn = false, traj_on = false, traj_death = false;
                static int  traj_style = 0, traj_alpha = 80;
                static color_value inacc_col{ ImVec4( 0.62f, 0.64f, 0.70f, 1.f ) };
                const char* select_items[]  = { "Select", "Always", "In Air", "On Key" };
                const char* overlay_items[] = { "Default", "Classic", "Minimal" };
                const char* traj_styles[]   = { "Line", "Dots", "Arrows" };

                // Shared body for Smoke / Molotov / Flash gear popups.
                auto world_popup = [ & ] {
                    static bool p_enabled = false, p_outline = false;
                    static int  p_style = 0;
                    static int  p_size = 45;
                    const char* p_styles[] = { "Default", "Filled", "Outlined" };
                    gui.popup_section_begin( "wp", true ); {
                        ImGui::Checkbox( "Enabled", &p_enabled );
                        ImGui::Checkbox( "Outline", &p_outline );
                    } gui.popup_section_end( );
                    gui.popup_section_begin( "wp2", false ); {
                        ImGui::Combo( "Style", &p_style, p_styles, IM_ARRAYSIZE( p_styles ) );
                        ImGui::SliderInt( "Size", &p_size, 0, 100 );
                    } gui.popup_section_end( );
                };

                gui.begin_grid( 2 );

                gui.grid_col( 0 );
                gui.grid_box( "MAIN", k_auto_height ); {
                    gui.row_begin( );
                    ImGui::Combo( "Unlock Spectator", &unlock_spec, select_items, IM_ARRAYSIZE( select_items ) );
                    gui.row_begin( );
                    ImGui::Combo( "Visual Recoil", &visual_recoil, select_items, IM_ARRAYSIZE( select_items ) );
                    gui.row_begin( );
                    ImGui::Combo( "Radar", &radar, select_items, IM_ARRAYSIZE( select_items ) );
                    gui.row_begin( );
                    ImGui::Combo( "Scope Overlay", &scope_overlay, overlay_items, IM_ARRAYSIZE( overlay_items ) );
                    gui.row_checkbox( "Inaccuracy Overlay", &inacc, &inacc_col );
                    gui.row_checkbox( "Proximity Warning", &prox_warn );
                    if ( gui.row_popup( "Smoke" ) ) { world_popup( ); gui.popup_end( ); }
                    if ( gui.row_popup( "Molotov" ) ) { world_popup( ); gui.popup_end( ); }
                    if ( gui.row_popup( "Flash" ) ) { world_popup( ); gui.popup_end( ); }
                } gui.end_group_box( );

                gui.grid_col( 1 );
                gui.grid_box( "OTHER", k_auto_height ); {
                    gui.row_checkbox( "Grenade Trajectory", &traj_on );
                    if ( gui.row_popup( "Trajectory" ) ) {
                        gui.popup_section_begin( "traj_w", false ); {
                            ImGui::Combo( "Style", &traj_style, traj_styles, IM_ARRAYSIZE( traj_styles ) );
                            ImGui::SliderInt( "Alpha", &traj_alpha, 0, 100 );
                            ImGui::Checkbox( "Show On Death", &traj_death );
                        } gui.popup_section_end( );
                        gui.popup_end( );
                    }
                    ambience_open |= gui.row_sub_menu( "Ambience", "Per-map lighting and weather." );
                } gui.end_group_box( );

                gui.end_grid( );
            }
            break;

            case 5: { // Miscellaneous
                gui.begin_grid( 2 );
                gui.grid_col( 0 );
                gui.grid_box( "MISC", k_auto_height ); {
                    for ( int i = 40; i < 46; ++i )
                        gui.row_checkbox( ( std::string( "Option " ) + std::to_string( i - 39 ) ).c_str( ), &bools[ i ] );
                } gui.end_group_box( );
                gui.grid_col( 1 );
                gui.grid_box( "OTHER", k_auto_height ); {
                    gui.row_begin( ); SliderInt( "Value", &ints[ 1 ], 0, 100 );
                } gui.end_group_box( );
                gui.end_grid( );
            }
            break;

            case 6: { // Visuals -> Modules (Neverlose shader page layout)
                auto& sh = shader_bg::state( );
                // Force off on first visit so nothing boots enabled.
                static bool modules_defaults_applied = false;
                if ( !modules_defaults_applied ) {
                    sh.enabled = false;
                    sh.blur_enabled = false;
                    modules_defaults_applied = true;
                }

                gui.begin_grid( 2 );
                gui.grid_col( 0 );
                gui.grid_box( "MODULES", k_auto_height ); {
                    ImGui::Checkbox( "Enabled", &sh.enabled );
                    gui.info_tooltip( "Enabled", "Draw the selected module effect behind the menu's panels." );

                    gui.row_begin( );
                    const float blur_label_w = ImGui::CalcTextSize( gui.tr( "Blur Intensity" ) ).x / gui.m_scale;
                    if ( gui.row_options_begin( "##module_blur_settings", ImMax( 240.f, blur_label_w + 128.f ) ) ) {
                        int intensity = ( int )IM_ROUND( sh.blur_intensity );
                        if ( ImGui::SliderInt( "Blur Intensity", &intensity, 0, 30, "%d px" ) )
                            sh.blur_intensity = ( float )intensity;
                        gui.row_options_end( );
                    }
                    ImGui::Checkbox( "Blur On Module", &sh.blur_enabled );
                    gui.info_tooltip( "Blur On Module", "Blur the selected effect behind the menu." );
                } gui.end_group_box( );

                gui.grid_col( 1 );
                const float saved_spacing = gui.row_spacing;
                const float saved_padding = gui.box_pad_y;
                gui.row_spacing = 3.f;
                gui.box_pad_y = 6.f;
                gui.grid_box( "EFFECT", 0.f, true ); {
                    for ( int i = 0; i < shader_bg::count( ); ++i ) {
                        char label[ 64 ];
                        ImFormatString( label, IM_ARRAYSIZE( label ), "%s  %s",
                            shader_bg::icon( i ), shader_bg::name( i ) );
                        if ( gui.framed_row( label, sh.selected == i ) )
                            sh.selected = i;
                    }
                } gui.end_group_box( );
                gui.row_spacing = saved_spacing;
                gui.box_pad_y = saved_padding;

                gui.end_grid( );
                break;
            }
            }
            gui.search_scope_end();
            };
