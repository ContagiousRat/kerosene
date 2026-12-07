#include "mesh_cache.h"
#include "compat/sdk/c_instance.h"
#include "compat/offsets.h"
#include "compat/memory.h"
#include "Core/WebAuth/skStr.h"

#include <windows.h>
#include <cmath>

namespace cheat {

namespace {

auto find_mesh_content_provider() -> std::uint64_t {
	static std::uint64_t cached = 0;
	static unsigned long long cached_at = 0;
	auto now = GetTickCount64();
	if (cached && (now - cached_at) < 5000ull)
		return cached;

	cached = 0;
	cached_at = now;

	auto dm = memory->read<std::uint64_t>(memory->get_module_address() + Offsets::FakeDataModel::Pointer);
	if (!(dm))
		return 0;
	dm = memory->read<std::uint64_t>(dm + Offsets::FakeDataModel::RealDataModel);
	if (!(dm))
		return 0;

	for (auto& c : sdk::c_instance(dm).get_children()) {
		if (c.get_class_name() == XS("MeshContentProvider").c_str()) {
			cached = c.address;
			return cached;
		}
	}
	return 0;
}

auto looks_like_mesh_data(std::uint64_t md, int& vtx_count, int& fac_count, std::uint64_t& vtx_start, std::uint64_t& fac_start) -> bool {
	if (!(md))
		return false;
	vtx_start = memory->read<std::uint64_t>(md + Offsets::MeshData::VertexStart);
	auto vtx_end = memory->read<std::uint64_t>(md + Offsets::MeshData::VertexEnd);
	fac_start = memory->read<std::uint64_t>(md + Offsets::MeshData::FaceStart);
	auto fac_end = memory->read<std::uint64_t>(md + Offsets::MeshData::FaceEnd);

	vtx_count = (vtx_end > vtx_start) ? static_cast<int>((vtx_end - vtx_start) / sizeof(mesh_vertex)) : 0;
	fac_count = (fac_end > fac_start) ? static_cast<int>((fac_end - fac_start) / sizeof(mesh_face)) : 0;

	return vtx_count > 0 && vtx_count < 50000 &&
	       fac_count > 0 && fac_count < 100000 &&
	       (vtx_start) && (fac_start);
}

void collect_keys(const std::string& raw, const std::string& cleaned, std::vector<std::string>& keys) {
	auto add = [&](const std::string& k) {
		if (k.empty()) return;
		for (const auto& e : keys)
			if (e == k) return;
		keys.push_back(k);
	};
	add(cleaned);
	add(raw);
	if (raw.rfind(XS("rbxasset://").c_str(), 0) == 0)
		add(raw.substr(11));
	if (raw.rfind(XS("rbxassetid://").c_str(), 0) == 0)
		add(raw.substr(13));
}

} // anonymous namespace

std::string clean_asset_id(const std::string& raw) {
	if (raw.empty() || raw == XS("Unknown").c_str())
		return {};
	if (raw.rfind(XS("rbxassetid://").c_str(), 0) == 0)
		return raw.substr(13);
	auto q = raw.find(XS("?id=").c_str());
	if (q != std::string::npos && q + 4 < raw.size()) {
		std::string id = raw.substr(q + 4);
		auto end = id.find_first_of(XS("& \n\r\t").c_str());
		if (end != std::string::npos)
			id.resize(end);
		return id;
	}
	auto pos = raw.find_last_of("=/");
	if (pos != std::string::npos && pos + 1 < raw.size())
		return raw.substr(pos + 1);
	return raw;
}

mesh_cache& mesh_cache::get() {
	static mesh_cache inst;
	return inst;
}

void mesh_cache::refresh(bool force) {
	auto now = GetTickCount64();
	if (last_refresh_) {
		// Force = quick catch-up; idle scrape stays infrequent so enable/render don't stall.
		auto gap = force ? 250ull : 1000ull;
		if ((now - last_refresh_) < gap)
			return;
	}

	auto mcp = find_mesh_content_provider();
	if (!(mcp))
		return;

	auto holder = memory->read<std::uint64_t>(mcp + Offsets::MeshContentProvider::LRUHolder);
	if (!(holder))
		return;
	auto lru = memory->read<std::uint64_t>(holder + Offsets::LRUHolder::MemEnforcedLRUCache);
	if (!(lru))
		return;
	auto sentinel = memory->read<std::uint64_t>(lru + Offsets::MemEnforcedLRUCache::Head);
	if (!(sentinel))
		return;
	auto node = memory->read<std::uint64_t>(sentinel + Offsets::LRUNode::Next);
	if (!(node) || node == sentinel)
		return;

	last_refresh_ = now;

	std::unordered_map<std::string, std::shared_ptr<cached_mesh>> temp;
	int max_nodes = 4000;

	while ((node) && node != sentinel && max_nodes-- > 0) {
		auto raw_id = memory->read_string(node + Offsets::LRUNode::AssetID);
		auto id = clean_asset_id(raw_id);

		if (!id.empty() && temp.find(id) == temp.end()) {
			auto pointer = memory->read<std::uint64_t>(node + Offsets::LRUNode::CachedItem);

			std::uint64_t mesh_data = 0;
			int vtx_count = 0, fac_count = 0;
			std::uint64_t vtx_start = 0, fac_start = 0;

			// CachedItem may be FileMeshData directly, a ptr at +0x40, or an embedded block.
			if ((pointer) && looks_like_mesh_data(pointer, vtx_count, fac_count, vtx_start, fac_start)) {
				mesh_data = pointer;
			} else if (pointer) {
				constexpr std::uint64_t kToMesh = 0x40;
				auto nested = memory->read<std::uint64_t>(pointer + kToMesh);
				if ((nested) && looks_like_mesh_data(nested, vtx_count, fac_count, vtx_start, fac_start))
					mesh_data = nested;
				else if (looks_like_mesh_data(pointer + kToMesh, vtx_count, fac_count, vtx_start, fac_start))
					mesh_data = pointer + kToMesh;
			}

			if (mesh_data && vtx_count > 0) {
				auto mesh = std::make_shared<cached_mesh>();
				mesh->asset_id = id;
				mesh->vertices.resize(static_cast<std::size_t>(vtx_count));
				mesh->faces.resize(static_cast<std::size_t>(fac_count));

				auto vb = static_cast<SIZE_T>(vtx_count) * sizeof(mesh_vertex);
				auto fb = static_cast<SIZE_T>(fac_count) * sizeof(mesh_face);
				if (memory->read_raw(vtx_start, mesh->vertices.data(), static_cast<std::uint32_t>(vb)) &&
				    memory->read_raw(fac_start, mesh->faces.data(), static_cast<std::uint32_t>(fb)) &&
				    !std::isnan(mesh->vertices[0].pos[0])) {
					std::vector<std::string> keys;
					collect_keys(raw_id, id, keys);
					for (const auto& k : keys)
						temp.emplace(k, mesh);
				}
			}
		}

		node = memory->read<std::uint64_t>(node + Offsets::LRUNode::Next);
	}

	std::lock_guard<std::mutex> lk(mtx_);
	for (auto& kv : temp)
		cache_[kv.first] = std::move(kv.second);
}

bool mesh_cache::find(const std::string& asset_id, cached_mesh& out) const {
	if (asset_id.empty() || asset_id == XS("Unknown").c_str())
		return false;

	std::vector<std::string> keys;
	auto cleaned = clean_asset_id(asset_id);
	collect_keys(asset_id, cleaned, keys);

	std::lock_guard<std::mutex> lk(mtx_);
	for (const auto& k : keys) {
		auto it = cache_.find(k);
		if (it == cache_.end() || !it->second) continue;
		out = *it->second;
		return true;
	}
	return false;
}

void mesh_cache::insert(const std::string& key, std::shared_ptr<cached_mesh> mesh) {
	if (key.empty() || !mesh)
		return;

	std::vector<std::string> keys;
	auto cleaned = clean_asset_id(key);
	collect_keys(key, cleaned, keys);

	std::lock_guard<std::mutex> lk(mtx_);
	for (const auto& k : keys)
		cache_[k] = mesh;
}

std::size_t mesh_cache::count() const {
	std::lock_guard<std::mutex> lk(mtx_);
	return cache_.size();
}

void mesh_cache::clear() {
	std::lock_guard<std::mutex> lk(mtx_);
	cache_.clear();
	last_refresh_ = 0;
}

} // namespace cheat
