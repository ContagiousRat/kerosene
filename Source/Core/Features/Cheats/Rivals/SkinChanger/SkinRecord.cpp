#define NOMINMAX
#include "SkinRecord.h"

#include "Compat/memory.h"
#include "Compat/offsets.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <Windows.h>

namespace
{
	using u64 = std::uint64_t;
	using u8 = std::uint8_t;

	// ---- heap walk ---------------------------------------------------------------
	//
	// The Luau heap lives in the client's private read-write memory.  It is read
	// in 4 MB chunks with a little overlap, so a string or a 16-byte slot that
	// straddles a chunk edge is still seen whole.

	constexpr std::size_t kChunk = 4u << 20;
	constexpr std::size_t kOverlap = 256;

	struct Region { u64 base, size; };

	std::vector<Region> Regions()
	{
		std::vector<Region> out;
		const HANDLE h = memory->get_process_handle();
		if (!h) return out;
		MEMORY_BASIC_INFORMATION mbi{};
		u64 at = 0x10000;
		while (at < 0x7FFFFFFF0000ull && VirtualQueryEx(h, (LPCVOID)at, &mbi, sizeof mbi) == sizeof mbi)
		{
			const u64 base = (u64)mbi.BaseAddress, size = mbi.RegionSize;
			if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && mbi.Protect == PAGE_READWRITE)
				out.push_back({ base, size });
			if (base + size <= at) break;
			at = base + size;
		}
		return out;
	}

	// fn(address of p[0], p, bytes owned by this chunk, bytes readable from p)
	template <class F>
	void ForEachChunk(const std::vector<Region>& rs, F&& fn)
	{
		std::vector<u8> buf(kChunk + kOverlap);
		for (const Region& r : rs)
			for (u64 off = 0; off < r.size; off += kChunk)
			{
				const std::size_t own = (std::size_t)std::min<u64>(kChunk, r.size - off);
				const std::size_t total = (std::size_t)std::min<u64>(kChunk + kOverlap, r.size - off);
				if (memory->read_raw(r.base + off, buf.data(), total) != total) continue;
				fn(r.base + off, buf.data(), own, total);
			}
	}

	template <class T>
	T At(const u8* p, std::size_t i) { T v; std::memcpy(&v, p + i, sizeof v); return v; }

	// ---- strings -------------------------------------------------------------------

	struct TStr { u64 addr; std::string text; int tt; std::uint32_t hash; };

	// TString: tag at +2, hash at +16, len at +20, text at +24, NUL after.
	// One pass over 8-aligned headers rather than a text search per name: a
	// header whose length matches one of the names is checked further.
	std::vector<TStr> FindStrings(const std::vector<Region>& rs, const std::vector<std::string>& names)
	{
		std::vector<TStr> out;
		std::unordered_map<std::uint32_t, std::vector<std::size_t>> by_len;
		for (std::size_t k = 0; k < names.size(); ++k)
			if (!names[k].empty()) by_len[(std::uint32_t)names[k].size()].push_back(k);

		ForEachChunk(rs, [&](u64 base, const u8* p, std::size_t own, std::size_t total)
		{
			for (std::size_t h = 0; h + 24 < own; h += 8)
			{
				const int tt = p[h + 2];
				if (tt < 1 || tt > 15) continue;
				const std::uint32_t len = At<std::uint32_t>(p, h + 20);
				if (len == 0 || len > 200) continue;
				const std::size_t i = h + 24;
				if (i + len >= total || p[i + len] != 0) continue;
				auto it = by_len.find(len);
				if (it == by_len.end()) continue;
				for (std::size_t k : it->second)
					if (std::memcmp(p + i, names[k].data(), len) == 0)
						out.push_back({ base + h, names[k], tt, At<std::uint32_t>(p, h + 16) });
			}
		});
		return out;
	}

	std::unordered_map<u64, std::string> g_strs;   // TString address -> text, per probe

	bool Printable(const char* s, std::size_t n)
	{
		for (std::size_t i = 0; i < n; ++i)
			if ((unsigned char)s[i] < 0x20 || (unsigned char)s[i] > 0x7e) return false;
		return true;
	}

	// The text of the TString at `a`, or false when `a` is not one.
	bool ReadTStr(u64 a, int str_tt, std::string& out)
	{
		auto c = g_strs.find(a);
		if (c != g_strs.end()) { out = c->second; return true; }
		if (!a || (a & 7)) return false;
		u8 b[24 + 96]{};
		if (memory->read_raw(a, b, sizeof b) != sizeof b) return false;
		if (b[2] != str_tt) return false;
		const std::uint32_t len = At<std::uint32_t>(b, 20);
		if (len > 96 || !Printable((const char*)b + 24, len)) return false;
		if (len < 96 && b[24 + len] != 0) return false;
		out.assign((const char*)b + 24, len);
		if (g_strs.size() < 200000) g_strs.emplace(a, out);
		return true;
	}

	// ---- slots and tables ------------------------------------------------------------

	struct Ref { u64 at, target; std::int32_t tt; };

	// Every 8-aligned qword equal to one of `targets` (sorted), with the 4 bytes
	// at +12 that hold the tag when the qword is a TValue.
	std::vector<Ref> FindRefs(const std::vector<Region>& rs, const std::vector<u64>& targets)
	{
		std::vector<Ref> out;
		if (targets.empty()) return out;
		const u64 lo = targets.front(), hi = targets.back();
		ForEachChunk(rs, [&](u64 base, const u8* p, std::size_t own, std::size_t total)
		{
			for (std::size_t i = 0; i < own; i += 8)
			{
				const u64 q = At<u64>(p, i);
				if (q < lo || q > hi || !std::binary_search(targets.begin(), targets.end(), q)) continue;
				const std::int32_t tt = i + 16 <= total ? At<std::int32_t>(p, i + 12) : -1;
				if (out.size() < 100000) out.push_back({ base + i, q, tt });
			}
		});
		return out;
	}

	struct Table { u64 addr; int lsz; u64 node; std::int32_t sizearray; };

	// Tables whose node array holds one of `slots` (sorted node addresses,
	// value or key half).  Header: tag at +2, lsizenode at +6, node array
	// at +32.
	std::vector<Table> FindOwners(const std::vector<Region>& rs, const std::vector<u64>& slots, int table_tt)
	{
		std::vector<Table> out;
		std::unordered_set<u64> seen;
		if (slots.empty()) return out;
		const u64 lo = slots.front() >= (32ull << 16) ? slots.front() - (32ull << 16) : 0, hi = slots.back();
		ForEachChunk(rs, [&](u64 base, const u8* p, std::size_t own, std::size_t)
		{
			for (std::size_t i = 32; i < own; i += 8)
			{
				const std::size_t h = i - 32;
				if (p[h + 2] != table_tt) continue;
				const int lsz = p[h + 6];
				if (lsz > 16) continue;
				const u64 node = At<u64>(p, i);
				if (node < lo || node > hi || (node & 7)) continue;
				const u64 end = node + (32ull << lsz);
				auto r = std::lower_bound(slots.begin(), slots.end(), node);
				if (r == slots.end() || *r >= end || (*r - node) % 16) continue;
				if (seen.insert(base + h).second && out.size() < 4096)
					out.push_back({ base + h, lsz, node, 0 });
			}
		});
		return out;
	}

	std::string Decode(u64 v, int tt, int str_tt)
	{
		char buf[160];
		std::string s;
		if (tt == str_tt && ReadTStr(v, str_tt, s)) return "\"" + s + "\"";
		if (tt == 0) return "nil";
		if (tt == 1) return (v & 0xFFFFFFFF) ? "true" : "false";
		if (tt == 3) { double d; std::memcpy(&d, &v, 8); snprintf(buf, sizeof buf, "%.17g", d); return buf; }
		if (tt == str_tt + 1) { snprintf(buf, sizeof buf, "table@0x%llx", (unsigned long long)v); return buf; }
		snprintf(buf, sizeof buf, "tt%d:0x%llx", tt, (unsigned long long)v);
		return buf;
	}

	void DumpTable(FILE* f, const Table& t, int str_tt, const char* indent)
	{
		const int n = std::min(1 << t.lsz, 512);
		std::vector<u8> nodes((std::size_t)n * 32);
		fprintf(f, "%stable 0x%llx: %d hash slots, array %d, nodes 0x%llx\n", indent,
			(unsigned long long)t.addr, 1 << t.lsz, t.sizearray, (unsigned long long)t.node);
		if (memory->read_raw(t.node, nodes.data(), nodes.size()) != nodes.size())
		{
			fprintf(f, "%s  (nodes unreadable)\n", indent);
			return;
		}
		for (int k = 0; k < n; ++k)
		{
			const u8* nd = nodes.data() + (std::size_t)k * 32;
			const int vtt = At<std::int32_t>(nd, 12) & 0xF;
			const int ktt = nd[28] & 0xF;
			if (vtt == 0 && ktt == 0) continue;
			fprintf(f, "%s  [%s] = %s\n", indent, Decode(At<u64>(nd, 16), ktt, str_tt).c_str(),
				Decode(At<u64>(nd, 0), vtt, str_tt).c_str());
		}
	}

	// 16 cells of 16 bytes around a slot, each decoded as a TValue.
	void DumpContext(FILE* f, u64 at, int str_tt)
	{
		const u64 start = (at & ~0xFull) - 128;
		u8 b[256];
		if (memory->read_raw(start, b, sizeof b) != sizeof b) { fprintf(f, "    (unreadable)\n"); return; }
		for (int c = 0; c < 16; ++c)
		{
			const u64 v = At<u64>(b, c * 16);
			const std::int32_t tt = At<std::int32_t>(b, c * 16 + 12);
			fprintf(f, "    %+4d  %016llx  tt=%08x  %s%s\n", (int)(start + c * 16 - (at & ~0xFull)),
				(unsigned long long)v, (unsigned)tt, Decode(v, tt & 0xF, str_tt).c_str(),
				start + c * 16 == (at & ~0xFull) ? "   <--" : "");
		}
	}
}

