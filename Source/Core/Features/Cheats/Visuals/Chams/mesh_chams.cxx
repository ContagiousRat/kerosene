#include "mesh_chams.h"
#include "mesh_cache.h"
#include "mesh_dx_shader.h"
#include "mesh_fetch.h"
#include "mesh_parser.h"
#include "Core/WebAuth/skStr.h"

#include "compat/sdk/c_base_part.h"
#include "compat/sdk/c_instance.h"
#include "compat/offsets.h"
#include "compat/memory.h"

#include <windows.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace cheat {
namespace mesh_chams {

namespace {
float g_screen_ox = 0.f;
float g_screen_oy = 0.f;
} // namespace

void set_screen_origin(float origin_x, float origin_y) {
	g_screen_ox = origin_x;
	g_screen_oy = origin_y;
}

namespace {

math::matrix4x4 mat3_to_mat4(const math::matrix3x3& r) {
	math::matrix4x4 out{};
	out.m[0] = r.m[0]; out.m[1] = r.m[1]; out.m[2] = r.m[2];
	out.m[4] = r.m[3]; out.m[5] = r.m[4]; out.m[6] = r.m[5];
	out.m[8] = r.m[6]; out.m[9] = r.m[7]; out.m[10] = r.m[8];
	out.m[15] = 1.f;
	return out;
}

bool w2s(const math::matrix4x4& m, const math::vector2& dim, float sx, float sy,
         const math::vector3& p, math::vector2& out) {
	float w = p.x * m.m[12] + p.y * m.m[13] + p.z * m.m[14] + m.m[15];
	if (w < 0.01f) return false;
	float x = p.x * m.m[0] + p.y * m.m[1] + p.z * m.m[2] + m.m[3];
	float y = p.x * m.m[4] + p.y * m.m[5] + p.z * m.m[6] + m.m[7];
	float inv = 1.f / w;
	x *= inv;
	y *= inv;
	// Same space as Visuals::ProjectWorld — client size + ClientToScreen origin.
	out.x = g_screen_ox + ((dim.x * 0.5f) + (x * dim.x * 0.5f)) * sx;
	out.y = g_screen_oy + ((dim.y * 0.5f) - (y * dim.y * 0.5f)) * sy;
	return true;
}

std::string read_mesh_id_at(std::uint64_t addr) {
	if (!(addr)) return {};
	auto s = memory->read_string(addr);
	if (!s.empty() && s != XS("Unknown").c_str()) return s;
	auto p = memory->read<std::uint64_t>(addr);
	if (!(p)) return {};
	s = memory->read_string(p);
	if (s == XS("Unknown").c_str()) return {};
	return s;
}

int body_part_index(const std::string& name) {
	if (name == XS("Torso").c_str() || name == XS("UpperTorso").c_str() || name == XS("LowerTorso").c_str()) return 1;
	if (name == XS("Left Arm").c_str() || name == XS("LeftUpperArm").c_str() || name == XS("LeftLowerArm").c_str() || name == XS("LeftHand").c_str()) return 2;
	if (name == XS("Right Arm").c_str() || name == XS("RightUpperArm").c_str() || name == XS("RightLowerArm").c_str() || name == XS("RightHand").c_str()) return 3;
	if (name == XS("Left Leg").c_str() || name == XS("LeftUpperLeg").c_str() || name == XS("LeftLowerLeg").c_str() || name == XS("LeftFoot").c_str()) return 4;
	if (name == XS("Right Leg").c_str() || name == XS("RightUpperLeg").c_str() || name == XS("RightLowerLeg").c_str() || name == XS("RightFoot").c_str()) return 5;
	return -1;
}

std::string find_character_mesh_id(std::uint64_t character, int body_part) {
	if (body_part < 0 || !(character)) return {};
	for (auto& c : sdk::c_instance(character).get_children()) {
		if (c.get_class_name() != XS("CharacterMesh").c_str()) continue;
		auto bp = memory->read<int>(c.address + Offsets::CharacterMesh::BodyPart);
		if (bp != body_part) continue;
		auto id = read_mesh_id_at(c.address + Offsets::CharacterMesh::MeshId);
		if (!id.empty()) return id;
	}
	return {};
}

bool is_r6_default_body(const std::string& name) {
	return name == XS("Torso").c_str() || name == XS("Left Arm").c_str() || name == XS("Right Arm").c_str() ||
	       name == XS("Left Leg").c_str() || name == XS("Right Leg").c_str();
}

const std::string& r6_default_body_url(const std::string& name) {
	static const std::unordered_map<std::string, std::string> urls = {
		{ XS("Torso").c_str(),     XS("rbxasset://avatar/meshes/torso.mesh").c_str()    },
		{ XS("Left Arm").c_str(),  XS("rbxasset://avatar/meshes/leftarm.mesh").c_str()  },
		{ XS("Right Arm").c_str(), XS("rbxasset://avatar/meshes/rightarm.mesh").c_str() },
		{ XS("Left Leg").c_str(),  XS("rbxasset://avatar/meshes/leftleg.mesh").c_str()  },
		{ XS("Right Leg").c_str(), XS("rbxasset://avatar/meshes/rightleg.mesh").c_str() },
	};
	auto it = urls.find(name);
	static const std::string empty;
	return it != urls.end() ? it->second : empty;
}

struct resolve_result {
	std::string mesh_id;
	math::vector3 scale{ 1.f, 1.f, 1.f };
	math::vector3 offset{ 0.f, 0.f, 0.f };
	bool fit_to_part{ false };
	bool is_special{ false };
	bool is_dynamic_head{ false };
};

resolve_result resolve(const mesh_parser::entry& e) {
	resolve_result r{};
	if (!e.part) return r;

	if (e.class_name == XS("MeshPart").c_str()) {
		r.mesh_id = read_mesh_id_at(e.part + Offsets::MeshPart::MeshId);
		r.fit_to_part = true;
	}

	if (e.special_mesh) {
		r.is_special = true;
		if (r.mesh_id.empty())
			r.mesh_id = read_mesh_id_at(e.special_mesh + Offsets::SpecialMesh::MeshId);
		r.scale = memory->read<math::vector3>(e.special_mesh + Offsets::SpecialMesh::Scale);
		r.offset = memory->read<math::vector3>(e.special_mesh + 0xb8);
		auto clamp_sc = [](float& v) {
			if (!std::isfinite(v) || v < 1e-4f) v = 1.f;
			if (v > 50.f) v = 50.f;
		};
		clamp_sc(r.scale.x);
		clamp_sc(r.scale.y);
		clamp_sc(r.scale.z);
		r.fit_to_part = false;
	}

	if (r.mesh_id.empty() && !e.mesh_id.empty())
		r.mesh_id = e.mesh_id;

	if (r.mesh_id.empty() && e.kind == mesh_parser::kind::body && is_r6_default_body(e.name)) {
		r.mesh_id = r6_default_body_url(e.name);
		r.fit_to_part = true;
	}

	if (e.kind == mesh_parser::kind::body) {
		std::string cm_id = find_character_mesh_id(e.character, body_part_index(e.name));
		if (!cm_id.empty()) {
			cached_mesh probe;
			if (mesh_cache::get().find(cm_id, probe) && !probe.faces.empty()) {
				r.mesh_id = cm_id;
				r.fit_to_part = true;
			}
		}
	}

	if (e.name == XS("Head").c_str()) {
		cached_mesh tmp;
		bool have = !r.mesh_id.empty() && mesh_cache::get().find(r.mesh_id, tmp);
		if (!have) {
			r.mesh_id = XS("rbxasset://avatar/heads/head.mesh").c_str();
			r.fit_to_part = true;
			if (!r.is_special) {
				r.scale = { 1.f, 1.f, 1.f };
				r.offset = { 0.f, 0.f, 0.f };
			}
		} else {
			r.is_dynamic_head = true;
			if (r.is_special)
				r.fit_to_part = false;
		}
	}

	return r;
}

bool lookup_mesh(const std::string& mesh_id, cached_mesh& mesh) {
	if (mesh_id.empty()) return false;
	return mesh_cache::get().find(mesh_id, mesh);
}

bool mesh_aabb(const cached_mesh& mesh, const math::vector3& ms, float out_min[3], float out_max[3]) {
	out_min[0] = out_min[1] = out_min[2] = FLT_MAX;
	out_max[0] = out_max[1] = out_max[2] = -FLT_MAX;
	int n = static_cast<int>(mesh.vertices.size());
	if (n <= 0) return false;
	int step = 1;
	if (n > 16000) step = (n + 15999) / 16000;
	for (int i = 0; i < n; i += step) {
		const float* p = mesh.vertices[i].pos;
		if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) continue;
		float px = p[0] * ms.x, py = p[1] * ms.y, pz = p[2] * ms.z;
		out_min[0] = (std::min)(out_min[0], px); out_max[0] = (std::max)(out_max[0], px);
		out_min[1] = (std::min)(out_min[1], py); out_max[1] = (std::max)(out_max[1], py);
		out_min[2] = (std::min)(out_min[2], pz); out_max[2] = (std::max)(out_max[2], pz);
	}
	if (n > 1) {
		for (int i : { 0, n - 1 }) {
			const float* p = mesh.vertices[i].pos;
			if (!std::isfinite(p[0])) continue;
			float px = p[0] * ms.x, py = p[1] * ms.y, pz = p[2] * ms.z;
			out_min[0] = (std::min)(out_min[0], px); out_max[0] = (std::max)(out_max[0], px);
			out_min[1] = (std::min)(out_min[1], py); out_max[1] = (std::max)(out_max[1], py);
			out_min[2] = (std::min)(out_min[2], pz); out_max[2] = (std::max)(out_max[2], pz);
		}
	}
	return out_min[0] <= out_max[0];
}

void fit_scale_to_part(const cached_mesh& mesh, math::vector3& ms, const math::vector3& sz) {
	if (sz.x <= 0.01f || sz.y <= 0.01f || sz.z <= 0.01f) return;
	float mn[3], mx[3];
	if (!mesh_aabb(mesh, ms, mn, mx)) return;
	float ax = mx[0] - mn[0], ay = mx[1] - mn[1], az = mx[2] - mn[2];
	if (ax < 1e-5f || ay < 1e-5f || az < 1e-5f) return;
	float rx = sz.x / ax, ry = sz.y / ay, rz = sz.z / az;
	if (rx > 0.88f && rx < 1.12f && ry > 0.88f && ry < 1.12f && rz > 0.88f && rz < 1.12f) return;
	auto apply = [](float& m, float r) {
		if (r < 0.001f) r = 0.001f;
		if (r > 500.f) r = 500.f;
		m *= r;
	};
	apply(ms.x, rx);
	apply(ms.y, ry);
	apply(ms.z, rz);
}

void fit_builtin_head(const cached_mesh& mesh, math::vector3& ms, const math::vector3& sz, float head_scale) {
	float mn[3], mx[3];
	math::vector3 one{ 1.f, 1.f, 1.f };
	if (!mesh_aabb(mesh, one, mn, mx)) return;
	float ext = (std::max)(mx[0] - mn[0], (std::max)(mx[1] - mn[1], mx[2] - mn[2]));
	if (ext < 1e-5f) return;
	float part = (std::min)(sz.x, (std::min)(sz.y, sz.z));
	if (part < 0.05f) part = 1.f;
	float s = (part / ext) * head_scale;
	if (s < 0.001f) s = 0.001f;
	if (s > 50.f) s = 50.f;
	ms = { s, s, s };
}

void recenter_offset(const cached_mesh& mesh, const math::vector3& ms, math::vector3& off) {
	float mn[3], mx[3];
	if (!mesh_aabb(mesh, ms, mn, mx)) return;
	off.x -= (mn[0] + mx[0]) * 0.5f;
	off.y -= (mn[1] + mx[1]) * 0.5f;
	off.z -= (mn[2] + mx[2]) * 0.5f;
}

void sanity_fit_if_huge(const cached_mesh& mesh, math::vector3& ms, const math::vector3& sz, bool is_acc) {
	float mn[3], mx[3];
	if (!mesh_aabb(mesh, ms, mn, mx)) return;
	float ext = (std::max)(mx[0] - mn[0], (std::max)(mx[1] - mn[1], mx[2] - mn[2]));
	float part_ext = (std::max)(sz.x, (std::max)(sz.y, sz.z));
	bool huge = ext > 40.f || (is_acc && part_ext > 0.05f && ext > part_ext * 5.f);
	if (huge) fit_scale_to_part(mesh, ms, sz);
}

bool is_classic_head_mesh(const std::string& id) {
	return id.find(XS("heads/head.mesh").c_str()) != std::string::npos ||
	       clean_asset_id(id) == XS("head.mesh").c_str();
}

void fit_classic_r6_head(const cached_mesh& mesh, math::vector3& ms, const math::vector3& sz,
                         const math::vector3& sm_scale, float head_scale) {
	float mn[3], mx[3];
	math::vector3 one{ 1.f, 1.f, 1.f };
	if (!mesh_aabb(mesh, one, mn, mx)) return;
	float ext = (std::max)(mx[0] - mn[0], (std::max)(mx[1] - mn[1], mx[2] - mn[2]));
	if (ext < 1e-5f) return;

	float sy = sm_scale.y;
	if (!std::isfinite(sy) || sy < 0.25f || sy > 3.f) sy = 1.25f;

	float target = (sz.y > 0.1f) ? (sz.y * sy) : sy;
	if (target < 0.2f) target = 0.2f;
	if (target > 3.f) target = 3.f;

	float s = (target / ext) * head_scale;
	if (s < 0.001f) s = 0.001f;
	ms = { s, s, s };
}

math::matrix4x4 make_world(const math::vector3& pos, const math::matrix4x4& rot,
                           const math::vector3& ms, const math::vector3& off) {
	math::matrix4x4 w{};
	w.m[0] = rot.m[0] * ms.x;
	w.m[1] = rot.m[1] * ms.y;
	w.m[2] = rot.m[2] * ms.z;
	w.m[3] = pos.x + rot.m[0] * off.x + rot.m[1] * off.y + rot.m[2] * off.z;
	w.m[4] = rot.m[4] * ms.x;
	w.m[5] = rot.m[5] * ms.y;
	w.m[6] = rot.m[6] * ms.z;
	w.m[7] = pos.y + rot.m[4] * off.x + rot.m[5] * off.y + rot.m[6] * off.z;
	w.m[8] = rot.m[8] * ms.x;
	w.m[9] = rot.m[9] * ms.y;
	w.m[10] = rot.m[10] * ms.z;
	w.m[11] = pos.z + rot.m[8] * off.x + rot.m[9] * off.y + rot.m[10] * off.z;
	w.m[12] = 0.f;
	w.m[13] = 0.f;
	w.m[14] = 0.f;
	w.m[15] = 1.f;
	return w;
}

math::matrix4x4 make_box_world(const math::vector3& pos, const math::matrix4x4& rot, const math::vector3& sz) {
	return make_world(pos, rot, sz, { 0.f, 0.f, 0.f });
}

void draw_box_fallback(
	ImDrawList* dl,
	const math::vector3& pos,
	const math::matrix4x4& rot,
	const math::vector3& sz,
	const math::matrix4x4& view,
	const math::vector2& vp,
	float scale_x,
	float scale_y,
	ImU32 fill)
{
	if (sz.x < 0.01f && sz.y < 0.01f && sz.z < 0.01f) return;
	math::vector3 h{ sz.x * 0.5f, sz.y * 0.5f, sz.z * 0.5f };
	math::vector3 lc[8] = {
		{ -h.x, -h.y, -h.z }, { -h.x, -h.y,  h.z },
		{ -h.x,  h.y, -h.z }, { -h.x,  h.y,  h.z },
		{  h.x, -h.y, -h.z }, {  h.x, -h.y,  h.z },
		{  h.x,  h.y, -h.z }, {  h.x,  h.y,  h.z },
	};
	ImVec2 sp[8];
	bool sv[8]{};
	bool any = false;
	for (int i = 0; i < 8; ++i) {
		math::vector3 wc{
			pos.x + rot.m[0] * lc[i].x + rot.m[1] * lc[i].y + rot.m[2] * lc[i].z,
			pos.y + rot.m[4] * lc[i].x + rot.m[5] * lc[i].y + rot.m[6] * lc[i].z,
			pos.z + rot.m[8] * lc[i].x + rot.m[9] * lc[i].y + rot.m[10] * lc[i].z,
		};
		math::vector2 sc;
		sv[i] = w2s(view, vp, scale_x, scale_y, wc, sc);
		sp[i] = sv[i] ? ImVec2(sc.x, sc.y) : ImVec2(-9999.f, -9999.f);
		any = any || sv[i];
	}
	if (!any) return;
	static const int tris[12][3] = {
		{ 0, 1, 3 }, { 0, 3, 2 }, { 4, 6, 7 }, { 4, 7, 5 },
		{ 0, 4, 5 }, { 0, 5, 1 }, { 2, 3, 7 }, { 2, 7, 6 },
		{ 0, 2, 6 }, { 0, 6, 4 }, { 1, 5, 7 }, { 1, 7, 3 },
	};
	for (const auto& t : tris) {
		if (!sv[t[0]] || !sv[t[1]] || !sv[t[2]]) continue;
		ImVec2 a = sp[t[0]], b = sp[t[1]], c = sp[t[2]];
		float cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
		if (cr < 0.15f) continue;
		dl->AddTriangleFilled(a, b, c, fill);
	}
}

struct screen_tri {
	ImVec2 a, b, c;
};

void push_outline_from_part_box(
	std::vector<screen_tri>& out,
	const math::vector3& pos,
	const math::matrix4x4& rot,
	const math::vector3& sz,
	const math::matrix4x4& view,
	const math::vector2& vp,
	float scale_x,
	float scale_y)
{
	if (sz.x < 0.01f && sz.y < 0.01f && sz.z < 0.01f) return;
	math::vector3 h{ sz.x * 0.5f, sz.y * 0.5f, sz.z * 0.5f };
	math::vector3 lc[8] = {
		{ -h.x, -h.y, -h.z }, { -h.x, -h.y,  h.z },
		{ -h.x,  h.y, -h.z }, { -h.x,  h.y,  h.z },
		{  h.x, -h.y, -h.z }, {  h.x, -h.y,  h.z },
		{  h.x,  h.y, -h.z }, {  h.x,  h.y,  h.z },
	};
	ImVec2 sp[8];
	bool sv[8]{};
	bool any = false;
	for (int i = 0; i < 8; ++i) {
		math::vector3 wc{
			pos.x + rot.m[0] * lc[i].x + rot.m[1] * lc[i].y + rot.m[2] * lc[i].z,
			pos.y + rot.m[4] * lc[i].x + rot.m[5] * lc[i].y + rot.m[6] * lc[i].z,
			pos.z + rot.m[8] * lc[i].x + rot.m[9] * lc[i].y + rot.m[10] * lc[i].z,
		};
		math::vector2 sc;
		sv[i] = w2s(view, vp, scale_x, scale_y, wc, sc);
		sp[i] = sv[i] ? ImVec2(sc.x, sc.y) : ImVec2(-9999.f, -9999.f);
		any = any || sv[i];
	}
	if (!any) return;
	static const int tris[12][3] = {
		{ 0, 1, 3 }, { 0, 3, 2 }, { 4, 6, 7 }, { 4, 7, 5 },
		{ 0, 4, 5 }, { 0, 5, 1 }, { 2, 3, 7 }, { 2, 7, 6 },
		{ 0, 2, 6 }, { 0, 6, 4 }, { 1, 5, 7 }, { 1, 7, 3 },
	};
	for (const auto& t : tris) {
		if (!sv[t[0]] || !sv[t[1]] || !sv[t[2]]) continue;
		ImVec2 a = sp[t[0]], b = sp[t[1]], c = sp[t[2]];
		float cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
		if (cr < 0.15f) continue;
		out.push_back({ a, b, c });
	}
}

bool point_in_tri(const ImVec2& p, const ImVec2& a, const ImVec2& b, const ImVec2& c) {
	float x0 = c.x - a.x, y0 = c.y - a.y;
	float x1 = b.x - a.x, y1 = b.y - a.y;
	float x2 = p.x - a.x, y2 = p.y - a.y;
	float dot00 = x0 * x0 + y0 * y0;
	float dot01 = x0 * x1 + y0 * y1;
	float dot02 = x0 * x2 + y0 * y2;
	float dot11 = x1 * x1 + y1 * y1;
	float dot12 = x1 * x2 + y1 * y2;
	float inv = dot00 * dot11 - dot01 * dot01;
	if (std::fabs(inv) < 1e-12f) return false;
	float u = (dot11 * dot02 - dot01 * dot12) / inv;
	float v = (dot00 * dot12 - dot01 * dot02) / inv;
	return u >= 0.f && v >= 0.f && (u + v) <= 1.f;
}

void rasterize_tri_mask(std::vector<std::uint8_t>& mask, int gw, int gh,
                        float origin_x, float origin_y, float cell,
                        const screen_tri& t) {
	float minx = (std::min)(t.a.x, (std::min)(t.b.x, t.c.x));
	float miny = (std::min)(t.a.y, (std::min)(t.b.y, t.c.y));
	float maxx = (std::max)(t.a.x, (std::max)(t.b.x, t.c.x));
	float maxy = (std::max)(t.a.y, (std::max)(t.b.y, t.c.y));

	int x0 = (int)std::floor((minx - origin_x) / cell);
	int y0 = (int)std::floor((miny - origin_y) / cell);
	int x1 = (int)std::floor((maxx - origin_x) / cell);
	int y1 = (int)std::floor((maxy - origin_y) / cell);
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= gw) x1 = gw - 1;
	if (y1 >= gh) y1 = gh - 1;

