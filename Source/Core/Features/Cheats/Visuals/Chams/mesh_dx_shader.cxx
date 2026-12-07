#include "mesh_dx_shader.h"
#include "mesh_chams.h"
#include "mesh_cache.h"
#include "Core/WebAuth/skStr.h"

#include "compat/offsets.h"
#include "compat/overlay.h"
#include "compat/memory.h"
#include "compat/sdk/c_instance.h"

#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

#pragma comment(lib, "d3dcompiler.lib")

namespace cheat {
namespace mesh_dx_shader {
namespace {

const char k_hlsl[] = 
    R"HLSL(
float hash12(float2 p) { return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453); }
float hash13(float3 p) { return frac(sin(dot(p, float3(12.9898, 78.233, 45.543))) * 43758.5453); }

// Smooth trilinear value noise - interpolates hash13 across a 3D cell.
// This is what makes nebula clouds look organic instead of banded.
float vnoise3(float3 p)
{
	float3 i = floor(p);
	float3 f = frac(p);
	f = f * f * (3.0 - 2.0 * f);
	float n000 = hash13(i + float3(0, 0, 0));
	float n100 = hash13(i + float3(1, 0, 0));
	float n010 = hash13(i + float3(0, 1, 0));
	float n110 = hash13(i + float3(1, 1, 0));
	float n001 = hash13(i + float3(0, 0, 1));
	float n101 = hash13(i + float3(1, 0, 1));
	float n011 = hash13(i + float3(0, 1, 1));
	float n111 = hash13(i + float3(1, 1, 1));
	float nx00 = lerp(n000, n100, f.x);
	float nx10 = lerp(n010, n110, f.x);
	float nx01 = lerp(n001, n101, f.x);
	float nx11 = lerp(n011, n111, f.x);
	float nxy0 = lerp(nx00, nx10, f.y);
	float nxy1 = lerp(nx01, nx11, f.y);
	return lerp(nxy0, nxy1, f.z);
}

// 5-octave fractal brownian motion - the volumetric cloud structure.
float fbm3(float3 p)
{
	float v = 0.0;
	float a = 0.5;
	[unroll] for (int i = 0; i < 5; i++) {
		v += a * vnoise3(p);
		p = p * 2.02 + float3(1.7, 9.2, 3.3);
		a *= 0.5;
	}
	return v;
}

float fbm_sum(float3 p) {
	float v = 0.0;
	float a = 0.5;
	float3 tp = p;
	[unroll] for (int i = 0; i < 4; i++) {
		float n = sin(tp.x * 2.0 + tp.y * 1.3 + tp.z * 1.7) * cos(tp.z * 2.1 + tp.x * 1.1 + tp.y * 1.9);
		v += a * (n * 0.5 + 0.5);
		tp = tp * 2.1 + float3(1.7, 2.3, 0.9);
		a *= 0.45;
	}
	return saturate(v);
}

cbuffer Constants : register(b0)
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
};

Texture2D<float> world_depth : register(t0);
Texture2D<float> cham_depth  : register(t1);

struct VSIn
{
    float3 pos    : POSITION;
    float3 normal : NORMAL;
    float2 uv     : TEXCOORD0;
};

struct PSIn
{
    float4 pos    : SV_POSITION;
    float3 wpos   : TEXCOORD0;
    float3 normal : NORMAL;
    float2 uv     : TEXCOORD1;
};

PSIn vs_main(VSIn i)
{
    PSIn o;
    float4 wp = mul(world, float4(i.pos, 1.0));
    o.pos     = mul(view, wp);

    float dist = length(wp.xyz - camera);
    o.pos.z   = saturate(dist / 5000.0) * o.pos.w;

    o.wpos = wp.xyz;
    o.normal = mul((float3x3)world, i.normal);
    o.uv = i.uv;
    return o;
}

float4 ps_depth(PSIn i) : SV_TARGET
{
    return float4(0, 0, 0, 0);
}

float4 ps_main(PSIn i) : SV_TARGET
{
    float3 V = normalize(camera - i.wpos);
    float3 dn = cross(ddy(i.wpos), ddx(i.wpos));
    float3 face_n = normalize(dn);
    if (dot(face_n, V) < 0.0)
        face_n = -face_n;
    float facing = saturate(dot(face_n, V));

    float3 N    = face_n;
    float  ndv  = facing;
    float  fres = pow(saturate(1.0 - ndv), max(0.1, fresnel_power));
    float3 L    = normalize(float3(0.45, 0.85, 0.30));
    float  ndl  = saturate(dot(N, L));
    float  lambert = ndl * 0.65 + 0.35;
    float3 H    = normalize(L + V);
    float  ndh  = saturate(dot(N, H));
    float3 env  = pow(saturate(N * 0.5 + 0.5), 1.4);

    float4 bc = base_color;
    float4 fc = fresnel_color;
    int    m  = mode;

    if (occlusion_enabled != 0)
    {
        float cham_d  = i.pos.z;
        int2  sp      = int2(i.pos.xy);
        float w0 = world_depth.Load(int3(sp, 0));
        float w1 = world_depth.Load(int3(sp + int2(1, 0), 0));
        float w2 = world_depth.Load(int3(sp + int2(-1, 0), 0));
        float w3 = world_depth.Load(int3(sp + int2(0, 1), 0));
        float w4 = world_depth.Load(int3(sp + int2(0, -1), 0));
        float world_d = max(w0, max(w1, max(w2, max(w3, w4))));
        if (cham_d > world_d + 0.0006)
        {
            bc = occluded_color;
            fc = occluded_fresnel;
            m  = occluded_mode;
        }
        else
        {
            bc = visible_color;
            fc = fresnel_color;
            m  = mode;
        }
    }

    float4 result = bc;

    if (m == 0)
    {
        result.rgb = bc.rgb;
        result.a   = 1.0;
    }
    else if (m == 1)
    {
        float  spec   = pow(ndv, 14.0);
        result.rgb    = env * bc.rgb + spec.xxx * 0.6 + fc.rgb * fres;
        result.a      = 1.0;
    }
    else if (m == 2)
    {
        float3 rainbow = 0.5 + 0.5 * cos(time * 2.0 + i.wpos * 0.35 + float3(0.0, 2.0, 4.0));
        result.rgb     = rainbow * lambert;
        result.a       = 1.0;
    }
    else if (m == 3)
    {
        float3 iri = 0.5 + 0.5 * cos(ndv * 6.2831 + float3(0.0, 2.1, 4.2));
        float spec = pow(ndh, 48.0) * 0.7;
        result.rgb = bc.rgb * lambert + iri * fres * 0.85 + fc.rgb * fres * 0.35 + spec.xxx;
        result.a   = 1.0;
    }
    else if (m == 4)
    {
        float wrap = saturate(ndl * 0.55 + 0.45);
        float spec = pow(ndh, 128.0) * 1.1;
        float rim  = pow(saturate(1.0 - ndv), 2.5) * 0.4;
        result.rgb = bc.rgb * wrap + spec.xxx + fc.rgb * rim + env * fc.rgb * 0.12;
        result.a   = 1.0;
    }
    else if (m == 5)
    {
        float3 holo = 0.5 + 0.5 * cos(time * 3.0 + i.wpos.y * 2.0 + ndv * 8.0 + float3(0.0, 2.0, 4.0));
        float spec = pow(ndh, 80.0) * 0.9;
        result.rgb = bc.rgb * lambert * 0.55 + holo * (fres * 0.9 + 0.15) + fc.rgb * fres * 0.25 + spec.xxx;
        result.a   = 1.0;
    }
    else if (m == 6)
    {
        float t = time * 0.45;
        float3 p = i.wpos * 0.07;
        float n1 = sin(p.x * 1.3 + p.y * 0.9 + t);
        float n2 = sin(p.y * 1.1 - p.z * 1.0 + t * 0.85 + 2.1);
        float n3 = sin(p.z * 1.2 + p.x * 0.8 - t * 0.7 + 4.2);
        float w = sin(n1 * 1.4 + n2) * 0.55;
        float u = saturate(0.5 + 0.5 * (n1 + w));
        float v = saturate(0.5 + 0.5 * (n2 - w * 0.6));
        float s = saturate(0.5 + 0.5 * (n3 + n1 * 0.35));

        float3 cA = float3(0.95, 0.35, 0.70);
        float3 cB = float3(0.45, 0.55, 1.00);
        float3 cC = float3(0.40, 0.95, 0.85);
        float3 cD = float3(1.00, 0.70, 0.35);
        float3 cE = float3(0.70, 0.40, 0.95);

        float3 col = lerp(cA, cB, u);
        col = lerp(col, cC, v * 0.85);
        col = lerp(col, cD, s * 0.70);
        col = lerp(col, cE, (1.0 - u) * v * 0.55);
        col += fres * 0.08;

        result.rgb = saturate(col);
        result.a   = 1.0;
    }
    else if (m == 7)
    {
        result.rgb = bc.rgb;
        result.a   = 1.0;
    }
    else if (m == 8)
    {
        float f = saturate(fres * 1.45 + 0.08);
        float3 tint = lerp(bc.rgb * 0.42, float3(0.85, 0.92, 1.0), 0.35);
        result.rgb = lerp(tint, saturate(bc.rgb + 0.35), f) + pow(ndh, 72.0) * 0.45;
        result.a   = saturate(0.22 + f * 0.62) * max(bc.a, 0.35);
    }
    else if (m == 9)
    {
        float2 wp = float2(i.wpos.x + i.wpos.y, i.wpos.y + i.wpos.z) * 2.8
                  + float2(time * 1.35, time * 0.95);
        wp += i.uv * 6.0;
        float2 r = float2(wp.x + wp.y, wp.x - wp.y) * 0.7071;
        float2 cell = abs(frac(r) - 0.5);
        float d = min(cell.x, cell.y);
        float rope_w = 1.0 - smoothstep(0.0, 0.07, d);
        float core = 1.0 - smoothstep(0.0, 0.028, d);
        float3 copper = float3(1.00, 0.42, 0.10);
        float3 hi     = float3(1.00, 0.92, 0.55);
        float3 dark   = float3(0.06, 0.03, 0.02);
        float3 rope = lerp(copper, hi, core);
        result.rgb = lerp(dark, rope, rope_w) * (0.85 + fres * 0.35);
        result.a   = saturate(0.25 + rope_w * 0.85);
    }
	else if (m == 10)
	{
		float3 p = i.wpos * 0.9;
		float t = time;
		float wA = sin(p.x * 3.4 + p.y * 2.1 - t * 2.4);
		float wB = cos(p.y * 3.8 + p.z * 2.6 + t * 1.9);
		float wC = sin(dot(p, float3(2.2, 1.6, 2.8)) + t * 2.8);
		float flow = wA + wB * 0.85 + wC * 0.55;
		float ripple = 0.5 + 0.5 * sin(flow * 3.0 + ndv * 8.0 + t * 1.5);
		float streak = pow(saturate(0.5 + 0.5 * sin(p.y * 14.0 - t * 6.0 + flow * 2.0)), 6.0);

		float3 dark = float3(0.16, 0.18, 0.20);
		float3 mid  = float3(0.48, 0.50, 0.53);
		float3 hi   = float3(0.92, 0.94, 0.97);
		float3 iri  = 0.5 + 0.5 * cos(flow * 2.4 + t * 1.2 + ndv * 10.0 + float3(0.0, 2.1, 4.2));

		float3 metal = lerp(dark, mid, saturate(0.45 + lambert * 0.4 + flow * 0.08));
		metal = lerp(metal, hi, pow(ndh, 36.0) * 0.95 + pow(saturate(ndv), 8.0) * 0.4);
		metal += streak * hi * 0.55;
		metal += iri * fres * (0.18 + ripple * 0.28);
		float3 envW = pow(saturate(N * 0.5 + 0.5 + float3(flow, -flow, ripple) * 0.08), 1.2);
		metal += envW * 0.22 * (0.5 + ripple * 0.5);
		result.rgb = saturate(metal);
		result.a   = 1.0;
	}
	else if (m == 11)
	{
		float pulse = 0.5 + 0.5 * sin(time * 1.8);
		float edge = fres;
		float gaussian = exp(-edge * edge * 3.0);
		float rim = exp(-pow(1.0 - ndv, 2.0) * 10.0);
		float glow = gaussian * 0.6 + rim * 0.4;
		float neon = glow * (0.7 + 0.3 * pulse);
		float spec = pow(ndv, 32.0) * 0.4 * (0.5 + 0.5 * sin(time * 4.2));
		float3 col = bc.rgb * (0.12 + neon * 1.5 + spec);
		col += fc.rgb * edge * 0.9 * (0.5 + 0.5 * pulse);
		col *= 1.0 + glow * 0.3;
		result.rgb = saturate(col);
		result.a = saturate(0.12 + neon * 0.6 + edge * 0.2);
	}
	else if (m == 12)
	{
		float3 p = i.wpos * 1.5;
		float t = time * 0.25;
		float n1 = sin(p.x * 2.3 + p.y * 1.9 + p.z * 1.1 + t);
		float n2 = sin(p.x * 1.2 + p.y * 2.7 - p.z * 1.8 + t * 0.9 + 1.3);
		float n3 = sin(dot(p, float3(1.7, 2.1, 1.3)) + t * 1.1);
		float frost = saturate(n1 * n2 * 0.6 + n3 * 0.4 + 0.5);
		float3 disp = float3(n1, n2, n3) * 0.08;
		float3 refr = normalize(refract(-V, N + disp, 0.85));
		float3 h = normalize(L + V + disp);
		float spec = pow(saturate(dot(N, h)), 96.0) * 1.2;
		float spark = pow(saturate(dot(N + disp * 2.0, h)), 160.0) * 2.0;
		float3 prizm = float3(
			0.5 + 0.5 * sin(refr.x * 20.0),
			0.5 + 0.5 * sin(refr.y * 20.0 + 2.0),
			0.5 + 0.5 * sin(refr.z * 20.0 + 4.0));
		float3 ice = lerp(bc.rgb * 0.2, float3(0.65, 0.80, 0.95), frost * 0.7);
		ice += prizm * 0.12 + spec.xxx * 0.8 + spark.xxx * 1.2;
		ice += fc.rgb * fres * 0.4;
		ice *= 0.7 + 0.3 * (1.0 - frost);
		result.rgb = saturate(ice);
		result.a = saturate(0.25 + frost * 0.35 + fres * 0.25 + spark * 0.15);
	}
	else if (m == 13)
	{
		float3 p = i.wpos * 0.2;
		float t = time * 0.6;
		float f1 = sin(p.x * 1.8 + p.y * 2.2 + p.z * 1.4 + t * 1.3);
		float f2 = sin(p.x * 2.5 - p.y * 1.3 + p.z * 2.0 + t * 1.8 + 2.1);
		float f3 = sin(p.x * 1.0 + p.y * 2.8 - p.z * 1.5 + t * 0.9 + 1.2);
		float f4 = sin(dot(p, float3(2.0, 1.5, 2.5)) + t * 1.5);
		float field = f1 * f2 * 0.5 + f3 * f4 * 0.5 + f1 * f4 * 0.3;
		float core = saturate(0.7 - abs(field) * 0.5);
		float filament = pow(1.0 - abs(field), 4.0) * 0.6;
		float temp = field * 0.5 + 0.5;
		float3 cold = float3(0.2, 0.0, 0.8);
		float3 hot = float3(1.0, 0.2, 0.6);
		float3 core_c = float3(1.0, 0.8, 1.0);
		float3 col = lerp(cold, hot, temp);
		col = lerp(col, core_c, core * 0.5);
		col += filament * float3(0.6, 0.1, 0.9);
		float g = exp(-pow(temp - 0.5, 2.0) * 8.0);
		col += g * float3(0.3, 0.0, 0.5) * 0.3;
		col *= 0.7 + 0.5 * fres;
		col += pow(ndv, 16.0) * 0.2;
		result.rgb = saturate(col);
		result.a = 1.0;
	}
	else if (m == 14)
	{
		float3 p = i.wpos;
		float t = time;
		float2 uv = i.wpos.xy * 0.5 + i.wpos.z * 0.3;
		float seed = dot(p, float3(12.9898, 78.233, 45.543)) + t * 20.0;
		float rnd = frac(sin(seed) * 43758.5453);
		float tear = step(0.994, sin(uv.y * 35.0 + t * 4.0 + floor(uv.x * 20.0 + t * 3.0) * 7.0));
		float ty = floor(uv.y * 35.0 + t * 4.0) / 35.0;
		float t_seed = dot(float2(ty * 100.0, 0), float2(12.9898, 78.233)) + t;
		float t_shift = frac(sin(t_seed) * 43758.5453) * 0.15;
		float2 r_uv = uv + float2(t_shift + 0.02, 0);
		float2 b_uv = uv - float2(t_shift + 0.02, 0);
		float r = sin(r_uv.x * 30.0 + r_uv.y * 25.0 + t * 3.0) * 0.5 + 0.5;
		float g = sin(uv.x * 30.0 + uv.y * 25.0 + t * 3.0 + 1.5) * 0.5 + 0.5;
		float b = sin(b_uv.x * 30.0 + b_uv.y * 25.0 + t * 3.0 + 3.0) * 0.5 + 0.5;
		float3 col = float3(r, g, b) * bc.rgb;
		float bar = step(0.97, sin(uv.y * 25.0 + t * 5.0 + floor(uv.x * 15.0 + t * 2.0) * 6.0));
		float3 bar_c = float3(
			sin(floor(uv.x * 15.0) * 0.5 + t) * 0.5 + 0.5,
			sin(floor(uv.x * 15.0) * 0.7 + t + 1.0) * 0.5 + 0.5,
			sin(floor(uv.x * 15.0) * 0.9 + t + 2.0) * 0.5 + 0.5);
		col = lerp(col, bar_c, bar * 0.5);
		float scan = step(0.55, sin(uv.y * 180.0 + t * 10.0 + rnd * 6.283));
		col *= 0.55 + 0.45 * scan;
		float burst = step(0.998, rnd);
		col += burst * float3(0.8, 0.8, 0.8) * rnd;
		col += tear * float3(0.0, 0.3, 0.5) * 0.3;
		col += fc.rgb * fres * 0.15;
		col *= 0.7 + 0.3 * (1.0 - tear * 0.5);
		result.rgb = saturate(col);
		result.a = saturate(0.65 + fres * 0.25 + burst * 0.2);
	}
)HLSL"
    R"HLSL(	else if (m == 15)
	{
		float3 p = i.wpos * 0.4;
		float t = time * 0.7;
		float n1 = sin(p.x * 3.0 - t * 2.5) + sin(p.y * 2.0 - t * 1.8) + sin(p.z * 2.5 - t * 2.2);
		float n2 = sin(p.x * 2.0 + p.y * 3.5 - t * 1.5 + 2.0) * sin(p.z * 1.8 - p.x * 2.0 + t);
		float n3 = sin(dot(p, float3(2.2, 1.8, 2.0)) - t * 1.2 + 1.5);
		float n4 = sin(p.x * 4.0 + p.z * 3.0 - t * 3.0) * sin(p.y * 3.0 - p.x * 2.0 + t * 2.0);
		float fire = n1 * 0.3 + n2 * 0.25 + n3 * 0.25 + n4 * 0.2;
		fire = fire * 0.5 + 0.5;
		float t2 = fire;
		float3 c;
		if (t2 < 0.33)
			c = lerp(float3(0.1, 0.0, 0.0), float3(0.6, 0.02, 0.0), t2 * 3.0);
		else if (t2 < 0.66)
			c = lerp(float3(0.6, 0.02, 0.0), float3(1.0, 0.4, 0.0), (t2 - 0.33) * 3.0);
		else
			c = lerp(float3(1.0, 0.4, 0.0), float3(1.0, 0.95, 0.6), (t2 - 0.66) * 3.0);
		float embers = pow(saturate(n4 * 0.5 + 0.5), 8.0) * 0.4;
		c += embers * float3(1.0, 0.8, 0.3);
		c *= 0.6 + 0.6 * fres;
		c += pow(ndv, 8.0) * 0.15;
		result.rgb = saturate(c);
		result.a = 1.0;
	}
	else if (m == 16)
	{
		float2 uv = i.wpos.xz * 7.0;
		float2x2 rot = float2x2(0.7071, 0.7071, -0.7071, 0.7071);
		float2 ruv = mul(uv, rot);
		float2 f = abs(frac(ruv) - 0.5);
		float2 cell = floor(ruv);
		float twill = frac(cell.x * 0.5 + cell.y * 0.5 + 0.25);
		float over = step(0.5, twill);
		float bx = 1.0 - f.x * 2.0;
		float by = 1.0 - f.y * 2.0;
		float weave = saturate(lerp(by, bx, over) * 0.5 + 0.5);
		float3 aniso_n = normalize(float3(-N.z * 1.5, N.y * 0.3, N.x * 1.5));
		float aniso = pow(saturate(dot(normalize(V + L * 0.5), aniso_n)), 48.0);
		float3 dark = float3(0.030, 0.030, 0.035);
		float3 light = float3(0.090, 0.090, 0.100);
		float3 col = lerp(dark, light, weave);
		col += float3(0.15, 0.15, 0.18) * aniso * 0.6;
		col += fc.rgb * fres * 0.08;
		result.rgb = saturate(col);
		result.a = 1.0;
	}
	else if (m == 17)
	{
		float3 p = i.wpos * 0.8;
		float t = time;
		float2 uv = i.wpos.xy * 0.5 + i.wpos.z * 0.3;
		float scanline = 0.5 + 0.5 * sin(uv.y * 90.0 + t * 10.0);
		float scan2 = 0.5 + 0.5 * sin(uv.x * 70.0 - t * 7.0);
		float moire = 0.5 + 0.5 * sin(uv.x * 40.0 + uv.y * 30.0 + t * 5.0);
		float3 chroma = float3(
			0.5 + 0.5 * sin(uv.y * 100.0 + t * 8.0),
			0.5 + 0.5 * sin(uv.y * 100.0 + t * 8.0 + 2.5),
			0.5 + 0.5 * sin(uv.y * 100.0 + t * 8.0 + 5.0));
		float flicker = 0.85 + 0.15 * sin(t * 15.0 + dot(p, float3(2.0, 3.0, 1.0)));
		float glitch = step(0.98, sin(uv.x * 25.0 + uv.y * 20.0 + t * 30.0));
		float3 hc = bc.rgb * 0.5 + float3(0.0, 0.6, 1.0) * 0.3 + float3(0.8, 0.2, 1.0) * 0.2;
		hc += chroma * 0.06;
		hc *= 0.7 + 0.3 * moire;
		hc += float3(0.3, 0.0, 0.4) * glitch * 0.5;
		float ca = 0.5 + 0.5 * sin(uv.y * 120.0 + t * 12.0);
		hc += float3(ca, 1.0 - ca, 0.5) * 0.04 * scanline;
		float alpha = 0.5 + scanline * 0.2 + scan2 * 0.1 + fres * 0.15;
		alpha *= flicker * (1.0 - glitch * 0.5);
		result.rgb = hc;
		result.a = saturate(alpha);
	}
	else if (m == 18)
	{
		float3 p = i.wpos * 0.5;
		float t = time * 0.3;
		float n1 = sin(p.x * 2.8 + p.z * 1.5 + t * 1.2) * sin(p.y * 1.5 + p.z * 2.0 - t * 0.8);
		float n2 = sin(p.x * 1.5 - p.z * 2.8 + t * 0.9 + 1.5) * sin(p.y * 2.5 + p.x * 1.0 - t * 1.1);
		float n3 = sin(dot(p, float3(2.0, 1.5, 2.5)) + t * 0.6 + 3.0);
		float flow = n1 * 0.4 + n2 * 0.35 + n3 * 0.25;
		flow = flow * 0.5 + 0.5;
		float crack = pow(1.0 - abs(flow * 2.0 - 1.0), 0.5);
		float is_crack = smoothstep(0.45, 0.55, crack);
		float heat_bleed = exp(-abs(crack - 0.5) * 20.0) * 0.5;
		float cooling = saturate(flow * 1.5 - 0.8);
		float3 rock = float3(0.06, 0.04, 0.03);
		float3 warm = float3(0.12, 0.06, 0.04);
		float3 lava = float3(1.0, 0.5, 0.05);
		float3 hot = float3(1.0, 0.85, 0.4);
		float3 col = lerp(rock, warm, cooling);
		col = lerp(col, lava, is_crack * 0.9);
		col += heat_bleed * lava * 0.5;
		col += is_crack * pow(ndv, 8.0) * 0.3;
		col = lerp(col, hot, is_crack * saturate(crack - 0.7) * 4.0);
		col *= 0.6 + 0.6 * fres;
		result.rgb = saturate(col);
		result.a = 1.0;
	}
	else if (m == 19)
	{
		float3 p = i.wpos * 0.55;
		float t = time * 0.10;

		// Domain warping: warp the sample coords by their own noise field,
		// producing the swirly, stretched nebula filaments seen in real nebulae.
		float3 q = float3(fbm3(p + float3(0.0, 0.0, t)),
		                  fbm3(p + float3(5.2, 1.3, -t)),
		                  fbm3(p + float3(2.7, 8.4, t * 0.7)));
		float3 r = float3(fbm3(p + 4.0 * q + float3(1.7, 9.2, t * 1.3)),
		                  fbm3(p + 4.0 * q + float3(8.3, 2.8, -t)),
		                  fbm3(p + 4.0 * q + float3(3.1, 5.6, t * 0.5)));
		float neb = fbm3(p + 4.0 * r);
		neb = pow(saturate(neb), 1.6); // tighten contrast so clouds have bright cores

		// Deep-space base: near-black indigo, never pure 0 so silhouettes read.
		float3 col = float3(0.012, 0.014, 0.030);

		// Nebula color ramp: deep indigo -> magenta -> teal -> bright cyan-white core.
		float3 cIndigo = float3(0.08, 0.03, 0.22);
		float3 cMagent = float3(0.55, 0.10, 0.60);
		float3 cTeal   = float3(0.10, 0.65, 0.80);
		float3 cCore   = float3(0.70, 0.92, 0.98);
		float3 nebula = cIndigo;
		nebula = lerp(nebula, cMagent, smoothstep(0.20, 0.55, neb));
		nebula = lerp(nebula, cTeal,   smoothstep(0.45, 0.80, neb));
		nebula = lerp(nebula, cCore,   smoothstep(0.75, 1.00, neb));
		col += nebula * pow(neb, 1.3) * 1.6;

		// Three-layer twinkling star field over world position.
		[unroll] for (int s = 0; s < 3; s++) {
			float scale = 6.0 + float(s) * 5.5;
			float3 sp = p * scale + float3(t * (1.0 + float(s)), t * float(s) * 0.5, float(s) * 11.0);
			float3 cell = floor(sp);
			float3 f = frac(sp);
			float3 rnd = float3(hash13(cell + float(s) * 19.0),
			                    hash13(cell + float(s) * 19.0 + 7.3),
			                    hash13(cell + float(s) * 19.0 + 13.1));
			float3 starPos = f - (rnd - 0.5) * 0.6;
			float d = dot(starPos, starPos);
			float bright = rnd.z;
			// Small stars are common; only rnd above threshold light up.
			if (bright > 0.62) {
				float twinkle = 0.55 + 0.45 * sin(t * (4.0 + rnd.x * 6.0) + rnd.y * 12.0);
				float star = exp(-d * 90.0) * (bright - 0.62) * 3.2 * twinkle;
				// Mostly white-blue, a few warm.
				float3 starCol = lerp(float3(0.85, 0.92, 1.0), float3(1.0, 0.85, 0.6), step(0.92, rnd.y));
				col += starCol * star;
			}
		}

		// Faint fresnel rim - cosmic edge glow tinted toward the nebula's teal.
		col += cTeal * fres * 0.35;

		result.rgb = saturate(col);
		result.a = 1.0;
	}

