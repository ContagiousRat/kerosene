#pragma once

struct ID3D11Device;

namespace RivalsSkinUI
{
    void InitThumbs(ID3D11Device* device);
    void ShutdownThumbs();
    void DrawUtilityPanel();
}