	for (int y = y0; y <= y1; ++y) {
		for (int x = x0; x <= x1; ++x) {
			ImVec2 p{
				origin_x + ((float)x + 0.5f) * cell,
				origin_y + ((float)y + 0.5f) * cell
			};
			if (point_in_tri(p, t.a, t.b, t.c))
				mask[(std::size_t)y * (std::size_t)gw + (std::size_t)x] = 1;
		}
	}
}

ImU32 outline_col(float r, float g, float b, float a) {
	if (a < 0.f) a = 0.f;
	if (a > 1.f) a = 1.f;
	int R = (int)(r * 255.f + 0.5f);
	int G = (int)(g * 255.f + 0.5f);
	int B = (int)(b * 255.f + 0.5f);
	int A = (int)(a * 255.f + 0.5f);
	if (R > 255) R = 255;
	if (G > 255) G = 255;
	if (B > 255) B = 255;
	if (A > 255) A = 255;
	return IM_COL32(R, G, B, A);
}

void soft_brush(ImDrawList* dl, const ImVec2& c, float radius, float cr, float cg, float cb, float ca) {
	if (radius < 0.5f || ca < 0.003f) return;
	constexpr int k_layers = 10;
	constexpr int k_segs = 20;
	for (int i = k_layers; i >= 1; --i) {
		float t = (float)i / (float)k_layers;
		float fall = 1.f - t;
		float a = ca * fall * fall * fall * 1.55f;
		if (a < 0.003f) continue;
		dl->AddCircleFilled(c, radius * t, outline_col(cr, cg, cb, a), k_segs);
	}
}

