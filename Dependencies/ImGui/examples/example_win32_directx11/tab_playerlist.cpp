#include "gui.h"
#include "gui_colors.h"
#include "Globals.hxx"
#include "Core/Features/PlayerList/AvatarCache.h"
#include "Core/Features/Cache/Cache.h"
#include "Core/WebAuth/skStr.h"
#include <cstdio>
#include <cctype>
#include <cmath>
#include <thread>
#include <algorithm>
#include <string>
#include <vector>
#include <unordered_map>

namespace {

#pragma optimize("", off)

    bool Is_Valid_Pos(const SDK::Vector3& p)
    {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
            return false;
        return !(p.x == 0.f && p.y == 0.f && p.z == 0.f);
    }

    bool Contains_CI(const std::string& hay, const char* needle)
    {
        if (!needle || !needle[0])
            return true;
        auto lower = [](unsigned char c) { return (char)std::tolower(c); };
        std::string h = hay, n = needle;
        std::transform(h.begin(), h.end(), h.begin(), lower);
        std::transform(n.begin(), n.end(), n.begin(), lower);
        return h.find(n) != std::string::npos;
    }

    void Do_Teleport(const SDK::Player& target)
    {
        if (!Driver || !Driver->Get_Handle())
            return;

        const std::uintptr_t hrp = Globals::LocalPlayer.HumanoidRootPart.Address;
        if (!hrp)
            return;

        auto read_pos = [](std::uintptr_t partAddr) -> SDK::Vector3
        {
            SDK::Vector3 pos{};
            if (!partAddr)
                return pos;
            SDK::Part part(partAddr);
            pos = part.Get_PartPosition();
            if (!Is_Valid_Pos(pos))
                pos = part.Get_Position();
            return pos;
        };

        SDK::Vector3 pos = read_pos(target.HumanoidRootPart.Address);
        if (!Is_Valid_Pos(pos))
            pos = read_pos(target.UpperTorso.Address ? target.UpperTorso.Address : target.Torso.Address);
        if (!Is_Valid_Pos(pos))
            pos = read_pos(target.Head.Address);
        if (!Is_Valid_Pos(pos))
            return;

        const SDK::Vector3 dst{ pos.x, pos.y + 3.f, pos.z };
        if (!Is_Valid_Pos(dst))
            return;

        std::thread([hrp, dst]()
        {
            const std::uint64_t prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
            if (!prim)
                return;
            const SDK::Vector3 zero{ 0.f, 0.f, 0.f };
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, zero);
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, dst);
        }).detach();
    }

    std::uintptr_t Spectate_Subject_For(const SDK::Player& target)
    {
        std::uintptr_t subject = 0;
        if (target.Humanoid.Address)
            subject = target.Humanoid.Address;
        else
            subject = target.Head.Address;
        return subject;
    }

    void Apply_Spectate(std::uint64_t uid)
    {
        if (!Driver || !Driver->Get_Handle() || Globals::Camera.Address == 0)
            return;
        const SDK::Camera cam(Globals::Camera.Address);
        if (uid == 0)
        {
            if (Globals::LocalPlayer.Humanoid.Address)
                cam.Set_Subject(Globals::LocalPlayer.Humanoid.Address);
            return;
        }
        const auto snapshot = Globals::Player_Cache.get();
        if (!snapshot)
            return;
        for (const auto& player : *snapshot)
        {
            if (Globals::Entity_Key(player) == uid || player.UserID == uid)
            {
                const std::uintptr_t subject = Spectate_Subject_For(player);
                if (subject)
                    cam.Set_Subject(subject);
                break;
            }
        }
    }

    bool Action_Chip(const char* id, const char* label, float w, float h, bool active)
    {
        ImGui::PushID(id);
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const bool pressed = ImGui::InvisibleButton(XS("##chip").c_str(), ImVec2(w, h));
        const bool hovered = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 b(a.x + w, a.y + h);
        const ImU32 bg = ImGui::GetColorU32(hovered ? ui::colors::bg_hover : ui::colors::bg_tab_bot);
        dl->AddRectFilled(a, b, bg, 4.f);
        if (active)
            dl->AddRectFilled(ImVec2(a.x, a.y), ImVec2(a.x + 2.f, b.y), ImGui::GetColorU32(ui::colors::main), 0.f);
        const ImVec2 ts = ImGui::CalcTextSize(label);
        const ImU32 col = ImGui::GetColorU32(active ? ui::colors::main : (hovered ? ui::colors::text : ui::colors::text_muted));
        dl->AddText(ImVec2(a.x + (w - ts.x) * 0.5f, a.y + (h - ts.y) * 0.5f), col, label);
        ImGui::PopID();
        return pressed;
    }

}

