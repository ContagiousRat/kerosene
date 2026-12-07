#define NOMINMAX
#include "MapReflection.h"

#include "Globals.hxx"
#include "Driver/Driver.h"

#include <Windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>

#pragma comment(lib, "d3dcompiler.lib")

namespace map_reflection
{
namespace
{

static const char k_map_reflection_hlsl[] =
R"HLSL(
#ifndef CHAM_CB
#define CHAM_CB b0
#endif
cbuffer Constants : register(CHAM_CB)
{
    row_major float4x4 view;
    row_major float4x4 world;
    float3 camera;
    float  time;
    float4 base_color;
    float4 fresnel_color;
    float4 visible_color;
    float4 occluded_color;
    float4 occluded_fresnel;
    int    mode;
    float  fresnel_power;
    int    occlusion_enabled;
    int    occluded_mode;
    float4 outline_color;
    float  outline_fade;
    int    outline_style;
    int    outline_enabled;
    float  glow_strength;
    float  cape_wind;
    float3 cape_pad;
    float4 cape_tint;
    float  glow_size;
    float  shine;
    int    glow_enabled;
    float  native_alpha;
    float4 glow_color;
};

#ifdef CHAM_REFL
cbuffer ReflFrame : register(b12)
{
    row_major float4x4 refl_vp;
    float4 refl_view;
    float4 refl_pad;
};
#ifdef CHAM_REFL_MS
Texture2DMS<float4> refl_color : register(t26);
Texture2DMS<float>  refl_depth : register(t27);
float3 refl_c(int2 p) { return refl_color.Load(p, 0).rgb; }
float  refl_d(int2 p) { return refl_depth.Load(p, 0); }
#else
Texture2D<float4> refl_color : register(t26);
Texture2D<float>  refl_depth : register(t27);
float3 refl_c(int2 p) { return refl_color.Load(int3(p, 0)).rgb; }
float  refl_d(int2 p) { return refl_depth.Load(int3(p, 0)); }
#endif

bool refl_probe(float3 X, out float behind, out int2 px)
{
    behind = -1.0;
    px = int2(0, 0);
    float4 c = mul(refl_vp, float4(X, 1.0));
    if (c.w <= 0.05) return false;
    float3 n = c.xyz / c.w;
    if (abs(n.x) >= 1.0 || abs(n.y) >= 1.0) return false;
    px = int2((n.x * 0.5 + 0.5) * refl_view.x, (0.5 - 0.5 * n.y) * refl_view.y);
    float zs = refl_d(px);
    if (refl_view.z > 0.5)
    {
        if (zs <= 1e-7) return true;
        behind = c.w - c.w * n.z / zs;
    }
    else
    {
        if (zs >= 0.999999) return true;
        behind = (n.z - zs) * c.w * 50.0;
    }
    return true;
}
bool refl_probe_ndc(float3 n, float w, out float behind, out int2 px)
{
    behind = -1.0;
    px = int2(0, 0);
    if (w <= 0.05) return false;
    if (abs(n.x) >= 1.0 || abs(n.y) >= 1.0) return false;
    px = int2((n.x * 0.5 + 0.5) * refl_view.x, (0.5 - 0.5 * n.y) * refl_view.y);
    float zs = refl_d(px);
    if (refl_view.z > 0.5)
    {
        if (zs <= 1e-7) return true;
        behind = w - w * n.z / zs;
    }
    else
    {
        if (zs >= 0.999999) return true;
        behind = (n.z - zs) * w * 50.0;
    }
    return true;
}
float refl_noise(float2 p) { return frac(52.9829189 * frac(dot(p, float2(0.06711056, 0.00583715)))); }
float3 refl_c5(int2 p)
{
    int2 hi = int2(refl_view.xy) - 1;
    int r = (int)(1.0 + (1.0 - saturate(cape_pad.x)) * 3.0 + 0.5);
    float3 centre = refl_c(p);
    float3 a = refl_c(clamp(p + int2(r, 0), 0, hi));
    float3 b = refl_c(clamp(p - int2(r, 0), 0, hi));
    float3 c = refl_c(clamp(p + int2(0, r), 0, hi));
    float3 d = refl_c(clamp(p - int2(0, r), 0, hi));
    float edge = 8.0 * saturate(cape_pad.x);
    float4 weight = rcp(1.0 + edge * float4(dot(a-centre,a-centre),dot(b-centre,b-centre),
                                          dot(c-centre,c-centre),dot(d-centre,d-centre)));
    return max((2.0*centre+a*weight.x+b*weight.y+c*weight.z+d*weight.w) /
               (2.0+dot(weight,float4(1.0,1.0,1.0,1.0))),0.0);
}
float4 refl_scene(float3 P, float3 N, float3 R, float2 spx,out float scene_t)
{
    scene_t=160.0;
    if (refl_view.x < 1.0) return float4(0.0, 0.0, 0.0, 0.0);
    float away = dot(refl_vp[3].xyz, R) / max(length(refl_vp[3].xyz), 1e-6);
    float trust = saturate((away - 0.05) * 5.0);
    if (trust <= 0.0) return float4(0.0, 0.0, 0.0, 0.0);
    const float maxd = 160.0;
    float3 S = P + N * 0.05;
    float3 E = S + R * maxd;
    float4 H0 = mul(refl_vp, float4(S, 1.0));
    float4 H1 = mul(refl_vp, float4(E, 1.0));
    if (H0.w <= 0.05 || H1.w <= 0.05) return float4(0.0, 0.0, 0.0, 0.0);
    float k0 = 1.0 / H0.w, k1 = 1.0 / H1.w;
    float2 s0 = H0.xy * k0, s1 = H1.xy * k1;
    float2 d = s1 - s0;
    float tmax = 1.0;
    if (d.x > 1e-6)  tmax = min(tmax, (1.0 - s0.x) / d.x);
    if (d.x < -1e-6) tmax = min(tmax, (-1.0 - s0.x) / d.x);
    if (d.y > 1e-6)  tmax = min(tmax, (1.0 - s0.y) / d.y);
    if (d.y < -1e-6) tmax = min(tmax, (-1.0 - s0.y) / d.y);
    tmax = saturate(tmax);
    float pixels = length(d * tmax * 0.5 * refl_view.xy);
    int n = (int)clamp(pixels / 3.0, 8.0, 120.0);
    float jit = refl_noise(spx);
    float3 Q0 = S * k0, Q1 = E * k1;
    float last_t = 0.0;
    float3 ndc0 = H0.xyz * k0, ndc1 = H1.xyz * k1;
    float lastw = H0.w;
    [loop] for (int i = 1; i <= n; ++i)
    {
        float t = tmax * ((float)i - jit) / (float)n;
        float k = lerp(k0, k1, t);
        float w = 1.0 / k;
        float behind;
        int2 px;
        if (!refl_probe_ndc(lerp(ndc0, ndc1, t), w, behind, px)) break;
        float thick = abs(w - lastw) * 1.5 + 0.25;
        if (behind > 0.0 && behind < thick)
        {
)HLSL"
R"HLSL(
            float3 a = lerp(Q0, Q1, last_t) / lerp(k0, k1, last_t);
            float3 b = lerp(Q0, Q1, t) / k;
            behind = -1.0;
            [unroll] for (int r = 0; r < 8; ++r)
            {
                float3 m = (a + b) * 0.5;
                float bm; int2 pm;
                refl_probe(m, bm, pm);
                if (bm > 0.0) { b = m; behind = bm; px = pm; } else a = m;
            }
            if (behind <= 0.0) refl_probe(b, behind, px);
            float conf = saturate(1.0 - behind / 0.6);
            float2 e = min(float2(px), refl_view.xy - float2(px)) / (0.08 * refl_view.xy);
            float travel = length(b - S);
            scene_t=travel;
            float fade = saturate(min(e.x, e.y)) * saturate(1.25 - travel / maxd) * trust * conf;
            return float4(refl_c5(px), saturate(fade));
        }
        last_t = t;
        lastw = w;
    }
    return float4(0.0, 0.0, 0.0, 0.0);
}

float4 refl_march(float3 P,float3 N,float3 R,float2 spx)
{
    float scene_t;float4 scene=refl_scene(P,N,R,spx,scene_t);
    return scene;
}
#endif

float4 ps_reflect(float4 pos : SV_POSITION) : SV_TARGET
{
    float2 ndc = float2(pos.x / world[0].x * 2.0 - 1.0, 1.0 - pos.y / world[0].y * 2.0);
    float3 current_eye = camera;
    float3 wpos = mul(view, float4(ndc * pos.w, pos.w, 1.0)).xyz;
    float3 rn = normalize(cross(ddy(wpos), ddx(wpos)));
    float3 V = normalize(current_eye - wpos);
    if (dot(rn, V) < 0.0) rn = -rn;
    float3 R = reflect(-V, rn);
    float fg = saturate(cape_pad.y);
    float fres = pow(saturate(1.0 - dot(rn, V)), lerp(1.6, 5.0, fg));
    float base = lerp(0.30, 0.03, fg);
    float refl = base + (1.0 - base) * fres;
    float strength = cape_tint.x;
    float4 hit = refl_march(wpos, rn, R, pos.xy);
    float a_obj = saturate(strength * cape_tint.z * (0.25 + 0.70 * refl) * hit.a);
    if (a_obj < 0.004) discard;
    return float4(hit.rgb, a_obj);
}
)HLSL";

