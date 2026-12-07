#include "gui.h"
#include "gui_colors.h"
#include "Globals.hxx"
#include "Core/Graphics/Graphics.h"
#include "app/Settings.h"
#include "Core/WebAuth/skStr.h"
#include "Core/Features/PlayerList/AvatarCache.h"
#include <Windows.h>
#include <d3d11.h>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cmath>
#include <ctime>
#include <string>

namespace {


#pragma optimize("", off)

    bool gui_key_awaiting = false;
    bool gui_key_prev[0x100] = {};
    bool watermark_settings_open = false;

    const char* Gui_Key_Name(int vk)
    {
        static char buf[96];
        const std::string name = ui::key_name(vk);
        std::snprintf(buf, sizeof(buf), "%s", name.c_str());
        return buf;
    }

    void Push_Button_Theme(bool active)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetColorU32(
            active ? ui::colors::button::background_light : ui::colors::button::background));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetColorU32(ui::colors::button::background_light));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetColorU32(ui::colors::button::background));
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(active ? ui::colors::main : ui::colors::text));
        ImGui::PushStyleColor(ImGuiCol_Border, ImGui::GetColorU32(ui::colors::button::outline_background));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.f);
    }

    void Pop_Button_Theme()
    {
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(2);
    }

    void Draw_Gear_Icon(ImDrawList* draw, ImVec2 center, float radius, ImU32 col, float thickness = 2.f)
    {
        const float Pi = 3.14159265358979f;
        draw->AddCircle(center, radius, col, 0, thickness);
        draw->AddCircle(center, radius * 0.62f, col, 0, thickness);
        for (int i = 0; i < 8; ++i)
        {
            const float a = i * (2.f * Pi / 8.f) + Pi / 16.f;
            draw->AddLine(
                ImVec2(center.x + cosf(a) * radius * 0.64f, center.y + sinf(a) * radius * 0.64f),
                ImVec2(center.x + cosf(a) * radius, center.y + sinf(a) * radius),
                col, thickness);
        }
    }

    void Snapshot_Keys(bool* prev)
    {
        for (int vk = 0; vk < 0x100; ++vk)
        {
            if (vk >= 0x01 && vk <= 0xA5)
                prev[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
            else
                prev[vk] = false;
        }
    }

    void Gui_Begin_Key_Await()
    {
        gui_key_awaiting = true;
        Snapshot_Keys(gui_key_prev);
    }

    void Gui_Update_Key_Input()
    {
        if (!gui_key_awaiting)
            return;

        for (int vk = 0x01; vk <= 0xA5; ++vk)
        {
            const bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
            if (down && !gui_key_prev[vk])
            {
                if (vk == VK_ESCAPE)
                {
                    gui_key_awaiting = false;
                    return;
                }
                Globals::Settings::Menu_Key = vk;
                gui_key_awaiting = false;
                return;
            }
            gui_key_prev[vk] = down;
        }
    }

}