namespace
{
	constexpr int kStrTag = 6, kTableTag = 7, kUserdataTag = 9;

	struct Slot { u64 node, value; };

	bool Contains(const std::vector<u64>& sorted, u64 q)
	{
		return !sorted.empty() && q >= sorted.front() && q <= sorted.back()
			&& std::binary_search(sorted.begin(), sorted.end(), q);
	}

	std::vector<u64> Addresses(const std::vector<TStr>& strs, const std::string& text)
	{
		std::vector<u64> out;
		for (const auto& s : strs)
			if (s.text == text && s.tt == kStrTag) out.push_back(s.addr);
		std::sort(out.begin(), out.end());
		out.erase(std::unique(out.begin(), out.end()), out.end());
		return out;
	}

	bool ReadQ(u64 a, u64& v) { return memory->read_raw(a, &v, 8) == 8; }

	// FindStrings, remembering where each name was found: an interned string
	// stays at its address while anything references it, so a name whose
	// remembered strings all still read back as that name skips the heap
	// pass.  Saves a pass on every redirect and re-check.
	std::unordered_map<std::string, std::vector<u64>> g_str_cache;

	std::vector<TStr> FindStringsCached(const std::vector<Region>& rs, const std::vector<std::string>& names)
	{
		std::vector<TStr> out;
		std::vector<std::string> missing;
		for (const auto& n : names)
		{
			auto c = g_str_cache.find(n);
			bool ok = c != g_str_cache.end() && !c->second.empty();
			if (ok)
				for (u64 a : c->second)
				{
					u8 b[24 + 64]{};
					const std::size_t want = 24 + std::min<std::size_t>(n.size() + 1, 64);
					if (n.size() >= 63 || memory->read_raw(a, b, want) != want || b[2] != kStrTag
						|| At<std::uint32_t>(b, 20) != n.size() || std::memcmp(b + 24, n.data(), n.size()) || b[24 + n.size()])
					{ ok = false; break; }
				}
			if (ok)
				for (u64 a : c->second) out.push_back({ a, n, kStrTag, 0 });
			else
				missing.push_back(n);
		}
		if (missing.empty()) return out;
		const auto found = FindStrings(rs, missing);
		for (const auto& n : missing) g_str_cache[n].clear();
		for (const auto& s : found)
		{
			if (s.tt == kStrTag) g_str_cache[s.text].push_back(s.addr);
			out.push_back(s);
		}
		return out;
	}