	return result;
}

struct FSIn
{
    float4 pos : SV_POSITION;
};

FSIn vs_fs(uint id : SV_VertexID)
{
    FSIn o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}

bool OutlineSolid(int2 sp, uint tw, uint th)
{
    if (sp.x < 0 || sp.y < 0 || sp.x >= (int)tw || sp.y >= (int)th)
        return false;
    return cham_depth.Load(int3(sp, 0)) <= 0.9995;
}

float4 ps_outline(FSIn i) : SV_TARGET
{
    if (outline_enabled == 0)
        return float4(0, 0, 0, 0);

    uint tw, th;
    cham_depth.GetDimensions(tw, th);

    int2 sp = int2(i.pos.xy);
    if (OutlineSolid(sp, tw, th))
        return float4(0, 0, 0, 0);

    // Softness from fade; keep the search radius tiny — host scissor does the rest.
    int radius = (int)(3.0 + saturate(outline_fade / 3.0) * 7.0);
    if (radius < 3) radius = 3;
    if (radius > 10) radius = 10;

    // Sparse grid reject so empty pixels bail before the ray march.
    bool near_mask = false;
    int step = max(1, radius / 3);
    [loop] for (int y = -radius; y <= radius && !near_mask; y += step)
    {
        [loop] for (int x = -radius; x <= radius; x += step)
        {
            if (x * x + y * y > radius * radius)
                continue;
            if (OutlineSolid(sp + int2(x, y), tw, th))
            {
                near_mask = true;
                break;
            }
        }
    }
    if (!near_mask)
        return float4(0, 0, 0, 0);

    float nearest = 1e5;
    [unroll] for (int k = 0; k < 8; ++k)
    {
        float ang = (float)k * 0.78539816;
        float2 dir = float2(cos(ang), sin(ang));
        [loop] for (int r = 1; r <= radius; ++r)
        {
            int2 np = sp + int2(round(dir.x * (float)r), round(dir.y * (float)r));
            if (!OutlineSolid(np, tw, th))
                continue;
            float dist = length(float2(np - sp));
            if (dist < nearest)
                nearest = dist;
            break;
        }
    }

    if (nearest > (float)radius + 0.5)
        return float4(0, 0, 0, 0);

    float t = saturate(nearest / (float)radius);
    float core = exp(-nearest * nearest * 0.22);
    float mid  = exp(-t * t * 1.85);
    float tail = pow(saturate(1.0 - t), 3.8);
    float fall = core * 0.50 + mid * 0.42 + tail * 0.48;

    float3 rgb = outline_color.rgb;
    float a = outline_color.a * fall * 0.88;
    float anim = 1.0;

    if (outline_style == 0)
    {
        float breath = 0.80 + 0.20 * sin(time * 1.55);
        float shimmer = 0.93 + 0.07 * sin(time * 6.2 + nearest * 0.4);
        anim = breath * shimmer;
        rgb *= 0.90 + 0.18 * core;
    }
    else if (outline_style == 1)
    {
        float wave = 0.5 + 0.5 * sin(nearest * 0.48 - time * 4.0);
        float pulse = 0.50 + 0.50 * (0.5 + 0.5 * sin(time * 2.6));
        anim = lerp(0.50, 1.20, wave) * pulse;
        fall = core * 0.45 + mid * (0.35 + 0.35 * wave) + tail * 0.55;
        a = outline_color.a * fall * 0.92;
        rgb *= 0.82 + 0.40 * wave;
    }
    else if (outline_style == 2)
    {
        float2 c = float2(sp) + 0.5;
        float band = sin(c.x * 0.065 + c.y * 0.048 - time * 3.2);
        float band2 = sin(c.x * 0.028 - c.y * 0.075 + time * 1.9);
        float flow = 0.50 + 0.50 * (0.5 + 0.5 * band);
        flow *= 0.78 + 0.22 * (0.5 + 0.5 * band2);
        anim = flow;
        rgb = lerp(rgb, saturate(rgb * 1.4 + 0.12), saturate(band * 0.45 + 0.30));
        a = outline_color.a * fall * (0.50 + 0.60 * flow);
    }
    else
    {
        float ang = atan2((float)sp.y, (float)sp.x);
        float swirl = 0.5 + 0.5 * sin(ang * 3.0 + time * 2.5 + nearest * 0.22);
        float rim = exp(-nearest * nearest * 0.10);
        anim = 0.55 + 0.45 * swirl;
        fall = rim * 0.70 + mid * 0.40 + tail * 0.55;
        a = outline_color.a * fall * (0.60 + 0.50 * swirl);
        rgb = lerp(rgb, saturate(rgb + float3(0.22, 0.32, 0.55) * swirl), 0.40);
        rgb *= 0.88 + 0.50 * rim;
    }

    a *= anim;
    a *= saturate(1.15 - t * 0.85);
    if (a < 0.005)
        return float4(0, 0, 0, 0);
    return float4(rgb, saturate(a));
}
)HLSL";

