#pragma once

#include <cstdint>
#include <string>

#include <d3d11.h>
#include "compat/math.h"

namespace cheat {
namespace mesh_dx_shader {

bool init(ID3D11Device* device, ID3D11DeviceContext* context);
bool ready();
void shutdown();
void resize(unsigned width, unsigned height);

void begin_frame(const math::matrix4x4& view, const math::vector3& camera, float time);
void set_view(const math::matrix4x4& view, const math::vector3& camera);
// Map NDC into the Roblox client rect on the fullscreen overlay (same as ESP).
void set_screen_rect(float left, float top, float width, float height);
void queue_mesh(const std::string& mesh_id, const math::matrix4x4& world);
void queue_box(const math::matrix4x4& world);
void flush(ID3D11RenderTargetView* rtv);

const char* const* mode_names();
int mode_name_count();

} // namespace mesh_dx_shader
} // namespace cheat
