#pragma once

namespace egui {

// tab: 0 Aimbot, 1 Silent, 2 Trigger, 3 Players, 4 World, 5 Misc, 6 Utility, 7 Rage, 8 Settings, 9 Games
// side: 0 = left column, 1 = right column
// subtab: per-tab subgroup (use 0 if unused; Games tab uses 0..5)
void module_panel(int tab, int side, int subtab, float width);
int module_tab_count();
const char* const* module_tab_names();
int module_subtab_count(int tab);
const char* const* module_subtab_names(int tab);

} // namespace egui