struct cb_data {
	float view[16];
	float world[16];
	float camera[3];
	float time;
	float base_color[4];
	float fresnel_color[4];
	float visible_color[4];
	float occluded_color[4];
	float occluded_fresnel[4];
	int   mode;
	float fresnel_power;
	int   occlusion_enabled;
	int   occluded_mode;
	float outline_color[4];
	float outline_fade;
	int   outline_style;
	int   outline_enabled;
	float glow_strength;
};

struct gpu_mesh {
	ID3D11Buffer* vb = nullptr;
	ID3D11Buffer* ib = nullptr;
	UINT          index_count = 0;
};

struct draw_item {
	const gpu_mesh* mesh = nullptr;
	math::matrix4x4 world{};
};

ID3D11Device*            g_device = nullptr;
ID3D11DeviceContext*     g_context = nullptr;
ID3D11VertexShader*      g_vs = nullptr;
ID3D11VertexShader*      g_vs_fs = nullptr;
ID3D11PixelShader*       g_ps = nullptr;
ID3D11PixelShader*       g_ps_depth = nullptr;
ID3D11PixelShader*       g_ps_outline = nullptr;
ID3D11InputLayout*       g_layout = nullptr;
ID3D11Buffer*            g_cb = nullptr;
ID3D11BlendState*        g_blend = nullptr;
ID3D11BlendState*        g_blend_no_color = nullptr;
ID3D11DepthStencilState* g_ds = nullptr;
ID3D11DepthStencilState* g_ds_off = nullptr;
ID3D11RasterizerState*   g_raster = nullptr;
ID3D11RasterizerState*   g_raster_wire = nullptr;
ID3D11RasterizerState*   g_raster_scissor = nullptr;
ID3D11Texture2D*         g_depth_tex = nullptr;
ID3D11DepthStencilView*  g_dsv = nullptr;
ID3D11ShaderResourceView* g_cham_srv = nullptr;
ID3D11Texture2D*         g_world_depth_tex = nullptr;
ID3D11DepthStencilView*  g_world_dsv = nullptr;
ID3D11ShaderResourceView* g_world_srv = nullptr;