void soft_stroke(
	ImDrawList* dl,
	const ImVec2& a,
	const ImVec2& b,
	float glow,
	float cr, float cg, float cb, float ca)
{
	if (ca < 0.003f || glow < 0.5f) return;
	constexpr int k_layers = 8;
	for (int i = k_layers; i >= 1; --i) {
		float t = (float)i / (float)k_layers;
		float fall = 1.f - t;
		float alpha = ca * fall * fall * 1.1f;
		if (alpha < 0.003f) continue;
		dl->AddLine(a, b, outline_col(cr, cg, cb, alpha), glow * t);
	}
	dl->AddLine(a, b, outline_col(cr, cg, cb, ca * 0.55f), 1.8f);
}

void draw_character_contour(
	ImDrawList* dl,
	const std::vector<screen_tri>& tris,
	float cr, float cg, float cb, float ca,
	int style)
{
	if (!dl || tris.empty()) return;
	if (style < 0) style = 0;
	if (style > 3) style = 3;
	if (ca <= 0.001f) return;

	float minx = FLT_MAX, miny = FLT_MAX, maxx = -FLT_MAX, maxy = -FLT_MAX;
	for (const auto& t : tris) {
		for (const ImVec2* p : { &t.a, &t.b, &t.c }) {
			minx = (std::min)(minx, p->x);
			miny = (std::min)(miny, p->y);
			maxx = (std::max)(maxx, p->x);
			maxy = (std::max)(maxy, p->y);
		}
	}
	if (!(minx < maxx) || !(miny < maxy)) return;

	float body_w = maxx - minx;
	float body_h = maxy - miny;
	if (body_w < 2.f || body_h < 2.f) return;

	constexpr int k_max_dim = 192;
	float cell = (std::max)(body_w, body_h) / (float)k_max_dim;
	if (cell < 0.7f) cell = 0.7f;

	minx -= 2.f; miny -= 2.f; maxx += 2.f; maxy += 2.f;
	float bw = maxx - minx;
	float bh = maxy - miny;

	int gw = (int)std::ceil(bw / cell) + 1;
	int gh = (int)std::ceil(bh / cell) + 1;
	if (gw < 4 || gh < 4) return;
	if (gw > 280) gw = 280;
	if (gh > 280) gh = 280;

	auto n = (std::size_t)gw * (std::size_t)gh;
	std::vector<std::uint8_t> mask(n, 0);
	for (const auto& t : tris)
		rasterize_tri_mask(mask, gw, gh, minx, miny, cell, t);

	auto filled = [&](int x, int y) -> bool {
		if (x < 0 || y < 0 || x >= gw || y >= gh) return false;
		return mask[(std::size_t)y * (std::size_t)gw + (std::size_t)x] != 0;
	};

	struct edge { ImVec2 a, b; };
	std::vector<edge> edges;
	edges.reserve(1024);
	std::vector<ImVec2> joints;
	joints.reserve(512);

	for (int y = 0; y < gh; ++y) {
		int x = 0;
		while (x < gw) {
			if (!filled(x, y) || filled(x, y - 1)) { ++x; continue; }
			int x0 = x;
			while (x + 1 < gw && filled(x + 1, y) && !filled(x + 1, y - 1)) ++x;
			float py = miny + (float)y * cell;
			edges.push_back({
				ImVec2(minx + (float)x0 * cell, py),
				ImVec2(minx + (float)(x + 1) * cell, py)
			});
			++x;
		}
		x = 0;
		while (x < gw) {
			if (!filled(x, y) || filled(x, y + 1)) { ++x; continue; }
			int x0 = x;
			while (x + 1 < gw && filled(x + 1, y) && !filled(x + 1, y + 1)) ++x;
			float py = miny + (float)(y + 1) * cell;
			edges.push_back({
				ImVec2(minx + (float)x0 * cell, py),
				ImVec2(minx + (float)(x + 1) * cell, py)
			});
			++x;
		}
	}
	for (int x = 0; x < gw; ++x) {
		int y = 0;
		while (y < gh) {
			if (!filled(x, y) || filled(x - 1, y)) { ++y; continue; }
			int y0 = y;
			while (y + 1 < gh && filled(x, y + 1) && !filled(x - 1, y + 1)) ++y;
			float px = minx + (float)x * cell;
			edges.push_back({
				ImVec2(px, miny + (float)y0 * cell),
				ImVec2(px, miny + (float)(y + 1) * cell)
			});
			++y;
		}
		y = 0;
		while (y < gh) {
			if (!filled(x, y) || filled(x + 1, y)) { ++y; continue; }
			int y0 = y;
			while (y + 1 < gh && filled(x, y + 1) && !filled(x + 1, y + 1)) ++y;
			float px = minx + (float)(x + 1) * cell;
			edges.push_back({
				ImVec2(px, miny + (float)y0 * cell),
				ImVec2(px, miny + (float)(y + 1) * cell)
			});
			++y;
		}
	}

	if (edges.empty()) return;

	for (const auto& e : edges) {
		joints.push_back(e.a);
		joints.push_back(e.b);
	}

	float cx = minx + bw * 0.5f;
	float cy = miny + bh * 0.5f;

	float fade = 1.8f;
	if (fade < 0.35f) fade = 0.35f;
	if (fade > 3.f) fade = 3.f;

	float glow = (std::max)(body_w, body_h) * 0.062f * fade;
	if (glow < 7.f) glow = 7.f;
	if (glow > 48.f) glow = 48.f;

	float intensity = 0.78f * ca * (0.55f + 0.45f * (fade < 1.f ? fade : 1.f));
	float glow_mul = 1.f;
	float tsec = (float)ImGui::GetTime();

	switch (style) {
	case 1: {
		float p = 0.55f + 0.45f * (0.5f + 0.5f * std::sin(tsec * 3.6f));
		intensity *= 0.55f + 0.7f * p;
		glow_mul = 0.75f + 0.45f * p;
		break;
	}
	case 2:
		intensity *= 0.85f;
		break;
	case 3:
		glow_mul = 1.28f;
		intensity *= 0.95f;
		break;
	default:
		break;
	}

	glow *= glow_mul;

	auto bak = dl->Flags;
	dl->Flags |= ImDrawListFlags_AntiAliasedLines | ImDrawListFlags_AntiAliasedFill;

	auto edge_mod = [&](const ImVec2& a, const ImVec2& b) -> float {
		float mx = (a.x + b.x) * 0.5f;
		float my = (a.y + b.y) * 0.5f;
		if (style == 2) {
			float phase = (mx + my) * 0.035f - tsec * 2.8f;
			return 0.45f + 0.55f * (0.5f + 0.5f * std::sin(phase));
		}
		if (style == 3) {
			float ang = std::atan2(my - cy, mx - cx);
			return 0.5f + 0.5f * (0.5f + 0.5f * std::sin(ang * 4.f + tsec * 2.6f));
		}
		return 1.f;
	};

	for (const auto& e : edges) {
		float mod = edge_mod(e.a, e.b);
		soft_stroke(dl, e.a, e.b, glow, cr, cg, cb, intensity * mod);
	}
	float brush_r = glow * 0.58f;
	for (std::size_t i = 0; i < joints.size(); i += 4) {
		const ImVec2& p = joints[i];
		float mod = 1.f;
		if (style == 2) {
			float phase = (p.x + p.y) * 0.035f - tsec * 2.8f;
			mod = 0.45f + 0.55f * (0.5f + 0.5f * std::sin(phase));
		} else if (style == 3) {
			float ang = std::atan2(p.y - cy, p.x - cx);
			mod = 0.5f + 0.5f * (0.5f + 0.5f * std::sin(ang * 4.f + tsec * 2.6f));
		}
		soft_brush(dl, p, brush_r, cr, cg, cb, intensity * 0.38f * mod);
	}

	dl->Flags = bak;
}

} // anonymous namespace

