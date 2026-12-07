#pragma once

#include "mesh_cache.h"

#include <cstdint>
#include <vector>

namespace cheat {
namespace draco_decoder {

bool decode(const std::vector<std::uint8_t>& blob, cached_mesh& out);

} // namespace draco_decoder
} // namespace cheat