	// The value slot of the node in table `t` whose key is one of `keys` (any value tag when `value_tag` < 0).
	bool FindInTable(u64 t, const std::vector<u64>& keys, int value_tag, u64& slot, u64& value)
	{
		u8 hdr[40];
		if (memory->read_raw(t, hdr, sizeof hdr) != sizeof hdr || hdr[2] != kTableTag) return false;
		const int lsz = hdr[6];
		if (lsz > 10) return false;
		const u64 node = At<u64>(hdr, 32);
		std::vector<u8> nodes((std::size_t)32 << lsz);
		if (!node || memory->read_raw(node, nodes.data(), nodes.size()) != nodes.size()) return false;
		for (std::size_t k = 0; k < nodes.size(); k += 32)
		{
			if ((nodes[k + 28] & 0xF) != kStrTag || !Contains(keys, At<u64>(nodes.data(), k + 16))) continue;
			if (value_tag >= 0 && (At<std::int32_t>(nodes.data(), k + 12) & 0xF) != value_tag) continue;
			slot = node + k;
			value = At<u64>(nodes.data(), k);
			return true;
		}
		return false;
	}
}

bool skinrecord::redirect_defs(const std::string& from, const std::string& to,
	std::vector<Write>& writes, std::string& why, bool skip_animations)
{
	std::vector<DefPair> one(1);
	one[0].from = from;
	one[0].to = to;
	one[0].skip_animations = skip_animations;
	redirect_defs_many(one);
	writes = std::move(one[0].writes);
	why = one[0].why;
	return one[0].ok;
}

