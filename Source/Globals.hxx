#pragma once
#include <memory>
#include <vector>
#include <atomic>
#include <cstring>
#include <mutex>
#include <unordered_set>

#include "Engine/Engine.h"
#include "Core/Features/Cache/Cache.h"
#include "ImGui/imgui.h"

namespace Globals {

	inline SDK::Datamodel Datamodel;
	inline std::uint64_t GameID;
	inline SDK::VisualEngine VisualEngine;
	inline SDK::Player LocalPlayer;
	inline SDK::Players Players;
	inline SDK::Datamodel Workspace;
	inline SDK::Lighting Lighting;
	inline SDK::Renderview Renderview;
	inline SDK::Camera Camera;

	// Atomic snapshot slot — writers store, readers always load a local shared_ptr.
	// Plain shared_ptr assign/copy races were a common idle crash (refcount corruption).
	struct PlayerCacheSlot
	{
		std::atomic<std::shared_ptr<const std::vector<SDK::Player>>> slot{ nullptr };

		PlayerCacheSlot() = default;
		PlayerCacheSlot(const PlayerCacheSlot&) = delete;
		PlayerCacheSlot& operator=(const PlayerCacheSlot&) = delete;

		PlayerCacheSlot& operator=(std::shared_ptr<const std::vector<SDK::Player>> v) noexcept
		{
			slot.store(std::move(v), std::memory_order_release);
			return *this;
		}

		operator std::shared_ptr<const std::vector<SDK::Player>>() const noexcept
		{
			return slot.load(std::memory_order_acquire);
		}

		explicit operator bool() const noexcept
		{
			return static_cast<bool>(slot.load(std::memory_order_acquire));
		}

		std::shared_ptr<const std::vector<SDK::Player>> get() const noexcept
		{
			return slot.load(std::memory_order_acquire);
		}
	};
	inline PlayerCacheSlot Player_Cache;

	inline std::atomic<std::uint64_t> Aim_Target_UserID = 0;

	// Stable non-zero key for playerlist target/whitelist. Prefer real UserID;
	// fall back to Character/Player address with high bit so uid==0 never blocks toggles.
	inline std::uint64_t Entity_Key(const SDK::Player& p)
	{
		if (p.UserID != 0)
			return p.UserID;
		if (p.Character.Address != 0)
			return static_cast<std::uint64_t>(p.Character.Address) | (1ULL << 63);
		if (p.Player.Address != 0)
			return static_cast<std::uint64_t>(p.Player.Address) | (1ULL << 63);
		if (p.HumanoidRootPart.Address != 0)
			return static_cast<std::uint64_t>(p.HumanoidRootPart.Address) | (1ULL << 63);
		return 0;
	}

	inline std::uint64_t Ensure_Entity_Key(SDK::Player& p)
	{
		if (p.UserID == 0)
			p.UserID = Entity_Key(p);
		return p.UserID;
	}
	
	
	inline std::mutex Manual_Target_Mutex;
	inline std::unordered_set<std::uint64_t> Manual_Target_UIDs;

	inline bool Is_Manual_Target(std::uint64_t uid)
	{
		if (uid == 0)
			return false;
		std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
		return Manual_Target_UIDs.find(uid) != Manual_Target_UIDs.end();
	}

	inline bool Is_Manual_Target(const SDK::Player& p)
	{
		return Is_Manual_Target(Entity_Key(p));
	}

	inline bool Has_Manual_Targets()
	{
		std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
		return !Manual_Target_UIDs.empty();
	}

	inline std::vector<std::uint64_t> Manual_Target_List()
	{
		std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
		return std::vector<std::uint64_t>(Manual_Target_UIDs.begin(), Manual_Target_UIDs.end());
	}

	inline void Toggle_Manual_Target(std::uint64_t uid)
	{
		if (uid == 0)
			return;
		std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
		auto it = Manual_Target_UIDs.find(uid);
		if (it == Manual_Target_UIDs.end())
			Manual_Target_UIDs.insert(uid);
		else
			Manual_Target_UIDs.erase(it);
	}

	inline void Toggle_Manual_Target(const SDK::Player& p)
	{
		Toggle_Manual_Target(Entity_Key(p));
	}

	inline void Clear_Manual_Target(std::uint64_t uid)
	{
		if (uid == 0)
			return;
		std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
		Manual_Target_UIDs.erase(uid);
	}

	inline void Clear_Manual_Targets()
	{
		std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
		Manual_Target_UIDs.clear();
	}

	
	inline std::unordered_set<std::uint64_t> Manual_Target_Snapshot()
	{
		std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
		return Manual_Target_UIDs;
	}

	inline void Manual_Target_Replace(std::uint64_t uid)
	{
		std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
		Manual_Target_UIDs.clear();
		if (uid != 0)
			Manual_Target_UIDs.insert(uid);
	}

	inline void Manual_Target_Restore(const std::unordered_set<std::uint64_t>& prev, std::uint64_t exec_uid)
	{
		std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
		if (Manual_Target_UIDs.size() == 1 && Manual_Target_UIDs.count(exec_uid) != 0)
			Manual_Target_UIDs = prev;
		else
			Manual_Target_UIDs.erase(exec_uid);
	}

	
	
	inline std::mutex Whitelist_Mutex;
	inline std::unordered_set<std::uint64_t> Whitelist;

	inline bool Is_Whitelisted(std::uint64_t uid)
	{
		if (uid == 0)
			return false;
		std::lock_guard<std::mutex> lock(Whitelist_Mutex);
		return Whitelist.find(uid) != Whitelist.end();
	}

	inline bool Is_Whitelisted(const SDK::Player& p)
	{
		const std::uint64_t key = Entity_Key(p);
		if (key != 0 && Is_Whitelisted(key))
			return true;
		if (p.UserID != 0 && p.UserID != key && Is_Whitelisted(p.UserID))
			return true;
		return false;
	}

	inline void Set_Whitelisted(std::uint64_t uid, bool whitelisted)
	{
		if (uid == 0)
			return;
		std::lock_guard<std::mutex> lock(Whitelist_Mutex);
		if (whitelisted)
			Whitelist.insert(uid);
		else
			Whitelist.erase(uid);
	}

	inline void Set_Whitelisted(const SDK::Player& p, bool whitelisted)
	{
		const std::uint64_t key = Entity_Key(p);
		if (key != 0)
			Set_Whitelisted(key, whitelisted);
		if (p.UserID != 0 && p.UserID != key)
			Set_Whitelisted(p.UserID, whitelisted);
	}

	inline void Clear_Whitelist()
	{
		std::lock_guard<std::mutex> lock(Whitelist_Mutex);
		Whitelist.clear();
	}

	// Drop target/whitelist/aim sticky entries for players no longer in the snapshot
	// (leave, kick, synthetic-key change on respawn).
	inline void Prune_Absent_Players(const std::vector<SDK::Player>& players)
	{
		std::unordered_set<std::uint64_t> alive;
		alive.reserve(players.size() * 2 + 1);
		for (const auto& p : players)
		{
			const std::uint64_t key = Entity_Key(p);
			if (key != 0)
				alive.insert(key);
			if (p.UserID != 0)
				alive.insert(p.UserID);
		}

		{
			std::lock_guard<std::mutex> lock(Manual_Target_Mutex);
			for (auto it = Manual_Target_UIDs.begin(); it != Manual_Target_UIDs.end(); )
			{
				if (alive.find(*it) == alive.end())
					it = Manual_Target_UIDs.erase(it);
				else
					++it;
			}
		}
		{
			std::lock_guard<std::mutex> lock(Whitelist_Mutex);
			for (auto it = Whitelist.begin(); it != Whitelist.end(); )
			{
				if (alive.find(*it) == alive.end())
					it = Whitelist.erase(it);
				else
					++it;
			}
		}

		const std::uint64_t aim = Aim_Target_UserID.load();
		if (aim != 0 && alive.find(aim) == alive.end())
			Aim_Target_UserID.store(0);
	}

	namespace Settings {

