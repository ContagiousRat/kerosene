#include "gui.h"
#include "gui_colors.h"
#include "Core/Config.h"
#include "Core/WebAuth/skStr.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>


#pragma optimize("", off)

namespace {

    char config_name[64] = {};
    int selected_config = -1;
    std::vector<std::string> config_list;
    bool list_dirty = true;
    char status_msg[128] = {};
    float status_timer = 0.f;

    void Set_Status(const char* msg)
    {
        std::snprintf(status_msg, sizeof(status_msg), "%s", msg);
        status_timer = 3.f;
    }

    void Refresh_List()
    {
        ConfigManager::Refresh(config_list);
        if (selected_config >= (int)config_list.size())
            selected_config = -1;
        list_dirty = false;
    }

    void Push_Button_Theme(bool accent)
    {
        if (accent)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetColorU32(ui::colors::main));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(
                ui::colors::main.x * 0.85f, ui::colors::main.y * 0.85f, ui::colors::main.z * 0.85f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui::colors::main);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.f, 0.f, 0.f, 1.f));
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetColorU32(ui::colors::button::background));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetColorU32(ui::colors::button::background_light));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetColorU32(ui::colors::button::background));
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ui::colors::text));
        }
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.f);
    }

    void Pop_Button_Theme()
    {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
    }

    bool Full_Width_Button(const char* label, bool accent = false)
    {
        Push_Button_Theme(accent);
        const bool clicked = ImGui::Button(label, ImVec2(-1.f, 26.f));
        Pop_Button_Theme();
        return clicked;
    }

    std::string Resolve_Selected_Name()
    {
        std::string name = ConfigManager::SanitizeName(config_name);
        if (name.empty() && selected_config >= 0 && selected_config < (int)config_list.size())
            name = ConfigManager::SanitizeName(config_list[selected_config]);
        if (name.empty() && selected_config >= 0 && selected_config < (int)config_list.size())
            name = config_list[selected_config];
        return name;
    }

    void Select_Name(const std::string& name)
    {
        std::snprintf(config_name, sizeof(config_name), "%s", name.c_str());
        selected_config = -1;
        for (int i = 0; i < (int)config_list.size(); ++i)
        {
            if (_stricmp(config_list[i].c_str(), name.c_str()) == 0)
            {
                selected_config = i;
                break;
            }
        }
    }
}

