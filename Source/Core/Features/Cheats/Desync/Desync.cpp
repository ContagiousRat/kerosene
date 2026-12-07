#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Desync.h"
#include "Core/WebAuth/skStr.h"
#include "Core/RobloxClient.h"

#include <Windows.h>
#include <chrono>
#include <thread>
#include <mutex>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"

#include <imgui.h>

#pragma optimize("", off)

namespace Desync
{
namespace
{
	std::atomic<bool> s_scene_active{ false };
	SDK::Vector3 s_scene_pos{};
	std::mutex s_scene_mtx;

	bool g_flags_saved = false;
	bool g_orig_nextgen = false;
	std::int32_t g_orig_bps = 15000;
	std::int32_t g_orig_bps_scaling = 0;
	std::uint32_t g_orig_reload = 30;
	std::int32_t g_orig_data_sender_rate = 60;

	bool Key_Down(int vk)
	{
		return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
	}

	bool Roblox_Focused()
	{
		const HWND fg = GetForegroundWindow();
		if (!fg)
			return false;
		const std::string title = XS("Roblox");
		const HWND roblox = FindWindowA(nullptr, title.c_str());
		return roblox && (fg == roblox || IsChild(roblox, fg));
	}

	std::uint64_t Module_Base()
	{
		return RobloxClient::ModuleBase(Driver.get());
	}

	void Apply_Client_Desync(std::uint64_t base)
	{
		if (!base || !Driver || !Driver->Get_Handle())
			return;

		if (!g_flags_saved)
		{
			g_orig_nextgen = Driver->Read<bool>(base + Offsets::FFlag::NextGenReplicatorEnabledWrite4);
			g_orig_bps = Driver->Read<std::int32_t>(base + Offsets::FFlag::PhysicsSenderMaxBandwidthBps);
			g_orig_bps_scaling = Driver->Read<std::int32_t>(base + Offsets::FFlag::PhysicsSenderMaxBandwidthBpsScaling);
			g_orig_reload = Driver->Read<std::uint32_t>(base + Offsets::FFlag::SecondsBetweenDynamicVariableReloading);
			g_orig_data_sender_rate = Driver->Read<std::int32_t>(base + Offsets::FFlag::DataSenderRate);
			g_flags_saved = true;
		}

		Driver->Write<bool>(base + Offsets::FFlag::NextGenReplicatorEnabledWrite4, true);
		Driver->Write<std::int32_t>(base + Offsets::FFlag::PhysicsSenderMaxBandwidthBps, -9999);
		Driver->Write<std::int32_t>(base + Offsets::FFlag::PhysicsSenderMaxBandwidthBpsScaling, -9999);
		Driver->Write<std::uint32_t>(base + Offsets::FFlag::SecondsBetweenDynamicVariableReloading, 1);
		Driver->Write<std::int32_t>(base + Offsets::FFlag::DataSenderRate, -1);
	}

	void Restore_Client_Desync(std::uint64_t base)
	{
		if (!base || !g_flags_saved || !Driver || !Driver->Get_Handle())
			return;
		Driver->Write<bool>(base + Offsets::FFlag::NextGenReplicatorEnabledWrite4, g_orig_nextgen);
		Driver->Write<std::int32_t>(base + Offsets::FFlag::PhysicsSenderMaxBandwidthBps, g_orig_bps);
		Driver->Write<std::int32_t>(base + Offsets::FFlag::PhysicsSenderMaxBandwidthBpsScaling, g_orig_bps_scaling);
		Driver->Write<std::uint32_t>(base + Offsets::FFlag::SecondsBetweenDynamicVariableReloading, g_orig_reload);
		Driver->Write<std::int32_t>(base + Offsets::FFlag::DataSenderRate, g_orig_data_sender_rate);
		g_flags_saved = false;
	}

	void Capture_Scene()
	{
		SDK::Vector3 pos{};
		bool ok = false;
		if (Globals::LocalPlayer.HumanoidRootPart.Address)
		{
			SDK::Part hrp(Globals::LocalPlayer.HumanoidRootPart.Address);
			pos = hrp.Get_PartPosition();
			ok = std::isfinite(pos.x) && std::isfinite(pos.y) && std::isfinite(pos.z)
				&& !(pos.x == 0.f && pos.y == 0.f && pos.z == 0.f);
		}
		std::lock_guard<std::mutex> lk(s_scene_mtx);
		if (ok)
			s_scene_pos = pos;
		s_scene_active.store(ok);
	}