void skinrecord::redirect_defs_many(std::vector<DefPair>& pairs)
{
	g_strs.clear();
	// Pairs sharing a name go one at a time (see the header).
	std::unordered_map<std::string, int> uses;
	for (auto& pr : pairs)
	{
		pr.writes.clear();
		pr.ok = false;
		pr.why.clear();
		if (pr.from.empty() || pr.to.empty() || pr.from == pr.to) { pr.why = "nothing to do"; continue; }
		++uses[pr.from];
		++uses[pr.to];
	}
	std::vector<DefPair*> batch;
	for (auto& pr : pairs)
	{
		if (!pr.why.empty()) continue;
		if (uses[pr.from] > 1 || uses[pr.to] > 1)
		{
			std::vector<DefPair> solo(1, pr);
			redirect_defs_many(solo);
			pr = std::move(solo[0]);
		}
		else
			batch.push_back(&pr);
	}
	if (batch.empty()) return;

	const auto rs = Regions();
	if (rs.empty()) { for (auto* pr : batch) pr->why = "no readable memory"; return; }

	// Pass 1: the names and the keys that tell definitions apart.
	std::vector<std::string> names = { "Image", "Animations", "Rarity" };
	for (auto* pr : batch) { names.push_back(pr->from); names.push_back(pr->to); }
	const auto strs = FindStringsCached(rs, names);
	const auto image_ts = Addresses(strs, "Image"), anim_ts = Addresses(strs, "Animations"), rarity_ts = Addresses(strs, "Rarity");

	// String address -> (pair, is_from), for the pairs whose names are loaded.
	std::unordered_map<u64, std::pair<std::size_t, bool>> owner;
	std::vector<u64> all_ts;
	for (std::size_t k = 0; k < batch.size(); ++k)
	{
		const auto f = Addresses(strs, batch[k]->from), d = Addresses(strs, batch[k]->to);
		if (f.empty() || d.empty() || image_ts.empty()) { batch[k]->why = "definitions not loaded yet"; continue; }
		for (u64 a : f) { owner[a] = { k, true }; all_ts.push_back(a); }
		for (u64 a : d) { owner[a] = { k, false }; all_ts.push_back(a); }
	}
	std::sort(all_ts.begin(), all_ts.end());
	if (all_ts.empty()) return;

	// Pass 2: every slot keyed by one of the names whose value is a table.
	struct KeySlot { u64 slot, value; std::size_t pair; bool is_from; int kind; };
	std::vector<KeySlot> keyed;
	ForEachChunk(rs, [&](u64 base, const u8* p, std::size_t own, std::size_t total)
	{
		for (std::size_t i = 16; i < own; i += 8)
		{
			if (i + 16 > total || (p[i + 12] & 0xF) != kStrTag || (At<std::int32_t>(p, i - 4) & 0xF) != kTableTag) continue;
			const u64 q = At<u64>(p, i);
			if (!Contains(all_ts, q)) continue;
			const auto& o = owner[q];
			keyed.push_back({ base + i - 16, At<u64>(p, i - 16), o.first, o.second, 0 });
		}
	});

	// Only definitions are touched: entries whose table carries an Image key
	// (viewmodel definitions also carry Animations, item info Rarity).
	// Weapon stats are keyed by weapon names only, so they never pair with a
	// skin name.
	for (auto& k : keyed)
	{
		u64 s = 0, v = 0;
		if (!FindInTable(k.value, image_ts, -1, s, v)) continue;
		k.kind = 1 | (FindInTable(k.value, anim_ts, -1, s, v) ? 2 : 0) | (FindInTable(k.value, rarity_ts, -1, s, v) ? 4 : 0);
	}

#ifdef SKINRECORD_TRACE
	for (const auto& k : keyed)
		printf("keyed pair %zu %s slot 0x%llx value 0x%llx kind %d\n", k.pair, k.is_from ? "from" : "to  ",
			(unsigned long long)k.slot, (unsigned long long)k.value, k.kind);
#endif

	// Each `from` entry pairs with the nearest `to` entry of the same pair and
	// kind in the same node grid: the same dictionary.  The two entries trade
	// values.  Overwriting `from` alone would leave its own definition table
	// with no reference, the GC frees it, and putting the pointer back later
	// would hand the game a dead table; a swap keeps both alive.
	std::unordered_set<u64> used;
	for (const auto& f : keyed)
	{
		if (!f.is_from || !f.kind || used.count(f.slot)) continue;
		DefPair& pr = *batch[f.pair];
		if (pr.skip_animations && (f.kind & 2)) continue;
		const KeySlot* best = nullptr;
		u64 best_d = ~0ull;
		for (const auto& d : keyed)
		{
			if (d.is_from || d.pair != f.pair || d.kind != f.kind || used.count(d.slot)) continue;
			const u64 dist = d.slot > f.slot ? d.slot - f.slot : f.slot - d.slot;
			if (dist % 32 || dist > (32ull << 16) || dist >= best_d) continue;
			best_d = dist;
			best = &d;
		}
		if (!best || best->value == f.value) continue;
		u64 a = 0, b = 0;
		if (!ReadQ(f.slot, a) || a != f.value || !ReadQ(best->slot, b) || b != best->value) continue;
		used.insert(f.slot);
		used.insert(best->slot);
		memory->write<u64>(f.slot, best->value);
		memory->write<u64>(best->slot, f.value);
		pr.writes.push_back({ f.slot, f.value, best->value });
		pr.writes.push_back({ best->slot, best->value, f.value });
	}
	for (auto* pr : batch)
	{
		if (!pr->why.empty()) continue;
		if (pr->writes.empty() && !pr->skip_animations) pr->why = "no definitions to redirect from " + pr->from + " to " + pr->to;
		else pr->ok = true;
	}

	// A miss can be the string cache pointing at memory the game has let go
	// of (still reading back as the name, no longer what the tables are keyed
	// by).  Those names are looked up afresh and the misses tried once more.
	static thread_local bool s_retrying = false;
	if (s_retrying) return;
	std::vector<DefPair> again;
	std::vector<DefPair*> slots;
	for (auto* pr : batch)
		if (!pr->ok && pr->why.rfind("no definitions", 0) == 0)
		{
			g_str_cache.erase(pr->from);
			g_str_cache.erase(pr->to);
			again.push_back(*pr);
			slots.push_back(pr);
		}
	if (again.empty()) return;
	g_str_cache.erase("Image"); g_str_cache.erase("Animations"); g_str_cache.erase("Rarity");
	s_retrying = true;
	redirect_defs_many(again);
	s_retrying = false;
	for (std::size_t k = 0; k < again.size(); ++k) *slots[k] = std::move(again[k]);
}

