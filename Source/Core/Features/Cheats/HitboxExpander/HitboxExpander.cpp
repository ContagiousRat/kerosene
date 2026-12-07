// Port of Downloads\hitboxexpander.cpp adapted to Module Driver / Globals / Offsets.
#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "HitboxExpander.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Driver/Driver.h"

#pragma optimize("", off)

namespace HitboxExpander
{
namespace
{

bool Ok(std::uint64_t p)
{
	return p > 0x10000ull && p < 0x7FFFFFFFFFFFull;
}

bool PlausibleSize(const SDK::Vector3& size)
{
	constexpr float kMin = 0.05f;
	constexpr float kMax = 64.f;
	return std::isfinite(size.x) && std::isfinite(size.y) && std::isfinite(size.z)
		&& size.x >= kMin && size.y >= kMin && size.z >= kMin
		&& size.x <= kMax && size.y <= kMax && size.z <= kMax;
}

SDK::Vector3 TargetSize()
{
	float s = Globals::Settings::Hitbox_Size;
	if (!std::isfinite(s) || s < 1.f) s = 1.f;
	if (s > 64.f) s = 64.f;
	return { s, s, s };
}

bool SameTeam(const SDK::Player& player)
{
	const std::uint64_t local_team = Globals::LocalPlayer.Team.Address;
	const std::uint64_t entity_team = player.Team.Address;
	return local_team != 0 && entity_team != 0 && local_team == entity_team;
}

bool Blocked(const SDK::Player& player)
{
	if (player.Local_Player)
		return true;
	if (Globals::Settings::Hitbox_Team_Check && SameTeam(player))
		return true;
	const bool npc = (player.UserID & (1ULL << 63)) != 0;
	if (Globals::Settings::Hitbox_NPC_Check && npc)
		return true;
	if (Globals::Is_Whitelisted(player))
		return true;
	return false;
}

std::pair<float, float> MouseClient()
{
	POINT p{};
	GetCursorPos(&p);
	HWND rw = FindWindowA(nullptr, XS("Roblox").c_str());
	if (rw)
		ScreenToClient(rw, &p);
	return { static_cast<float>(p.x), static_cast<float>(p.y) };
}

bool Project(const SDK::Matrix4& vm, const SDK::Vector3& world, float w, float h, float& ox, float& oy)
{
	const float* m = vm.data;
	const float qw = world.x * m[12] + world.y * m[13] + world.z * m[14] + m[15];
	if (qw < 0.01f)
		return false;
	const float qx = world.x * m[0] + world.y * m[1] + world.z * m[2] + m[3];
	const float qy = world.x * m[4] + world.y * m[5] + world.z * m[6] + m[7];
	ox = (w * 0.5f) + (qx / qw) * (w * 0.5f);
	oy = (h * 0.5f) - (qy / qw) * (h * 0.5f);
	return std::isfinite(ox) && std::isfinite(oy);
}

void ScreenSize(float& w, float& h)
{
	w = static_cast<float>(GetSystemMetrics(SM_CXSCREEN));
	h = static_cast<float>(GetSystemMetrics(SM_CYSCREEN));
	HWND rw = FindWindowA(nullptr, XS("Roblox").c_str());
	if (!rw)
		return;
	RECT cr{};
	if (GetClientRect(rw, &cr) && cr.right > 8 && cr.bottom > 8)
	{
		w = static_cast<float>(cr.right);
		h = static_cast<float>(cr.bottom);
	}
}

std::uintptr_t ResolvePrimaryPart(std::uintptr_t character)
{
	if (!Ok(character) || !Driver)
		return 0;

	const std::uint64_t primary = Driver->Read<std::uint64_t>(character + Offsets::Model::PrimaryPart);
	if (Ok(primary))
	{
		const std::uint64_t parent = Driver->Read<std::uint64_t>(primary + Offsets::Instance::Parent);
		if (parent == character)
			return static_cast<std::uintptr_t>(primary);
	}

	SDK::Instance ch(character);
	SDK::Instance hrp = ch.Find_First_Child(XS("HumanoidRootPart").c_str());
	if (hrp.Address)
		return hrp.Address;
	SDK::Instance chest = ch.Find_First_Child(XS("Chest").c_str());
	return chest.Address;
}

std::uintptr_t PrimitiveOf(std::uintptr_t part)
{
	if (!Ok(part) || !Driver)
		return 0;
	return Driver->Read<std::uintptr_t>(part + Offsets::BasePart::Primitive);
}

std::uint8_t CollideMask()
{
	return static_cast<std::uint8_t>(
		Offsets::PrimitiveFlags::CanCollide | Offsets::PrimitiveFlags::CanTouch);
}

bool ReadFlags(std::uintptr_t prim, std::uint8_t& out)
{
	if (!Ok(prim) || !Driver)
		return false;
	out = Driver->Read<std::uint8_t>(prim + Offsets::Primitive::Flags);
	return true;
}

void WriteFlags(std::uintptr_t prim, std::uint8_t flags)
{
	if (!Ok(prim) || !Driver)
		return;
	Driver->Write<std::uint8_t>(prim + Offsets::Primitive::Flags, flags);
}

void ClearContact(std::uintptr_t prim)
{
	if (!Globals::Settings::Hitbox_Pass_Through)
		return;
	std::uint8_t flags = 0;
	if (!ReadFlags(prim, flags))
		return;
	WriteFlags(prim, static_cast<std::uint8_t>(flags & ~CollideMask()));
}

std::uint64_t g_expanded_player = 0;
std::uint64_t g_expanded_part = 0;
std::uint64_t g_expanded_model = 0;
std::uint64_t g_expanded_prim = 0;
SDK::Vector3 g_expanded_original{};
float g_expanded_transparency = 0.f;
std::uint8_t g_expanded_flags = 0;
bool g_expanded_flags_valid = false;
bool g_redirect_published = false;

struct Target
{
	std::uint64_t player = 0;
	std::uint64_t part = 0;
	std::uint64_t character = 0;
};
std::mutex g_target_mtx;
Target g_target{};

void SyncRedirect()
{
	const bool want = g_expanded_prim
		&& Globals::Settings::Hitbox_Expander
		&& Globals::Settings::Hitbox_Blood;

	if (want == g_redirect_published)
		return;

	if (want)
		Publish(g_expanded_player, g_expanded_part, g_expanded_model);
	else
		Clear();

	g_redirect_published = want;
}

void Restore()
{
	if (!g_expanded_prim)
	{
		SyncRedirect();
		return;
	}

	if (Driver && Ok(g_expanded_prim) && PlausibleSize(g_expanded_original))
	{
		if (g_expanded_flags_valid)
			WriteFlags(static_cast<std::uintptr_t>(g_expanded_prim), g_expanded_flags);
		Driver->Write<SDK::Vector3>(g_expanded_prim + Offsets::Primitive::Size, g_expanded_original);
	}

	if (Driver && Ok(g_expanded_part))
		Driver->Write<float>(g_expanded_part + Offsets::BasePart::Transparency, g_expanded_transparency);

	g_expanded_player = 0;
	g_expanded_part = 0;
	g_expanded_model = 0;
	g_expanded_prim = 0;
	g_expanded_original = {};
	g_expanded_transparency = 0.f;
	g_expanded_flags = 0;
	g_expanded_flags_valid = false;
	SyncRedirect();
}

void HandTo(std::uint64_t player_addr, std::uint64_t character, const SDK::Vector3& scale)
{
	Restore();

	const std::uintptr_t hrp = ResolvePrimaryPart(static_cast<std::uintptr_t>(character));
	if (!Ok(hrp))
		return;

	const std::uintptr_t prim = PrimitiveOf(hrp);
	if (!Ok(prim) || !Driver)
		return;

	g_expanded_original = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Size);
	if (!PlausibleSize(g_expanded_original))
	{
		g_expanded_original = {};
		return;
	}

