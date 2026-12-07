#include "mesh_file.h"
#include "draco_decoder.h"
#include "Core/WebAuth/skStr.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

namespace cheat {
namespace mesh_file {

namespace {

auto u8_at(const std::vector<std::uint8_t>& d, std::size_t p) -> std::uint32_t {
	return p < d.size() ? d[p] : 0u;
}

auto u16_at(const std::vector<std::uint8_t>& d, std::size_t p) -> std::uint32_t {
	std::uint16_t v = 0;
	if (p + 2 <= d.size()) std::memcpy(&v, d.data() + p, 2);
	return v;
}

auto u32_at(const std::vector<std::uint8_t>& d, std::size_t p) -> std::uint32_t {
	std::uint32_t v = 0;
	if (p + 4 <= d.size()) std::memcpy(&v, d.data() + p, 4);
	return v;
}

auto f32_at(const std::vector<std::uint8_t>& d, std::size_t p) -> float {
	float v = 0.f;
	if (p + 4 <= d.size()) std::memcpy(&v, d.data() + p, 4);
	return v;
}

auto valid_counts(std::uint32_t verts, std::uint32_t faces) -> bool {
	return verts && faces && verts <= 500000 && faces <= 1000000;
}

auto finalize(cached_mesh& mesh) -> bool {
	if (mesh.vertices.empty() || mesh.faces.empty())
		return false;
	for (const auto& v : mesh.vertices) {
		if (!std::isfinite(v.pos[0]) || !std::isfinite(v.pos[1]) || !std::isfinite(v.pos[2]))
			return false;
	}
	return true;
}

auto parse_v1_ascii(const std::vector<std::uint8_t>& d, std::size_t body,
                    float scale, cached_mesh& out) -> bool {
	const char* base = reinterpret_cast<const char*>(d.data());
	std::size_t size = d.size();
	auto skip_sep = [&](std::size_t& p) {
		while (p < size && (base[p] == ' ' || base[p] == '\t' || base[p] == '\r' ||
		                    base[p] == '\n' || base[p] == '[' || base[p] == ']' ||
		                    base[p] == ','))
			++p;
	};
	auto parse_int = [&](std::size_t& p, long& v) -> bool {
		skip_sep(p);
		if (p >= size) return false;
		char* end = nullptr;
		v = std::strtol(base + p, &end, 10);
		if (end == base + p) return false;
		p = static_cast<std::size_t>(end - base);
		return true;
	};
	auto parse_f = [&](std::size_t& p, float& v) -> bool {
		skip_sep(p);
		if (p >= size) return false;
		char* end = nullptr;
		v = std::strtof(base + p, &end);
		if (end == base + p) return false;
		p = static_cast<std::size_t>(end - base);
		return true;
	};

	std::size_t p = body;
	long num_faces = 0;
	if (!parse_int(p, num_faces) || num_faces <= 0 || num_faces > 1000000)
		return false;

	out.faces.resize(static_cast<std::size_t>(num_faces));
	out.vertices.resize(static_cast<std::size_t>(num_faces) * 3);
	for (long fi = 0; fi < num_faces; ++fi) {
		std::size_t base_idx = static_cast<std::size_t>(fi) * 3;
		for (int vi = 0; vi < 3; ++vi) {
			auto& vtx = out.vertices[base_idx + vi];
			float px = 0, py = 0, pz = 0, nx = 0, ny = 0, nz = 0, tu = 0, tv = 0, tw = 0;
			if (!parse_f(p, px) || !parse_f(p, py) || !parse_f(p, pz)) return false;
			if (!parse_f(p, nx) || !parse_f(p, ny) || !parse_f(p, nz)) return false;
			if (!parse_f(p, tu) || !parse_f(p, tv) || !parse_f(p, tw)) return false;
			vtx.pos[0] = px * scale;
			vtx.pos[1] = py * scale;
			vtx.pos[2] = pz * scale;
			vtx.normal[0] = nx;
			vtx.normal[1] = ny;
			vtx.normal[2] = nz;
			vtx.uv[0] = tu;
			vtx.uv[1] = tv;
			vtx.tangent = 0;
			vtx.color = 0xffffffffu;
		}
		out.faces[fi].indices[0] = base_idx + 0;
		out.faces[fi].indices[1] = base_idx + 1;
		out.faces[fi].indices[2] = base_idx + 2;
	}
	return true;
}

auto parse_legacy(const std::vector<std::uint8_t>& d, std::size_t hdr,
                  int major, cached_mesh& out) -> bool {
	std::size_t header_size = 0;
	std::size_t vert_stride = 40;
	std::uint32_t vert_count = 0;
	std::uint32_t face_count = 0;
	std::uint32_t num_bones = 0;
	std::uint32_t num_lods = 0;

	if (major == 2) {
		header_size = u16_at(d, hdr);
		if (header_size < 12) header_size = 12;
		vert_stride = u8_at(d, hdr + 2) >= 40 ? 40 : 36;
		vert_count = u32_at(d, hdr + 4);
		face_count = u32_at(d, hdr + 8);
	} else if (major == 3) {
		header_size = u16_at(d, hdr);
		if (header_size < 16) header_size = 16;
		vert_stride = u8_at(d, hdr + 2) >= 40 ? 40 : 36;
		num_lods = u16_at(d, hdr + 6);
		vert_count = u32_at(d, hdr + 8);
		face_count = u32_at(d, hdr + 12);
	} else if (major == 4 || major == 5) {
		header_size = u16_at(d, hdr);
		if (header_size < 24) header_size = (major == 5) ? 32u : 24u;
		vert_count = u32_at(d, hdr + 4);
		face_count = u32_at(d, hdr + 8);
		num_lods = u16_at(d, hdr + 12);
		num_bones = u16_at(d, hdr + 14);
		vert_stride = 40;
	} else {
		return false;
	}

	if (!valid_counts(vert_count, face_count))
		return false;

	const std::size_t vdata = hdr + header_size;
	const std::size_t vbytes = static_cast<std::size_t>(vert_count) * vert_stride;
	const std::size_t skin_bytes = num_bones > 0 ? static_cast<std::size_t>(vert_count) * 8u : 0u;
	const std::size_t fdata = vdata + vbytes + skin_bytes;
	if (fdata + static_cast<std::size_t>(face_count) * 12u > d.size())
		return false;

	out.vertices.resize(vert_count);
	out.faces.resize(face_count);

	for (std::uint32_t i = 0; i < vert_count; ++i) {
		const std::size_t vo = vdata + static_cast<std::size_t>(i) * vert_stride;
		auto& v = out.vertices[i];
		v.pos[0] = f32_at(d, vo + 0);
		v.pos[1] = f32_at(d, vo + 4);
		v.pos[2] = f32_at(d, vo + 8);
		v.normal[0] = f32_at(d, vo + 12);
		v.normal[1] = f32_at(d, vo + 16);
		v.normal[2] = f32_at(d, vo + 20);
		v.uv[0] = f32_at(d, vo + 24);
		v.uv[1] = f32_at(d, vo + 28);
		if (vert_stride >= 40) {
			v.tangent = u32_at(d, vo + 32);
			v.color = u32_at(d, vo + 36);
		} else {
			v.tangent = 0;
			v.color = 0xffffffffu;
		}
	}
	for (std::uint32_t i = 0; i < face_count; ++i) {
		const std::size_t fo = fdata + static_cast<std::size_t>(i) * 12u;
		std::uint32_t a = u32_at(d, fo + 0);
		std::uint32_t b = u32_at(d, fo + 4);
		std::uint32_t c = u32_at(d, fo + 8);
		if (a >= vert_count || b >= vert_count || c >= vert_count) return false;
		out.faces[i].indices[0] = a;
		out.faces[i].indices[1] = b;
		out.faces[i].indices[2] = c;
	}
	return true;
}

auto chunk_equals(const std::vector<std::uint8_t>& d, std::size_t at,
                  const char (&tag)[9]) -> bool {
	if (at + 8 > d.size()) return false;
	for (int i = 0; i < 8; ++i)
		if (d[at + i] != static_cast<std::uint8_t>(tag[i])) return false;
	return true;
}

auto parse_coremesh_v1(const std::vector<std::uint8_t>& d, std::size_t p,
                       std::size_t end, cached_mesh& out) -> bool {
	if (p + 4 > end) return false;
	std::uint32_t vert_count = u32_at(d, p);
	p += 4;
	std::size_t vert_stride = 40;
	if (p + static_cast<std::size_t>(vert_count) * vert_stride > end) return false;
	if (vert_count == 0 || vert_count > 500000) return false;

	out.vertices.resize(vert_count);
	for (std::uint32_t i = 0; i < vert_count; ++i) {
		const std::size_t vo = p + static_cast<std::size_t>(i) * vert_stride;
		auto& v = out.vertices[i];
		v.pos[0] = f32_at(d, vo + 0);
		v.pos[1] = f32_at(d, vo + 4);
		v.pos[2] = f32_at(d, vo + 8);
		v.normal[0] = f32_at(d, vo + 12);
		v.normal[1] = f32_at(d, vo + 16);
		v.normal[2] = f32_at(d, vo + 20);
		v.uv[0] = f32_at(d, vo + 24);
		v.uv[1] = f32_at(d, vo + 28);
		v.tangent = u32_at(d, vo + 32);
		v.color = u32_at(d, vo + 36);
	}
	p += static_cast<std::size_t>(vert_count) * vert_stride;

	if (p + 4 > end) return false;
	std::uint32_t face_count = u32_at(d, p);
	p += 4;
	if (face_count == 0 || face_count > 1000000) return false;
	if (p + static_cast<std::size_t>(face_count) * 12u > end) return false;

	out.faces.resize(face_count);
	for (std::uint32_t i = 0; i < face_count; ++i) {
		const std::size_t fo = p + static_cast<std::size_t>(i) * 12u;
		std::uint32_t a = u32_at(d, fo + 0);
		std::uint32_t b = u32_at(d, fo + 4);
		std::uint32_t c = u32_at(d, fo + 8);
		if (a >= vert_count || b >= vert_count || c >= vert_count) return false;
		out.faces[i].indices[0] = a;
		out.faces[i].indices[1] = b;
		out.faces[i].indices[2] = c;
	}
	return true;
}

auto parse_chunked(const std::vector<std::uint8_t>& d, std::size_t pos,
                   int major, cached_mesh& out) -> bool {
	std::size_t p = pos;
	std::vector<std::uint8_t> draco_blob;
	bool have_coremesh = false;

	while (p + 16 <= d.size()) {
		char tag[9] = {};
		for (int i = 0; i < 8; ++i)
			tag[i] = static_cast<char>(d[p + i]);
		std::uint32_t chunk_ver = u32_at(d, p + 8);
		std::uint32_t chunk_size = u32_at(d, p + 12);
		p += 16;
		if (chunk_size > d.size() - p) return false;
		std::size_t chunk_end = p + chunk_size;

		bool is_coremesh = std::memcmp(tag, XS("COREMESH").c_str(), 8) == 0;
		if (is_coremesh) {
			have_coremesh = true;
			if (major >= 7 && chunk_ver == 2) {
				if (chunk_size < 4) return false;
				std::uint32_t draco_size = u32_at(d, p);
				if (draco_size + 4 > chunk_size) return false;
				draco_blob.assign(d.begin() + p + 4, d.begin() + p + 4 + draco_size);
			} else if (chunk_ver == 1) {
				if (!parse_coremesh_v1(d, p, chunk_end, out)) return false;
			}
		}
		p = chunk_end;
	}

	if (major >= 7 && have_coremesh) {
		if (draco_blob.empty()) return false;
		return draco_decoder::decode(draco_blob, out);
	}
	if (!have_coremesh) return false;
	return true;
}

} // anonymous namespace

bool parse(const std::vector<std::uint8_t>& data, cached_mesh& out) {
	out = cached_mesh{};
	if (data.size() < 8) return false;
	if (std::memcmp(data.data(), XS("version ").c_str(), 8) != 0) return false;

	std::size_t nl = 0;
	while (nl < data.size() && data[nl] != '\n') ++nl;
	if (nl >= data.size()) return false;

	float version = static_cast<float>(std::atof(reinterpret_cast<const char*>(data.data() + 8)));
	int major = static_cast<int>(version + 0.001f);
	std::size_t body = nl + 1;

	if (major == 1) {
		float scale = (version < 1.005f) ? 0.5f : 1.f;
		if (!parse_v1_ascii(data, body, scale, out)) return false;
		return finalize(out);
	}

	if (major >= 2 && major <= 5) {
		if (!parse_legacy(data, body, major, out)) return false;
		return finalize(out);
	}

	if (major == 6 || major == 7) {
		if (!parse_chunked(data, body, major, out)) return false;
		return finalize(out);
	}

	return false;
}

} // namespace mesh_file
} // namespace cheat
