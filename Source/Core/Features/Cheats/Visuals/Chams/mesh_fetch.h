#pragma once

#include <string>

namespace cheat {
namespace mesh_fetch {

bool fetch_and_cache(const std::string& mesh_id);
void set_cookie(const std::string& cookie);
std::string get_cookie();

} // namespace mesh_fetch
} // namespace cheat
