#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "Core/WebAuth/skStr.h"

namespace cheat {

#pragma pack(push, 1)
struct mesh_vertex {
	float pos[3];
	float normal[3];
	float uv[2];
	std::uint32_t tangent;
	std::uint32_t color;
};
static_assert(sizeof(mesh_vertex) == 40, "mesh_vertex");

struct mesh_face {
	std::uint32_t indices[3];
};
static_assert(sizeof(mesh_face) == 12, "mesh_face");
#pragma pack(pop)

struct cached_mesh {
	std::string asset_id;
	std::vector<mesh_vertex> vertices;
	std::vector<mesh_face> faces;
};

class mesh_cache {
public:
	static mesh_cache& get();
	void refresh(bool force = false);
	bool find(const std::string& asset_id, cached_mesh& out) const;
	void insert(const std::string& key, std::shared_ptr<cached_mesh> mesh);
	void clear();
	std::size_t count() const;

private:
	mesh_cache() = default;
	mutable std::mutex mtx_;
	std::unordered_map<std::string, std::shared_ptr<cached_mesh>> cache_;
	unsigned long long last_refresh_{ 0 };
};

std::string clean_asset_id(const std::string& raw);

} // namespace cheat
