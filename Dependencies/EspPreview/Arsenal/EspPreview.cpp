// Arsenal ESP preview — GLB path adapted from glock/maple for ImGui SRV.
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>

#include "EspPreview.h"
#include "defaultmodel.h"
#include "gltfloader.h"
#include "Globals.hxx"
#include "app/Settings.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "imgui.h"
#include "gui.hpp"
#include "features/visuals/ShaderChams.h"
#include "features/visuals/boxfill/BoxFill.h"

#pragma comment(lib, "d3dcompiler.lib")

namespace ArsenalEspPreview {
namespace {

constexpr int kWidth = 480;
constexpr int kHeight = 640;

constexpr float kPreviewRound = 22.f;

struct Settings {
    bool Box = false;
    int Box_Type = 0;
    bool Box_Fill = false;
    float Box_Fill_Transparency = 0.5f;
    char Colors_Box[16] = "#ffffff";
    bool Name = false;
    int Name_Type = 1;
    char Colors_Name[16] = "#ffffff";
    bool Healthbar = false;
    int Healthbar_Type = 0;
    char Colors_Healthbar[16] = "#4ade80";
    bool Health = false;
    char Colors_Health[16] = "#ffffff";
    bool Skeleton = false;
    char Colors_Skeleton[16] = "#ffffff";
    bool Distance = false;
    char Colors_Distance[16] = "#ffffff";
    bool Tool = false;
    char Colors_Tool[16] = "#ffffff";
    bool Snapline = false;
    int Snapline_Origin = 0;
    bool Snapline_Curvy = false;
    char Colors_Snapline[16] = "#ffffff";
    float Esp_Thickness = 2.f;
    float Esp_Gap = 2.f;
};

void ColorToHex(const float* rgba, char* out, size_t out_n)
{
    if (!out || out_n < 8)
        return;
    auto ch = [](float v) -> int {
        if (v < 0.f) v = 0.f;
        if (v > 1.f) v = 1.f;
        return (int)(v * 255.f + 0.5f);
    };
    std::snprintf(out, out_n, "#%02x%02x%02x", ch(rgba[0]), ch(rgba[1]), ch(rgba[2]));
}

Settings BuildSettingsFromGlobals()
{
    using namespace Globals::Visuals;
    Settings s{};
    s.Box = Box;
    s.Box_Type = Box_Type;
    s.Box_Fill = Box_Fill;
    s.Box_Fill_Transparency = Box_Fill_Transparency;
    s.Name = Name;
    s.Name_Type = Name_Type;
    s.Healthbar = Healthbar;
    s.Healthbar_Type = Healthbar_Type;
    s.Health = Health;
    s.Skeleton = Skeleton;
    s.Distance = Distance;
    s.Tool = Tool;
    s.Snapline = Snapline;
    s.Snapline_Origin = Snapline_Origin;
    s.Snapline_Curvy = Snapline_Curvy;
    s.Esp_Thickness = (float)Thickness;
    s.Esp_Gap = (float)Gap;
    ColorToHex(Colors::Box, s.Colors_Box, sizeof(s.Colors_Box));
    ColorToHex(Colors::Name, s.Colors_Name, sizeof(s.Colors_Name));
    ColorToHex(Colors::Healthbar, s.Colors_Healthbar, sizeof(s.Colors_Healthbar));
    ColorToHex(Colors::Health, s.Colors_Health, sizeof(s.Colors_Health));
    ColorToHex(Colors::Skeleton, s.Colors_Skeleton, sizeof(s.Colors_Skeleton));
    ColorToHex(Colors::Distance, s.Colors_Distance, sizeof(s.Colors_Distance));
    ColorToHex(Colors::Tool, s.Colors_Tool, sizeof(s.Colors_Tool));
    ColorToHex(Colors::Snapline, s.Colors_Snapline, sizeof(s.Colors_Snapline));
    return s;
}

struct alignas(16) ConstantBufferData {
    DirectX::XMMATRIX world;
    DirectX::XMMATRIX view;
    DirectX::XMMATRIX projection;
    DirectX::XMFLOAT4 light_dir;
    DirectX::XMFLOAT4 light_color;
    DirectX::XMFLOAT4 object_color;
    DirectX::XMFLOAT4 ambient_light;
};
static_assert(sizeof(ConstantBufferData) % 16 == 0, "constant buffer size");

const char* kShader = R"(
cbuffer ConstantBuffer : register(b0)
{
    matrix World;
    matrix View;
    matrix Projection;
    float4 LightDir;
    float4 LightColor;
    float4 ObjectColor;
    float4 AmbientLight;
};

Texture2D g_Texture : register(t0);
SamplerState g_Sampler : register(s0);

struct VS_INPUT
{
    float3 Pos : POSITION;
    float3 Norm : NORMAL;
    float2 Tex : TEXCOORD0;
    float4 Col : COLOR;
};

struct PS_INPUT
{
    float4 Pos : SV_POSITION;
    float3 Norm : NORMAL;
    float2 Tex : TEXCOORD0;
    float4 Col : COLOR;
    float3 WorldPos : TEXCOORD1;
};

PS_INPUT VS(VS_INPUT input)
{
    PS_INPUT output;
    float4 worldPos = mul(float4(input.Pos, 1.0f), World);
    output.WorldPos = worldPos.xyz;
    output.Pos = mul(worldPos, View);
    output.Pos = mul(output.Pos, Projection);
    output.Norm = mul(float4(input.Norm, 0.0f), World).xyz;
    output.Tex = input.Tex;
    output.Col = input.Col;
    return output;
}

float4 PS(PS_INPUT input) : SV_Target
{
    float4 texColor = g_Texture.Sample(g_Sampler, input.Tex);
    float3 norm = normalize(input.Norm);
    float3 lightDir = normalize(LightDir.xyz);
    float diff = max(dot(norm, lightDir), 0.0f);
    float3 ambient = AmbientLight.xyz;
    float3 diffuse = diff * LightColor.xyz;
    float3 finalColor = (ambient + diffuse) * input.Col.rgb * ObjectColor.rgb * texColor.rgb;
    return float4(finalColor, 1.0);
}
)";

template <typename T>
void Rel(T*& pointer) {
    if (pointer) {
        pointer->Release();
        pointer = nullptr;
    }
}

double QpcSeconds() {
    static double inverse = 0.0;
    if (inverse == 0.0) {
        LARGE_INTEGER freq{};
        QueryPerformanceFrequency(&freq);
        inverse = freq.QuadPart ? 1.0 / static_cast<double>(freq.QuadPart) : 0.0;
    }
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * inverse;
}

struct Rgb {
    uint8_t r = 255, g = 255, b = 255;
};

Rgb ParseHex(const char* hex) {
    unsigned r = 255, g = 255, b = 255;
    if (hex && hex[0] == '#')
        std::sscanf(hex + 1, "%02x%02x%02x", &r, &g, &b);
    return { static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b) };
}

struct Label {
    std::wstring text;
    float x = 0.f;
    float y = 0.f;
    float w = 0.f;
    Rgb color;
    bool center = true;
};