const char* const* outline_style_names() {
	static std::string k_names_s[] = { XS("soft breath"), XS("pulse wave"), XS("flow ribbon"), XS("neon swirl") }; static const char* k_names[] = { k_names_s[0].c_str(), k_names_s[1].c_str(), k_names_s[2].c_str(), k_names_s[3].c_str() };
	return k_names;
}

int outline_style_name_count() {
	return 4;
}

const char* const* parsing_type_names() {
	static std::string k_names_s[] = { XS("Memory"), XS("API") }; static const char* k_names[] = { k_names_s[0].c_str(), k_names_s[1].c_str() };
	return k_names;
}

int parsing_type_name_count() {
	return 2;
}

bool expand_bounds(
	std::uint64_t character,
	const math::matrix4x4& view,
	const math::vector2& viewport,
	float scale_x,
	float scale_y,
	float& min_x, float& max_x,
	float& min_y, float& max_y,
	math::vector3& wmin, math::vector3& wmax)
{
	if (!(character)) return false;

	if (!mesh_chams_settings || mesh_chams_settings->parsing_type == 0)
		mesh_cache::get().refresh(false);
	auto parts = mesh_parser::collect_for_bounds(character);
	if (parts.empty()) return false;

	bool is_r15 = false;
	for (const auto& e : parts) {
		if (e.name == XS("UpperTorso").c_str() || e.name == XS("LowerTorso").c_str()) { is_r15 = true; break; }
	}
	float head_scale = 1.0f;
	bool any = false;
	auto clip_w = [&](const math::vector3& p) -> float {
		return p.x * view.m[12] + p.y * view.m[13] + p.z * view.m[14] + view.m[15];
	};

	auto push_screen = [&](const math::vector3& wc) {
		math::vector2 sc;
		if (!w2s(view, viewport, scale_x, scale_y, wc, sc)) return;
		min_x = (std::min)(min_x, sc.x);
		max_x = (std::max)(max_x, sc.x);
		min_y = (std::min)(min_y, sc.y);
		max_y = (std::max)(max_y, sc.y);
		any = true;
	};

	auto push_obb8 = [&](const math::vector3 world[8]) {
		float cw[8];
		for (int i = 0; i < 8; ++i) {
			wmin.x = (std::min)(wmin.x, world[i].x); wmax.x = (std::max)(wmax.x, world[i].x);
			wmin.y = (std::min)(wmin.y, world[i].y); wmax.y = (std::max)(wmax.y, world[i].y);
			wmin.z = (std::min)(wmin.z, world[i].z); wmax.z = (std::max)(wmax.z, world[i].z);
			cw[i] = clip_w(world[i]);
			if (cw[i] >= 0.01f) push_screen(world[i]);
		}
		static const int k_edges[12][2] = {
			{ 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 },
			{ 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 },
			{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },
		};
		for (const auto& e : k_edges) {
			int a = e[0], b = e[1];
			bool a_in = cw[a] >= 0.01f;
			bool b_in = cw[b] >= 0.01f;
			if (a_in == b_in) continue;
			float t = (0.01f - cw[a]) / (cw[b] - cw[a]);
			if (t < 0.f || t > 1.f) continue;
			push_screen({
				world[a].x + (world[b].x - world[a].x) * t,
				world[a].y + (world[b].y - world[a].y) * t,
				world[a].z + (world[b].z - world[a].z) * t,
			});
		}
	};

	auto make_world_l = [&](const math::vector3& pos, const math::matrix4x4& rot,
	                        float lx, float ly, float lz) -> math::vector3 {
		return {
			pos.x + rot.m[0] * lx + rot.m[1] * ly + rot.m[2] * lz,
			pos.y + rot.m[4] * lx + rot.m[5] * ly + rot.m[6] * lz,
			pos.z + rot.m[8] * lx + rot.m[9] * ly + rot.m[10] * lz,
		};
	};

	auto push_part_obb = [&](const math::vector3& pos, const math::matrix4x4& rot, const math::vector3& sz) {
		if (sz.x < 0.01f && sz.y < 0.01f && sz.z < 0.01f) return;
		math::vector3 h{ sz.x * 0.5f, sz.y * 0.5f, sz.z * 0.5f };
		math::vector3 world[8];
		math::vector3 lc[8] = {
			{ -h.x, -h.y, -h.z }, { -h.x, -h.y,  h.z },
			{ -h.x,  h.y, -h.z }, { -h.x,  h.y,  h.z },
			{  h.x, -h.y, -h.z }, {  h.x, -h.y,  h.z },
			{  h.x,  h.y, -h.z }, {  h.x,  h.y,  h.z },
		};
		for (int i = 0; i < 8; ++i)
			world[i] = make_world_l(pos, rot, lc[i].x, lc[i].y, lc[i].z);
		push_obb8(world);
	};

	for (const auto& e : parts) {
		sdk::c_base_part bp(e.part);
		auto pos = bp.get_position();
		auto sz = bp.get_size();
		auto rot = mat3_to_mat4(bp.get_rotation());

		bool is_acc = e.kind == mesh_parser::kind::accessory ||
		              e.kind == mesh_parser::kind::hair ||
		              e.kind == mesh_parser::kind::face;

		resolve_result rr = resolve(e);
		cached_mesh mesh;
		bool have = lookup_mesh(rr.mesh_id, mesh) && !mesh.vertices.empty();

		push_part_obb(pos, rot, sz);

		if (!have) continue;

		math::vector3 ms = rr.scale;
		math::vector3 off = rr.offset;
		bool did_fit = false;
		if (e.name == XS("Head").c_str() && rr.is_dynamic_head && !is_r15) {
			ms = { 1.21f, 1.21f, 1.21f };
			off = { 0.f, 0.f, 0.f };
			did_fit = true;
		} else if (e.name == XS("Head").c_str() && is_classic_head_mesh(rr.mesh_id) && rr.is_special) {
			fit_classic_r6_head(mesh, ms, sz, rr.scale, head_scale);
			if (!std::isfinite(off.x) || !std::isfinite(off.y) || !std::isfinite(off.z) ||
			    std::fabs(off.x) > 2.f || std::fabs(off.y) > 2.f || std::fabs(off.z) > 2.f)
				off = { 0.f, 0.f, 0.f };
			did_fit = true;
		} else if (e.name == XS("Head").c_str() && is_classic_head_mesh(rr.mesh_id)) {
			fit_builtin_head(mesh, ms, sz, head_scale);
			off = { 0.f, 0.f, 0.f };
			did_fit = true;
		} else if (rr.fit_to_part) {
			fit_scale_to_part(mesh, ms, sz);
			did_fit = true;
		} else {
			sanity_fit_if_huge(mesh, ms, sz, is_acc);
		}
		if (is_acc && rr.fit_to_part) {
			sanity_fit_if_huge(mesh, ms, sz, true);
			did_fit = true;
		}
		if (did_fit)
			recenter_offset(mesh, ms, off);

		int n = (int)mesh.vertices.size();
		int step = n / 96;
		if (step < 1) step = 1;
		for (int i = 0; i < n; i += step) {
			const float* p = mesh.vertices[i].pos;
			if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) continue;
			float lx = p[0] * ms.x + off.x;
			float ly = p[1] * ms.y + off.y;
			float lz = p[2] * ms.z + off.z;
			auto wc = make_world_l(pos, rot, lx, ly, lz);
			wmin.x = (std::min)(wmin.x, wc.x); wmax.x = (std::max)(wmax.x, wc.x);
			wmin.y = (std::min)(wmin.y, wc.y); wmax.y = (std::max)(wmax.y, wc.y);
			wmin.z = (std::min)(wmin.z, wc.z); wmax.z = (std::max)(wmax.z, wc.z);
			if (clip_w(wc) >= 0.01f)
				push_screen(wc);
		}
	}

	return any;
}

