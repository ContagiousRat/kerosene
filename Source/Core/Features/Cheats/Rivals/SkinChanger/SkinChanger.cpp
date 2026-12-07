#define NOMINMAX
#include "SkinChanger.h"
#include "ModulePaths.h"
#include "Core/Features/Cheats/Rivals/Rivals.h"
#include "SkinRecord.h"
#include "PickText.h"
#include "SkinCodeExtras.h"
#include "WrapPlan.h"
#include "ItemThumbs.h"

#include "Compat/settings.h"
#include "Compat/game.h"
#include "Compat/sdk.h"
#include "Compat/offsets.h"
#include "Compat/memory.h"
#include "Compat/DebugConsole.h"

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <filesystem>
#include <mutex>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <Windows.h>

namespace
{
	using u64 = std::uint64_t;

	// ---- static data ------------------------------------------------------

	struct WeaponCategory { std::string_view weapon; const char* category; };

	constexpr WeaponCategory kWeaponCategories[] = {
		{ "Assault Rifle", "Rifles" }, { "Burst Rifle", "Rifles" }, { "Energy Rifle", "Rifles" },
		{ "Permafrost", "Rifles" }, { "Wildcat", "Rifles" }, { "Distortion", "Rifles" },
		{ "Gunblade", "Rifles" }, { "Paintball Gun", "Rifles" }, { "Flamethrower", "Rifles" },
		{ "Sniper", "Marksman" }, { "Bow", "Marksman" }, { "Crossbow", "Marksman" },
		{ "Shotgun", "Shotguns" }, { "Shorty", "Shotguns" },
		{ "Handgun", "Pistols" }, { "Energy Pistols", "Pistols" }, { "Revolver", "Pistols" },
		{ "Uzi", "Pistols" }, { "Spray", "Pistols" }, { "Flare Gun", "Pistols" },
		{ "Exogun", "Pistols" }, { "Slingshot", "Pistols" }, { "Warper", "Pistols" },
		{ "Daggers", "Pistols" }, { "Glass Cannon", "Pistols" },
		{ "Minigun", "Heavy" }, { "RPG", "Heavy" }, { "Grenade Launcher", "Heavy" },
		{ "Knife", "Melee" }, { "Katana", "Melee" }, { "Fists", "Melee" }, { "Battle Axe", "Melee" },
		{ "Maul", "Melee" }, { "Chainsaw", "Melee" }, { "Scythe", "Melee" }, { "Spear", "Melee" },
		{ "Trowel", "Melee" }, { "Riot Shield", "Melee" },
	};

	const char* const kCategories[] = {
		"Rifles", "Marksman", "Shotguns", "Pistols", "Heavy", "Melee", "Utility" };

	// Which weapon a skin belongs to, for skins whose folder is not named after
	// the weapon.  A skin found in a folder that *is* a weapon's name uses the
	// folder; this table is the fallback.
	struct SkinOwner { std::string_view skin; std::string_view weapon; };

	constexpr SkinOwner kSkinOwners[] = {
		{ "10B Visits", "Assault Rifle" }, { "AK-47", "Assault Rifle" }, { "AKEY-47", "Assault Rifle" },
		{ "Aces", "Daggers" }, { "Advanced Satchel", "Satchel" }, { "Air Horn", "War Horn" },
		{ "Anchor", "Scythe" }, { "Apex Pistols", "Energy Pistols" }, { "Apex Rifle", "Energy Rifle" },
		{ "Aqua Burst", "Burst Rifle" }, { "Arcade Claw", "Grappler" }, { "Arcane Warper", "Warper" },
		{ "Arch Crossbow", "Crossbow" }, { "Arch Katana", "Katana" }, { "Arch Molotov", "Molotov" },
		{ "Arch Uzi", "Uzi" }, { "Augmented Rifle", "Assault Rifle" }, { "Bag o' Money", "Satchel" },
		{ "Balance", "Smoke Grenade" }, { "Balisong", "Knife" }, { "Balloon Axe", "Battle Axe" },
		{ "Balloon Bow", "Bow" }, { "Balloon Launcher", "Grenade Launcher" }, { "Balloon Shorty", "Shorty" },
		{ "Balloon Shotgun", "Shotgun" }, { "Ban Axe", "Battle Axe" }, { "Ban Hammer", "Maul" },
		{ "Banana Flare", "Flare Gun" }, { "Bat Bow", "Bow" }, { "Bat Daggers", "Daggers" },
		{ "Bat Scythe", "Scythe" }, { "Beach Ball", "Smoke Grenade" }, { "Beloved Bow", "Bow" },
		{ "Birthday Candle", "Knife" }, { "Blaster", "Handgun" }, { "Blobsaw", "Chainsaw" },
		{ "Boba Gun", "Paintball Gun" }, { "Boneblade", "Gunblade" }, { "Boneclaw Horn", "War Horn" },
		{ "Boneclaw Revolver", "Revolver" }, { "Boneclaw Rifle", "Assault Rifle" }, { "Boneclaw Spray", "Spray" },
		{ "Boneshot", "Slingshot" }, { "Bounce House", "Jump Pad" }, { "Box of Chocolates", "Medkit" },
		{ "Boxing Gloves", "Fists" }, { "Brain Gun", "Paintball Gun" }, { "Brass Knuckles", "Fists" },
		{ "Briefcase", "Medkit" }, { "Broken Hearts", "Daggers" }, { "Broken Surfboard", "Riot Shield" },
		{ "Broomstick", "Shotgun" }, { "Bubble Distortion", "Distortion" }, { "Bubble Ray", "Freeze Ray" },
		{ "Bubble Shorty", "Shorty" }, { "Bubbler", "Warper" }, { "Bubblethrower", "Flamethrower" },
		{ "Bucket of Candy", "Medkit" }, { "Bug Net", "Scythe" }, { "Bullpup Burst", "Burst Rifle" },
		{ "Buzzsaw", "Chainsaw" }, { "Cactus Shotgun", "Shotgun" }, { "Caladbolg", "Knife" },
		{ "Camera", "Flashbang" }, { "Campfire Crossbow", "Crossbow" }, { "Campfire Sniper", "Sniper" },
		{ "Campfire Spray", "Spray" }, { "Candy Cane", "Knife" }, { "Cannon Shorty", "Shorty" },
		{ "Cerulean Axe", "Battle Axe" }, { "Chancla", "Knife" }, { "Chark Kebab", "Spear" },
		{ "Clown Hammer", "Maul" }, { "Coconut Launcher", "Grenade Launcher" }, { "Coffee", "Molotov" },
		{ "Compound Bow", "Bow" }, { "Cookies", "Daggers" }, { "Cooler", "Freeze Ray" },
		{ "Crab Claws", "Fists" }, { "Crossbone", "Crossbow" }, { "Crude Gunblade", "Gunblade" },
		{ "Cruise Revolver", "Revolver" }, { "Cryo Scythe", "Scythe" }, { "Crystal Daggers", "Daggers" },
		{ "Crystal Katana", "Katana" }, { "Crystal Scythe", "Scythe" }, { "Cuddle Bomb", "Grenade" },
		{ "Cupcake Launcher", "RPG" }, { "Cutlass", "Katana" }, { "Cyber Distortion", "Distortion" },
		{ "Cyber Warpstone", "Warpstone" }, { "DIY Tripmine", "Subspace Tripmine" }, { "Demon Shorty", "Shorty" },
		{ "Demon Uzi", "Uzi" }, { "Desert Eagle", "Revolver" }, { "Dev-in-the-Box", "Subspace Tripmine" },
		{ "Disco Ball", "Flashbang" }, { "Don't Press", "Subspace Tripmine" }, { "Door", "Riot Shield" },
		{ "Dream Bow", "Bow" }, { "Drum Gun", "Assault Rifle" }, { "Ducky Uzi", "Uzi" },
		{ "Dynamite", "Grenade" }, { "Dynamite Gun", "Flare Gun" }, { "Electro Rifle", "Burst Rifle" },
		{ "Electro Uzi", "Uzi" }, { "Electropunk Distortion", "Distortion" }, { "Electropunk Warper", "Warper" },
		{ "Electropunk Warpstone", "Warpstone" }, { "Elf's Gunblade", "Gunblade" }, { "Emoji Cloud", "Smoke Grenade" },
		{ "Energy Shield", "Riot Shield" }, { "Enerkey Pistols", "Energy Pistols" }, { "Enerkey Rifle", "Energy Rifle" },
		{ "Event Horizon", "Sniper" }, { "Evil Trident", "Katana" }, { "Excalibur", "Maul" },
		{ "Exogourd", "Exogun" }, { "Experiment D15", "Distortion" }, { "Experiment W4", "Warper" },
		{ "Extinguisher", "Flamethrower" }, { "Eyeball", "Smoke Grenade" }, { "Eyething Sniper", "Sniper" },
		{ "Festive Buzzsaw", "Chainsaw" }, { "Festive Fists", "Fists" }, { "Fighter Jet", "Minigun" },
		{ "Firework Gun", "Flare Gun" }, { "Firework Launcher", "RPG" }, { "Fishing Rod", "Grappler" },
		{ "Fist", "Fists" }, { "Fists of Hurt", "Fists" }, { "Fizz Bomb", "Grenade" },
		{ "Fork", "Spear" }, { "Frost Warper", "Warper" }, { "Frostbite Bow", "Bow" },
		{ "Frostbite Crossbow", "Crossbow" }, { "Frozen Grenade", "Grenade" }, { "Garden Shovel", "Trowel" },
		{ "Gearnade Launcher", "Grenade Launcher" }, { "Genie Lamp", "Grappler" }, { "Giant Pencil", "Spear" },
		{ "Giant Popsicle", "Maul" }, { "Gingerbread Augmented Rifle", "Assault Rifle" }, { "Gingerbread Handgun", "Handgun" },
		{ "Gingerbread Sniper", "Sniper" }, { "Glitter Warper", "Warper" }, { "Glitterthrower", "Flamethrower" },
		{ "Glorious Assault Rifle", "Assault Rifle" }, { "Glorious Battle Axe", "Battle Axe" }, { "Glorious Bow", "Bow" },
		{ "Glorious Burst Rifle", "Burst Rifle" }, { "Glorious Chainsaw", "Chainsaw" }, { "Glorious Crossbow", "Crossbow" },
		{ "Glorious Daggers", "Daggers" }, { "Glorious Distortion", "Distortion" }, { "Glorious Energy Pistols", "Energy Pistols" },
		{ "Glorious Energy Rifle", "Energy Rifle" }, { "Glorious Exogun", "Exogun" }, { "Glorious Fists", "Fists" },
		{ "Glorious Flamethrower", "Flamethrower" }, { "Glorious Flare Gun", "Flare Gun" }, { "Glorious Flashbang", "Flashbang" },
		{ "Glorious Freeze Ray", "Freeze Ray" }, { "Glorious Grappler", "Grappler" }, { "Glorious Grenade", "Grenade" },
		{ "Glorious Grenade Launcher", "Grenade Launcher" }, { "Glorious Gunblade", "Gunblade" }, { "Glorious Handgun", "Handgun" },
		{ "Glorious Jump Pad", "Jump Pad" }, { "Glorious Katana", "Katana" }, { "Glorious Knife", "Knife" },
		{ "Glorious Maul", "Maul" }, { "Glorious Medkit", "Medkit" }, { "Glorious Minigun", "Minigun" },
		{ "Glorious Molotov", "Molotov" }, { "Glorious Paintball Gun", "Paintball Gun" }, { "Glorious Permafrost", "Permafrost" },
		{ "Glorious RPG", "RPG" }, { "Glorious Revolver", "Revolver" }, { "Glorious Riot Shield", "Riot Shield" },
		{ "Glorious Satchel", "Satchel" }, { "Glorious Scythe", "Scythe" }, { "Glorious Shorty", "Shorty" },
		{ "Glorious Shotgun", "Shotgun" }, { "Glorious Slingshot", "Slingshot" }, { "Glorious Smoke Grenade", "Smoke Grenade" },
		{ "Glorious Sniper", "Sniper" }, { "Glorious Spear", "Spear" }, { "Glorious Spray", "Spray" },
		{ "Glorious Subspace Tripmine", "Subspace Tripmine" }, { "Glorious Trowel", "Trowel" }, { "Glorious Uzi", "Uzi" },
		{ "Glorious War Horn", "War Horn" }, { "Glorious Warper", "Warper" }, { "Glorious Warpstone", "Warpstone" },
		{ "Glorious Wildcat", "Wildcat" }, { "Goalpost", "Slingshot" }, { "Gum Ray", "Freeze Ray" },
		{ "Gumball Handgun", "Handgun" }, { "Gunsaw", "Gunblade" }, { "Hacker Pistols", "Energy Pistols" },
		{ "Hacker Rifle", "Energy Rifle" }, { "Hand Gun", "Handgun" }, { "Handsaws", "Chainsaw" },
		{ "Harp", "Slingshot" }, { "Harpoon Crossbow", "Crossbow" }, { "Hazard Sign", "Subspace Tripmine" },
		{ "Hot Coals", "Molotov" }, { "Hotel Bell", "Warper" }, { "Hourglass", "Smoke Grenade" },
		{ "Hydro Pistols", "Energy Pistols" }, { "Hydro Rifle", "Energy Rifle" }, { "Hyper Gunblade", "Gunblade" },
		{ "Hyper Shotgun", "Shotgun" }, { "Hyper Sniper", "Sniper" }, { "Hyperlaser Guns", "Energy Pistols" },
		{ "Ice Cream", "Medkit" }, { "Ice Maul", "Maul" }, { "Ice Permafrost", "Permafrost" },
		{ "Jack O'Thrower", "Flamethrower" }, { "Jingle Grenade", "Grenade" }, { "Jolly Man", "Jump Pad" },
		{ "Karambit", "Knife" }, { "Ketchup Gun", "Paintball Gun" }, { "Key Bow", "Bow" },
		{ "Key Spray", "Spray" }, { "Keyblade", "Gunblade" }, { "Keylisong", "Knife" },
		{ "Keynade", "Grenade" }, { "Keynais", "Daggers" }, { "Keyper", "Sniper" },
		{ "Keyrambit", "Knife" }, { "Keyshot", "Slingshot" }, { "Keyst Rifle", "Burst Rifle" },
		{ "Keytana", "Katana" }, { "Keythe", "Scythe" }, { "Keythrower", "Flamethrower" },
		{ "Keyttle Axe", "Battle Axe" }, { "Keyvolver", "Revolver" }, { "Keyzi", "Uzi" },
		{ "Kraken Sniper", "Sniper" }, { "Lamethrower", "Flamethrower" }, { "Laptop", "Medkit" },
		{ "Lasergun 3000", "Minigun" }, { "Lasso", "Grappler" }, { "Lava Lamp", "Molotov" },
		{ "Lemonade Gun", "Paintball Gun" }, { "Lifeguard Grappler", "Grappler" }, { "Lifeguard Satchel", "Satchel" },
		{ "Lifeguard Whistle", "War Horn" }, { "Light Fifty", "Sniper" }, { "Lightbulb", "Flashbang" },
		{ "Lightning Bolt", "Katana" }, { "Linked Sword", "Katana" }, { "Lovely Shorty", "Shorty" },
		{ "Lovely Spray", "Spray" }, { "Lucky Horseshoe", "Slingshot" }, { "Machete", "Knife" },
		{ "Magma Distortion", "Distortion" }, { "Mammoth Horn", "War Horn" }, { "Masterpiece", "Riot Shield" },
		{ "Medkitty", "Medkit" }, { "Mega Drill", "Chainsaw" }, { "Megaphone", "War Horn" },
		{ "Midnight Festive Exogun", "Exogun" }, { "Milk & Cookies", "Medkit" }, { "Mimic Axe", "Battle Axe" },
		{ "Money Gun", "Uzi" }, { "Nail Gun", "Spray" }, { "New Year Energy Pistols", "Energy Pistols" },
		{ "New Year Energy Rifle", "Energy Rifle" }, { "New Year Katana", "Katana" }, { "Nordic Axe", "Battle Axe" },
		{ "Not So Shorty", "Shorty" }, { "Notebook Satchel", "Satchel" }, { "Nuke Launcher", "RPG" },
		{ "Paintballoon Gun", "Paintball Gun" }, { "Paintbrush", "Trowel" }, { "Palm Bow", "Bow" },
		{ "Palm Scythe", "Scythe" }, { "Palmshot", "Slingshot" }, { "Paper Planes", "Daggers" },
		{ "Pearl Exogun", "Exogun" }, { "Pearl Rifle", "Assault Rifle" }, { "Pencil", "Knife" },
		{ "Pencil Launcher", "RPG" }, { "Peppergun", "Revolver" }, { "Peppermint Sheriff", "Revolver" },
		{ "Permafrost.rbxm", "Permafrost" }, { "Permasand", "Permafrost" }, { "Phoenix Rifle", "Assault Rifle" },
		{ "Pine Burst", "Burst Rifle" }, { "Pine Spray", "Spray" }, { "Pine Uzi", "Uzi" },
		{ "Pirate Hook", "Fists" }, { "Pixel Burst", "Burst Rifle" }, { "Pixel Crossbow", "Crossbow" },
		{ "Pixel Flamethrower", "Flamethrower" }, { "Pixel Flashbang", "Flashbang" }, { "Pixel Handgun", "Handgun" },
		{ "Pixel Katana", "Katana" }, { "Pixel Minigun", "Minigun" }, { "Pixel Sniper", "Sniper" },
		{ "Pizza Box", "Satchel" }, { "Plasma Distortion", "Distortion" }, { "Plasma Wildcat", "Wildcat" },
		{ "Plastic Flamingo", "Scythe" }, { "Plastic Shovel", "Trowel" }, { "Plunger", "Spear" },
		{ "Pocket Volcano", "Flare Gun" }, { "Pot o' Keys", "Subspace Tripmine" }, { "Potion Satchel", "Satchel" },
		{ "Pumpkin Carver", "Trowel" }, { "Pumpkin Claws", "Fists" }, { "Pumpkin Handgun", "Handgun" },
		{ "Pumpkin Launcher", "RPG" }, { "Pumpkin Minigun", "Minigun" }, { "RPKEY", "RPG" },
		{ "Rainbowthrower", "Flamethrower" }, { "Raven Bow", "Bow" }, { "Ray Gun", "Exogun" },
		{ "Reindeer Slingshot", "Slingshot" }, { "Repulsor", "Exogun" }, { "Riptide Katana", "Katana" },
		{ "Rocket Launcher", "RPG" }, { "Saber", "Katana" }, { "Sakura Scythe", "Scythe" },
		{ "Sand Bullpup Burst", "Burst Rifle" }, { "Sandgun", "Handgun" }, { "Sandwich", "Medkit" },
		{ "Scooper", "Trowel" }, { "Scythe of Death", "Scythe" }, { "Shady Chicken Sandwich", "Jump Pad" },
		{ "Shark Minigun", "Minigun" }, { "Shark Shotgun", "Shotgun" }, { "Shark Tooth", "Knife" },
		{ "Sharkbite", "Gunblade" }, { "Sharksaw", "Chainsaw" }, { "Sheriff", "Revolver" },
		{ "Shining Star", "Flashbang" }, { "Ship In A Bottle", "Molotov" }, { "Shotkey", "Shotgun" },
		{ "Shurikens", "Daggers" }, { "Singularity", "Exogun" }, { "Skull Launcher", "Grenade Launcher" },
		{ "Skullbang", "Flashbang" }, { "Sled", "Riot Shield" }, { "Sleigh Maul", "Maul" },
		{ "Sleighstortion", "Distortion" }, { "Slime Gun", "Paintball Gun" }, { "Snow Shovel", "Trowel" },
		{ "Snowball Gun", "Paintball Gun" }, { "Snowball Launcher", "Grenade Launcher" }, { "Snowblower", "Flamethrower" },
		{ "Snowglobe", "Smoke Grenade" }, { "Snowman Permafrost", "Permafrost" }, { "Sol", "Flashbang" },
		{ "Sol Pistols", "Energy Pistols" }, { "Sol Rifle", "Energy Rifle" }, { "Soul Grenade", "Grenade" },
		{ "Soul Pistols", "Energy Pistols" }, { "Soul Rifle", "Energy Rifle" }, { "Spaceship Launcher", "RPG" },
		{ "Spectral Burst", "Burst Rifle" }, { "Spider Ray", "Freeze Ray" }, { "Spider Web", "Jump Pad" },
		{ "Spray Bottle", "Spray" }, { "Spring", "Subspace Tripmine" }, { "Spy Gloves", "Fists" },
		{ "Squid Launcher", "RPG" }, { "Starfish", "Daggers" }, { "Starforge Maul", "Maul" },
		{ "Starforge Permafrost", "Permafrost" }, { "Stealth Handgun", "Handgun" }, { "Stellar Katana", "Katana" },
		{ "Stick", "Slingshot" }, { "Street Sign", "Battle Axe" }, { "Studio Light", "Spear" },
		{ "Sundae Launcher", "RPG" }, { "Suspicious Gift", "Satchel" }, { "Swashbuckler", "Grenade Launcher" },
		{ "Swordfish", "Katana" }, { "Teleport Disc", "Warpstone" }, { "Temporal Permafrost", "Permafrost" },
		{ "Temporal Ray", "Freeze Ray" }, { "The Shred", "Battle Axe" }, { "Thunderpike", "Spear" },
		{ "Tiki Axe", "Battle Axe" }, { "Toaster", "Daggers" }, { "Tombstone Shield", "Riot Shield" },
		{ "Too Shorty", "Shorty" }, { "Torch", "Molotov" }, { "Towerstone Handgun", "Handgun" },
		{ "Trampoline", "Jump Pad" }, { "Trick or Treat", "Subspace Tripmine" }, { "Trophy Knife", "Knife" },
		{ "Trumpet", "War Horn" }, { "Unstable Warpstone", "Warpstone" }, { "Uranium Launcher", "Grenade Launcher" },
		{ "Vexed Candle", "Molotov" }, { "Vexed Flare Gun", "Flare Gun" }, { "Violin Crossbow", "Crossbow" },
		{ "Void Pistols", "Energy Pistols" }, { "Void Rifle", "Energy Rifle" }, { "Warp Handgun", "Handgun" },
		{ "Warp Juice", "Warpstone" }, { "Warpbone", "Warpstone" }, { "Warpeye", "Warpstone" },
		{ "Warpstar", "Warpstone" }, { "Water Balloon", "Grenade" }, { "Water Uzi", "Uzi" },
		{ "Whoopee Cushion", "Grenade" }, { "Wondergun", "Exogun" }, { "Wrapped Flare Gun", "Flare Gun" },
		{ "Wrapped Freeze Ray", "Freeze Ray" }, { "Wrapped Minigun", "Minigun" }, { "Wrapped Shorty", "Shorty" },
		{ "Wrapped Shotgun", "Shotgun" },
		// Kept in ViewModels.Other (audit 2026-10-25) and missing above, so
		// they never showed under their weapon.
		{ "Shadow Wildcat", "Wildcat" }, { "Mimic Wildcat", "Wildcat" }, { "Towerstone Wildcat", "Wildcat" },
		{ "Towerstone Fists", "Fists" }, { "Spider Crossbow", "Crossbow" }, { "Cursed Daggers", "Daggers" },
	};

