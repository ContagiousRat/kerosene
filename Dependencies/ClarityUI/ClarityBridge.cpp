#include "ClarityBridge.h"
#include "egui/egui_glass.h"
#include "egui/egui_settings.h"
#include "egui/egui_colors.h"
#include "gui.hpp"
#include "Globals.hxx"

namespace ClarityBridge {

void PullFromModule()
{
    // Feature widgets bind Globals directly via egui_module_panels.
    // Keep overlay chrome flags + glass forced off for the layered HWND.
    egui::settings.overlay.watermark = Globals::Settings::Visualize_Watermark;
    egui::settings.overlay.keybinds = Globals::Settings::Show_Keybinds_List;
    egui::settings.overlay.explorer = Globals::Settings::Explorer;
    egui::glass.enabled = false;
    egui::glass.cards = false;

    // Drop a saved purple accent (Memory preset 186,145,253) so the menu stays teal.
    {
        const float r = Globals::Settings::UI_Accent[0];
        const float g = Globals::Settings::UI_Accent[1];
        const float b = Globals::Settings::UI_Accent[2];
        const int R = (int)(r * 255.f + 0.5f);
        const int G = (int)(g * 255.f + 0.5f);
        const int B = (int)(b * 255.f + 0.5f);
        if (B > R && R > G && B >= 200 && R >= 140 && (B - G) >= 40)
        {
            Globals::Settings::UI_Accent[0] = 45.f / 255.f;
            Globals::Settings::UI_Accent[1] = 196.f / 255.f;
            Globals::Settings::UI_Accent[2] = 176.f / 255.f;
            Globals::Settings::UI_Accent[3] = 1.f;
        }
    }
    // Keep Neverlose chrome (Spotify / popups) on the same teal accent as egui.
    gui.accent_color.r = Globals::Settings::UI_Accent[0];
    gui.accent_color.g = Globals::Settings::UI_Accent[1];
    gui.accent_color.b = Globals::Settings::UI_Accent[2];
    gui.accent_color.a = Globals::Settings::UI_Accent[3];
    egui::colors.accent = ImVec4(Globals::Settings::UI_Accent[0], Globals::Settings::UI_Accent[1],
                                 Globals::Settings::UI_Accent[2], Globals::Settings::UI_Accent[3]);
    egui::colors.primary = egui::colors.accent;
}

void PushToModule()
{
    Globals::Settings::Visualize_Watermark = egui::settings.overlay.watermark;
    Globals::Settings::Show_Keybinds_List = egui::settings.overlay.keybinds;
    Globals::Settings::Explorer = egui::settings.overlay.explorer;
    egui::glass.enabled = false;
    egui::glass.cards = false;
}

} // namespace ClarityBridge