std::wstring Widen(const char* text) {
    if (!text || !text[0])
        return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (needed <= 1)
        return {};
    std::wstring out(static_cast<std::size_t>(needed - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, out.data(), needed);
    return out;
}

struct FrameSlot {
    std::mutex mu;
    std::vector<uint8_t> rgba;
    std::string png;
    int width = 0;
    int height = 0;
    std::uint64_t serial = 0;
    std::uint64_t png_serial = 0;
    float pending_yaw = 0.f;
    float pending_pitch = 0.f;
    float pending_zoom = 0.f;
    int pending_auto = -1;
    bool pending_reset = false;
};

FrameSlot g_slot;
std::atomic<ULONGLONG> g_demand{ 0 };

struct DxState {
    ID3D11DeviceContext* ctx = nullptr;
    bool armed = false;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
    ID3D11DepthStencilState* depth = nullptr;
    UINT stencil = 0;
    ID3D11BlendState* blend = nullptr;
    float factor[4]{};
    UINT mask = 0xffffffff;
    ID3D11RasterizerState* rast = nullptr;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    ID3D11GeometryShader* gs = nullptr;
    ID3D11InputLayout* layout = nullptr;
    ID3D11Buffer* vb = nullptr;
    UINT stride = 0;
    UINT offset = 0;
    ID3D11Buffer* ib = nullptr;
    DXGI_FORMAT ib_format = DXGI_FORMAT_UNKNOWN;
    UINT ib_offset = 0;
    D3D11_PRIMITIVE_TOPOLOGY topo = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11Buffer* vs_cb = nullptr;
    ID3D11Buffer* ps_cb = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    D3D11_VIEWPORT viewport{};
    UINT viewport_count = 0;

    explicit DxState(ID3D11DeviceContext* context) : ctx(context) {}

    void Capture() {
        if (!ctx)
            return;
        ctx->OMGetRenderTargets(1, &rtv, &dsv);
        ctx->OMGetDepthStencilState(&depth, &stencil);
        ctx->OMGetBlendState(&blend, factor, &mask);
        ctx->RSGetState(&rast);
        viewport_count = 1;
        ctx->RSGetViewports(&viewport_count, &viewport);
        ctx->VSGetShader(&vs, nullptr, nullptr);
        ctx->PSGetShader(&ps, nullptr, nullptr);
        ctx->GSGetShader(&gs, nullptr, nullptr);
        ctx->IAGetInputLayout(&layout);
        ctx->IAGetVertexBuffers(0, 1, &vb, &stride, &offset);
        ctx->IAGetIndexBuffer(&ib, &ib_format, &ib_offset);
        ctx->IAGetPrimitiveTopology(&topo);
        ctx->VSGetConstantBuffers(0, 1, &vs_cb);
        ctx->PSGetConstantBuffers(0, 1, &ps_cb);
        ctx->PSGetShaderResources(0, 1, &srv);
        ctx->PSGetSamplers(0, 1, &sampler);
        armed = true;
    }

    void Restore() {
        if (!armed || !ctx)
            return;
        armed = false;
        ctx->OMSetRenderTargets(1, &rtv, dsv);
        ctx->OMSetDepthStencilState(depth, stencil);
        ctx->OMSetBlendState(blend, factor, mask);
        ctx->RSSetState(rast);
        if (viewport_count)
            ctx->RSSetViewports(viewport_count, &viewport);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->GSSetShader(gs, nullptr, 0);
        ctx->IASetInputLayout(layout);
        ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        ctx->IASetIndexBuffer(ib, ib_format, ib_offset);
        ctx->IASetPrimitiveTopology(topo);
        ctx->VSSetConstantBuffers(0, 1, &vs_cb);
        ctx->PSSetConstantBuffers(0, 1, &ps_cb);
        ctx->PSSetShaderResources(0, 1, &srv);
        ctx->PSSetSamplers(0, 1, &sampler);
        Rel(rtv);
        Rel(dsv);
        Rel(depth);
        Rel(blend);
        Rel(rast);
        Rel(vs);
        Rel(ps);
        Rel(gs);
        Rel(layout);
        Rel(vb);
        Rel(ib);
        Rel(vs_cb);
        Rel(ps_cb);
        Rel(srv);
        Rel(sampler);
    }

    ~DxState() { Restore(); }
};

struct Part {
    DirectX::XMFLOAT3 center{};
    DirectX::XMFLOAT3 mn{ 1e9f, 1e9f, 1e9f };
    DirectX::XMFLOAT3 mx{ -1e9f, -1e9f, -1e9f };
    float up = 0.f;
    float lat = 0.f;
};

struct Seg {
    DirectX::XMFLOAT3 a{};
    DirectX::XMFLOAT3 b{};
};

class ArsenalPreview {
public:
    void Shutdown() {
        Rel(render_target_tex);
        Rel(render_target_view);
        Rel(depth_tex);
        Rel(depth_view);
        Rel(staging);
        Rel(display_tex);
        Rel(display_srv);
        Rel(vertex_shader);
        Rel(pixel_shader);
        Rel(input_layout);
        Rel(vertex_buffer);
        Rel(index_buffer);
        Rel(constant_buffer);
        Rel(raster_solid);
        Rel(depth_state);
        Rel(sampler);
        Rel(blend_opaque);
        Rel(white_srv);
        if (font) {
            DeleteObject(font);
            font = nullptr;
        }
        model.Clear();
        body_vert.clear();
        bones.clear();
        body_parts.clear();
        esp_part_uv.clear();
        shaders_ready = false;
        model_ready = false;
        model_tried = false;
        rt_ready = false;
        display_ready = false;
    }

    void Tick(ID3D11Device* device, ID3D11DeviceContext* context, const Settings& settings) {
        if (!device || !context)
            return;
        const double now = QpcSeconds();
        float dt = 0.016f;
        if (have_tick) {
            dt = static_cast<float>(now - last_tick);
            if (!(dt > 0.0001f) || dt > 0.1f)
                dt = 0.016f;
        }
        last_tick = now;
        have_tick = true;

        const bool demanded = GetTickCount64() - g_demand.load(std::memory_order_relaxed) < 1200;
        ConsumeInput(dt, demanded);
        if (!demanded)
            return;
        // Match white ESP preview: render every demanded frame (menu Hz), no 32 Hz cap.
        last_render = now;

        if (!EnsureGpu(device)) {
            PublishSolid(device, context, L"3D preview failed to start");
            return;
        }
        if (!model_tried) {
            model_tried = true;
            model_ready = LoadDefault(device);
        }
        if (!model_ready || !vertex_buffer) {
            PublishSolid(device, context, L"Arsenal model failed to load");
            return;
        }
        if (!RenderAndRead(device, context, settings))
            PublishSolid(device, context, L"3D preview frame failed");
    }

    ID3D11ShaderResourceView* Srv() const { return display_srv; }
    bool Ready() const { return display_ready && display_srv != nullptr; }
    bool GetEspBoxUV(float& u0, float& v0, float& u1, float& v1) const {
        if (!esp_box_valid)
            return false;
        u0 = esp_u0; v0 = esp_v0; u1 = esp_u1; v1 = esp_v1;
        return true;
    }
    const std::vector<float>& GetEspSkeletonUV() const { return esp_skel_uv; }
    const std::vector<std::array<std::pair<float, float>, 8>>& GetEspPartUV() const { return esp_part_uv; }

private:
    ModelViewer::ModelData model;
    std::vector<uint8_t> body_vert;
    std::vector<Seg> bones;
    std::vector<Part> body_parts;
    DirectX::XMFLOAT3 head{};
    bool has_head = false;
    bool use_index_skeleton = false;

    ID3D11Texture2D* render_target_tex = nullptr;
    ID3D11RenderTargetView* render_target_view = nullptr;
    ID3D11Texture2D* depth_tex = nullptr;
    ID3D11DepthStencilView* depth_view = nullptr;
    ID3D11Texture2D* staging = nullptr;
    ID3D11Texture2D* display_tex = nullptr;
    ID3D11ShaderResourceView* display_srv = nullptr;
    ID3D11VertexShader* vertex_shader = nullptr;
    ID3D11PixelShader* pixel_shader = nullptr;
    ID3D11InputLayout* input_layout = nullptr;
    ID3D11Buffer* vertex_buffer = nullptr;
    ID3D11Buffer* index_buffer = nullptr;
    ID3D11Buffer* constant_buffer = nullptr;
    ID3D11RasterizerState* raster_solid = nullptr;
    ID3D11DepthStencilState* depth_state = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    ID3D11BlendState* blend_opaque = nullptr;
    ID3D11ShaderResourceView* white_srv = nullptr;
    HFONT font = nullptr;

    bool shaders_ready = false;
    bool model_ready = false;
    bool model_tried = false;
    bool rt_ready = false;
    bool display_ready = false;
    int shader_attempts = 0;

    // Arsenal default GLB is thin along X and wide along Z, so yaw = pi/2
    // looks at the character's front. Framing matched to white ESP preview:
    // FOV 40°, pulled-back distance so the figure sits with padding (not cropped).
    float cam_yaw = 1.5707963f;
    float cam_pitch = 0.02f;
    float cam_distance = 3.75f; // pulled back so box/name/bars fit in the card
    float cam_fov = 38.f;
    // Aim at mid-torso so head, feet, and ESP chrome stay framed.
    DirectX::XMFLOAT3 cam_target{ 0.f, 0.02f, 0.f };
    bool auto_rotate = true;
    float spin_pause = 0.f;
    double last_tick = 0.0;
    double last_render = 0.0;
    bool have_tick = false;

    // UV-space ESP cache so ImGui overlays match the white ESP preview style.
    bool esp_box_valid = false;
    float esp_u0 = 0.f, esp_v0 = 0.f, esp_u1 = 1.f, esp_v1 = 1.f;
    std::vector<float> esp_skel_uv; // x0,y0,x1,y1 in 0..1
    std::vector<std::array<std::pair<float, float>, 8>> esp_part_uv; // chams AABBs

    void ConsumeInput(float dt, bool demanded) {
        float dyaw = 0.f, dpitch = 0.f, dzoom = 0.f;
        int auto_mode = -1;
        bool reset_view = false;
        {
            std::lock_guard<std::mutex> lock(g_slot.mu);
            dyaw = g_slot.pending_yaw;
            dpitch = g_slot.pending_pitch;
            dzoom = g_slot.pending_zoom;
            auto_mode = g_slot.pending_auto;
            reset_view = g_slot.pending_reset;
            g_slot.pending_yaw = 0.f;
            g_slot.pending_pitch = 0.f;
            g_slot.pending_zoom = 0.f;
            g_slot.pending_auto = -1;
            g_slot.pending_reset = false;
        }
        if (reset_view) {
            cam_yaw = 1.5707963f;
            cam_pitch = 0.02f;
            cam_distance = 3.75f;
            cam_fov = 38.f;
            cam_target = { 0.f, 0.02f, 0.f };
            spin_pause = 0.f;
            dyaw = 0.f;
            dpitch = 0.f;
            dzoom = 0.f;
        }
        cam_yaw += dyaw;
        cam_pitch = std::clamp(cam_pitch + dpitch, -1.55f, 1.55f);
        cam_distance = std::clamp(cam_distance + dzoom, 0.8f, 12.f);

        // Always spin — freeze / spin UI removed.
        Globals::Visuals::Esp_Preview_Spinning = true;
        Globals::Visuals::Esp_Preview_Freeze = false;
        const bool freeze = false;
        const bool spinning = true;
        auto_rotate = true;
        auto_mode = 1;

        const bool user_moved = std::fabs(dyaw) + std::fabs(dpitch) + std::fabs(dzoom) > 0.00001f;
        if (user_moved)
            spin_pause = 2.f; // brief pause after drag only
        if (spin_pause > 0.f) {
            spin_pause -= dt;
            if (spin_pause < 0.f)
                spin_pause = 0.f;
        }

        float speed = Globals::Visuals::Esp_Preview_Spin_Speed;
        if (speed < 0.05f) speed = 0.05f;
        if (speed > 5.f) speed = 5.f;
        // Base 0.35 rad/s × slider — applies the same frame (no lag gate).
        if (demanded && auto_rotate && !freeze && spin_pause <= 0.f)
            cam_yaw += dt * 0.35f * speed;
    }

    bool EnsureGpu(ID3D11Device* device) {
        if (!rt_ready && !CreateTargets(device))
            return false;
        if (!shaders_ready && shader_attempts < 3) {
            ++shader_attempts;
            shaders_ready = CreateShaders(device);
        }
        return shaders_ready && rt_ready;
    }

    bool CreateWhite(ID3D11Device* device) {
        if (white_srv)
            return true;
        const uint32_t white = 0xFFFFFFFFu;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = 1;
        desc.Height = 1;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = &white;
        data.SysMemPitch = 4;
        ID3D11Texture2D* tex = nullptr;
        if (FAILED(device->CreateTexture2D(&desc, &data, &tex)))
            return false;
        const HRESULT hr = device->CreateShaderResourceView(tex, nullptr, &white_srv);
        tex->Release();
        return SUCCEEDED(hr);
    }

    bool CreateShaders(ID3D11Device* device) {
        Rel(vertex_shader);
        Rel(pixel_shader);
        Rel(input_layout);
        Rel(constant_buffer);
        Rel(raster_solid);
        Rel(depth_state);
        Rel(sampler);
        Rel(blend_opaque);
        Rel(white_srv);
        ID3DBlob* vs_blob = nullptr;
        ID3DBlob* ps_blob = nullptr;
        ID3DBlob* errors = nullptr;
        const std::size_t bytes = std::strlen(kShader);
        HRESULT hr = D3DCompile(kShader, bytes, nullptr, nullptr, nullptr, "VS", "vs_4_0", 0, 0, &vs_blob, &errors);
        Rel(errors);
        if (FAILED(hr))
            return false;
        hr = D3DCompile(kShader, bytes, nullptr, nullptr, nullptr, "PS", "ps_4_0", 0, 0, &ps_blob, &errors);
        Rel(errors);
        if (FAILED(hr)) {
            Rel(vs_blob);
            return false;
        }
        hr = device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &vertex_shader);
        if (FAILED(hr)) {
            Rel(vs_blob);
            Rel(ps_blob);
            return false;
        }
        hr = device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr, &pixel_shader);
        Rel(ps_blob);
        if (FAILED(hr)) {
            Rel(vs_blob);
            return false;
        }
        const D3D11_INPUT_ELEMENT_DESC layout[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(ModelViewer::Vertex3D, position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(ModelViewer::Vertex3D, normal), D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ModelViewer::Vertex3D, texcoord), D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(ModelViewer::Vertex3D, color), D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        hr = device->CreateInputLayout(layout, 4, vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), &input_layout);
        Rel(vs_blob);
        if (FAILED(hr))
            return false;

        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = sizeof(ConstantBufferData);
        cb.Usage = D3D11_USAGE_DEFAULT;
        cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(device->CreateBuffer(&cb, nullptr, &constant_buffer)))
            return false;

        D3D11_RASTERIZER_DESC rast{};
        rast.FillMode = D3D11_FILL_SOLID;
        rast.CullMode = D3D11_CULL_NONE;
        rast.DepthClipEnable = TRUE;
        if (FAILED(device->CreateRasterizerState(&rast, &raster_solid)))
            return false;

        D3D11_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable = TRUE;
        depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        if (FAILED(device->CreateDepthStencilState(&depth, &depth_state)))
            return false;

        D3D11_SAMPLER_DESC samp{};
        samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samp.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        samp.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        samp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
        samp.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(device->CreateSamplerState(&samp, &sampler)))
            return false;

        D3D11_BLEND_DESC blend{};
        blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(device->CreateBlendState(&blend, &blend_opaque)))
            return false;
        return CreateWhite(device);
    }

    bool CreateTargets(ID3D11Device* device) {
        Rel(render_target_view);
        Rel(render_target_tex);
        Rel(depth_view);
        Rel(depth_tex);
        Rel(staging);
        Rel(display_srv);
        Rel(display_tex);
        rt_ready = false;
        display_ready = false;
        D3D11_TEXTURE2D_DESC color{};
        color.Width = kWidth;
        color.Height = kHeight;
        color.MipLevels = 1;
        color.ArraySize = 1;
        color.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        color.SampleDesc.Count = 1;
        color.Usage = D3D11_USAGE_DEFAULT;
        color.BindFlags = D3D11_BIND_RENDER_TARGET;
        if (FAILED(device->CreateTexture2D(&color, nullptr, &render_target_tex)))
            return false;
        if (FAILED(device->CreateRenderTargetView(render_target_tex, nullptr, &render_target_view)))
            return false;

        D3D11_TEXTURE2D_DESC depth = color;
        depth.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        depth.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(device->CreateTexture2D(&depth, nullptr, &depth_tex)))
            return false;
        if (FAILED(device->CreateDepthStencilView(depth_tex, nullptr, &depth_view)))
            return false;

        D3D11_TEXTURE2D_DESC stage = color;
        stage.Usage = D3D11_USAGE_STAGING;
        stage.BindFlags = 0;
        stage.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device->CreateTexture2D(&stage, nullptr, &staging)))
            return false;

        D3D11_TEXTURE2D_DESC display = color;
        display.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&display, nullptr, &display_tex)))
            return false;
        if (FAILED(device->CreateShaderResourceView(display_tex, nullptr, &display_srv)))
            return false;

        rt_ready = true;
        display_ready = true;
        return true;
    }

    bool CreateBuffers(ID3D11Device* device) {
        Rel(vertex_buffer);
        Rel(index_buffer);
        if (model.vertices.empty())
            return false;
        D3D11_BUFFER_DESC vb{};
        vb.ByteWidth = static_cast<UINT>(sizeof(ModelViewer::Vertex3D) * model.vertices.size());
        vb.Usage = D3D11_USAGE_DEFAULT;
        vb.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA vb_data{};
        vb_data.pSysMem = model.vertices.data();
        if (FAILED(device->CreateBuffer(&vb, &vb_data, &vertex_buffer)))
            return false;
        if (!model.indices.empty()) {
            D3D11_BUFFER_DESC ib{};
            ib.ByteWidth = static_cast<UINT>(sizeof(uint32_t) * model.indices.size());
            ib.Usage = D3D11_USAGE_DEFAULT;
            ib.BindFlags = D3D11_BIND_INDEX_BUFFER;
            D3D11_SUBRESOURCE_DATA ib_data{};
            ib_data.pSysMem = model.indices.data();
            if (FAILED(device->CreateBuffer(&ib, &ib_data, &index_buffer)))
                return false;
        }
        return true;
    }

    static bool IsToolName(const std::string& name) {
        std::string lower = name;
        for (char& ch : lower)
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return lower.find("handle") != std::string::npos || lower.find("slide") != std::string::npos
            || lower.find("barrel") != std::string::npos || lower.find("stock") != std::string::npos
            || lower.find("mag") != std::string::npos;
    }

    static float Axis(const DirectX::XMFLOAT3& p, int axis) {
        return axis == 0 ? p.x : (axis == 1 ? p.y : p.z);
    }

    void AccumulatePart(const ModelViewer::SubMesh& sub, Part& part, int& count) const {
        double sx = 0, sy = 0, sz = 0;
        count = 0;
        part.mn = { 1e9f, 1e9f, 1e9f };
        part.mx = { -1e9f, -1e9f, -1e9f };
        if (sub.index_offset >= model.indices.size())
            return;
        const std::size_t end = (std::min)(model.indices.size(), static_cast<std::size_t>(sub.index_offset) + sub.index_count);
        for (std::size_t i = sub.index_offset; i < end; ++i) {
            const uint32_t index = model.indices[i];
            if (index >= model.vertices.size())
                continue;
            const auto& position = model.vertices[index].position;
            sx += position.x;
            sy += position.y;
            sz += position.z;
            part.mn.x = (std::min)(part.mn.x, position.x);
            part.mn.y = (std::min)(part.mn.y, position.y);
            part.mn.z = (std::min)(part.mn.z, position.z);
            part.mx.x = (std::max)(part.mx.x, position.x);
            part.mx.y = (std::max)(part.mx.y, position.y);
            part.mx.z = (std::max)(part.mx.z, position.z);
            ++count;
        }
        if (!count)
            return;
        part.center = {
            static_cast<float>(sx / count),
            static_cast<float>(sy / count),
            static_cast<float>(sz / count)
        };
    }

    void MarkBody(const std::vector<int>& submesh_ids) {
        body_vert.assign(model.vertices.size(), 0);
        for (int id : submesh_ids) {
            if (id < 0 || id >= static_cast<int>(model.submeshes.size()))
                continue;
            const auto& sub = model.submeshes[static_cast<std::size_t>(id)];
            if (sub.index_offset >= model.indices.size())
                continue;
            const std::size_t end = (std::min)(model.indices.size(), static_cast<std::size_t>(sub.index_offset) + sub.index_count);
            for (std::size_t i = sub.index_offset; i < end; ++i) {
                const uint32_t index = model.indices[i];
                if (index < body_vert.size())
                    body_vert[index] = 1;
            }
        }
    }

    void LinkChain(const std::vector<Part>& chain) {
        for (std::size_t i = 1; i < chain.size(); ++i)
            bones.push_back({ chain[i - 1].center, chain[i].center });
    }

    void AttachSide(std::vector<Part> side, const Part& upper, const Part& lower, float median) {
        if (side.empty())
            return;
        if (side.size() < 2) {
            const Part& anchor = std::fabs(side[0].up - upper.up) <= std::fabs(side[0].up - lower.up) ? upper : lower;
            bones.push_back({ anchor.center, side[0].center });
            return;
        }
        std::sort(side.begin(), side.end(), [](const Part& a, const Part& b) { return a.lat < b.lat; });
        std::size_t split = 0;
        float best_gap = -1.f;
        for (std::size_t i = 0; i + 1 < side.size(); ++i) {
            const float gap = side[i + 1].lat - side[i].lat;
            if (gap > best_gap) {
                best_gap = gap;
                split = i;
            }
        }
        std::vector<Part> group_a(side.begin(), side.begin() + static_cast<std::ptrdiff_t>(split + 1));
        std::vector<Part> group_b(side.begin() + static_cast<std::ptrdiff_t>(split + 1), side.end());
        auto mean_lat = [](const std::vector<Part>& group) {
            float sum = 0.f;
            for (const Part& part : group)
                sum += part.lat;
            return group.empty() ? 0.f : sum / static_cast<float>(group.size());
        };
        std::vector<Part> arms;
        std::vector<Part> legs;
        if (std::fabs(mean_lat(group_a) - median) >= std::fabs(mean_lat(group_b) - median)) {
            arms = std::move(group_a);
            legs = std::move(group_b);
        } else {
            arms = std::move(group_b);
            legs = std::move(group_a);
        }
        auto by_up = [](const Part& a, const Part& b) { return a.up > b.up; };
        std::sort(arms.begin(), arms.end(), by_up);
        std::sort(legs.begin(), legs.end(), by_up);
        if (!arms.empty()) {
            bones.push_back({ upper.center, arms.front().center });
            LinkChain(arms);
        }
        if (!legs.empty()) {
            bones.push_back({ lower.center, legs.front().center });
            LinkChain(legs);
        }
    }

    void BuildRig() {
        bones.clear();
        body_parts.clear();
        has_head = false;
        use_index_skeleton = false;
        body_vert.assign(model.vertices.size(), 1);

        std::vector<int> body_ids;
        for (int i = 0; i < static_cast<int>(model.submeshes.size()); ++i) {
            if (!IsToolName(model.submeshes[static_cast<std::size_t>(i)].name))
                body_ids.push_back(i);
        }
        if (body_ids.size() < 3)
            body_ids.clear();
        if (body_ids.empty()) {
            for (int i = 0; i < static_cast<int>(model.submeshes.size()); ++i)
                body_ids.push_back(i);
        }
        if (!body_ids.empty())
            MarkBody(body_ids);

        std::vector<Part> parts;
        parts.reserve(body_ids.size());
        for (int id : body_ids) {
            Part part{};
            int count = 0;
            AccumulatePart(model.submeshes[static_cast<std::size_t>(id)], part, count);
            if (count)
                parts.push_back(part);
        }
        body_parts = parts;
        if (parts.size() < 3) {
            use_index_skeleton = true;
            return;
        }

        float mn[3] = { 1e9f, 1e9f, 1e9f };
        float mx[3] = { -1e9f, -1e9f, -1e9f };
        for (const Part& part : parts) {
            const float v[3] = { part.center.x, part.center.y, part.center.z };
            for (int axis = 0; axis < 3; ++axis) {
                mn[axis] = (std::min)(mn[axis], v[axis]);
                mx[axis] = (std::max)(mx[axis], v[axis]);
            }
        }
        int up = 0;
        int lat = 1;
        float up_extent = -1.f;
        float lat_extent = -1.f;
        for (int axis = 0; axis < 3; ++axis) {
            const float extent = mx[axis] - mn[axis];
            if (extent > up_extent) {
                up_extent = extent;
                up = axis;
            }
        }
        for (int axis = 0; axis < 3; ++axis) {
            if (axis == up)
                continue;
            const float extent = mx[axis] - mn[axis];
            if (extent > lat_extent) {
                lat_extent = extent;
                lat = axis;
            }
        }
        for (Part& part : parts) {
            part.up = Axis(part.center, up);
            part.lat = Axis(part.center, lat);
        }
        const Part* highest = &parts[0];
        for (const Part& part : parts) {
            if (part.up > highest->up)
                highest = &part;
        }
        head = highest->center;
        has_head = true;

        std::vector<float> lats;
        lats.reserve(parts.size());
        for (const Part& part : parts)
            lats.push_back(part.lat);
        std::sort(lats.begin(), lats.end());
        const float median = lats[lats.size() / 2];
        const float band = (std::max)((lats.back() - lats.front()) * 0.12f, 0.05f);

        std::vector<Part> center, left, right;
        for (const Part& part : parts) {
            if (std::fabs(part.lat - median) <= band)
                center.push_back(part);
            else if (part.lat > median)
                left.push_back(part);
            else
                right.push_back(part);
        }
        auto by_up = [](const Part& a, const Part& b) { return a.up > b.up; };
        std::sort(center.begin(), center.end(), by_up);
        LinkChain(center);

        Part upper = center.size() >= 2 ? center[1] : (center.empty() ? *highest : center.front());
        Part lower = center.empty() ? *highest : center.back();
        if (center.empty()) {
            DirectX::XMFLOAT3 sum{ 0.f, 0.f, 0.f };
            for (const Part& part : parts) {
                sum.x += part.center.x;
                sum.y += part.center.y;
                sum.z += part.center.z;
            }
            const float inv = 1.f / static_cast<float>(parts.size());
            upper.center = lower.center = { sum.x * inv, sum.y * inv, sum.z * inv };
            upper.up = lower.up = Axis(upper.center, up);
        }
        AttachSide(std::move(left), upper, lower, median);
        AttachSide(std::move(right), upper, lower, median);
        if (bones.empty())
            use_index_skeleton = true;
    }

    bool LoadDefault(ID3D11Device* device) {
        const bool loaded = ModelViewer::LoadGLBModelFromMemory(
            ModelViewer::g_default_model_bytes,
            ModelViewer::g_default_model_bytes_size,
            model,
            device);
        if (!loaded || model.vertices.empty())
            return false;
        if (!CreateBuffers(device))
            return false;
        BuildRig();
        return true;
    }

    void Camera(float width, float height, DirectX::XMMATRIX& world, DirectX::XMMATRIX& view, DirectX::XMMATRIX& proj) const {
        const DirectX::XMVECTOR target = DirectX::XMVectorSet(cam_target.x, cam_target.y, cam_target.z, 0.f);
        const float cos_p = std::cos(cam_pitch);
        const float sin_p = std::sin(cam_pitch);
        const float cos_y = std::cos(cam_yaw);
        const float sin_y = std::sin(cam_yaw);
        const DirectX::XMVECTOR eye = DirectX::XMVectorSet(
            cam_target.x + cam_distance * cos_p * sin_y,
            cam_target.y + cam_distance * sin_p,
            cam_target.z + cam_distance * cos_p * cos_y,
            0.f);
        const DirectX::XMVECTOR up = DirectX::XMVectorSet(0.f, 1.f, 0.f, 0.f);
        view = DirectX::XMMatrixLookAtLH(eye, target, up);
        const float aspect = height > 0.f ? width / height : 1.f;
        proj = DirectX::XMMatrixPerspectiveFovLH(DirectX::XMConvertToRadians(cam_fov), aspect, 0.01f, 100.f);
        const float scale = model.radius > 0.0001f ? (0.78f / model.radius) : 1.f;
        // Fill the preview so ESP (box/name/bars) stays readable end-to-end.
        world = DirectX::XMMatrixTranslation(-model.center.x, -model.center.y, -model.center.z)
            * DirectX::XMMatrixScaling(scale, scale, scale)
            * DirectX::XMMatrixTranslation(0.f, 0.f, 0.f);
    }

    bool RenderAndRead(ID3D11Device* device, ID3D11DeviceContext* context, const Settings& settings) {
        DirectX::XMMATRIX world, view, proj;
        Camera(static_cast<float>(kWidth), static_cast<float>(kHeight), world, view, proj);

        DxState saved(context);
        saved.Capture();

        // Transparent clear so the ImGui plate / Spotify theme wash shows behind the model.
        const float clear_color[4] = { 0.f, 0.f, 0.f, 0.f };
        context->OMSetRenderTargets(1, &render_target_view, depth_view);
        context->ClearRenderTargetView(render_target_view, clear_color);
        context->ClearDepthStencilView(depth_view, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.f, 0);
        D3D11_VIEWPORT viewport{};
        viewport.Width = static_cast<float>(kWidth);
        viewport.Height = static_cast<float>(kHeight);
        viewport.MaxDepth = 1.f;
        context->RSSetViewports(1, &viewport);
        context->OMSetDepthStencilState(depth_state, 0);
        context->OMSetBlendState(blend_opaque, nullptr, 0xffffffff);
        context->RSSetState(raster_solid);

        ConstantBufferData cb{};
        cb.world = DirectX::XMMatrixTranspose(world);
        cb.view = DirectX::XMMatrixTranspose(view);
        cb.projection = DirectX::XMMatrixTranspose(proj);
        DirectX::XMStoreFloat4(&cb.light_dir, DirectX::XMVector3Normalize(DirectX::XMVectorSet(0.5f, 1.f, 0.75f, 0.f)));
        cb.light_color = { 1.f, 1.f, 1.f, 1.2f };
        cb.ambient_light = { 0.35f, 0.35f, 0.35f, 1.f };

        const UINT stride = sizeof(ModelViewer::Vertex3D);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, &vertex_buffer, &stride, &offset);
        if (index_buffer)
            context->IASetIndexBuffer(index_buffer, DXGI_FORMAT_R32_UINT, 0);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->IASetInputLayout(input_layout);
        context->VSSetShader(vertex_shader, nullptr, 0);
        context->PSSetShader(pixel_shader, nullptr, 0);
        context->VSSetConstantBuffers(0, 1, &constant_buffer);
        context->PSSetConstantBuffers(0, 1, &constant_buffer);
        if (sampler)
            context->PSSetSamplers(0, 1, &sampler);

        auto draw_submeshes = [&]() {
            if (model.submeshes.empty()) {
                cb.object_color = { 1.f, 1.f, 1.f, 1.f };
                context->UpdateSubresource(constant_buffer, 0, nullptr, &cb, 0, 0);
                context->PSSetShaderResources(0, 1, &white_srv);
                if (index_buffer && !model.indices.empty())
                    context->DrawIndexed(static_cast<UINT>(model.indices.size()), 0, 0);
                else
                    context->Draw(static_cast<UINT>(model.vertices.size()), 0);
                return;
            }
            for (const auto& submesh : model.submeshes) {
                DirectX::XMFLOAT4 color{ 1.f, 1.f, 1.f, 1.f };
                ID3D11ShaderResourceView* texture = white_srv;
                if (submesh.material_index >= 0 && submesh.material_index < static_cast<int>(model.materials.size())) {
                    const auto& material = model.materials[static_cast<std::size_t>(submesh.material_index)];
                    color.x *= material.base_color_factor.x;
                    color.y *= material.base_color_factor.y;
                    color.z *= material.base_color_factor.z;
                    color.w *= material.base_color_factor.w;
                    if (material.texture_index >= 0 && material.texture_index < static_cast<int>(model.textures.size())) {
                        if (model.textures[static_cast<std::size_t>(material.texture_index)].srv)
                            texture = model.textures[static_cast<std::size_t>(material.texture_index)].srv;
                    }
                }
                cb.object_color = color;
                context->UpdateSubresource(constant_buffer, 0, nullptr, &cb, 0, 0);
                context->PSSetShaderResources(0, 1, &texture);
                if (index_buffer && submesh.index_count > 0)
                    context->DrawIndexed(submesh.index_count, submesh.index_offset, 0);
            }
        };
        draw_submeshes();

        ID3D11ShaderResourceView* unbound = nullptr;
        context->PSSetShaderResources(0, 1, &unbound);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(staging, render_target_tex);
        saved.Restore();

        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)) || !mapped.pData)
            return false;
        std::vector<uint8_t> rgba(static_cast<std::size_t>(kWidth) * kHeight * 4);
        const auto* source = static_cast<const uint8_t*>(mapped.pData);
        for (int y = 0; y < kHeight; ++y)
            std::memcpy(rgba.data() + static_cast<std::size_t>(y) * kWidth * 4, source + static_cast<std::size_t>(y) * mapped.RowPitch, static_cast<std::size_t>(kWidth) * 4);
        context->Unmap(staging, 0);

        // Cache projected bounds/skeleton for ImGui ESP (same look as white preview).
        // Keep the RT clean — overlays are drawn in RenderImGui.
        CacheEspProjection(settings, world * view * proj);
        (void)settings;
        Publish(device, context, std::move(rgba));
        return true;
    }

    void CacheEspProjection(const Settings& settings, const DirectX::XMMATRIX& wvp) {
        esp_box_valid = false;
        esp_skel_uv.clear();
        esp_part_uv.clear();
        float min_x = 1e9f, min_y = 1e9f, max_x = -1e9f, max_y = -1e9f;
        bool any_point = false;
        const bool mask = !body_vert.empty() && body_vert.size() == model.vertices.size();
        for (std::size_t i = 0; i < model.vertices.size(); ++i) {
            if (mask && !body_vert[i])
                continue;
            float x = 0.f, y = 0.f;
            if (!Project(wvp, model.vertices[i].position, x, y))
                continue;
            min_x = (std::min)(min_x, x);
            min_y = (std::min)(min_y, y);
            max_x = (std::max)(max_x, x);
            max_y = (std::max)(max_y, y);
            any_point = true;
        }
        if (!any_point)
            return;
        min_x -= 2.f;
        min_y -= 2.f;
        max_x += 2.f;
        max_y += 2.f;
        const float inv_w = 1.f / static_cast<float>(kWidth);
        const float inv_h = 1.f / static_cast<float>(kHeight);
        esp_u0 = std::clamp(min_x * inv_w, 0.f, 1.f);
        esp_v0 = std::clamp(min_y * inv_h, 0.f, 1.f);
        esp_u1 = std::clamp(max_x * inv_w, 0.f, 1.f);
        esp_v1 = std::clamp(max_y * inv_h, 0.f, 1.f);
        esp_box_valid = esp_u1 > esp_u0 && esp_v1 > esp_v0;

        const bool want_skel = settings.Skeleton || Globals::Visuals::Skeleton
            || Globals::Visuals::Chams;
        if (want_skel) {
            auto push_seg = [&](const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b) {
                float x0, y0, x1, y1;
                if (!Project(wvp, a, x0, y0) || !Project(wvp, b, x1, y1))
                    return;
                esp_skel_uv.push_back(x0 * inv_w);
                esp_skel_uv.push_back(y0 * inv_h);
                esp_skel_uv.push_back(x1 * inv_w);
                esp_skel_uv.push_back(y1 * inv_h);
            };
            if (!bones.empty() && !use_index_skeleton) {
                for (const Seg& seg : bones)
                    push_seg(seg.a, seg.b);
            }
        }

        if (Globals::Visuals::Chams || settings.Box) {
            for (const Part& part : body_parts) {
                if (!(part.mx.x >= part.mn.x && part.mx.y >= part.mn.y && part.mx.z >= part.mn.z))
                    continue;
                const DirectX::XMFLOAT3 corners[8] = {
                    { part.mn.x, part.mn.y, part.mn.z }, { part.mx.x, part.mn.y, part.mn.z },
                    { part.mn.x, part.mx.y, part.mn.z }, { part.mx.x, part.mx.y, part.mn.z },
                    { part.mn.x, part.mn.y, part.mx.z }, { part.mx.x, part.mn.y, part.mx.z },
                    { part.mn.x, part.mx.y, part.mx.z }, { part.mx.x, part.mx.y, part.mx.z },
                };
                std::array<std::pair<float, float>, 8> uv{};
                int ok = 0;
                for (int i = 0; i < 8; ++i) {
                    float sx = 0.f, sy = 0.f;
                    if (!Project(wvp, corners[i], sx, sy))
                        continue;
                    uv[static_cast<std::size_t>(i)] = { sx * inv_w, sy * inv_h };
                    ++ok;
                }
                if (ok >= 4)
                    esp_part_uv.push_back(uv);
            }
        }
    }

    static bool Project(const DirectX::XMMATRIX& wvp, const DirectX::XMFLOAT3& position, float& x, float& y) {
        const DirectX::XMVECTOR projected = DirectX::XMVector4Transform(DirectX::XMVectorSet(position.x, position.y, position.z, 1.f), wvp);
        const float w = DirectX::XMVectorGetW(projected);
        if (w < 0.0001f)
            return false;
        const float ndc_x = DirectX::XMVectorGetX(projected) / w;
        const float ndc_y = DirectX::XMVectorGetY(projected) / w;
        x = (ndc_x + 1.f) * 0.5f * static_cast<float>(kWidth);
        y = (1.f - ndc_y) * 0.5f * static_cast<float>(kHeight);
        return std::isfinite(x) && std::isfinite(y);
    }

    struct Canvas {
        std::vector<uint8_t>& pixels;
        void Blend(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) const {
            if (static_cast<unsigned>(x) >= kWidth || static_cast<unsigned>(y) >= kHeight || a == 0)
                return;
            uint8_t* p = pixels.data() + (static_cast<std::size_t>(y) * kWidth + x) * 4;
            if (a == 255) {
                p[0] = r;
                p[1] = g;
                p[2] = b;
                p[3] = 255;
                return;
            }
            const int src = a;
            const int inv = 255 - src;
            p[0] = static_cast<uint8_t>((r * src + p[0] * inv) / 255);
            p[1] = static_cast<uint8_t>((g * src + p[1] * inv) / 255);
            p[2] = static_cast<uint8_t>((b * src + p[2] * inv) / 255);
            p[3] = 255;
        }
        void Fill(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) const {
            if (x0 > x1)
                std::swap(x0, x1);
            if (y0 > y1)
                std::swap(y0, y1);
            x0 = (std::max)(x0, 0);
            y0 = (std::max)(y0, 0);
            x1 = (std::min)(x1, kWidth);
            y1 = (std::min)(y1, kHeight);
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                    Blend(x, y, r, g, b, a);
        }
        void Line(float x0, float y0, float x1, float y1, uint8_t r, uint8_t g, uint8_t b, int radius) const {
            const float dx = x1 - x0;
            const float dy = y1 - y0;
            const int steps = (std::max)(1, static_cast<int>(std::ceil(std::sqrt(dx * dx + dy * dy))));
            for (int i = 0; i <= steps; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(steps);
                const int x = static_cast<int>(std::lround(x0 + dx * t));
                const int y = static_cast<int>(std::lround(y0 + dy * t));
                for (int oy = -radius; oy <= radius; ++oy)
                    for (int ox = -radius; ox <= radius; ++ox)
                        if (ox * ox + oy * oy <= radius * radius + radius)
                            Blend(x + ox, y + oy, r, g, b, 255);
            }
        }
        void Stroke(int x0, int y0, int x1, int y1, int thickness, uint8_t r, uint8_t g, uint8_t b) const {
            if (x0 > x1)
                std::swap(x0, x1);
            if (y0 > y1)
                std::swap(y0, y1);
            if (thickness < 1)
                thickness = 1;
            Fill(x0, y0, x1, y0 + thickness, r, g, b);
            Fill(x0, y1 - thickness, x1, y1, r, g, b);
            Fill(x0, y0, x0 + thickness, y1, r, g, b);
            Fill(x1 - thickness, y0, x1, y1, r, g, b);
        }
    };

    void PaintEsp(std::vector<uint8_t>& rgba, const Settings& settings, const DirectX::XMMATRIX& wvp) {
        const bool any = settings.Box || settings.Name || settings.Healthbar || settings.Health
            || settings.Skeleton || settings.Distance || settings.Tool || settings.Snapline;
        if (!any)
            return;

        float min_x = 1e9f, min_y = 1e9f, max_x = -1e9f, max_y = -1e9f;
        bool any_point = false;
        const bool mask = !body_vert.empty() && body_vert.size() == model.vertices.size();
        for (std::size_t i = 0; i < model.vertices.size(); ++i) {
            if (mask && !body_vert[i])
                continue;
            float x = 0.f, y = 0.f;
            if (!Project(wvp, model.vertices[i].position, x, y))
                continue;
            min_x = (std::min)(min_x, x);
            min_y = (std::min)(min_y, y);
            max_x = (std::max)(max_x, x);
            max_y = (std::max)(max_y, y);
            any_point = true;
        }
        if (!any_point)
            return;
        min_x -= 3.f;
        min_y -= 3.f;
        max_x += 3.f;
        max_y += 3.f;

        Canvas canvas{ rgba };
        const Rgb box = ParseHex(settings.Colors_Box);
        const Rgb bone = ParseHex(settings.Colors_Skeleton);
        const Rgb bar = ParseHex(settings.Colors_Healthbar);
        const Rgb name_col = ParseHex(settings.Colors_Name);
        const Rgb dist_col = ParseHex(settings.Colors_Distance);
        const Rgb tool_col = ParseHex(settings.Colors_Tool);
        const Rgb hp_col = ParseHex(settings.Colors_Health);
        const Rgb line = ParseHex(settings.Colors_Snapline);

        auto project_seg = [&](const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b) {
            float x0, y0, x1, y1;
            if (Project(wvp, a, x0, y0) && Project(wvp, b, x1, y1)) {
                canvas.Line(x0, y0, x1, y1, 0, 0, 0, 1);
                canvas.Line(x0, y0, x1, y1, bone.r, bone.g, bone.b, 0);
            }
        };

        if (settings.Skeleton) {
            if (!bones.empty() && !use_index_skeleton) {
                for (const Seg& seg : bones)
                    project_seg(seg.a, seg.b);
            } else if (model.indices.size() > 2) {
                for (std::size_t i = 0; i + 1 < model.indices.size(); i += 18) {
                    const uint32_t i0 = model.indices[i];
                    const uint32_t i1 = model.indices[i + 1];
                    if (i0 < model.vertices.size() && i1 < model.vertices.size())
                        project_seg(model.vertices[i0].position, model.vertices[i1].position);
                }
            }
        }

        const int bx0 = static_cast<int>(std::lround(min_x));
        const int by0 = static_cast<int>(std::lround(min_y));
        const int bx1 = static_cast<int>(std::lround(max_x));
        const int by1 = static_cast<int>(std::lround(max_y));
        if (settings.Box) {
            if (settings.Box_Fill) {
                float fill_a = settings.Box_Fill_Transparency;
                if (fill_a < 0.05f)
                    fill_a = 0.05f;
                if (fill_a > 0.95f)
                    fill_a = 0.95f;
                canvas.Fill(bx0 + 1, by0 + 1, bx1 - 1, by1 - 1, box.r, box.g, box.b, static_cast<uint8_t>(std::lround(fill_a * 255.f)));
            }
            if (settings.Box_Type == 1) {
                float length = (std::min)(max_x - min_x, max_y - min_y) * 0.25f;
                length = (std::min)(length, 50.f);
                length = (std::min)(length, (std::min)(max_x - min_x, max_y - min_y) * 0.5f - 1.f);
                if (length > 1.f) {
                    const int x1 = bx0;
                    const int y1 = by0;
                    const int x2 = bx1;
                    const int y2 = by1;
                    const int len = static_cast<int>(std::lround(length));
                    auto bar_pair = [&](int ax, int ay, int bx, int by, bool black) {
                        const uint8_t r = black ? 0 : box.r;
                        const uint8_t g = black ? 0 : box.g;
                        const uint8_t b = black ? 0 : box.b;
                        canvas.Fill(ax, ay, bx, by, r, g, b);
                    };
                    bar_pair(x1 - 1, y1 - 1, x1 + len + 1, y1 + 1, true);
                    bar_pair(x1 - 1, y1 - 1, x1 + 1, y1 + len + 1, true);
                    bar_pair(x2 - len - 1, y1 - 1, x2 + 1, y1 + 1, true);
                    bar_pair(x2 - 1, y1 - 1, x2 + 1, y1 + len + 1, true);
                    bar_pair(x1 - 1, y2 - 1, x1 + len + 1, y2 + 1, true);
                    bar_pair(x1 - 1, y2 - len - 1, x1 + 1, y2 + 1, true);
                    bar_pair(x2 - len - 1, y2 - 1, x2 + 1, y2 + 1, true);
                    bar_pair(x2 - 1, y2 - len - 1, x2 + 1, y2 + 1, true);
                    bar_pair(x1, y1, x1 + len, y1 + 1, false);
                    bar_pair(x1, y1, x1 + 1, y1 + len, false);
                    bar_pair(x2 - len, y1, x2, y1 + 1, false);
                    bar_pair(x2 - 1, y1, x2, y1 + len, false);
                    bar_pair(x1, y2 - 1, x1 + len, y2, false);
                    bar_pair(x1, y2 - len, x1 + 1, y2, false);
                    bar_pair(x2 - len, y2 - 1, x2, y2, false);
                    bar_pair(x2 - 1, y2 - len, x2, y2, false);
                }
            } else {
                canvas.Stroke(bx0 - 1, by0 - 1, bx1 + 1, by1 + 1, 3, 0, 0, 0);
                canvas.Stroke(bx0, by0, bx1, by1, 1, box.r, box.g, box.b);
            }
        }

        float head_x = (min_x + max_x) * 0.5f;
        float head_y = min_y;
        if (has_head) {
            float hx = 0.f, hy = 0.f;
            if (Project(wvp, head, hx, hy)) {
                head_x = hx;
                head_y = hy;
            }
        }
        if (settings.Snapline) {
            float ox = static_cast<float>(kWidth) * 0.5f;
            float oy = settings.Snapline_Origin == 1 ? static_cast<float>(kHeight) * 0.5f : static_cast<float>(kHeight) - 2.f;
            auto stroke = [&](float x0, float y0, float x1, float y1) {
                canvas.Line(x0, y0, x1, y1, 0, 0, 0, 1);
                canvas.Line(x0, y0, x1, y1, line.r, line.g, line.b, 0);
            };
            if (settings.Snapline_Curvy) {
                const float mx = (ox + head_x) * 0.5f;
                const float my = (std::min)(oy, head_y) - std::fabs(head_y - oy) * 0.25f - 20.f;
                float px = ox, py = oy;
                for (int i = 1; i <= 12; ++i) {
                    const float t = static_cast<float>(i) / 12.f;
                    const float u = 1.f - t;
                    const float x = u * u * ox + 2.f * u * t * mx + t * t * head_x;
                    const float y = u * u * oy + 2.f * u * t * my + t * t * head_y;
                    stroke(px, py, x, y);
                    px = x;
                    py = y;
                }
            } else {
                stroke(ox, oy, head_x, head_y);
            }
        }

        const float time_sec = static_cast<float>(GetTickCount64() % 6000) / 1000.f;
        float ratio = time_sec < 3.f ? (1.f - time_sec / 3.f) : ((time_sec - 3.f) / 3.f);
        ratio = 0.18f + 0.82f * std::clamp(ratio, 0.f, 1.f);
        float gap = settings.Esp_Gap;
        float bar_th = settings.Esp_Thickness;
        if (!(gap > 0.f))
            gap = 2.f;
        if (!(bar_th > 0.5f))
            bar_th = 2.f;
        const int bar_x = static_cast<int>(std::lround(min_x - gap - bar_th - 3.f));
        const int bar_y0 = static_cast<int>(std::lround(min_y - 1.f));
        const int bar_y1 = static_cast<int>(std::lround(max_y + 1.f));
        const int bar_w = (std::max)(1, static_cast<int>(std::lround(bar_th)));
        if (settings.Healthbar) {
            canvas.Fill(bar_x - 1, bar_y0 - 1, bar_x + bar_w + 1, bar_y1 + 1, 0, 0, 0, 255);
            canvas.Fill(bar_x, bar_y0, bar_x + bar_w, bar_y1, 130, 130, 130, 150);
            const int fill_h = static_cast<int>(std::lround((bar_y1 - bar_y0) * ratio));
            Rgb fill = bar;
            if (settings.Healthbar_Type == 1) {
                if (ratio > 0.5f) {
                    const float t = (ratio - 0.5f) * 2.f;
                    fill = { static_cast<uint8_t>((1.f - t) * 255.f), 255, static_cast<uint8_t>(0.2f * 255.f) };
                } else {
                    const float t = ratio * 2.f;
                    fill = { 255, static_cast<uint8_t>(t * 255.f), static_cast<uint8_t>(0.15f * 255.f) };
                }
            }
            if (fill_h > 0)
                canvas.Fill(bar_x, bar_y1 - fill_h, bar_x + bar_w, bar_y1, fill.r, fill.g, fill.b, 255);
        }

        std::vector<Label> labels;
        if (settings.Name) {
            const char* text = "Display";
            if (settings.Name_Type == 0)
                text = "Player";
            else if (settings.Name_Type == 2)
                text = "Player [Display]";
            labels.push_back({ Widen(text), (min_x + max_x) * 0.5f - 140.f, min_y - 18.f, 280.f, name_col, true });
        }
        float below = max_y + 4.f;
        if (settings.Distance) {
            labels.push_back({ Widen("[42m]"), (min_x + max_x) * 0.5f - 80.f, below, 160.f, dist_col, true });
            below += 16.f;
        }
        if (settings.Tool) {
            labels.push_back({ Widen("Tool"), (min_x + max_x) * 0.5f - 80.f, below, 160.f, tool_col, true });
        }
        if (settings.Health) {
            char hp[32];
            std::snprintf(hp, sizeof(hp), "[%d]", static_cast<int>(std::lround(ratio * 100.f)));
            float anchor = min_x - 6.f;
            if (settings.Healthbar)
                anchor -= bar_th + gap;
            labels.push_back({ Widen(hp), anchor - 70.f, min_y - 2.f, 70.f, hp_col, false });
        }
        DrawLabels(rgba, labels);
    }

    void DrawLabels(std::vector<uint8_t>& rgba, const std::vector<Label>& labels) {
        if (labels.empty())
            return;
        if (!font) {
            font = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        }
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = kWidth;
        info.bmiHeader.biHeight = -kHeight;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HDC screen = GetDC(nullptr);
        HDC mem = CreateCompatibleDC(screen);
        HBITMAP dib = mem ? CreateDIBSection(mem, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
        if (!dib || !bits || !mem) {
            if (dib)
                DeleteObject(dib);
            if (mem)
                DeleteDC(mem);
            if (screen)
                ReleaseDC(nullptr, screen);
            return;
        }
        auto* dst = static_cast<uint8_t*>(bits);
        for (int i = 0; i < kWidth * kHeight; ++i) {
            dst[i * 4 + 0] = rgba[static_cast<std::size_t>(i) * 4 + 2];
            dst[i * 4 + 1] = rgba[static_cast<std::size_t>(i) * 4 + 1];
            dst[i * 4 + 2] = rgba[static_cast<std::size_t>(i) * 4 + 0];
            dst[i * 4 + 3] = 255;
        }
        HGDIOBJ old_bmp = SelectObject(mem, dib);
        HGDIOBJ old_font = font ? SelectObject(mem, font) : nullptr;
        SetBkMode(mem, TRANSPARENT);
        for (const Label& label : labels) {
            RECT rect{
                static_cast<LONG>(std::lround(label.x)),
                static_cast<LONG>(std::lround(label.y)),
                static_cast<LONG>(std::lround(label.x + label.w)),
                static_cast<LONG>(std::lround(label.y + 18.f))
            };
            const UINT format = DT_TOP | DT_SINGLELINE | DT_NOCLIP | (label.center ? DT_CENTER : DT_RIGHT);
            auto draw = [&](int ox, int oy, COLORREF color) {
                RECT shifted = rect;
                OffsetRect(&shifted, ox, oy);
                SetTextColor(mem, color);
                DrawTextW(mem, label.text.c_str(), static_cast<int>(label.text.size()), &shifted, format);
            };
            for (int oy = -1; oy <= 1; ++oy)
                for (int ox = -1; ox <= 1; ++ox)
                    if (ox || oy)
                        draw(ox, oy, RGB(0, 0, 0));
            draw(0, 0, RGB(label.color.r, label.color.g, label.color.b));
        }
        for (int i = 0; i < kWidth * kHeight; ++i) {
            rgba[static_cast<std::size_t>(i) * 4 + 0] = dst[i * 4 + 2];
            rgba[static_cast<std::size_t>(i) * 4 + 1] = dst[i * 4 + 1];
            rgba[static_cast<std::size_t>(i) * 4 + 2] = dst[i * 4 + 0];
            rgba[static_cast<std::size_t>(i) * 4 + 3] = 255;
        }
        if (old_font)
            SelectObject(mem, old_font);
        SelectObject(mem, old_bmp);
        DeleteObject(dib);
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
    }

    void PublishSolid(ID3D11Device* device, ID3D11DeviceContext* context, const wchar_t* text) {
        std::vector<uint8_t> rgba(static_cast<std::size_t>(kWidth) * kHeight * 4);
        for (std::size_t i = 0; i < rgba.size(); i += 4) {
            rgba[i] = 14;
            rgba[i + 1] = 15;
            rgba[i + 2] = 18;
            rgba[i + 3] = 255;
        }
        Label label;
        label.text = text ? text : L"";
        label.x = 20.f;
        label.y = static_cast<float>(kHeight) * 0.5f - 8.f;
        label.w = static_cast<float>(kWidth) - 40.f;
        label.color = { 220, 220, 226 };
        label.center = true;
        DrawLabels(rgba, { label });
        Publish(device, context, std::move(rgba));
    }

    void Publish(ID3D11Device* device, ID3D11DeviceContext* context, std::vector<uint8_t> rgba) {
        {
            std::lock_guard<std::mutex> lock(g_slot.mu);
            g_slot.rgba = rgba;
            g_slot.width = kWidth;
            g_slot.height = kHeight;
            ++g_slot.serial;
        }
        if (device && context && display_tex && !rgba.empty())
            context->UpdateSubresource(display_tex, 0, nullptr, rgba.data(), kWidth * 4, 0);
    }
};

