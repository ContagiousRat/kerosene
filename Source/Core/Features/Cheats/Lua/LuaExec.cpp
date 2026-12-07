#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "LuaExec.h"

#include "Core/Features/Cheats/LuaGc/LuaGc.h"
#include "Core/Features/PlayerList/AvatarCache.h"
#include "Core/Graphics/Graphics.h"
#include "Driver/Driver.h"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Globals.hxx"
#include "gui.h"
#include "gui.hpp"
#include "gui_colors.h"

extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

    std::mutex g_lua_mu;
    lua_State* g_L = nullptr;
    std::string g_log;
    char g_source[96 * 1024] = "print(\"module\")\nlocal t = getgc(\"table\")\nprint(#t)\n";
    char g_script_name[64] = "untitled.lua";

    struct ScriptFile { std::string name; std::string text; };
    std::vector<ScriptFile> g_scripts;

    ImU32 Accent(float alpha = 1.f)
    {
        const float* c = Globals::Settings::UI_Accent;
        return IM_COL32(
            (int)ImClamp(c[0] * 255.f, 0.f, 255.f),
            (int)ImClamp(c[1] * 255.f, 0.f, 255.f),
            (int)ImClamp(c[2] * 255.f, 0.f, 255.f),
            (int)ImClamp(alpha * 255.f, 0.f, 255.f));
    }

    void LogLine(const std::string& line)
    {
        if (!g_log.empty())
            g_log.push_back('\n');
        g_log += line;
        if (g_log.size() > 48000)
            g_log.erase(0, g_log.size() - 32000);
    }

    const char* TypeName(int tt)
    {
        switch (tt)
        {
        case 6: return "string";
        case 7: return "table";
        case 8: return "function";
        case 9: return "userdata";
        case 10: return "thread";
        default: return "object";
        }
    }

    std::uint64_t ReadAddress(lua_State* L, int idx)
    {
        if (lua_isnumber(L, idx))
            return static_cast<std::uint64_t>(lua_tonumber(L, idx));
        if (lua_isstring(L, idx))
            return std::strtoull(lua_tostring(L, idx), nullptr, 0);
        if (lua_istable(L, idx))
        {
            lua_getfield(L, idx, "address");
            const std::uint64_t value = ReadAddress(L, lua_gettop(L));
            lua_pop(L, 1);
            return value;
        }
        return 0;
    }

    int L_Print(lua_State* L)
    {
        const int n = lua_gettop(L);
        std::string line;
        for (int i = 1; i <= n; ++i)
        {
            if (i > 1)
                line.push_back('\t');
            std::size_t len = 0;
            const char* text = luaL_tolstring(L, i, &len);
            if (text)
                line.append(text, len);
            lua_pop(L, 1);
        }
        LogLine(line);
        return 0;
    }

    int L_GetGc(lua_State* L)
    {
        const char* filter = nullptr;
        if (lua_isstring(L, 1))
            filter = lua_tostring(L, 1);
        else if (lua_isboolean(L, 1) && lua_toboolean(L, 1))
            filter = "table";

        LuaGc::GcRecord records[2048];
        const int count = LuaGc::CollectGc(records, 2048, filter);
        lua_createtable(L, count, 0);
        for (int i = 0; i < count; ++i)
        {
            lua_createtable(L, 0, 2);
            lua_pushnumber(L, static_cast<lua_Number>(records[i].address));
            lua_setfield(L, -2, "address");
            lua_pushstring(L, TypeName(records[i].type));
            lua_setfield(L, -2, "type");
            lua_rawseti(L, -2, i + 1);
        }
        return 1;
    }

    int L_GetGcCount(lua_State* L)
    {
        const LuaGc::GcInfo info = LuaGc::GetGcInfo();
        lua_pushinteger(L, info.total);
        return 1;
    }

    int L_GetGcState(lua_State* L)
    {
        const LuaGc::GcInfo info = LuaGc::GetGcInfo();
        lua_pushinteger(L, info.gcstate);
        return 1;
    }

    int L_SetGc(lua_State* L)
    {
        const std::uint64_t address = ReadAddress(L, 1);
        const std::uint64_t offset = static_cast<std::uint64_t>(luaL_optinteger(L, 2, 0));
        const char* type = luaL_checkstring(L, 3);
        if (!address)
        {
            lua_pushboolean(L, 0);
            return 1;
        }
        const std::uint64_t target = address + offset;
        bool ok = false;
        if (_stricmp(type, "bytes") == 0 || _stricmp(type, "string") == 0 || _stricmp(type, "cstring") == 0)
        {
            std::size_t size = 0;
            const char* text = luaL_checklstring(L, 4, &size);
            ok = LuaGc::WriteGc(target, type, 0.0, text, size);
        }
        else
        {
            const double number = luaL_checknumber(L, 4);
            ok = LuaGc::WriteGc(target, type, number, nullptr, 0);
        }
        lua_pushboolean(L, ok ? 1 : 0);
        return 1;
    }

    void Install(lua_State* L)
    {
        lua_pushcfunction(L, L_Print);
        lua_setglobal(L, "print");
        lua_pushcfunction(L, L_Print);
        lua_setglobal(L, "warn");
        lua_pushcfunction(L, L_GetGc);
        lua_setglobal(L, "getgc");
        lua_pushcfunction(L, L_GetGcCount);
        lua_setglobal(L, "getgc_count");
        lua_pushcfunction(L, L_GetGcState);
        lua_setglobal(L, "getgc_state");
        lua_pushcfunction(L, L_SetGc);
        lua_setglobal(L, "setgc");
    }

    void ExecuteSource(const std::string& source)
    {
        std::lock_guard<std::mutex> lock(g_lua_mu);
        if (!g_L)
        {
            g_L = luaL_newstate();
            if (!g_L)
            {
                LogLine("luaL_newstate failed");
                return;
            }
            luaL_openlibs(g_L);
            Install(g_L);
        }
        if (luaL_loadstring(g_L, source.c_str()) != LUA_OK)
        {
            const char* err = lua_tostring(g_L, -1);
            LogLine(err ? err : "compile error");
            lua_pop(g_L, 1);
            return;
        }
        if (lua_pcall(g_L, 0, 0, 0) != LUA_OK)
        {
            const char* err = lua_tostring(g_L, -1);
            LogLine(err ? err : "runtime error");
            lua_pop(g_L, 1);
            return;
        }
        LogLine("executed");
    }

    std::filesystem::path ScriptsDir()
    {
        char profile[MAX_PATH]{};
        const DWORD n = GetEnvironmentVariableA("USERPROFILE", profile, MAX_PATH);
        std::filesystem::path dir = (n > 0) ? std::filesystem::path(profile) / "Documents" / "Module" / "scripts"
                                            : std::filesystem::path("scripts");
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return dir;
    }

    void RefreshScripts()
    {
        g_scripts.clear();
        const auto dir = ScriptsDir();
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
        {
            if (!entry.is_regular_file())
                continue;
            const auto ext = entry.path().extension().string();
            if (_stricmp(ext.c_str(), ".lua") != 0 && _stricmp(ext.c_str(), ".luau") != 0)
                continue;
            std::ifstream in(entry.path(), std::ios::binary);
            std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            g_scripts.push_back({ entry.path().filename().string(), std::move(text) });
        }
    }

    void SaveActive()
    {
        std::string name = g_script_name[0] ? g_script_name : "untitled.lua";
        if (name.size() < 4 || _stricmp(name.c_str() + name.size() - 4, ".lua") != 0)
            name += ".lua";
        const auto path = ScriptsDir() / name;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << g_source;
        RefreshScripts();
        LogLine("saved " + name);
    }

    void DragWindow(float header_h, float right_reserve)
    {
        const ImVec2 pos = ImGui::GetWindowPos();
        const float width = ImMax(1.f, ImGui::GetWindowSize().x - right_reserve);
        ImGui::SetCursorScreenPos(pos);
        ImGui::InvisibleButton("##drag", ImVec2(width, header_h));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
            ImGui::SetWindowPos(pos + ImGui::GetIO().MouseDelta);
    }

    void CloseButton(bool* open)
    {
        const ImVec2 wpos = ImGui::GetWindowPos();
        const ImVec2 wsize = ImGui::GetWindowSize();
        const ImVec2 bmin(wpos.x + wsize.x - 28.f, wpos.y + 10.f);
        ImGui::SetCursorScreenPos(bmin);
        if (ImGui::InvisibleButton("##close", ImVec2(16.f, 16.f)) && open)
            *open = false;
        const bool hovered = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImU32 col = hovered ? (ImU32)gui.text.to_im_color() : (ImU32)gui.text_disabled.to_im_color();
        dl->AddLine(bmin + ImVec2(3.f, 3.f), bmin + ImVec2(13.f, 13.f), col, hovered ? 1.7f : 1.3f);
        dl->AddLine(bmin + ImVec2(13.f, 3.f), bmin + ImVec2(3.f, 13.f), col, hovered ? 1.7f : 1.3f);
    }

    void PaintMenuPlate()
    {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        if (!window)
            return;
        ImVec4 body = gui.panel_body.to_vec4(1.f, false);
        body.w = 0.96f;
        ImVec4 edge = gui.border.to_vec4(1.f, false);
        edge.w = ImMax(edge.w, 0.18f);
        const float rounding = 16.f * ImMax(1.f, gui.m_scale);
        window->DrawList->AddRectFilled(window->Pos, window->Pos + window->Size, ImGui::GetColorU32(body), rounding);
        window->DrawList->AddRect(window->Pos, window->Pos + window->Size, ImGui::GetColorU32(edge), rounding, 0, 1.f);
    }

    bool MenuPill(const char* label, const char* popup)
    {
        const ImVec2 text = ImGui::CalcTextSize(label);
        const ImVec2 size(text.x + 18.f, 24.f);
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const bool hovered = ImGui::IsMouseHoveringRect(cursor, cursor + size);
        const bool open = ImGui::IsPopupOpen(popup);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (hovered || open)
            dl->AddRectFilled(cursor, cursor + size, ImGui::GetColorU32(ui::colors::bg_hover), 8.f);
        const bool clicked = ImGui::InvisibleButton(label, size);
        if (clicked)
            ImGui::OpenPopup(popup);
        dl->AddText(ImVec2(cursor.x + 9.f, cursor.y + (size.y - text.y) * 0.5f),
            (hovered || open) ? ImGui::GetColorU32(ui::colors::text) : ImGui::GetColorU32(ui::colors::text_disabled),
            label);
        return clicked;
    }

    bool ValidPos(const SDK::Vector3& p)
    {
        return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)
            && !(p.x == 0.f && p.y == 0.f && p.z == 0.f);
    }

    void TeleportTo(const SDK::Player& target)
    {
        if (!Driver || !Globals::LocalPlayer.HumanoidRootPart.Address)
            return;
        SDK::Vector3 pos{};
        const std::uintptr_t part = target.HumanoidRootPart.Address ? target.HumanoidRootPart.Address
            : (target.UpperTorso.Address ? target.UpperTorso.Address : target.Head.Address);
        if (!part)
            return;
        pos = SDK::Part(part).Get_PartPosition();
        if (!ValidPos(pos))
            return;
        const std::uint64_t hrp = Globals::LocalPlayer.HumanoidRootPart.Address;
        const SDK::Vector3 dst{ pos.x, pos.y + 3.f, pos.z };
        std::thread([hrp, dst]() {
            const std::uint64_t prim = Driver->Read<std::uint64_t>(hrp + Offsets::BasePart::Primitive);
            if (!prim)
                return;
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity, SDK::Vector3{});
            Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, dst);
        }).detach();
    }

    void Spectate(std::uint64_t key)
    {
        if (!Driver || !Globals::Camera.Address)
            return;
        SDK::Camera cam(Globals::Camera.Address);
        if (key == 0)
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
            if (Globals::Entity_Key(player) != key && player.UserID != key)
                continue;
            const std::uintptr_t subject = player.Humanoid.Address ? player.Humanoid.Address : player.Head.Address;
            if (subject)
                cam.Set_Subject(subject);
            break;
        }
    }
}

