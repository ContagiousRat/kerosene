#include "draco_decoder.h"
#include "Core/WebAuth/skStr.h"

#include <cstring>
#include <vector>

namespace cheat {
namespace draco_decoder {

namespace {

constexpr std::uint8_t k_point_cloud = 0;
constexpr std::uint8_t k_triangular_mesh = 1;

constexpr std::uint8_t k_sequential = 0;
constexpr std::uint8_t k_edgebreaker = 1;

constexpr std::uint16_t k_metadata_flag = 0x8000;

constexpr std::uint8_t k_dt_float32 = 9;
constexpr std::uint8_t k_dt_uint8 = 2;
constexpr std::uint8_t k_dt_uint32 = 6;

constexpr std::uint8_t k_att_position = 0;
constexpr std::uint8_t k_att_normal = 1;
constexpr std::uint8_t k_att_color = 2;
constexpr std::uint8_t k_att_tex_coord = 3;
constexpr std::uint8_t k_att_generic = 4;

constexpr std::uint8_t k_pred_difference = 1;

struct reader {
	const std::vector<std::uint8_t>& buf;
	std::size_t pos = 0;

	bool empty() const { return pos >= buf.size(); }
	std::size_t remaining() const { return pos < buf.size() ? buf.size() - pos : 0; }

	bool u8(std::uint8_t& out) {
		if (pos + 1 > buf.size()) return false;
		out = buf[pos++];
		return true;
	}

	bool u16(std::uint16_t& out) {
		if (pos + 2 > buf.size()) return false;
		out = static_cast<std::uint16_t>(buf[pos]) |
		      static_cast<std::uint16_t>(buf[pos + 1] << 8);
		pos += 2;
		return true;
	}

	bool u32(std::uint32_t& out) {
		if (pos + 4 > buf.size()) return false;
		out = static_cast<std::uint32_t>(buf[pos]) |
		      (static_cast<std::uint32_t>(buf[pos + 1]) << 8) |
		      (static_cast<std::uint32_t>(buf[pos + 2]) << 16) |
		      (static_cast<std::uint32_t>(buf[pos + 3]) << 24);
		pos += 4;
		return true;
	}

	bool f32(float& out) {
		std::uint32_t v = 0;
		if (!u32(v)) return false;
		std::memcpy(&out, &v, sizeof(out));
		return true;
	}

	bool varint(std::uint32_t& out) {
		out = 0;
		std::uint32_t shift = 0;
		for (;;) {
			std::uint8_t b = 0;
			if (!u8(b)) return false;
			out |= static_cast<std::uint32_t>(b & 0x7f) << shift;
			if ((b & 0x80) == 0) break;
			shift += 7;
			if (shift > 35) return false;
		}
		return true;
	}

	bool skip(std::size_t n) {
		if (pos + n > buf.size()) return false;
		pos += n;
		return true;
	}

