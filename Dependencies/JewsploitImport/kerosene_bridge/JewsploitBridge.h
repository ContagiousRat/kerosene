#pragma once

#include "imgui.h"

namespace JewsploitBridge {

void Initialize();
void Shutdown();

void SyncDeviceFromChronic();
void SyncVisualSettingsFromChronic();

void OnFrame(float dt);
void OnMenuRender(bool menu_open, ImVec2 menu_pos, ImVec2 menu_size);

} // namespace JewsploitBridge
