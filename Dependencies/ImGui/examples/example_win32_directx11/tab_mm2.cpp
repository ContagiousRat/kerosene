#include "gui.h"
#include "gui_colors.h"
#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"
#include "Core/Features/Cheats/MM2/MM2.h"


#pragma optimize("", off)

void ui::tabs::mm2(const TabCategory tab)
{
    if (tab.name != XS("MM2").c_str())
    {
        return;
    }

    if (!MM2::IsMM2())
    {
        return;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f, 2.f));
    ui::draw_tab_toolbar(nullptr, 0, nullptr);
    static int mm2_h = 300;
    if (ui::begin_child_left(XS("main").c_str(), mm2_h, XS("mm2_main").c_str()))
    {
        if (ui::feature_matches(XS("murder").c_str()))
        {
            ImGui::Checkbox(XS("murder check").c_str(), &Globals::Settings::MM2_MurderCheck);
            if (ImGui::IsItemHovered())
                ui::tooltip("%s", XS("murderer ESP boxes turn red").c_str());
        }

        if (ui::feature_matches(XS("sheriff").c_str()))
        {
            ImGui::Checkbox(XS("sheriff check").c_str(), &Globals::Settings::MM2_SheriffCheck);
            if (ImGui::IsItemHovered())
                ui::tooltip("%s", XS("sheriff ESP boxes turn blue").c_str());
        }

        if (ui::feature_matches(XS("team esp").c_str()) || ui::feature_matches(XS("team").c_str()))
        {
            ImGui::Checkbox(XS("team esp").c_str(), &Globals::Settings::MM2_TeamESP);
            if (ImGui::IsItemHovered())
                ui::tooltip("%s", XS("show Murderer / Sheriff / Innocent tags").c_str());
        }

        if (ui::feature_matches(XS("kill").c_str()))
        {
            ImGui::Checkbox(XS("kill").c_str(), &Globals::Settings::MM2_Kill);
            if (ImGui::IsItemHovered())
                ui::tooltip("%s", XS("stick to your target and knife them\nuses manual target, else nearest\nmurderer only").c_str());
        }

        if (ui::feature_matches(XS("kill all").c_str()) || ui::feature_matches(XS("killall").c_str()))
        {
            ImGui::Checkbox(XS("kill all").c_str(), &Globals::Settings::MM2_KillAll);
            if (ImGui::IsItemHovered())
                ui::tooltip("%s", XS("knife every player, one by one\nmurderer only").c_str());
        }

        if (!ui::feature_search_active())
        {
            ImGui::Dummy(ImVec2(0.f, 4.f));
            ImGui::TextColored(ImVec4(1.f, 0.16f, 0.16f, 1.f), XS("murderer").c_str());
            ImGui::TextColored(ImVec4(0.24f, 0.51f, 1.f, 1.f), XS("sheriff").c_str());
            ImGui::TextColored(ImVec4(0.24f, 0.78f, 0.24f, 1.f), XS("innocent").c_str());
        }
    }
    ImGui::EndChild();
    ui::autofit_child_height(XS("mm2_main").c_str(), &mm2_h, 120);
    ImGui::PopStyleVar();
}

#pragma optimize("", on)