	bool bytes(std::uint8_t* dst, std::size_t n) {
		if (pos + n > buf.size()) return false;
		std::memcpy(dst, buf.data() + pos, n);
		pos += n;
		return true;
	}
};

struct attribute_info {
	std::uint8_t att_type = 0;
	std::uint8_t data_type = 0;
	std::uint8_t num_components = 0;
	std::uint8_t normalized = 0;
	std::uint32_t unique_id = 0;
	bool is_quantized = false;
	float min_values[8] = { 0 };
	float range = 0.f;
	std::uint8_t quantization_bits = 0;
};

bool skip_metadata(reader& r) {
	std::uint32_t num_entries = 0;
	if (!r.varint(num_entries)) return false;
	for (std::uint32_t i = 0; i < num_entries; ++i) {
		std::uint32_t name_len = 0;
		if (!r.varint(name_len)) return false;
		if (!r.skip(name_len)) return false;
		std::uint32_t value_len = 0;
		if (!r.varint(value_len)) return false;
		if (!r.skip(value_len)) return false;
		std::uint32_t num_sub = 0;
		if (!r.varint(num_sub)) return false;
	}
	return true;
}

bool read_attribute_quantization(reader& r, attribute_info& a) {
	for (std::uint8_t c = 0; c < a.num_components; ++c) {
		if (!r.f32(a.min_values[c])) return false;
	}
	if (!r.f32(a.range)) return false;
	if (!r.u8(a.quantization_bits)) return false;
	if (a.quantization_bits == 0 || a.quantization_bits > 32)
		return false;
	a.is_quantized = true;
	return true;
}

bool read_sequential_indices(reader& r, std::uint32_t num_values, std::uint32_t max_index,
                             std::vector<std::uint32_t>& out) {
	out.resize(num_values);
	if (max_index < 256) {
		for (std::uint32_t i = 0; i < num_values; ++i) {
			std::uint8_t v = 0;
			if (!r.u8(v)) return false;
			out[i] = v;
		}
	} else if (max_index < 65536) {
		for (std::uint32_t i = 0; i < num_values; ++i) {
			std::uint16_t v = 0;
			if (!r.u16(v)) return false;
			out[i] = v;
		}
	} else {
		for (std::uint32_t i = 0; i < num_values; ++i) {
			std::uint32_t v = 0;
			if (!r.u32(v)) return false;
			out[i] = v;
		}
	}
	return true;
}

bool dequant_value(std::int64_t raw, const attribute_info& a, std::uint8_t comp, float& out) {
	float max_quantized = static_cast<float>((1ull << a.quantization_bits) - 1);
	if (max_quantized <= 0.f) max_quantized = 1.f;
	float factor = 1.f / max_quantized;
	float v = static_cast<float>(raw) * factor;
	out = v * a.range + a.min_values[comp];
	return true;
}

bool decode_sequential_attributes(reader& r, const std::vector<attribute_info>& attrs,
                                  std::uint32_t num_points,
                                  const std::vector<std::vector<std::int64_t>>& storage,
                                  std::vector<cached_mesh>&) {
	(void)r; (void)attrs; (void)num_points; (void)storage;
	return true;
}

bool read_sequential_attribute_values(reader& r, const attribute_info& a,
                                      std::uint32_t num_values,
                                      std::vector<std::int64_t>& out) {
	out.resize(static_cast<std::size_t>(num_values) * a.num_components);
	if (a.data_type != k_dt_float32 && a.data_type != k_dt_uint8 && a.data_type != k_dt_uint32)
		return false;
	std::uint8_t method = 0;
	if (!r.u8(method)) return false;

	if (method == k_pred_difference) {
		if (a.data_type == k_dt_float32 && !a.is_quantized) {
			for (std::size_t i = 0; i < out.size(); ++i) {
				float fv = 0.f;
				if (!r.f32(fv)) return false;
				out[i] = 0;
			}
			return true;
		}
		if (!a.is_quantized) return false;

		std::uint32_t bit_depth = a.quantization_bits;
		std::uint32_t max_val = (1u << bit_depth) - 1u;
		std::uint32_t bytes_per = max_val < 256 ? 1 : (max_val < 65536 ? 2 : 4);

		std::vector<std::int64_t> prev(a.num_components, 0);
		for (std::uint32_t i = 0; i < num_values; ++i) {
			for (std::uint8_t c = 0; c < a.num_components; ++c) {
				std::int64_t v = 0;
				if (bytes_per == 1) {
					std::uint8_t b = 0;
					if (!r.u8(b)) return false;
					v = static_cast<std::int64_t>(static_cast<std::int8_t>(b));
				} else if (bytes_per == 2) {
					std::uint16_t b = 0;
					if (!r.u16(b)) return false;
					v = static_cast<std::int64_t>(static_cast<std::int16_t>(b));
				} else {
					std::uint32_t b = 0;
					if (!r.u32(b)) return false;
					v = static_cast<std::int64_t>(static_cast<std::int32_t>(b));
				}
				v += prev[c];
				prev[c] = v;
				out[static_cast<std::size_t>(i) * a.num_components + c] = v;
			}
		}
		return true;
	}

	if (a.data_type == k_dt_float32 && !a.is_quantized) {
		for (std::uint32_t i = 0; i < num_values; ++i) {
			for (std::uint8_t c = 0; c < a.num_components; ++c) {
				float fv = 0.f;
				if (!r.f32(fv)) return false;
				out[static_cast<std::size_t>(i) * a.num_components + c] = 0;
			}
		}
		return true;
	}

	if (!a.is_quantized) return false;
	std::uint32_t bit_depth = a.quantization_bits;
	std::uint32_t max_val = (1u << bit_depth) - 1u;
	std::uint32_t bytes_per = max_val < 256 ? 1 : (max_val < 65536 ? 2 : 4);
	for (std::uint32_t i = 0; i < num_values; ++i) {
		for (std::uint8_t c = 0; c < a.num_components; ++c) {
			std::int64_t v = 0;
			if (bytes_per == 1) {
				std::uint8_t b = 0;
				if (!r.u8(b)) return false;
				v = b;
			} else if (bytes_per == 2) {
				std::uint16_t b = 0;
				if (!r.u16(b)) return false;
				v = b;
			} else {
				std::uint32_t b = 0;
				if (!r.u32(b)) return false;
				v = b;
			}
			out[static_cast<std::size_t>(i) * a.num_components + c] = v;
		}
	}
	return true;
}

void assign_attribute(cached_mesh& mesh, const attribute_info& a,
                      const std::vector<std::int64_t>& vals) {
	if (vals.empty()) return;
	std::uint32_t n = static_cast<std::uint32_t>(mesh.vertices.size());
	std::uint32_t provided = static_cast<std::uint32_t>(vals.size()) / a.num_components;
	std::uint32_t count = provided < n ? provided : n;

	if (a.att_type == k_att_position && a.num_components >= 3) {
		for (std::uint32_t i = 0; i < count; ++i) {
			if (a.is_quantized) {
				float x = 0, y = 0, z = 0;
				dequant_value(vals[i * a.num_components + 0], a, 0, x);
				dequant_value(vals[i * a.num_components + 1], a, 1, y);
				dequant_value(vals[i * a.num_components + 2], a, 2, z);
				mesh.vertices[i].pos[0] = x;
				mesh.vertices[i].pos[1] = y;
				mesh.vertices[i].pos[2] = z;
			} else {
				mesh.vertices[i].pos[0] = static_cast<float>(vals[i * a.num_components + 0]);
				mesh.vertices[i].pos[1] = static_cast<float>(vals[i * a.num_components + 1]);
				mesh.vertices[i].pos[2] = static_cast<float>(vals[i * a.num_components + 2]);
			}
		}
	} else if (a.att_type == k_att_normal && a.num_components >= 3) {
		for (std::uint32_t i = 0; i < count; ++i) {
			if (a.is_quantized) {
				float x = 0, y = 0, z = 0;
				dequant_value(vals[i * a.num_components + 0], a, 0, x);
				dequant_value(vals[i * a.num_components + 1], a, 1, y);
				dequant_value(vals[i * a.num_components + 2], a, 2, z);
				mesh.vertices[i].normal[0] = x;
				mesh.vertices[i].normal[1] = y;
				mesh.vertices[i].normal[2] = z;
			}
		}
	} else if (a.att_type == k_att_tex_coord && a.num_components >= 2) {
		for (std::uint32_t i = 0; i < count; ++i) {
			if (a.is_quantized) {
				float u = 0, v = 0;
				dequant_value(vals[i * a.num_components + 0], a, 0, u);
				dequant_value(vals[i * a.num_components + 1], a, 1, v);
				mesh.vertices[i].uv[0] = u;
				mesh.vertices[i].uv[1] = v;
			}
		}
	} else if (a.att_type == k_att_color && a.num_components >= 4) {
		for (std::uint32_t i = 0; i < count; ++i) {
			std::uint8_t r8 = static_cast<std::uint8_t>(vals[i * a.num_components + 0]);
			std::uint8_t g8 = static_cast<std::uint8_t>(vals[i * a.num_components + 1]);
			std::uint8_t b8 = static_cast<std::uint8_t>(vals[i * a.num_components + 2]);
			std::uint8_t a8 = static_cast<std::uint8_t>(vals[i * a.num_components + 3]);
			mesh.vertices[i].color =
			    (static_cast<std::uint32_t>(r8)) |
			    (static_cast<std::uint32_t>(g8) << 8) |
			    (static_cast<std::uint32_t>(b8) << 16) |
			    (static_cast<std::uint32_t>(a8) << 24);
		}
	} else if (a.att_type == k_att_generic && a.num_components >= 4 && a.unique_id == 3) {
		for (std::uint32_t i = 0; i < count; ++i) {
			std::uint8_t x = static_cast<std::uint8_t>(vals[i * a.num_components + 0]);
			std::uint8_t y = static_cast<std::uint8_t>(vals[i * a.num_components + 1]);
			std::uint8_t z = static_cast<std::uint8_t>(vals[i * a.num_components + 2]);
			std::uint8_t s = static_cast<std::uint8_t>(vals[i * a.num_components + 3]);
			mesh.vertices[i].tangent =
			    (static_cast<std::uint32_t>(x)) |
			    (static_cast<std::uint32_t>(y) << 8) |
			    (static_cast<std::uint32_t>(z) << 16) |
			    (static_cast<std::uint32_t>(s) << 24);
		}
	}
}

bool decode_sequential(reader& r, cached_mesh& out) {
	std::uint32_t num_faces = 0;
	std::uint32_t num_points = 0;
	if (!r.varint(num_faces)) return false;
	if (!r.varint(num_points)) return false;
	if (num_faces == 0 || num_points == 0 || num_faces > 1000000 || num_points > 500000)
		return false;

	std::uint8_t connectivity_method = 0;
	if (!r.u8(connectivity_method)) return false;

	std::vector<std::uint32_t> connectivity;
	if (connectivity_method == 0) {
		if (!read_sequential_indices(r, num_faces * 3, num_points - 1, connectivity))
			return false;
	} else {
		if (!read_sequential_indices(r, num_faces * 3, num_points - 1, connectivity))
			return false;
	}

	std::uint32_t num_attributes = 0;
	if (!r.varint(num_attributes)) return false;
	if (num_attributes == 0 || num_attributes > 32) return false;

	std::vector<attribute_info> attrs(num_attributes);
	for (std::uint32_t i = 0; i < num_attributes; ++i) {
		attribute_info& a = attrs[i];
		if (!r.u8(a.att_type)) return false;
		if (!r.u8(a.data_type)) return false;
		if (!r.u8(a.num_components)) return false;
		if (!r.u8(a.normalized)) return false;
		if (!r.varint(a.unique_id)) return false;
	}

	out.vertices.resize(num_points);
	for (auto& v : out.vertices) {
		v.pos[0] = v.pos[1] = v.pos[2] = 0.f;
		v.normal[0] = v.normal[1] = v.normal[2] = 0.f;
		v.uv[0] = v.uv[1] = 0.f;
		v.tangent = 0;
		v.color = 0xffffffffu;
	}

	for (std::uint32_t i = 0; i < num_attributes; ++i) {
		attribute_info& a = attrs[i];
		if (a.data_type != k_dt_float32 && a.data_type != k_dt_uint8 && a.data_type != k_dt_uint32)
			return false;

		std::uint8_t transform = 0;
		if (!r.u8(transform)) return false;

		if (transform == 1) {
			if (!read_attribute_quantization(r, a)) return false;
		} else if (transform != 0) {
			std::uint32_t skip = 0;
			if (!r.varint(skip)) return false;
			if (!r.skip(skip)) return false;
		}

		std::vector<std::int64_t> vals;
		if (!read_sequential_attribute_values(r, a, num_points, vals)) return false;
		assign_attribute(out, a, vals);
	}

	out.faces.resize(num_faces);
	for (std::uint32_t i = 0; i < num_faces; ++i) {
		out.faces[i].indices[0] = connectivity[i * 3 + 0];
		out.faces[i].indices[1] = connectivity[i * 3 + 1];
		out.faces[i].indices[2] = connectivity[i * 3 + 2];
	}

	for (const auto& f : out.faces) {
		if (f.indices[0] >= num_points || f.indices[1] >= num_points || f.indices[2] >= num_points)
			return false;
	}
	return true;
}

} // anonymous namespace

bool decode(const std::vector<std::uint8_t>& blob, cached_mesh& out) {
	if (blob.size() < 11) return false;
	if (std::memcmp(blob.data(), XS("DRACO").c_str(), 5) != 0) return false;

	reader r{ blob, 5 };
	std::uint8_t major = 0, minor = 0, encoder_type = 0, encoder_method = 0;
	if (!r.u8(major)) return false;
	if (!r.u8(minor)) return false;
	if (!r.u8(encoder_type)) return false;
	if (!r.u8(encoder_method)) return false;
	std::uint16_t flags = 0;
	if (!r.u16(flags)) return false;

	if (encoder_type != k_triangular_mesh)
		return false;

	if (flags & k_metadata_flag)
		if (!skip_metadata(r)) return false;

	if (encoder_method == k_sequential)
		return decode_sequential(r, out);

	if (encoder_method == k_edgebreaker)
		return false;

	return false;
}

} // namespace draco_decoder
} // namespace cheat