		inline bool Team_Check;
		inline bool Wall_Check = false;
		inline bool KO_Check = true;
		inline bool Grabbed_Check = true;
		inline bool Distance_Limiter = false;
		inline float Limit_Distance = 500.f;
		inline bool Client_Check;
		inline bool NPC_Check = true;
		inline bool Streamproof;
		// Settings popup — when on, every Rage-tab feature is forced off (and UI shows disabled).
		inline bool Safe_Mode = false;
		inline bool Explorer = false;
		inline bool Explorer_Pinned = false;
		inline bool Server_Browser = false;
		inline bool Lua_Executor = false;
		inline bool Hide_Console = true;
		inline bool Show_Keybinds_List = false;
		// Main-menu Spotify theme: "" = None, "live" = follow current track, else a stem under spotify_themes\.
		inline char Spotify_Menu_Theme[128] = "";
		inline bool Show_Features_List = false;
		inline bool Playerlist_Enabled = false;
		inline std::atomic<bool> Noclip_Key_Active = false;
		inline std::atomic<bool> Jump_Key_Active = false;
		inline std::atomic<bool> Freecam_Key_Active = false;
		inline bool Visualize_Watermark = false;
		inline bool Watermark_Show_Ping = false;
		inline float Watermark_X = -1.f; // <0 = top-center until dragged
		inline float Watermark_Y = -1.f;
		inline float Watermark_Color[4] = { 1.f, 1.f, 1.f, 1.f };
		inline char Watermark_Title[64] = "";

		// On-screen Module logo (local assets / cache). Roblox-focused.
		inline bool Logo_Enabled = false;
		inline bool Logo_Spinning = false;
		inline bool Logo_Text_Enabled = false;
		inline char Logo_Text[64] = "/modulewtf";
		inline float Logo_Size = 96.f;
		inline float Logo_X = -1.f; // <0 = default bottom-right
		inline float Logo_Y = -1.f;
		inline float Logo_Opacity = 1.f;
		inline bool Vsync = true;
		inline int Menu_Key = 0x73; // VK_F4 — menu toggle (Insert is always a backup) 
		inline int UI_Theme = 0; // Dark Glass (matches Neverlose menu)
		inline float UI_Accent[4] = { 45.f / 255.f, 196.f / 255.f, 176.f / 255.f, 1.f }; // teal #2DC4B0
		inline float UI_Background[4] = { 10.f / 255.f, 13.f / 255.f, 21.f / 255.f, 1.f };
		inline float UI_Panel[4] = { 19.f / 255.f, 21.f / 255.f, 30.f / 255.f, 1.f };
		inline int Font_Family = 0; // 0 Poppins … 9 Tahoma (external menu)
		inline int UI_Style = 0; // 0 Module, 1 Modern, 2 Fitting, 3 Soft (external menu)
		inline bool Compact_UI = false; 

		
		inline bool MaxFPS_Enabled = false;
		inline int MaxFPS_Value = 240;

		inline bool DisplayFPS_Enabled = false;
		inline float DisplayFPS_Size = 1.f;

		inline int Optimization = 1; // 0=perf, 1=balanced (default), 2=smooth ESP

		inline bool Silent_Aim = false;
		inline int Silent_Aim_Method = 0; // 0=Viewport (default), 1=Raycast
		inline int Silent_Aim_Mode = 0; 
		inline int Silent_Aim_Key_Mode = 2;
		inline int Silent_Aim_Part = 0; // Closest Part
		inline int Silent_Aim_Closest_Points = 4; 
		inline bool Silent_Aim_Fov_Vis = false;
		inline float Silent_Aim_Fov = 75.f;
		inline int Silent_Aim_Key = 0;
		inline int Silent_Aim_Target_Key = 0; 
		inline bool Silent_Aim_Target_Hold = false; 
		inline bool Silent_Aim_Tracer = false;
		inline int Silent_Aim_Tracer_Origin = 1; // 0=Camera, 1=Mouse (default mouse)
		inline bool Silent_Aim_Tracer_Curvy = false;
		inline bool Silent_Aim_Highlight = false; // fade-white highlight on silent lock
		inline bool Silent_Aim_HUD = false; // target card: avatar / health / armor
		inline bool Silent_Aim_No_Spread = true; // always on; UI hidden
		inline float Silent_Aim_Hitchance = 100.f;
		inline bool Silent_Aim_Spread = false;
		inline float Silent_Aim_Spread_X = 1.5f;
		inline float Silent_Aim_Spread_Y = 1.5f; 
		inline bool Silent_Aim_Prediction = false;
		inline float Silent_Aim_Pred_Speed = 1000.f;
		inline float Silent_Aim_Prediction_X = 1.f;
		inline float Silent_Aim_Prediction_Y = 1.f;
		inline float Silent_Aim_Prediction_Z = 1.f;
		inline bool Silent_Aim_Key_Active = false;
		// Wallbang (raycast silent): 0 = engine origin near target, 1 = + position spoof
		inline bool Silent_Aim_Wallbang = false;
		inline int Silent_Aim_Wallbang_Method = 0;

		inline bool Aimbot = false;
		inline int Aimbot_Key = 0;
		inline int Aimbot_Mode = 0;
		inline int Aimbot_Aim_Mode = 0;
		inline int Aimbot_Part = 0;
		inline int Aimbot_Air_Part = 0;
		inline float Aimbot_Mouse_Sensitivity = 1.0f;
		// 0 = Blatant (Speed-driven lock, can still use smoothing), 1 = Smooth
		inline int Aimbot_Mouse_Mode = 0;
		inline int Aimbot_Camera_Mode = 0;
		inline bool Aimbot_Sticky = true;
		inline bool Aimbot_Smooth = false;
		inline int Aimbot_Smooth_Style = 0;
		inline float Aimbot_Smooth_X = 8.f;
		inline float Aimbot_Smooth_Y = 8.f;
		inline float Aimbot_Speed = 100.f;
		inline bool Aimbot_Prediction = false;
		inline float Aimbot_Pred_X = 1.f;
		inline float Aimbot_Pred_Y = 1.f;
		inline float Aimbot_Pred_Z = 1.f;
		inline bool Aimbot_Jump_Prediction = false;
		inline float Aimbot_Jump_Prediction_Value = 10.f;
		inline bool Aimbot_Fall_Prediction = false;
		inline float Aimbot_Fall_Prediction_Value = 10.f;
		inline bool Aimbot_Shake = false;
		inline float Aimbot_Shake_X = 1.f;
		inline float Aimbot_Shake_Y = 1.f;
		inline bool Aimbot_Fov_Vis = false;
		inline bool Aimbot_Fov_Fill = false;
		inline bool Aimbot_Fov_Rainbow = false;
		inline float Aimbot_Fov = 75.f;
		inline bool Aimbot_Fov_Check = true;
		inline bool Aimbot_Use_Fov = false;
		inline bool Aimbot_Team_Check = false;
		inline bool Aimbot_Wall_Check = false;
		inline bool Aimbot_Knock_Check = false;
		inline bool Aimbot_Forcefield_Check = true;
		inline bool Aimbot_Dead_Check = true;
		inline bool Aimbot_Disable_On_Kill = false;
		inline int Aimbot_Priorities = 0;
		inline bool Aimbot_Health_Check = false;
		inline float Aimbot_Min_Health = 0.f;
		inline std::atomic<bool> Aimbot_Key_Active = false;

		inline bool Triggerbot = false;
		inline int Triggerbot_Key = 0;
		inline int Triggerbot_Mode = 0;
		inline float Triggerbot_Delay = 50.f;
		inline float Triggerbot_Cursor_Threshold = 25.f;
		inline bool Triggerbot_NPC_Check = true;
		inline bool Triggerbot_Team_Check = true;
		inline bool Triggerbot_Knocked_Check = true;
		inline bool Triggerbot_Wall_Check = false;
		inline bool Triggerbot_Range_Limit = false;
		inline float Triggerbot_Max_Range = 200.f;
		inline bool Triggerbot_Friend_Check = true;
		inline bool Triggerbot_Knife_Check = true;
		inline bool Triggerbot_Key_Active = false;

		inline bool Hitbox_Expander = false;
		inline bool Hitbox_Visualize = false;
		inline bool Hitbox_Pass_Through = true;
		inline bool Hitbox_Blood = false;
		// 0 = keep on limb, 1 = torso, 2 = closest to cursor
		inline int Hitbox_Blood_Mode = 1;
		inline float Hitbox_Size = 30.f;
		inline bool Hitbox_Team_Check = true;
		inline bool Hitbox_NPC_Check = true;
		inline float Hitbox_Color[4] = { 1.f, 0.35f, 0.35f, 0.95f };

		inline bool AutoShoot_Enabled = false;
		inline int AutoShoot_Key = 0;
		inline int AutoShoot_Mode = 1; 
		inline float AutoShoot_Delay = 50.f; 
		inline std::atomic<bool> AutoShoot_Key_Active = false;