constexpr std::uintptr_t kUniformScratchOff = 0x280;

std::mutex g_code_mtx;
std::vector<std::uint8_t> g_code_plain;
std::vector<std::uint8_t> g_code_msaa;
std::string g_compile_err;
std::atomic<int> g_compile_state{ 0 }; // 0 idle, 1 running, 2 ok, 3 fail

std::mutex g_status_mtx;
const char* g_status = "off";

float clamp01(float v)
{
	if (!std::isfinite(v) || v < 0.f)
		return 0.f;
	if (v > 1.f)
		return 1.f;
	return v;
}

void ensure_compile_started()
{
	std::lock_guard<std::mutex> lk(g_code_mtx);
	if (g_compile_state.load() != 0)
		return;
	g_compile_state.store(1);
	std::thread([]
	{
		std::vector<std::uint8_t> plain;
		std::vector<std::uint8_t> msaa;
		std::string err;
		const bool ok_plain = CompilePixelShader(false, plain, &err);
		const bool ok_msaa = ok_plain && CompilePixelShader(true, msaa, &err);
		std::lock_guard<std::mutex> lk2(g_code_mtx);
		if (ok_plain && ok_msaa)
		{
			g_code_plain = std::move(plain);
			g_code_msaa = std::move(msaa);
			g_compile_state.store(2);
		}
		else
		{
			g_compile_err = std::move(err);
			g_compile_state.store(3);
		}
	}).detach();
}

