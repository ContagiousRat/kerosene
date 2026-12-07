#pragma once

#include <cstdint>
#include <d3d11.h>

namespace AvatarCache
{
    // Headshot thumbnail for list rows.
    ID3D11ShaderResourceView* Get(std::uint64_t user_id);

    // Full-body avatar for the player preview pane.
    ID3D11ShaderResourceView* GetFull(std::uint64_t user_id);

    ID3D11ShaderResourceView* GetDiscord();

    // Kick off HTTP fetches for headshots (no GPU work).
    void Tick(const std::uint64_t* live_ids, int count);

    // Kick off HTTP fetches for headshots + full-body previews.
    void Preload(const std::uint64_t* user_ids, int count, bool include_full_body);

    // Upload at most a few pending textures this frame (call from render thread).
    void Pump(int max_uploads = 2);
}