gpu_mesh g_unit_cube{};
// Heap-stable entries — rehash must not invalidate pointers stored in g_queue.
std::unordered_map<std::string, std::unique_ptr<gpu_mesh>> g_uploaded;
std::vector<draw_item> g_queue;
std::vector<math::matrix4x4> g_world_boxes;

cb_data  g_cbdata{};
unsigned g_width = 0;
unsigned g_height = 0;
bool     g_frame_valid = false;
math::vector3 g_camera{};
// Roblox client rect on the fullscreen overlay (matches Visuals ESP).
float g_vp_x = 0.f;
float g_vp_y = 0.f;
float g_vp_w = 0.f;
float g_vp_h = 0.f;

static std::string k_mode_names_s[] = {
	XS("Flat"), XS("Chrome"), XS("Rainbow"), XS("Pearl"), XS("Glossy"), XS("Holographic"),
	XS("Fade"), XS("Wireframe"), XS("Glass"), XS("Ropes"), XS("Liquid Metal"),
	XS("Neon Pulse"), XS("Crystal"), XS("Plasma"), XS("Glitch"), XS("Inferno"),
	XS("Carbon Fiber"), XS("Holo"), XS("Magma"), XS("Galaxy")
};
const char* k_mode_names[] = {
	k_mode_names_s[0].c_str(), k_mode_names_s[1].c_str(), k_mode_names_s[2].c_str(), k_mode_names_s[3].c_str(),
	k_mode_names_s[4].c_str(), k_mode_names_s[5].c_str(), k_mode_names_s[6].c_str(), k_mode_names_s[7].c_str(),
	k_mode_names_s[8].c_str(), k_mode_names_s[9].c_str(), k_mode_names_s[10].c_str(), k_mode_names_s[11].c_str(),
	k_mode_names_s[12].c_str(), k_mode_names_s[13].c_str(), k_mode_names_s[14].c_str(), k_mode_names_s[15].c_str(),
	k_mode_names_s[16].c_str(), k_mode_names_s[17].c_str(), k_mode_names_s[18].c_str(), k_mode_names_s[19].c_str()
};

bool mode_uses_fill_color(int m) {
	return m == 0 || m == 7 || m == 8;
}

void release_mesh(gpu_mesh& mesh) {
	if (mesh.vb) { mesh.vb->Release(); mesh.vb = nullptr; }
	if (mesh.ib) { mesh.ib->Release(); mesh.ib = nullptr; }
	mesh.index_count = 0;
}