	if (!PlausibleSize(scale))
	{
		g_expanded_original = {};
		return;
	}

	g_expanded_transparency = Driver->Read<float>(hrp + Offsets::BasePart::Transparency);
	g_expanded_flags_valid = ReadFlags(prim, g_expanded_flags);

	g_expanded_player = player_addr;
	g_expanded_part = hrp;
	g_expanded_model = character;
	g_expanded_prim = prim;

	Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Size, scale);
	ClearContact(prim);
	Driver->Write<float>(hrp + Offsets::BasePart::Transparency, 1.f);

	SyncRedirect();
}

std::uint64_t NearestToCursor(float& out_dist2)
{
	out_dist2 = FLT_MAX;
	const auto cursor = MouseClient();
	float sw = 0.f, sh = 0.f;
	ScreenSize(sw, sh);

	SDK::Matrix4 vm{};
	if (Globals::VisualEngine.Address)
		vm = Globals::VisualEngine.Get_ViewMatrix();

	const float radius = (std::max)(40.f, Globals::Settings::Hitbox_Size * 6.f);
	const float radius2 = radius * radius;

	const auto snap = Globals::Player_Cache.get();
	if (!snap)
		return 0;

	std::uint64_t best = 0;
	float best_d2 = FLT_MAX;

	for (const SDK::Player& player : *snap)
	{
		if (Blocked(player) || !player.Character.Address)
			continue;

		SDK::Vector3 root{};
		bool have = false;
		if (player.HumanoidRootPart.Address)
		{
			SDK::Part part(player.HumanoidRootPart.Address);
			SDK::Part prim = part.Get_Primitive();
			if (prim.Address)
			{
				root = prim.Get_Position();
				have = true;
			}
		}
		if (!have)
		{
			for (const SDK::CachedPrimitive& slot : player.Cached_Prims)
			{
				if (slot.Address && (slot.Position.x != 0.f || slot.Position.y != 0.f || slot.Position.z != 0.f))
				{
					root = slot.Position;
					have = true;
					break;
				}
			}
		}
		if (!have)
			continue;

		float sx = 0.f, sy = 0.f;
		if (!Project(vm, root, sw, sh, sx, sy))
			continue;

		const float dx = sx - cursor.first;
		const float dy = sy - cursor.second;
		const float d2 = dx * dx + dy * dy;
		if (d2 > radius2)
			continue;
		if (d2 < best_d2)
		{
			best_d2 = d2;
			best = player.Player.Address ? player.Player.Address : player.Character.Address;
		}
	}

	out_dist2 = best_d2;
	return best;
}