void ui::render_playerlist_panel()
{
    // Floating panel removed — list lives in the Players tab.
}

void ui::tabs::playerlist(const TabCategory tab)
{
    if (tab.name != XS("Players").c_str())
    {
        return;
    }

    static std::uint64_t selected_key = 0;
    static std::uint64_t spectate_uid = 0;
    static char player_search[64] = {};
    static int list_h = 420;
    static int actions_h = 200;
    static int preview_h = 280;
    static float rescan_flash = 0.f;

    if (spectate_uid != 0)
    {
        bool still_here = false;
        const auto snapshot = Globals::Player_Cache.get();
        if (snapshot)
        {
            for (const auto& player : *snapshot)
            {
                if (Globals::Entity_Key(player) == spectate_uid || player.UserID == spectate_uid)
                {
                    still_here = true;
                    break;
                }
            }
        }
        if (!still_here)
        {
            spectate_uid = 0;
            Apply_Spectate(0);
        }
    }

    const float dt_ui = ImGui::GetIO().DeltaTime;
    if (rescan_flash > 0.f)
        rescan_flash = ImMax(0.f, rescan_flash - dt_ui * 2.2f);

    if (ui::begin_child_left(XS("players").c_str(), list_h, XS("players_list_main").c_str()))
    {
        ImGui::SetNextItemWidth(-1.f);
        ImGui::InputTextWithHint(XS("##player_search").c_str(), XS("search player").c_str(), player_search, sizeof(player_search));

        const float rescan_w = ImGui::GetContentRegionAvail().x;
        const bool rescanned = Action_Chip(XS("rescan").c_str(), XS("rescan").c_str(), rescan_w, 26.f, rescan_flash > 0.05f);
        if (rescanned)
        {
            Cache::RequestForceRescan();
            rescan_flash = 1.f;
            ui::add_notification("A", XS("successfully rescanned players").c_str(), ui::colors::main);
        }
        if (rescan_flash > 0.01f)
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 a = ImGui::GetItemRectMin();
            const ImVec2 b = ImGui::GetItemRectMax();
            dl->AddRectFilled(a, b, ImGui::GetColorU32(ImVec4(
                ui::colors::main.x, ui::colors::main.y, ui::colors::main.z, rescan_flash * 0.22f)), 4.f);
        }

        ImGui::Dummy(ImVec2(0.f, 4.f));

        const auto Snapshot = Globals::Player_Cache.get();

        // Build filtered row list once for clipper + preload.
        struct Row
        {
            const SDK::Player* player = nullptr;
            std::uint64_t key = 0;
            std::uint64_t avatar_uid = 0;
            bool is_local = false;
        };
        std::vector<Row> rows;
        std::vector<std::uint64_t> avatar_uids;
        bool selected_still_here = (selected_key == 0);
        if (Snapshot && !Snapshot->empty())
        {
            rows.reserve(Snapshot->size());
            avatar_uids.reserve(Snapshot->size());
            for (const auto& Player : *Snapshot)
            {
                if (Player.Name.empty())
                    continue;
                // Workspace bots / synthetic NPCs (high bit) — not real Players service entries.
                if (Player.UserID & (1ULL << 63))
                    continue;
                if (player_search[0] &&
                    !Contains_CI(Player.Name, player_search) &&
                    !Contains_CI(Player.Display_Name, player_search))
                    continue;

                const std::uint64_t key = Globals::Entity_Key(Player);
                if (key == 0)
                    continue;

                Row r{};
                r.player = &Player;
                r.key = key;
                r.avatar_uid = (Player.UserID && !(Player.UserID & (1ULL << 63))) ? Player.UserID : 0;
                r.is_local = Player.Local_Player ||
                    (Globals::LocalPlayer.Character.Address &&
                     Player.Character.Address == Globals::LocalPlayer.Character.Address);
                rows.push_back(r);
                if (r.avatar_uid)
                    avatar_uids.push_back(r.avatar_uid);
                if (selected_key != 0 && key == selected_key)
                    selected_still_here = true;
            }
        }
        if (!selected_still_here)
            selected_key = 0;

        // Preload every head + full-body (retries failed fetches for joiners).
        if (!avatar_uids.empty())
        {
            AvatarCache::Preload(avatar_uids.data(), (int)avatar_uids.size(), true);
            AvatarCache::Tick(avatar_uids.data(), (int)avatar_uids.size());
        }

        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 5.f);
        ImGui::BeginChild("", XS("##pl_rows_tab").c_str(), ImVec2(0.f, 0.f), false,
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse);

        static float scroll_y = 0.f;
        static float scroll_target = 0.f;
        static float scroll_max = 0.f;
        {
            ImGuiIO& io = ImGui::GetIO();
            const float dt = io.DeltaTime > 0.f ? io.DeltaTime : 0.016f;
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem))
            {
                if (io.MouseWheel != 0.f)
                    scroll_target -= io.MouseWheel * 72.f;
            }
            scroll_target = ImClamp(scroll_target, 0.f, scroll_max);
            scroll_y = ImLerp(scroll_y, scroll_target, 1.f - expf(-dt * 16.f));
            if (fabsf(scroll_y - scroll_target) < 0.25f)
                scroll_y = scroll_target;
            ImGui::SetScrollY(scroll_y);
        }

        if (rows.empty())
        {
            ui::text_line(XS("no players nearby").c_str(), ui::colors::text_muted);
        }
        else
        {
            static std::unordered_map<std::uint64_t, float> sel_fade;
            const float dt = ImGui::GetIO().DeltaTime;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            constexpr float kAvatar = 38.f;
            constexpr float row_h = 52.f;
            const float row_w = ImGui::GetContentRegionAvail().x;

            ImGuiListClipper clipper;
            clipper.Begin((int)rows.size(), row_h);
            while (clipper.Step())
            {
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
                {
                    const Row& r = rows[(size_t)i];
                    const SDK::Player& Player = *r.player;
                    const std::string& label = Player.Display_Name.empty() ? Player.Name : Player.Display_Name;
                    const bool selected = (selected_key == r.key);

                    float& fade = sel_fade[r.key];
                    fade += ((selected ? 1.f : 0.f) - fade) * ImMin(1.f, dt * 12.f);

                    char row_id[48];
                    std::snprintf(row_id, sizeof(row_id), XS("##pl_%llu").c_str(), (unsigned long long)r.key);
                    const ImVec2 row_a = ImGui::GetCursorScreenPos();
                    ImGui::InvisibleButton(row_id, ImVec2(row_w, row_h));
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !r.is_local)
                        selected_key = r.key;
                    if (ImGui::IsItemHovered())
                        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

                    const ImVec2 row_b(row_a.x + row_w, row_a.y + row_h);
                    if (fade > 0.01f || ImGui::IsItemHovered())
                    {
                        const float hover_a = ImGui::IsItemHovered() ? 0.04f : 0.f;
                        const float sel_a = fade * 0.08f;
                        dl->AddRectFilled(row_a, row_b, ImGui::GetColorU32(ImVec4(1.f, 1.f, 1.f, hover_a + sel_a)));
                    }
                    if (fade > 0.01f)
                        dl->AddRectFilled(row_a, ImVec2(row_a.x + 2.f, row_b.y), ImGui::GetColorU32(ImVec4(
                            ui::colors::main.x, ui::colors::main.y, ui::colors::main.z, fade)));

                    const float cy = (row_a.y + row_b.y) * 0.5f;
                    float x = row_a.x + 8.f;

                    ID3D11ShaderResourceView* avatar = r.avatar_uid ? AvatarCache::Get(r.avatar_uid) : nullptr;
                    const ImVec2 av0(x, cy - kAvatar * 0.5f);
                    const ImVec2 av1(x + kAvatar, cy + kAvatar * 0.5f);
                    if (avatar)
                        dl->AddImageRounded((ImTextureID)avatar, av0, av1, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 6.f);
                    else
                        dl->AddRectFilled(av0, av1, ImGui::GetColorU32(ui::colors::bg_hover), 6.f);
                    x += kAvatar + 10.f;

                    char meta[64];
                    if (r.is_local)
                        std::snprintf(meta, sizeof(meta), XS("you").c_str());
                    else if (Player.KO)
                        std::snprintf(meta, sizeof(meta), XS("downed  ·  %.0fm").c_str(), Player.Distance);
                    else
                        std::snprintf(meta, sizeof(meta), XS("%.0fm").c_str(), Player.Distance);

                    const ImVec2 name_sz = ImGui::CalcTextSize(label.c_str());
                    const ImVec2 meta_sz = ImGui::CalcTextSize(meta);
                    const float text_top = cy - (name_sz.y + meta_sz.y + 2.f) * 0.5f;
                    dl->PushClipRect(ImVec2(x, row_a.y), ImVec2(row_b.x - 8.f, row_b.y), true);
                    dl->AddText(ImVec2(x, text_top), ImGui::GetColorU32(ui::colors::text), label.c_str());
                    dl->AddText(ImVec2(x, text_top + name_sz.y + 2.f), ImGui::GetColorU32(ui::colors::text_muted), meta);
                    dl->PopClipRect();

                    dl->AddRectFilled(ImVec2(row_a.x + 6.f, row_b.y - 1.f), ImVec2(row_b.x - 6.f, row_b.y),
                        ImGui::GetColorU32(ImVec4(1.f, 1.f, 1.f, 0.03f)));
                }
            }

            for (auto it = sel_fade.begin(); it != sel_fade.end(); )
            {
                bool alive = false;
                for (const Row& r : rows)
                {
                    if (r.key == it->first) { alive = true; break; }
                }
                if (!alive || (it->second <= 0.f && it->first != selected_key))
                    it = sel_fade.erase(it);
                else
                    ++it;
            }
        }

        scroll_max = ImGui::GetScrollMaxY();
        scroll_target = ImClamp(scroll_target, 0.f, scroll_max);
        scroll_y = ImClamp(scroll_y, 0.f, scroll_max);
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();
    ui::child_needs_scroll[XS("players_list_main").c_str()] = true;
    ui::autofit_child_height(XS("players_list_main").c_str(), &list_h, 280);

    if (ui::begin_child_right(XS("actions").c_str(), actions_h, XS("players_actions").c_str()))
    {
        const auto ActionSnap = Globals::Player_Cache.get();
        bool has_sel = false;
        SDK::Player Sel{};
        if (ActionSnap && selected_key != 0)
        {
            for (const auto& Player : *ActionSnap)
            {
                if (Globals::Entity_Key(Player) == selected_key)
                {
                    Sel = Player;
                    has_sel = true;
                    break;
                }
            }
        }
        if (!has_sel)
            selected_key = 0;

        // Refresh spectate subject occasionally (not every frame — that was unstable).
        if (spectate_uid != 0 && has_sel && Globals::Entity_Key(Sel) == spectate_uid)
        {
            static float spectate_refresh = 0.f;
            spectate_refresh += ImGui::GetIO().DeltaTime;
            if (spectate_refresh >= 0.25f)
            {
                spectate_refresh = 0.f;
                Apply_Spectate(spectate_uid);
            }
        }

        if (!has_sel)
            ui::text_line(XS("select a player").c_str(), ui::colors::text_muted);
        else
        {
            const std::string& display = Sel.Display_Name.empty() ? Sel.Name : Sel.Display_Name;
            const std::string& real = Sel.Name.empty() ? display : Sel.Name;
            ui::text_line(display.c_str(), ui::colors::text);
            ui::text_line(real.c_str(), ui::colors::text_muted);

            char id_buf[48];
            if (Sel.UserID && !(Sel.UserID & (1ULL << 63)))
                std::snprintf(id_buf, sizeof(id_buf), XS("id %llu").c_str(), (unsigned long long)Sel.UserID);
            else
                std::snprintf(id_buf, sizeof(id_buf), XS("id n/a").c_str());
            ui::text_line(id_buf, ui::colors::text_muted);

            char hp_buf[48];
            const float hp = std::isfinite(Sel.Health) ? Sel.Health : 0.f;
            const float max_hp = (Sel.MaxHealth > 0.f && std::isfinite(Sel.MaxHealth)) ? Sel.MaxHealth : 100.f;
            std::snprintf(hp_buf, sizeof(hp_buf), XS("health %.0f / %.0f").c_str(), hp, max_hp);
            ui::text_line(hp_buf, ui::colors::text_muted);
        }

        ImGui::Dummy(ImVec2(0.f, 8.f));

        const float chip_gap = 6.f;
        const float chip_w = (ImGui::GetContentRegionAvail().x - chip_gap) * 0.5f;
        const float chip_h = 26.f;
        if (!has_sel)
            ImGui::BeginDisabled();

        const bool targeted = (has_sel && Globals::Is_Manual_Target(Sel));
        if (Action_Chip(XS("tgt").c_str(), targeted ? XS("untarget").c_str() : XS("target").c_str(), chip_w, chip_h, targeted) && has_sel)
        {
            const std::uint64_t key = Globals::Entity_Key(Sel);
            if (targeted)
                Globals::Clear_Manual_Target(key);
            else
                Globals::Toggle_Manual_Target(key);
        }
        ImGui::SameLine(0.f, chip_gap);
        const bool whitelisted = (has_sel && Globals::Is_Whitelisted(Sel));
        if (Action_Chip("wl", whitelisted ? XS("unwhitelist").c_str() : XS("whitelist").c_str(), chip_w, chip_h, whitelisted) && has_sel)
            Globals::Set_Whitelisted(Sel, !whitelisted);

        if (Action_Chip("tp", XS("teleport").c_str(), chip_w, chip_h, false) && has_sel)
            Do_Teleport(Sel);
        ImGui::SameLine(0.f, chip_gap);
        const bool spectating = (has_sel && spectate_uid == Globals::Entity_Key(Sel));
        if (Action_Chip(XS("spec").c_str(), spectating ? XS("unspectate").c_str() : XS("spectate").c_str(), chip_w, chip_h, spectating) && has_sel)
        {
            if (spectating)
            {
                spectate_uid = 0;
                Apply_Spectate(0);
            }
            else
            {
                spectate_uid = Globals::Entity_Key(Sel);
                Apply_Spectate(spectate_uid);
            }
        }

        if (!has_sel)
            ImGui::EndDisabled();
    }
    ImGui::EndChild();
    ui::autofit_child_height(XS("players_actions").c_str(), &actions_h, 150);

    if (ui::begin_child_right(XS("preview").c_str(), preview_h, XS("players_preview").c_str()))
    {
        const auto ActionSnap = Globals::Player_Cache.get();
        bool has_sel = false;
        std::uint64_t preview_uid = 0;
        if (ActionSnap && selected_key != 0)
        {
            for (const auto& Player : *ActionSnap)
            {
                if (Globals::Entity_Key(Player) == selected_key)
                {
                    has_sel = true;
                    if (Player.UserID && !(Player.UserID & (1ULL << 63)))
                        preview_uid = Player.UserID;
                    break;
                }
            }
        }

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();

        if (!has_sel)
        {
            const char* hint = XS("select a player").c_str();
            const ImVec2 ts = ImGui::CalcTextSize(hint);
            dl->AddText(
                ImVec2(origin.x + (avail.x - ts.x) * 0.5f, origin.y + avail.y * 0.45f),
                ImGui::GetColorU32(ui::colors::text_muted), hint);
        }
        else
        {
            ID3D11ShaderResourceView* full = nullptr;
            if (preview_uid)
            {
                full = AvatarCache::GetFull(preview_uid);
                if (!full)
                    full = AvatarCache::Get(preview_uid);
            }

            const float side = ImMin(avail.x - 8.f, avail.y - 8.f);
            const float draw_w = side * 0.88f;
            const float draw_h = side * 0.88f;
            const ImVec2 center(
                origin.x + avail.x * 0.5f,
                origin.y + avail.y * 0.5f);

            if (full)
            {
                const float hw = draw_w * 0.5f;
                const float hh = draw_h * 0.5f;
                dl->AddImage((ImTextureID)full,
                    ImVec2(center.x - hw, center.y - hh),
                    ImVec2(center.x + hw, center.y + hh));
            }
            else
            {
                const char* loading = preview_uid ? XS("loading avatar...").c_str() : XS("no avatar").c_str();
                const ImVec2 ts = ImGui::CalcTextSize(loading);
                dl->AddText(
                    ImVec2(center.x - ts.x * 0.5f, center.y - ts.y * 0.5f),
                    ImGui::GetColorU32(ui::colors::text_muted), loading);
            }
        }

        ImGui::Dummy(ImVec2(avail.x, 220.f));
    }
    ImGui::EndChild();

}

#pragma optimize("", on)