ArsenalPreview g_preview;

} // namespace

void Tick(ID3D11Device* device, ID3D11DeviceContext* context) {
    const Settings settings = BuildSettingsFromGlobals();
    g_preview.Tick(device, context, settings);
}

void Shutdown() {
    g_preview.Shutdown();
    std::lock_guard<std::mutex> lock(g_slot.mu);
    g_slot.rgba.clear();
    g_slot.png.clear();
    g_slot.serial++;
    g_slot.png_serial = 0;
}

void ApplyInput(float yaw_delta, float pitch_delta, float zoom_delta, int auto_rotate, bool reset_view) {
    if (!std::isfinite(yaw_delta))
        yaw_delta = 0.f;
    if (!std::isfinite(pitch_delta))
        pitch_delta = 0.f;
    if (!std::isfinite(zoom_delta))
        zoom_delta = 0.f;
    yaw_delta = std::clamp(yaw_delta, -4.f, 4.f);
    pitch_delta = std::clamp(pitch_delta, -4.f, 4.f);
    zoom_delta = std::clamp(zoom_delta, -8.f, 8.f);
    std::lock_guard<std::mutex> lock(g_slot.mu);
    if (reset_view) {
        g_slot.pending_yaw = 0.f;
        g_slot.pending_pitch = 0.f;
        g_slot.pending_zoom = 0.f;
        g_slot.pending_reset = true;
    } else {
        g_slot.pending_yaw += yaw_delta;
        g_slot.pending_pitch += pitch_delta;
        g_slot.pending_zoom += zoom_delta;
    }
    if (auto_rotate == 0 || auto_rotate == 1)
        g_slot.pending_auto = auto_rotate;
}