		inline bool Skin_Changer = false;
		inline bool Skin_Bullet_Beams = true;
		inline bool Skin_Input_Active = false;
		inline char Skin_Weapon_Name[16][48] = {}; 

		
		inline bool Rivals_Skin_Changer = true;
		inline bool Rivals_Skin_Reapply = true;
		inline bool Rivals_Skin_Strip = false;
		inline bool Rivals_Skin_Follow = false;
		inline bool Rivals_Skin_Misfit = false;
		inline bool Rivals_Skin_WindowOpen = false;
		inline float Rivals_Skin_WindowX = -1.f;
		inline float Rivals_Skin_WindowY = -1.f;
		inline int Rivals_Skin_WindowKey = 0;
		inline std::string Rivals_Skin_Picks;
		inline std::string Rivals_Skin_Favs;
		inline bool Rivals_Wrap_Enabled = false;
		inline bool Rivals_Wrap_ApplyAll = false;
		inline char Rivals_Wrap_AllName[64]{};
		inline std::string Rivals_Wrap_Picks;
		// Bloxstrike skin changer (Assets.Skins weapon / skin / wear).
		inline bool Bloxstrike_Skin_Changer = false;
		inline int Bloxstrike_Weapon = 0;
		inline int Bloxstrike_Skin = 0;
		inline int Bloxstrike_Wear = 0; 

		inline bool FOV_Enabled = false;
		inline float FOV_Value = 70.f;
		inline int FOV_Key = 0;
		inline int FOV_Key_Mode = 2;

		inline bool Zoom_Enabled = false;
		inline float Zoom_Value = 20.0f;
		inline int Zoom_Key = 0;
		inline int Zoom_Key_Mode = 0; // 0=toggle, 1=hold, 2=always
		inline std::atomic<bool> Zoom_Key_Active = false; 

		
		inline bool Ambient_Enabled = false;
		inline float Ambient_Color[4] = { 1.f, 1.f, 1.f, 1.f };
		inline float Outdoor_Ambient_Color[4] = { 1.f, 1.f, 1.f, 1.f };
		inline float Ambient_Brightness = 1.f;

		inline bool NightMode_Enabled = false;
		inline int NightMode_Key = 0;
		inline int NightMode_Key_Mode = 2;
		inline float NightMode_Level = 1.0f;

		inline bool Disable_Shadows = false;

		inline bool ClockTime_Enabled = false;
		inline float ClockTime_Value = 14.f; 

		inline bool Exposure_Enabled = false;
		inline float Exposure_Value = 0.f; 
		inline bool TickRate_Enabled = false;
		inline float TickRate_Value = 60.f;
		inline int TickRate_Key = 0;
		inline int TickRate_Mode = 2; 

		inline bool AnimationChanger_Enabled = false;		inline int Animation_Preset = 0;
		inline int Animation_Run = 0;
		inline int Animation_Walk = 0;
		inline int Animation_Jump = 0;
		inline int Animation_Fall = 0;
		inline int Animation_Idle1 = 0;
		inline int Animation_Climb = 0;
		inline int Animation_Swim = 0;

		
		inline bool Arsenal_FastFire = false;
		inline bool Arsenal_NoRecoil = false;
		inline bool Arsenal_AllAuto = false;
		inline bool Arsenal_InfiniteAmmo = false;

		
		inline bool CB_NoSpread = false;
		inline float CB_SpreadAmount = 0.f;
		inline bool CB_InfiniteAmmo = false;
		inline int CB_AmmoValue = 999;

		inline bool MM2_MurderCheck = false;
		inline bool MM2_SheriffCheck = false;
		inline bool MM2_TeamESP = false;
		inline bool MM2_Kill = false;
		inline bool MM2_KillAll = false;

		inline bool Orbit_Enabled = false;
		inline int Orbit_Key = 0;
		inline int Orbit_Mode = 0; // 0 hold, 1 toggle
		inline int Orbit_Type = 0; // 0 circle (xz), 1 y-axis circle, 2 random
		inline float Orbit_Radius = 3.f;
		inline float Orbit_Speed = 8.f;
		inline float Orbit_Height = 1.f;
		inline float Orbit_MaxDistance = 0.f; // 0 = unlimited
		inline bool Orbit_Spectate = false;
		inline bool Orbit_Return_To_Origin = false;
		inline std::atomic<bool> Orbit_Key_Active = false;

		inline bool HipHeight_Enabled = false;
		inline float HipHeight_Value = 2.f;

		inline bool InfJump_Enabled = false;
		inline int InfJump_Key = 0;
		inline int InfJump_Mode = 2; 
		inline std::atomic<bool> InfJump_Key_Active = false;

		inline bool Macro_Enabled = false;
		inline int Macro_Key = 0;
		inline int Macro_Mode = 0;          // 0 toggle, 1 hold, 2 always on
		inline int Macro_Perspective = 1;   // 0 first person, 1 third person
		inline float Macro_Delay = 4.f;     // ms per step (0-1000)
		inline std::atomic<bool> Macro_Key_Active = false;

		inline bool RapidFire_Enabled = false;
		inline int RapidFire_Discover_Ms = 250;
		inline float RapidFire_Cooldown = 0.001f; // shot interval (seconds)
		inline int RapidFire_Game = 0; // 0 Auto, 1 Da Hood, 2 Rivals
		inline bool RapidFire_HitboxExp = true;
		inline bool RapidFire_NoSpread = true;
		inline bool RapidFire_FastReload = true;
		inline bool RapidFire_AutoReload = false;
		inline std::uint32_t RapidFire_Value_Offset = 0; // 0 = Offsets::Misc::Value
		inline bool Spotify_Overlay = false;
		inline float Spotify_X = 22.f;
		inline float Spotify_Y = -1.f; // <0 = vertical center until first drag
		inline bool Purchase_Notifier = false;

		inline bool AntiAim_Enabled = false;
		inline int AntiAim_Key = 0;
		inline int AntiAim_Mode = 0; 
		inline std::atomic<bool> AntiAim_Key_Active = false;

		inline bool Desync_Enabled = false;
		inline int Desync_Key = 0;
		inline int Desync_Mode = 0; // 0 hold, 1 toggle, 2 always
		inline bool Desync_Visualizer = true;
		inline float Desync_Visualizer_Color[4] = { 1.f, 0.35f, 0.35f, 1.f };
		inline float Desync_Visualizer_Thickness = 1.5f;
		inline bool Desync_Visualizer_Pulse = true;
		inline std::atomic<bool> Desync_Key_Active = false;

		
		inline bool TpBack_Enabled = false;
		inline int TpBack_Key = 0;
		inline int TpBack_Mode = 0; // 0 toggle (press), 1 hold (refresh while held), 2 always
		inline float TpBack_Y_Offset = 0.f;
		inline bool TpBack_Teleport = false; // off by default — mark only until enabled
		inline bool TpBack_Auto_Clear = true;
		inline bool TpBack_Show_Marker = true;
		inline std::atomic<bool> TpBack_Key_Active = false;

		inline bool VoidHide_Enabled = false;
		inline int VoidHide_Key = 0;
		inline int VoidHide_Mode = 0;
		inline std::atomic<bool> VoidHide_Key_Active = false;

		inline bool VoidSpam_Enabled = false;
		inline int VoidSpam_Key = 0;
		inline int VoidSpam_Mode = 0; // 0 hold, 1 toggle
		inline float VoidSpam_Speed = 25.f;
		inline std::atomic<bool> VoidSpam_Key_Active = false;

		// Aimbot-locked rage feature (UI/config state).
		inline bool RageBot_Enabled = false;
		inline int RageBot_Key = 0;
		inline int RageBot_Mode = 0; // 0 hold, 1 toggle
		inline float RageBot_Click_Interval = 50.f;
		inline float RageBot_Attack_Duration = 300.f;
		inline float RageBot_Target_Height = 0.f;

		inline bool BushHide_Enabled = false;
		inline int BushHide_Key = 0;
		inline int BushHide_Mode = 0; // 0 hold, 1 toggle
		inline float BushHide_Saved_X = 322.4f;
		inline float BushHide_Saved_Y = 35.0f;
		inline float BushHide_Saved_Z = -604.6f;
		inline std::atomic<bool> BushHide_Key_Active = false;

		inline bool TeleportTo_Enabled = false;
		inline int TeleportTo_Key = 0;
		inline int TeleportTo_Mode = 0; // 0 hold, 1 toggle
		inline float TeleportTo_Y_Offset = 3.f;
		inline float TeleportTo_Speed = 55.f; // 1-100 stick follow strength 
		inline std::atomic<bool> TeleportTo_Key_Active = false;

		inline bool FreezePlayer_Enabled = false;
		inline int FreezePlayer_Key = 0;
		inline int FreezePlayer_Mode = 1; // 0 hold, 1 toggle
		inline std::atomic<bool> FreezePlayer_Key_Active = false;

