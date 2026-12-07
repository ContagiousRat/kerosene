#pragma once

#include <string>
#include <Windows.h>

namespace rivals_skin_paths {
	inline std::string DataDir()
	{
		char path[MAX_PATH]{};
		if (GetEnvironmentVariableA("LOCALAPPDATA", path, MAX_PATH) == 0)
			return {};
		return std::string(path) + "\\Module\\rivals_skins";
	}

	inline std::string Journal()
	{
		const std::string dir = DataDir();
		return dir.empty() ? std::string{} : dir + "\\skins_journal.txt";
	}

	inline std::string ThumbsDir()
	{
		const std::string dir = DataDir();
		return dir.empty() ? std::string{} : dir + "\\thumbs";
	}

	inline std::string RarityTsv()
	{
		const std::string dir = ThumbsDir();
		return dir.empty() ? std::string{} : dir + "\\rarity.tsv";
	}
}
