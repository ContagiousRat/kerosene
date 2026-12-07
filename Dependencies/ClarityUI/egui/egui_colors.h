#pragma once
#include "imgui.h"

namespace egui {

    enum class Theme { Dark };

    struct DesignTokens {
        // Teal accent (not purple) — pairs with charcoal chrome.
        ImVec4 primary       = ImVec4(45/255.f,  196/255.f, 176/255.f, 1.0f); // #2DC4B0
        ImVec4 background    = ImVec4(16/255.f,  18/255.f,  20/255.f,  1.0f); // #101214
        ImVec4 page          = ImVec4(11/255.f,  13/255.f,  15/255.f,  1.0f); // #0B0D0F
        ImVec4 header        = ImVec4(16/255.f,  18/255.f,  20/255.f,  1.0f);
        ImVec4 divider       = ImVec4(30/255.f,  34/255.f,  38/255.f,  1.0f);
        ImVec4 window_border = ImVec4(40/255.f,  46/255.f,  52/255.f,  1.0f);

        ImVec4 card          = ImVec4(22/255.f,  25/255.f,  28/255.f,  1.0f);
        ImVec4 card_border   = ImVec4(34/255.f,  39/255.f,  44/255.f,  1.0f);

        ImVec4 control       = ImVec4(30/255.f,  34/255.f,  38/255.f,  1.0f);
        ImVec4 control_hov   = ImVec4(40/255.f,  46/255.f,  52/255.f,  1.0f);
        ImVec4 control_border= ImVec4(48/255.f,  55/255.f,  62/255.f,  1.0f);
        ImVec4 checkbox_border = ImVec4(58/255.f, 66/255.f, 74/255.f,  1.0f);

        ImVec4 surface_sel   = ImVec4(36/255.f,  42/255.f,  48/255.f,  1.0f);
        ImVec4 surface_hov   = ImVec4(28/255.f,  32/255.f,  36/255.f,  1.0f);
        ImVec4 surface_sec   = ImVec4(22/255.f,  25/255.f,  28/255.f,  1.0f);

        ImVec4 text_primary  = ImVec4(244/255.f, 246/255.f, 248/255.f, 1.0f);
        ImVec4 text          = ImVec4(210/255.f, 216/255.f, 220/255.f, 1.0f);
        ImVec4 text_sec      = ImVec4(150/255.f, 160/255.f, 168/255.f, 1.0f);
        ImVec4 text_muted    = ImVec4(110/255.f, 120/255.f, 128/255.f, 1.0f);
        ImVec4 text_disabled = ImVec4(88/255.f,  96/255.f,  104/255.f, 1.0f);
        ImVec4 text_faint    = ImVec4(68/255.f,  76/255.f,  84/255.f,  1.0f);
        ImVec4 section_header= ImVec4(130/255.f, 142/255.f, 150/255.f, 1.0f);

        ImVec4 tab_sel       = ImVec4(36/255.f,  42/255.f,  48/255.f,  1.0f);
        ImVec4 btn_bg        = ImVec4(30/255.f,  34/255.f,  38/255.f,  1.0f);
        ImVec4 border        = ImVec4(40/255.f,  46/255.f,  52/255.f,  1.0f);
        ImVec4 accent        = ImVec4(45/255.f,  196/255.f, 176/255.f, 1.0f); // #2DC4B0 teal
        ImVec4 online        = ImVec4(37/255.f,  211/255.f, 102/255.f, 1.0f);
        ImVec4 scroll        = ImVec4(58/255.f,  66/255.f,  74/255.f,  1.0f);
        ImVec4 swatch_border = ImVec4(1, 1, 1, 0.10f);

        struct Widgets {
            struct Checkbox {
                ImVec4 background         = ImVec4(32/255.f, 32/255.f, 35/255.f, 1.0f); // #202023
                ImVec4 outline_background = ImVec4(58/255.f, 58/255.f, 64/255.f, 1.0f); // #3A3A40
            } checkbox;
            struct Combo {
                ImVec4 background         = ImVec4(32/255.f, 32/255.f, 35/255.f, 1.0f);
                ImVec4 outline_background = ImVec4(46/255.f, 46/255.f, 51/255.f, 1.0f);
            } combo;
            struct Button {
                ImVec4 background         = ImVec4(32/255.f, 32/255.f, 35/255.f, 1.0f);
                ImVec4 background_light   = ImVec4(41/255.f, 41/255.f, 45/255.f, 1.0f);
                ImVec4 outline_background = ImVec4(46/255.f, 46/255.f, 51/255.f, 1.0f);
            } button;
            struct Input {
                ImVec4 background         = ImVec4(32/255.f, 32/255.f, 35/255.f, 1.0f);
                ImVec4 background_light   = ImVec4(41/255.f, 41/255.f, 45/255.f, 1.0f);
                ImVec4 outline_background = ImVec4(46/255.f, 46/255.f, 51/255.f, 1.0f);
            } input;
            struct Slider {
                ImVec4 background         = ImVec4(32/255.f, 32/255.f, 35/255.f, 1.0f);
                ImVec4 outline_background = ImVec4(46/255.f, 46/255.f, 51/255.f, 1.0f);
            } slider;
            struct Keybind {
                ImVec4 text             = ImVec4(113/255.f, 113/255.f, 122/255.f, 1.0f); // #71717A
                ImVec4 text_disabled    = ImVec4(90/255.f,  90/255.f,  99/255.f,  1.0f);
                ImVec4 background_hover = ImVec4(41/255.f,  41/255.f,  45/255.f,  1.0f);
                ImVec4 background       = ImVec4(32/255.f,  32/255.f,  35/255.f,  1.0f);
            } keybind;
        } widgets;
    };
    static_assert(sizeof(DesignTokens) % sizeof(float) == 0, "DesignTokens debe ser solo ImVec4");

    inline DesignTokens theme_tokens(Theme)
    {
        return DesignTokens();
    }

    // Paleta en uso. Es la animada: egui la interpola hacia el tema elegido.
    inline DesignTokens colors;
}