		inline bool Headless_Enabled = false;
		inline bool Head_Transparency_Enabled = false;

		inline bool Korblox_Enabled = false;
		inline bool AntiAFK_Enabled = false;
		inline bool AntiStomp = false;

		inline bool InvSort_Enabled = false;
		inline int InvSort_Key = 0;
		inline int InvSort_Mode = 1; // 0 always, 1 toggle, 2 hold
		inline char InvSort_Slot1[48] = "[Double-Barrel SG]";
		inline char InvSort_Slot2[48] = "[Revolver]";
		inline char InvSort_Slot3[48] = "[TacticalShotgun]";
		inline char InvSort_Slot4[48] = "[Knife]";
		inline char InvSort_Slot5[48] = "None";
		inline char InvSort_Slot6[48] = "None";

		inline bool Notify_Enabled = false;
		inline bool Notify_Hit = false;
		inline bool Notify_Kill = false;
		inline int Notify_Position = 3; // 0 TR, 1 TL, 2 BR, 3 BL
		inline float Notify_Duration = 5.f; 

		inline bool Spinbot_Enabled = false;
		inline int Spinbot_Key = 0;
		inline int Spinbot_Mode = 2; 
		inline float Spinbot_Speed = 0.067f;
		inline std::atomic<bool> Spinbot_Key_Active = false;

		// Call every frame while Safe Mode is on — locks combat + Rage-tab exploits.
		inline void EnforceSafeModeRage()
		{
			if (!Safe_Mode)
				return;

			Silent_Aim = false;
			Silent_Aim_Key_Active = false;
			Aimbot = false;
			Aimbot_Key_Active.store(false);
			Triggerbot = false;
			Triggerbot_Key_Active = false;
			Hitbox_Expander = false;
			AutoShoot_Enabled = false;
			AutoShoot_Key_Active.store(false);
			RapidFire_Enabled = false;

			AntiAim_Enabled = false;
			AntiAim_Key_Active.store(false);
			Desync_Enabled = false;
			Desync_Key_Active.store(false);
			Spinbot_Enabled = false;
			Spinbot_Key_Active.store(false);

			Orbit_Enabled = false;
			Orbit_Key_Active.store(false);
			VoidHide_Enabled = false;
			VoidHide_Key_Active.store(false);
			VoidSpam_Enabled = false;
			VoidSpam_Key_Active.store(false);
			BushHide_Enabled = false;
			BushHide_Key_Active.store(false);
			TeleportTo_Enabled = false;
			TeleportTo_Key_Active.store(false);
			FreezePlayer_Enabled = false;
			FreezePlayer_Key_Active.store(false);
		}

		inline std::atomic<bool> Gravity_Key_Active = false;

		inline bool Noclip_Enabled = false;
		inline int Noclip_Key = 0;
		inline int Noclip_Mode = 2; 

		inline bool NoJumpCooldown_Enabled = false;
		inline bool Jump_Enabled = false;
		inline int Jump_Key = 0;
		inline int Jump_Mode = 2;
		inline float Jump_Value = 100.f;

		inline bool Gravity_Enabled = false;
		inline float Gravity_Value = 196.2f;
		inline int Gravity_Key = 0;
		inline int Gravity_Key_Mode = 2;

		inline bool Freecam_Enabled = false;
		inline int Freecam_Key = 0;
		inline int Freecam_Mode = 0;
		inline float Freecam_Speed = 60.f;
		inline float Freecam_Sensitivity = 0.008f;

		inline bool Skybox_Enabled = false;
		inline int Skybox_Preset = 0;

		inline bool Fly_Enabled = false;
		inline int Fly_Key = 0;
		inline int Fly_Mode = 0; // 0 toggle, 1 hold, 2 always
		inline int Fly_Type = 0; // 0 velocity, 1 position, 2 position+rotation (baseroblox)
		inline float Fly_Speed = 50.f;
		inline std::atomic<bool> Fly_Key_Active = false;

		inline bool WalkSpeed_Enabled = false;
		inline int WalkSpeed_Key = 0;
		inline int WalkSpeed_Mode = 0; // 0 toggle, 1 hold, 2 always
		inline int WalkSpeed_Type = 0; // 0 velocity, 1 humanoid (baseroblox)
		inline float WalkSpeed_Speed = 50.0f;
		inline std::atomic<bool> WalkSpeed_Key_Active = false;

		inline bool Hitsound = false;
		inline int Hitsound_Type = 0;   // 0 among us .. 10 neverlose
		inline int Hitsound_Method = 1; // 0 on damage, 1 on click, 2 on ammo

		inline bool Hit_Tracers = false;
		inline int Hit_Tracers_Method = 1; // 0 on damage, 1 on click, 2 on ammo
		inline float Hit_Tracers_Color[4] = { 0.812f, 0.400f, 0.475f, 1.0f };
		inline float Hit_Tracers_Duration = 1.5f;
		inline bool Hit_Tracers_Curvy = false;