void LuaExec::Render()
{
    if (!Globals::Settings::Lua_Executor || !(Graphic && Graphic->Running))
        return;

    static bool loaded = false;
    if (!loaded)
    {
        RefreshScripts();
        loaded = true;
    }

    ui::PushFloatingPanelStyle();
    ImGui::SetNextWindowSize(ImVec2(860.f, 560.f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(640.f, 420.f), ImGui::GetIO().DisplaySize);
    ImGui::SetNextWindowPos(ImVec2(80.f, 80.f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Lua", &Globals::Settings::Lua_Executor,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse))
    {
        ImGui::End();
        ui::PopFloatingPanelStyle();
        return;
    }

    PaintMenuPlate();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const float header_h = 34.f;
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + header_h), (ImU32)gui.panel_top.to_im_color(1.f, false), 16.f, ImDrawFlags_RoundCornersTop);
    dl->AddText(ImVec2(pos.x + 14.f, pos.y + 8.f), (ImU32)gui.accent_color.to_im_color(), "module  ·  luau");
    DragWindow(header_h, 72.f);
    CloseButton(&Globals::Settings::Lua_Executor);

    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - 64.f, pos.y + 6.f));
    if (ImGui::InvisibleButton("##lua_play", ImVec2(24.f, 22.f)))
        ExecuteSource(g_source);
    {
        const ImVec2 p = ImGui::GetItemRectMin();
        const ImVec2 c(p.x + 12.f, p.y + 11.f);
        dl->AddTriangleFilled(ImVec2(c.x - 4.f, c.y - 6.f), ImVec2(c.x - 4.f, c.y + 6.f), ImVec2(c.x + 7.f, c.y), ImGui::GetColorU32(ui::colors::text));
    }

    ImGui::SetCursorPos(ImVec2(12.f, header_h + 8.f));
    MenuPill("File", "##lua_file");
    if (ImGui::BeginPopup("##lua_file"))
    {
        if (ImGui::MenuItem("New Script"))
        {
            g_source[0] = 0;
            strncpy_s(g_script_name, "untitled.lua", _TRUNCATE);
        }
        if (ImGui::MenuItem("Save"))
            SaveActive();
        if (ImGui::MenuItem("Refresh"))
            RefreshScripts();
        ImGui::EndPopup();
    }
    ImGui::SameLine(0.f, 4.f);
    MenuPill("Run", "##lua_run");
    if (ImGui::BeginPopup("##lua_run"))
    {
        if (ImGui::MenuItem("Execute"))
            ExecuteSource(g_source);
        if (ImGui::MenuItem("Clear Output"))
            g_log.clear();
        ImGui::EndPopup();
    }
    ImGui::SameLine(0.f, 4.f);
    MenuPill("View", "##lua_view");
    if (ImGui::BeginPopup("##lua_view"))
    {
        ImGui::TextDisabled("getgc(type)  setgc(obj, offset, type, value)");
        ImGui::EndPopup();
    }

    ImGui::SetCursorPos(ImVec2(12.f, header_h + 42.f));
    const float body_h = size.y - header_h - 54.f;
    ImGui::BeginChild("##lua_scripts", ImVec2(180.f, body_h), true);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(Accent()), "scripts");
    if (g_scripts.empty())
        ImGui::TextDisabled("no scripts");
    for (int i = 0; i < (int)g_scripts.size(); ++i)
    {
        if (ImGui::Selectable(g_scripts[(size_t)i].name.c_str(), false))
        {
            strncpy_s(g_script_name, g_scripts[(size_t)i].name.c_str(), _TRUNCATE);
            strncpy_s(g_source, g_scripts[(size_t)i].text.c_str(), _TRUNCATE);
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("##lua_right", ImVec2(0.f, body_h), false);
    ImGui::BeginChild("##lua_editor", ImVec2(0.f, body_h * 0.62f), true);
    ImGui::InputTextMultiline("##src", g_source, IM_ARRAYSIZE(g_source), ImVec2(-1.f, -1.f), ImGuiInputTextFlags_AllowTabInput);
    ImGui::EndChild();
    ImGui::TextDisabled("output");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 90.f);
    if (ImGui::SmallButton("Copy"))
        ImGui::SetClipboardText(g_log.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear"))
        g_log.clear();
    ImGui::BeginChild("##lua_out", ImVec2(0.f, 0.f), true);
    if (g_log.empty())
        ImGui::TextDisabled("No output yet");
    else
        ImGui::TextUnformatted(g_log.c_str());
    ImGui::EndChild();
    ImGui::EndChild();

    ImGui::End();
    ui::PopFloatingPanelStyle();
}

void LuaExec::RenderPlayerList()
{
    if (!Globals::Settings::Playerlist_Enabled || !(Graphic && Graphic->Running))
        return;

    static std::uint64_t selected = 0;
    static std::uint64_t spectating = 0;

    ui::PushFloatingPanelStyle();
    ImGui::SetNextWindowSize(ImVec2(340.f, 460.f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(280.f, 280.f), ImVec2(520.f, 800.f));
    ImGui::SetNextWindowPos(ImVec2(120.f, 120.f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Player List", &Globals::Settings::Playerlist_Enabled,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse))
    {
        ImGui::End();
        ui::PopFloatingPanelStyle();
        return;
    }

    PaintMenuPlate();
    const auto snapshot = Globals::Player_Cache.get();
    int shown = 0;
    int total = 0;
    if (snapshot)
    {
        for (const auto& player : *snapshot)
        {
            if (player.Name.empty() || (player.UserID & (1ULL << 63)))
                continue;
            ++total;
        }
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pos = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const float header_h = 36.f;
    const float footer_h = 48.f;
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + header_h), (ImU32)gui.panel_top.to_im_color(1.f, false), 16.f, ImDrawFlags_RoundCornersTop);
    dl->AddText(ImVec2(pos.x + 14.f, pos.y + 9.f), (ImU32)gui.text.to_im_color(), "Player List");
    DragWindow(header_h, 36.f);
    CloseButton(&Globals::Settings::Playerlist_Enabled);

    const float list_top = pos.y + header_h + 6.f;
    const float list_h = ImMax(80.f, size.y - header_h - footer_h - 10.f);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + 8.f, list_top));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
    ImGui::BeginChild("##plist", ImVec2(size.x - 16.f, list_h), false);
    ImDrawList* rows = ImGui::GetWindowDrawList();
    const SDK::Player* picked = nullptr;
    if (snapshot)
    {
        std::vector<std::uint64_t> avatars;
        for (const auto& player : *snapshot)
        {
            if (player.UserID && !(player.UserID & (1ULL << 63)))
                avatars.push_back(player.UserID);
        }
        if (!avatars.empty())
        {
            AvatarCache::Preload(avatars.data(), (int)avatars.size(), false);
            AvatarCache::Tick(avatars.data(), (int)avatars.size());
        }

        for (const auto& player : *snapshot)
        {
            if (player.Name.empty() || (player.UserID & (1ULL << 63)))
                continue;
            const std::uint64_t key = Globals::Entity_Key(player);
            if (!key)
                continue;
            ++shown;
            const bool is_sel = key == selected;
            const float row_h = 48.f;
            const ImVec2 row = ImGui::GetCursorScreenPos();
            const float row_w = ImMax(1.f, ImGui::GetContentRegionAvail().x);
            ImGui::PushID((int)key);
            if (ImGui::InvisibleButton("##row", ImVec2(row_w, row_h)) && !player.Local_Player)
                selected = key;
            if (is_sel || ImGui::IsItemHovered())
            {
                ImVec4 fill = is_sel ? gui.accent_color.to_vec4(1.f, false) : gui.button_hovered.to_vec4(1.f, false);
                fill.w = is_sel ? 0.28f : ImMax(fill.w, 0.12f);
                rows->AddRectFilled(row, ImVec2(row.x + row_w, row.y + row_h), ImGui::GetColorU32(fill), 10.f);
                if (is_sel)
                    rows->AddRectFilled(row, ImVec2(row.x + 3.f, row.y + row_h), (ImU32)gui.accent_color.to_im_color(), 10.f, ImDrawFlags_RoundCornersLeft);
            }
            const std::uint64_t uid = (player.UserID && !(player.UserID & (1ULL << 63))) ? player.UserID : 0;
            ID3D11ShaderResourceView* avatar = uid ? AvatarCache::Get(uid) : nullptr;
            const ImVec2 av(row.x + 8.f, row.y + 8.f);
            if (avatar)
                rows->AddImageRounded((ImTextureID)avatar, av, av + ImVec2(32.f, 32.f), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 16.f);
            else
                rows->AddRectFilled(av, av + ImVec2(32.f, 32.f), (ImU32)gui.frame_active.to_im_color(1.f, false), 16.f);

            const std::string& label = player.Display_Name.empty() ? player.Name : player.Display_Name;
            rows->AddText(ImVec2(av.x + 40.f, row.y + 4.f), (ImU32)gui.text.to_im_color(), label.c_str());

            char hp[32];
            std::snprintf(hp, sizeof(hp), "%.0f HP", player.Health);
            const ImVec2 hp_sz = ImGui::CalcTextSize(hp);
            const float max_hp = player.MaxHealth > 1.f ? player.MaxHealth : 100.f;
            const float frac = ImClamp(player.Health / max_hp, 0.f, 1.f);
            const ImVec2 bar0(av.x + 40.f, row.y + 26.f);
            const ImVec2 bar1(row.x + row_w - hp_sz.x - 16.f, row.y + 34.f);
            rows->AddRectFilled(bar0, bar1, (ImU32)gui.frame_inactive.to_im_color(1.f, false), 4.f);
            rows->AddRectFilled(bar0, ImVec2(bar0.x + ImMax(0.f, bar1.x - bar0.x) * frac, bar1.y), IM_COL32(72, 196, 92, 255), 4.f);
            rows->AddText(ImVec2(bar1.x + 8.f, row.y + 20.f), (ImU32)gui.text_disabled.to_im_color(), hp);
            if (is_sel)
                picked = &player;
            ImGui::PopID();
        }
    }
    if (shown == 0)
        ImGui::TextDisabled("No players");
    ImGui::EndChild();
    ImGui::PopStyleColor();

    char count_final[32];
    std::snprintf(count_final, sizeof(count_final), "%d / %d", shown, total);
    const ImVec2 count_sz = ImGui::CalcTextSize(count_final);
    dl->AddText(ImVec2(pos.x + size.x - count_sz.x - 36.f, pos.y + 9.f), (ImU32)gui.text_disabled.to_im_color(), count_final);

    ImGui::SetCursorScreenPos(ImVec2(pos.x + 12.f, pos.y + size.y - footer_h + 8.f));
    const float button_w = (size.x - 32.f) * 0.5f;
    ImGui::BeginDisabled(picked == nullptr);
    if (ImGui::Button("Teleport", ImVec2(button_w, 0.f)) && picked)
        TeleportTo(*picked);
    ImGui::SameLine();
    const bool watching = picked && spectating != 0 && spectating == Globals::Entity_Key(*picked);
    if (ImGui::Button(watching ? "Unspectate" : "Spectate", ImVec2(button_w, 0.f)) && picked)
    {
        if (watching)
        {
            spectating = 0;
            Spectate(0);
        }
        else
        {
            spectating = Globals::Entity_Key(*picked);
            Spectate(spectating);
        }
    }
    ImGui::EndDisabled();

    ImGui::End();
    ui::PopFloatingPanelStyle();
}
