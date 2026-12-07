#pragma once

#include "compat/math.h"
#include <imgui.h>

#include <cstdint>

namespace cheat {

struct mesh_chams_settings_t {
	bool enabled = false;
	int gpu_shader = 1;
	int mode = 4;
	bool occlusion = false;
	int occluded_mode = 0;
	bool outline_enabled = false;
	int outline_style = 0;
	int parsing_type = 0; // 0 = Memory (MCP), 1 = API
	float fill_color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float fresnel_color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float occluded_color[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
	float occluded_fresnel[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
	float outline_color[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	float fresnel_power = 2.5f;
	float outline_fade = 1.8f;
	float glow_strength = 1.0f;
	float head_scale = 1.0f;
	float client_head_scale = 1.0f;
};

inline mesh_chams_settings_t mesh_chams_settings_object{};
inline mesh_chams_settings_t* mesh_chams_settings = &mesh_chams_settings_object;

namespace mesh_chams {

// Pixel origin of the Roblox client on the overlay (ClientToScreen). ImGui path only.
void set_screen_origin(float origin_x, float origin_y);

void draw(
	ImDrawList* dl,
	std::uint64_t character,
	const math::matrix4x4& view,
	const math::vector2& viewport,
	float scale_x,
	float scale_y,
	ImU32 fill_col,
	bool is_local = false);

const char* const* outline_style_names();
int outline_style_name_count();

const char* const* parsing_type_names();
int parsing_type_name_count();

bool expand_bounds(
	std::uint64_t character,
	const math::matrix4x4& view,
	const math::vector2& viewport,
	float scale_x,
	float scale_y,
	float& min_x, float& max_x,
	float& min_y, float& max_y,
	math::vector3& wmin, math::vector3& wmax);

} // namespace mesh_chams
} // namespace cheat