	const std::unordered_map<std::string_view, const char*>& CategoryMap()
	{
		static const std::unordered_map<std::string_view, const char*> m = [] {
			std::unordered_map<std::string_view, const char*> out;
			for (const auto& e : kWeaponCategories) out.emplace(e.weapon, e.category);
			return out;
		}();
		return m;
	}

	const std::unordered_map<std::string_view, std::string_view>& OwnerMap()
	{
		static const std::unordered_map<std::string_view, std::string_view> m = [] {
			std::unordered_map<std::string_view, std::string_view> out;
			for (const auto& e : kSkinOwners) out.emplace(e.skin, e.weapon);
			return out;
		}();
		return m;
	}

	// ---- shared state (menu <-> worker) -------------------------------------

	enum class Cmd { Apply, Restore, RestoreAll, Rescan, Dump, Audit, Probe, Respawn, Effects };

	struct Request
	{
		Cmd cmd;
		std::string weapon;
		std::string skin;
	};

	std::mutex g_mx;
	std::deque<Request> g_queue;
	skinchanger::Catalog g_catalog;                     // published copy
	std::vector<skinchanger::AppliedInfo> g_published;  // published copy
	std::string g_status = "waiting for the game";
	bool g_status_ok = false;
	std::unordered_map<std::string, std::string> g_desired;   // weapon -> skin, by name
	bool g_desired_changed = false;
	std::atomic<DWORD> g_ui_seen{ 0 };
	std::string g_held_published;   // the weapon in hand, for the menu
	skinchanger::PickReport g_report;   // published copy
	bool g_catalog_grew = false;        // a scan found weapons or skins it had not seen
	std::vector<skinchanger::PendingCode> g_pending;   // published copy
	// 1 = asked to stop, 2 = the worker has put everything back.
	std::atomic<int> g_quit{ 0 };

	void SetStatus(bool ok, const char* fmt, ...)
	{
		char buf[256];
		va_list ap;
		va_start(ap, fmt);
		vsnprintf(buf, sizeof buf, fmt, ap);
		va_end(ap);
		std::lock_guard<std::mutex> lk(g_mx);
		g_status = buf;
		g_status_ok = ok;
	}

	// ---- instance tree primitives --------------------------------------------
	//
	// Every write to the tree goes through Reparent.  Each children vector is
	// read in one call and validated before anything is written, so a move that
	// cannot finish leaves both parents exactly as they were.

	// The children container is a std::vector<std::shared_ptr<Instance>>:
	// begin at +0, end at Offsets::Instance::ChildrenEnd, capacity right after.
	constexpr u64 kChildrenCap = 0x10;
	const u64 kStride = Offsets::Instance::ChildrenStride;
	constexpr std::size_t kMaxChildren = 4096;

	struct Slot { u64 ptr; u64 ctrl; };
	static_assert(sizeof(Slot) == 0x10, "children slot is a shared_ptr (pointer + control block)");

	struct VecHdr
	{
		u64 start = 0;   // the vector object
		u64 begin = 0, end = 0, cap = 0;
		std::size_t count() const { return (std::size_t)((end - begin) / kStride); }
	};

	bool ReadVec(u64 parent, VecHdr& h)
	{
		if (!parent) return false;
		h.start = memory->read<u64>(parent + Offsets::Instance::ChildrenStart);
		if (!h.start) return false;
		u64 raw[3]{};
		if (memory->read_raw(h.start, raw, sizeof raw) != sizeof raw) return false;
		h.begin = raw[0];
		h.end = memory->read<u64>(h.start + Offsets::Instance::ChildrenEnd);
		h.cap = raw[kChildrenCap / 8];
		if (!h.begin || h.end < h.begin || h.cap < h.end) return false;
		if ((h.end - h.begin) % kStride) return false;
		return h.count() <= kMaxChildren;
	}

	bool ReadSlots(const VecHdr& h, std::vector<Slot>& out)
	{
		out.resize(h.count());
		if (out.empty()) return true;
		const std::size_t bytes = out.size() * sizeof(Slot);
		return memory->read_raw(h.begin, out.data(), bytes) == bytes;
	}

	u64 ParentOf(u64 inst) { return inst ? memory->read<u64>(inst + Offsets::Instance::Parent) : 0; }

	bool Reparent(u64 child, u64 to)
	{
		if (!child || !to) return false;
		const u64 from = ParentOf(child);
		if (!from) return false;
		if (from == to) return true;

		VecHdr a, b;
		std::vector<Slot> slots;
		if (!ReadVec(from, a) || !ReadSlots(a, slots)) return false;
		std::size_t idx = slots.size();
		for (std::size_t i = 0; i < slots.size(); ++i)
			if (slots[i].ptr == child) { idx = i; break; }
		if (idx == slots.size() || !slots[idx].ctrl) return false;
		if (!ReadVec(to, b) || b.end + kStride > b.cap) return false;

		const Slot moving = slots[idx];
		const std::size_t tail = slots.size() - idx - 1;
		if (tail)
			memory->write_raw(a.begin + idx * kStride, slots.data() + idx + 1, tail * sizeof(Slot));
		memory->write<u64>(a.start + Offsets::Instance::ChildrenEnd, a.end - kStride);

		memory->write_raw(b.end, &moving, sizeof moving);
		memory->write<u64>(b.start + Offsets::Instance::ChildrenEnd, b.end + kStride);

		memory->write<u64>(child + Offsets::Instance::Parent, to);
		return true;
	}

	// Exchanges two children of different parents: each takes the other's slot,
	// so neither vector changes size.  The client allocates most children
	// vectors exactly full, which leaves Reparent no room to append into.
	bool SwapSlots(u64 x, u64 y)
	{
		if (!x || !y) return false;
		const u64 px = ParentOf(x), py = ParentOf(y);
		if (!px || !py || px == py) return false;

		VecHdr a, b;
		std::vector<Slot> sa, sb;
		if (!ReadVec(px, a) || !ReadSlots(a, sa) || !ReadVec(py, b) || !ReadSlots(b, sb)) return false;
		std::size_t ix = sa.size(), iy = sb.size();
		for (std::size_t i = 0; i < sa.size(); ++i)
			if (sa[i].ptr == x) { ix = i; break; }
		for (std::size_t i = 0; i < sb.size(); ++i)
			if (sb[i].ptr == y) { iy = i; break; }
		if (ix == sa.size() || iy == sb.size() || !sa[ix].ctrl || !sb[iy].ctrl) return false;

		memory->write_raw(a.begin + ix * kStride, &sb[iy], sizeof(Slot));
		memory->write_raw(b.begin + iy * kStride, &sa[ix], sizeof(Slot));
		memory->write<u64>(x + Offsets::Instance::Parent, py);
		memory->write<u64>(y + Offsets::Instance::Parent, px);
		return true;
	}

	// Exchanges everything two Models hold: the children containers (a
	// shared_ptr to the vector, pointer then control block), every child's
	// Parent, the PrimaryPart (a weak_ptr pair) and the Scale.  Nothing is
	// allocated or resized, and doing it twice puts both back.
	const u64 kPrimaryPart = Offsets::Model::PrimaryPart;
	const u64 kScale = Offsets::Model::Scale;

	bool SwapContents(u64 a, u64 b)
	{
		if (!a || !b || a == b) return false;
		u64 ca[2]{}, cb[2]{};
		if (memory->read_raw(a + Offsets::Instance::ChildrenStart, ca, sizeof ca) != sizeof ca) return false;
		if (memory->read_raw(b + Offsets::Instance::ChildrenStart, cb, sizeof cb) != sizeof cb) return false;
		if (!ca[0] || !cb[0]) return false;
		VecHdr ha, hb;
		std::vector<Slot> sa, sb;
		if (!ReadVec(a, ha) || !ReadSlots(ha, sa) || !ReadVec(b, hb) || !ReadSlots(hb, sb)) return false;

		memory->write_raw(a + Offsets::Instance::ChildrenStart, cb, sizeof cb);
		memory->write_raw(b + Offsets::Instance::ChildrenStart, ca, sizeof ca);
		for (const Slot& s : sb) if (s.ptr) memory->write<u64>(s.ptr + Offsets::Instance::Parent, a);
		for (const Slot& s : sa) if (s.ptr) memory->write<u64>(s.ptr + Offsets::Instance::Parent, b);

		u64 pa[2]{}, pb[2]{};
		if (memory->read_raw(a + kPrimaryPart, pa, sizeof pa) == sizeof pa
			&& memory->read_raw(b + kPrimaryPart, pb, sizeof pb) == sizeof pb)
		{
			memory->write_raw(a + kPrimaryPart, pb, sizeof pb);
			memory->write_raw(b + kPrimaryPart, pa, sizeof pa);
		}
		const float fa = memory->read<float>(a + kScale), fb = memory->read<float>(b + kScale);
		if (fa > 0.f && fb > 0.f)
		{
			memory->write<float>(a + kScale, fb);
			memory->write<float>(b + kScale, fa);
		}
		return true;
	}

	// Instance names are shared, reference-counted strings: the name field
	// holds a pointer to one, and every instance with that name points at the
	// same object.  Exchanging two instances' pointers leaves each string
	// with exactly as many owners as before, so nothing is freed or leaked;
	// copying one would.  Doing it twice puts both back.
	const u64 kNamePtr = Offsets::Instance::NameContainer;

	bool SwapNames(u64 a, u64 b)
	{
		if (!a || !b || a == b) return false;
		const u64 na = memory->read<u64>(a + kNamePtr), nb = memory->read<u64>(b + kNamePtr);
		if (!na || !nb) return false;
		memory->write<u64>(a + kNamePtr, nb);
		memory->write<u64>(b + kNamePtr, na);
		return true;
	}

	// Class names come from the class descriptor; the descriptor is shared by
	// every instance of a class, so the string is read once per class.
	std::unordered_map<u64, std::string> g_class_cache;

	const std::string& ClassOf(u64 inst)
	{
		static const std::string none;
		const u64 desc = memory->read<u64>(inst + Offsets::Instance::ClassDescriptor);
		if (!desc) return none;
		auto it = g_class_cache.find(desc);
		if (it != g_class_cache.end()) return it->second;
		if (g_class_cache.size() > 512) g_class_cache.clear();
		return g_class_cache.emplace(desc, rbx::instance_t(inst).get_class_name()).first->second;
	}

	struct Child { u64 addr; std::string name; };

	// Children of `parent`, optionally only those of class `cls`.
	std::vector<Child> Children(u64 parent, const char* cls = nullptr)
	{
		std::vector<Child> out;
		VecHdr h;
		std::vector<Slot> slots;
		if (!ReadVec(parent, h) || !ReadSlots(h, slots)) return out;
		out.reserve(slots.size());
		for (const Slot& s : slots)
		{
			if (!s.ptr) continue;
			if (cls && ClassOf(s.ptr) != cls) continue;
			std::string n = rbx::instance_t(s.ptr).get_name();
			if (n.empty() || n == "invalid_str") continue;
			out.push_back({ s.ptr, std::move(n) });
		}
		return out;
	}

	// The pieces a weapon is drawn from.  Most weapons group them in Models;
	// some keep MeshParts or Parts directly under the weapon.
	bool IsVisual(const std::string& cls)
	{
		return cls == "Model" || cls == "MeshPart" || cls == "Part" || cls == "UnionOperation";
	}

	std::vector<Child> VisualChildren(u64 parent)
	{
		std::vector<Child> out = Children(parent);
		out.erase(std::remove_if(out.begin(), out.end(),
			[](const Child& c) { return !IsVisual(ClassOf(c.addr)); }), out.end());
		return out;
	}

	u64 FindChild(u64 parent, std::string_view name)
	{
		VecHdr h;
		std::vector<Slot> slots;
		if (!ReadVec(parent, h) || !ReadSlots(h, slots)) return 0;
		for (const Slot& s : slots)
			if (s.ptr && rbx::instance_t(s.ptr).get_name() == name) return s.ptr;
		return 0;
	}

	// ---- asset root ---------------------------------------------------------

	struct Root
	{
		u64 datamodel = 0, player = 0;
		u64 scripts = 0, assets = 0, viewmodels = 0, weapons = 0;
		bool fallback = false;   // StarterPlayerScripts, until PlayerScripts has its copy
		// StarterPlayerScripts once PlayerScripts has its copy: the client never
		// reads it again, so its instances can lend a name (see Donor).
		u64 starter = 0;
		bool valid() const { return viewmodels && weapons; }
	};

	Root Resolve()
	{
		Root r;
		r.datamodel = game::datamodel.address;
		r.player = game::local_player.address;
		if (r.player)
		{
			r.scripts = FindChild(r.player, "PlayerScripts");
			r.assets = FindChild(r.scripts, "Assets");
			if (r.assets && r.datamodel)
				r.starter = FindChild(game::datamodel.find_first_child_by_class("StarterPlayer").address, "StarterPlayerScripts");
		}
		if (!r.assets && r.datamodel)
		{
			// Before PlayerScripts is populated the templates are still in
			// StarterPlayer.StarterPlayerScripts.
			const u64 sp = game::datamodel.find_first_child_by_class("StarterPlayer").address;
			r.scripts = FindChild(sp, "StarterPlayerScripts");
			r.assets = FindChild(r.scripts, "Assets");
			r.fallback = true;
		}
		r.viewmodels = FindChild(r.assets, "ViewModels");
		r.weapons = FindChild(r.viewmodels, "Weapons");
		return r;
	}

	// A few reads that prove the cached chain is the same live tree, so the
	// idle check does not walk the hierarchy every time.
	bool StillValid(const Root& r)
	{
		if (!r.valid()) return false;
		if (r.datamodel != game::datamodel.address || r.player != game::local_player.address) return false;
		if (ParentOf(r.weapons) != r.viewmodels) return false;
		if (ParentOf(r.viewmodels) != r.assets) return false;
		if (ParentOf(r.assets) != r.scripts) return false;
		if (rbx::instance_t(r.viewmodels).get_name() != "ViewModels") return false;
		// The copy the client actually clones from wins once it exists.
		if (r.fallback && r.player && FindChild(FindChild(r.player, "PlayerScripts"), "Assets")) return false;
		return true;
	}

	// ---- worker state ---------------------------------------------------------

	// partner != 0: inst and partner were swapped with SwapSlots (inst from -> to,
	// partner to -> from) and are undone together.
	struct Move { u64 inst, from, to, partner = 0; };

