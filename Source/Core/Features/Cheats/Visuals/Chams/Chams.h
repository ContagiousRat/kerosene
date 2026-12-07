#pragma once

#include <d3d11.h>
#include <cstdint>

// Public entry for memory mesh chams (gelato port).
namespace Chams {

bool Init(ID3D11Device* device, ID3D11DeviceContext* context);
void Shutdown();
void Resize(unsigned width, unsigned height);

// Sync settings from Globals, begin_frame, draw all Player_Cache characters.
void Render();

// Call after ImGui_ImplDX11_RenderDrawData, before Present (GPU path).
void Flush(ID3D11RenderTargetView* rtv);

} // namespace Chams