void ui::tabs::settings(const TabCategory tab)
{
    if (tab.name == XS("Settings").c_str())
    {
        static int settings_h = 500;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
        ui::draw_tab_toolbar(nullptr, 0, nullptr);
        Globals::Settings::DisplayFPS_Enabled = false;
        Cheat::g_Settings.lua.executor = false;

        constexpr ImGuiColorEditFlags ThemePickerFlags =
            ImGuiColorEditFlags_NoSidePreview |
            ImGuiColorEditFlags_AlphaBar |
            ImGuiColorEditFlags_NoInputs |
            ImGuiColorEditFlags_NoLabel |
            ImGuiColorEditFlags_NoDragDrop;

        auto theme_color_row = [&](const char* label, float* col)
        {
            ImGui::PushID(label);
            const float sw = 28.f;
            const float sh = 14.f;
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ui::same_line_right(sw, sh);
            const ImVec4 shown(col[0], col[1], col[2], col[3]);
            if (ImGui::ColorButton(XS("##sw").c_str(), shown,
                    ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_AlphaPreview,
                    ImVec2(sw, sh)))
                ImGui::OpenPopup(XS("##pick").c_str());
            if (ImGui::BeginPopup(XS("##pick").c_str()))
            {
                if (ImGui::ColorPicker4(XS("##p").c_str(), col, ImGuiColorEditFlags_AlphaBar))
                {
                    Globals::Settings::UI_Theme = 8;
                    ui::ApplyCustomTheme(
                        Globals::Settings::UI_Accent,
                        Globals::Settings::UI_Background,
                        Globals::Settings::UI_Panel);
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        };

        static int overlay_h = 280;
        static int appearance_h = 260;
        static int system_h = 260;

        if (ui::begin_child_left(XS("overlay").c_str(), overlay_h, XS("settings_overlay").c_str()))
        {
            if (ui::feature_matches(XS("streamproof").c_str()) || ui::feature_matches(XS("stream").c_str()))
            {
                ImGui::Checkbox(XS("streamproof").c_str(), &Globals::Settings::Streamproof);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("hides the overlay from screen capture / Discord / OBS").c_str());
            }

            if (ui::feature_matches(XS("vsync").c_str()))
            {
                ImGui::Checkbox(XS("vsync").c_str(), &Globals::Settings::Vsync);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("caps overlay to monitor refresh when idle\nauto-off while ESP / menu needs smooth frames").c_str());
            }

            if (ui::feature_matches(XS("anti afk").c_str()) || ui::feature_matches(XS("afk").c_str()))
            {
                ImGui::Checkbox(XS("anti afk").c_str(), &Globals::Settings::AntiAFK_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("extends PartyPlayerInactivityTimeout + disables timeout disconnect").c_str());
            }

            ui::section_divider();

            if (ui::feature_matches(XS("watermark").c_str()))
            {
                ImGui::Checkbox(XS("watermark").c_str(), &Globals::Settings::Visualize_Watermark);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("title - fps — drag to move while the menu is open").c_str());
            }

            if (ui::feature_matches(XS("logo").c_str()) || ui::feature_matches(XS("text").c_str()))
            {
                if (ImGui::Checkbox(XS("Logo").c_str(), &Globals::Settings::Logo_Enabled))
                {
                    // Turning logo on auto-enables the overlay text once.
                    if (Globals::Settings::Logo_Enabled)
                        Globals::Settings::Logo_Text_Enabled = true;
                }
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("shows the Module logo on screen while Roblox is focused\nuses assets\\logo.png — drag to move with menu open").c_str());
                if (Globals::Settings::Logo_Enabled)
                {
                    ImGui::Checkbox(XS("Text").c_str(), &Globals::Settings::Logo_Text_Enabled);
                    if (ImGui::IsItemHovered())
                        ui::tooltip(XS("draw editable text under the logo").c_str());
                    if (Globals::Settings::Logo_Text_Enabled)
                    {
                        if (!Globals::Settings::Logo_Text[0])
                            std::memcpy(Globals::Settings::Logo_Text, "/modulewtf", sizeof("/modulewtf"));
                        ImGui::SetNextItemWidth(-1.f);
                        ImGui::InputText(XS("##logo_text").c_str(), Globals::Settings::Logo_Text,
                            sizeof(Globals::Settings::Logo_Text));
                    }
                    ImGui::Checkbox(XS("spinning logo").c_str(), &Globals::Settings::Logo_Spinning);
                    if (ImGui::IsItemHovered())
                        ui::tooltip(XS("3D turntable of the preloaded logo").c_str());
                    ImGui::SliderFloat(XS("logo size").c_str(), &Globals::Settings::Logo_Size, 32.f, 320.f, XS("%.0f").c_str());
                    ImGui::SliderFloat(XS("logo opacity").c_str(), &Globals::Settings::Logo_Opacity, 0.1f, 1.f, XS("%.2f").c_str());
                    if (Globals::Settings::Logo_X >= 0.f)
                        ImGui::SliderFloat(XS("logo x").c_str(), &Globals::Settings::Logo_X, 0.f, 2000.f, XS("%.0f").c_str());
                    if (Globals::Settings::Logo_Y >= 0.f)
                        ImGui::SliderFloat(XS("logo y").c_str(), &Globals::Settings::Logo_Y, 0.f, 1200.f, XS("%.0f").c_str());
                }
            }

            if (ui::feature_matches(XS("show keybinds").c_str()) || ui::feature_matches(XS("keybind").c_str()))
            {
                ImGui::Checkbox(XS("show keybinds").c_str(), &Globals::Settings::Show_Keybinds_List);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("overlay listing bound features and their live state").c_str());
            }

            if (ui::feature_matches(XS("features list").c_str()) || ui::feature_matches(XS("feature list").c_str()))
            {
                ImGui::Checkbox(XS("features list").c_str(), &Globals::Settings::Show_Features_List);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("overlay of features that are currently enabled").c_str());
            }

            if (ui::feature_matches(XS("spotify").c_str()))
            {
                ImGui::Checkbox(XS("spotify overlay").c_str(), &Globals::Settings::Spotify_Overlay);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("now-playing panel — drag to move while the menu is open").c_str());
            }

            ui::section_divider();

            ImGui::Checkbox(XS("explorer").c_str(), &Globals::Settings::Explorer);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("datamodel hierarchy explorer (maple)").c_str());

            Globals::Settings::Explorer_Pinned = false;

            ImGui::Checkbox(XS("server browser").c_str(), &Globals::Settings::Server_Browser);
            if (ImGui::IsItemHovered())
                ui::tooltip(XS("scan / join public servers by place id").c_str());

        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("settings_overlay").c_str(), &overlay_h, 140);

        if (ui::begin_child_left(XS("system").c_str(), system_h, XS("settings_system").c_str()))
        {
            if (ui::feature_matches(XS("fps cap").c_str()) || ui::feature_matches(XS("max fps").c_str()))
            {
                ImGui::Checkbox(XS("fps cap").c_str(), &Globals::Settings::MaxFPS_Enabled);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("TaskScheduler MaxFPS limit (Roblox)").c_str());
                if (Globals::Settings::MaxFPS_Enabled)
                    ImGui::SliderInt(XS("max fps").c_str(), &Globals::Settings::MaxFPS_Value, 1, 560);
            }

            if (ui::feature_matches(XS("hide console").c_str()) || ui::feature_matches(XS("console").c_str()))
            {
                ImGui::Checkbox(XS("hide console").c_str(), &Globals::Settings::Hide_Console);
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("on — hide the debug console (default)\noff — show the debug console window").c_str());
            }

            ImGui::Dummy(ImVec2(0.f, 8.f));
            const float btn_gap = 8.f;
            const float btn_avail = ImGui::GetContentRegionAvail().x;
            const float BtnW = ImMax(1.f, (btn_avail - btn_gap) * 0.5f);

            if (Globals::Settings::Menu_Key <= 0 || Globals::Settings::Menu_Key == VK_F8)
                Globals::Settings::Menu_Key = VK_F4;
            const std::string gui_label = gui_key_awaiting
                ? XS("press key...")
                : ((Globals::Settings::Menu_Key == VK_F4)
                    ? XS("f4 + ins")
                    : std::string(Gui_Key_Name(Globals::Settings::Menu_Key)));
            const std::string menu_btn = gui_label + XS("###menu_bind");
            const std::string exit_label = XS("exit");
            Push_Button_Theme(gui_key_awaiting);
            if (ImGui::Button(menu_btn.c_str(), ImVec2(BtnW, 24.f)))
                gui_key_awaiting ? (void)(gui_key_awaiting = false) : Gui_Begin_Key_Await();
            Pop_Button_Theme();

            ImGui::SameLine(0.f, btn_gap);

            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetColorU32(ui::colors::main));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(
                ui::colors::main.x * 0.85f, ui::colors::main.y * 0.85f, ui::colors::main.z * 0.85f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui::colors::main);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.f, 0.f, 0.f, 1.f));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.f);
            if (ImGui::Button(exit_label.c_str(), ImVec2(BtnW, 24.f)))
                Graphic->Unload();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(4);
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("settings_system").c_str(), &system_h, 140);
        (void)settings_h;

        static int info_h = 200;
        if (ui::begin_child_right(XS("info").c_str(), info_h, XS("settings_info").c_str()))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const float av = 36.f;
            const float pad = 4.f;

            auto draw_profile_row = [&](ID3D11ShaderResourceView* pic,
                const std::string& title, const std::string& subtitle,
                bool show_subtitle = true)
            {
                const ImVec2 cur = ImGui::GetCursorScreenPos();
                const ImVec2 a0(cur.x, cur.y);
                const ImVec2 a1(cur.x + av, cur.y + av);
                if (pic)
                {
                    dl->AddImageRounded((ImTextureID)pic, a0, a1,
                        ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, av * 0.5f);
                }
                else
                {
                    dl->AddCircleFilled(ImVec2((a0.x + a1.x) * 0.5f, (a0.y + a1.y) * 0.5f),
                        av * 0.5f, ImGui::GetColorU32(ImVec4(1.f, 1.f, 1.f, 0.10f)));
                }

                const float tx = cur.x + av + 10.f;
                const float line_h = ImGui::GetTextLineHeight();
                const float ty = show_subtitle
                    ? (cur.y + 4.f)
                    : (cur.y + (av - line_h) * 0.5f);
                ImGui::SetCursorScreenPos(ImVec2(tx, ty));
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ui::colors::text));
                ImGui::TextUnformatted(title.empty() ? "-" : title.c_str());
                ImGui::PopStyleColor();
                if (show_subtitle)
                {
                    ImGui::SetCursorScreenPos(ImVec2(tx, ty + line_h + 2.f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ui::colors::text_disabled));
                    ImGui::TextUnformatted(subtitle.empty() ? "-" : subtitle.c_str());
                    ImGui::PopStyleColor();
                }
                ImGui::SetCursorScreenPos(ImVec2(cur.x, cur.y + av + pad));
                ImGui::Dummy(ImVec2(0.f, 0.f));
            };

            // Roblox
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ui::colors::main));
            ImGui::TextUnformatted(XS("roblox").c_str());
            ImGui::PopStyleColor();
            ImGui::Dummy(ImVec2(0.f, 2.f));

            const std::uint64_t rbx_id = Globals::LocalPlayer.UserID;
            if (rbx_id)
            {
                const std::uint64_t ids[1] = { rbx_id };
                AvatarCache::Tick(ids, 1);
            }
            std::string rbx_display = Globals::LocalPlayer.Display_Name;
            std::string rbx_user = Globals::LocalPlayer.Name;
            if (rbx_display.empty())
                rbx_display = rbx_user.empty() ? XS("not attached").c_str() : rbx_user;
            if (rbx_user.empty())
                rbx_user = "-";
            draw_profile_row(rbx_id ? AvatarCache::Get(rbx_id) : nullptr, rbx_display, rbx_user);

            ImGui::Dummy(ImVec2(0.f, 8.f));

            char time_buf[64]{};
            {
                std::time_t now = std::time(nullptr);
                std::tm local{};
                localtime_s(&local, &now);
                std::strftime(time_buf, sizeof(time_buf), XS("%I:%M:%S %p").c_str(), &local);
            }

            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ui::colors::text_disabled));
            ImGui::TextUnformatted(XS("time").c_str());
            ImGui::PopStyleColor();
            ImGui::SameLine(0.f, 8.f);
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ui::colors::text));
            ImGui::TextUnformatted(time_buf);
            ImGui::PopStyleColor();
            ImGui::Dummy(ImVec2(0.f, 10.f));
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("settings_info").c_str(), &info_h, 200);

        // Appearance sits bottom-right under info — compact color stack.
        if (ui::begin_child_right(XS("appearance").c_str(), appearance_h, XS("settings_appearance").c_str()))
        {
            if (ui::feature_matches(XS("theme").c_str()) || ui::feature_matches(XS("appearance").c_str())
                || ui::feature_matches(XS("accent").c_str()) || ui::feature_matches(XS("color").c_str())
                || ui::feature_matches(XS("font").c_str()) || ui::feature_matches(XS("gui").c_str())
                || ui::feature_matches(XS("style").c_str()))
            {
                int preset_count = 0;
                const ui::ThemePreset* presets = ui::ThemePresets(&preset_count);
                if (Globals::Settings::UI_Theme < 0 || Globals::Settings::UI_Theme > 8)
                    Globals::Settings::UI_Theme = 0;

                static char theme_items[512]{};
                {
                    size_t off = 0;
                    theme_items[0] = 0;
                    for (int i = 0; i < preset_count && off + 32 < sizeof(theme_items); ++i)
                    {
                        const size_t n = std::strlen(presets[i].name);
                        if (off + n + 2 >= sizeof(theme_items))
                            break;
                        std::memcpy(theme_items + off, presets[i].name, n);
                        off += n;
                        theme_items[off++] = '\0';
                    }
                    const char* custom = XS("Custom").c_str();
                    const size_t n = std::strlen(custom);
                    if (off + n + 2 < sizeof(theme_items))
                    {
                        std::memcpy(theme_items + off, custom, n);
                        off += n;
                        theme_items[off++] = '\0';
                        theme_items[off] = '\0';
                    }
                }

                // External GUI layout skins — Module keeps the current menu.
                {
                    static char style_items[128]{};
                    if (!style_items[0])
                    {
                        const char* names[] = { "Module", "Modern", "Fitting", "Soft" };
                        size_t off = 0;
                        for (const char* n : names)
                        {
                            const size_t len = std::strlen(n);
                            std::memcpy(style_items + off, n, len);
                            off += len;
                            style_items[off++] = '\0';
                        }
                        style_items[off] = '\0';
                    }
                    if (Globals::Settings::UI_Style < 0 || Globals::Settings::UI_Style > 3)
                        Globals::Settings::UI_Style = 0;
                    ui::combo(XS("gui").c_str(), &Globals::Settings::UI_Style, style_items);
                    if (ImGui::IsItemHovered())
                        ui::tooltip(XS("same menu size — changes card style, rounding, and widget chrome only.").c_str());
                }

                {
                    static char font_items[256]{};
                    if (!font_items[0])
                    {
                        const char* names[] = {
                            "Poppins", "Inter", "Manrope", "Outfit", "Space Grotesk",
                            "Segoe UI", "Consolas", "Cascadia", "Verdana", "Tahoma"
                        };
                        size_t off = 0;
                        for (const char* n : names)
                        {
                            const size_t len = std::strlen(n);
                            std::memcpy(font_items + off, n, len);
                            off += len;
                            font_items[off++] = '\0';
                        }
                        font_items[off] = '\0';
                    }
                    int font_sel = Globals::Settings::Font_Family;
                    if (font_sel < 0 || font_sel > 9)
                        font_sel = 0;
                    const int prev_font = font_sel;
                    ui::combo(XS("font").c_str(), &font_sel, font_items);
                    if (font_sel != prev_font)
                    {
                        Globals::Settings::Font_Family = font_sel;
                        ui::pending_font_family = font_sel;
                    }
                    if (ImGui::IsItemHovered())
                        ui::tooltip(XS("external menu font").c_str());
                }

                const int prev_theme = Globals::Settings::UI_Theme;
                ui::combo(XS("theme").c_str(), &Globals::Settings::UI_Theme, theme_items);
                if (Globals::Settings::UI_Theme < 0 || Globals::Settings::UI_Theme > 8)
                    Globals::Settings::UI_Theme = 0;
                if (Globals::Settings::UI_Theme != prev_theme && Globals::Settings::UI_Theme < preset_count)
                {
                    ui::FillColorsFromPreset(
                        Globals::Settings::UI_Theme,
                        Globals::Settings::UI_Accent,
                        Globals::Settings::UI_Background,
                        Globals::Settings::UI_Panel);
                    ui::ApplyCustomTheme(
                        Globals::Settings::UI_Accent,
                        Globals::Settings::UI_Background,
                        Globals::Settings::UI_Panel);
                }
                if (ImGui::IsItemHovered())
                    ui::tooltip(XS("external color presets — Module is default. Edit a swatch for Custom.").c_str());

                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
                theme_color_row(XS("accent").c_str(), Globals::Settings::UI_Accent);
                theme_color_row(XS("background").c_str(), Globals::Settings::UI_Background);
                theme_color_row(XS("panel").c_str(), Globals::Settings::UI_Panel);
                ImGui::PopStyleVar();
            }
        }
        ImGui::EndChild();
        ui::autofit_child_height(XS("settings_appearance").c_str(), &appearance_h, 200);
        ImGui::PopStyleVar();

        Gui_Update_Key_Input();
    }
}

#pragma optimize("", on)