namespace
{
	// The WeaponInventory list and the key strings its entries are read by.
	// Interned strings stay put while referenced, so the addresses are kept
	// between reads.
	struct Inventory { u64 list = 0; std::vector<u64> name_ts, skin_ts, wrap_ts; };
	Inventory g_inv;

	bool ReadEntries(const Inventory& inv, std::vector<skinrecord::Equip>& out)
	{
		out.clear();
		u8 hdr[40];
		if (!inv.list || memory->read_raw(inv.list, hdr, sizeof hdr) != sizeof hdr || hdr[2] != kTableTag) return false;
		const std::int32_t n = At<std::int32_t>(hdr, 8);
		const u64 arr = At<u64>(hdr, 24);
		if (n <= 0 || n > 512 || !arr) return false;
		std::vector<u8> cells((std::size_t)n * 16);
		if (memory->read_raw(arr, cells.data(), cells.size()) != cells.size()) return false;
		for (std::int32_t i = 0; i < n; ++i)
		{
			if ((At<std::int32_t>(cells.data(), i * 16 + 12) & 0xF) != kTableTag) continue;
			const u64 entry = At<u64>(cells.data(), i * 16);
			u64 slot = 0, v = 0;
			skinrecord::Equip e;
			if (!FindInTable(entry, inv.name_ts, kStrTag, slot, v) || !ReadTStr(v, kStrTag, e.weapon)) return false;
			u64 skin = 0;
			if (FindInTable(entry, inv.skin_ts, kTableTag, slot, skin) && FindInTable(skin, inv.name_ts, kStrTag, slot, v))
				ReadTStr(v, kStrTag, e.skin);
			u64 wrap = 0;
			if (!inv.wrap_ts.empty() && FindInTable(entry, inv.wrap_ts, kTableTag, slot, wrap) && FindInTable(wrap, inv.name_ts, kStrTag, slot, v))
				ReadTStr(v, kStrTag, e.wrap);
			out.push_back(std::move(e));
		}
		return !out.empty();
	}