		inline void Reset_Features()
		{
			Team_Check = false;
			Wall_Check = false;
			KO_Check = true;
			Grabbed_Check = true;
			Distance_Limiter = false;
			Limit_Distance = 500.f;
			Client_Check = false;
			NPC_Check = true;
			Streamproof = false;
			Explorer = false;
			Explorer_Pinned = false;
			Server_Browser = false;
			Lua_Executor = false;
			Hide_Console = true;
			Show_Keybinds_List = false;
			Spotify_Menu_Theme[0] = '\0';
			Show_Features_List = false;
			Playerlist_Enabled = false;
			Visualize_Watermark = false;
			Watermark_Show_Ping = false;
			Watermark_X = -1.f;
			Watermark_Y = -1.f;
			Watermark_Color[0] = 1.f;
			Watermark_Color[1] = 1.f;
			Watermark_Color[2] = 1.f;
			Watermark_Color[3] = 1.f;
			strcpy_s(Watermark_Title, "");
			Logo_Enabled = false;
			Logo_Spinning = false;
			Logo_Text_Enabled = false;
			std::memcpy(Logo_Text, "/modulewtf", sizeof("/modulewtf"));
			Logo_Size = 96.f;
			Logo_X = -1.f;
			Logo_Y = -1.f;
			Logo_Opacity = 1.f;
			Vsync = true;
			Menu_Key = 0x73; // VK_F4 
			UI_Theme = 0; // Module
			UI_Accent[0] = 45.f / 255.f; UI_Accent[1] = 196.f / 255.f; UI_Accent[2] = 176.f / 255.f; UI_Accent[3] = 1.f;
			UI_Style = 0;
			UI_Background[0] = 10.f / 255.f; UI_Background[1] = 10.f / 255.f; UI_Background[2] = 12.f / 255.f; UI_Background[3] = 1.f;
			UI_Panel[0] = 18.f / 255.f; UI_Panel[1] = 18.f / 255.f; UI_Panel[2] = 20.f / 255.f; UI_Panel[3] = 1.f;
			Font_Family = 0;
			Compact_UI = false;
			MaxFPS_Enabled = false;
			MaxFPS_Value = 240;
			DisplayFPS_Enabled = false;
			DisplayFPS_Size = 1.f;
			Optimization = 1;

			Silent_Aim = false;
			Silent_Aim_Method = 0;
			Silent_Aim_Mode = 0;
			Silent_Aim_Key_Mode = 2;
			Silent_Aim_Part = 0;
			Silent_Aim_Closest_Points = 4;
			Silent_Aim_Fov_Vis = false;
			Silent_Aim_Fov = 75.f;
			Silent_Aim_Key = 0;
			Silent_Aim_Target_Key = 0;
			Silent_Aim_Target_Hold = false;
            Silent_Aim_Tracer = false;
            Silent_Aim_Tracer_Origin = 1;
            Silent_Aim_Tracer_Curvy = false;
            Silent_Aim_Highlight = false;
            Silent_Aim_HUD = false;
            Silent_Aim_No_Spread = true;
			Silent_Aim_Hitchance = 100.f;
			Silent_Aim_Spread = false;
			Silent_Aim_Spread_X = 1.5f;
			Silent_Aim_Spread_Y = 1.5f;
			Silent_Aim_Prediction = false;
			Silent_Aim_Pred_Speed = 1000.f;
			Silent_Aim_Prediction_X = 1.f;
			Silent_Aim_Prediction_Y = 1.f;
			Silent_Aim_Prediction_Z = 1.f;
			Silent_Aim_Key_Active = false;
			Silent_Aim_Wallbang = false;
			Silent_Aim_Wallbang_Method = 0;

			Aimbot = false;
			Aimbot_Key = 0;
			Aimbot_Mode = 0;
			Aimbot_Key_Active.store(false);
			Aimbot_Aim_Mode = 0;
			Aimbot_Part = 0;
			Aimbot_Air_Part = 0;
			Aimbot_Mouse_Sensitivity = 1.f;
			Aimbot_Mouse_Mode = 0;
			Aimbot_Camera_Mode = 0;
			Aimbot_Sticky = true;
			Aimbot_Smooth = false;
			Aimbot_Smooth_Style = 0;
			Aimbot_Smooth_X = 8.f;
			Aimbot_Smooth_Y = 8.f;
			Aimbot_Speed = 100.f;
			Aimbot_Prediction = false;
			Aimbot_Pred_X = 1.f;
			Aimbot_Pred_Y = 1.f;
			Aimbot_Pred_Z = 1.f;
			Aimbot_Jump_Prediction = false;
			Aimbot_Jump_Prediction_Value = 10.f;
			Aimbot_Fall_Prediction = false;
			Aimbot_Fall_Prediction_Value = 10.f;
			Aimbot_Shake = false;
			Aimbot_Shake_X = 1.f;
			Aimbot_Shake_Y = 1.f;
			Aimbot_Fov_Vis = false;
			Aimbot_Fov_Fill = false;
			Aimbot_Fov_Rainbow = false;
			Aimbot_Fov = 75.f;
			Aimbot_Fov_Check = true;
			Aimbot_Use_Fov = false;
			Aimbot_Team_Check = false;
			Aimbot_Wall_Check = false;
			Aimbot_Knock_Check = false;
			Aimbot_Forcefield_Check = true;
			Aimbot_Dead_Check = true;
			Aimbot_Disable_On_Kill = false;
			Aimbot_Priorities = 0;
			Aimbot_Health_Check = false;
			Aimbot_Min_Health = 0.f;

			Triggerbot = false;
			Triggerbot_Key = 0;
			Triggerbot_Mode = 0;
			Triggerbot_Delay = 50.f;
			Triggerbot_Cursor_Threshold = 25.f;
			Triggerbot_NPC_Check = true;
			Triggerbot_Team_Check = true;
			Triggerbot_Knocked_Check = true;
			Triggerbot_Wall_Check = false;
			Triggerbot_Range_Limit = false;
			Triggerbot_Max_Range = 200.f;
			Triggerbot_Friend_Check = true;
			Triggerbot_Knife_Check = true;
			Triggerbot_Key_Active = false;

			Hitbox_Expander = false;
			Hitbox_Visualize = false;
			Hitbox_Pass_Through = true;
			Hitbox_Blood = false;
			Hitbox_Blood_Mode = 1;
			Hitbox_Size = 30.f;
			Hitbox_Team_Check = true;
			Hitbox_NPC_Check = true;
			Hitbox_Color[0] = 1.f;
			Hitbox_Color[1] = 0.35f;
			Hitbox_Color[2] = 0.35f;
			Hitbox_Color[3] = 0.95f;

			AutoShoot_Enabled = false;
			AutoShoot_Key = 0;
			AutoShoot_Mode = 1;
			AutoShoot_Delay = 50.f;
			AutoShoot_Key_Active.store(false);

			Skin_Changer = false;
			Skin_Bullet_Beams = true;
			for (int i = 0; i < 16; ++i)
				Skin_Weapon_Name[i][0] = '\0';

			Rivals_Skin_Changer = true;
			Rivals_Skin_Reapply = true;
			Rivals_Skin_Strip = false;
			Rivals_Skin_Follow = false;
			Rivals_Skin_Misfit = false;
			Rivals_Skin_WindowOpen = false;
			Rivals_Skin_WindowX = -1.f;
			Rivals_Skin_WindowY = -1.f;
			Rivals_Skin_WindowKey = 0;
			Rivals_Skin_Picks.clear();
			Rivals_Skin_Favs.clear();
			Rivals_Wrap_Enabled = false;
			Rivals_Wrap_ApplyAll = false;
			Rivals_Wrap_AllName[0] = '\0';
			Rivals_Wrap_Picks.clear();
			Bloxstrike_Skin_Changer = false;
			Bloxstrike_Weapon = 0;
			Bloxstrike_Skin = 0;
			Bloxstrike_Wear = 0;

			FOV_Enabled = false;
			FOV_Value = 70.f;
			FOV_Key = 0;
			FOV_Key_Mode = 2;
			Zoom_Enabled = false;
			Zoom_Value = 20.0f;
			Zoom_Key = 0;
			Zoom_Key_Mode = 0;
			Zoom_Key_Active.store(false);
			Ambient_Enabled = false;
			Ambient_Color[0] = Ambient_Color[1] = Ambient_Color[2] = Ambient_Color[3] = 1.f;
			Outdoor_Ambient_Color[0] = Outdoor_Ambient_Color[1] = Outdoor_Ambient_Color[2] = Outdoor_Ambient_Color[3] = 1.f;
			Ambient_Brightness = 1.f;
			NightMode_Enabled = false;
			NightMode_Key = 0;
			NightMode_Key_Mode = 2;
			NightMode_Level = 1.0f;
			Disable_Shadows = false;
			ClockTime_Enabled = false;
			ClockTime_Value = 14.f;
			Gravity_Enabled = false;
			Gravity_Value = 196.2f;
			Gravity_Key = 0;
			Gravity_Key_Mode = 2;
			Exposure_Enabled = false;
			Exposure_Value = 0.f;
			TickRate_Enabled = false;
			TickRate_Value = 60.f;
			TickRate_Key = 0;
			TickRate_Mode = 2;

			AnimationChanger_Enabled = false;
			Animation_Preset = 0;
			Animation_Run = 0;
			Animation_Walk = 0;
			Animation_Jump = 0;
			Animation_Fall = 0;
			Animation_Idle1 = 0;
			Animation_Climb = 0;
			Animation_Swim = 0;

			Arsenal_FastFire = false;
			Arsenal_NoRecoil = false;
			Arsenal_AllAuto = false;
			Arsenal_InfiniteAmmo = false;

			CB_NoSpread = false;
			CB_SpreadAmount = 0.f;
			CB_InfiniteAmmo = false;
			CB_AmmoValue = 999;

			MM2_MurderCheck = false;
			MM2_SheriffCheck = false;
			MM2_TeamESP = false;
			MM2_Kill = false;
			MM2_KillAll = false;

			Orbit_Enabled = false;
			Orbit_Key = 0;
			Orbit_Mode = 0;
			Orbit_Type = 0;
			Orbit_Radius = 3.f;
			Orbit_Speed = 8.f;
			Orbit_Height = 1.f;
			Orbit_MaxDistance = 0.f;
			Orbit_Spectate = false;
			Orbit_Return_To_Origin = false;
			Orbit_Key_Active.store(false);

			HipHeight_Enabled = false;
			HipHeight_Value = 2.f;

			InfJump_Enabled = false;
			InfJump_Key = 0;
			InfJump_Mode = 2;
			InfJump_Key_Active.store(false);

			Macro_Enabled = false;
			Macro_Key = 0;
			Macro_Mode = 0;
			Macro_Perspective = 1;
			Macro_Delay = 4.f;
			Macro_Key_Active.store(false);

			RapidFire_Enabled = false;
			RapidFire_Discover_Ms = 250;
			RapidFire_Cooldown = 0.001f;
			RapidFire_Game = 0;
			RapidFire_HitboxExp = true;
			RapidFire_NoSpread = true;
			RapidFire_FastReload = true;
			RapidFire_AutoReload = false;
			RapidFire_Value_Offset = 0;
			Spotify_Overlay = false;
			Spotify_X = 22.f;
			Spotify_Y = -1.f;
			Purchase_Notifier = false;

			AntiAim_Enabled = false;
			AntiAim_Key = 0;
			AntiAim_Mode = 0;
			AntiAim_Key_Active.store(false);

			Desync_Enabled = false;
			Desync_Key = 0;
			Desync_Mode = 0;
			Desync_Visualizer = true;
			Desync_Visualizer_Color[0] = 1.f; Desync_Visualizer_Color[1] = 0.35f;
			Desync_Visualizer_Color[2] = 0.35f; Desync_Visualizer_Color[3] = 1.f;
			Desync_Visualizer_Thickness = 1.5f;
			Desync_Visualizer_Pulse = true;
			Desync_Key_Active.store(false);

			TpBack_Enabled = false;
			TpBack_Key = 0;
			TpBack_Mode = 0;
			TpBack_Y_Offset = 0.f;
			TpBack_Teleport = false;
			TpBack_Auto_Clear = true;
			TpBack_Show_Marker = true;
			TpBack_Key_Active.store(false);

			VoidHide_Enabled = false;
			VoidHide_Key = 0;
			VoidHide_Mode = 0;
			VoidHide_Key_Active.store(false);

			VoidSpam_Enabled = false;
			VoidSpam_Key = 0;
			VoidSpam_Mode = 0;
			VoidSpam_Speed = 25.f;
			VoidSpam_Key_Active.store(false);

			BushHide_Enabled = false;
			BushHide_Key = 0;
			BushHide_Mode = 0;
			BushHide_Saved_X = 322.4f;
			BushHide_Saved_Y = 35.0f;
			BushHide_Saved_Z = -604.6f;
			BushHide_Key_Active.store(false);

			TeleportTo_Enabled = false;
			TeleportTo_Key = 0;
			TeleportTo_Mode = 0;
			TeleportTo_Y_Offset = 3.f;
			TeleportTo_Speed = 45.f;
			TeleportTo_Key_Active.store(false);

			FreezePlayer_Enabled = false;
			FreezePlayer_Key = 0;
			FreezePlayer_Mode = 1;
			FreezePlayer_Key_Active.store(false);

Headless_Enabled = false;
			Head_Transparency_Enabled = false;

			Korblox_Enabled = false;
			AntiAFK_Enabled = false;
			AntiStomp = false;
			InvSort_Enabled = false;
			InvSort_Key = 0;
			InvSort_Mode = 1;
			{
				auto copy_slot = [](char* dst, const char* src) {
					std::size_t i = 0;
					if (!dst)
						return;
					if (!src)
					{
						dst[0] = '\0';
						return;
					}
					for (; i < 47 && src[i]; ++i)
						dst[i] = src[i];
					dst[i] = '\0';
				};
				copy_slot(InvSort_Slot1, "[Double-Barrel SG]");
				copy_slot(InvSort_Slot2, "[Revolver]");
				copy_slot(InvSort_Slot3, "[TacticalShotgun]");
				copy_slot(InvSort_Slot4, "[Knife]");
				copy_slot(InvSort_Slot5, "None");
				copy_slot(InvSort_Slot6, "None");
			}
			Notify_Enabled = false;
			Notify_Hit = false;
			Notify_Kill = false;
			Notify_Position = 3;
			Notify_Duration = 5.f;

			Spinbot_Enabled = false;
			Spinbot_Key = 0;
			Spinbot_Mode = 2;
			Spinbot_Speed = 0.067f;
			Spinbot_Key_Active.store(false);
			Gravity_Key_Active.store(false);

			Noclip_Enabled = false;
			Noclip_Key = 0;
			Noclip_Mode = 2;

			NoJumpCooldown_Enabled = false;
			Jump_Enabled = false;
			Jump_Key = 0;
			Jump_Mode = 2;
			Jump_Value = 100.f;

			Freecam_Enabled = false;
			Freecam_Key = 0;
			Freecam_Mode = 0;
			Freecam_Speed = 60.f;
			Freecam_Sensitivity = 0.008f;

			Skybox_Enabled = false;
			Skybox_Preset = 0;

			Fly_Enabled = false;
			Fly_Key = 0;
			Fly_Mode = 0;
			Fly_Type = 0;
			Fly_Speed = 50.f;
			Fly_Key_Active.store(false);

			WalkSpeed_Enabled = false;
			WalkSpeed_Key = 0;
			WalkSpeed_Mode = 0;
			WalkSpeed_Type = 0;
			WalkSpeed_Speed = 50.f;
			WalkSpeed_Key_Active.store(false);

			Hitsound = false;
			Hitsound_Type = 0;
			Hitsound_Method = 1;

			Hit_Tracers = false;
			Hit_Tracers_Method = 1;
			Hit_Tracers_Color[0] = 0.812f;
			Hit_Tracers_Color[1] = 0.400f;
			Hit_Tracers_Color[2] = 0.475f;
			Hit_Tracers_Color[3] = 1.f;
			Hit_Tracers_Duration = 1.5f;
			Hit_Tracers_Curvy = false;
		}
	}

namespace Visuals {