void draw(
	ImDrawList* dl,
	std::uint64_t character,
	const math::matrix4x4& view,
	const math::vector2& viewport,
	float scale_x,
	float scale_y,
	ImU32 fill_col,
	bool is_local)
{
	if (!(character)) return;

	auto* s = mesh_chams_settings;
	// GPU path only when shaders actually initialized — otherwise fall back to ImGui fill.
	const bool gpu_ok = mesh_dx_shader::ready();
	bool use_shader = s && s->enabled && gpu_ok && (
		s->gpu_shader != 0 ||
		s->occlusion ||
		s->outline_enabled);
	bool want_fill_imgui = !use_shader && dl != nullptr;
	if (!use_shader && !dl) return;

	math::matrix4x4 live_view = view;
	auto refresh_view = [&]() {
		auto base = memory->get_module_address();
		auto ve = memory->read<std::uint64_t>(base + Offsets::VisualEngine::Pointer);
		if ((ve))
			live_view = memory->read<math::matrix4x4>(ve + Offsets::VisualEngine::ViewMatrix);
	};
	refresh_view();

	static unsigned long long s_mcp_frame = 0;
	static int s_last_parse = -1;
	auto now = GetTickCount64();
	int cur_parse = s ? s->parsing_type : 0;
	if (cur_parse != s_last_parse) {
		s_last_parse = cur_parse;
		mesh_cache::get().clear();
		if (cur_parse == 0)
			mesh_cache::get().refresh(true);
	}
	// Memory scrape runs on a background worker (Chams.cpp). Avoid per-draw
	// refresh here — that was hitching the whole overlay when enabled.
	(void)s_mcp_frame;

	struct parts_cache {
		unsigned long long t{ 0 };
		std::vector<mesh_parser::entry> parts;
	};
	static std::unordered_map<std::uint64_t, parts_cache> s_parts;
	static unsigned long long s_parts_gc = 0;
	if (now - s_parts_gc > 2000ull) {
		for (auto it = s_parts.begin(); it != s_parts.end(); ) {
			if (now - it->second.t > 2000ull)
				it = s_parts.erase(it);
			else
				++it;
		}
		s_parts_gc = now;
	}

	const std::vector<mesh_parser::entry>* parts_ptr = nullptr;
	{
		auto& pc = s_parts[character];
		if (pc.parts.empty() || now - pc.t > 120ull) {
			pc.parts = mesh_parser::collect_drawable(character);
			pc.t = now;
		}
		parts_ptr = &pc.parts;
	}
	const auto& parts = *parts_ptr;
	if (parts.empty()) return;

	bool is_r15 = false;
	for (const auto& e : parts) {
		if (e.name == XS("UpperTorso").c_str() || e.name == XS("LowerTorso").c_str()) { is_r15 = true; break; }
	}
	float head_scale = 1.0f;
	if (s && !is_r15)
		head_scale = is_local ? s->client_head_scale : s->head_scale;

	struct cached_resolve {
		resolve_result r;
	};
	static std::unordered_map<std::uint64_t, cached_resolve> s_resolve;
	static unsigned long long s_cache_t = 0;
	if (now - s_cache_t > 750ull) {
		s_resolve.clear();
		s_cache_t = now;
	}

	ImDrawListFlags bak = 0;
	if (want_fill_imgui) {
		bak = dl->Flags;
		dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
	}

	std::vector<screen_tri> outline_tris;
	if (false) outline_tris.reserve(4096);

	bool need_force_mcp = false;

	for (const auto& e : parts) {
		sdk::c_base_part bp(e.part);
		auto pos = bp.get_position();
		auto sz = bp.get_size();
		auto rot = mat3_to_mat4(bp.get_rotation());

		bool is_acc = e.kind == mesh_parser::kind::accessory ||
		              e.kind == mesh_parser::kind::hair ||
		              e.kind == mesh_parser::kind::face;

		resolve_result rr;
		auto it = s_resolve.find(e.part);
		if (it != s_resolve.end() && !it->second.r.mesh_id.empty() && !is_acc)
			rr = it->second.r;
		else {
			rr = resolve(e);
			if (!rr.mesh_id.empty())
				s_resolve[e.part] = { rr };
			else
				s_resolve.erase(e.part);
		}

		if (e.name == XS("Head").c_str()) {
			std::string real;
			if (e.special_mesh)
				real = read_mesh_id_at(e.special_mesh + Offsets::SpecialMesh::MeshId);
			else if (e.class_name == XS("MeshPart").c_str())
				real = read_mesh_id_at(e.part + Offsets::MeshPart::MeshId);

			cached_mesh probe;
			if (!real.empty() && mesh_cache::get().find(real, probe)) {
				rr.mesh_id = real;
				rr.is_dynamic_head = true;
				if (e.special_mesh) {
					rr.fit_to_part = false;
					rr.is_special = true;
					rr.scale = memory->read<math::vector3>(e.special_mesh + Offsets::SpecialMesh::Scale);
					rr.offset = memory->read<math::vector3>(e.special_mesh + 0xb8);
					auto clamp_sc = [](float& v) {
						if (!std::isfinite(v) || v < 1e-4f) v = 1.f;
						if (v > 50.f) v = 50.f;
					};
					clamp_sc(rr.scale.x);
					clamp_sc(rr.scale.y);
					clamp_sc(rr.scale.z);
				} else {
					rr.fit_to_part = true;
					rr.scale = { 1.f, 1.f, 1.f };
					rr.offset = { 0.f, 0.f, 0.f };
				}
				s_resolve[e.part] = { rr };
			} else if (!real.empty()) {
				need_force_mcp = true;
			}
		}

		cached_mesh mesh;
		if (!lookup_mesh(rr.mesh_id, mesh) || mesh.faces.empty()) {
			if (!rr.mesh_id.empty()) {
				need_force_mcp = true;
				if (s && s->parsing_type == 1) {
					static std::unordered_map<std::string, unsigned long long> s_fetch_last;
					auto& last = s_fetch_last[rr.mesh_id];
					if (now - last > 5000ull) {
						last = now;
						mesh_fetch::fetch_and_cache(rr.mesh_id);
					}
				}
			}

			if (e.name == XS("Head").c_str() &&
			    lookup_mesh(XS("rbxasset://avatar/heads/head.mesh").c_str(), mesh) &&
			    !mesh.faces.empty()) {
				rr.mesh_id = XS("rbxasset://avatar/heads/head.mesh").c_str();
				rr.fit_to_part = true;
				rr.scale = { 1.f, 1.f, 1.f };
				rr.offset = { 0.f, 0.f, 0.f };
			} else {
				if (!is_acc && e.name != XS("Head").c_str()) {
					if (use_shader)
						mesh_dx_shader::queue_box(make_box_world(pos, rot, sz));
					else {
						refresh_view();
						draw_box_fallback(dl, pos, rot, sz, live_view, viewport, scale_x, scale_y, fill_col);
					}
				}
				continue;
			}
		}

		math::vector3 ms = rr.scale;
		math::vector3 off = rr.offset;
		bool did_fit = false;
		if (e.name == XS("Head").c_str() && rr.is_dynamic_head && !is_r15) {
			ms = { 1.21f, 1.21f, 1.21f };
			off = { 0.f, 0.f, 0.f };
			did_fit = true;
		} else if (e.name == XS("Head").c_str() && is_classic_head_mesh(rr.mesh_id) && rr.is_special) {
			fit_classic_r6_head(mesh, ms, sz, rr.scale, head_scale);
			if (!std::isfinite(off.x) || !std::isfinite(off.y) || !std::isfinite(off.z) ||
			    std::fabs(off.x) > 2.f || std::fabs(off.y) > 2.f || std::fabs(off.z) > 2.f)
				off = { 0.f, 0.f, 0.f };
			did_fit = true;
		} else if (e.name == XS("Head").c_str() && is_classic_head_mesh(rr.mesh_id)) {
			fit_builtin_head(mesh, ms, sz, head_scale);
			off = { 0.f, 0.f, 0.f };
			did_fit = true;
		} else if (rr.fit_to_part) {
			fit_scale_to_part(mesh, ms, sz);
			did_fit = true;
		} else {
			sanity_fit_if_huge(mesh, ms, sz, is_acc);
		}

		if (is_acc && rr.fit_to_part) {
			sanity_fit_if_huge(mesh, ms, sz, true);
			did_fit = true;
		}

		if (did_fit)
			recenter_offset(mesh, ms, off);

		if (use_shader)
			mesh_dx_shader::queue_mesh(rr.mesh_id, make_world(pos, rot, ms, off));

		if (!want_fill_imgui && !false) continue;

		int vtx_count = (int)mesh.vertices.size();
		if (vtx_count <= 0 || vtx_count > 50000) continue;

		int fac_total = (int)mesh.faces.size();
		if (fac_total <= 0) continue;

		int fac_stride = 1;
		int fac_budget = want_fill_imgui ? 12000 : 1800;
		if (fac_total > fac_budget)
			fac_stride = (fac_total + fac_budget - 1) / fac_budget;

		refresh_view();

		std::vector<char> need((std::size_t)vtx_count, 0);
		for (int i = 0; i < fac_total; i += fac_stride) {
			const auto& f = mesh.faces[i];
			if (f.indices[0] < (std::uint32_t)vtx_count) need[f.indices[0]] = 1;
			if (f.indices[1] < (std::uint32_t)vtx_count) need[f.indices[1]] = 1;
			if (f.indices[2] < (std::uint32_t)vtx_count) need[f.indices[2]] = 1;
		}

		std::vector<ImVec2> screen((std::size_t)vtx_count);
		std::vector<char> ok((std::size_t)vtx_count, 0);
		float ox = viewport.x * scale_x;
		float oy = viewport.y * scale_y;

		for (int i = 0; i < vtx_count; ++i) {
			if (!need[i]) continue;
			const float* p = mesh.vertices[i].pos;
			float lx = p[0] * ms.x + off.x;
			float ly = p[1] * ms.y + off.y;
			float lz = p[2] * ms.z + off.z;
			math::vector3 wc{
				pos.x + rot.m[0] * lx + rot.m[1] * ly + rot.m[2] * lz,
				pos.y + rot.m[4] * lx + rot.m[5] * ly + rot.m[6] * lz,
				pos.z + rot.m[8] * lx + rot.m[9] * ly + rot.m[10] * lz,
			};
			math::vector2 sc;
			if (!w2s(live_view, viewport, scale_x, scale_y, wc, sc)) continue;
			if (sc.x < -ox || sc.x > ox * 2.f || sc.y < -oy || sc.y > oy * 2.f) continue;
			screen[i] = ImVec2(sc.x, sc.y);
			ok[i] = 1;
		}

		for (int i = 0; i < fac_total; i += fac_stride) {
			auto i0 = mesh.faces[i].indices[0];
			auto i1 = mesh.faces[i].indices[1];
			auto i2 = mesh.faces[i].indices[2];
			if (i0 >= (std::uint32_t)vtx_count || i1 >= (std::uint32_t)vtx_count ||
			    i2 >= (std::uint32_t)vtx_count) continue;
			if (!ok[i0] || !ok[i1] || !ok[i2]) continue;

			ImVec2 a = screen[i0], b = screen[i1], c = screen[i2];
			float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
			if (cross < 0.15f) continue;

			if (want_fill_imgui)
				dl->AddTriangleFilled(a, b, c, fill_col);
		}
	}

	if (need_force_mcp && (!s || s->parsing_type == 0)) {
		static unsigned long long s_force_mcp = 0;
		if (now - s_force_mcp > 400ull) {
			s_force_mcp = now;
			mesh_cache::get().refresh(true);
		}
	}

	if (want_fill_imgui && dl)
		dl->Flags = bak;
}

} // namespace mesh_chams
} // namespace cheat
