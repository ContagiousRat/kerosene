#pragma once

#include <cstdint>

// Maple-confirmed FastCluster / render-entity RVAs (fallback when Offsets::FastClusterEntity::VTableRva is stale).
namespace RVA
{
    namespace FastClusterEntity
    {
        // Primary from Downloads\nigga.txt; keep older maple values as Confirmed fallbacks below.
        inline constexpr std::uintptr_t VTableRva = 0x72057f0;
    }

    namespace Chams
    {
        inline constexpr bool Resolved = true;

        namespace Confirmed
        {
            inline constexpr std::uintptr_t FastClusterEntityCOL = 0x6f99c78;
            inline constexpr std::uintptr_t FastClusterEntityVTable = 0x72057f0;
            inline constexpr std::uintptr_t RenderEntityCOL = 0x6f97a60;
            inline constexpr std::uintptr_t RenderEntityVTable = 0x71a0008;
            inline constexpr std::uintptr_t FastClusterEntityObjectSize = 0x130;
            inline constexpr std::uintptr_t RenderEntityObjectSize = 0x80;
            inline constexpr std::uintptr_t RenderQueueNameTable = 0x5efbad0;
            inline constexpr std::uintptr_t OpenGLCullModeTable = 0x652d3a0;
            inline constexpr std::uintptr_t OpenGLFillModeTable = 0x652d3b0;
            inline constexpr std::uintptr_t OpenGLDepthFunctionTable = 0x652d3d8;
        }
    }
}
