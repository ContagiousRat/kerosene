#pragma once

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;

namespace ArsenalEspPreview {

// Offscreen Arsenal GLB preview for the ImGui ESP preview card.
void Tick(ID3D11Device* device, ID3D11DeviceContext* context);
void Shutdown();

// auto_rotate: -1 leave unchanged, 0 off, 1 on.
void ApplyInput(float yaw_delta, float pitch_delta, float zoom_delta, int auto_rotate, bool reset_view = false);
void NoteDemand();

ID3D11ShaderResourceView* GetSrv();
int GetWidth();
int GetHeight();
bool IsReady();

// Demand + tick + ImGui::Image for the current content region.
void RenderImGui(ID3D11Device* device, ID3D11DeviceContext* context);

}