gpu_mesh upload(const mesh_vertex* verts, std::size_t vcount,
                const std::uint32_t* indices, std::size_t icount) {
	gpu_mesh out{};
	if (!g_device || !verts || !indices || vcount == 0 || icount == 0)
		return out;

	D3D11_BUFFER_DESC vbd{};
	vbd.Usage = D3D11_USAGE_IMMUTABLE;
	vbd.ByteWidth = static_cast<UINT>(vcount * sizeof(mesh_vertex));
	vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	D3D11_SUBRESOURCE_DATA vinit{ verts, 0, 0 };
	if (FAILED(g_device->CreateBuffer(&vbd, &vinit, &out.vb)))
		return out;

	D3D11_BUFFER_DESC ibd{};
	ibd.Usage = D3D11_USAGE_IMMUTABLE;
	ibd.ByteWidth = static_cast<UINT>(icount * sizeof(std::uint32_t));
	ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
	D3D11_SUBRESOURCE_DATA iinit{ indices, 0, 0 };
	if (FAILED(g_device->CreateBuffer(&ibd, &iinit, &out.ib))) {
		out.vb->Release();
		out.vb = nullptr;
		return out;
	}
	out.index_count = static_cast<UINT>(icount);
	return out;
}

bool create_depth(unsigned w, unsigned h) {
	if (g_world_srv) { g_world_srv->Release(); g_world_srv = nullptr; }
	if (g_world_dsv) { g_world_dsv->Release(); g_world_dsv = nullptr; }
	if (g_world_depth_tex) { g_world_depth_tex->Release(); g_world_depth_tex = nullptr; }
	if (g_cham_srv) { g_cham_srv->Release(); g_cham_srv = nullptr; }
	if (g_dsv) { g_dsv->Release(); g_dsv = nullptr; }
	if (g_depth_tex) { g_depth_tex->Release(); g_depth_tex = nullptr; }

	auto make_depth_srv = [&](ID3D11Texture2D** tex, ID3D11DepthStencilView** dsv,
	                          ID3D11ShaderResourceView** srv) -> bool {
		D3D11_TEXTURE2D_DESC td{};
		td.Width = w;
		td.Height = h;
		td.MipLevels = 1;
		td.ArraySize = 1;
		td.Format = DXGI_FORMAT_R32_TYPELESS;
		td.SampleDesc.Count = 1;
		td.Usage = D3D11_USAGE_DEFAULT;
		td.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
		if (FAILED(g_device->CreateTexture2D(&td, nullptr, tex)))
			return false;

		D3D11_DEPTH_STENCIL_VIEW_DESC dsvd{};
		dsvd.Format = DXGI_FORMAT_D32_FLOAT;
		dsvd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
		if (FAILED(g_device->CreateDepthStencilView(*tex, &dsvd, dsv)))
			return false;

		D3D11_SHADER_RESOURCE_VIEW_DESC srvd{};
		srvd.Format = DXGI_FORMAT_R32_FLOAT;
		srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
		srvd.Texture2D.MipLevels = 1;
		if (FAILED(g_device->CreateShaderResourceView(*tex, &srvd, srv)))
			return false;
		return true;
	};

	if (!make_depth_srv(&g_depth_tex, &g_dsv, &g_cham_srv))
		return false;
	if (!make_depth_srv(&g_world_depth_tex, &g_world_dsv, &g_world_srv))
		return false;

	g_width = w;
	g_height = h;
	return true;
}

math::matrix4x4 make_box_world(const math::vector3& pos, const math::matrix4x4& rot, const math::vector3& sz) {
	math::matrix4x4 w{};
	w.m[0] = rot.m[0] * sz.x;
	w.m[1] = rot.m[1] * sz.y;
	w.m[2] = rot.m[2] * sz.z;
	w.m[3] = pos.x;
	w.m[4] = rot.m[4] * sz.x;
	w.m[5] = rot.m[5] * sz.y;
	w.m[6] = rot.m[6] * sz.z;
	w.m[7] = pos.y;
	w.m[8] = rot.m[8] * sz.x;
	w.m[9] = rot.m[9] * sz.y;
	w.m[10] = rot.m[10] * sz.z;
	w.m[11] = pos.z;
	w.m[12] = 0.f;
	w.m[13] = 0.f;
	w.m[14] = 0.f;
	w.m[15] = 1.f;
	return w;
}

void ensure_depth_from_rtv(ID3D11RenderTargetView* rtv) {
	if (g_dsv && g_world_dsv)
		return;
	unsigned w = g_width, h = g_height;
	if ((!w || !h) && rtv) {
		ID3D11Resource* res = nullptr;
		rtv->GetResource(&res);
		if (res) {
			ID3D11Texture2D* tex = nullptr;
			if (SUCCEEDED(res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex)) && tex) {
				D3D11_TEXTURE2D_DESC td{};
				tex->GetDesc(&td);
				w = td.Width;
				h = td.Height;
				tex->Release();
			}
			res->Release();
		}
	}
	if (w && h)
		create_depth(w, h);
}

bool create_unit_cube() {
	const mesh_vertex verts[24] = {
		{ { 0.5f, -0.5f, -0.5f }, { 1, 0, 0 }, { 0, 0 }, 0, 0 },
		{ { 0.5f,  0.5f, -0.5f }, { 1, 0, 0 }, { 0, 0 }, 0, 0 },
		{ { 0.5f,  0.5f,  0.5f }, { 1, 0, 0 }, { 0, 0 }, 0, 0 },
		{ { 0.5f, -0.5f,  0.5f }, { 1, 0, 0 }, { 0, 0 }, 0, 0 },
		{ { -0.5f, -0.5f, -0.5f }, { -1, 0, 0 }, { 0, 0 }, 0, 0 },
		{ { -0.5f, -0.5f,  0.5f }, { -1, 0, 0 }, { 0, 0 }, 0, 0 },
		{ { -0.5f,  0.5f,  0.5f }, { -1, 0, 0 }, { 0, 0 }, 0, 0 },
		{ { -0.5f,  0.5f, -0.5f }, { -1, 0, 0 }, { 0, 0 }, 0, 0 },
		{ { -0.5f, 0.5f, -0.5f }, { 0, 1, 0 }, { 0, 0 }, 0, 0 },
		{ {  0.5f, 0.5f, -0.5f }, { 0, 1, 0 }, { 0, 0 }, 0, 0 },
		{ {  0.5f, 0.5f,  0.5f }, { 0, 1, 0 }, { 0, 0 }, 0, 0 },
		{ { -0.5f, 0.5f,  0.5f }, { 0, 1, 0 }, { 0, 0 }, 0, 0 },
		{ { -0.5f, -0.5f,  0.5f }, { 0, -1, 0 }, { 0, 0 }, 0, 0 },
		{ {  0.5f, -0.5f,  0.5f }, { 0, -1, 0 }, { 0, 0 }, 0, 0 },
		{ {  0.5f, -0.5f, -0.5f }, { 0, -1, 0 }, { 0, 0 }, 0, 0 },
		{ { -0.5f, -0.5f, -0.5f }, { 0, -1, 0 }, { 0, 0 }, 0, 0 },
		{ {  0.5f, -0.5f, 0.5f }, { 0, 0, 1 }, { 0, 0 }, 0, 0 },
		{ { -0.5f, -0.5f, 0.5f }, { 0, 0, 1 }, { 0, 0 }, 0, 0 },
		{ { -0.5f,  0.5f, 0.5f }, { 0, 0, 1 }, { 0, 0 }, 0, 0 },
		{ {  0.5f,  0.5f, 0.5f }, { 0, 0, 1 }, { 0, 0 }, 0, 0 },
		{ { -0.5f, -0.5f, -0.5f }, { 0, 0, -1 }, { 0, 0 }, 0, 0 },
		{ { -0.5f,  0.5f, -0.5f }, { 0, 0, -1 }, { 0, 0 }, 0, 0 },
		{ {  0.5f,  0.5f, -0.5f }, { 0, 0, -1 }, { 0, 0 }, 0, 0 },
		{ {  0.5f, -0.5f, -0.5f }, { 0, 0, -1 }, { 0, 0 }, 0, 0 },
	};
	const std::uint32_t idx[36] = {
		0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7,
		8, 9, 10, 8, 10, 11, 12, 13, 14, 12, 14, 15,
		16, 17, 18, 16, 18, 19, 20, 21, 22, 20, 22, 23,
	};
	g_unit_cube = upload(verts, 24, idx, 36);
	return g_unit_cube.vb != nullptr;
}

void evict_uploads_if_needed() {
	// Only safe when the draw queue is empty (begin_frame).
	if (!g_queue.empty() || g_uploaded.size() <= 256)
		return;
	for (auto& [_, m] : g_uploaded) {
		if (m)
			release_mesh(*m);
	}
	g_uploaded.clear();
}

const gpu_mesh* fetch(const std::string& mesh_id) {
	if (mesh_id.empty())
		return nullptr;

	if (auto it = g_uploaded.find(mesh_id); it != g_uploaded.end())
		return (it->second && it->second->vb) ? it->second.get() : nullptr;

	cached_mesh copy;
	if (!mesh_cache::get().find(mesh_id, copy) || copy.vertices.empty() || copy.faces.empty())
		return nullptr;

	auto vcount = copy.vertices.size();
	if (vcount > 50000)
		return nullptr;

	auto fac_count = copy.faces.size();
	if (fac_count > 20000)
		fac_count = 20000;

	std::vector<std::uint32_t> indices;
	indices.reserve(fac_count * 3);
	for (std::size_t i = 0; i < fac_count; ++i) {
		const auto& f = copy.faces[i];
		if (f.indices[0] >= vcount || f.indices[1] >= vcount || f.indices[2] >= vcount)
			continue;
		indices.push_back(f.indices[0]);
		indices.push_back(f.indices[1]);
		indices.push_back(f.indices[2]);
	}
	if (indices.empty())
		return nullptr;

	auto gpu = upload(copy.vertices.data(), vcount, indices.data(), indices.size());
	if (!gpu.vb)
		return nullptr;
	auto owned = std::make_unique<gpu_mesh>(gpu);
	const gpu_mesh* ptr = owned.get();
	g_uploaded.emplace(mesh_id, std::move(owned));
	return ptr;
}

