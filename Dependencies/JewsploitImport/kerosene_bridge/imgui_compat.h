#pragma once

#include "imgui.h"

#ifndef ImGuiCol_NavCursor
#define ImGuiCol_NavCursor ImGuiCol_NavHighlight
#endif

namespace jp_imgui {

inline bool BeginChild(const char* id, const ImVec2& size, bool border,
    ImGuiWindowFlags flags = 0)
{
    return ImGui::BeginChild("", id, size, border, flags);
}

} // namespace jp_imgui
