#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace cheat {
namespace mesh_parser {

enum class kind : std::uint8_t {
	body = 0,
	accessory = 1,
	face = 2,
	hair = 3,
	character_mesh = 4,
	special = 5,
	other = 6
};

struct entry {
	std::uint64_t part{ 0 };
	std::uint64_t special_mesh{ 0 };
	std::uint64_t character{ 0 };
	kind kind{ kind::other };
	std::string name;
	std::string class_name;
	std::string mesh_id;
	std::string container;
};

std::vector<entry> collect(std::uint64_t character);
std::vector<entry> collect_drawable(std::uint64_t character);
std::vector<entry> collect_for_bounds(std::uint64_t character);

const char* kind_name(kind k);

} // namespace mesh_parser
} // namespace cheat