	// A SwapNames exchange: instances a and b, and the name each held before.
	struct NameSwap { u64 a = 0, b = 0, pa = 0, pb = 0; };

	struct Applied
	{
		std::string weapon, skin;
		std::string base;   // the equipped cosmetic the parts went into, empty for Weapons/<weapon>
		std::vector<Move> moves;
		// Content swap (see SwapContents): the template the game clones (a),
		// the skin's template (b), and the children containers each held
		// before, which tell whether the swap is still in place.
		u64 a = 0, b = 0, va = 0, vb = 0;
		// Name swaps (see RedirectName): the per-skin viewmodel code and the
		// shot effects, applied in order.  `code` is set when the code moved.
		std::vector<NameSwap> names;
		bool code = false;
		// The default's code could not follow yet: the pick's module (code_module)
		// is not loaded (see RedirectCode).  The self-check redoes the pick once it is.
		bool code_wait = false;
		u64 code_module = 0;
		// On an owned skin of a weapon whose default runs the folder's code:
		// the pick's code is not loaded yet, and the user is told once it is
		// (then the default can run it, see RedirectCode).
		bool code_prime = false;
		// The definition redirect (animations, sounds, icon) may go on.  It
		// always does now.  It used to be held back for skins with animation
		// effect callbacks (Event Horizon, Shadow Wildcat) while their code was
		// not loaded, which took their sounds and animations away on the
		// default weapon.  The Roblox log shows the only cost of letting them
		// through: the reload callback errors ("missing method
		// PlayReloadStartParticles") when a reload plays, after the gun is
		// built.  The slot is not lost; the lost slot that day was the
		// Cerulean Axe WaitForChild, a different cause.
		bool defs_ok = true;
		// Folders where the pick could not follow: no spare instance in the
		// whole game holds the equipped name to lend (see Donor).
		std::vector<std::string> missed;
	};

	struct Retry { int attempts = 0; DWORD next = 0; };

	struct FolderCache { u64 begin = 0, end = 0; std::vector<std::string> names; };

	Root g_root;
	std::unordered_map<std::string, Applied> g_applied;   // by weapon
	std::unordered_map<std::string, Retry> g_retry;
	// Weapons whose last pick could only have gone on as half a set (the
	// code could not follow): nothing was applied, and it is not retried
	// until the pick, the loadout or the match changes.
	std::unordered_set<std::string> g_unsafe;
	std::unordered_map<u64, FolderCache> g_folders;       // skin folders by address
	std::vector<std::string> g_weapons;
	std::vector<skinchanger::SkinInfo> g_skins;
	std::unordered_map<std::string, std::size_t> g_skin_index;   // name -> g_skins index
	DWORD g_scan_at = 0;

	// weapon -> the cosmetic the game has equipped on it ("" = default), as
	// seen on the held viewmodel.  The game builds the held weapon from that
	// cosmetic's model, so that is the template a pick has to go into.
	std::unordered_map<std::string, std::string> g_equipped;
	u64 g_fp_begin = 0, g_fp_end = 0;

	// weapon -> the definition redirect in place (see SkinRecord.h): `from` is
	// the entry that was pointed at `skin`'s.
	// `partial`: the animations were left out (the pick's code is not running yet).
	struct Override { std::string skin, from; std::vector<skinrecord::Write> writes; DWORD verified_at = 0; bool partial = false; };
	std::unordered_map<std::string, Override> g_over;
	std::unordered_map<std::string, DWORD> g_def_retry;   // weapon -> earliest next attempt

	// Wrap changer.  The client draws a weapon's wrap from the cosmetic
	// library entry named by the item's "Wrap" (WrapController reads
	// Cosmetics[name].WrapGroups), so a picked wrap is shown by swapping the
	// library entries of the equipped wrap and the pick, exactly like a skin's
	// definition redirect (skinrecord::redirect_defs: both tables stay
	// referenced, journaled, undone on unpick/disable/close).  One swap per
	// equipped wrap name: every weapon wearing that wrap shows the pick.
	struct WrapOver { std::string to; std::vector<skinrecord::Write> writes; };
	std::unordered_map<std::string, WrapOver> g_wrap_over;      // equipped wrap -> swap in place
	std::unordered_map<std::string, std::string> g_wrap_desired; // weapon -> wrap (menu side, under g_mx)
	std::unordered_map<std::string, unsigned> g_wrap_seq;        // weapon -> when it was last picked (under g_mx)
	unsigned g_wrap_clock = 0;
	std::vector<std::pair<std::string, std::string>> g_wrap_equipped_pub;   // weapon -> equipped wrap (under g_mx)

	// Skin rarities from the item-info tables, kept in thumbs\rarity.tsv so
	// the cards have them from start-up (under g_mx).
	std::unordered_map<std::string, std::string> g_skin_rarity;

