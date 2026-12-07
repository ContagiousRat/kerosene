#include "preview_render.hpp"
#include "main_api.hpp"
#include "parsers/obj_parser.hpp"
#include "parsers/mtl_parser.hpp"
#include "texture/texture_cache.hpp"

#include <unordered_map>
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <chrono>

namespace {

struct s_vertex_view {
    float x = 0.0f; // screen-space horizontal
    float y = 0.0f; // screen-space vertical
    float d = 0.0f; // eye-space depth (larger = farther from the eye)
    bool b = false; // behind camera
};

struct s_raster_vert {
    float sx = 0.0f;
    float sy = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
};

struct s_face_data {
    c_obj_material material;
    int uv_index[3] = { 0, 0, 0 };
    s_vertex_view sv[3]{};
    s_raster_vert rv[3]{};
    float depth = 0.0f;
    float nx = 0.0f, ny = 0.0f, nz = 0.0f;
};

inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

void project_to_screen(const float* p, const float* right, const float* up, const float* dir,
    float dist, float center_x, float center_y, float focal, float& sx, float& sy, float& d) {
    d = dist + (p[0] * dir[0] + p[1] * dir[1] + p[2] * dir[2]);
    const float x = p[0] * right[0] + p[1] * right[1] + p[2] * right[2];
    const float y = p[0] * up[0] + p[1] * up[1] + p[2] * up[2];
    const float inv_d = (d > 0.0001f) ? (focal / d) : 0.0f;
    sx = center_x + x * inv_d;
    sy = center_y - y * inv_d;
}

bool is_inside_triangle(float px, float py,
    const s_raster_vert& a, const s_raster_vert& b, const s_raster_vert& c, float& w0, float& w1, float& w2) {
    const float ax = b.sx - a.sx, ay = b.sy - a.sy;
    const float bx = c.sx - a.sx, by = c.sy - a.sy;
    const float px_a = px - a.sx, py_a = py - a.sy;
    const float d = ax * by - ay * bx;
    if (d > -1e-6f && d < 1e-6f)
        return false;
    w0 = (px_a * by - py_a * bx) / d;
    w1 = (px_a * -ay + py_a * ax) / d;
    w2 = 1.0f - w0 - w1;
    return (w0 >= -0.0001f && w1 >= -0.0001f && w2 >= -0.0001f);
}

}

