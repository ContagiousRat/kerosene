#pragma once

struct ImDrawList;

namespace SpotifyOverlay
{
    void Draw(ImDrawList* draw);
    // True when the panel is visible and the cursor is over interactive controls
    // (so the overlay can temporarily accept clicks while the menu is closed).
    bool WantsMouse();
    // Resolved panel rectangle for this frame. False when the overlay is off.
    bool PanelRect(float& x0, float& y0, float& x1, float& y1);
}