	std::string RarityPath()
	{
		char path[MAX_PATH]{};
		if (!GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH)) return {};
		return rivals_skin_paths::RarityTsv();
	}

	void LoadRarities()
	{
		const std::string p = RarityPath();
		if (p.empty()) return;
		std::ifstream f(p);
		std::string line;
		std::lock_guard<std::mutex> lk(g_mx);
		while (std::getline(f, line))
		{
			const std::size_t tab = line.find('\t');
			if (tab == std::string::npos || tab == 0 || tab + 1 >= line.size()) continue;
			g_skin_rarity.emplace(line.substr(0, tab), line.substr(tab + 1));
		}
	}

	void StoreRarities(std::unordered_map<std::string, std::string> rar)
	{
		std::string text;
		{
			std::lock_guard<std::mutex> lk(g_mx);
			bool changed = false;
			for (auto& kv : rar)
			{
				auto it = g_skin_rarity.find(kv.first);
				if (it != g_skin_rarity.end() && it->second == kv.second) continue;
				g_skin_rarity[kv.first] = std::move(kv.second);
				changed = true;
			}
			if (!changed) return;
			for (const auto& kv : g_skin_rarity)
				if (kv.first.find_first_of("\t\r\n") == std::string::npos && kv.second.find_first_of("\t\r\n") == std::string::npos)
					text += kv.first + '\t' + kv.second + '\n';
		}
		const std::string p = RarityPath();
		if (p.empty()) return;
		const std::string tmp = p + ".tmp";
		{
			std::ofstream f(tmp, std::ios::trunc);
			if (!f) return;
			f << text;
		}
		MoveFileExA(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
	}
	std::unordered_map<std::string, DWORD> g_wrap_retry;        // equipped wrap -> earliest next attempt
	std::vector<skinchanger::WrapRow> g_wrap_rows;              // published copy
	std::atomic<bool> g_wrap_dirty{ false };                    // a pick changed: reconcile now
	std::string g_wrap_status = "Join a match to apply picks. Save a config to keep them.";
	bool g_wrap_status_ok = false;

	// The player's WeaponInventory as last read (see SkinRecord.h), and until
	// when the definition redirects are re-checked often because a loadout
	// changed.
	std::vector<skinrecord::Equip> g_inventory;
	bool g_inventory_ok = false;
	DWORD g_verify_until = 0;

	// Re-reads the list.  The full search for it (a heap pass) runs every
	// 10 s in case the data was replaced, and every 5 s while it is missing.
	bool ReadInventory(bool allow_search)
	{
		static DWORD searched_at = 0;
		const DWORD now = GetTickCount();
		const bool search = allow_search && (int)(now - searched_at) >= (g_inventory_ok ? 10000 : 5000);
		if (search) searched_at = now;
		g_inventory_ok = skinrecord::read_inventory(g_inventory, search);
		return g_inventory_ok;
	}

	// The held viewmodel is Workspace.ViewModels.FirstPerson."<player> - <weapon> - <cosmetic>"
	// (no third part when the default is equipped).  Returns the weapons whose
	// equipped cosmetic changed since it was last seen.
	// The same, from the player's WeaponInventory, which changes as soon as a
	// loadout is edited rather than when the weapon is next held.
	std::vector<std::string> ObserveInventory()
	{
		std::vector<std::string> changed;
		const std::unordered_set<std::string> weapon_set(g_weapons.begin(), g_weapons.end());
		for (const auto& e : g_inventory)
		{
			if (!weapon_set.count(e.weapon)) continue;
			std::string cosmetic = e.skin == e.weapon ? std::string() : e.skin;
			auto it = g_equipped.find(e.weapon);
			if (it != g_equipped.end() && it->second == cosmetic) continue;
			g_equipped[e.weapon] = cosmetic;
			changed.push_back(e.weapon);
			debug::log("skins", "%s has %s equipped (inventory)", e.weapon.c_str(), cosmetic.empty() ? "the default" : cosmetic.c_str());
		}
		if (!changed.empty()) g_verify_until = GetTickCount() + 4000;
		return changed;
	}

	std::vector<std::string> ObserveEquipped()
	{
		std::vector<std::string> changed;
		const u64 fp = FindChild(FindChild(game::workspace.address, "ViewModels"), "FirstPerson");
		VecHdr h;
		if (!ReadVec(fp, h)) return changed;
		if (h.begin == g_fp_begin && h.end == g_fp_end) return changed;
		g_fp_begin = h.begin;
		g_fp_end = h.end;

		const std::unordered_set<std::string> weapon_set(g_weapons.begin(), g_weapons.end());
		for (const auto& c : Children(fp, "Model"))
		{
			const std::size_t a = c.name.find(" - ");
			if (a == std::string::npos) continue;
			const std::size_t b = c.name.find(" - ", a + 3);
			const std::string weapon = c.name.substr(a + 3, b == std::string::npos ? std::string::npos : b - a - 3);
			if (!weapon_set.count(weapon)) continue;
			std::string cosmetic = b == std::string::npos ? std::string() : c.name.substr(b + 3);
			if (cosmetic == weapon) cosmetic.clear();
			auto it = g_equipped.find(weapon);
			if (it != g_equipped.end() && it->second == cosmetic) continue;
			g_equipped[weapon] = cosmetic;
			changed.push_back(weapon);
			debug::log("skins", "%s has %s equipped", weapon.c_str(), cosmetic.empty() ? "the default" : cosmetic.c_str());
		}
		return changed;
	}

	// ---- undo journal ----------------------------------------------------------
	//
	// Everything applied is also written to a file, so an Module that was
	// killed (or closed faster than it could restore) is cleaned up by the
	// next one: on start, a journal from the same Roblox process is undone
	// entry by entry, each only where memory still holds what was written.

	std::string JournalPath()
	{
		char path[MAX_PATH]{};
		if (GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH) == 0) return {};
		return rivals_skin_paths::Journal();
	}

	// The Roblox process, as pid and creation time, so a journal is never
	// applied to a different process that reused the pid.
	std::string ProcessTag()
	{
		const HANDLE h = memory->get_process_handle();
		FILETIME created{}, a{}, b{}, c{};
		if (!h || !GetProcessTimes(h, &created, &a, &b, &c)) return {};
		char buf[64];
		snprintf(buf, sizeof buf, "%lu %lu %lu", GetProcessId(h), created.dwHighDateTime, created.dwLowDateTime);
		return buf;
	}

	void WriteJournal()
	{
		const std::string path = JournalPath();
		if (path.empty()) return;
		{
			std::error_code ec;
			std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
		}
		if (g_applied.empty() && g_over.empty() && g_wrap_over.empty()) { DeleteFileA(path.c_str()); return; }
		FILE* f = nullptr;
		if (fopen_s(&f, path.c_str(), "w") || !f) return;
		fprintf(f, "%s\n", ProcessTag().c_str());
		for (const auto& kv : g_over)
			for (const auto& w : kv.second.writes)
				fprintf(f, "W %llx %llx %llx\n", (unsigned long long)w.slot, (unsigned long long)w.orig, (unsigned long long)w.value);
		// Wrap swaps are the same kind of slot write.
		for (const auto& kv : g_wrap_over)
			for (const auto& w : kv.second.writes)
				fprintf(f, "W %llx %llx %llx\n", (unsigned long long)w.slot, (unsigned long long)w.orig, (unsigned long long)w.value);
		for (const auto& kv : g_applied)
		{
			const Applied& ap = kv.second;
			if (ap.a) fprintf(f, "C %llx %llx %llx %llx\n", (unsigned long long)ap.a, (unsigned long long)ap.b,
				(unsigned long long)ap.va, (unsigned long long)ap.vb);
			for (const NameSwap& n : ap.names)
				fprintf(f, "N %llx %llx %llx %llx\n", (unsigned long long)n.a, (unsigned long long)n.b,
					(unsigned long long)n.pa, (unsigned long long)n.pb);
			// Slot trades (SwapSlots): inst moved from -> to, partner to -> from.
			for (const Move& m : ap.moves)
				if (m.partner)
					fprintf(f, "S %llx %llx %llx %llx\n", (unsigned long long)m.inst, (unsigned long long)m.partner,
						(unsigned long long)m.from, (unsigned long long)m.to);
		}
		fclose(f);
	}

	// Undoes a journal left by an earlier Module in this Roblox process, then
	// removes it.  Lines are undone last-first.
	void UndoJournal()
	{
		const std::string path = JournalPath();
		FILE* f = nullptr;
		if (path.empty() || fopen_s(&f, path.c_str(), "r") || !f) return;
		char line[160];
		std::vector<std::string> lines;
		while (fgets(line, sizeof line, f)) lines.emplace_back(line);
		fclose(f);
		const std::string tag = ProcessTag();
		if (lines.empty() || tag.empty() || lines[0].substr(0, lines[0].find('\n')) != tag)
		{
			DeleteFileA(path.c_str());
			return;
		}
		int undone = 0;
		for (std::size_t i = lines.size(); i-- > 1;)
		{
			char kind = 0;
			unsigned long long p[4]{};
			if (sscanf_s(lines[i].c_str(), "%c %llx %llx %llx %llx", &kind, 1, &p[0], &p[1], &p[2], &p[3]) < 4) continue;
			if (kind == 'W' && memory->read<u64>(p[0]) == p[2]) { memory->write<u64>(p[0], p[1]); ++undone; }
			else if (kind == 'C' && memory->read<u64>(p[0] + Offsets::Instance::ChildrenStart) == p[3]
				&& memory->read<u64>(p[1] + Offsets::Instance::ChildrenStart) == p[2]) { SwapContents(p[0], p[1]); ++undone; }
			else if (kind == 'N' && memory->read<u64>(p[0] + kNamePtr) == p[3]
				&& memory->read<u64>(p[1] + kNamePtr) == p[2]) { SwapNames(p[0], p[1]); ++undone; }
			else if (kind == 'S' && ParentOf(p[0]) == p[3] && ParentOf(p[1]) == p[2] && SwapSlots(p[0], p[1])) ++undone;
		}
		DeleteFileA(path.c_str());
		debug::log("skins", "undid %d changes left by an earlier session", undone);
	}

	void Publish()
	{
		WriteJournal();
		std::vector<skinchanger::AppliedInfo> out;
		out.reserve(g_applied.size() + g_over.size());
		for (const auto& kv : g_applied)
			out.push_back({ kv.second.weapon, kv.second.skin, (int)kv.second.moves.size(),
				(kv.second.code_wait || kv.second.code_prime) && skincode::extras_of(kv.second.skin) != nullptr });
		for (const auto& kv : g_over)
			if (!g_applied.count(kv.first)) out.push_back({ kv.first, kv.second.skin, 0 });
		std::sort(out.begin(), out.end(),
			[](const skinchanger::AppliedInfo& a, const skinchanger::AppliedInfo& b) { return a.weapon < b.weapon; });

		std::unordered_map<std::string, std::string> desired;
		{
			std::lock_guard<std::mutex> lk(g_mx);
			desired = g_desired;
		}
		skinchanger::PickReport rep;
		rep.catalog_ready = g_root.valid() && !g_skins.empty();
		const std::unordered_set<std::string> weapon_set(g_weapons.begin(), g_weapons.end());
		std::vector<std::pair<std::string, std::string>> sorted(desired.begin(), desired.end());
		std::sort(sorted.begin(), sorted.end());
		for (const auto& d : sorted)
		{
			++rep.picked;
			auto ap = g_applied.find(d.first);
			if (ap != g_applied.end() && ap->second.skin == d.second
				&& !ap->second.code_wait && !ap->second.code_prime
				&& g_over.count(d.first) && g_over.at(d.first).skin == d.second)
			{ ++rep.on; continue; }
			if (rep.catalog_ready && (!weapon_set.count(d.first) || !g_skin_index.count(d.second)))
			{
				if (++rep.missing <= 4)
					rep.missing_names += (rep.missing_names.empty() ? "" : ", ") + d.first + ": " + d.second;
				continue;
			}
			++rep.waiting;
		}
		std::lock_guard<std::mutex> lk(g_mx);
		g_published = std::move(out);
		g_report = std::move(rep);
	}

	void PublishCatalog()
	{
		std::lock_guard<std::mutex> lk(g_mx);
		g_catalog.weapons = g_weapons;
		g_catalog.skins = g_skins;
		++g_catalog.version;
	}

	void Scan()
	{
		g_scan_at = GetTickCount();
		std::vector<std::string> weapons;
		std::vector<skinchanger::SkinInfo> skins;

		if (g_root.valid())
		{
			for (auto& c : Children(g_root.weapons))
				if (c.name != "Unobtainable") weapons.push_back(std::move(c.name));
			std::sort(weapons.begin(), weapons.end());

			const std::unordered_set<std::string> weapon_set(weapons.begin(), weapons.end());
			std::unordered_map<u64, FolderCache> seen;

			for (auto& folder : Children(g_root.viewmodels, "Folder"))
			{
				if (folder.name == "Weapons" || folder.name == "WIP" || folder.name == "Unobtainable") continue;

				// A folder whose children vector has not moved since the last
				// scan still holds the same skins; only changed ones are re-read.
				VecHdr h;
				if (!ReadVec(folder.addr, h)) continue;
				FolderCache fc;
				auto it = g_folders.find(folder.addr);
				if (it != g_folders.end() && it->second.begin == h.begin && it->second.end == h.end)
					fc = std::move(it->second);
				else
				{
					fc.begin = h.begin;
					fc.end = h.end;
					for (auto& s : Children(folder.addr)) fc.names.push_back(std::move(s.name));
				}

				for (const std::string& n : fc.names)
				{
					skinchanger::SkinInfo si{ n, folder.name, {} };
					if (weapon_set.count(folder.name)) si.weapon = folder.name;
					else
					{
						auto o = OwnerMap().find(n);
						if (o != OwnerMap().end()) si.weapon = std::string(o->second);
						else
						{
							// Not in the table (a new skin): a name ending in a
							// weapon's name belongs to it, the longest match wins
							// ("Towerstone Fists" -> Fists).
							std::size_t best = 0;
							for (const std::string& w : weapons)
								if (n.size() > w.size() + 1 && w.size() > best
									&& n.compare(n.size() - w.size(), w.size(), w) == 0 && n[n.size() - w.size() - 1] == ' ')
								{
									si.weapon = w;
									best = w.size();
								}
						}
					}
					skins.push_back(std::move(si));
				}
				seen.emplace(folder.addr, std::move(fc));
			}
			g_folders = std::move(seen);
		}

		// One entry per skin name, preferring the copy in the weapon's own
		// folder: Mimic Wildcat sits in both Wildcat and Other, and showed twice.
		std::sort(skins.begin(), skins.end(),
			[](const skinchanger::SkinInfo& a, const skinchanger::SkinInfo& b) {
				if (a.name != b.name) return a.name < b.name;
				return (a.folder == a.weapon) > (b.folder == b.weapon);
			});
		skins.erase(std::unique(skins.begin(), skins.end(),
			[](const skinchanger::SkinInfo& a, const skinchanger::SkinInfo& b) { return a.name == b.name; }), skins.end());

		const bool changed = weapons != g_weapons || skins.size() != g_skins.size()
			|| !std::equal(skins.begin(), skins.end(), g_skins.begin(),
				[](const skinchanger::SkinInfo& a, const skinchanger::SkinInfo& b) {
					return a.name == b.name && a.folder == b.folder; });
		if (!changed) return;

		g_weapons = std::move(weapons);
		g_skins = std::move(skins);
		g_skin_index.clear();
		for (std::size_t i = 0; i < g_skins.size(); ++i)
			g_skin_index.emplace(g_skins[i].name, i);
		g_catalog_grew = true;
		PublishCatalog();
		Publish();
		debug::log("skins", "catalog: %zu weapons, %zu skins", g_weapons.size(), g_skins.size());
	}

	// ---- per-skin code ------------------------------------------------------
	//
	// Some weapons run code of their own per skin:
	// PlayerScripts.Modules.ViewModels.<Base><weapon> (or <weapon>) holds a
	// ModuleScript named after each skin, the default included (BaseDaggers
	// has Daggers, Paper Planes, Broken Hearts, ...).  The client picks it by
	// the equipped cosmetic's name when it builds the held weapon, so a
	// picked skin's model under the equipped skin's code breaks the build
	// (weapon gone, camera locked).  Swapping the two modules' names makes the
	// equipped name find the picked skin's code.

	u64 CodeFolder(const std::string& weapon)
	{
		const u64 vms = FindChild(FindChild(g_root.scripts, "Modules"), "ViewModels");
		const u64 base = FindChild(vms, "Base" + weapon);
		return base ? base : FindChild(vms, weapon);
	}

	// The module named `skin` (the weapon's own name for the default) in the
	// weapon's code folder, or 0 when that skin has none.
	u64 CodeModule(const std::string& weapon, const std::string& skin)
	{
		return FindChild(CodeFolder(weapon), skin);
	}

	// ---- shot effects -----------------------------------------------------------
	//
	// Muzzle flashes, projectiles, thrown utilities, flames, deflect and blip
	// effects are picked per shot from folders under PlayerScripts.Assets,
	// by the equipped cosmetic's name (the weapon's name for the default),
	// with a Default entry where one exists.  Tracers and explosions that
	// differ per skin (KeyBeamTracerEffect, RPKEYExplosionEffect, ...) are
	// chosen by the skin's viewmodel code above.  Read live 2026-10-25, see
	// %APPDATA%\Module\effects_dump.txt.  Left out on purpose because they
	// may carry gameplay: FireHitboxes (damage area), JumpPads, Portals,
	// Vortexes and SpearTightropes (things players touch or stand on).
	constexpr const char* kEffectFolders[] = {
		"Misc/MuzzleFlashes", "Misc/SmokeClouds", "Misc/BurningEffects", "Misc/MolotovExplosionEffects",
		"Misc/FlamethrowerFlames", "Misc/FlamethrowerAirblasts", "Misc/DeflectHitEffects",
		"Misc/DeflectActiveEffects", "Misc/BlipEffects", "Misc/ChainsawParticles", "Misc/WarHornEffects",
		"Projectiles", "Throwables",
	};

	u64 EffectFolder(std::string_view path)
	{
		u64 at = g_root.assets;
		while (at && !path.empty())
		{
			const std::size_t sl = path.find('/');
			at = FindChild(at, path.substr(0, sl));
			path = sl == std::string_view::npos ? std::string_view() : path.substr(sl + 1);
		}
		return at;
	}

	// The default and some skins have no entry of their own to trade names
	// with (Sniper has no MuzzleFlashes/Sniper, and its default code is the
	// Sniper module itself).  The name then comes from an instance in
	// StarterPlayerScripts, which the client copied into PlayerScripts at
	// join and never reads again: the two trade name pointers like any other
	// swap, so nothing is allocated and doing it twice puts both back.
	std::unordered_map<std::string, std::vector<u64>> g_donors;   // name -> instances
	bool g_donors_built = false;

	void IndexDonors(u64 inst, int depth, int& budget)
	{
		if (!inst || depth > 8) return;
		for (const auto& c : Children(inst))
		{
			if (--budget < 0) return;
			g_donors[c.name].push_back(c.addr);
			IndexDonors(c.addr, depth + 1, budget);
		}
	}

	bool DonorInUse(u64 inst)
	{
		for (const auto& kv : g_applied)
			for (const NameSwap& n : kv.second.names)
				if (n.a == inst || n.b == inst) return true;
		return false;
	}

	u64 Donor(const std::string& name, const std::vector<NameSwap>& pending)
	{
		if (!g_root.starter || g_root.fallback) return 0;
		// A new server streams StarterPlayerScripts in over a few seconds, so
		// an index that misses is built again (at most every 3 s).
		static DWORD built_at = 0;
		auto build = [&] {
			g_donors.clear();
			g_donors_built = true;
			built_at = GetTickCount();
			int budget = 60000;
			IndexDonors(g_root.starter, 0, budget);
			debug::log("skins", "%zu donor names indexed", g_donors.size());
		};
		if (!g_donors_built) build();
		auto pick = [&]() -> u64 {
			auto it = g_donors.find(name);
			if (it == g_donors.end()) return 0;
			for (const u64 d : it->second)
			{
				// The index is from when it was built: the instance must still be
				// in StarterPlayerScripts' tree under that name, and not lending
				// its name already.
				if (rbx::instance_t(d).get_name() != name || DonorInUse(d)) continue;
				if (std::any_of(pending.begin(), pending.end(), [&](const NameSwap& n) { return n.a == d || n.b == d; })) continue;
				u64 p = d;
				for (int i = 0; i < 12 && p && p != g_root.starter; ++i) p = ParentOf(p);
				if (p == g_root.starter) return d;
			}
			return 0;
		};
		u64 d = pick();
		if (!d && (int)(GetTickCount() - built_at) >= 3000)
		{
			build();
			d = pick();
		}
		return d;
	}

	bool RecordSwap(u64 a, u64 b, std::vector<NameSwap>& out)
	{
		const u64 pa = memory->read<u64>(a + kNamePtr), pb = memory->read<u64>(b + kNamePtr);
		if (!SwapNames(a, b)) return false;
		out.push_back({ a, b, pa, pb });
		return true;
	}

	// Makes a lookup of `key` (what the game has equipped) under `folder`
	// find `pick`'s entry, by trading name pointers:
	//   both have entries      -> the two trade names;
	//   only `pick` has one    -> it takes `key` from a donor;
	//   only `key` has one     -> it gives its name to a donor, so the lookup
	//                             falls back to Default (only where there is a
	//                             Default to fall back to).
	//
	// A name exists only as long as some instance holds it, and the spares
	// are limited: a skin with no entries of its own (Campfire Sniper) is
	// named by its two templates only, PlayerScripts' (in use) and
	// StarterPlayerScripts' (spare), so one folder can borrow it and the
	// rest keep the equipped look.  Copying the pointer instead would take a
	// reference the string's count does not know about, so it is not done.
	bool RedirectName(u64 folder, const std::string& key, const std::string& pick, bool to_default,
		std::vector<NameSwap>& out, std::vector<std::string>& missed)
	{
		if (!folder || key == pick) return false;
		const u64 k = FindChild(folder, key), p = FindChild(folder, pick);
		if (k && p) return RecordSwap(k, p, out);
		const bool want = p || (k && to_default && FindChild(folder, "Default"));
		if (!want) return false;
		const u64 d = Donor(p ? key : pick, out);
		if (!d)
		{
			missed.push_back(rbx::instance_t(folder).get_name());
			debug::log("skins", "%s: no spare \"%s\" name left to lend, %s keeps its own here",
				missed.back().c_str(), p ? key.c_str() : pick.c_str(), key.c_str());
		}
		return d && RecordSwap(p ? p : k, d, out);
	}

	// A ModuleScript's per-VM state pointer: null until the client first
	// requires it, then the same value for every loaded module (read live
	// 2026-10-25: set on ClientViewModel, Gun and the starting loadout's
	// ViewModels modules, null on skins never equipped).
	constexpr u64 kModuleLoaded = 0x150;

	// Where the folder is named after the weapon and holds no module of that
	// name (Sniper, Energy Rifle, Assault Rifle, Flamethrower, Gunblade, ...),
	// the folder module itself is the default's code, and the client's lookup
	// of the weapon's name meets the folder before anything inside it: a
	// child given the weapon's name by a donor never runs (16:44 test).  The
	// folder and the picked module trade names instead.  The picked module
	// finds its parent class by path (ViewModels.<weapon>) the first time it
	// loads, which fails while the folder holds the pick's name, so the trade
	// waits until the client has loaded the pick (`wait` is set meanwhile).
	bool IsDefaultCodeFolder(u64 folder, const std::string& weapon, const std::string& key)
	{
		return folder && key == weapon && rbx::instance_t(folder).get_name() == weapon && !FindChild(folder, key);
	}

	// The picked module (Keyper) finds its parent class by the path
	// ViewModels.<weapon> the first time it loads, so the folder keeps the
	// weapon's name until the game has loaded the pick; then the two trade
	// names.  Confirmed in game 2026-10-25 18:29 (Keyper's trail on the
	// default Sniper).  The game loads a skin's code only when a build looks
	// it up, which a default never does, so the first load needs an owned
	// skin of the weapon equipped once with the pick on (its name is lent to
	// the pick, as for any equipped skin).  `wait` is set until then.
	// Placing the pick ahead of the folder under the weapon's name does not
	// work: the client's recursive search checks a level before going
	// deeper, so the folder always wins (18:34 test, nothing loaded).
	bool RedirectCode(u64 folder, const std::string& weapon, const std::string& key, const std::string& pick,
		std::vector<NameSwap>& out, std::vector<std::string>& missed, bool& wait)
	{
		wait = false;
		if (!folder || key == pick) return false;
		if (!IsDefaultCodeFolder(folder, weapon, key))
		{
			// The equipped skin has code and the pick has none (Cerulean Axe ->
			// Keyttle Axe): the real pick would run the weapon's default code,
			// the folder module, which the client falls back to when no module
			// has the equipped name.  So the equipped skin's module lends its
			// name to a donor and takes the pick's.  Left as it was, Cerulean
			// Axe's code waits forever for its Gem part on Keyttle's model and
			// the Battle Axe never builds (Roblox log 19:32, slot gone).  The
			// lookup then misses exactly as it does for the real pick, so
			// whatever the client falls back to is what the pick runs, in a
			// Base<weapon> folder too.  Only for an owned equipped skin: the
			// default's own module (Spear, Warpstone) keeps running a pick
			// without code, as it always did.
			const u64 k = FindChild(folder, key), p = FindChild(folder, pick);
			if (k && !p && key != weapon)
			{
				const u64 d = Donor(pick, out);
				if (!d)
				{
					missed.push_back(rbx::instance_t(folder).get_name());
					debug::log("skins", "%s: no spare \"%s\" name left to lend, %s keeps its own code",
						missed.back().c_str(), pick.c_str(), key.c_str());
					return false;
				}
				return RecordSwap(k, d, out);
			}
			return RedirectName(folder, key, pick, false, out, missed);
		}
		const u64 p = FindChild(folder, pick);
		if (!p) return false;
		if (!memory->read<u64>(p + kModuleLoaded))
		{
			wait = true;
			debug::log("skins", "%s code is not loaded by the game yet; the default %s keeps its own code until it is",
				pick.c_str(), weapon.c_str());
			return false;
		}
		return RecordSwap(folder, p, out);
	}

	// Can `weapon`'s default code build `skin`'s model?  The default code
	// finds its parts by name (ItemVisual.<part>, and children such as
	// Body.Gem), so every named part of the default model, two levels deep,
	// must exist in the skin's.  Keyper has the Sniper's Magazine, Bullet,
	// Bolt and Body and builds fine; Milk & Cookies has Milk, Cookie1,
	// Cookie2 and Plate where the Medkit code expects its own parts, and
	// the model ended up around the camera (19:57 test).
	// Sub-parts a default's code waits for by name (WaitForChild never
	// returns, so the weapon never finishes building: slot gone, camera
	// locked).  Seen in the Roblox log: BaseFlareGun waits for
	// ItemVisual.Shell, which Pocket Volcano does not have (16:32 test).
	bool MissingNeededPart(const std::string& weapon, u64 base, u64 pick)
	{
		struct Need { std::string_view weapon, parent, child; };
		static const Need kNeeds[] = { { "Flare Gun", "ItemVisual", "Shell" } };
		for (const Need& n : kNeeds)
			if (n.weapon == weapon)
			{
				const std::string parent(n.parent), child(n.child);
				if (FindChild(FindChild(base, parent), child) && !FindChild(FindChild(pick, parent), child)) return true;
			}
		return false;
	}

	// The same check from the templates' names (the default and the pick as
	// the game holds them; while a pick is on, its applied parts).
	bool MissingNeededPart(const std::string& weapon, const std::string& skin)
	{
		auto si = g_skin_index.find(skin);
		if (si == g_skin_index.end()) return false;
		u64 base = FindChild(g_root.weapons, weapon);
		u64 pick = FindChild(FindChild(g_root.viewmodels, g_skins[si->second].folder), skin);
		if (auto ap = g_applied.find(weapon); ap != g_applied.end() && ap->second.skin == skin && ap->second.a
			&& memory->read<u64>(ap->second.a + Offsets::Instance::ChildrenStart) == ap->second.vb)
		{
			base = ap->second.b;
			pick = ap->second.a;
		}
		return base && pick && MissingNeededPart(weapon, base, pick);
	}

	bool ModelFits(const std::string& weapon, const std::string& skin)
	{
		auto si = g_skin_index.find(skin);
		if (si == g_skin_index.end()) return false;
		u64 base = FindChild(g_root.weapons, weapon);
		u64 pick = FindChild(FindChild(g_root.viewmodels, g_skins[si->second].folder), skin);
		// While the pick is on, the two templates hold each other's parts:
		// compare the parts, not the templates, or the check flips once the
		// swap is in and takes the pick off again (Arch Katana re-applied 138
		// times in a few seconds, 23:20 log).
		if (auto ap = g_applied.find(weapon); ap != g_applied.end() && ap->second.skin == skin && ap->second.a
			&& memory->read<u64>(ap->second.a + Offsets::Instance::ChildrenStart) == ap->second.vb)
		{
			base = ap->second.b;
			pick = ap->second.a;
		}
		if (!base || !pick) return false;
		auto named = [](const std::string& n) { return n != "MeshPart" && n != "Primary" && n != "Part" && n != "_charm_attachment_model"; };
		// Only the top-level parts count: those are what the default code
		// places (Medkit's MedkitTop, the Tripmine's Star, the Grappler's
		// Hook).  A missing sub-part (Fists' _fake.LeftArmWrapped, the
		// Minigun's Body._ammo_belt) applied fine before the 8:01 PM build,
		// so it no longer blocks the pick.
		// Only weapons where that was seen to break count: the Medkit code
		// placing MedkitTop/Bandages on Milk & Cookies (19:57 test).  Others
		// with different parts (Arch Molotov, the Tripmine and Grappler skins)
		// applied on the default before the 8:01 PM build without trouble, by
		// the user's account, so they are not held back on a guess.
		static const std::unordered_set<std::string_view> kMissingPartsBreak = { "Medkit" };
		if (kMissingPartsBreak.count(weapon))
			for (const auto& top : Children(base))
				if (named(top.name) && !FindChild(pick, top.name)) return false;
		// Sub-parts a default's code waits for by name (WaitForChild never
		// returns, so the weapon never finishes building: slot gone, camera
		// locked).  Seen in the Roblox log: BaseFlareGun waits for
		// ItemVisual.Shell, which Pocket Volcano does not have (16:32 test).
		if (MissingNeededPart(weapon, base, pick)) return false;
		// Parts only the skin has are usually built and placed like the rest
		// (Fist's Food, the claws, Arch Katana's wings applied fine before),
		// but some skins' extra parts are driven by their own code.  Tested in
		// game: Keynade's 18 Hex shards fill the screen on the default Grenade
		// code (10:51 PM video).  Skins found to do that are listed here.
		static const std::unordered_set<std::string_view> kExtrasNeedCode = { "Keynade" };
		return !kExtrasNeedCode.count(skin);
	}

	// The menu's "needs the owned-skin step" list (see PendingCode): picks on
	// a weapon whose default runs the folder's code, with their own module
	// not loaded in this server yet, or loaded while an owned skin is still
	// equipped.  Read from the live tree, so it follows the server.
	void RefreshPending()
	{
		std::vector<std::pair<std::string, std::string>> picks;
		{
			std::lock_guard<std::mutex> lk(g_mx);
			picks.assign(g_desired.begin(), g_desired.end());
		}
		std::sort(picks.begin(), picks.end());
		std::vector<skinchanger::PendingCode> out;
		if (g_root.valid() && !g_root.fallback)
			for (const auto& [weapon, skin] : picks)
			{
				auto ap = g_applied.find(weapon);
				const bool mine = ap != g_applied.end() && ap->second.skin == skin;
				if (mine && ap->second.code && ap->second.base.empty()) continue;   // running on the default already
				auto eq = g_equipped.find(weapon);
				const std::string owned = eq != g_equipped.end() ? eq->second : std::string();
				if (owned == skin) continue;
				const u64 folder = CodeFolder(weapon);
				if (!folder || rbx::instance_t(folder).get_name() != weapon || FindChild(folder, weapon)) continue;
				// While an owned skin is equipped its module and the pick's have
				// traded names, so the pick's own module is the one remembered.
				u64 module = 0;
				bool loaded = false;
				if (mine && ap->second.code_module) module = ap->second.code_module;
				else if (mine && ap->second.code) loaded = true;   // it was loaded when it went on
				else module = FindChild(folder, skin);
				if (!module && !loaded) continue;   // no code of its own: nothing to wait for
				if (module) loaded = memory->read<u64>(module + kModuleLoaded) != 0;
				if (loaded && owned.empty()) continue;   // the default takes it as it is applied
				const bool blocks = weapon == "Gunblade" || (!settings::skins::allow_misfit && !ModelFits(weapon, skin));
				// A skin whose code adds nothing visible has nothing to wait for:
				// it is listed only when the whole pick waits.
				const char* extras = skincode::extras_of(skin);
				if (!blocks && !extras) continue;
				out.push_back({ weapon, skin, owned, loaded, blocks, extras ? extras : "" });
			}
		std::lock_guard<std::mutex> lk(g_mx);
		g_pending = std::move(out);
	}

	// ---- apply / restore ------------------------------------------------------

	// Puts every recorded move back, newest first.  A move whose instance is no
	// longer where it was put (the tree was rebuilt under it) is skipped
	// without a write.
	void RestoreOverride(const std::string& weapon)
	{
		auto it = g_over.find(weapon);
		if (it == g_over.end()) return;
		skinrecord::restore(it->second.writes);
		g_over.erase(it);
	}

	void RestoreSwaps(const std::string& weapon)
	{
		auto it = g_applied.find(weapon);
		if (it == g_applied.end()) return;
		const Applied& ap = it->second;
		// A content swap is undone only while both templates still hold what
		// it put there; a rebuilt tree is left alone.
		if (ap.a && memory->read<u64>(ap.a + Offsets::Instance::ChildrenStart) == ap.vb
			&& memory->read<u64>(ap.b + Offsets::Instance::ChildrenStart) == ap.va)
			SwapContents(ap.a, ap.b);
		for (auto n = ap.names.rbegin(); n != ap.names.rend(); ++n)
		{
			if (memory->read<u64>(n->a + kNamePtr) == n->pb && memory->read<u64>(n->b + kNamePtr) == n->pa)
				SwapNames(n->a, n->b);
			// Every name must be back where it started; anything else is logged
			// (the game replaced the instance, or something else wrote it).
			const u64 na = memory->read<u64>(n->a + kNamePtr), nb = memory->read<u64>(n->b + kNamePtr);
			if (na != n->pa || nb != n->pb)
				debug::log("skins", "%s: names not back after undo: %s / %s", weapon.c_str(),
					rbx::instance_t(n->a).get_name().c_str(), rbx::instance_t(n->b).get_name().c_str());
		}
		auto& moves = it->second.moves;
		for (auto m = moves.rbegin(); m != moves.rend(); ++m)
		{
			if (ParentOf(m->inst) != m->to) continue;
			if (m->partner)
			{
				if (ParentOf(m->partner) == m->from) SwapSlots(m->inst, m->partner);
			}
			else
				Reparent(m->inst, m->from);
		}
		g_applied.erase(it);
	}

	void Restore(const std::string& weapon)
	{
		RestoreOverride(weapon);
		RestoreSwaps(weapon);
	}

	void RestoreAll()
	{
		std::vector<std::string> names;
		for (const auto& kv : g_applied) names.push_back(kv.first);
		for (const auto& kv : g_over) names.push_back(kv.first);
		for (const auto& n : names) Restore(n);
	}

	// ---- wrap changer ------------------------------------------------------------

	void RestoreWraps()
	{
		for (auto& kv : g_wrap_over) skinrecord::restore(kv.second.writes);
		g_wrap_over.clear();
		g_wrap_retry.clear();
	}

	// Brings the wrap swaps in line with the picks.  Each equipped wrap name
	// can carry one pick (one swap); weapons with no wrap equipped have
	// nothing for the client to draw, so they are reported, not touched.
	// Returns true when the swaps changed (the journal is rewritten).
	bool ReconcileWraps()
	{
		std::unordered_map<std::string, std::string> picks;
		{
			std::lock_guard<std::mutex> lk(g_mx);
			// "Apply to All" used to be a mode that overrode every weapon's own
			// pick.  It is a one-shot action now (it writes each weapon's pick);
			// an old config with the mode on is migrated here once: weapons
			// without a pick of their own get the wrap, picks that exist stay.
			// Once per session (a config still holding the old mode would
			// otherwise refill weapons the user cleared on every load).
			static bool s_migrated = false;
			if (settings::wraps::apply_all && settings::wraps::all_name[0] && g_inventory_ok && !s_migrated)
			{
				s_migrated = true;
				const std::string all = settings::wraps::all_name;
				for (const auto& e : g_inventory)
					if (!g_wrap_desired.count(e.weapon)) g_wrap_desired[e.weapon] = all;
			}
			settings::wraps::apply_all = false;
			picks = g_wrap_desired;
		}
		bool changed = false;

		if (!settings::wraps::enabled || !g_inventory_ok)
		{
			// Off: everything goes back.  Player data missing for a moment (a
			// heap search miss, a teleport): the swaps stay as they are, since
			// undoing and redoing them costs heap passes and blinks the wraps.
			if (!settings::wraps::enabled && !g_wrap_over.empty()) { RestoreWraps(); changed = true; }
			std::lock_guard<std::mutex> lk(g_mx);
			g_wrap_rows.clear();
			g_wrap_status = settings::wraps::enabled ? "waiting for your player data" : "off";
			g_wrap_status_ok = false;
			return changed;
		}

		// equipped wrap -> the pick it shows, first weapon wins.
		std::unordered_map<std::string, std::string> want;
		std::vector<skinchanger::WrapRow> rows;
		int no_wrap = 0;
		// Which swaps to hold: WrapPlan.h (also run by tools\config_test).
		std::vector<wrapplan::Item> inv;
		inv.reserve(g_inventory.size());
		for (const auto& e : g_inventory) inv.push_back({ e.weapon, e.wrap });
		std::unordered_map<std::string, unsigned> seq;
		{
			std::lock_guard<std::mutex> lk(g_mx);
			seq = g_wrap_seq;
		}
		std::vector<wrapplan::Row> plan_rows;
		want = wrapplan::plan(inv, picks, seq,
			[](const std::string& n) { return g_skin_index.count(n) != 0; }, plan_rows);
		for (const auto& p : plan_rows)
		{
			skinchanger::WrapRow row{ p.weapon, p.equipped, p.pick, false, {} };
			switch (p.note)
			{
			case wrapplan::Note::NoneEquipped:   row.note = "no wrap equipped - equip any wrap you own on it"; ++no_wrap; break;
			case wrapplan::Note::AlreadyWearing: row.note = "already wearing it"; row.on = true; break;
			case wrapplan::Note::IsSkin:         row.note = "name is also a skin - skipped"; break;
			case wrapplan::Note::Shared:
				row.note = "shares its equipped wrap (" + p.equipped + ") with " + p.shared_with + ", so it shows " + p.shown
					+ " - equip a different wrap you own on it to choose separately";
				break;
			case wrapplan::Note::Clash:
				row.note = p.shared_with.empty() ? p.pick + " is already used by another weapon's swap"
					: p.pick + " is equipped on " + p.shared_with + ", which would change too - skipped";
				break;
			default:                             row.note = "pending"; break;
			}
			rows.push_back(std::move(row));
		}
		// Drop swaps no longer wanted (or whose slots the game rebuilt).
		for (auto it = g_wrap_over.begin(); it != g_wrap_over.end();)
		{
			auto w = want.find(it->first);
			if (w == want.end() || w->second != it->second.to || !skinrecord::still_applied(it->second.writes))
			{
				skinrecord::restore(it->second.writes);
				it = g_wrap_over.erase(it);
				changed = true;
			}
			else ++it;
		}
		// Apply missing ones (each is a couple of heap passes).
		const DWORD now = GetTickCount();
		std::string failed;
		for (const auto& [from, to] : want)
		{
			if (g_wrap_over.count(from)) continue;
			// A new entry is due now (a 0 default reads as "later" once the
			// tick count passes 2^31 ms, after 24.8 days of uptime).
			DWORD& next = g_wrap_retry.try_emplace(from, now).first->second;
			if ((int)(now - next) < 0) continue;
			std::vector<skinrecord::Write> writes;
			std::string why;
			if (skinrecord::redirect_defs(from, to, writes, why))
			{
				debug::log("wraps", "%s shows as %s (%zu entries)", from.c_str(), to.c_str(), writes.size());
				g_wrap_over[from] = { to, std::move(writes) };
				changed = true;
			}
			else
			{
				debug::log("wraps", "%s -> %s failed: %s", from.c_str(), to.c_str(), why.c_str());
				next = now + 15000;
				failed = to + ": " + why;
			}
		}
		int on = 0;
		for (auto& r : rows)
			if (r.note == "pending" && g_wrap_over.count(r.equipped) && g_wrap_over[r.equipped].to == r.pick)
			{
				r.on = true;
				r.note = "on (respawn to see it)";
				++on;
			}
		std::string st;
		if (rows.empty()) st = "pick a wrap for a weapon";
		else if (!failed.empty()) st = failed;
		else if (no_wrap && !on) st = "none of the picked weapons has a wrap equipped - equip any wrap you own on them first";
		else st = std::to_string(on) + " weapon(s) on" + (no_wrap ? ", " + std::to_string(no_wrap) + " with no wrap equipped" : std::string())
			+ " - also make sure \"Wraps Disabled\" is off in the Rivals settings";
		{
			std::lock_guard<std::mutex> lk(g_mx);
			g_wrap_rows = std::move(rows);
			g_wrap_status = st;
			g_wrap_status_ok = failed.empty() && on > 0;
			g_wrap_equipped_pub.clear();
			for (const auto& e : g_inventory) g_wrap_equipped_pub.emplace_back(e.weapon, e.wrap);
		}
		return changed;
	}

	bool Apply(const std::string& weapon, const std::string& skin_name)
	{

		auto si = g_skin_index.find(skin_name);
		if (si == g_skin_index.end())
		{
			SetStatus(false, "%s is not loaded yet", skin_name.c_str());
			return false;
		}
		const skinchanger::SkinInfo& info = g_skins[si->second];

		// The held weapon is cloned from the equipped cosmetic when there is
		// one, so the pick goes into that model rather than Weapons/<weapon>.
		std::string base;
		{
			auto eq = g_equipped.find(weapon);
			if (eq != g_equipped.end() && !eq->second.empty() && g_skin_index.count(eq->second))
				base = eq->second;
		}
		if (base == skin_name)
		{
			RestoreSwaps(weapon);
			g_applied[weapon] = { weapon, skin_name, base, {} };
			SetStatus(true, "%s is already equipped on %s", skin_name.c_str(), weapon.c_str());
			return true;
		}

		auto ap = g_applied.find(weapon);
		if (ap != g_applied.end() && ap->second.skin == skin_name && ap->second.base == base) return true;

		// A skin's parts can only be in one weapon at a time.
		std::vector<std::string> kick;
		for (const auto& kv : g_applied)
			if (kv.second.skin == skin_name && kv.first != weapon) kick.push_back(kv.first);
		for (const auto& n : kick) RestoreSwaps(n);
		RestoreSwaps(weapon);

		u64 wep = 0;
		if (base.empty())
			wep = FindChild(g_root.weapons, weapon);
		else
		{
			const auto& eq = g_skins[g_skin_index[base]];
			wep = FindChild(FindChild(g_root.viewmodels, eq.folder), base);
		}
		if (!wep)
		{
			SetStatus(false, "%s template not found", base.empty() ? weapon.c_str() : base.c_str());
			return false;
		}
		const u64 skin = FindChild(FindChild(g_root.viewmodels, info.folder), skin_name);
		if (!skin)
		{
			SetStatus(false, "%s is not loaded yet", skin_name.c_str());
			return false;
		}

		// The skin's whole model goes in: every child, its PrimaryPart and its
		// Scale, in one exchange of the two templates' contents.  Matching
		// parts by name left skins built differently from their weapon half
		// assembled, which broke the builder (camera lock, weapon gone).
		Applied rec{ weapon, skin_name, base, {} };
		// The skin's code goes under the equipped name first.  Code is never
		// taken away (a weapon whose code is missing does not build), so the
		// default-fallback case is only used for the effect folders.
		const std::string key = base.empty() ? weapon : base;
		const u64 code_folder = CodeFolder(weapon);
		const u64 code_module = FindChild(code_folder, skin_name);
		const bool default_folder = IsDefaultCodeFolder(code_folder, weapon, key);
		// The equipped skin's own module (not the default's: a pick without
		// code on the default runs the default's code, as before 7:35 PM).
		const bool key_module = !default_folder && key != weapon && FindChild(code_folder, key);
		if (RedirectCode(code_folder, weapon, key, skin_name, rec.names, rec.missed, rec.code_wait))
		{
			rec.code = true;
			debug::log("skins", "%s code runs as %s", skin_name.c_str(), key.c_str());
		}
		// Either skin has code of its own and it could not follow: the pick's
		// model would be built by the wrong code, which is what empties a
		// slot.  Nothing goes on then.  The one exception is a default whose
		// code is the folder (Sniper) with the pick not loaded yet: its model
		// is safe on the default code (tested), and so are its animations and
		// sounds; only effects its own code adds wait until the code follows.
		if ((code_module || key_module) && !rec.code && !(default_folder && rec.code_wait))
		{
			for (auto n = rec.names.rbegin(); n != rec.names.rend(); ++n) SwapNames(n->a, n->b);
			g_unsafe.insert(weapon);
			debug::log("skins", "%s -> %s: its code cannot run as %s, so nothing is applied (no half sets)",
				weapon.c_str(), skin_name.c_str(), key.c_str());
			SetStatus(false, "%s: its code cannot run as %s here - not applied (a half set can remove the weapon)",
				skin_name.c_str(), key.c_str());
			return false;
		}
		g_unsafe.erase(weapon);
		rec.code_prime = !base.empty() && code_module && !memory->read<u64>(code_module + kModuleLoaded)
			&& IsDefaultCodeFolder(code_folder, weapon, weapon);
		if (rec.code_wait || rec.code_prime) rec.code_module = code_module;

		// Then the model.
		const u64 va = memory->read<u64>(wep + Offsets::Instance::ChildrenStart);
		const u64 vb = memory->read<u64>(skin + Offsets::Instance::ChildrenStart);
		if (!SwapContents(wep, skin))
		{
			for (auto n = rec.names.rbegin(); n != rec.names.rend(); ++n) SwapNames(n->a, n->b);
			SetStatus(false, "%s: the client refused the swap", skin_name.c_str());
			return false;
		}
		rec.a = wep;
		rec.b = skin;
		rec.va = va;
		rec.vb = vb;
		int effects = 0;
		for (const char* path : kEffectFolders)
			if (RedirectName(EffectFolder(path), key, skin_name, true, rec.names, rec.missed))
			{
				++effects;
				debug::log("skins", "%s: %s effects follow %s", path, key.c_str(), skin_name.c_str());
			}
		const int missed = (int)rec.missed.size();
		const bool code_wait = rec.code_wait;
		g_applied[weapon] = std::move(rec);

		const char* via = base.empty() ? weapon.c_str() : base.c_str();
		// The model, definitions and effects are in place whatever the code
		// does; only the code part waits.
		// Only a skin whose code adds something (SkinCodeExtras.h) says what
		// waits; a coded skin that adds nothing visible is simply on.
		const char* extras = code_wait ? skincode::extras_of(skin_name) : nullptr;
		if (extras)
			SetStatus(true, "%s on the default %s, with its sounds and animations - respawn to see it",
				skin_name.c_str(), weapon.c_str());
		else if (code_wait)
			SetStatus(true, "%s on the default %s - respawn to see it", skin_name.c_str(), weapon.c_str());
		else if (!g_equipped.count(weapon))
			SetStatus(true, "%s on %s - hold %s once, then re-equip", skin_name.c_str(), weapon.c_str(), weapon.c_str());
		else if (missed)
			SetStatus(true, "%s via %s (%d effect sets, %d kept as %s: no spare name) - respawn to see it",
				skin_name.c_str(), via, effects, missed, via);
		else
			SetStatus(true, "%s via %s (%d effect sets) - respawn to see it", skin_name.c_str(), via, effects);
		return true;
	}

	// Self-check, every 2 s: each applied weapon's swaps must still be in
	// place (every name swap and the content swap holding what was written).
	// One that is not (the game replaced an instance or refilled a folder) is
	// logged, undone where it still can be, and applied again from scratch,
	// so a weapon never runs on half a set.  Returns true when one was redone.
	bool CheckSwaps()
	{
		std::vector<std::string> stale;
		for (const auto& kv : g_applied)
		{
			const Applied& ap = kv.second;
			const char* what = nullptr;
			if (ap.a && (memory->read<u64>(ap.a + Offsets::Instance::ChildrenStart) != ap.vb
				|| memory->read<u64>(ap.b + Offsets::Instance::ChildrenStart) != ap.va))
				what = "model";
			for (const NameSwap& n : ap.names)
				if (!what && (memory->read<u64>(n.a + kNamePtr) != n.pb || memory->read<u64>(n.b + kNamePtr) != n.pa))
					what = "name";
			for (const Move& m : ap.moves)
				if (!what && (ParentOf(m.inst) != m.to || (m.partner && ParentOf(m.partner) != m.from)))
					what = "slot";
			if (what)
			{
				debug::log("skins", "self-check: %s -> %s: a %s swap is no longer in place, redoing",
					kv.first.c_str(), ap.skin.c_str(), what);
				stale.push_back(kv.first);
			}
		}
		for (const auto& w : stale)
		{
			RestoreSwaps(w);
			g_retry.erase(w);
		}
		// A pick whose code was not loaded at apply time and now is: apply it
		// again so the default's code follows too (see RedirectCode).
		std::vector<std::string> loaded;
		for (const auto& kv : g_applied)
			if (kv.second.code_wait && kv.second.code_module && memory->read<u64>(kv.second.code_module + kModuleLoaded))
				loaded.push_back(kv.first);
		for (const auto& w : loaded)
		{
			debug::log("skins", "self-check: %s code is loaded now, redoing %s", g_applied[w].skin.c_str(), w.c_str());
			RestoreSwaps(w);
			g_retry.erase(w);
		}
		for (auto& kv : g_applied)
			if (kv.second.code_prime && kv.second.code_module && memory->read<u64>(kv.second.code_module + kModuleLoaded))
			{
				kv.second.code_prime = false;
				Publish();
				debug::log("skins", "%s code is loaded (via %s): the default %s can run it now", kv.second.skin.c_str(),
					kv.second.base.c_str(), kv.first.c_str());
				SetStatus(true, "%s code is loaded - switch back to the default %s now (it stays loaded until you leave this server)",
					kv.second.skin.c_str(), kv.first.c_str());
			}
		return !stale.empty() || !loaded.empty();
	}

	// The definition entries the game looks the held weapon up by: the equipped
	// cosmetic, or the weapon's own name when the default is on.
	std::string DefKey(const std::string& weapon)
	{
		auto eq = g_equipped.find(weapon);
		return eq != g_equipped.end() && !eq->second.empty() ? eq->second : weapon;
	}

	// Points the game's definition entries for what each job's weapon has
	// equipped at its pick's (see SkinRecord.h): animations, root offset,
	// sounds and icon follow the pick from then on, across respawns.  The model
	// itself comes from the part swaps.  `soon` is set when the game has not
	// built its definitions yet (a new match): worth trying again in a moment.
	struct DefJob
	{
		std::string weapon, skin;
		bool partial = false;
		bool ok = false, soon = false;   // out
	};

	// All jobs go in one heap pass (skinrecord::redirect_defs_many).
	void ApplyDefsMany(std::vector<DefJob>& jobs)
	{
		std::vector<skinrecord::DefPair> pairs;
		std::vector<DefJob*> sent;
		for (auto& j : jobs)
		{
			const std::string from = DefKey(j.weapon);
			RestoreOverride(j.weapon);
			if (from == j.skin) { g_over[j.weapon] = { j.skin, from, {} }; j.ok = true; continue; }
			skinrecord::DefPair pr;
			pr.from = from;
			pr.to = j.skin;
			pr.skip_animations = j.partial;
			pairs.push_back(std::move(pr));
			sent.push_back(&j);
		}
		if (pairs.empty()) return;
		if (pairs.size() == 1) SetStatus(true, "pointing %s at %s...", pairs[0].from.c_str(), pairs[0].to.c_str());
		else SetStatus(true, "loading %zu skins...", pairs.size());
		skinrecord::redirect_defs_many(pairs);
		for (std::size_t k = 0; k < pairs.size(); ++k)
		{
			auto& pr = pairs[k];
			DefJob& j = *sent[k];
			if (!pr.ok)
			{
				SetStatus(false, "%s: %s", j.skin.c_str(), pr.why.c_str());
				debug::log("skins", "definition redirect %s -> %s failed: %s", pr.from.c_str(), j.skin.c_str(), pr.why.c_str());
				j.soon = pr.why == "definitions not loaded yet";
				continue;
			}
			debug::log("skins", "definition redirect %s -> %s (%zu entries%s)", pr.from.c_str(), j.skin.c_str(), pr.writes.size(),
				j.partial ? ", animations kept until its code runs" : "");
			g_over[j.weapon] = { j.skin, pr.from, std::move(pr.writes), GetTickCount(), j.partial };
			j.ok = true;
		}
	}

	// Brings what is applied in line with what was picked: picks that are not
	// on yet are applied (a few times, spaced out, since a new match streams the
	// skin folders in late), and weapons that are no longer picked are restored.
	// A pick is two things: the definition redirect (animations, offset,
	// sounds, icon) and the part swaps (the model).
	void Reconcile(bool force_now)
	{
		bool changed = force_now;
		std::unordered_map<std::string, std::string> desired;
		{
			std::lock_guard<std::mutex> lk(g_mx);
			desired = g_desired;
		}

		std::vector<std::string> drop;
		for (const auto& kv : g_applied)
		{
			auto d = desired.find(kv.first);
			if (d == desired.end() || d->second != kv.second.skin) drop.push_back(kv.first);
		}
		for (const auto& kv : g_over)
		{
			auto d = desired.find(kv.first);
			if (d == desired.end() || d->second != kv.second.skin) drop.push_back(kv.first);
		}
		for (const auto& n : drop) Restore(n);
		if (!drop.empty()) changed = true;

		// The client runs skin-specific code for these, chosen by the name of the
		// skin actually equipped: a different skin's model or definitions under
		// that name break the build (the weapon vanishes, a second pick locks
		// the camera).  Measured live on Daggers, Crossbow, Chainsaw and
		// Gunblade; RPG and Slingshot showed the same camera lock.
		static const std::unordered_set<std::string_view> kSkinCoded = {
			"Daggers", "Crossbow", "Chainsaw", "RPG", "Slingshot", "Gunblade" };

		const DWORD now = GetTickCount();
		// These need the picked skin's code as well as its model and
		// definitions (see CodeModule), so both skins must have a module.
		auto blocked = [&](const std::string& weapon, const std::string& skin) {
			const std::string eq = DefKey(weapon);
			auto ap = g_applied.find(weapon);
			const bool swapped = ap != g_applied.end() && ap->second.skin == skin && ap->second.code;
			if (swapped || eq == skin) return false;
			// Any weapon: a pick waiting for its code is built by the default's
			// code meanwhile, which only works when its model has the parts that
			// code looks for (see ModelFits).
			if (!kSkinCoded.count(weapon))
			{
				const u64 folder = CodeFolder(weapon);
				const u64 pick = FindChild(folder, skin);
				// A part the running code waits for is missing, and the pick's
				// own code is not the one that will run: the build never
				// finishes (Pocket Volcano on the default Flare Gun).
				if (!settings::skins::allow_misfit && MissingNeededPart(weapon, skin)
					&& !(pick && memory->read<u64>(pick + kModuleLoaded)))
				{
					if (force_now)
						SetStatus(false, "%s can't go on the default %s: the default code waits for a part it doesn't have and the weapon disappears. It works over a %s skin you own once its code is loaded, or force it with Apply Mismatched Skins Anyway",
							skin.c_str(), weapon.c_str(), weapon.c_str());
					return true;
				}
				if (!pick || !IsDefaultCodeFolder(folder, weapon, eq) || memory->read<u64>(pick + kModuleLoaded)
					|| settings::skins::allow_misfit || ModelFits(weapon, skin)) return false;
				if (force_now)
					SetStatus(false, "%s needs its code loaded first (its parts differ from the default %s): equip an owned %s skin with it picked, hold it once, then go back to the default",
						skin.c_str(), weapon.c_str(), weapon.c_str());
				return true;
			}
			// Apply makes the code match what the real pick would run (modules
			// trade, the pick borrows the equipped name, or the equipped skin's
			// module steps aside) or applies nothing at all, so a skin without
			// code on a weapon without code (Crude Gunblade -> Hyper Gunblade)
			// is safe: both run the same code.  The one case left is a default
			// whose code is the folder (Gunblade) with the pick's own code not
			// loaded yet: its model on the default code locks the camera.
			const u64 folder = CodeFolder(weapon);
			const u64 pick = FindChild(folder, skin);
			if (!pick || !IsDefaultCodeFolder(folder, weapon, eq) || memory->read<u64>(pick + kModuleLoaded)) return false;
			if (force_now)
				SetStatus(false, "%s needs its code loaded first: equip an owned %s skin with %s picked, hold it once, then go back to the default %s",
					skin.c_str(), weapon.c_str(), skin.c_str(), weapon.c_str());
			return true;
		};

		// The swaps first: they take a few reads, while each definition
		// redirect takes seconds of heap passes, and the game builds the
		// weapon from whatever is in place when it spawns.
		for (const auto& kv : desired)
		{
			if (blocked(kv.first, kv.second))
			{
				// Became unsafe (the loadout went back to the default before the
				// pick's code loaded): nothing stays on, not half a set.
				if (g_applied.count(kv.first) || g_over.count(kv.first)) { Restore(kv.first); changed = true; }
				continue;
			}
			if (g_applied.count(kv.first)) continue;
			auto [rit, fresh] = g_retry.try_emplace(kv.first);
			Retry& r = rit->second;
			if (fresh) r.next = now;   // due now, whatever the tick count
			if (!force_now && (r.attempts >= 10 || (int)(now - r.next) < 0)) continue;
			if (Apply(kv.first, kv.second)) r = {};
			else { ++r.attempts; r.next = now + 1500; }
			// Half a set is never put on; trying again changes nothing until
			// the loadout or the match does (both clear the retries).
			if (g_unsafe.count(kv.first)) r.attempts = 10;
			changed = true;
		}

		std::vector<DefJob> due;
		for (const auto& kv : desired)
		{
			if (blocked(kv.first, kv.second)) continue;
			// The definitions only follow a pick whose swaps are in: no
			// animations for a model that is not there, or for code that is
			// not running (then only the icon and rarity follow).
			auto ap = g_applied.find(kv.first);
			if (ap == g_applied.end() || ap->second.skin != kv.second)
			{
				if (g_over.count(kv.first)) { RestoreOverride(kv.first); changed = true; }
				continue;
			}
			const bool partial = !ap->second.defs_ok;
			auto ov = g_over.find(kv.first);
			bool defs_on = ov != g_over.end() && ov->second.skin == kv.second && ov->second.partial == partial
				&& ov->second.from == DefKey(kv.first) && skinrecord::still_applied(ov->second.writes);

			// The client rebuilds its definition dictionaries on a loadout
			// change.  The old slots can still read as swapped (nothing reuses
			// the memory at once), so the live entries are looked up again
			// every 5 s, and every 0.7 s for a few seconds after a loadout
			// change: one that is not among the swapped slots means the
			// redirect sits in a table the game no longer uses.
			const int since = defs_on ? (int)(now - ov->second.verified_at) : 0;
			// (A partial redirect leaves the animation entries alone on
			// purpose, so it cannot be checked this way.)
			if (defs_on && !partial && !ov->second.writes.empty() && (since >= 5000 || ((int)(g_verify_until - now) > 0 && since >= 700)))
			{
				ov->second.verified_at = now;
				std::unordered_set<u64> mine;
				for (const auto& w : ov->second.writes) mine.insert(w.slot);
				for (u64 s : skinrecord::def_slots(ov->second.from))
					if (!mine.count(s)) { defs_on = false; break; }
				if (!defs_on) debug::log("skins", "%s: definitions were rebuilt, redoing", kv.first.c_str());
			}
			if (!defs_on)
			{
				DWORD& next = g_def_retry.try_emplace(kv.first, now).first->second;   // new entries are due now
				if (force_now || (int)(now - next) >= 0) due.push_back({ kv.first, kv.second, partial });
			}
		}
		// Every redirect that is due goes in one heap pass, so a restored set
		// gets its animations and sounds within a couple of seconds of its
		// models rather than one weapon every 2 s.
		if (!due.empty())
		{
			ApplyDefsMany(due);
			for (const auto& d : due)
				g_def_retry[d.weapon] = now + (d.ok ? 0 : d.soon ? 2000 : 15000);
			changed = true;
		}
		if (changed) Publish();
	}

	// ---- respawn to apply ------------------------------------------------------
	//
	// The client builds every weapon of the loadout once per spawn and keeps
	// those models; switching slots only shows them again (tested: keys 1-4
	// bring the same model back, the pick does not show).  Their parts are
	// joined to the arms with Motor6Ds made at build time, which Module cannot
	// make, so the models cannot take a skin in place either.  What does
	// rebuild them is a new spawn, so on request the character is reset the
	// way a player does it: Esc, R, Enter.

	struct Held { u64 model = 0; std::string weapon; };

	// The held viewmodel: Workspace.ViewModels."<player> - <weapon>[ - <cosmetic>]",
	// or the same under ViewModels.FirstPerson.
	Held HeldWeapon()
	{
		Held out;
		const std::unordered_set<std::string> weapon_set(g_weapons.begin(), g_weapons.end());
		// Other players' viewmodels sit in the same folder ("<them> - Katana -
		// ..."), so only models named after the local player count; taking the
		// first match let the model check and Follow Held Weapon pick up
		// someone else's gun.
		const std::string me = rbx::instance_t(game::local_player.address).get_name() + " - ";
		auto scan = [&](u64 parent) {
			for (const auto& c : Children(parent, "Model"))
			{
				if (c.name.compare(0, me.size(), me) != 0) continue;
				const std::size_t a = c.name.find(" - ");
				if (a == std::string::npos) continue;
				const std::size_t b = c.name.find(" - ", a + 3);
				std::string weapon = c.name.substr(a + 3, b == std::string::npos ? std::string::npos : b - a - 3);
				if (!weapon_set.count(weapon)) continue;
				out = { c.addr, std::move(weapon) };
				return true;
			}
			return false;
		};
		const u64 vms = FindChild(game::workspace.address, "ViewModels");
		if (!scan(vms)) scan(FindChild(vms, "FirstPerson"));
		return out;
	}

	// The MeshParts a weapon is drawn from, as "parent/mesh id" sorted, so
	// a built viewmodel can be told apart from another skin's template.
	// Charms are added per player, so their subtree is left out.
	void MeshSig(u64 inst, int depth, std::vector<std::string>& out)
	{
		if (!inst || depth > 4) return;
		for (const auto& c : Children(inst))
		{
			if (c.name == "_charm_attachment_model") continue;
			if (ClassOf(c.addr) == "MeshPart")
				out.push_back(rbx::instance_t(inst).get_name() + "/" + memory->read_string(c.addr + Offsets::MeshPart::MeshId));
			MeshSig(c.addr, depth + 1, out);
		}
	}

	// Is the held model built from the template the pick went into?  Checked
	// once a second; the game can be mid-build (19:27 test: 3 of 7 parts
	// read, then the full Keyper model a moment later), so a mismatch only
	// counts once it has held for 3 checks in a row.  A model built before
	// the swap shows the old skin until the next spawn, so the user is told.
	void VerifyHeld()
	{
		static DWORD at = 0;
		static u64 last_model = 0, last_vb = 0;
		static int misses = 0;
		static bool reported = false;
		const DWORD now = GetTickCount();
		if ((int)(now - at) < 1000) return;
		at = now;
		const Held h = HeldWeapon();
		auto ap = g_applied.find(h.weapon);
		if (!h.model || ap == g_applied.end() || !ap->second.a) return;
		if (h.model != last_model || ap->second.vb != last_vb)
		{
			last_model = h.model;
			last_vb = ap->second.vb;
			misses = 0;
			reported = false;
		}
		if (reported) return;
		std::vector<std::string> live, want;
		MeshSig(FindChild(h.model, "ItemVisual"), 0, live);
		MeshSig(ap->second.a, 0, want);   // holds the pick's parts while swapped
		if (live.empty() || want.empty()) return;
		std::sort(live.begin(), live.end());
		std::sort(want.begin(), want.end());
		if (live == want)
		{
			reported = true;
			debug::log("skins", "model check: the held %s is built with %s's model", h.weapon.c_str(), ap->second.skin.c_str());
			return;
		}
		if (++misses < 3) return;
		reported = true;
		debug::log("skins", "model check: the held %s was built before %s went in (%zu parts, the pick has %zu)",
			h.weapon.c_str(), ap->second.skin.c_str(), live.size(), want.size());
		SetStatus(true, "this %s was built before %s went in - press Respawn to Apply", h.weapon.c_str(), ap->second.skin.c_str());
	}

	// Sent as scancodes, the way a keyboard sends them; Roblox reads those.
	void PressKey(WORD vk)
	{
		INPUT in{};
		in.type = INPUT_KEYBOARD;
		in.ki.wScan = (WORD)MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
		in.ki.dwFlags = KEYEVENTF_SCANCODE;
		const UINT down = SendInput(1, &in, sizeof in);
		Sleep(60);
		in.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
		const UINT up = SendInput(1, &in, sizeof in);
		if (down != 1 || up != 1) debug::log("skins", "respawn: SendInput refused key 0x%x (error %lu)", vk, GetLastError());
	}

	DWORD RobloxPid() { return memory->get_process_handle() ? GetProcessId(memory->get_process_handle()) : 0; }

	// The Roblox window to press keys into: the one the overlay found, or
	// the foreground window when that belongs to Roblox.
	HWND GameWindow()
	{
		const HWND fg = GetForegroundWindow();
		DWORD pid = 0;
		if (fg) GetWindowThreadProcessId(fg, &pid);
		if (pid && pid == RobloxPid()) return fg;
		return game::wnd && IsWindow(game::wnd) ? game::wnd : nullptr;
	}

	bool BringToFront(HWND w)
	{
		const HWND fg = GetForegroundWindow();
		const DWORD me = GetCurrentThreadId();
		const DWORD fg_tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
		const bool attach = fg_tid && fg_tid != me && AttachThreadInput(me, fg_tid, TRUE);
		SetForegroundWindow(w);
		BringWindowToTop(w);
		if (attach) AttachThreadInput(me, fg_tid, FALSE);
		for (int i = 0; i < 6 && GetForegroundWindow() != w; ++i) Sleep(25);
		return GetForegroundWindow() == w;
	}

	// The open menu holds the keyboard focus (the overlay takes it), so Roblox
	// is put in front for the presses and the overlay gets it back after.
	// Another program in front means the user is elsewhere: no keys then.
	struct GameFocus
	{
		HWND prev = nullptr;
		bool ok = false;

		GameFocus()
		{
			const HWND game = GameWindow();
			const HWND fg = GetForegroundWindow();
			if (!game) return;
			if (fg == game) { ok = true; return; }
			DWORD pid = 0;
			if (fg) GetWindowThreadProcessId(fg, &pid);
			if (pid != GetCurrentProcessId())
			{
				debug::log("skins", "respawn: another program is in front (pid %lu)", pid);
				return;
			}
			prev = fg;
			ok = BringToFront(game);
			if (ok) Sleep(120);   // let the game see it has focus before the first key
		}

		~GameFocus()
		{
			if (prev && IsWindow(prev)) BringToFront(prev);
		}
	};

	u64 CharacterOf() { return memory->read<u64>(game::local_player.address + Offsets::Player::Character); }

	// Resets the character and waits for the new one.  The picks are on the
	// templates and definitions already, so the new spawn is built with them.
	void Respawn()
	{
		const u64 before = CharacterOf();
		if (!before)
		{
			SetStatus(false, "respawn: no character - spawn in first");
			return;
		}
		bool reset = false;
		{
			const GameFocus focus;
			if (!focus.ok)
			{
				SetStatus(false, "respawn: click into Roblox first, then press it again");
				return;
			}
			PressKey(VK_ESCAPE);
			Sleep(350);
			PressKey('R');
			Sleep(250);
			PressKey(VK_RETURN);
			for (int t = 0; t < 1500 && g_quit.load() == 0; t += 50)
			{
				Sleep(50);
				if (CharacterOf() != before) { reset = true; break; }
			}
			// A game can turn the reset off; the Esc menu would stay open.
			if (!reset)
			{
				const u64 now = CharacterOf();
				const u64 hum = now ? rbx::instance_t(now).find_first_child_by_class("Humanoid").address : 0;
				const float hp = hum ? memory->read<float>(hum + Offsets::Humanoid::Health) : 1.f;
				if (hp > 0.f) PressKey(VK_ESCAPE);
				else reset = true;   // dead, respawning
			}
		}
		debug::log("skins", "respawn: %s", reset ? "character reset" : "the game did not reset the character");
		SetStatus(reset, reset ? "respawning - your picks are on the new spawn"
		                       : "respawn: the game blocked the reset here - picks show on your next spawn");
	}

	// ---- diagnostics ---------------------------------------------------------

	// Not in sdk/offsets.h; read off a live Trail (Keyper's viewmodel) next
	// to its known texture id.
	constexpr u64 kTrailTexture = 0x168;

	void DumpTree(FILE* f, u64 inst, const std::string& name, int depth, int max_depth, int& budget)
	{
		if (!inst || budget <= 0) return;
		--budget;
		const std::string& cls = ClassOf(inst);
		fprintf(f, "%*s%s [%s] 0x%llx", depth * 2, "", name.c_str(), cls.c_str(), (unsigned long long)inst);
		if (cls == "MeshPart")
			fprintf(f, " mesh=%s tex=%s",
				memory->read_string(inst + Offsets::MeshPart::MeshId).c_str(),
				memory->read_string(inst + Offsets::MeshPart::TextureId).c_str());
		else if (cls == "Sound")
			fprintf(f, " id=%s", memory->read_string(inst + Offsets::Sound::SoundId).c_str());
		else if (cls == "ParticleEmitter")
			fprintf(f, " tex=%s rate=%g", memory->read_string(inst + Offsets::ParticleEmitter::Texture).c_str(),
				memory->read<float>(inst + Offsets::ParticleEmitter::Rate));
		else if (cls == "Beam")
			fprintf(f, " tex=%s width=%g/%g", memory->read_string(inst + Offsets::Beam::Texture).c_str(),
				memory->read<float>(inst + Offsets::Beam::Width0), memory->read<float>(inst + Offsets::Beam::Width1));
		else if (cls == "Trail")
			fprintf(f, " tex=%s", memory->read_string(inst + kTrailTexture).c_str());
		fprintf(f, "\n");
		if (depth >= max_depth) return;
		for (const auto& c : Children(inst))
			DumpTree(f, c.addr, c.name, depth + 1, max_depth, budget);
	}

	bool Printable(const std::string& s)
	{
		if (s.empty() || s == "Unknown") return false;
		for (unsigned char ch : s)
			if (ch < 0x20 || ch > 0x7e) return false;
		return true;
	}

	// Attribute layout is not used anywhere else in the project, so the few
	// plausible layouts are tried and the one that yields readable names wins.
	void DumpAttributes(FILE* f, u64 inst, int depth)
	{
		const u64 c = memory->read<u64>(inst + Offsets::Instance::AttributeContainer);
		if (!c) return;
		const u64 kEntry = Offsets::Attribute::Size;
		const u64 bases[] = {
			memory->read<u64>(c + Offsets::AttributeContainer::AttributeList),
			memory->read<u64>(c + 0x18),
			memory->read<u64>(memory->read<u64>(c + Offsets::AttributeContainer::AttributeList) + Offsets::AttributesMap::Attributes),
		};
		const u64 ends[] = {
			memory->read<u64>(c + Offsets::AttributeContainer::AttributeList + 8),
			memory->read<u64>(c + 0x20),
			memory->read<u64>(memory->read<u64>(c + Offsets::AttributeContainer::AttributeList) + Offsets::AttributesMap::Attributes + 8),
		};
		for (int k = 0; k < 3; ++k)
		{
			const u64 begin = bases[k], end = ends[k];
			if (!begin || end <= begin || (end - begin) % kEntry || (end - begin) / kEntry > 64) continue;
			bool any = false;
			for (u64 e = begin; e < end; e += kEntry)
			{
				std::string key = memory->read_string(memory->read<u64>(e + Offsets::Attribute::Key));
				if (!Printable(key)) key = memory->read_string(e + Offsets::Attribute::Key);
				if (!Printable(key)) continue;
				any = true;
				const u64 v = e + Offsets::Attribute::Value;
				std::string sv = memory->read_string(v);
				fprintf(f, "%*s@%s = str:\"%s\" num:%g raw:0x%llx\n", depth * 2, "", key.c_str(),
					Printable(sv) ? sv.c_str() : "", memory->read<double>(v),
					(unsigned long long)memory->read<u64>(v));
			}
			if (any) return;
		}
	}

	// LocalPlayer's tree with every *Value object's value and every instance's
	// attributes; the skin folders under Assets are skipped (already dumped).
	void DumpState(FILE* f, u64 inst, const std::string& name, int depth, int max_depth, int& budget)
	{
		if (!inst || budget <= 0) return;
		--budget;
		const std::string& cls = ClassOf(inst);
		fprintf(f, "%*s%s [%s]", depth * 2, "", name.c_str(), cls.c_str());
		if (cls == "StringValue")
			fprintf(f, " = \"%s\"", memory->read_string(inst + Offsets::Misc::Value).c_str());
		else if (cls == "BoolValue")
			fprintf(f, " = %d", (int)memory->read<std::uint8_t>(inst + Offsets::Misc::Value));
		else if (cls == "ObjectValue")
		{
			const u64 o = memory->read<u64>(inst + Offsets::Misc::Value);
			fprintf(f, " = %s", o ? rbx::instance_t(o).get_name().c_str() : "nil");
		}
		else if (cls == "IntValue")
			fprintf(f, " = %lld", (long long)memory->read<std::int64_t>(inst + Offsets::IntValue::Value));
		else if (cls == "NumberValue")
			fprintf(f, " = %g", memory->read<double>(inst + Offsets::NumberValue::Value));
		fprintf(f, "\n");
		DumpAttributes(f, inst, depth + 1);
		if (depth >= max_depth || name == "Assets" || name == "PlayerGui") return;
		for (const auto& c : Children(inst))
			DumpState(f, c.addr, c.name, depth + 1, max_depth, budget);
	}

	// Every instance under `inst` (to max_depth) whose name is in `names`,
	// dumped with its subtree - used to find where a weapon's sounds live.
	void DumpMatches(FILE* f, u64 inst, const std::string& path, const std::unordered_set<std::string>& names,
		int depth, int max_depth, int& budget)
	{
		if (!inst || budget <= 0 || depth > max_depth) return;
		for (const auto& c : Children(inst))
		{
			const std::string p = path + "/" + c.name;
			if (names.count(c.name))
			{
				fprintf(f, "\n-- %s\n", p.c_str());
				DumpTree(f, c.addr, c.name, 0, 4, budget);
			}
			else if (c.name != "ViewModels")
				DumpMatches(f, c.addr, p, names, depth + 1, max_depth, budget);
		}
	}

	std::string InModuleDir(const char* file)
	{
		char path[MAX_PATH]{};
		if (GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH) == 0) return file;
		const std::string dir = std::string(path) + "\\Module\\";
		CreateDirectoryA(dir.c_str(), nullptr);
		return dir + file;
	}

	// Read-only check of every skin against its weapon's template: which parts
	// would swap by name and which would not.
	void Audit()
	{
		const std::string out = InModuleDir("skins_audit.txt");
		FILE* f = nullptr;
		if (fopen_s(&f, out.c_str(), "w") || !f)
		{
			SetStatus(false, "could not write skins_audit.txt");
			return;
		}

		std::unordered_map<std::string, std::vector<Child>> wkids;
		for (const auto& w : g_weapons)
			wkids[w] = VisualChildren(FindChild(g_root.weapons, w));

		int ok = 0, partial = 0, none = 0, unknown = 0;
		for (const auto& s : g_skins)
		{
			if (s.weapon.empty() || !wkids.count(s.weapon))
			{
				++unknown;
				fprintf(f, "UNKNOWN  %s (folder %s): no weapon for this skin\n", s.name.c_str(), s.folder.c_str());
				continue;
			}
			const auto& base = wkids[s.weapon];
			const auto skids = VisualChildren(FindChild(FindChild(g_root.viewmodels, s.folder), s.name));
			std::unordered_set<std::string> bn, sn;
			for (const auto& c : base) bn.insert(c.name);
			for (const auto& c : skids) sn.insert(c.name);
			int matched = 0;
			std::string missing, extra;
			for (const auto& n : bn)
				if (sn.count(n)) ++matched;
				else missing += " " + n;
			for (const auto& n : sn)
				if (!bn.count(n)) extra += " " + n;

			const char* tag = "OK     ";
			if (skids.empty() || !matched) { tag = "NONE   "; ++none; }
			else if (!missing.empty() || !extra.empty()) { tag = "PARTIAL"; ++partial; }
			else ++ok;
			fprintf(f, "%s  %s -> %s (%s): %d/%zu matched", tag, s.name.c_str(), s.weapon.c_str(),
				s.folder.c_str(), matched, bn.size());
			if (!missing.empty()) fprintf(f, " | base only:%s", missing.c_str());
			if (!extra.empty()) fprintf(f, " | skin only:%s", extra.c_str());
			fprintf(f, "\n");
		}

		fprintf(f, "\nequipped cosmetics seen:\n");
		for (const auto& kv : g_equipped)
			fprintf(f, "  %s = %s\n", kv.first.c_str(), kv.second.empty() ? "(default)" : kv.second.c_str());
		fprintf(f, "\n%d ok, %d partial, %d no match, %d unknown weapon\n", ok, partial, none, unknown);
		fclose(f);
		SetStatus(true, "audit: %d ok, %d partial, %d none, %d unknown", ok, partial, none, unknown);
	}

	// Looks for the client's record of the equipped cosmetics: the names seen
	// on held weapons are the strings to follow.  Run it once, change the
	// equipped skin of one of those weapons in the game, and run it again: the
	// slot that changed is the record.
	void Probe()
	{
		std::vector<std::string> names;
		for (const auto& kv : g_equipped)
			if (!kv.second.empty()) names.push_back(kv.second);
		{
			std::lock_guard<std::mutex> lk(g_mx);
			for (const auto& kv : g_desired) names.push_back(kv.second);
		}
		std::sort(names.begin(), names.end());
		names.erase(std::unique(names.begin(), names.end()), names.end());
		if (names.empty())
		{
			SetStatus(false, "probe: hold a weapon that has a skin you own equipped first");
			return;
		}

		static int run = 0;
		char file[48];
		snprintf(file, sizeof file, "skins_probe_%d.txt", ++run);
		std::string summary;
		const bool ok = skinrecord::probe(names, InModuleDir(file),
			[](const char* s) { SetStatus(true, "%s", s); }, summary);
		SetStatus(ok, "%s - wrote %s", summary.c_str(), file);
	}

	void Dump()
	{
		const std::string out = InModuleDir("skins_dump.txt");

		FILE* f = nullptr;
		if (fopen_s(&f, out.c_str(), "w") || !f)
		{
			SetStatus(false, "could not write skins_dump.txt");
			return;
		}

		int budget = 6000;
		fprintf(f, "assets 0x%llx (%s)\n", (unsigned long long)g_root.assets,
			g_root.fallback ? "StarterPlayerScripts" : "PlayerScripts");

		fprintf(f, "\n== ViewModels (top level)\n");
		DumpTree(f, g_root.viewmodels, "ViewModels", 0, 1, budget);

		std::vector<std::string> weapons;
		for (const auto& kv : g_applied) weapons.push_back(kv.first);
		if (weapons.empty()) weapons.push_back("Assault Rifle");
		for (const auto& w : weapons)
		{
			fprintf(f, "\n== Weapons/%s\n", w.c_str());
			DumpTree(f, FindChild(g_root.weapons, w), w, 0, 4, budget);
			fprintf(f, "\n== ViewModels/%s (skin folder)\n", w.c_str());
			DumpTree(f, FindChild(g_root.viewmodels, w), w, 0, 1, budget);
			auto ap = g_applied.find(w);
			if (ap != g_applied.end())
			{
				auto si = g_skin_index.find(ap->second.skin);
				if (si != g_skin_index.end())
				{
					const auto& info = g_skins[si->second];
					fprintf(f, "\n== %s/%s (applied, holds the swapped-out base parts)\n",
						info.folder.c_str(), info.name.c_str());
					DumpTree(f, FindChild(FindChild(g_root.viewmodels, info.folder), info.name), info.name, 0, 4, budget);
				}
			}
		}

		{
			int assets_budget = 4000;
			fprintf(f, "\n== Assets (top level)\n");
			DumpTree(f, g_root.assets, "Assets", 0, 2, assets_budget);

			std::unordered_set<std::string> names(weapons.begin(), weapons.end());
			for (const auto& kv : g_applied)
			{
				names.insert(kv.second.skin);
				if (!kv.second.base.empty()) names.insert(kv.second.base);
			}
			for (const auto& kv : g_equipped)
				if (!kv.second.empty()) names.insert(kv.second);
			fprintf(f, "\n== Assets matches outside ViewModels (sounds etc.)\n");
			DumpMatches(f, g_root.assets, "Assets", names, 0, 4, assets_budget);
			const u64 rs_assets = FindChild(game::datamodel.find_first_child_by_class("ReplicatedStorage").address, "Assets");
			fprintf(f, "\n== ReplicatedStorage/Assets matches\n");
			DumpMatches(f, rs_assets, "ReplicatedStorage/Assets", names, 0, 4, assets_budget);
		}

		const u64 ws = game::workspace.address;
		fprintf(f, "\n== Workspace (top level)\n");
		DumpTree(f, ws, "Workspace", 0, 1, budget);
		{
			// The held weapon is built here, not under the camera.
			int live_budget = 3000;
			fprintf(f, "\n== Workspace/ViewModels (live viewmodel)\n");
			const u64 live = FindChild(ws, "ViewModels");
			DumpTree(f, live, "ViewModels", 0, 7, live_budget);
			fprintf(f, "\n== Workspace/ViewModels (values and attributes)\n");
			live_budget = 1500;
			DumpState(f, live, "ViewModels", 0, 3, live_budget);
		}
		if (game::local_player.address)
		{
			int state_budget = 4000;
			fprintf(f, "\n== LocalPlayer (values and attributes)\n");
			DumpState(f, game::local_player.address, "LocalPlayer", 0, 6, state_budget);

			const u64 chr = memory->read<u64>(game::local_player.address + Offsets::Player::Character);
			if (chr)
			{
				state_budget = 1500;
				fprintf(f, "\n== Character (values and attributes)\n");
				DumpState(f, chr, rbx::instance_t(chr).get_name(), 0, 3, state_budget);
			}

			// The hotbar icon follows the equipped cosmetic, so its tree is a hint
			// for where that choice is kept.
			const u64 gui = FindChild(game::local_player.address, "PlayerGui");
			if (gui)
			{
				int gui_budget = 2500;
				fprintf(f, "\n== PlayerGui\n");
				DumpTree(f, gui, "PlayerGui", 0, 4, gui_budget);
			}
		}
		{
			const u64 rs = game::datamodel.find_first_child_by_class("ReplicatedStorage").address;
			fprintf(f, "\n== ReplicatedStorage\n");
			int rs_budget = 1500;
			DumpTree(f, rs, "ReplicatedStorage", 0, 2, rs_budget);
		}

		fclose(f);
		SetStatus(true, "wrote skins_dump.txt in %%LOCALAPPDATA%%\\Module");
		debug::log("skins", "dump written to %s", out.c_str());
	}

	// The per-skin effects as the client holds them now (read-only): every
	// swapped effect folder's entries, the per-skin code modules, the named
	// tracers and explosions in Assets.Misc, and the name swaps in place.
	void DumpEffects()
	{
		const std::string out = InModuleDir("effects_dump.txt");
		FILE* f = nullptr;
		if (fopen_s(&f, out.c_str(), "w") || !f)
		{
			SetStatus(false, "could not write effects_dump.txt");
			return;
		}
		fprintf(f, "per-skin effects, PlayerScripts.Assets 0x%llx\n", (unsigned long long)g_root.assets);

		fprintf(f, "\n== name swaps in place\n");
		for (const auto& kv : g_applied)
			for (const NameSwap& n : kv.second.names)
				fprintf(f, "  %s -> %s: %s/%s  <->  %s/%s\n", kv.first.c_str(), kv.second.skin.c_str(),
					rbx::instance_t(ParentOf(n.a)).get_name().c_str(), rbx::instance_t(n.a).get_name().c_str(),
					rbx::instance_t(ParentOf(n.b)).get_name().c_str(), rbx::instance_t(n.b).get_name().c_str());
		for (const auto& kv : g_applied)
			for (const auto& m : kv.second.missed)
				fprintf(f, "  %s -> %s: %s keeps the equipped look (no spare name to lend)\n",
					kv.first.c_str(), kv.second.skin.c_str(), m.c_str());

		fprintf(f, "\n== per-skin code (Modules.ViewModels)\n");
		for (const auto& m : Children(FindChild(FindChild(g_root.scripts, "Modules"), "ViewModels")))
		{
			const auto kids = Children(m.addr);
			if (kids.empty()) continue;
			fprintf(f, "  %s:", m.name.c_str());
			for (const auto& k : kids) fprintf(f, " %s |", k.name.c_str());
			fprintf(f, "\n");
		}

		int budget = 20000;
		fprintf(f, "\n== named effects in Assets.Misc (chosen by code)\n");
		for (const auto& c : Children(FindChild(g_root.assets, "Misc")))
			if (ClassOf(c.addr) != "Folder" && (c.name.find("Tracer") != std::string::npos
				|| c.name.find("Explosion") != std::string::npos || c.name.find("Trail") != std::string::npos))
				DumpTree(f, c.addr, c.name, 1, 4, budget);

		for (const char* path : kEffectFolders)
		{
			fprintf(f, "\n== %s (looked up by the equipped name, Default as fallback)\n", path);
			for (const auto& c : Children(EffectFolder(path)))
				DumpTree(f, c.addr, c.name, 1, 4, budget);
		}
		fclose(f);
		SetStatus(true, "wrote effects_dump.txt in %%LOCALAPPDATA%%\\Module");
	}

	void Reset(const char* why)
	{
		// The old tree is gone: forget it without writing into it.  Within the
		// same DataModel the instances are still alive (a donor in
		// StarterPlayerScripts outlives a rebuilt Assets folder), so names and
		// models are traded back where both still hold what the swap left.
		if (g_root.datamodel && g_root.datamodel == game::datamodel.address)
			for (const auto& kv : g_applied)
			{
				const Applied& ap = kv.second;
				if (ap.a && memory->read<u64>(ap.a + Offsets::Instance::ChildrenStart) == ap.vb
					&& memory->read<u64>(ap.b + Offsets::Instance::ChildrenStart) == ap.va)
					SwapContents(ap.a, ap.b);
				for (auto n = kv.second.names.rbegin(); n != kv.second.names.rend(); ++n)
					if (memory->read<u64>(n->a + kNamePtr) == n->pb && memory->read<u64>(n->b + kNamePtr) == n->pa)
						SwapNames(n->a, n->b);
				for (auto m = kv.second.moves.rbegin(); m != kv.second.moves.rend(); ++m)
					if (m->partner && ParentOf(m->inst) == m->to && ParentOf(m->partner) == m->from)
						SwapSlots(m->inst, m->partner);
			}
		g_applied.clear();
		g_retry.clear();
		g_folders.clear();
		g_class_cache.clear();
		g_fp_begin = g_fp_end = 0;
		// The definition redirects live in the game's Lua data, not in this
		// tree, so they are kept (and restored the usual way).
		g_def_retry.clear();
		g_donors.clear();
		g_donors_built = false;
		g_root = {};
		{
			std::lock_guard<std::mutex> lk(g_mx);
			g_pending.clear();   // a new server loads code afresh
		}
		Publish();
		debug::log("skins", "asset root reset (%s)", why);
	}
}