void NoteDemand() {
    g_demand.store(GetTickCount64(), std::memory_order_relaxed);
}

ID3D11ShaderResourceView* GetSrv() {
    return g_preview.Srv();
}

int GetWidth() { return kWidth; }
int GetHeight() { return kHeight; }

bool IsReady() {
    return g_preview.Ready();
}

void RenderImGui(ID3D11Device* device, ID3D11DeviceContext* context) {
    NoteDemand();
    Tick(device, context);

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // RT is portrait (kWidth×kHeight); fit inside avail without stretching.
    const float tex_aspect = (kHeight > 0) ? (static_cast<float>(kWidth) / static_cast<float>(kHeight)) : 0.75f;
    float draw_w = avail.x;
    float draw_h = avail.y;
    if (avail.x > 1.f && avail.y > 1.f && tex_aspect > 0.f) {
        if (avail.x / avail.y > tex_aspect) {
            draw_h = avail.y;
            draw_w = avail.y * tex_aspect;
        } else {
            draw_w = avail.x;
            draw_h = avail.x / tex_aspect;
        }
    }
    const ImVec2 img_min(origin.x + (avail.x - draw_w) * 0.5f, origin.y + (avail.y - draw_h) * 0.5f);
    const ImVec2 img_max(img_min.x + draw_w, img_min.y + draw_h);

    ImGui::InvisibleButton("##arsenal_preview_drag", avail);
    const bool hovered = ImGui::IsItemHovered();
    ImGuiIO& io = ImGui::GetIO();
    // Match white ESP preview: drag left → look left (model/orbit yaw inverted vs raw mouse x).
    if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        ApplyInput(-io.MouseDelta.x * 0.007f, io.MouseDelta.y * 0.007f, 0.f, -1, false);
    if (hovered && std::fabs(io.MouseWheel) > 0.f)
        ApplyInput(0.f, 0.f, -io.MouseWheel * 0.12f, -1, false);
    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Right))
        ApplyInput(0.f, 0.f, 0.f, -1, true);

    ID3D11ShaderResourceView* srv = GetSrv();
    if (srv) {
        // No navy plate — only the model, clipped to rounded corners.
        // Optional Spotify wash stays under the model when a menu theme is active.
        dl->AddImageRounded((ImTextureID)srv, img_min, img_max,
            ImVec2(0.f, 0.f), ImVec2(1.f, 1.f), IM_COL32_WHITE, kPreviewRound);

        // ImGui ESP overlays — driven by Globals via SyncVisualSettingsFromChronic.
        float u0, v0, u1, v1;
        if (g_preview.GetEspBoxUV(u0, v0, u1, v1)) {
            const float img_w = img_max.x - img_min.x;
            const float img_h = img_max.y - img_min.y;
            auto UV = [&](float u, float v) {
                return ImVec2(img_min.x + u * img_w, img_min.y + v * img_h);
            };
            const ImVec2 box_min = UV(u0, v0);
            const ImVec2 box_max = UV(u1, v1);
            float bx1 = box_min.x, by1 = box_min.y, bx2 = box_max.x, by2 = box_max.y;
            // Keep ESP chrome inside the card (name/bars/distance).
            const float pad_x = 18.f, pad_y = 22.f;
            if (bx1 < img_min.x + pad_x) bx1 = img_min.x + pad_x;
            if (by1 < img_min.y + pad_y) by1 = img_min.y + pad_y;
            if (bx2 > img_max.x - pad_x) bx2 = img_max.x - pad_x;
            if (by2 > img_max.y - pad_y) by2 = img_max.y - pad_y;

            auto& esp = Cheat::g_Settings.esp;
            auto col4 = [](const float c[4]) -> ImU32 {
                auto ch = [](float v) -> int {
                    if (v < 0.f) v = 0.f;
                    if (v > 1.f) v = 1.f;
                    return (int)(v * 255.f + 0.5f);
                };
                return IM_COL32(ch(c[0]), ch(c[1]), ch(c[2]), ch(c[3] > 0.01f ? c[3] : 1.f));
            };

            // Chams: filled / outlined body-part AABBs (shader uses animated fill).
            if (esp.chams) {
                const auto& parts_uv = g_preview.GetEspPartUV();
                std::vector<std::array<ImVec2, 8>> parts;
                parts.reserve(parts_uv.size());
                for (const auto& box : parts_uv) {
                    std::array<ImVec2, 8> pc{};
                    for (int i = 0; i < 8; ++i)
                        pc[static_cast<std::size_t>(i)] = UV(box[static_cast<std::size_t>(i)].first,
                            box[static_cast<std::size_t>(i)].second);
                    parts.push_back(pc);
                }
                if (!parts.empty()) {
                    int mode = esp.chams_mode;
                    if (mode == 4 || mode <= 0)
                        mode = 1;
                    ImU32 outline_col = col4(esp.chams_outline_color);
                    ImU32 fill_col = col4(esp.chams_fill_color);
                    if ((fill_col >> 24) < 8)
                        fill_col = (fill_col & 0x00FFFFFFu) | (90u << 24);

                    static const int k_edges[12][2] = {
                        {0,1},{1,3},{3,2},{2,0},{4,5},{5,7},{7,6},{6,4},{0,4},{1,5},{2,6},{3,7}
                    };
                    if (mode == 3) {
                        std::vector<std::vector<ImVec2>> pieces;
                        for (const auto& pc : parts) {
                            float mn_x = 1e9f, mn_y = 1e9f, mx_x = -1e9f, mx_y = -1e9f;
                            for (const auto& p : pc) {
                                mn_x = (std::min)(mn_x, p.x); mn_y = (std::min)(mn_y, p.y);
                                mx_x = (std::max)(mx_x, p.x); mx_y = (std::max)(mx_y, p.y);
                            }
                            pieces.push_back({
                                ImVec2(mn_x, mn_y), ImVec2(mx_x, mn_y),
                                ImVec2(mx_x, mx_y), ImVec2(mn_x, mx_y)
                            });
                        }
                        Cheat::Visuals::ShaderChams::DrawFill(dl, pieces, (float)ImGui::GetTime(),
                            esp.chams_shader, false, false);
                        outline_col = Cheat::Visuals::ShaderChams::OutlineColor(esp.chams_shader, false);
                    } else {
                        for (const auto& pc : parts) {
                            float mn_x = 1e9f, mn_y = 1e9f, mx_x = -1e9f, mx_y = -1e9f;
                            for (const auto& p : pc) {
                                mn_x = (std::min)(mn_x, p.x); mn_y = (std::min)(mn_y, p.y);
                                mx_x = (std::max)(mx_x, p.x); mx_y = (std::max)(mx_y, p.y);
                            }
                            if (mode != 0)
                                dl->AddRectFilled(ImVec2(mn_x, mn_y), ImVec2(mx_x, mx_y), fill_col);
                        }
                    }
                    // Always draw wireframe AABB edges so preview matches wire+fill chams look.
                    if ((outline_col >> 24) < 40)
                        outline_col = (outline_col & 0x00FFFFFFu) | (220u << 24);
                    for (const auto& pc : parts)
                        for (const auto& e : k_edges)
                            dl->AddLine(pc[e[0]], pc[e[1]], outline_col, 1.35f);
                }
            }

            if (esp.skeleton) {
                const int skel_type = esp.skeleton_type;
                if (skel_type >= 1 && skel_type <= 3) {
                    int img = Cheat::Visuals::BoxFill::SK;
                    if (skel_type == 2) img = Cheat::Visuals::BoxFill::US;
                    else if (skel_type == 3) img = Cheat::Visuals::BoxFill::SE;
                    Cheat::Visuals::BoxFill::Draw(dl, img, ImVec2(bx1, by1), ImVec2(bx2, by2),
                        esp.skeleton_color[3], true);
                } else {
                    const auto& segs = g_preview.GetEspSkeletonUV();
                    const ImU32 bone = col4(esp.skeleton_color);
                    const float thick = esp.skeleton_thickness > 0.5f ? esp.skeleton_thickness : 1.5f;
                    for (size_t i = 0; i + 3 < segs.size(); i += 4) {
                        const ImVec2 a = UV(segs[i], segs[i + 1]);
                        const ImVec2 b = UV(segs[i + 2], segs[i + 3]);
                        dl->AddLine(a, b, IM_COL32(0, 0, 0, 180), thick + 1.5f);
                        dl->AddLine(a, b, bone, thick);
                    }
                }
            }

            if (esp.box_fill && esp.box) {
                if (esp.box_fill_mode == 1) {
                    int img = esp.box_fill_image;
                    if (img < 0) img = 0;
                    if (img >= Cheat::Visuals::BoxFill::k_fill_image_count)
                        img = Cheat::Visuals::BoxFill::k_fill_image_count - 1;
                    Cheat::Visuals::BoxFill::Draw(dl, img, ImVec2(bx1, by1), ImVec2(bx2, by2),
                        esp.box_fill_image_alpha, false);
                } else {
                    float fa = 1.f - Globals::Visuals::Box_Fill_Transparency;
                    if (fa < 0.05f) fa = 0.05f;
                    if (fa > 1.f) fa = 1.f;
                    if (Globals::Visuals::Box_Fill_Gradient) {
                        auto ctop = col4(Globals::Visuals::Colors::BoxFill_Top);
                        auto cbot = col4(Globals::Visuals::Colors::BoxFill_Bottom);
                        auto with_a = [](ImU32 c, float a) -> ImU32 {
                            return (c & 0x00FFFFFFu) | ((ImU32)(a * 255.f + 0.5f) << 24);
                        };
                        dl->AddRectFilledMultiColor(ImVec2(bx1, by1), ImVec2(bx2, by2),
                            with_a(ctop, fa), with_a(ctop, fa), with_a(cbot, fa), with_a(cbot, fa));
                    } else {
                        ImU32 fc = col4(esp.box_fill_color);
                        fc = (fc & 0x00FFFFFFu) | ((ImU32)(fa * 255.f + 0.5f) << 24);
                        dl->AddRectFilled(ImVec2(bx1, by1), ImVec2(bx2, by2), fc);
                    }
                }
            }

            if (esp.box) {
                const float t = esp.box_thickness > 0.5f ? esp.box_thickness : 1.5f;
                const ImU32 bc = col4(esp.box_color);
                if (esp.box_mode == 1) {
                    const float len = (std::min)((bx2 - bx1), (by2 - by1)) * 0.25f;
                    auto corner = [&](float x, float y, float dx, float dy) {
                        dl->AddLine(ImVec2(x, y), ImVec2(x + dx, y), IM_COL32(0, 0, 0, 200), t + 1.5f);
                        dl->AddLine(ImVec2(x, y), ImVec2(x, y + dy), IM_COL32(0, 0, 0, 200), t + 1.5f);
                        dl->AddLine(ImVec2(x, y), ImVec2(x + dx, y), bc, t);
                        dl->AddLine(ImVec2(x, y), ImVec2(x, y + dy), bc, t);
                    };
                    corner(bx1, by1, len, len);
                    corner(bx2, by1, -len, len);
                    corner(bx1, by2, len, -len);
                    corner(bx2, by2, -len, -len);
                } else {
                    dl->AddRect(ImVec2(bx1, by1), ImVec2(bx2, by2), IM_COL32(0, 0, 0, 200), 0.f, 0, t + 1.5f);
                    dl->AddRect(ImVec2(bx1, by1), ImVec2(bx2, by2), bc, 0.f, 0, t);
                }
            }

            if (esp.circle_esp) {
                const float cx = (bx1 + bx2) * 0.5f;
                const float cy = (by1 + by2) * 0.5f;
                const float r = (std::min)(bx2 - bx1, by2 - by1) * 0.46f;
                if (r > 6.f)
                    dl->AddCircle(ImVec2(cx, cy), r, col4(esp.circle_color), 64, 1.5f);
            }

            if (esp.tracer) {
                ImVec2 from = ImVec2((img_min.x + img_max.x) * 0.5f, img_max.y);
                if (esp.tracer_origin == 1)
                    from = ImVec2((img_min.x + img_max.x) * 0.5f, (img_min.y + img_max.y) * 0.5f);
                else if (esp.tracer_origin == 2)
                    from = io.MousePos;
                else if (esp.tracer_origin == 3)
                    from = ImVec2((img_min.x + img_max.x) * 0.5f, img_min.y);
                const ImVec2 to((bx1 + bx2) * 0.5f, by2);
                if (esp.tracer_curvy) {
                    const ImVec2 mid((from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f - 28.f);
                    dl->AddBezierQuadratic(from, mid, to, col4(esp.tracer_color), 1.5f, 16);
                } else {
                    dl->AddLine(from, to, col4(esp.tracer_color), 1.5f);
                }
            }

            const float gap = 3.f;
            const float bar_w = esp.box_thickness > 0.5f ? esp.box_thickness + 1.f : 3.f;
            const float hp_frac = 0.72f;
            if (esp.healthbar) {
                const float hx = bx1 - gap - bar_w;
                dl->AddRectFilled(ImVec2(hx - 1.f, by1 - 1.f), ImVec2(hx + bar_w + 1.f, by2 + 1.f), IM_COL32(0, 0, 0, 200));
                dl->AddRectFilled(ImVec2(hx, by1), ImVec2(hx + bar_w, by2), IM_COL32(40, 40, 40, 180));
                const float fill_h = (by2 - by1) * hp_frac;
                const ImU32 hp_col = IM_COL32((int)(255 * (1.f - hp_frac)), (int)(255 * hp_frac), 0, 255);
                dl->AddRectFilled(ImVec2(hx, by2 - fill_h), ImVec2(hx + bar_w, by2), hp_col);
            }

            ImFont* font = ImGui::GetFont();
            const float fs = font ? font->FontSize : 13.f;
            float below = by2 + 3.f;
            if (esp.name) {
                std::string name = Globals::LocalPlayer.Display_Name;
                if (name.empty()) name = Globals::LocalPlayer.Name;
                if (name.empty()) name = "Player";
                if (esp.name_mode == 0 && !Globals::LocalPlayer.Name.empty())
                    name = Globals::LocalPlayer.Name;
                else if (esp.name_mode == 2 && !Globals::LocalPlayer.Name.empty()
                    && !Globals::LocalPlayer.Display_Name.empty()
                    && Globals::LocalPlayer.Name != Globals::LocalPlayer.Display_Name)
                    name = Globals::LocalPlayer.Display_Name + " (" + Globals::LocalPlayer.Name + ")";
                const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.f, name.c_str());
                const ImVec2 np((bx1 + bx2) * 0.5f - ts.x * 0.5f, by1 - ts.y - 2.f);
                dl->AddText(font, fs, ImVec2(np.x + 1.f, np.y + 1.f), IM_COL32(0, 0, 0, 200), name.c_str());
                dl->AddText(font, fs, np, col4(esp.name_color), name.c_str());
            }
            if (esp.distance) {
                const char* d = esp.distance_unit == 1 ? "26m" : "26 studs";
                const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.f, d);
                dl->AddText(font, fs, ImVec2((bx1 + bx2) * 0.5f - ts.x * 0.5f + 1.f, below + 1.f),
                    IM_COL32(0, 0, 0, 200), d);
                dl->AddText(font, fs, ImVec2((bx1 + bx2) * 0.5f - ts.x * 0.5f, below),
                    col4(esp.distance_color), d);
                below += ts.y + 1.f;
            }
            if (esp.tool) {
                const char* t = "ClassicSword";
                const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.f, t);
                dl->AddText(font, fs, ImVec2((bx1 + bx2) * 0.5f - ts.x * 0.5f, below),
                    col4(esp.tool_color), t);
                below += ts.y + 1.f;
            }
            if (esp.rig_type) {
                const char* rig = "R6";
                const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.f, rig);
                dl->AddText(font, fs, ImVec2((bx1 + bx2) * 0.5f - ts.x * 0.5f, below),
                    col4(esp.rig_type_color), rig);
            }
            if (esp.health_text) {
                const char* hp = esp.healthbar ? "72" : "72 hp";
                const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.f, hp);
                float ax = bx1 - gap - ts.x - 2.f;
                if (esp.healthbar)
                    ax -= bar_w + gap;
                dl->AddText(font, fs, ImVec2(ax, by1), IM_COL32(255, 255, 255, 255), hp);
            }
            if (esp.flags) {
                const char* flag = "Enemy";
                const ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.f, flag);
                dl->AddText(font, fs, ImVec2(bx2 + gap + 2.f, by1), col4(esp.name_color), flag);
                (void)ts;
            }

            // Mini radar mock (matches white preview corner card).
            if (Globals::Visuals::Radar) {
                constexpr float kSize = 72.f;
                const float margin = 8.f;
                const ImVec2 rmax(img_max.x - margin, img_min.y + margin + kSize);
                const ImVec2 rmin(rmax.x - kSize, img_min.y + margin);
                if (rmin.x > img_min.x + 4.f) {
                    const ImVec2 center((rmin.x + rmax.x) * 0.5f, (rmin.y + rmax.y) * 0.5f);
                    dl->AddRectFilled(rmin, rmax, IM_COL32(12, 13, 16, 230), 4.f);
                    dl->AddRect(rmin, rmax, IM_COL32(255, 255, 255, 40), 4.f, 0, 1.f);
                    const float radius = kSize * 0.5f - 8.f;
                    dl->AddCircle(center, radius * (1.f / 3.f), IM_COL32(255, 255, 255, 28), 32, 1.f);
                    dl->AddCircle(center, radius * (2.f / 3.f), IM_COL32(255, 255, 255, 28), 32, 1.f);
                    dl->AddCircle(center, radius, IM_COL32(255, 255, 255, 40), 32, 1.f);
                    dl->AddCircleFilled(center, 2.5f, IM_COL32(120, 200, 255, 255));
                    dl->AddCircleFilled(ImVec2(center.x + 14.f, center.y - 10.f), 2.f, IM_COL32(255, 80, 80, 230));
                }
            }
        }
    } else {
        const char* hint = "loading arsenal preview...";
        const ImVec2 ts = ImGui::CalcTextSize(hint);
        dl->AddText(
            ImVec2(origin.x + (avail.x - ts.x) * 0.5f, origin.y + avail.y * 0.45f),
            ImGui::GetColorU32(ImGuiCol_TextDisabled), hint);
    }
}

} // namespace ArsenalEspPreview