void issue(const gpu_mesh& mesh, const math::matrix4x4& world) {
	std::memcpy(g_cbdata.world, &world, sizeof(world));

	D3D11_MAPPED_SUBRESOURCE ms{};
	if (FAILED(g_context->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms)))
		return;
	std::memcpy(ms.pData, &g_cbdata, sizeof(g_cbdata));
	g_context->Unmap(g_cb, 0);

	const UINT stride = sizeof(mesh_vertex);
	const UINT offset = 0;
	g_context->IASetVertexBuffers(0, 1, &mesh.vb, &stride, &offset);
	g_context->IASetIndexBuffer(mesh.ib, DXGI_FORMAT_R32_UINT, 0);
	g_context->DrawIndexed(mesh.index_count, 0, 0);
}

auto world_from_local(const math::matrix4x4& w, float lx, float ly, float lz) -> math::vector3 {
	return {
		w.m[0] * lx + w.m[1] * ly + w.m[2] * lz + w.m[3],
		w.m[4] * lx + w.m[5] * ly + w.m[6] * lz + w.m[7],
		w.m[8] * lx + w.m[9] * ly + w.m[10] * lz + w.m[11],
	};
}

auto outline_radius_px() -> int {
	const float fade = (std::max)(0.0f, g_cbdata.outline_fade);
	auto radius = static_cast<int>(3.0f + (std::min)(1.0f, fade / 3.0f) * 7.0f);
	if (radius < 3) radius = 3;
	if (radius > 10) radius = 10;
	return radius;
}

// Tight screen scissor around queued meshes so the outline pass doesn't shade the whole RT.
auto compute_outline_scissor(D3D11_RECT& out_rect) -> bool {
	if (g_queue.empty() || !g_width || !g_height)
		return false;

	math::matrix4x4 view{};
	std::memcpy(&view, g_cbdata.view, sizeof(view));
	const float dim_w = (g_vp_w > 1.f) ? g_vp_w : static_cast<float>(g_width);
	const float dim_h = (g_vp_h > 1.f) ? g_vp_h : static_cast<float>(g_height);
	const math::vector2 dim{ dim_w, dim_h };
	const float pad = static_cast<float>(outline_radius_px() + 48);

	float min_x = 1.0e9f;
	float min_y = 1.0e9f;
	float max_x = -1.0e9f;
	float max_y = -1.0e9f;
	bool any = false;
	bool force_full = false;

	static constexpr float k_corners[8][3] = {
		{ -0.55f, -0.55f, -0.55f }, { 0.55f, -0.55f, -0.55f },
		{ -0.55f,  0.55f, -0.55f }, { 0.55f,  0.55f, -0.55f },
		{ -0.55f, -0.55f,  0.55f }, { 0.55f, -0.55f,  0.55f },
		{ -0.55f,  0.55f,  0.55f }, { 0.55f,  0.55f,  0.55f },
	};

	for (const auto& item : g_queue) {
		int behind = 0;
		int front = 0;
		for (const auto& c : k_corners) {
			const auto world = world_from_local(item.world, c[0], c[1], c[2]);
			const auto screen = math::world_to_screen(view, world, dim);
			if (!screen.on_screen) {
				behind++;
				continue;
			}
			front++;
			const float sx = g_vp_x + screen.position.x;
			const float sy = g_vp_y + screen.position.y;
			min_x = (std::min)(min_x, sx);
			min_y = (std::min)(min_y, sy);
			max_x = (std::max)(max_x, sx);
			max_y = (std::max)(max_y, sy);
			any = true;
		}
		if (behind > 0 && front > 0)
			force_full = true;
	}

	if (force_full) {
		out_rect = {
			static_cast<LONG>(g_vp_x),
			static_cast<LONG>(g_vp_y),
			static_cast<LONG>(g_vp_x + dim_w),
			static_cast<LONG>(g_vp_y + dim_h)
		};
		return true;
	}
	if (!any)
		return false;

	min_x = (std::max)(g_vp_x, min_x - pad);
	min_y = (std::max)(g_vp_y, min_y - pad);
	max_x = (std::min)(g_vp_x + dim_w, max_x + pad);
	max_y = (std::min)(g_vp_y + dim_h, max_y + pad);
	if (max_x <= min_x || max_y <= min_y)
		return false;

	out_rect.left = static_cast<LONG>(std::floor(min_x));
	out_rect.top = static_cast<LONG>(std::floor(min_y));
	out_rect.right = static_cast<LONG>(std::ceil(max_x));
	out_rect.bottom = static_cast<LONG>(std::ceil(max_y));
	return out_rect.right > out_rect.left && out_rect.bottom > out_rect.top;
}

void collect_occluders(const math::vector3& camera_pos, float fov, int max_dist,
                       std::vector<math::matrix4x4>& out_boxes) {
	auto base = memory->get_module_address();
	auto fdmp = memory->read<std::uint64_t>(base + Offsets::FakeDataModel::Pointer);
	if (!fdmp) return;
	auto dm = memory->read<std::uint64_t>(fdmp + Offsets::FakeDataModel::RealDataModel);
	if (!dm) return;
	auto ws = memory->read<std::uint64_t>(dm + Offsets::DataModel::Workspace);
	if (!ws) return;

	std::function<void(std::uint64_t)> walk;
	walk = [&](std::uint64_t node) {
		auto inst = sdk::c_instance(node);
		auto cls = inst.get_class_name();
		if (cls == XS("Part").c_str() || cls == XS("MeshPart").c_str() || cls == XS("UnionOperation").c_str() ||
		    cls == XS("TrussPart").c_str() || cls == XS("WedgePart").c_str() || cls == XS("Seat").c_str() || cls == XS("VehicleSpawnLocation").c_str()) {
			auto primitive = memory->read<std::uint64_t>(node + Offsets::BasePart::Primitive);
			if (!primitive) return;
			auto pos = memory->read<math::vector3>(primitive + Offsets::Primitive::Position);
			auto sz = memory->read<math::vector3>(primitive + Offsets::Primitive::Size);
			if (sz.x < 0.01f && sz.y < 0.01f && sz.z < 0.01f) return;
			auto dist = camera_pos.distance_to(pos);
			if (dist > static_cast<float>(max_dist)) return;
			auto r3 = memory->read<math::matrix3x3>(primitive + Offsets::Primitive::Rotation);
			math::matrix4x4 rot{};
			rot.m[0] = r3.m[0]; rot.m[1] = r3.m[1]; rot.m[2] = r3.m[2]; rot.m[15] = 1.f;
			rot.m[4] = r3.m[3]; rot.m[5] = r3.m[4]; rot.m[6] = r3.m[5];
			rot.m[8] = r3.m[6]; rot.m[9] = r3.m[7]; rot.m[10] = r3.m[8];
			out_boxes.push_back(make_box_world(pos, rot, sz));
			return;
		}
		if (cls == XS("Model").c_str() || cls == XS("Folder").c_str() || cls == XS("Tool").c_str())
			for (auto& c : inst.get_children())
				walk(c.address);
	};

	for (auto& child : sdk::c_instance(ws).get_children())
		walk(child.address);
}

} // anonymous namespace

bool ready() {
	return g_device != nullptr && g_layout != nullptr && g_vs != nullptr;
}