const char* skinchanger::category_of(const std::string& weapon)
{
	auto it = CategoryMap().find(weapon);
	return it == CategoryMap().end() ? "Utility" : it->second;
}

const char* const* skinchanger::categories() { return kCategories; }
int skinchanger::category_count() { return (int)(sizeof kCategories / sizeof kCategories[0]); }

unsigned skinchanger::catalog_version()
{
	std::lock_guard<std::mutex> lk(g_mx);
	return g_catalog.version;
}

void skinchanger::copy_catalog(Catalog& out)
{
	std::lock_guard<std::mutex> lk(g_mx);
	out = g_catalog;
}

std::vector<skinchanger::AppliedInfo> skinchanger::applied()
{
	std::lock_guard<std::mutex> lk(g_mx);
	return g_published;
}

std::string skinchanger::status(bool* ok)
{
	std::lock_guard<std::mutex> lk(g_mx);
	if (ok) *ok = g_status_ok;
	return g_status;
}

skinchanger::PickReport skinchanger::pick_report()
{
	std::lock_guard<std::mutex> lk(g_mx);
	return g_report;
}

namespace
{
	std::mutex g_fav_mx;
	std::unordered_set<std::string> g_favs;
}

bool skinchanger::is_favourite(const std::string& name)
{
	std::lock_guard<std::mutex> lk(g_fav_mx);
	return g_favs.count(name) != 0;
}