			inline bool Enabled = false;
		// Multiplier for ESP text / outline size (Settings → ESP Scale). 1 = 100%.
		inline float Esp_Scale = 1.f;
		// Floating ESP preview beside the menu (off by default).
		inline bool Esp_Preview_Enabled = false;
		// Clarity shell hosts the preview; when true, JewsploitBridge skips the floating dock.
		inline bool Esp_Preview_Embedded = false;
		// When true, pop ESP preview out as a floating tab to the right of the menu.
		inline bool Esp_Preview_Opt_Out = true;
		// Arsenal GLB is the only ESP preview (legacy Current path removed from UI).
		inline int Esp_Preview_Mode = 1;
		inline bool Esp_Preview_Spinning = true;  // always-on auto spin (no hold mode)
		inline bool Esp_Preview_Freeze = false;   // freeze wins over spinning
		inline float Esp_Preview_Spin_Speed = 1.f;
		inline bool Client_Esp = false;
		inline bool Box = false;
		inline bool Box_Fill = false;
		inline bool Box_Fill_Gradient = false;
		inline bool Box_Fill_Gradient_Rotate = false;
		inline float Box_Fill_Transparency = 0.50f;
		inline bool Healthbar = false;
		inline bool Health = false;
		inline bool Name = false;
		inline bool Distance = false;
		inline bool Rig_Type = false;
		inline bool Tool = false;
		inline bool Movement_Status = false;
		inline bool Wall_Check = false;
		inline bool HeadDot = false;
		inline float HeadDot_Color[4] = { 1.f, 1.f, 1.f, 1.f };
		inline bool HeadDot_Fill = true;
		inline bool HeadDot_Outline = false;
		inline float HeadDot_Outline_Color[4] = { 0.f, 0.f, 0.f, 1.f };
		inline float HeadDot_Thickness = 1.6f;
		inline bool Flags = false;
		inline float Flags_Color[4] = { 1.f, 1.f, 1.f, 1.f };
		inline bool Flags_Outline = true;
		inline float Flags_Outline_Color[4] = { 0.f, 0.f, 0.f, 1.f };
		inline bool Flags_Global = false;
		inline bool Flags_Team = true;
		inline float Flags_Team_Color[4] = { 1.f, 1.f, 1.f, 1.f };
		inline bool Flags_Team_Outline = true;
		inline float Flags_Team_Outline_Color[4] = { 0.f, 0.f, 0.f, 1.f };
		inline bool Flags_State = true;
		inline float Flags_State_Color[4] = { 1.f, 1.f, 1.f, 1.f };
		inline bool Flags_State_Outline = true;
		inline float Flags_State_Outline_Color[4] = { 0.f, 0.f, 0.f, 1.f };
		inline bool Flags_Health = true;
		inline float Flags_Health_Color[4] = { 1.f, 1.f, 1.f, 1.f };
		inline bool Flags_Health_Outline = true;
		inline float Flags_Health_Outline_Color[4] = { 0.f, 0.f, 0.f, 1.f };
		inline bool Skeleton = false;
		inline bool Chams = false;
		inline bool ChamsFade = false;
		inline bool Chams_Fill = true;
		inline float Chams_Fill_Transparency = 0.55f;
		inline bool Chams_Outline = true;
		inline bool Chams_Glow = false;
		inline float Chams_Glow_Strength = 1.f;
		// Mesh chams: Chams_Shader 0=ImGui, 1=GPU
		inline int Chams_Shader = 1;
		inline int Chams_Mode = 4;
		inline bool Chams_Occlusion = false;
		inline int Chams_OccludedMode = 0;
		inline int Chams_OutlineStyle = 0;
		inline int Chams_ParsingType = 0; // 0=Memory (fast), 1=API (downloads — laggy)
		inline float Chams_FresnelPower = 2.5f;
		inline float Chams_OutlineFade = 1.8f;
		inline float Chams_HeadScale = 1.0f;
		inline float Chams_ClientHeadScale = 1.0f;

		// In-engine D3D player chams (separate from mesh / world / map chams).
		inline bool Native_Chams = false;
		inline int Native_Chams_Shader = 0;
		inline bool Native_Chams_Walls = true;
		inline bool Native_Chams_Glow = false;
		inline float Native_Chams_Glow_Strength = 1.f;
		// Player-side mirrors of map chams / rtx knobs (world keeps Map_*).
		inline int Native_Chams_Theme = 0; // 0 Default .. 4 Noir
		inline float Native_Chams_Color_Strength = 0.65f;
		inline float Native_Chams_Shine = 0.35f;
		inline float Native_Chams_Fresnel = 1.2f;