bool init(ID3D11Device* device, ID3D11DeviceContext* context) {
	if (!device || !context) return false;

	g_device = device;
	g_context = context;

	const std::string hlsl_name = XS("mesh_dx");
	const std::string vs_main = XS("vs_main");
	const std::string ps_main = XS("ps_main");
	const std::string ps_depth = XS("ps_depth");
	const std::string vs_fs = XS("vs_fs");
	const std::string ps_outline = XS("ps_outline");
	const std::string vs_profile = XS("vs_4_0");
	const std::string ps_profile = XS("ps_4_0");

	ID3DBlob* vs_blob = nullptr;
	ID3DBlob* ps_blob = nullptr;
	ID3DBlob* err = nullptr;

	if (FAILED(D3DCompile(k_hlsl, sizeof(k_hlsl) - 1, hlsl_name.c_str(), nullptr, nullptr,
	                      vs_main.c_str(), vs_profile.c_str(), 0, 0, &vs_blob, &err))) {
		if (err) err->Release();
		return false;
	}
	if (FAILED(D3DCompile(k_hlsl, sizeof(k_hlsl) - 1, hlsl_name.c_str(), nullptr, nullptr,
	                      ps_main.c_str(), ps_profile.c_str(), 0, 0, &ps_blob, &err))) {
		if (err) err->Release();
		vs_blob->Release();
		return false;
	}

	if (FAILED(g_device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(),
	                                       nullptr, &g_vs)) ||
	    FAILED(g_device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(),
	                                      nullptr, &g_ps))) {
		vs_blob->Release();
		ps_blob->Release();
		return false;
	}

	ID3DBlob* ps_depth_blob = nullptr;
	if (FAILED(D3DCompile(k_hlsl, sizeof(k_hlsl) - 1, hlsl_name.c_str(), nullptr, nullptr,
	                      ps_depth.c_str(), ps_profile.c_str(), 0, 0, &ps_depth_blob, &err))) {
		if (err) err->Release();
		vs_blob->Release();
		ps_blob->Release();
		return false;
	}
	if (FAILED(g_device->CreatePixelShader(ps_depth_blob->GetBufferPointer(),
	                                      ps_depth_blob->GetBufferSize(), nullptr, &g_ps_depth))) {
		ps_depth_blob->Release();
		vs_blob->Release();
		ps_blob->Release();
		return false;
	}
	ps_depth_blob->Release();

	ID3DBlob* vs_fs_blob = nullptr;
	ID3DBlob* ps_outline_blob = nullptr;
	if (FAILED(D3DCompile(k_hlsl, sizeof(k_hlsl) - 1, hlsl_name.c_str(), nullptr, nullptr,
	                      vs_fs.c_str(), vs_profile.c_str(), 0, 0, &vs_fs_blob, &err))) {
		if (err) err->Release();
		vs_blob->Release();
		ps_blob->Release();
		return false;
	}
	if (FAILED(D3DCompile(k_hlsl, sizeof(k_hlsl) - 1, hlsl_name.c_str(), nullptr, nullptr,
	                      ps_outline.c_str(), ps_profile.c_str(), 0, 0, &ps_outline_blob, &err))) {
		if (err) err->Release();
		vs_fs_blob->Release();
		vs_blob->Release();
		ps_blob->Release();
		return false;
	}
	if (FAILED(g_device->CreateVertexShader(vs_fs_blob->GetBufferPointer(),
	                                       vs_fs_blob->GetBufferSize(), nullptr, &g_vs_fs)) ||
	    FAILED(g_device->CreatePixelShader(ps_outline_blob->GetBufferPointer(),
	                                      ps_outline_blob->GetBufferSize(), nullptr, &g_ps_outline))) {
		vs_fs_blob->Release();
		ps_outline_blob->Release();
		vs_blob->Release();
		ps_blob->Release();
		return false;
	}
	vs_fs_blob->Release();
	ps_outline_blob->Release();

	// SemanticName pointers must outlive CreateInputLayout — XS(...).c_str() temps die
	// at the end of the array initializer and were failing GPU init entirely.
	static const std::string k_sem_pos = XS("POSITION");
	static const std::string k_sem_nrm = XS("NORMAL");
	static const std::string k_sem_uv = XS("TEXCOORD");
	const D3D11_INPUT_ELEMENT_DESC layout[] = {
		{ k_sem_pos.c_str(), 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ k_sem_nrm.c_str(), 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ k_sem_uv.c_str(), 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
	};
	if (FAILED(g_device->CreateInputLayout(layout, _countof(layout),
	                                      vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(),
	                                      &g_layout))) {
		vs_blob->Release();
		ps_blob->Release();
		return false;
	}
	vs_blob->Release();
	ps_blob->Release();

	D3D11_BUFFER_DESC cbd{};
	cbd.Usage = D3D11_USAGE_DYNAMIC;
	cbd.ByteWidth = sizeof(cb_data);
	cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	if (FAILED(g_device->CreateBuffer(&cbd, nullptr, &g_cb)))
		return false;

	D3D11_BLEND_DESC bd{};
	bd.RenderTarget[0].BlendEnable = TRUE;
	bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
	bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
	bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
	bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
	bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
	if (FAILED(g_device->CreateBlendState(&bd, &g_blend)))
		return false;

	D3D11_BLEND_DESC bd_no{};
	bd_no.RenderTarget[0].BlendEnable = FALSE;
	bd_no.RenderTarget[0].RenderTargetWriteMask = 0;
	if (FAILED(g_device->CreateBlendState(&bd_no, &g_blend_no_color)))
		return false;

	D3D11_DEPTH_STENCIL_DESC dsd{};
	dsd.DepthEnable = TRUE;
	dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
	dsd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
	if (FAILED(g_device->CreateDepthStencilState(&dsd, &g_ds)))
		return false;

	D3D11_DEPTH_STENCIL_DESC dsd_off{};
	dsd_off.DepthEnable = FALSE;
	dsd_off.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
	dsd_off.DepthFunc = D3D11_COMPARISON_ALWAYS;
	if (FAILED(g_device->CreateDepthStencilState(&dsd_off, &g_ds_off)))
		return false;

	D3D11_RASTERIZER_DESC rd{};
	rd.FillMode = D3D11_FILL_SOLID;
	rd.CullMode = D3D11_CULL_NONE;
	rd.DepthClipEnable = TRUE;
	if (FAILED(g_device->CreateRasterizerState(&rd, &g_raster)))
		return false;

	D3D11_RASTERIZER_DESC rdw = rd;
	rdw.FillMode = D3D11_FILL_WIREFRAME;
	rdw.AntialiasedLineEnable = TRUE;
	if (FAILED(g_device->CreateRasterizerState(&rdw, &g_raster_wire)))
		return false;

	D3D11_RASTERIZER_DESC rds = rd;
	rds.ScissorEnable = TRUE;
	if (FAILED(g_device->CreateRasterizerState(&rds, &g_raster_scissor)))
		return false;

	return create_unit_cube();
}

void shutdown() {
	g_queue.clear();
	g_world_boxes.clear();
	g_frame_valid = false;
	for (auto& [_, mesh] : g_uploaded) {
		if (mesh)
			release_mesh(*mesh);
	}
	g_uploaded.clear();
	release_mesh(g_unit_cube);

	if (g_world_srv) { g_world_srv->Release(); g_world_srv = nullptr; }
	if (g_world_dsv) { g_world_dsv->Release(); g_world_dsv = nullptr; }
	if (g_world_depth_tex) { g_world_depth_tex->Release(); g_world_depth_tex = nullptr; }
	if (g_cham_srv) { g_cham_srv->Release(); g_cham_srv = nullptr; }
	if (g_dsv) { g_dsv->Release(); g_dsv = nullptr; }
	if (g_depth_tex) { g_depth_tex->Release(); g_depth_tex = nullptr; }
	if (g_raster_scissor) { g_raster_scissor->Release(); g_raster_scissor = nullptr; }
	if (g_raster_wire) { g_raster_wire->Release(); g_raster_wire = nullptr; }
	if (g_raster) { g_raster->Release(); g_raster = nullptr; }
	if (g_ds_off) { g_ds_off->Release(); g_ds_off = nullptr; }
	if (g_ds) { g_ds->Release(); g_ds = nullptr; }
	if (g_blend_no_color) { g_blend_no_color->Release(); g_blend_no_color = nullptr; }
	if (g_blend) { g_blend->Release(); g_blend = nullptr; }
	if (g_cb) { g_cb->Release(); g_cb = nullptr; }
	if (g_layout) { g_layout->Release(); g_layout = nullptr; }
	if (g_ps_outline) { g_ps_outline->Release(); g_ps_outline = nullptr; }
	if (g_ps_depth) { g_ps_depth->Release(); g_ps_depth = nullptr; }
	if (g_ps) { g_ps->Release(); g_ps = nullptr; }
	if (g_vs_fs) { g_vs_fs->Release(); g_vs_fs = nullptr; }
	if (g_vs) { g_vs->Release(); g_vs = nullptr; }
	g_device = nullptr;
	g_context = nullptr;
	g_width = g_height = 0;
}

void resize(unsigned width, unsigned height) {
	if (!g_device || width == 0 || height == 0) return;
	if (width == g_width && height == g_height && g_dsv) return;
	create_depth(width, height);
}

void set_view(const math::matrix4x4& view, const math::vector3& camera) {
	std::memcpy(g_cbdata.view, &view, sizeof(view));
	g_cbdata.camera[0] = camera.x;
	g_cbdata.camera[1] = camera.y;
	g_cbdata.camera[2] = camera.z;
	g_camera = camera;
}

void set_screen_rect(float left, float top, float width, float height) {
	g_vp_x = left;
	g_vp_y = top;
	g_vp_w = width;
	g_vp_h = height;
}

