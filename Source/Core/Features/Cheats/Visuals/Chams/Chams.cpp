#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Chams.h"
#include "mesh_chams.h"
#include "mesh_dx_shader.h"
#include "mesh_cache.h"

#include "Globals.hxx"
#include "Core/Graphics/Graphics.h"
#include "Core/WebAuth/skStr.h"

#include <windows.h>
#include <imgui.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <thread>

namespace Chams {
namespace {

bool g_ready = false;
bool g_was_enabled = false;

std::atomic<bool> g_worker_run{ false };
std::atomic<bool> g_force_refresh{ false };
std::thread g_worker;

struct ViewCtx {
	math::matrix4x4 view{};
	math::vector2 dims{};
	float origin_x = 0.f;
	float origin_y = 0.f;
	bool ok = false;
};

// Mirror Visuals::ResolveEspView — overlay is fullscreen; Roblox may be windowed.
ViewCtx ResolveView()
{
	ViewCtx ctx{};
	if (!Globals::VisualEngine.Address)
		return ctx;

	const SDK::Matrix4 vm = Globals::VisualEngine.Get_ViewMatrix();
	for (int i = 0; i < 16; ++i) {
		if (!std::isfinite(vm.data[i]))
			return ctx;
		ctx.view.m[i] = vm.data[i];
	}

	SDK::Vector2 ve = Globals::VisualEngine.Get_Dimensions();
	ctx.dims = { ve.x, ve.y };

	const std::string roblox_title = XS("Roblox");
	if (HWND roblox = FindWindowA(nullptr, roblox_title.c_str())) {
		RECT rc{};
		if (GetClientRect(roblox, &rc)) {
			const float w = float(rc.right - rc.left);
			const float h = float(rc.bottom - rc.top);
			if (w > 100.f && h > 100.f) {
				ctx.dims = { w, h };
				POINT o{ 0, 0 };
				if (ClientToScreen(roblox, &o)) {
					ctx.origin_x = float(o.x);
					ctx.origin_y = float(o.y);
				}
			}
		}
	}

	if (ctx.dims.x < 1.f || ctx.dims.y < 1.f) {
		ctx.dims.x = static_cast<float>(GetSystemMetrics(SM_CXSCREEN));
		ctx.dims.y = static_cast<float>(GetSystemMetrics(SM_CYSCREEN));
	}

	ctx.ok = ctx.dims.x > 1.f && ctx.dims.y > 1.f;
	return ctx;
}

void SyncSettingsFromGlobals()
{
	auto* s = cheat::mesh_chams_settings;
	if (!s)
		return;

	// Keep mesh chams running while the menu is open so ESP stays visible under the GUI.
	s->enabled = Globals::Visuals::Chams;
	s->gpu_shader = (Globals::Visuals::Chams_Shader != 0) ? 1 : 0;
	s->mode = Globals::Visuals::Chams_Mode;
	s->occlusion = Globals::Visuals::Chams_Occlusion;
	s->occluded_mode = Globals::Visuals::Chams_OccludedMode;
	s->outline_enabled = Globals::Visuals::Chams_Outline;
	s->outline_style = Globals::Visuals::Chams_OutlineStyle;
	s->parsing_type = Globals::Visuals::Chams_ParsingType;
	s->fresnel_power = Globals::Visuals::Chams_FresnelPower;
	s->outline_fade = Globals::Visuals::Chams_OutlineFade;
	s->glow_strength = Globals::Visuals::Chams_Glow_Strength;
	s->head_scale = Globals::Visuals::Chams_HeadScale;
	s->client_head_scale = Globals::Visuals::Chams_ClientHeadScale;

	auto copy4 = [](float* dst, const float* src) {
		dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; dst[3] = src[3];
	};
	copy4(s->fill_color, Globals::Visuals::Colors::Chams);
	float a = Globals::Visuals::Chams_Fill
		? (1.f - (std::max)(0.f, (std::min)(Globals::Visuals::Chams_Fill_Transparency, 0.95f)))
		: s->fill_color[3];
	if (Globals::Visuals::Chams_Fill)
		s->fill_color[3] = a;

	copy4(s->outline_color, Globals::Visuals::Colors::ChamsOutline);
	copy4(s->fresnel_color, Globals::Visuals::Colors::ChamsFresnel);
	copy4(s->occluded_color, Globals::Visuals::Colors::ChamsOccluded);
	copy4(s->occluded_fresnel, Globals::Visuals::Colors::ChamsOccludedFresnel);
}

void StopWorker()
{
	g_worker_run.store(false);
	g_force_refresh.store(false);
	if (g_worker.joinable())
		g_worker.join();
}

void WorkerRefresh(bool force)
{
	try {
		cheat::mesh_cache::get().refresh(force);
	} catch (...) {
	}
}

void EnsureWorker()
{
	if (g_worker_run.load() && g_worker.joinable())
		return;
	StopWorker();
	g_worker_run.store(true);
	g_worker = std::thread([] {
		while (g_worker_run.load()) {
			const auto* s = cheat::mesh_chams_settings;
			const bool on = s && s->enabled && s->parsing_type == 0;
			if (on)
				WorkerRefresh(g_force_refresh.exchange(false));
			Sleep(on ? 1 : 16);
		}
	});
}

} // namespace

bool Init(ID3D11Device* device, ID3D11DeviceContext* context)
{
	g_ready = cheat::mesh_dx_shader::init(device, context);
	EnsureWorker();
	return g_ready;
}

void Shutdown()
{
	StopWorker();
	cheat::mesh_dx_shader::shutdown();
	cheat::mesh_cache::get().clear();
	g_ready = false;
	g_was_enabled = false;
}

void Resize(unsigned width, unsigned height)
{
	cheat::mesh_dx_shader::resize(width, height);
}

void Render()
{
	SyncSettingsFromGlobals();

	auto* s = cheat::mesh_chams_settings;
	if (!s || !s->enabled)
	{
		g_was_enabled = false;
		return;
	}

	EnsureWorker();
	if (!g_was_enabled)
	{
		g_force_refresh.store(true);
		g_was_enabled = true;
	}

	const ViewCtx ctx = ResolveView();
	if (!ctx.ok)
		return;

	const auto snap = Globals::Player_Cache.get();
	if (!snap || snap->empty())
		return;

	if (ImGui::GetCurrentContext()) {
		const ImVec2 ds = ImGui::GetIO().DisplaySize;
		if (ds.x > 1.f && ds.y > 1.f)
			Resize(static_cast<unsigned>(ds.x + 0.5f), static_cast<unsigned>(ds.y + 0.5f));
	}

	math::vector3 cam{};
	if (Globals::Camera.Address)
	{
		auto p = Globals::Camera.Get_CameraPos();
		cam = { p.x, p.y, p.z };
	}

	cheat::mesh_chams::set_screen_origin(ctx.origin_x, ctx.origin_y);
	cheat::mesh_dx_shader::set_screen_rect(ctx.origin_x, ctx.origin_y, ctx.dims.x, ctx.dims.y);
	cheat::mesh_dx_shader::begin_frame(ctx.view, cam, static_cast<float>(ImGui::GetTime()));

	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	const ImU32 fill_col = IM_COL32(
		static_cast<int>(s->fill_color[0] * 255.f),
		static_cast<int>(s->fill_color[1] * 255.f),
		static_cast<int>(s->fill_color[2] * 255.f),
		static_cast<int>(s->fill_color[3] * 255.f));

	for (const auto& player : *snap)
	{
		if (!player.Character.Address)
			continue;

		const bool is_self =
			player.Local_Player ||
			(player.HumanoidRootPart.Address &&
			 Globals::LocalPlayer.HumanoidRootPart.Address &&
			 player.HumanoidRootPart.Address == Globals::LocalPlayer.HumanoidRootPart.Address);

		if (is_self && !Globals::Visuals::Client_Esp)
			continue;
		if (Globals::Is_Whitelisted(player))
			continue;

		cheat::mesh_chams::draw(
			dl,
			static_cast<std::uint64_t>(player.Character.Address),
			ctx.view,
			ctx.dims,
			1.0f,
			1.0f,
			fill_col,
			is_self);
	}
}

void Flush(ID3D11RenderTargetView* rtv)
{
	if (!g_ready || !rtv)
		return;
	if (!cheat::mesh_chams_settings || !cheat::mesh_chams_settings->enabled)
		return;

	const ViewCtx ctx = ResolveView();
	if (ctx.ok) {
		math::vector3 cam{};
		if (Globals::Camera.Address) {
			auto p = Globals::Camera.Get_CameraPos();
			cam = { p.x, p.y, p.z };
		}
		cheat::mesh_dx_shader::set_view(ctx.view, cam);
		cheat::mesh_dx_shader::set_screen_rect(ctx.origin_x, ctx.origin_y, ctx.dims.x, ctx.dims.y);
	}

	cheat::mesh_dx_shader::flush(rtv);
}

} // namespace Chams
