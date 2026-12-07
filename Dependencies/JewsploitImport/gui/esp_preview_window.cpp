#include "pch.h"
#include "esp_preview_window.h"
#include "widgets/text.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "features/visuals/ESPPreview.h"
#include "EspPreview/Arsenal/EspPreview.h"
#include "app/Graphics.h"
#include "Globals.hxx"
#include "kerosene_bridge/JewsploitBridge.h"

namespace gui
{
    static bool s_force_dock = true;

    void reset_esp_preview_dock()
    {
        s_force_dock = true;
    }

    void render_esp_preview_window(bool* open, ImVec2 anchor_pos, ImVec2 anchor_size)
    {
        if (!open || !*open)
            return;

        constexpr float gap = 6.f;
        constexpr float win_round = 22.f;
        // Tight inset so the floating preview can sit flush / higher beside the menu.
        constexpr float inset = 2.f;
        constexpr float tex_w = 480.f;
        constexpr float tex_h = 640.f;
        constexpr float inner_h = 456.f;
        constexpr float inner_w = inner_h * (tex_w / tex_h);
        constexpr float win_w = inner_w + inset * 2.f;
        constexpr float win_h = inner_h + inset * 2.f;

        // Align to menu top (no extra downward offset from chrome bumpers).
        ImVec2 dock(anchor_pos.x + anchor_size.x + gap, anchor_pos.y);
        const ImGuiIO& io = ImGui::GetIO();
        if (dock.x + win_w > io.DisplaySize.x - 8.f)
            dock.x = anchor_pos.x - gap - win_w;
        if (dock.x < 8.f)
            dock.x = 8.f;
        if (dock.y < 8.f)
            dock.y = 8.f;

        if (s_force_dock)
        {
            ImGui::SetNextWindowPos(dock, ImGuiCond_Always);
            s_force_dock = false;
        }
        ImGui::SetNextWindowSize(ImVec2(win_w, win_h), ImGuiCond_Always);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, win_round);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.f, 0.f, 0.f, 0.f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.f, 0.f, 0.f, 0.f));
        bool visible = ImGui::Begin("##esp_preview_window", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar
            | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoFocusOnAppearing
            | ImGuiWindowFlags_NoBackground);
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);

        if (!visible)
        {
            ImGui::End();
            return;
        }

        ImVec2 wp = ImGui::GetWindowPos();
        ImVec2 ws = ImGui::GetWindowSize();

        ImGui::SetCursorScreenPos(wp);
        ImGui::InvisibleButton("##esp_preview_drag", ImVec2(ws.x, inset + 4.f));
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        {
            const ImVec2 delta = ImGui::GetIO().MouseDelta;
            ImGui::SetWindowPos(ImVec2(wp.x + delta.x, wp.y + delta.y));
            wp = ImGui::GetWindowPos();
            ws = ImGui::GetWindowSize();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);

        const float body_w = inner_w;
        const float body_h = inner_h;
        const float body_x = (ws.x - body_w) * 0.5f;
        const float body_y = (ws.y - body_h) * 0.5f;
        const ImVec2 body_min(wp.x + body_x, wp.y + body_y);
        const ImVec2 body_max(body_min.x + body_w, body_min.y + body_h);

        // Expand clip so rounded AA isn't cut square by the window clip.
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(body_min - ImVec2(2.f, 2.f), body_max + ImVec2(2.f, 2.f), false);

        ImGui::SetCursorScreenPos(body_min);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, win_round);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
        jp_imgui::BeginChild("##esp_preview_body", ImVec2(body_w, body_h), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
        JewsploitBridge::SyncDeviceFromChronic();
        JewsploitBridge::SyncVisualSettingsFromChronic();
        Globals::Visuals::Esp_Preview_Mode = 1;
        ArsenalEspPreview::RenderImGui(Cheat::Core::g_Device, Cheat::Core::g_DeviceContext);
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);

        dl->PopClipRect();

        ImGui::End();
    }
}
