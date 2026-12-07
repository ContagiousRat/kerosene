#pragma once

#include <algorithm>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// The config text for per-weapon picks (skins in "sk.picks", wraps in
// "wr.picks"): "Weapon:Name|Weapon:Name", sorted by weapon.  Items without a
// colon, or with an empty side, are skipped; a later item for the same weapon
// wins.  Header-only so config checks the exact code Module runs.
namespace picktext
{
	inline std::unordered_map<std::string, std::string> parse(const std::string& text)
	{
		std::unordered_map<std::string, std::string> picks;
		std::size_t at = 0;
		while (at <= text.size())
		{
			std::size_t bar = text.find('|', at);
			if (bar == std::string::npos) bar = text.size();
			const std::string item = text.substr(at, bar - at);
			const std::size_t colon = item.find(':');
			if (colon != std::string::npos && colon > 0 && colon + 1 < item.size())
				picks[item.substr(0, colon)] = item.substr(colon + 1);
			at = bar + 1;
		}
		return picks;
	}

	inline std::string format(const std::unordered_map<std::string, std::string>& picks)
	{
		std::vector<std::pair<std::string, std::string>> pairs(picks.begin(), picks.end());
		std::sort(pairs.begin(), pairs.end());
		std::string out;
		for (const auto& p : pairs)
		{
			if (!out.empty()) out += '|';
			out += p.first + ':' + p.second;
		}
		return out;
	}
}