void skinchanger::toggle_favourite(const std::string& name)
{
	std::lock_guard<std::mutex> lk(g_fav_mx);
	if (!g_favs.erase(name)) g_favs.insert(name);
}

std::string skinchanger::save_favourites()
{
	std::vector<std::string> names;
	{
		std::lock_guard<std::mutex> lk(g_fav_mx);
		names.assign(g_favs.begin(), g_favs.end());
	}
	std::sort(names.begin(), names.end());
	std::string out;
	for (const auto& n : names) { if (!out.empty()) out += '|'; out += n; }
	return out;
}

void skinchanger::load_favourites(const std::string& text)
{
	std::unordered_set<std::string> favs;
	std::size_t at = 0;
	while (at <= text.size())
	{
		std::size_t bar = text.find('|', at);
		if (bar == std::string::npos) bar = text.size();
		if (bar > at) favs.insert(text.substr(at, bar - at));
		at = bar + 1;
	}
	std::lock_guard<std::mutex> lk(g_fav_mx);
	g_favs = std::move(favs);
}

const char* skinchanger::skin_extras(const std::string& skin) { return skincode::extras_of(skin); }

void skinchanger::request_wrap(const std::string& weapon, const std::string& wrap)
{
	{
		std::lock_guard<std::mutex> lk(g_mx);
		g_wrap_desired[weapon] = wrap;
		g_wrap_seq[weapon] = ++g_wrap_clock;
	}
	g_wrap_dirty = true;
}

