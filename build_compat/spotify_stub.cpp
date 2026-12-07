// MinGW-only stub: the real NeverloseUI/spotify.cpp uses C++/WinRT.
// Provides the spotify:: API from spotify.hpp with inert values.
#include "spotify.hpp"

namespace spotify {

namespace {
snapshot_t g_snapshot{};
lyrics_t g_lyrics{};
}

void set_lyrics_enabled(bool) {}
const lyrics_t& lyrics() { return g_lyrics; }
int lyrics_index(double) { return -1; }

void start() {}
void stop() {}
void tick(float) {}

const snapshot_t& state() { return g_snapshot; }
void* art_view() { return nullptr; }
bool copy_art(std::vector<uint8_t>&) { return false; }

void toggle_play() {}
void next() {}
void previous() {}
void seek(double) {}
void set_volume(float) {}
void set_shuffle(bool) {}
void cycle_repeat() {}
void launch() {}

} // namespace spotify
