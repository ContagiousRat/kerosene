// MinGW-only stub: the real Spotify overlay needs C++/WinRT (winrt/base.h),
// which is not available in the MinGW toolchain. Keeps the UI/link working.
#include "Core/Features/Cheats/Spotify/SpotifyOverlay.h"

namespace SpotifyOverlay {

void Draw(ImDrawList* /*draw*/) {}

bool WantsMouse() { return false; }

bool PanelRect(float& /*x0*/, float& /*y0*/, float& /*x1*/, float& /*y1*/) { return false; }

} // namespace SpotifyOverlay