bool Render_Esp_Avatar(ImDrawList* draw, const std::string& user_id,
    c_avatar_3d_data* data, c_obj_model& model,
    const ImVec2& canvas_min, const ImVec2& canvas_max,
    ImVec2& out_box_min, ImVec2& out_box_max,
    float yaw_delta, bool dragging) {
    if (!draw || !data || !model.valid || model.vertices.empty() || model.faces.empty()) {
        return false;
    }

    const float dt = ImGui::GetIO().DeltaTime > 0.0f ? ImGui::GetIO().DeltaTime : (1.0f / 60.0f);

    static std::unordered_map<std::string, float> angles;
    float& angle = angles[user_id];
    angle += yaw_delta;
    if (!dragging) {
        angle += dt * 0.4f;
    }
    const float two_pi = 6.28318530f;
    while (angle > two_pi) angle -= two_pi;
    while (angle < -two_pi) angle += two_pi;

    const float cos_a = std::cos(angle);
    const float sin_a = std::sin(angle);

    const float aabb_min_x = data->aabb.min[0], aabb_max_x = data->aabb.max[0];
    const float aabb_min_y = data->aabb.min[1], aabb_max_y = data->aabb.max[1];
    const float aabb_min_z = data->aabb.min[2], aabb_max_z = data->aabb.max[2];

    const float ex = aabb_max_x - aabb_min_x;
    const float ey = aabb_max_y - aabb_min_y;
    const float ez = aabb_max_z - aabb_min_z;
    const float max_dim = (std::max)((std::max)(ex, ey), ez);
    if (max_dim <= 0.0001f) {
        return false;
    }

    const float cx = (aabb_min_x + aabb_max_x) * 0.5f;
    const float cy = (aabb_min_y + aabb_max_y) * 0.5f;
    const float cz = (aabb_min_z + aabb_max_z) * 0.5f;

    float dir_x = data->camera.direction[0];
    float dir_y = data->camera.direction[1];
    float dir_z = data->camera.direction[2];
    {
        const float dlen = std::sqrt(dir_x * dir_x + dir_y * dir_y + dir_z * dir_z);
        if (dlen > 0.0001f) {
            dir_x /= dlen; dir_y /= dlen; dir_z /= dlen;
        } else {
            dir_x = 0.0f; dir_y = 0.0f; dir_z = -1.0f;
        }
    }

    float up_x = 0.0f, up_y = 1.0f, up_z = 0.0f;
    if (std::fabs(dir_y) > 0.999f) {
        up_x = 0.0f; up_y = 0.0f; up_z = 1.0f;
    }

    float right_x = dir_y * up_z - dir_z * up_y;
    float right_y = dir_z * up_x - dir_x * up_z;
    float right_z = dir_x * up_y - dir_y * up_x;
    {
        const float rlen = std::sqrt(right_x * right_x + right_y * right_y + right_z * right_z);
        if (rlen > 0.0001f) {
            right_x /= rlen; right_y /= rlen; right_z /= rlen;
        } else {
            right_x = 1.0f; right_y = 0.0f; right_z = 0.0f;
        }
    }

    const float tu_x = right_y * dir_z - right_z * dir_y;
    const float tu_y = right_z * dir_x - right_x * dir_z;
    const float tu_z = right_x * dir_y - right_y * dir_x;

    const float canvas_w = canvas_max.x - canvas_min.x;
    const float canvas_h = canvas_max.y - canvas_min.y;
    if (canvas_w <= 1.0f || canvas_h <= 1.0f) {
        return false;
    }

    const float center_x = (canvas_min.x + canvas_max.x) * 0.5f;
    const float center_y = (canvas_min.y + canvas_max.y) * 0.5f;
    const float focal = canvas_h * 0.5f;
    const float dist = max_dim * 0.78f;

    const size_t vert_count = model.vertices.size();
    const size_t face_count = model.faces.size();

    std::vector<s_vertex_view> view(vert_count);
    float box_min_x = 1e9f, box_min_y = 1e9f, box_max_x = -1e9f, box_max_y = -1e9f;

    const float cam_right[3] = { right_x, right_y, right_z };
    const float cam_up[3] = { tu_x, tu_y, tu_z };
    const float cam_dir[3] = { dir_x, dir_y, dir_z };

    for (size_t i = 0; i < vert_count; ++i) {
        const c_obj_vertex& v = model.vertices[i];

        const float rx = v.x - cx;
        const float ry = v.y - cy;
        const float rz = v.z - cz;

        const float px = rx * cos_a + rz * sin_a;
        const float py = ry;
        const float pz = -rx * sin_a + rz * cos_a;

        const float p[3] = { px, py, pz };
        float sx, sy, dd;
        project_to_screen(p, cam_right, cam_up, cam_dir, dist, center_x, center_y, focal, sx, sy, dd);

        s_vertex_view& out = view[i];
        out.x = sx;
        out.y = sy;
        out.d = dd;
        out.b = (dd < 0.1f);
    }

    bool any_screen = false;
    for (size_t i = 0; i < vert_count; ++i) {
        const s_vertex_view& vn = view[i];
        if (!vn.b) {
            any_screen = true;
        }
        if (!vn.b) {
            box_min_x = (std::min)(box_min_x, vn.x);
            box_min_y = (std::min)(box_min_y, vn.y);
            box_max_x = (std::max)(box_max_x, vn.x);
            box_max_y = (std::max)(box_max_y, vn.y);
        }
    }

    if (!any_screen) {
        return false;
    }

    const float soft_pad = 8.0f;
    float raster_clamp_min_x = canvas_min.x - soft_pad;
    float raster_clamp_min_y = canvas_min.y - soft_pad;
    float raster_clamp_max_x = canvas_max.x + soft_pad;
    float raster_clamp_max_y = canvas_max.y + soft_pad;

    const float foot_x = cx;
    const float foot_z = cz;
    const float foot_yy = aabb_min_y;
    {
        const float fpos[3] = { foot_x, foot_yy, foot_z };
        float fsx, fsy, ffd;
        project_to_screen(fpos, cam_right, cam_up, cam_dir, dist, center_x, center_y, focal, fsx, fsy, ffd);
        if (!(ffd < 0.1f)) {
            const float shadow_r = max_dim * 0.34f * focal / dist;
            const ImU32 s1 = IM_COL32(0, 0, 0, 44);
            const ImU32 s2 = IM_COL32(0, 0, 0, 62);
            const ImU32 s3 = IM_COL32(0, 0, 0, 42);
            draw->AddCircleFilled(ImVec2(fsx, fsy), shadow_r * 1.35f, s1, 48);
            draw->AddCircleFilled(ImVec2(fsx, fsy), shadow_r * 0.92f, s2, 40);
            draw->AddCircleFilled(ImVec2(fsx, fsy), shadow_r * 0.55f, s3, 32);
        }
    }

    const float kd_x = -dir_x * 0.75f + tu_x * 0.45f + right_x * 0.2f;
    const float kd_y = -dir_y * 0.75f + tu_y * 0.45f + right_y * 0.2f;
    const float kd_z = -dir_z * 0.75f + tu_z * 0.45f + right_z * 0.2f;

    const float rd_x = dir_x * 0.6f + tu_x * 0.15f - right_x * 0.5f;
    const float rd_y = dir_y * 0.6f + tu_y * 0.15f - right_y * 0.5f;
    const float rd_z = dir_z * 0.6f + tu_z * 0.15f - right_z * 0.5f;

    std::vector<s_face_data> faces;
    faces.reserve(face_count);
    for (size_t fi = 0; fi < face_count; ++fi) {
        const c_obj_face& face = model.faces[fi];
        if (face.vertex_indices.size() < 3) continue;

        s_face_data fd;

        auto mit = model.materials.find(face.material_name);
        if (mit != model.materials.end()) {
            fd.material = mit->second;
        } else {
            fd.material = c_obj_material();
        }

        bool valid = true;
        for (int v = 0; v < 3; ++v) {
            const int pi = face.vertex_indices[v];
            if (pi < 0 || pi >= static_cast<int>(vert_count)) { valid = false; break; }
            const int ui = (v < static_cast<int>(face.texcoord_indices.size()))
                ? face.texcoord_indices[v] : -1;
            if (ui < 0 || ui >= static_cast<int>(model.tex_coords.size())) {
                fd.uv_index[v] = -1;
            } else {
                fd.uv_index[v] = ui;
            }
            fd.sv[v] = view[pi];
            fd.rv[v].sx = view[pi].x;
            fd.rv[v].sy = view[pi].y;
            if (view[pi].b) valid = false;
        }
        if (!valid) continue;

        const float nxr = face.normal[0] * cos_a + face.normal[2] * sin_a;
        const float nyr = face.normal[1];
        const float nzr = -face.normal[0] * sin_a + face.normal[2] * cos_a;
        const float nlen = std::sqrt(nxr * nxr + nyr * nyr + nzr * nzr);
        if (nlen > 0.0001f) {
            fd.nx = nxr / nlen; fd.ny = nyr / nlen; fd.nz = nzr / nlen;
        } else {
            fd.nx = 0.0f; fd.ny = 1.0f; fd.nz = 0.0f;
        }

        for (int v = 0; v < 3; ++v) {
            const int ui = fd.uv_index[v];
            if (ui >= 0 && ui < static_cast<int>(model.tex_coords.size())) {
                fd.rv[v].u = clampf(model.tex_coords[ui].u, 0.0f, 1.0f);
                fd.rv[v].v = clampf(model.tex_coords[ui].v, 0.0f, 1.0f);
            } else {
                fd.rv[v].u = 0.0f; fd.rv[v].v = 0.0f;
            }
        }

        fd.depth = (fd.sv[0].d + fd.sv[1].d + fd.sv[2].d) * (1.0f / 3.0f);
        faces.push_back(fd);
    }

    if (faces.empty()) {
        return false;
    }

    std::sort(faces.begin(), faces.end(), [](const s_face_data& a, const s_face_data& b) {
        return a.depth > b.depth;
    });

    c_avatar_3d_api& api = c_avatar_3d_api::get();

    int pixels_drawn = 0;

    for (const s_face_data& fd : faces) {
        const int tex_index = fd.material.texture_index;
        c_decoded_texture* tex = (tex_index >= 0)
            ? api.get_decoded_texture(user_id, tex_index)
            : nullptr;

        if (tex && tex->ready.load(std::memory_order_acquire) && !tex->pixels.empty()) {
        } else {
            tex = nullptr;
        }

        const float m_dr = fd.material.diffuse[0];
        const float m_dg = fd.material.diffuse[1];
        const float m_db = fd.material.diffuse[2];

        const float ndl_k = fd.nx * kd_x + fd.ny * kd_y + fd.nz * kd_z;
        const float ndl_r = fd.nx * rd_x + fd.ny * rd_y + fd.nz * rd_z;
        const float nup = fd.nx * tu_x + fd.ny * tu_y + fd.nz * tu_z;

        const float env = 0.58f + 0.42f * clampf((nup + 1.0f) * 0.5f, 0.0f, 1.0f);
        const float key = clampf(ndl_k, 0.0f, 1.0f);
        const float rim = clampf(ndl_r, 0.0f, 1.0f);

        const float lit_r = clampf((env * 0.80f + key * 0.82f) * 1.05f + rim * 0.12f, 0.0f, 1.3f);
        const float lit_g = clampf((env * 0.80f + key * 0.82f) * 0.97f + rim * 0.15f, 0.0f, 1.3f);
        const float lit_b = clampf((env * 0.80f + key * 0.82f) * 0.95f + rim * 0.22f, 0.0f, 1.3f);

        const float min_x = (std::max)(raster_clamp_min_x, std::min({ fd.rv[0].sx, fd.rv[1].sx, fd.rv[2].sx }));
        const float min_y = (std::max)(raster_clamp_min_y, std::min({ fd.rv[0].sy, fd.rv[1].sy, fd.rv[2].sy }));
        const float max_x = (std::min)(raster_clamp_max_x, std::max({ fd.rv[0].sx, fd.rv[1].sx, fd.rv[2].sx }));
        const float max_y = (std::min)(raster_clamp_max_y, std::max({ fd.rv[0].sy, fd.rv[1].sy, fd.rv[2].sy }));

        const int ix0 = (int)clampf(std::floor(min_x), raster_clamp_min_x, raster_clamp_max_x);
        const int iy0 = (int)clampf(std::floor(min_y), raster_clamp_min_y, raster_clamp_max_y);
        const int ix1 = (int)clampf(std::ceil(max_x), raster_clamp_min_x, raster_clamp_max_x);
        const int iy1 = (int)clampf(std::ceil(max_y), raster_clamp_min_y, raster_clamp_max_y);

        for (int iy = iy0; iy < iy1; ++iy) {
            for (int ix = ix0; ix < ix1; ++ix) {
                float w0, w1, w2;
                if (!is_inside_triangle(ix + 0.5f, iy + 0.5f, fd.rv[0], fd.rv[1], fd.rv[2], w0, w1, w2)) {
                    continue;
                }

                float tr = m_dr, tg = m_dg, tb = m_db, ta = 1.0f;
                if (tex) {
                    const float u = clampf(fd.rv[0].u * w0 + fd.rv[1].u * w1 + fd.rv[2].u * w2, 0.0f, 1.0f);
                    const float v = clampf(fd.rv[0].v * w0 + fd.rv[1].v * w1 + fd.rv[2].v * w2, 0.0f, 1.0f);
                    float sr, sg, sb, sa;
                    tex->sample(u, v, sr, sg, sb, sa);
                    tr *= sr; tg *= sg; tb *= sb; ta = sa;
                } else {
                    if (m_dr > 0.55f && m_dg > 0.55f && m_db > 0.55f) {
                        const float noise = 0.985f + 0.015f * std::sin(ix * 12.9898f + iy * 78.233f);
                        tr *= noise; tg *= noise; tb *= noise;
                    }
                }

                if (ta <= 0.003f) continue;

                const float r = tr * lit_r;
                const float g = tg * lit_g;
                const float b = tb * lit_b;
                const float A = ta;
                const int ir = (int)((std::min)(1.0f, r) * 255.0f);
                const int ig = (int)((std::min)(1.0f, g) * 255.0f);
                const int ib = (int)((std::min)(1.0f, b) * 255.0f);
                const int ia = (int)((std::min)(1.0f, A) * 255.0f);

                draw->AddRectFilled(
                    ImVec2((float)ix, (float)iy),
                    ImVec2((float)(ix + 1), (float)(iy + 1)),
                    IM_COL32(ir, ig, ib, ia));
                ++pixels_drawn;
            }
        }
    }

    out_box_min = ImVec2(box_min_x, box_min_y);
    out_box_max = ImVec2(box_max_x, box_max_y);
    return pixels_drawn > 0;
}