	void Clear_Scene()
	{
		std::lock_guard<std::mutex> lk(s_scene_mtx);
		s_scene_active.store(false);
	}
}

void RunService()
{
	bool held = false;
	bool toggle_on = false;
	bool key_prev = false;
	int old_kb = 0;
	auto chill_out = std::chrono::steady_clock::time_point{};

	while (true)
	{

		try
		{
			const std::uint64_t base = Module_Base();

			if (!Globals::Settings::Desync_Enabled)
			{
				if (held || s_scene_active.load() || g_flags_saved)
				{
					held = false;
					toggle_on = false;
					key_prev = false;
					Restore_Client_Desync(base);
					Clear_Scene();
				}
				Globals::Settings::Desync_Key_Active.store(false);
				std::this_thread::sleep_for(std::chrono::milliseconds(200));
				continue;
			}

			const int kb = Globals::Settings::Desync_Key;
			if (kb != old_kb)
			{
				old_kb = kb;
				chill_out = std::chrono::steady_clock::now() + std::chrono::milliseconds(300);
				toggle_on = false;
				key_prev = false;
			}

			bool key = false;
			const int mode = Globals::Settings::Desync_Mode;
			const bool focused = Roblox_Focused();
			const bool raw = Key_Down(kb);
			const bool down = focused && raw;

			if (std::chrono::steady_clock::now() >= chill_out)
			{
				if (mode == 2)
					key = true;
				else if (kb > 0)
				{
					if (mode == 0)
						key = down;
					else
					{
						if (down && !key_prev)
							toggle_on = !toggle_on;
						key = toggle_on;
					}
				}
				else
				{
					key = true;
				}
			}
			key_prev = raw;
			Globals::Settings::Desync_Key_Active.store(key);

			if (key && !held)
			{
				held = true;
				Capture_Scene();
				Apply_Client_Desync(base);
			}
			else if (!key && held)
			{
				held = false;
				Restore_Client_Desync(base);
				Clear_Scene();
			}
			else if (key && held)
			{
				Apply_Client_Desync(base);
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(key ? 10 : 30));
		}
		catch (...)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}
	}

	Restore_Client_Desync(Module_Base());
	Clear_Scene();
}

void OnRenderFrame()
{
	if (!Globals::Settings::Desync_Visualizer || !s_scene_active.load())
	{
		return;
	}

	SDK::Vector3 frozen{};
	{
		std::lock_guard<std::mutex> lk(s_scene_mtx);
		frozen = s_scene_pos;
	}

	const SDK::Vector2 sp = Globals::VisualEngine.World_To_Screen_Unclamped(frozen);
	if (sp.x < 0.f && sp.y < 0.f)
	{
		return;
	}

	ImDrawList* dl = ImGui::GetForegroundDrawList();
	if (!dl)
	{
		return;
	}

	const float* c = Globals::Settings::Desync_Visualizer_Color;
	float alpha = c[3];
	if (Globals::Settings::Desync_Visualizer_Pulse)
	{
		const float t = static_cast<float>(ImGui::GetTime());
		alpha *= 0.55f + 0.45f * (0.5f + 0.5f * std::sin(t * 6.f));
	}
	const ImU32 col = IM_COL32(
		(int)(c[0] * 255.f), (int)(c[1] * 255.f), (int)(c[2] * 255.f), (int)(alpha * 255.f));
	const ImU32 col_bg = IM_COL32(
		(int)(c[0] * 255.f), (int)(c[1] * 255.f), (int)(c[2] * 255.f), (int)(alpha * 80.f));
	const ImU32 black = IM_COL32(0, 0, 0, 180);
	const float thick = Globals::Settings::Desync_Visualizer_Thickness;

	const ImVec2 p(sp.x, sp.y);
	dl->AddCircleFilled(p, 5.f, black);
	dl->AddCircleFilled(p, 4.f, col_bg);
	dl->AddCircle(p, 4.f, col, 16, thick);
}

}

#pragma optimize("", on)