void begin_frame(const math::matrix4x4& view, const math::vector3& camera, float time) {
	g_queue.clear();
	g_world_boxes.clear();
	evict_uploads_if_needed();
	g_camera = camera;
	g_frame_valid = (g_vs && g_ps && g_ps_depth && g_vs_fs && g_ps_outline && g_cb && g_raster_scissor);

	set_view(view, camera);
	g_cbdata.time = time;

	auto* mesh_s = mesh_chams_settings;
	if (mesh_s) {
		g_cbdata.mode = mesh_s->mode;
		g_cbdata.occluded_mode = mesh_s->occluded_mode;
		g_cbdata.occlusion_enabled = mesh_s->occlusion ? 1 : 0;
		g_cbdata.outline_enabled = mesh_s->outline_enabled ? 1 : 0;
		g_cbdata.outline_style = mesh_s->outline_style;
		g_cbdata.outline_fade = mesh_s->outline_fade;
		std::memcpy(g_cbdata.base_color, mesh_s->fill_color, sizeof(g_cbdata.base_color));
		std::memcpy(g_cbdata.fresnel_color, mesh_s->fresnel_color, sizeof(g_cbdata.fresnel_color));
		std::memcpy(g_cbdata.visible_color, mesh_s->fill_color, sizeof(g_cbdata.visible_color));
		std::memcpy(g_cbdata.occluded_color, mesh_s->occluded_color, sizeof(g_cbdata.occluded_color));
		std::memcpy(g_cbdata.occluded_fresnel, mesh_s->occluded_fresnel, sizeof(g_cbdata.occluded_fresnel));
		std::memcpy(g_cbdata.outline_color, mesh_s->outline_color, sizeof(g_cbdata.outline_color));
		g_cbdata.fresnel_power = mesh_s->fresnel_power;
		g_cbdata.glow_strength = mesh_s->glow_strength;
	} else {
		g_cbdata.mode = 4;
		g_cbdata.occluded_mode = 0;
		g_cbdata.occlusion_enabled = 0;
		g_cbdata.outline_enabled = 0;
		g_cbdata.outline_style = 0;
		g_cbdata.outline_fade = 1.8f;
		static const float k_white[4] = { 1.f, 1.f, 1.f, 1.f };
		std::memcpy(g_cbdata.base_color, k_white, sizeof(g_cbdata.base_color));
		std::memcpy(g_cbdata.fresnel_color, k_white, sizeof(g_cbdata.fresnel_color));
		std::memcpy(g_cbdata.visible_color, k_white, sizeof(g_cbdata.visible_color));
		std::memcpy(g_cbdata.occluded_color, k_white, sizeof(g_cbdata.occluded_color));
		std::memcpy(g_cbdata.occluded_fresnel, k_white, sizeof(g_cbdata.occluded_fresnel));
		std::memcpy(g_cbdata.outline_color, k_white, sizeof(g_cbdata.outline_color));
		g_cbdata.fresnel_power = 2.5f;
	}
}

void queue_mesh(const std::string& mesh_id, const math::matrix4x4& world) {
	if (!g_frame_valid) return;
	auto mesh = fetch(mesh_id);
	if (!mesh) return;
	g_queue.push_back({ mesh, world });
}

void queue_box(const math::matrix4x4& world) {
	if (!g_frame_valid || !g_unit_cube.vb) return;
	g_queue.push_back({ &g_unit_cube, world });
}

void flush(ID3D11RenderTargetView* rtv) {
	if (!g_frame_valid || !rtv || !g_context || g_queue.empty()) {
		g_queue.clear();
		g_world_boxes.clear();
		g_frame_valid = false;
		return;
	}

	ensure_depth_from_rtv(rtv);
	if (!g_dsv) {
		g_queue.clear();
		g_world_boxes.clear();
		g_frame_valid = false;
		return;
	}

	const bool want_occ = g_cbdata.occlusion_enabled != 0 && g_world_dsv && g_world_srv && g_unit_cube.vb;
	if (want_occ) {
		static std::vector<math::matrix4x4> s_occ_cache;
		static unsigned long long s_occ_t = 0;
		auto occ_now = GetTickCount64();
		if (s_occ_cache.empty() || occ_now - s_occ_t > 48ull) {
			s_occ_cache.clear();
			collect_occluders(g_camera, 180.f, 900, s_occ_cache);
			s_occ_t = occ_now;
		}
		g_world_boxes = s_occ_cache;
	}

	// Depth/RTV stay fullscreen overlay size; viewport maps NDC into the Roblox
	// client rect (same math as Visuals::ProjectWorld + ClientToScreen).
	if (ImGui::GetCurrentContext()) {
		const ImVec2 ds = ImGui::GetIO().DisplaySize;
		const unsigned uw = ds.x > 1.f ? static_cast<unsigned>(ds.x + 0.5f) : g_width;
		const unsigned uh = ds.y > 1.f ? static_cast<unsigned>(ds.y + 0.5f) : g_height;
		if (uw && uh && (uw != g_width || uh != g_height || !g_dsv)) {
			ID3D11RenderTargetView* null_rtv[1]{ nullptr };
			g_context->OMSetRenderTargets(1, null_rtv, nullptr);
			ID3D11ShaderResourceView* null_srv[2]{ nullptr, nullptr };
			g_context->PSSetShaderResources(0, 2, null_srv);
			resize(uw, uh);
			if (!g_dsv) {
				g_queue.clear();
				g_world_boxes.clear();
				g_frame_valid = false;
				return;
			}
		}
	}

	float vp_x = g_vp_x;
	float vp_y = g_vp_y;
	float vp_w = (g_vp_w > 1.f) ? g_vp_w : static_cast<float>(g_width);
	float vp_h = (g_vp_h > 1.f) ? g_vp_h : static_cast<float>(g_height);
	D3D11_VIEWPORT vp{ vp_x, vp_y, vp_w, vp_h, 0.f, 1.f };
	g_context->RSSetViewports(1, &vp);
	g_context->RSSetState(g_raster);
	g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	g_context->IASetInputLayout(g_layout);
	g_context->VSSetShader(g_vs, nullptr, 0);
	g_context->VSSetConstantBuffers(0, 1, &g_cb);
	g_context->PSSetConstantBuffers(0, 1, &g_cb);
	g_context->OMSetDepthStencilState(g_ds, 0);

	const FLOAT bf[4]{ 0, 0, 0, 0 };

	if (want_occ && !g_world_boxes.empty()) {
		ID3D11ShaderResourceView* null_srv[1]{ nullptr };
		g_context->PSSetShaderResources(0, 1, null_srv);

		g_context->ClearDepthStencilView(g_world_dsv, D3D11_CLEAR_DEPTH, 1.f, 0);
		ID3D11RenderTargetView* null_rtv[1]{ nullptr };
		g_context->OMSetRenderTargets(1, null_rtv, g_world_dsv);
		g_context->OMSetBlendState(g_blend_no_color, bf, 0xFFFFFFFFu);
		g_context->PSSetShader(g_ps_depth, nullptr, 0);

		for (const auto& world : g_world_boxes)
			issue(g_unit_cube, world);

		g_context->OMSetRenderTargets(1, null_rtv, nullptr);
	} else if (g_cbdata.occlusion_enabled != 0) {
		g_cbdata.occlusion_enabled = 0;
	}

	g_context->ClearDepthStencilView(g_dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.f, 0);
	g_context->OMSetRenderTargets(1, &rtv, g_dsv);
	g_context->OMSetBlendState(g_blend, bf, 0xFFFFFFFFu);
	g_context->PSSetShader(g_ps, nullptr, 0);
	{
		bool wire = g_cbdata.mode == 7 || (g_cbdata.occlusion_enabled != 0 && g_cbdata.occluded_mode == 7);
		g_context->RSSetState((wire && g_raster_wire) ? g_raster_wire : g_raster);
	}

	if (g_cbdata.occlusion_enabled != 0 && g_world_srv) {
		ID3D11ShaderResourceView* srvs[1]{ g_world_srv };
		g_context->PSSetShaderResources(0, 1, srvs);
	} else {
		ID3D11ShaderResourceView* null_srv[1]{ nullptr };
		g_context->PSSetShaderResources(0, 1, null_srv);
	}

	for (const auto& item : g_queue) {
		if (item.mesh && item.mesh->vb && item.mesh->ib && item.mesh->index_count)
			issue(*item.mesh, item.world);
	}

	const bool want_outline = g_cbdata.outline_enabled != 0 && g_cham_srv && g_vs_fs && g_ps_outline && g_raster_scissor;
	D3D11_RECT outline_scissor{};
	const bool have_outline_scissor = want_outline && compute_outline_scissor(outline_scissor);
	if (want_outline && have_outline_scissor) {
		ID3D11RenderTargetView* null_rtv[1]{ nullptr };
		g_context->OMSetRenderTargets(1, null_rtv, nullptr);

		ID3D11ShaderResourceView* srvs[2]{
			(g_cbdata.occlusion_enabled != 0) ? g_world_srv : g_cham_srv,
			g_cham_srv
		};
		if (g_cbdata.occlusion_enabled == 0)
			srvs[0] = g_cham_srv;
		g_context->PSSetShaderResources(0, 2, srvs);

		g_context->OMSetRenderTargets(1, &rtv, nullptr);
		g_context->OMSetDepthStencilState(g_ds_off, 0);
		g_context->OMSetBlendState(g_blend, bf, 0xFFFFFFFFu);
		g_context->RSSetState(g_raster_scissor);
		g_context->RSSetScissorRects(1, &outline_scissor);
		g_context->VSSetShader(g_vs_fs, nullptr, 0);
		g_context->PSSetShader(g_ps_outline, nullptr, 0);
		g_context->IASetInputLayout(nullptr);
		g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		D3D11_MAPPED_SUBRESOURCE ms{};
		if (SUCCEEDED(g_context->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
			std::memcpy(ms.pData, &g_cbdata, sizeof(g_cbdata));
			g_context->Unmap(g_cb, 0);
		}
		g_context->Draw(3, 0);

		ID3D11ShaderResourceView* null2[2]{ nullptr, nullptr };
		g_context->PSSetShaderResources(0, 2, null2);
		g_context->VSSetShader(g_vs, nullptr, 0);
		g_context->IASetInputLayout(g_layout);
		g_context->OMSetDepthStencilState(g_ds, 0);
		g_context->RSSetState(g_raster);
	} else {
		ID3D11ShaderResourceView* null_srv[1]{ nullptr };
		g_context->PSSetShaderResources(0, 1, null_srv);
		g_context->OMSetRenderTargets(1, &rtv, nullptr);
	}

	g_queue.clear();
	g_world_boxes.clear();
	g_frame_valid = false;
}

const char* const* mode_names() {
	return k_mode_names;
}

int mode_name_count() {
	return static_cast<int>(_countof(k_mode_names));
}

} // namespace mesh_dx_shader
} // namespace cheat
