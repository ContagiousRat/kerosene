#pragma once

#include "Compat/sdk.h"
#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>

namespace game {
	struct ref_t : rbx::instance_t {
		using rbx::instance_t::instance_t;
		ref_t() = default;
		explicit ref_t(std::uint64_t addr) noexcept : rbx::instance_t(addr) {}
	};

	inline ref_t datamodel{};
	inline ref_t local_player{};
	inline ref_t workspace{};
	inline HWND wnd = nullptr;

	inline void refresh()
	{
		datamodel = ref_t(Globals::Datamodel.Address);
		local_player = ref_t(Globals::LocalPlayer.Player.Address);
		workspace = ref_t(Globals::Workspace.Address);
		if (!wnd || !IsWindow(wnd))
			wnd = FindWindowA(nullptr, XS("Roblox").c_str());
	}
}
