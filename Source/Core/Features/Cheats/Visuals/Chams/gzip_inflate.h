#pragma once

#include <cstdint>
#include <vector>

namespace cheat {
namespace gzip_inflate {

bool is_gzip(const std::vector<std::uint8_t>& data);
bool decompress(const std::vector<std::uint8_t>& in, std::vector<std::uint8_t>& out);

} // namespace gzip_inflate
} // namespace cheat