std::string skinchanger::skin_rarity(const std::string& skin)
{
	static bool loaded = false;
	if (!loaded) { loaded = true; LoadRarities(); }
	std::lock_guard<std::mutex> lk(g_mx);
	auto it = g_skin_rarity.find(skin);
	return it == g_skin_rarity.end() ? std::string() : it->second;
}

void skinchanger::load_preview_catalog()
{
	// --ui-preview only: weapons and skins from the built-in tables, so the
	// Cosmetics page and window have something to show without a game.
	std::vector<std::string> weapons;
	for (const auto& c : kWeaponCategories) weapons.emplace_back(c.weapon);
	std::sort(weapons.begin(), weapons.end());
	std::vector<skinchanger::SkinInfo> skins;
	for (const auto& o : kSkinOwners)
		skins.push_back({ std::string(o.skin), std::string(o.weapon), std::string(o.weapon) });
	std::sort(skins.begin(), skins.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
	g_weapons = std::move(weapons);
	g_skins = std::move(skins);
	g_skin_index.clear();
	for (std::size_t i = 0; i < g_skins.size(); ++i) g_skin_index.emplace(g_skins[i].name, i);
	PublishCatalog();
}

void skinchanger::request_wrap_all(const std::string& wrap, const std::vector<std::string>& weapons)
{
	{
		std::lock_guard<std::mutex> lk(g_mx);
		const unsigned t = ++g_wrap_clock;
		for (const std::string& w : weapons)
		{
			g_wrap_desired[w] = wrap;
			g_wrap_seq[w] = t;
		}
	}
	g_wrap_dirty = true;
}

std::string skinchanger::wrap_equipped(const std::string& weapon)
{
	std::lock_guard<std::mutex> lk(g_mx);
	for (const auto& r : g_wrap_equipped_pub) if (r.first == weapon) return r.second;
	return {};
}

std::vector<std::string> skinchanger::wrap_sharing(const std::string& weapon)
{
	std::lock_guard<std::mutex> lk(g_mx);
	std::string mine;
	for (const auto& r : g_wrap_equipped_pub) if (r.first == weapon) mine = r.second;
	std::vector<std::string> out;
	if (mine.empty()) return out;
	for (const auto& r : g_wrap_equipped_pub) if (r.first != weapon && r.second == mine) out.push_back(r.first);
	return out;
}

void skinchanger::request_wrap_clear(const std::string& weapon)
{
	{
		std::lock_guard<std::mutex> lk(g_mx);
		g_wrap_desired.erase(weapon);
	}
	g_wrap_dirty = true;
}

void skinchanger::request_wrap_clear_all()
{
	{
		std::lock_guard<std::mutex> lk(g_mx);
		g_wrap_desired.clear();
	}
	g_wrap_dirty = true;
}

void skinchanger::request_wrap_refresh() { g_wrap_dirty = true; }

std::string skinchanger::wrap_pick(const std::string& weapon)
{
	std::lock_guard<std::mutex> lk(g_mx);
	auto it = g_wrap_desired.find(weapon);
	return it == g_wrap_desired.end() ? std::string() : it->second;
}

std::vector<skinchanger::WrapRow> skinchanger::wrap_rows()
{
	std::lock_guard<std::mutex> lk(g_mx);
	return g_wrap_rows;
}

std::string skinchanger::wrap_status(bool* ok)
{
	std::lock_guard<std::mutex> lk(g_mx);
	if (ok) *ok = g_wrap_status_ok;
	return g_wrap_status;
}

std::string skinchanger::save_wraps()
{
	std::lock_guard<std::mutex> lk(g_mx);
	return picktext::format(g_wrap_desired);
}

void skinchanger::load_wraps(const std::string& text)
{
	auto picks = picktext::parse(text);
	{
		std::lock_guard<std::mutex> lk(g_mx);
		g_wrap_desired = std::move(picks);
		g_wrap_seq.clear();   // the loaded set has no pick order of its own
	}
	g_wrap_dirty = true;
}

std::vector<skinchanger::PendingCode> skinchanger::pending_code()
{
	std::lock_guard<std::mutex> lk(g_mx);
	return g_pending;
}

std::string skinchanger::held_weapon()
{
	std::lock_guard<std::mutex> lk(g_mx);
	return g_held_published;
}

void skinchanger::request_apply(const std::string& weapon, const std::string& skin)
{
	std::lock_guard<std::mutex> lk(g_mx);
	g_desired[weapon] = skin;
	g_desired_changed = true;
	g_queue.push_back({ Cmd::Apply, weapon, skin });
}

void skinchanger::request_restore(const std::string& weapon)
{
	std::lock_guard<std::mutex> lk(g_mx);
	g_desired.erase(weapon);
	g_desired_changed = true;
	g_queue.push_back({ Cmd::Restore, weapon, {} });
}

void skinchanger::request_restore_all()
{
	std::lock_guard<std::mutex> lk(g_mx);
	g_desired.clear();
	g_desired_changed = true;
	g_queue.push_back({ Cmd::RestoreAll, {}, {} });
}

void skinchanger::request_rescan()
{
	std::lock_guard<std::mutex> lk(g_mx);
	g_queue.push_back({ Cmd::Rescan, {}, {} });
}

void skinchanger::request_respawn()
{
	std::lock_guard<std::mutex> lk(g_mx);
	g_queue.push_back({ Cmd::Respawn, {}, {} });
}

void skinchanger::request_dump() {}

void skinchanger::request_audit() {}

void skinchanger::request_effects_dump() {}

void skinchanger::request_probe() {}

void skinchanger::note_ui_open()
{
	g_ui_seen = GetTickCount();
}

std::string skinchanger::save_selections()
{
	std::lock_guard<std::mutex> lk(g_mx);
	return picktext::format(g_desired);
}

void skinchanger::load_selections(const std::string& text)
{
	auto picks = picktext::parse(text);
	std::lock_guard<std::mutex> lk(g_mx);
	g_desired = std::move(picks);
	g_desired_changed = true;
}

namespace
{
	BOOL WINAPI OnConsoleClose(DWORD type)
	{
		if (type == CTRL_CLOSE_EVENT || type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT
			|| type == CTRL_LOGOFF_EVENT || type == CTRL_SHUTDOWN_EVENT)
			skinchanger::shutdown();
		return FALSE;
	}
}

void skinchanger::shutdown()
{
	int expected = 0;
	if (!g_quit.compare_exchange_strong(expected, 1) && expected == 2) return;
	// Cap wait — exit must not hang for seconds if the worker stalls.
	for (int i = 0; i < 40 && g_quit.load() != 2; ++i) Sleep(5);
}

void skinchanger::run()
{
	SetConsoleCtrlHandler(OnConsoleClose, TRUE);

	bool was_enabled = false;
	DWORD check_at = 0;

	for (;;)
	{
		using namespace std::chrono_literals;
		std::this_thread::sleep_for(50ms);
		game::refresh();
		if (!Rivals::IsRivals())
			continue;

		// The definition redirects outlive Module in the game's memory, so
		// they are put back before it goes.
		if (g_quit.load() == 1)
		{
			try { RestoreAll(); RestoreWraps(); WriteJournal(); } catch (...) {}
			g_quit = 2;
			return;
		}

		try
		{
			std::deque<Request> work;
			bool desired_changed = false;
			{
				std::lock_guard<std::mutex> lk(g_mx);
				work.swap(g_queue);
				desired_changed = g_desired_changed;
				g_desired_changed = false;
			}
			// Picks set while there is no game to apply them to (a config
			// loaded at start, or in the menu between matches) wait here
			// until there is, instead of being dropped with this tick.
			static bool picks_pending = false;
			if (desired_changed) picks_pending = true;
			desired_changed = picks_pending;

			if (!game::datamodel.address)
			{
				if (g_root.valid()) Reset("no datamodel");
				continue;
			}
			static bool journal_checked = false;
			if (!journal_checked) { journal_checked = true; UndoJournal(); }

			// A new DataModel is a new game world (joining a match teleports to
			// another place): the old Lua state, its definition tables and the
			// strings they were keyed by are gone.  The redirects into it are
			// dropped without writing into the old memory, and the remembered
			// string addresses are forgotten.  Before this they were kept: the
			// old memory still read back as the right names, so every redirect
			// in the match looked up the lobby's strings and failed ("no
			// definitions", 1,080 times in the 19:51 log) until Module was
			// ejected and reopened, which is what started it with none.
			static u64 s_world = 0;
			if (game::datamodel.address != s_world)
			{
				if (s_world)
				{
					const std::size_t defs = g_over.size(), wraps = g_wrap_over.size();
					g_over.clear();
					g_wrap_over.clear();
					g_def_retry.clear();
					g_wrap_retry.clear();
					skinrecord::forget_heap();
					WriteJournal();
					picks_pending = true;
					debug::log("skins", "new game world: %zu skin and %zu wrap redirects belonged to the last one, applying the picks again", defs, wraps);
				}
				s_world = game::datamodel.address;
			}

			const DWORD now = GetTickCount();
			const bool ui_open = now - g_ui_seen < 1000;
			const bool enabled = settings::skins::enabled;

			// Root check twice a second, or right away when there is work.
			if (!work.empty() || desired_changed || (int)(now - check_at) >= 500)
			{
				check_at = now;
				if (!StillValid(g_root))
				{
					if (g_root.valid()) Reset("viewmodels rebuilt");
					g_root = Resolve();
					if (g_root.valid())
					{
						Scan();
						debug::log("skins", "asset root 0x%llx", (unsigned long long)g_root.assets);
					}
					else
						SetStatus(false, "Join a match to apply picks. Save a config to keep them.");
				}
				else if (ui_open && (int)(now - g_scan_at) >= 3000)
					Scan();
			}

			// Card thumbnails: the icon ids of every skin and weapon, read once
			// per catalogue while the menu is open (two heap passes), handed to
			// the thumbnail cache (which keeps them in thumbs\index.tsv).  It is
			// a read only, so it runs before the viewmodel check: in the lobby
			// there are no viewmodels, but the item definitions can be there.
			{
				static unsigned images_for = 0;
				static DWORD images_at = 0;
				unsigned version = 0;
				{
					std::lock_guard<std::mutex> lk(g_mx);
					version = g_catalog.version;
				}
				// A miss (definitions not loaded yet) tries again after 10 s.
				if (ui_open && version && version != images_for && (int)(now - images_at) >= 10000)
				{
					images_at = now;
					std::vector<std::string> names(g_weapons.begin(), g_weapons.end());
					for (const auto& s : g_skins) names.push_back(s.name);
					if (!names.empty())
					{
						std::unordered_map<std::string, std::string> rar;
						auto ids = skinrecord::read_images(names, &rar);
						debug::log("skins", "icon ids for %zu of %zu weapons and skins, %zu rarities", ids.size(), names.size(), rar.size());
						if (!ids.empty()) { images_for = version; itemthumbs::set_ids(std::move(ids)); }
						if (!rar.empty()) StoreRarities(std::move(rar));
					}
				}
			}

			if (!g_root.valid()) continue;

			bool force = false;

			// A pick that went into a template the game no longer clones from
			// (the equipped cosmetic changed) is moved to the new one.  The
			// inventory is read 4 times a second and says so before the
			// weapon is built; the held viewmodel is the fallback while the
			// inventory cannot be found.
			static DWORD inventory_at = 0;
			std::vector<std::string> equip_changed;
			if ((int)(now - inventory_at) >= 250)
			{
				inventory_at = now;
				if (ReadInventory(true)) equip_changed = ObserveInventory();
				if (enabled && !g_root.fallback && !g_applied.empty()) VerifyHeld();
				if (ui_open)
				{
					std::string held = HeldWeapon().weapon;
					std::lock_guard<std::mutex> lk(g_mx);
					g_held_published = std::move(held);
				}
			}
			if (!g_inventory_ok) equip_changed = ObserveEquipped();
			for (const std::string& w : equip_changed)
			{
				if (g_over.count(w)) force = true;   // the definition entry to redirect changed too
				// A pick held back as half a set may be whole on the new loadout.
				if (g_unsafe.erase(w)) { g_retry.erase(w); force = true; }
				auto ap = g_applied.find(w);
				if (ap == g_applied.end() || ap->second.base == g_equipped[w]) continue;
				RestoreSwaps(w);
				g_retry.erase(w);
				force = true;
				// The game may build the new loadout before the picks are
				// moved onto it; a respawn rebuilds it with them.
				SetStatus(true, "%s loadout changed - picks moved over, press Respawn to Apply", w.c_str());
			}
			bool respawn = false;
			for (const Request& r : work)
			{
				switch (r.cmd)
				{
				case Cmd::Rescan:
					Scan();
					SetStatus(true, "%zu weapons, %zu skins", g_weapons.size(), g_skins.size());
					break;
				case Cmd::Apply:
					g_retry.erase(r.weapon);
					g_def_retry.erase(r.weapon);
					if (g_skin_index.find(r.skin) == g_skin_index.end()) Scan();
					force = true;
					break;
				case Cmd::Dump: case Cmd::Audit: case Cmd::Probe: case Cmd::Effects: break;
				case Cmd::Restore:
					Restore(r.weapon);
					SetStatus(true, "%s restored", r.weapon.c_str());
					break;
				case Cmd::RestoreAll:
					RestoreAll();
					SetStatus(true, "all weapons restored");
					break;
				case Cmd::Respawn:
					respawn = true;
					break;
				}
			}


			// The wrap changer runs whatever the skin changer is set to.
			{
				static DWORD wraps_at = 0;
				if (g_wrap_dirty.exchange(false) || (int)(now - wraps_at) >= 1000)
				{
					wraps_at = now;
					if (ReconcileWraps()) WriteJournal();
				}
			}

			if (!enabled)
			{
				if (was_enabled || !g_applied.empty() || !g_over.empty())
				{
					RestoreAll();
					Publish();
					SetStatus(true, "off - weapons restored");
				}
				was_enabled = false;
				{
					std::lock_guard<std::mutex> lk(g_mx);
					g_pending.clear();
				}
				if (respawn) Respawn();   // back to the real skins
				continue;
			}

			// Nothing is swapped in StarterPlayerScripts: the game copies it into
			// PlayerScripts at join, so a swap made there is copied too and the
			// pick applied on the copy swaps it straight back (default model,
			// picked icon: 19:12 test).  Picks wait for PlayerScripts' own copy.
			if (g_root.fallback)
			{
				std::size_t picks = 0;
				{
					std::lock_guard<std::mutex> lk(g_mx);
					picks = g_desired.size();
				}
				if (picks) SetStatus(true, "waiting for your scripts to load before applying %zu pick(s)", picks);
				continue;
			}

			if (!was_enabled) { force = true; g_retry.clear(); }
			was_enabled = true;

			static DWORD checked_at = 0;
			if ((int)(now - checked_at) >= 2000)
			{
				checked_at = now;
				if (CheckSwaps()) force = true;
				RefreshPending();
			}

			// Picks loaded from a config, or kept from the last match, only come
			// back by themselves when Re-apply is on; a pick made in the menu
			// always goes through.
			// Applied definition swaps are kept checked whatever Re-apply says.
			// The catalogue gained skins (a match streamed them in): picks
			// that were waiting for them get their tries back.
			if (g_catalog_grew)
			{
				g_catalog_grew = false;
				if (desired_changed || settings::skins::auto_reapply) { g_retry.clear(); g_def_retry.clear(); }
			}
			if (force || desired_changed || settings::skins::auto_reapply || !g_over.empty())
			{
				Reconcile(force || desired_changed);
				picks_pending = false;
			}
			else if (!work.empty())
				Publish();
			// After the picks are in, so a pick made just before is on the new spawn.
			if (respawn) Respawn();
		}
		catch (...)
		{
			SetStatus(false, "error - rescanning");
			g_root = {};
		}
	}
}