	// One heap pass: the slot keyed "WeaponInventory" whose value is a table.
	bool FindInventory(Inventory& inv)
	{
		inv = {};
		const auto rs = Regions();
		if (rs.empty()) return false;
		const auto strs = FindStrings(rs, { "WeaponInventory", "Name", "Skin", "Wrap" });
		const auto key_ts = Addresses(strs, "WeaponInventory");
		inv.name_ts = Addresses(strs, "Name");
		inv.skin_ts = Addresses(strs, "Skin");
		inv.wrap_ts = Addresses(strs, "Wrap");   // may be absent: then no weapon has a wrap
		if (key_ts.empty() || inv.name_ts.empty() || inv.skin_ts.empty()) return false;
		std::vector<u64> lists;
		ForEachChunk(rs, [&](u64, const u8* p, std::size_t own, std::size_t total)
		{
			for (std::size_t i = 16; i < own; i += 8)
			{
				if (i + 16 > total || (p[i + 12] & 0xF) != kStrTag || (At<std::int32_t>(p, i - 4) & 0xF) != kTableTag) continue;
				if (Contains(key_ts, At<u64>(p, i))) lists.push_back(At<u64>(p, i - 16));
			}
		});
		std::vector<skinrecord::Equip> tmp;
		for (u64 l : lists)
		{
			inv.list = l;
			if (ReadEntries(inv, tmp)) return true;
		}
		inv.list = 0;
		return false;
	}
}

