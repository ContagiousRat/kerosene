#pragma once

#include <d3d11.h>
#include <string>

// Neverlose menu shell hosted inside the Module overlay.
// Draw() runs after ImGui::NewFrame and before ImGui::Render.
// BeginFrame() runs before NewFrame so a font rebuild never lands
// after ESP text has already been submitted.
namespace NeverloseMenu {

    void Init(ID3D11Device* device, ID3D11DeviceContext* context);
    void Shutdown();
    void OnDeviceReset();
    void SetFontDirectory(const std::string& dir);
    // Build UI font atlas once DXGI backends are ready (embedded fonts work without disk assets).
    void PrimeFonts();
    void BeginFrame(bool menu_open);
    void Draw(bool menu_open);
    bool RequestExit();

}