void set_status(const char* s)
{
	std::lock_guard<std::mutex> lk(g_status_mtx);
	g_status = s ? s : "?";
}

} // namespace

bool CompilePixelShader(bool multisample, std::vector<std::uint8_t>& bytecode, std::string* error)
{
	D3D_SHADER_MACRO macros[6] = {
		{ "CHAM_CB", "b13" },
		{ "CHAM_NATIVE", "1" },
		{ "CHAM_REFL", "1" },
		{ "CHAM_REFL_ONLY", "1" },
		{ multisample ? "CHAM_REFL_MS" : nullptr, multisample ? "1" : nullptr },
		{ nullptr, nullptr },
	};
	ID3DBlob* code = nullptr;
	ID3DBlob* errors = nullptr;
	const HRESULT hr = D3DCompile(
		k_map_reflection_hlsl, sizeof(k_map_reflection_hlsl) - 1, "map_reflection", macros, nullptr,
		"ps_reflect", multisample ? "ps_4_1" : "ps_4_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
	if (errors)
	{
		if (error)
			error->assign((const char*)errors->GetBufferPointer(), errors->GetBufferSize());
		errors->Release();
	}
	if (FAILED(hr) || !code)
		return false;
	bytecode.assign((const std::uint8_t*)code->GetBufferPointer(),
		(const std::uint8_t*)code->GetBufferPointer() + code->GetBufferSize());
	code->Release();
	return true;
}

void FillUniformsFromGlobals(ReflectionUniforms& out)
{
	const float reflect = clamp01(Globals::Visuals::Map_Reflection_Strength);
	const float color_str = clamp01(Globals::Visuals::Map_Chams_Color_Strength);
	out.cape_tint[0] = reflect;
	out.cape_tint[1] = Globals::Visuals::Map_Reflect_Sky ? 1.f : 0.f;
	out.cape_tint[2] = (Globals::Visuals::Map_Reflect_Objects && Want()) ? 1.f : 0.f;
	out.cape_tint[3] = color_str;
	out.cape_pad[0] = clamp01(Globals::Visuals::Map_RTX_Sharpness);
	float fresnel = Globals::Visuals::Map_RTX_Fresnel;
	if (!std::isfinite(fresnel))
		fresnel = 1.2f;
	out.cape_pad[1] = clamp01(fresnel / 4.f);
	out.cape_pad[2] = 0.f;
	out.cape_pad[3] = 0.f;
}

bool ColorCopyDesc(const D3D11_TEXTURE2D_DESC& src, D3D11_TEXTURE2D_DESC& tex,
	D3D11_SHADER_RESOURCE_VIEW_DESC& sv, bool& ms)
{
	DXGI_FORMAT sf = DXGI_FORMAT_UNKNOWN;
	switch (src.Format)
	{
	case DXGI_FORMAT_R16G16B16A16_TYPELESS:
	case DXGI_FORMAT_R16G16B16A16_FLOAT:
		sf = DXGI_FORMAT_R16G16B16A16_FLOAT;
		break;
	case DXGI_FORMAT_R32G32B32A32_TYPELESS:
	case DXGI_FORMAT_R32G32B32A32_FLOAT:
		sf = DXGI_FORMAT_R32G32B32A32_FLOAT;
		break;
	case DXGI_FORMAT_R11G11B10_FLOAT:
		sf = DXGI_FORMAT_R11G11B10_FLOAT;
		break;
	case DXGI_FORMAT_R10G10B10A2_TYPELESS:
	case DXGI_FORMAT_R10G10B10A2_UNORM:
		sf = DXGI_FORMAT_R10G10B10A2_UNORM;
		break;
	case DXGI_FORMAT_R8G8B8A8_TYPELESS:
	case DXGI_FORMAT_R8G8B8A8_UNORM:
		sf = DXGI_FORMAT_R8G8B8A8_UNORM;
		break;
	case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
		sf = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		break;
	case DXGI_FORMAT_B8G8R8A8_TYPELESS:
	case DXGI_FORMAT_B8G8R8A8_UNORM:
		sf = DXGI_FORMAT_B8G8R8A8_UNORM;
		break;
	case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
		sf = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
		break;
	default:
		return false;
	}
	if (!src.Width || !src.Height || src.Width > 16384 || src.Height > 16384)
		return false;
	if (src.ArraySize != 1 || src.MipLevels != 1 || !src.SampleDesc.Count || src.SampleDesc.Count > 32)
		return false;
	ms = src.SampleDesc.Count > 1;
	tex = {};
	tex.Width = src.Width;
	tex.Height = src.Height;
	tex.MipLevels = 1;
	tex.ArraySize = 1;
	tex.Format = src.Format;
	tex.SampleDesc = src.SampleDesc;
	tex.Usage = D3D11_USAGE_DEFAULT;
	tex.BindFlags = D3D11_BIND_SHADER_RESOURCE | (ms ? D3D11_BIND_RENDER_TARGET : 0u);
	sv = {};
	sv.Format = sf;
	sv.ViewDimension = ms ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
	if (!ms)
		sv.Texture2D.MipLevels = 1;
	return true;
}

bool DepthCopyDesc(const D3D11_TEXTURE2D_DESC& src, D3D11_TEXTURE2D_DESC& tex,
	D3D11_SHADER_RESOURCE_VIEW_DESC& srv, bool& ms)
{
	DXGI_FORMAT tf = DXGI_FORMAT_UNKNOWN;
	DXGI_FORMAT sf = DXGI_FORMAT_UNKNOWN;
	switch (src.Format)
	{
	case DXGI_FORMAT_R32_TYPELESS:
	case DXGI_FORMAT_D32_FLOAT:
	case DXGI_FORMAT_R32_FLOAT:
		tf = DXGI_FORMAT_R32_TYPELESS;
		sf = DXGI_FORMAT_R32_FLOAT;
		break;
	case DXGI_FORMAT_R24G8_TYPELESS:
	case DXGI_FORMAT_D24_UNORM_S8_UINT:
	case DXGI_FORMAT_R24_UNORM_X8_TYPELESS:
		tf = DXGI_FORMAT_R24G8_TYPELESS;
		sf = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
		break;
	case DXGI_FORMAT_R32G8X24_TYPELESS:
	case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
	case DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS:
		tf = DXGI_FORMAT_R32G8X24_TYPELESS;
		sf = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
		break;
	case DXGI_FORMAT_R16_TYPELESS:
	case DXGI_FORMAT_D16_UNORM:
	case DXGI_FORMAT_R16_UNORM:
		tf = DXGI_FORMAT_R16_TYPELESS;
		sf = DXGI_FORMAT_R16_UNORM;
		break;
	default:
		return false;
	}
	if (!src.Width || !src.Height || src.Width > 16384 || src.Height > 16384)
		return false;
	if (src.ArraySize != 1 || src.MipLevels != 1)
		return false;
	if (!src.SampleDesc.Count || src.SampleDesc.Count > 32)
		return false;
	ms = src.SampleDesc.Count > 1;
	tex = {};
	tex.Width = src.Width;
	tex.Height = src.Height;
	tex.MipLevels = 1;
	tex.ArraySize = 1;
	tex.Format = tf;
	tex.SampleDesc = src.SampleDesc;
	tex.Usage = D3D11_USAGE_DEFAULT;
	tex.BindFlags = D3D11_BIND_SHADER_RESOURCE | (ms ? D3D11_BIND_DEPTH_STENCIL : 0u);
	srv = {};
	srv.Format = sf;
	srv.ViewDimension = ms ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
	if (!ms)
		srv.Texture2D.MipLevels = 1;
	return true;
}

bool Want()
{
	if (!Driver || !Driver->Get_Handle())
		return false;
	if (Globals::Datamodel.Address == 0)
		return false;
	if (!Globals::Visuals::Map_Chams)
		return false;
	return Globals::Visuals::Map_Reflect_Objects
		|| Globals::Visuals::Map_Reflect_Sky
		|| Globals::Visuals::Map_Reflection_Strength > 0.02f;
}

const char* Status()
{
	std::lock_guard<std::mutex> lk(g_status_mtx);
	return g_status;
}

const std::vector<std::uint8_t>& PlainBytecode()
{
	std::lock_guard<std::mutex> lk(g_code_mtx);
	return g_code_plain;
}

void Tick(const TickContext& ctx)
{
	if (!Want())
	{
		if (ctx.state && ctx.write_u32)
			ctx.write_u32(ctx.state + kRemoteReflOffset + offsetof(RemoteRefl, on), 0);
		set_status("off");
		return;
	}

	ensure_compile_started();
	{
		std::lock_guard<std::mutex> lk(g_code_mtx);
		const int cs = g_compile_state.load();
		if (cs == 1)
			set_status("compiling ps_reflect");
		else if (cs == 3)
			set_status("shader compile failed");
	}

	ReflectionUniforms uniforms{};
	FillUniformsFromGlobals(uniforms);
	if (ctx.state && ctx.write_raw)
		ctx.write_raw(ctx.state + kUniformScratchOff, &uniforms, sizeof(uniforms));

	if (!ctx.hooked || !ctx.state)
	{
		set_status("waiting for native hook");
		return;
	}

	if (g_compile_state.load() != 2)
		return;

	const std::uintptr_t ra = ctx.state + kRemoteReflOffset;
	if (ctx.view_matrix_src && ctx.write_u64)
		ctx.write_u64(ra + offsetof(RemoteRefl, vp_src), ctx.view_matrix_src);
	if (ctx.write_f32)
		ctx.write_f32(ra + offsetof(RemoteRefl, block) + 18u * sizeof(float),
			ctx.depth_reverse ? 1.f : 0.f);

	const bool capture = Globals::Visuals::Map_Reflect_Objects && uniforms.cape_tint[2] > 0.5f;
	if (ctx.write_u32)
		ctx.write_u32(ra + offsetof(RemoteRefl, on), capture ? 1u : 0u);

	if (!capture)
	{
		set_status("sky only (objects off)");
		return;
	}
	if (ctx.write_u64)
	{
		ctx.write_u64(ra + offsetof(RemoteRefl, fn_bind), 0);
		ctx.write_u64(ra + offsetof(RemoteRefl, fn_restore), 0);
	}
	set_status("armed (draw thunk hooks pending)");
}

} // namespace map_reflection
