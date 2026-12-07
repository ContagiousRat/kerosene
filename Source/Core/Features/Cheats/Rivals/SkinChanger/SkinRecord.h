#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// Skin definitions through the game's own Lua data.
//
// The client looks a held weapon up by the name of its equipped cosmetic (or
// the weapon's name when the default is on) in dictionaries that live for the
// whole session: the viewmodel definitions ({Image, Animations,
// RootPartOffset, ...}) and the item info ({Image, Rarity, Description,
// ...}).  Pointing the equipped name's entries at the picked skin's gives the
// held weapon that skin's animations, placement, sounds and hotbar icon, and
// it survives respawns and new rounds because those tables are never rebuilt.
// The model itself is still cloned from the equipped cosmetic's template, so
// the part swaps in SkinChanger.cpp supply it.  Measured live: with Pearl
// Rifle equipped and its entries pointed at AKEY-47's, a respawn drew the
// Pearl Rifle model with AKEY-47's icon, animations and sounds.
//
// (The per-spawn equipped-item records, {ObjectID, Charm, Name, Skin}, also
// carry the name, but the server hands out fresh ones on every spawn and the
// client builds the viewmodel from them straight away, so rewriting them
// loses that race.)
//
// Nothing here depends on the client's Luau struct offsets (they are not in
// sdk/offsets.h for this build).  The layouts below were read off the live
// heap:
//   TString  tag 6 at +2, hash at +16, len at +20, text at +24, NUL after
//   TValue   value at +0, tag at +12 (low 4 bits)
//   node     value TValue at +0, key at +16, key tag at +28 (low 4 bits)
//   table    tag 7 at +2, lsizenode at +6, node array at +32
// Strings and tables are never allocated or changed; only 8-byte value
// pointers are swapped, between objects the game already holds.
namespace skinrecord
{
	struct Write
	{
		std::uint64_t slot;    // address of the TValue's value pointer
		std::uint64_t orig;    // what it held before
		std::uint64_t value;   // what was written
	};

	// Points every definition entry keyed `from` at the entry keyed `to` in
	// the dictionaries that hold both (only tables whose definitions carry an
	// Image key, so weapon stats are never touched).  Blocks for two heap
	// passes (a few seconds).  `writes` holds what was changed.  With
	// `skip_animations` the viewmodel definitions (the ones carrying an
	// Animations key) are left alone and only the rest (item info: icon,
	// rarity) is redirected.
	bool redirect_defs(const std::string& from, const std::string& to,
		std::vector<Write>& writes, std::string& why, bool skip_animations = false);

	// redirect_defs for several pairs in the same two heap passes (one pass
	// per pair took about 2 s each, so a restored set of 9 picks took 18 s
	// to get its animations and sounds while the models were already in).
	// A name used by more than one pair is redirected in its own call, since
	// the second pair would read slots the first one just traded.
	struct DefPair
	{
		std::string from, to;
		bool skip_animations = false;
		std::vector<Write> writes;   // out
		std::string why;             // out, when !ok
		bool ok = false;             // out
	};
	void redirect_defs_many(std::vector<DefPair>& pairs);

	// Forgets every remembered string and table address.  For a new game
	// world (a new DataModel): the old Lua state's memory can still read back
	// as the same names, so the cache would keep pointing into it.
	void forget_heap();

	// The player's replicated data keeps one entry per owned weapon in
	// WeaponInventory: {Name = <weapon>, Skin = {Name = <skin>}, Charm, ...},
	// with no Skin key while the default is on.  It changes the moment a
	// loadout is edited, before anything is built from it.
	struct Equip
	{
		std::string weapon;
		std::string skin;   // empty for the default
		// The wrap equipped on it, {Wrap = {Name = <wrap>}} like Skin and Charm
		// (the client's viewmodel reads the item's "Wrap"); empty for none.
		std::string wrap;
	};

	// The icon asset id (digits of the definitions' "Image") for each of
	// `names` that has one: item info and viewmodel definitions.  Read-only,
	// two heap passes.  Used for the menu's thumbnails.
	// Also fills "rarities" (name -> "Legendary" ...) from the same tables when given.
	std::unordered_map<std::string, std::string> read_images(const std::vector<std::string>& names,
		std::unordered_map<std::string, std::string>* rarities = nullptr);

	// Reads every entry of the list found last (a few dozen small reads);
	// with `rediscover`, first finds the list again with one heap pass.
	// Only the menus and hotbar icons follow this list; the held weapon is
	// built from the per-spawn records.
	bool read_inventory(std::vector<Equip>& out, bool rediscover);

	// The value slots of the viewmodel definitions (the entries carrying
	// Animations) keyed `name`, as they are now.
	// The client rebuilds these dictionaries on a loadout change, so a
	// redirect whose slots are no longer among them is stale.  Two heap
	// passes.
	std::vector<std::uint64_t> def_slots(const std::string& name);

	// True while every slot still holds what was written into it.
	bool still_applied(const std::vector<Write>& writes);

	// Puts the originals back wherever the slot still holds what was written.
	void restore(const std::vector<Write>& writes);

	// Scans the game's private heap for the interned strings in `names`, every
	// table slot holding one, the tables those slots belong to and two levels
	// of parents, and writes it all to `path`.  Read-only.  `progress` gets a
	// short status line between passes.  Returns false when nothing could be
	// scanned.
	bool probe(const std::vector<std::string>& names, const std::string& path,
		void (*progress)(const char*), std::string& summary);
}
