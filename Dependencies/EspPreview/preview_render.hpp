#pragma once
#include <string>
#include "imgui.h"

struct c_avatar_3d_data;
struct c_obj_model;

// Renders the parsed 3D avatar into the preview canvas. yaw_delta is added to
// the per-user turntable angle this frame (e.g. from mouse drag); when
// dragging is true the automatic spin pauses. On success fills the projected
// box that ESP overlays should be drawn onto. Returns true when something was
// actually rastered this frame.
bool Render_Esp_Avatar(ImDrawList* draw, const std::string& user_id,
    c_avatar_3d_data* data, c_obj_model& model,
    const ImVec2& canvas_min, const ImVec2& canvas_max,
    ImVec2& out_box_min, ImVec2& out_box_max,
    float yaw_delta, bool dragging);
