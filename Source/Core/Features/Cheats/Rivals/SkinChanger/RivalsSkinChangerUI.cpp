#define NOMINMAX
#include "RivalsSkinChangerUI.h"

#include "SkinChanger.h"
#include "ItemThumbs.h"
#include "Compat/settings.h"
#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"

#include <imgui.h>
#include <string>
#include <vector>

namespace
{
    static skinchanger::Catalog s_cat;
    static int s_weapon = 0;
    static int s_skin = 0;
    static bool s_picked_held = false;

    static std::vector<int> SkinsForWeapon(const std::string& weapon)
    {
        std::vector<int> out;
        if (weapon.empty())
            return out;
        out.reserve(s_cat.skins.size());
        for (int i = 0; i < (int)s_cat.skins.size(); ++i)
        {
            const auto& sk = s_cat.skins[(size_t)i];
            // Usable on this weapon: tagged for it, or untagged (shared pool).
            if (!sk.weapon.empty() && sk.weapon != weapon)
                continue;
            out.push_back(i);
        }
        return out;
    }
}

namespace RivalsSkinUI
{
    void InitThumbs(ID3D11Device* device)
    {
        if (device)
            itemthumbs::init(device);
    }

    void ShutdownThumbs()
    {
        itemthumbs::shutdown();
    }

    void DrawUtilityPanel()
    {
        skinchanger::note_ui_open();
        skinchanger::copy_catalog(s_cat);

        ImGui::Checkbox(XS("skin changer").c_str(), &settings::skins::enabled);
        ImGui::Checkbox(XS("re-apply after respawn").c_str(), &settings::skins::auto_reapply);
        ImGui::Checkbox(XS("apply mismatched skins").c_str(), &settings::skins::allow_misfit);

        bool ok = false;
        const std::string status = skinchanger::status(&ok);
        if (!status.empty())
            ImGui::TextColored(ok ? ImVec4(0.5f, 1.f, 0.55f, 1.f) : ImVec4(1.f, 0.45f, 0.45f, 1.f),
                "%s", status.c_str());

        if (ImGui::Button(XS("rescan catalogue").c_str(), ImVec2(-1.f, 0.f)))
            skinchanger::request_rescan();

        if (s_cat.weapons.empty())
        {
            ImGui::TextDisabled("%s", XS("join a match to load weapons / skins").c_str());
            return;
        }

        if (s_weapon < 0 || s_weapon >= (int)s_cat.weapons.size())
        {
            s_weapon = 0;
            s_picked_held = false;
        }

        // One-shot: land on the held weapon the first time the list loads.
        if (!s_picked_held)
        {
            const std::string held = skinchanger::held_weapon();
            if (!held.empty())
            {
                for (int i = 0; i < (int)s_cat.weapons.size(); ++i)
                {
                    if (s_cat.weapons[(size_t)i] == held)
                    {
                        s_weapon = i;
                        s_skin = 0;
                        break;
                    }
                }
            }
            s_picked_held = true;
        }

        const std::string& weapon = s_cat.weapons[(size_t)s_weapon];
        ImGui::SetNextItemWidth(-1.f);
        if (ImGui::BeginCombo(XS("weapon").c_str(), weapon.c_str()))
        {
            for (int i = 0; i < (int)s_cat.weapons.size(); ++i)
            {
                const bool sel = (i == s_weapon);
                if (ImGui::Selectable(s_cat.weapons[(size_t)i].c_str(), sel))
                {
                    s_weapon = i;
                    s_skin = 0;
                }
                if (sel)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        const std::vector<int> skin_idxs = SkinsForWeapon(weapon);
        if (skin_idxs.empty())
        {
            ImGui::TextDisabled("%s", XS("no usable skins for this weapon").c_str());
        }
        else
        {
            if (s_skin < 0 || s_skin >= (int)skin_idxs.size())
                s_skin = 0;

            const int cur_idx = skin_idxs[(size_t)s_skin];
            const char* skin_preview = s_cat.skins[(size_t)cur_idx].name.c_str();

            ImGui::SetNextItemWidth(-1.f);
            if (ImGui::BeginCombo(XS("skin").c_str(), skin_preview, ImGuiComboFlags_HeightLarge))
            {
                for (int i = 0; i < (int)skin_idxs.size(); ++i)
                {
                    const int idx = skin_idxs[(size_t)i];
                    const char* name = s_cat.skins[(size_t)idx].name.c_str();
                    const bool sel = (i == s_skin);
                    if (ImGui::Selectable(name, sel))
                        s_skin = i;
                    if (sel)
                        ImGui::SetItemDefaultFocus();
                    if (ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
                        skinchanger::toggle_favourite(name);
                }
                ImGui::EndCombo();
            }

            if (ImGui::Button(XS("apply pick").c_str(), ImVec2(-1.f, 0.f)))
            {
                const int idx = skin_idxs[(size_t)s_skin];
                skinchanger::request_apply(weapon, s_cat.skins[(size_t)idx].name);
            }
        }

        if (ImGui::Button(XS("restore weapon").c_str(), ImVec2(-1.f, 0.f)))
            skinchanger::request_restore(weapon);
        if (ImGui::Button(XS("clear all picks").c_str(), ImVec2(-1.f, 0.f)))
            skinchanger::request_restore_all();
        if (ImGui::Button(XS("respawn to apply").c_str(), ImVec2(-1.f, 0.f)))
            skinchanger::request_respawn();

        const auto applied = skinchanger::applied();
        if (!applied.empty())
        {
            ImGui::Separator();
            ImGui::TextDisabled("%s", XS("applied").c_str());
            for (const auto& a : applied)
            {
                if (a.skin.empty())
                    ImGui::BulletText("%s: default", a.weapon.c_str());
                else
                    ImGui::BulletText("%s: %s", a.weapon.c_str(), a.skin.c_str());
            }
        }
    }
}