		inline bool Sky_Shader_Enabled = false;
		inline int Sky_Shader_Mode = 0;
		inline bool Sky_Shader_Tint = false;
		inline float Sky_Shader_Tint_Color[4] = { 1.f, 1.f, 1.f, 1.f };
		inline bool Sky_Shader_Paused = false;

		// FastCluster material-layer chams (heap scan + local arms/weapons).
		inline bool Engine_Chams = false;
		inline int Engine_Chams_Style = 0;
		inline int Engine_Chams_Mode = 0;
		inline int Engine_Chams_Color_Index = 0;
		inline int Engine_Chams_Queue_Id = 10;
		inline bool Engine_Chams_Weapons = false;
		inline int Engine_Chams_Weapons_Style = 0;
		inline int Engine_Chams_Weapons_Mode = 0;
		inline int Engine_Chams_Weapons_Color_Index = 0;

		// World / map material restyle (FastClusterEntity). World wins when both are on.
		inline bool World_Chams = false;
		inline int World_Chams_Style = 2;   // 0 X-Ray .. 7 Invisible
		inline int World_Chams_Palette = 3; // 0 red .. 6 white
		inline bool Map_Chams = false;
		inline int Map_Chams_Theme = 0; // 0 Default, 1 Cold, 2 Warm, 3 Neon, 4 Noir
		inline float Map_Chams_Color_Strength = 0.65f;
		inline float Map_Chams_Shine = 0.35f;
		inline float Map_Reflection_Strength = 0.55f;
		inline bool Map_Reflect_Sky = true;
		inline bool Map_Reflect_Objects = true;
		inline float Map_RTX_Sharpness = 0.55f;
		inline float Map_RTX_Fresnel = 1.2f;

		inline bool Glow = false;
		inline float Glow_Strength = 15.f;
		inline bool Snapline = false; // ESP tracers
		inline int Snapline_Origin = 0; // 0=Camera, 1=Mouse
		inline bool Snapline_Curvy = false;
		inline bool CircleESP = false;
		inline bool CircleESP_Box = true;
		inline bool Radar = false;
		inline bool Radar_Show_Map = true;
		inline bool Radar_Show_Rings = true;
		inline bool Radar_Show_Names = false;
		inline bool Radar_Show_Distance = false;
		inline bool Radar_Outline = true;
		inline float Radar_Size = 220.f;
		inline float Radar_Range = 250.f; 
		inline float Radar_Marker_Size = 4.f;
		inline int Radar_Player_Style = 1; 

		
		inline bool Trail = false;
		inline int Trail_Key = 0;
		inline int Trail_Mode = 2; 
		inline std::atomic<bool> Trail_Key_Active = false;
		inline float Trail_Duration = 1.6f; 
		inline float Trail_Thickness = 2.5f;
		inline float Trail_Min_Distance = 0.4f; 
		inline bool Trail_Fade = true;
		inline bool Trail_Rainbow = false;
		inline bool Trail_Glow = false;
		
		
		
		
		
		inline int Trail_Follow_Part = 0;

		
		inline bool Weather = false;
		inline int Weather_Mode = 0; 
		inline int Weather_Snow_Count = 400;
		inline float Weather_Snow_Speed = 12.f;
		inline int Weather_Rain_Count = 700;
		inline float Weather_Rain_Speed = 55.f;
		inline float Weather_Rain_Thickness = 1.2f;

		
		inline bool ChinaHat = false; // removed from UI
		inline bool ChinaHat_Rainbow = false;

		
		inline bool Sonar = false;
		inline float Sonar_Range = 50.f;
		inline float Sonar_Thickness = 1.f;

		inline bool Crosshair = false;
		inline int Crosshair_Style = 0; // 0 Cross, 1 Dot, 2 Circle, 3 Cross+Dot, 4 T, 5 Box
		inline float Crosshair_Size = 8.f;
		inline float Crosshair_Gap = 4.f;
		inline float Crosshair_Thickness = 1.5f;
		inline bool Crosshair_Outline = true;

		inline bool ViewAngles = false;
		inline float ViewAngles_Thickness = 1.5f;
		inline float ViewAngles_Length = 12.f;

		inline bool OffscreenArrows = false;
		inline float OffscreenArrows_Radius = 150.f;
		inline float OffscreenArrows_Size = 12.f;
		inline bool OffscreenArrows_Distance = false;

		inline bool Highlight_Enabled = false;
		inline float Highlight_Fill[4] = { 0.333f, 0.667f, 1.f, 1.f };
		inline float Highlight_Outline[4] = { 1.f, 1.f, 1.f, 1.f };
		inline float Highlight_Fill_Transparency = 0.5f;
		inline float Highlight_Outline_Transparency = 0.f;
		inline int Highlight_Depth = 1; // 0 occluded, 1 always on top

		
		inline bool Fog = false;
		inline float Fog_Start = 0.f;
		inline float Fog_End = 1000.f;
		inline bool Fog_Rainbow = false;
		inline float Fog_Rainbow_Speed = 1.f;
		inline bool Fog_Glow = false;
		inline float Fog_Glow_Intensity = 1.f;

		inline float Render_Distance = 3325.0f;

		inline int ChamsFadeSpeed = 2;
		inline int BoxFillSpeed = 2;
		inline int Healthbar_Type = 0;
		inline int Box_Type = 0;
		inline int Box_Fill_Type = 0;
		inline int Name_Type = 1;
		inline int Gap = 2;
		inline int Thickness = 2;

		inline bool AnyPlayerEsp()
		{
			return Box || Box_Fill || Healthbar || Health || Name || Distance ||
				Rig_Type || Tool || Skeleton || Chams || ChinaHat || Sonar ||
				Snapline || CircleESP || ViewAngles || OffscreenArrows;
		}

