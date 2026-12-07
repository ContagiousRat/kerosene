#pragma once

#include "imgui.h"

namespace gui
{
    void reset_esp_preview_dock();
    void render_esp_preview_window(bool* open, ImVec2 anchor_pos, ImVec2 anchor_size);
}