std::uint64_t CharacterOf(std::uint64_t player_addr)
{
	const auto snap = Globals::Player_Cache.get();
	if (!snap)
		return 0;
	for (const SDK::Player& player : *snap)
	{
		const std::uint64_t key = player.Player.Address ? player.Player.Address : player.Character.Address;
		if (key == player_addr)
			return player.Character.Address;
	}
	return 0;
}

bool IsBloodName(const std::string& name)
{
	constexpr char needle[] = "blood";
	constexpr std::size_t n = 5;
	for (std::size_t i = 0; i + n <= name.size(); ++i)
	{
		std::size_t k = 0;
		while (k < n && (static_cast<char>(name[i + k] | 0x20) == needle[k]))
			++k;
		if (k == n)
			return true;
	}
	return false;
}

void BloodPass(std::uint64_t /*player*/, std::uint64_t part, std::uint64_t character)
{
	if (!Driver || !Ok(part) || !Ok(character))
		return;

	SDK::Instance ch(character);
	SDK::Instance torso = ch.Find_First_Child(XS("UpperTorso").c_str());
	if (!torso.Address)
		torso = ch.Find_First_Child(XS("Torso").c_str());
	if (!torso.Address)
		torso = SDK::Instance(part);
	if (!torso.Address)
		return;

	SDK::Instance host(part);
	for (SDK::Instance child : host.Children())
	{
		if (!child.Address)
			continue;
		const std::string cls = child.Class();
		const std::string nm = child.Name();
		const bool particle = cls == XS("ParticleEmitter").c_str();
		if (!particle || !IsBloodName(nm))
			continue;
		const std::uint64_t parent = Driver->Read<std::uint64_t>(child.Address + Offsets::Instance::Parent);
		if (parent != torso.Address)
			Driver->Write<std::uint64_t>(child.Address + Offsets::Instance::Parent, torso.Address);
	}
}

void ExpandLoop()
{
	using namespace std::chrono;
	auto last_reapply = steady_clock::now();

	while (true)
	{

		if (!Globals::Settings::Hitbox_Expander)
		{
			Restore();
			std::this_thread::sleep_for(milliseconds(250));
			continue;
		}

		if (!Driver || !Driver->Get_Handle() || !Globals::Datamodel.Address)
		{
			Restore();
			std::this_thread::sleep_for(milliseconds(200));
			continue;
		}

		SyncRedirect();

		float dist2 = 0.f;
		const std::uint64_t target = NearestToCursor(dist2);
		const auto now = steady_clock::now();

		if (!target)
		{
			Restore();
			last_reapply = now;
			std::this_thread::sleep_for(milliseconds(10));
			continue;
		}

		const SDK::Vector3 scale = TargetSize();

		if (target != g_expanded_player)
		{
			const std::uint64_t character = CharacterOf(target);
			if (Ok(character))
				HandTo(target, character, scale);
			last_reapply = now;
		}
		else if (now - last_reapply >= milliseconds(250))
		{
			if (Ok(g_expanded_prim) && PlausibleSize(scale) && Driver)
			{
				Driver->Write<SDK::Vector3>(g_expanded_prim + Offsets::Primitive::Size, scale);
				ClearContact(static_cast<std::uintptr_t>(g_expanded_prim));
			}
			last_reapply = now;
		}

		std::this_thread::sleep_for(milliseconds(10));
	}
}

void BloodLoop()
{
	bool had = false;
	while (true)
	{

		Target target{};
		{
			std::lock_guard<std::mutex> lock(g_target_mtx);
			target = g_target;
		}

		if (!Globals::Settings::Hitbox_Blood || !target.part || !target.player || !target.character)
		{
			had = false;
			std::this_thread::sleep_for(std::chrono::milliseconds(25));
			continue;
		}

		had = true;
		BloodPass(target.player, target.part, target.character);
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
		(void)had;
	}
}

} // namespace

void Publish(std::uint64_t player, std::uint64_t part, std::uint64_t character)
{
	std::lock_guard<std::mutex> lock(g_target_mtx);
	g_target = { player, part, character };
}

void Clear()
{
	std::lock_guard<std::mutex> lock(g_target_mtx);
	g_target = {};
}

void RunService()
{
	std::thread(BloodLoop).detach();
	ExpandLoop();
}

}

#pragma optimize("", on)
