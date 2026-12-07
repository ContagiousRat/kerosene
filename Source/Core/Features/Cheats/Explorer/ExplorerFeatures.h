#pragma once

namespace ExplorerFeatures {
	void Render();
	bool WantsMouse();
	void SetWindowHitRect(int slot, float x0, float y0, float x1, float y1);
}