std::unordered_map<std::string, std::string> skinrecord::read_images(const std::vector<std::string>& names,
	std::unordered_map<std::string, std::string>* rarities)
{
	std::unordered_map<std::string, std::string> out;
	g_strs.clear();
	const auto rs = Regions();
	if (rs.empty() || names.empty()) return out;
	std::vector<std::string> want = names;
	want.push_back("Image");
	if (rarities) want.push_back("Rarity");
	const auto strs = FindStringsCached(rs, want);
	const auto image_ts = Addresses(strs, "Image");
	const auto rarity_ts = rarities ? Addresses(strs, "Rarity") : decltype(image_ts){};
	if (image_ts.empty()) return out;
	std::unordered_map<u64, std::string> by_addr;
	std::vector<u64> keys;
	for (const auto& s : strs)
		if (s.tt == kStrTag && s.text != "Image" && s.text != "Rarity") { by_addr[s.addr] = s.text; keys.push_back(s.addr); }
	std::sort(keys.begin(), keys.end());
	keys.erase(std::unique(keys.begin(), keys.end()), keys.end());

	// Every slot keyed by one of the names whose table has an Image string:
	// the item-info and viewmodel definitions.  The first id found wins.
	ForEachChunk(rs, [&](u64, const u8* p, std::size_t own, std::size_t total)
	{
		for (std::size_t i = 16; i < own; i += 8)
		{
			if (i + 16 > total || (p[i + 12] & 0xF) != kStrTag || (At<std::int32_t>(p, i - 4) & 0xF) != kTableTag) continue;
			const u64 q = At<u64>(p, i);
			if (!Contains(keys, q)) continue;
			const std::string& name = by_addr[q];
			if (out.count(name)) continue;
			u64 s = 0, v = 0;
			if (!FindInTable(At<u64>(p, i - 16), image_ts, kStrTag, s, v)) continue;
			std::string img;
			if (!ReadTStr(v, kStrTag, img)) continue;
			// "rbxassetid://123" or ".../asset/?id=123": the trailing digits.
			std::size_t end = img.size();
			while (end && !std::isdigit((unsigned char)img[end - 1])) --end;
			std::size_t start = end;
			while (start && std::isdigit((unsigned char)img[start - 1])) --start;
			if (end - start >= 3) out[name] = img.substr(start, end - start);
			// The same item-info table carries the skin's rarity (read only).
			if (rarities && !rarity_ts.empty() && !rarities->count(name))
			{
				u64 rs2 = 0, rv = 0;
				std::string rar;
				if (FindInTable(At<u64>(p, i - 16), rarity_ts, kStrTag, rs2, rv) && ReadTStr(rv, kStrTag, rar) && !rar.empty() && rar.size() < 24)
					(*rarities)[name] = rar;
			}
		}
	});
	return out;
}

bool skinrecord::read_inventory(std::vector<Equip>& out, bool rediscover)
{
	if (!rediscover) return ReadEntries(g_inv, out);
	g_strs.clear();
	return FindInventory(g_inv) && ReadEntries(g_inv, out);
}

std::vector<std::uint64_t> skinrecord::def_slots(const std::string& name)
{
	std::vector<u64> out;
	g_strs.clear();
	const auto rs = Regions();
	if (rs.empty() || name.empty()) return out;
	const auto strs = FindStringsCached(rs, { name, "Animations" });
	const auto name_ts = Addresses(strs, name), anim_ts = Addresses(strs, "Animations");
	if (name_ts.empty() || anim_ts.empty()) return out;
	std::vector<Slot> keyed;
	ForEachChunk(rs, [&](u64 base, const u8* p, std::size_t own, std::size_t total)
	{
		for (std::size_t i = 16; i < own; i += 8)
		{
			if (i + 16 > total || (p[i + 12] & 0xF) != kStrTag || (At<std::int32_t>(p, i - 4) & 0xF) != kTableTag) continue;
			if (Contains(name_ts, At<u64>(p, i))) keyed.push_back({ base + i - 16, At<u64>(p, i - 16) });
		}
	});
	for (const auto& k : keyed)
	{
		u64 s = 0, v = 0;
		if (FindInTable(k.value, anim_ts, -1, s, v)) out.push_back(k.node);
	}
	return out;
}

bool skinrecord::still_applied(const std::vector<Write>& writes)
{
	for (const auto& w : writes)
	{
		u64 cur = 0;
		if (!ReadQ(w.slot, cur) || cur != w.value) return false;
	}
	return true;
}

void skinrecord::restore(const std::vector<Write>& writes)
{
	for (auto w = writes.rbegin(); w != writes.rend(); ++w)
	{
		u64 cur = 0;
		if (ReadQ(w->slot, cur) && cur == w->value) memory->write<u64>(w->slot, w->orig);
	}
}

