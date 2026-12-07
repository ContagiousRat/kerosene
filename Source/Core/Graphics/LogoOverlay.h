#pragma once

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace LogoOverlay {

// Load logo from exe assets / %LOCALAPPDATA%\\Module\\logo.png. Safe to call early.
void StartPreload();

// Build/upload D3D texture once device is ready; call every frame (cheap if idle).
void Tick(ID3D11Device* device);

// Draw when Settings::Logo_Enabled and Roblox (or overlay) is focused.
void Render(bool roblox_focused, bool menu_open);

// Shared mark for the menu sidebar wordmark (logo.png).
bool GetTexture(void** out_srv, int* out_w, int* out_h);

void Shutdown();

} // namespace LogoOverlay
