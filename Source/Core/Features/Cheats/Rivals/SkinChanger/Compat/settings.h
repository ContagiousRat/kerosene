#pragma once

#include "Globals.hxx"

#include <cstring>

namespace settings {
	namespace skins {
		inline bool& enabled = Globals::Settings::Rivals_Skin_Changer;
		inline bool& auto_reapply = Globals::Settings::Rivals_Skin_Reapply;
		inline bool& strip_unmatched = Globals::Settings::Rivals_Skin_Strip;
		inline bool& follow_held = Globals::Settings::Rivals_Skin_Follow;
		inline bool& allow_misfit = Globals::Settings::Rivals_Skin_Misfit;
		inline bool& window_open = Globals::Settings::Rivals_Skin_WindowOpen;
		inline float& window_x = Globals::Settings::Rivals_Skin_WindowX;
		inline float& window_y = Globals::Settings::Rivals_Skin_WindowY;
		inline int& window_key = Globals::Settings::Rivals_Skin_WindowKey;
	}

	namespace wraps {
		inline bool& enabled = Globals::Settings::Rivals_Wrap_Enabled;
		inline bool& apply_all = Globals::Settings::Rivals_Wrap_ApplyAll;
		inline char* all_name = Globals::Settings::Rivals_Wrap_AllName;
	}
}
