#pragma once

// Sync Module Globals <-> egui::vars so the clarity UI drives real features.
namespace ClarityBridge {
    void PullFromModule(); // Globals -> egui vars (before draw)
    void PushToModule();   // egui vars -> Globals (after draw)
}
