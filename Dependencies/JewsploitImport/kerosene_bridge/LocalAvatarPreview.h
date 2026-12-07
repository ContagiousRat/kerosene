#pragma once

#include <d3d11.h>

namespace LocalAvatarPreview {

// Multi-mesh Roblox avatar-3d (OBJ/MTL/textures) rendered offscreen for ESP preview.
void Initialize(ID3D11Device* device, ID3D11DeviceContext* ctx,
                unsigned width = 600, unsigned height = 900);
void Shutdown();
void Reset();

// Fetch Globals::LocalPlayer avatar when a real Roblox user id is available.
void Tick();

void Update(float dt_seconds);
void AddRotationDelta(float dyaw, float dpitch);
void AddZoom(float delta);
void SetAutoSpin(bool on);
bool IsAutoSpinning();
void NotifyManualInput();

// ImGui texture id (ID3D11ShaderResourceView*). Null until avatar is ready.
void* GetTextureID();
bool IsReady();

} // namespace LocalAvatarPreview
