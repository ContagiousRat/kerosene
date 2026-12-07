#pragma once

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

// Which swaps the wrap changer should hold, from each weapon's pick and the
// wrap equipped on it.  The game draws a weapon's wrap by the equipped wrap's
// name, and a swap makes two library entries trade values, so it acts both
// ways: every weapon wearing the equipped name shows the pick, and every
// weapon wearing the pick's name would show the equipped wrap.  The plan:
// - all weapons wearing one wrap share one slot; the most recent pick takes
//   it (an explicit No Wrap, "-", is a pick that keeps the slot as it is);
// - a swap whose target is a wrap some other weapon is wearing is refused,
//   because that weapon would silently change.
// Header-only and free of game state so tools\config_test.cpp checks the exact
// code Module runs.
namespace wrapplan
{
	inline constexpr const char* kNoWrap = "-";

	struct Item { std::string weapon, equipped; };

	enum class Note { NoneEquipped, AlreadyWearing, IsSkin, Shared, Clash, Pending, Kept };

	struct Row
	{
		std::string weapon, equipped, pick;
		Note note = Note::Pending;
		std::string shared_with;   // Shared / Clash: the other weapon involved
		std::string shown;         // Shared: what this weapon shows instead
	};

	// `is_skin(name)`: a name that is also a skin is never swapped.
	template <class IsSkin>
	inline std::unordered_map<std::string, std::string> plan(
		const std::vector<Item>& inventory,
		const std::unordered_map<std::string, std::string>& picks,
		const std::unordered_map<std::string, unsigned>& seq,
		IsSkin is_skin,
		std::vector<Row>& rows)
	{
		std::unordered_map<std::string, std::string> want;    // equipped -> pick
		std::unordered_map<std::string, std::string> owner;   // equipped -> weapon holding its slot
		std::unordered_map<std::string, std::string> worn;    // wrap name -> a weapon wearing it
		rows.clear();
		for (const Item& e : inventory)
			if (!e.equipped.empty()) worn.emplace(e.equipped, e.weapon);

		std::vector<std::size_t> order(inventory.size());
		for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
		auto when = [&](const std::string& w) { auto it = seq.find(w); return it == seq.end() ? 0u : it->second; };
		std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
			const unsigned wa = when(inventory[a].weapon), wb = when(inventory[b].weapon);
			if (wa != wb) return wa > wb;
			return inventory[a].weapon < inventory[b].weapon;   // stable whatever the loadout order
		});

		for (std::size_t oi : order)
		{
			const Item& e = inventory[oi];
			auto pk = picks.find(e.weapon);
			if (pk == picks.end() || pk->second.empty()) continue;
			const std::string& target = pk->second;
			Row row{ e.weapon, e.equipped, target };
			if (target == kNoWrap)
			{
				// Keeps its own wrap: holds the slot unless a later pick took it.
				if (e.equipped.empty()) continue;
				if (auto o = owner.find(e.equipped); o != owner.end())
				{
					auto w = want.find(e.equipped);
					if (w != want.end() && w->second != e.equipped)
					{
						row.note = Note::Shared; row.shared_with = o->second; row.shown = w->second;
						rows.push_back(std::move(row));
					}
					continue;
				}
				owner.emplace(e.equipped, e.weapon);
				want.emplace(e.equipped, e.equipped);   // a hold, not a swap (removed below)
				continue;
			}
			if (e.equipped.empty()) row.note = Note::NoneEquipped;
			else if (e.equipped == target) row.note = Note::AlreadyWearing;
			else if (is_skin(target) || is_skin(e.equipped)) row.note = Note::IsSkin;
			else if (auto o = owner.find(e.equipped); o != owner.end())
			{
				const std::string& shown = want[e.equipped];
				if (shown == target) row.note = Note::Pending;   // same pick as the holder
				else { row.note = Note::Shared; row.shared_with = o->second; row.shown = shown; }
			}
			else if (auto wr = worn.find(target); wr != worn.end())
			{
				// Another weapon wears the pick: the trade would change it.
				row.note = Note::Clash; row.shared_with = wr->second;
			}
			else
			{
				// A pick already used by another swap would chain two swaps
				// through one entry, and the value-checked undo could then
				// leave one entry swapped.
				bool clash = false;
				for (const auto& kv : want)
					if (kv.second == target || kv.second == e.equipped) clash = true;
				if (clash) row.note = Note::Clash;
				else { want[e.equipped] = target; owner.emplace(e.equipped, e.weapon); row.note = Note::Pending; }
			}
			rows.push_back(std::move(row));
		}
		// Holds are not swaps.
		for (auto it = want.begin(); it != want.end();)
		{
			if (it->first == it->second) it = want.erase(it);
			else ++it;
		}
		return want;
	}
}