bool skinrecord::probe(const std::vector<std::string>& names, const std::string& path,
	void (*progress)(const char*), std::string& summary)
{
	g_strs.clear();
	const auto rs = Regions();
	u64 bytes = 0;
	for (const auto& r : rs) bytes += r.size;
	if (rs.empty()) { summary = "no readable memory"; return false; }

	FILE* f = nullptr;
	if (fopen_s(&f, path.c_str(), "w") || !f) { summary = "could not write the probe file"; return false; }
	fprintf(f, "skin record probe: %zu regions, %llu MB\nnames:", rs.size(), (unsigned long long)(bytes >> 20));
	for (const auto& n : names) fprintf(f, " \"%s\"", n.c_str());
	fprintf(f, "\n");

	progress("probe 1/7: finding strings");
	const auto strs = FindStrings(rs, names);
	fprintf(f, "\n== interned strings (%zu)\n", strs.size());
	std::unordered_map<int, int> tt_votes;
	for (const auto& s : strs)
	{
		fprintf(f, "  0x%llx tt=%d hash=%08x \"%s\"\n", (unsigned long long)s.addr, s.tt, s.hash, s.text.c_str());
		++tt_votes[s.tt];
		g_strs.emplace(s.addr, s.text);
	}
	if (strs.empty())
	{
		fclose(f);
		summary = "none of the names are in the Lua heap";
		return false;
	}
	int str_tt = strs.front().tt;
	for (const auto& kv : tt_votes)
		if (kv.second > tt_votes[str_tt]) str_tt = kv.first;
	const int table_tt = str_tt + 1;
	fprintf(f, "string tag %d, table tag assumed %d\n", str_tt, table_tt);

	std::vector<u64> targets;
	for (const auto& s : strs) if (s.tt == str_tt) targets.push_back(s.addr);
	std::sort(targets.begin(), targets.end());
	targets.erase(std::unique(targets.begin(), targets.end()), targets.end());

	progress("probe 2/7: finding slots");
	const auto refs = FindRefs(rs, targets);
	std::vector<u64> slots;
	int other = 0;
	fprintf(f, "\n== table slots holding those strings\n");
	int printed = 0;
	for (const auto& r : refs)
	{
		if ((r.tt & 0xF) != str_tt) { ++other; continue; }
		slots.push_back(r.at);
		if (printed++ >= 150) continue;
		fprintf(f, "\n  slot 0x%llx -> \"%s\"\n", (unsigned long long)r.at, g_strs[r.target].c_str());
		DumpContext(f, r.at, str_tt);
	}
	std::sort(slots.begin(), slots.end());
	fprintf(f, "\n%zu slots, %d other pointers (not TValues)\n", slots.size(), other);
	int listed = 0;
	for (const auto& r : refs)
		if ((r.tt & 0xF) != str_tt && listed++ < 40)
			fprintf(f, "  ptr at 0x%llx -> \"%s\" (+12 = %08x)\n", (unsigned long long)r.at,
				g_strs[r.target].c_str(), (unsigned)r.tt);

	std::vector<Table> level;
	int step = 3;
	for (int depth = 0; depth < 3; ++depth)
	{
		char msg[64];
		snprintf(msg, sizeof msg, "probe %d/7: finding tables", step++);
		progress(msg);
		level = FindOwners(rs, slots, table_tt);
		fprintf(f, "\n== %s (%zu)\n", depth == 0 ? "tables holding those slots" : depth == 1 ? "their parents" : "grandparents",
			level.size());
		int shown = 0;
		for (const auto& t : level)
		{
			if (shown++ >= 80) break;
			fprintf(f, "\n");
			DumpTable(f, t, str_tt, "  ");
		}
		if (depth == 2 || level.empty()) break;

		snprintf(msg, sizeof msg, "probe %d/7: finding parents", step++);
		progress(msg);
		std::vector<u64> tabs;
		for (const auto& t : level) tabs.push_back(t.addr);
		std::sort(tabs.begin(), tabs.end());
		slots.clear();
		for (const auto& r : FindRefs(rs, tabs))
			if ((r.tt & 0xF) == table_tt) slots.push_back(r.at);
		std::sort(slots.begin(), slots.end());
		fprintf(f, "\n(%zu slots point at those tables)\n", slots.size());
	}

	fclose(f);
	char buf[128];
	snprintf(buf, sizeof buf, "probe: %zu strings, %zu slots", strs.size(), refs.size());
	summary = buf;
	return true;
}

void skinrecord::forget_heap()
{
	g_str_cache.clear();
	g_strs.clear();
	g_inv = {};
}
