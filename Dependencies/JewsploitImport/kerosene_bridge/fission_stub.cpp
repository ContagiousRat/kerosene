#include "features/lua/vm/FissionEmbed.h"

namespace Cheat {
namespace Features {
namespace FissionEmbed {

std::string DecompileLuauBytecode(const std::uint8_t* data, std::size_t n)
{
    (void)data;
    (void)n;
    return {};
}

void UnescapeLuaByteEscapes(std::string& src)
{
    (void)src;
}

} // namespace FissionEmbed
} // namespace Features
} // namespace Cheat
