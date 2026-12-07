#pragma once

#include <string>
#include <vector>

// Client-side weapon skin changer for Rivals.
//
// The weapon viewmodels the client clones from live under
// LocalPlayer.PlayerScripts.Assets.ViewModels: `Weapons/<weapon>` holds the
// base models and every other folder holds skins.  Applying a skin swaps the
// same-named Models between the two by editing the children vectors, so the
// next time the weapon is equipped the client clones the skinned one.  Only
// the local client sees it.
//
// The worker thread owns every read and write of the instance tree; the menu
// only queues requests and reads published copies, so nothing here blocks a
// frame on remote memory.
namespace skinchanger
{
	struct SkinInfo
	{
		std::string name;
		std::string folder;   // the ViewModels folder it was found in
		std::string weapon;   // the weapon it was made for, empty when unknown
	};

	struct Catalog
	{
		unsigned version = 0;
		std::vector<std::string> weapons;   // sorted
		std::vector<SkinInfo>    skins;     // sorted by name
	};

	struct AppliedInfo
	{
		std::string weapon;
		std::string skin;
		int parts = 0;
		bool pending_code = false;
	};

	void run();

	// Puts back everything applied (part swaps and definition redirects)
	// and stops the worker; waits up to a few seconds.  Called on unload and
	// when the console closes.
	void shutdown();

	// Menu side.  All of these are cheap and safe from the render thread.
	const char* category_of(const std::string& weapon);
	const char* const* categories();
	int category_count();

	unsigned catalog_version();
	void copy_catalog(Catalog& out);
	std::vector<AppliedInfo> applied();
	std::string status(bool* ok);

	// The weapon in hand, empty when none; kept fresh while the page is open.
	std::string held_weapon();

	// How the picks (from the menu or a loaded config) stand against the
	// game's skin catalogue: on = applied, waiting = known but not on yet
	// (still being applied, or the skin streams in later), missing = the
	// catalogue is loaded and has no such weapon or skin.  Missing picks are
	// kept, not dropped, so they come back if the skin turns up.
	struct PickReport
	{
		int picked = 0, on = 0, waiting = 0, missing = 0;
		bool catalog_ready = false;
		std::string missing_names;   // "Weapon: Skin, ..." (first few)
	};
	PickReport pick_report();

	// Picks whose own code the game has not loaded in this server, on a
	// weapon whose default runs the folder's code (Keyper on the Sniper,
	// Milk & Cookies on the Medkit, ...): their coded extras, or the whole
	// pick for the ones listed in skin-audit-report.md, wait for the
	// owned-skin step.  `loaded` flips once that step has loaded the code,
	// while an owned skin is still equipped (switch back to the default now).
	// Rebuilt from the live tree every 2 s, so a new server starts empty of
	// loaded entries.
	struct PendingCode
	{
		std::string weapon, skin;
		std::string equipped;   // the owned skin equipped on the weapon, empty for the default
		bool loaded = false;
		bool blocks = false;    // nothing of the pick goes on the default until then
		std::string extras;     // what its code adds ("bullet trail", "sounds"), see SkinCodeExtras.h
	};
	std::vector<PendingCode> pending_code();

	// Wrap changer (Misc > Wrap Changer): shows a picked wrap in place of the
	// wrap equipped on a weapon, by swapping the two cosmetic-library entries
	// (journaled, undone on unpick, when disabled and on close).  A weapon with
	// no wrap equipped has nothing for the client to draw, so it is reported.
	// settings::wraps holds Enabled, Apply to All and its wrap.
	struct WrapRow
	{
		std::string weapon, equipped, pick;
		bool on = false;
		std::string note;
	};
	// A weapon's explicit "No Wrap": its own equipped wrap stays, and it is
	// saved as such ("Weapon:-"), unlike a weapon with no pick at all.
	inline constexpr const char* kNoWrap = "-";
	void request_wrap(const std::string& weapon, const std::string& wrap);
	// A skin's rarity from the game's item info ("Legendary" ...), "" when
	// not read yet (cached in thumbs\rarity.tsv between runs).
	std::string skin_rarity(const std::string& skin);
	// Developer --ui-preview: a catalogue from the built-in tables (no game).
	void load_preview_catalog();
	// One-shot: sets `wrap` as the pick of every weapon listed.
	void request_wrap_all(const std::string& wrap, const std::vector<std::string>& weapons);
	// The wrap equipped on a weapon in the player's loadout ("" when none or
	// not read yet), and the other weapons wearing the same one: those share
	// one swap, so they cannot show different picks.
	std::string wrap_equipped(const std::string& weapon);
	std::vector<std::string> wrap_sharing(const std::string& weapon);
	void request_wrap_clear(const std::string& weapon);
	void request_wrap_clear_all();
	void request_wrap_refresh();   // after Apply to All or its wrap changed
	std::string wrap_pick(const std::string& weapon);   // "" when none
	std::vector<WrapRow> wrap_rows();
	std::string wrap_status(bool* ok);
	// Config bridge, "Weapon:Wrap|..." like the skin picks.
	std::string save_wraps();
	void load_wraps(const std::string& text);

	// Favourite skins and wraps (the menu's star), saved as "sk.favs":
	// names joined with '|'.
	bool is_favourite(const std::string& name);
	void toggle_favourite(const std::string& name);
	std::string save_favourites();
	void load_favourites(const std::string& text);

	// What a skin's own code adds on a weapon ("bullet trail", "sounds"),
	// read from the client's scripts (SkinCodeExtras.h); nullptr for none.
	const char* skin_extras(const std::string& skin);

	void request_apply(const std::string& weapon, const std::string& skin);
	void request_restore(const std::string& weapon);
	void request_restore_all();
	void request_rescan();

	// Resets the character (Esc, R, Enter, with Roblox put in front of the
	// menu) so the next spawn is built with the picks.  The held weapon is
	// built once per spawn, so this is what makes a pick show at once.
	void request_respawn();

	// Writes the asset tree, the applied weapons and the live camera viewmodel
	// to skins_dump.txt in %LOCALAPPDATA%\Module, for diagnosing a skin that
	// applies but does not show.
	void request_dump();

	// Checks every skin against its weapon's template (read-only) and writes
	// skins_audit.txt in %LOCALAPPDATA%\Module.
	void request_audit();

	// Writes the per-skin shot effects (muzzle flashes, projectiles, tracers,
	// explosions, per-skin code) and the name swaps in place to
	// effects_dump.txt in %LOCALAPPDATA%\Module.  Read-only.
	void request_effects_dump();

	// Read-only scan of the game's Lua heap for where it keeps the equipped
	// cosmetics (the ones seen on held weapons, plus the picks); writes
	// skins_probe_<n>.txt in %LOCALAPPDATA%\Module.
	void request_probe();

	// Called every frame the Skin Changer page is drawn, so the catalog is kept
	// fresh only while someone is looking at it.
	void note_ui_open();

	// Config bridge: the picks are stored as "Weapon:Skin|Weapon:Skin" by name,
	// so a config survives a rescan, a new match or a game update that
	// reorders the folders.
	std::string save_selections();
	void load_selections(const std::string& text);
}
