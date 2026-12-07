#pragma once

namespace SilentAim {
    void RunService();
    void PumpSpread();
    
    bool Viewport_Method();
    // Hammer the real Camera.Viewport so BillboardGui / game names never stay skewed.
    void Force_Restore_Viewport();
    // Gate viewport pulses around ESP draw so names don't flicker.
    void Begin_Esp_Draw();
    void End_Esp_Draw();
}

namespace assisted {
    namespace roblox {
        void hook_silentaim();
    }
}