void ui::tabs::config(const TabCategory tab)
{
    if (tab.name != XS("Config").c_str())
        return;

    if (list_dirty)
        Refresh_List();

    if (status_timer > 0.f)
        status_timer -= ImGui::GetIO().DeltaTime;

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
    ui::draw_tab_toolbar(nullptr, 0, nullptr);

    static int configs_h = 320;
    static int options_h = 320;

    if (ui::begin_child_left(XS("configs").c_str(), configs_h, XS("config_list").c_str()))
    {
        // Keep the list fresh when files change on disk.
        static float refresh_timer = 0.f;
        refresh_timer += ImGui::GetIO().DeltaTime;
        if (refresh_timer > 1.f || list_dirty)
        {
            refresh_timer = 0.f;
            Refresh_List();
        }

        if (config_list.empty())
        {
            ui::text_line(XS("none").c_str(), ui::colors::text_disabled);
        }
        else
        {
            static std::unordered_map<int, float> sel_fade;
            const float dt = ImGui::GetIO().DeltaTime;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            constexpr float row_h = 30.f;
            const float row_w = ImGui::GetContentRegionAvail().x;

            for (int i = 0; i < (int)config_list.size(); ++i)
            {
                const bool selected = (i == selected_config);
                float& fade = sel_fade[i];
                fade += ((selected ? 1.f : 0.f) - fade) * ImMin(1.f, dt * 14.f);

                char row_id[128];
                std::snprintf(row_id, sizeof(row_id), XS("##cfg_%d").c_str(), i);
                const ImVec2 row_a = ImGui::GetCursorScreenPos();
                ImGui::InvisibleButton(row_id, ImVec2(row_w, row_h));
                if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
                {
                    selected_config = i;
                    std::snprintf(config_name, sizeof(config_name), "%s", config_list[i].c_str());
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    if (ConfigManager::Load(config_list[i], true))
                    {
                        Select_Name(config_list[i]);
                        Set_Status(XS("config loaded").c_str());
                        ui::add_notification("A", XS("successfully loaded ").c_str() + config_list[i], ui::colors::main);
                    }
                }

                const ImVec2 row_b(row_a.x + row_w, row_a.y + row_h);
                const float hover_a = ImGui::IsItemHovered() ? 0.05f : 0.f;
                const float sel_a = fade * 0.10f;
                if (hover_a + sel_a > 0.001f)
                    dl->AddRectFilled(row_a, row_b, ImGui::GetColorU32(ImVec4(1.f, 1.f, 1.f, hover_a + sel_a)), 4.f);
                if (fade > 0.01f)
                {
                    const float bar_w = 2.f + fade * 1.5f;
                    dl->AddRectFilled(row_a, ImVec2(row_a.x + bar_w, row_b.y), ImGui::GetColorU32(ImVec4(
                        ui::colors::main.x, ui::colors::main.y, ui::colors::main.z, fade)), 2.f);
                    dl->AddRect(row_a, row_b, ImGui::GetColorU32(ImVec4(
                        ui::colors::main.x, ui::colors::main.y, ui::colors::main.z, fade * 0.35f)), 4.f, 0, 1.f);
                }

                const ImVec2 name_sz = ImGui::CalcTextSize(config_list[i].c_str());
                const ImVec2 text_pos(
                    row_a.x + 10.f + fade * 4.f,
                    row_a.y + (row_h - name_sz.y) * 0.5f);
                const ImU32 text_col = ImGui::GetColorU32(ImVec4(
                    ui::colors::text.x,
                    ui::colors::text.y,
                    ui::colors::text.z,
                    0.72f + fade * 0.28f));
                dl->AddText(text_pos, text_col, config_list[i].c_str());
            }

            for (auto it = sel_fade.begin(); it != sel_fade.end(); )
            {
                if (it->first < 0 || it->first >= (int)config_list.size() ||
                    (it->second <= 0.01f && it->first != selected_config))
                    it = sel_fade.erase(it);
                else
                    ++it;
            }
        }
    }
    ImGui::EndChild();
    ui::autofit_child_height(XS("config_list").c_str(), &configs_h, 160);

    if (ui::begin_child_right(XS("options").c_str(), options_h, XS("config_options").c_str()))
    {
        ImGui::SetNextItemWidth(-1.f);
        const bool name_enter = ImGui::InputTextWithHint(XS("##cfg_name").c_str(), XS("config name").c_str(), config_name, sizeof(config_name),
            ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("letters, numbers, spaces, _ and - only").c_str());

        if (Full_Width_Button(XS("save config").c_str(), true) || name_enter)
        {
            std::string name = ConfigManager::SanitizeName(config_name);
            if (name.empty())
                name = Resolve_Selected_Name();
            if (name.empty())
            {
                Set_Status(XS("enter a config name").c_str());
            }
            else if (ConfigManager::Save(name))
            {
                Refresh_List();
                Select_Name(name);
                Set_Status(XS("config saved").c_str());
                ui::add_notification("A", XS("successfully saved ").c_str() + name, ui::colors::main);
            }
            else
            {
                Set_Status(XS("failed to save").c_str());
            }
        }
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("saves this name, or creates it if it does not exist yet").c_str());

        if (Full_Width_Button(XS("load config").c_str()))
        {
            const std::string name = Resolve_Selected_Name();
            if (name.empty())
            {
                Set_Status(XS("select or type a config").c_str());
            }
            else if (ConfigManager::Load(name, true))
            {
                Select_Name(name);
                Set_Status(XS("config loaded").c_str());
                ui::add_notification("A", XS("successfully loaded ").c_str() + name, ui::colors::main);
            }
            else
            {
                Set_Status(XS("config not found").c_str());
                ui::add_notification("A", XS("failed to load: ").c_str() + name, ImVec4(1.f, 0.35f, 0.35f, 1.f));
            }
        }
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("load the selected/named config").c_str());

        if (Full_Width_Button(XS("delete config").c_str()))
        {
            const std::string name = Resolve_Selected_Name();
            if (name.empty())
            {
                Set_Status(XS("select a config to delete").c_str());
            }
            else if (ConfigManager::Delete(name))
            {
                config_name[0] = '\0';
                selected_config = -1;
                list_dirty = true;
                Set_Status(XS("config deleted").c_str());
                ui::add_notification("A", XS("successfully deleted ").c_str() + name, ImVec4(1.f, 0.35f, 0.35f, 1.f));
            }
            else
            {
                Set_Status(XS("delete failed").c_str());
            }
        }
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("delete the named config file").c_str());

        if (Full_Width_Button(XS("reset defaults").c_str()))
        {
            Globals::Settings::Reset_Features();
            Globals::Visuals::Reset_Features();
            Set_Status(XS("defaults restored").c_str());
            ui::add_notification("A", XS("successfully reset to defaults").c_str(), ui::colors::main);
        }
        if (ImGui::IsItemHovered())
            ui::tooltip(XS("reset all settings to defaults (does not delete configs)").c_str());

        if (status_timer > 0.f && status_msg[0])
        {
            ImGui::Dummy(ImVec2(0.f, 8.f));
            ui::text_line(status_msg, ui::colors::main);
            ImGui::Dummy(ImVec2(0.f, 14.f));
        }
    }
    ImGui::EndChild();
    ui::autofit_child_height(XS("config_options").c_str(), &options_h, 220);

    ImGui::PopStyleVar();
}

#pragma optimize("", on)