			inline void Reset_Features()
			{
				Enabled = false;
				Esp_Scale = 1.f;
				Esp_Preview_Enabled = false;
				Esp_Preview_Opt_Out = true;
				Esp_Preview_Mode = 1;
				Esp_Preview_Spinning = true;
				Esp_Preview_Freeze = false;
				Esp_Preview_Spin_Speed = 1.f;
				Client_Esp = false;
				Box = false;
				Box_Fill = false;
				Box_Fill_Gradient = false;
				Box_Fill_Gradient_Rotate = false;
				Box_Fill_Transparency = 0.50f;
				Healthbar = false;
				Health = false;
				Name = false;
				Distance = false;
				Rig_Type = false;
			Tool = false;
			Movement_Status = false;
				Wall_Check = false;
				HeadDot = false;
				HeadDot_Color[0] = 1.f; HeadDot_Color[1] = 1.f; HeadDot_Color[2] = 1.f; HeadDot_Color[3] = 1.f;
				HeadDot_Fill = true;
				HeadDot_Outline = false;
				HeadDot_Thickness = 1.6f;
				Flags = false;
				Flags_Outline = true;
				Flags_Global = false;
				Flags_Team = true;
				Flags_Team_Outline = true;
				Flags_State = true;
				Flags_State_Outline = true;
				Flags_Health = true;
				Flags_Health_Outline = true;
			Skeleton = false;
			Chams = false;
			ChamsFade = false;
			Chams_Fill = true;
			Chams_Fill_Transparency = 0.55f;
			Chams_Outline = true;
			Chams_Glow = false;
			Chams_Glow_Strength = 1.f;
			Chams_Shader = 1;
			Chams_Mode = 4;
			Chams_Occlusion = false;
			Chams_OccludedMode = 0;
			Chams_OutlineStyle = 0;
			Chams_ParsingType = 0;
			Chams_FresnelPower = 2.5f;
			Chams_OutlineFade = 1.8f;
			Chams_HeadScale = 1.0f;
			Chams_ClientHeadScale = 1.0f;
			Native_Chams = false;
			Native_Chams_Shader = 0;
			Native_Chams_Walls = true;
			Native_Chams_Glow = false;
			Native_Chams_Glow_Strength = 1.f;
			Native_Chams_Theme = 0;
			Native_Chams_Color_Strength = 0.65f;
			Native_Chams_Shine = 0.35f;
			Native_Chams_Fresnel = 1.2f;
			Sky_Shader_Enabled = false;
			Sky_Shader_Mode = 0;
			Sky_Shader_Tint = false;
			Sky_Shader_Tint_Color[0] = 1.f;
			Sky_Shader_Tint_Color[1] = 1.f;
			Sky_Shader_Tint_Color[2] = 1.f;
			Sky_Shader_Tint_Color[3] = 1.f;
			Sky_Shader_Paused = false;
			Engine_Chams = false;
			Engine_Chams_Style = 0;
			Engine_Chams_Mode = 0;
			Engine_Chams_Color_Index = 0;
			Engine_Chams_Queue_Id = 10;
			Engine_Chams_Weapons = false;
			Engine_Chams_Weapons_Style = 0;
			Engine_Chams_Weapons_Mode = 0;
			Engine_Chams_Weapons_Color_Index = 0;
			World_Chams = false;
			World_Chams_Style = 2;
			World_Chams_Palette = 3;
			Map_Chams = false;
			Map_Chams_Theme = 0;
			Map_Chams_Color_Strength = 0.65f;
			Map_Chams_Shine = 0.35f;
			Map_Reflection_Strength = 0.55f;
			Map_Reflect_Sky = true;
			Map_Reflect_Objects = true;
			Map_RTX_Sharpness = 0.55f;
			Map_RTX_Fresnel = 1.2f;
			Glow = false;
			Glow_Strength = 15.f;
		Snapline = false;
		Snapline_Origin = 0;
		Snapline_Curvy = false;
		CircleESP = false;
		CircleESP_Box = true;
		Radar = false;
		Radar_Show_Map = true;
		Radar_Show_Rings = true;
		Radar_Show_Names = false;
		Radar_Show_Distance = false;
		Radar_Outline = true;
		Radar_Size = 220.f;
		Radar_Range = 250.f;
		Radar_Marker_Size = 4.f;
		Radar_Player_Style = 1;

		Trail = false;
		Trail_Key = 0;
		Trail_Mode = 2;
		Trail_Key_Active.store(false);
		Trail_Duration = 1.6f;
		Trail_Thickness = 2.5f;
		Trail_Min_Distance = 0.4f;
		Trail_Fade = true;
		Trail_Rainbow = false;
		Trail_Glow = false;
		Trail_Follow_Part = 0;
		Weather = false;
		Weather_Mode = 0;
		Weather_Snow_Count = 400;
		Weather_Snow_Speed = 12.f;
		Weather_Rain_Count = 700;
		Weather_Rain_Speed = 55.f;
		Weather_Rain_Thickness = 1.2f;
		ChinaHat = false;
		ChinaHat_Rainbow = false;
		Sonar = false;
		Sonar_Range = 50.f;
		Sonar_Thickness = 1.f;
		Crosshair = false;
		Crosshair_Style = 0;
		Crosshair_Size = 8.f;
		Crosshair_Gap = 4.f;
		Crosshair_Thickness = 1.5f;
		Crosshair_Outline = true;
		ViewAngles = false;
		ViewAngles_Thickness = 1.5f;
		ViewAngles_Length = 12.f;
		OffscreenArrows = false;
		OffscreenArrows_Radius = 150.f;
		OffscreenArrows_Size = 12.f;
		OffscreenArrows_Distance = false;
		Highlight_Enabled = false;
		Highlight_Fill[0] = 0.333f; Highlight_Fill[1] = 0.667f; Highlight_Fill[2] = 1.f; Highlight_Fill[3] = 1.f;
		Highlight_Outline[0] = 1.f; Highlight_Outline[1] = 1.f; Highlight_Outline[2] = 1.f; Highlight_Outline[3] = 1.f;
		Highlight_Fill_Transparency = 0.5f;
		Highlight_Outline_Transparency = 0.f;
		Highlight_Depth = 1;
		Fog = false;
		Fog_Start = 0.f;
		Fog_End = 1000.f;
		Fog_Rainbow = false;
		Fog_Rainbow_Speed = 1.f;
		Fog_Glow = false;
		Fog_Glow_Intensity = 1.f;

				Render_Distance = 3325.0f;

				ChamsFadeSpeed = 2;
				BoxFillSpeed = 2;
				Healthbar_Type = 0;
				Box_Type = 0;
				Box_Fill_Type = 0;
				Name_Type = 1;
				Gap = 2;
				Thickness = 2;
			}

		namespace Colors {

			inline float Box[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float BoxFill_Top[4] = { 1.0f, 1.0f, 1.0f, 0.50f };
			inline float BoxFill_Bottom[4] = { 0.f, 0.f, 0.f, 0.50f };
			inline float Healthbar[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
			inline float Name[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float Distance[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float Rig_Type[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float Tool[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float Movement_Status[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float Health[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
			inline float Skeleton[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		inline float Glow[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float Snapline[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float CircleESP[4] = { 0.45f, 0.85f, 1.0f, 0.90f };
		inline float Radar[4] = { 1.0f, 0.28f, 0.28f, 1.0f };
		inline float Radar_Team[4] = { 0.35f, 0.65f, 1.0f, 1.0f };
		inline float Radar_Local[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		inline float Radar_Map[4] = { 0.45f, 0.47f, 0.52f, 1.0f };
		inline float Trail[4] = { 0.81f, 0.40f, 0.47f, 0.90f }; 
		inline float Weather_Rain[4] = { 0.63f, 0.82f, 1.0f, 0.90f };
		inline float ChinaHat[4] = { 0.81f, 0.40f, 0.47f, 0.85f }; 
		inline float Sonar[4] = { 1.0f, 1.0f, 1.0f, 0.8f };
		inline float Sonar_Dot[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
		inline float Crosshair[4] = { 1.0f, 1.0f, 1.0f, 0.95f };
		inline float Crosshair_Outline[4] = { 0.0f, 0.0f, 0.0f, 0.9f };
		inline float ViewAngles[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		inline float OffscreenArrows[4] = { 1.0f, 1.0f, 1.0f, 0.95f };
		inline float Fog[4] = { 0.396f, 0.420f, 0.722f, 1.0f };
		inline float Fog_Glow[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float Chams[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float ChamsOutline[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
			inline float ChamsFresnel[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float ChamsOccluded[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
			inline float ChamsOccludedFresnel[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
			inline float Native_Chams[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float Native_Glow[4] = { 1.0f, 0.85f, 0.45f, 1.0f };
			inline float World_Chams[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			inline float Map_Chams[4] = { 0.533333f, 0.752941f, 0.815686f, 1.0f }; // #88c0d0
			inline float Engine_Chams[4] = { 1.0f, 0.25f, 0.35f, 1.0f };
			inline float Engine_Chams_Weapons[4] = { 1.0f, 0.55f, 0.15f, 1.0f };

			inline float Healthbar_Top[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
			inline float Healthbar_Middle[4] = { 1.0f, 1.0f, 0.0f, 1.0f };
			inline float Healthbar_Bottom[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
		}
	}

	namespace BladeBall {
		inline bool AutoParry = false;
		inline bool ClashMode = false;
		inline bool PressF = false;
		inline bool PredictTiming = true;
		inline bool BallEsp = false;
		inline bool DrawParryRange = false;
		inline float ParryDistance = 25.f;
		inline float MinBallSpeed = 8.f;
		inline float ParryTimingMs = 160.f;
		inline float ParryCooldownMs = 45.f;
		inline float ParryRangeColor[4] = { 0.20f, 1.0f, 0.45f, 0.95f };
		inline float BallEspColor[4] = { 1.0f, 0.85f, 0.20f, 0.95f };

		inline void Reset()
		{
			AutoParry = false;
			ClashMode = false;
			PressF = false;
			PredictTiming = true;
			BallEsp = false;
			DrawParryRange = false;
			ParryDistance = 25.f;
			MinBallSpeed = 8.f;
			ParryTimingMs = 160.f;
			ParryCooldownMs = 45.f;
			ParryRangeColor[0] = 0.20f; ParryRangeColor[1] = 1.0f; ParryRangeColor[2] = 0.45f; ParryRangeColor[3] = 0.95f;
			BallEspColor[0] = 1.0f; BallEspColor[1] = 0.85f; BallEspColor[2] = 0.20f; BallEspColor[3] = 0.95f;
		}
	}

	inline bool Player_Targetable(const SDK::Player& Player)
	{
		if (!Player.Character.Address)
			return false;
		
		if (Settings::KO_Check && Player.KO)
			return false;
		if (Settings::Grabbed_Check && Player.Grabbed)
			return false;
		if (Settings::Distance_Limiter && Settings::Limit_Distance > 0.f && Player.Distance > Settings::Limit_Distance)
			return false;
		if (Settings::NPC_Check && (Player.UserID & (1ULL << 63)))
			return false;
		return true;
	}
}
