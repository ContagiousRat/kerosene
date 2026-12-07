#pragma once

#include <d3d11.h>
#include <string>
#include <unordered_map>

#include "imgui.h"

// Thumbnails for the skin and wrap changer cards.  The icon asset ids come
// from the game's own item definitions (skinrecord::read_images); the images
// come from Roblox's public thumbnail service (thumbnails.roblox.com, plain
// GETs, no login), fetched once on a background thread in batches and kept
// in %LOCALAPPDATA%\Module\thumbs\<id>.png, then loaded into D3D11 textures.  A
// name without an id, or an image that fails, simply has no texture (the
// card draws its monogram).
namespace itemthumbs
{
	void init(ID3D11Device* device);
	void shutdown();

	// name -> icon asset id (digits); added to (or replacing) what was set
	// before, so skin icons and wrap swatches share one cache.
	void set_ids(std::unordered_map<std::string, std::string> ids);
	bool has_ids();

	// The texture for `name`, or nullptr while it is not ready (asks for it).
	ImTextureID get(const std::string& name);
}
