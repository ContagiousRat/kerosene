#pragma once

#include "mesh_cache.h"

#include <cstdint>
#include <vector>

namespace cheat {
namespace mesh_file {

bool parse(const std::vector<std::uint8_t>& data, cached_mesh& out);

} // namespace mesh_file
} // namespace cheat
