#pragma once

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "imgui_internal.h"
#include <d3d11.h>
#include "gui_colors.h"

#include <string>
#include <vector>
#include <unordered_map>
#include <cctype> 
#include <ranges>
#include <algorithm>


namespace images
{
    inline ID3D11ShaderResourceView* background;
};

struct Fonts {
    ImFont* spacegrotesk_medium[4];
    ImFont* montserrat_semibold[3];
    ImFont* tab_icon;
    ImFont* widget_icon[3];
    ImFont* notification_icon;
    ImFont* lucide = nullptr; // search / UI icons (lucide.ttf)
}; inline Fonts font;

// Lucide U+E151 (search) as UTF-8.
#define ICON_LUCIDE_SEARCH XS("\xEE\x85\x91").c_str()

struct TabSub
{
    std::string name;
};

struct TabCategory
{
    std::string name;
    std::string icon;

    TabCategory(const std::string& n, const std::string& i)
        : name(n), icon(i)
    {
    }
};

extern std::vector<TabCategory> categories;
inline int selected_tab_index = 0;
inline std::vector<float> tab_lerp_values;   // content fade (0..1) per category
inline bool has_scrollbar = false;
inline int child_width = 300;

struct MinimizeData
{
    bool target_minimized = false;
    float animated_height = 0.0f;
};

static std::unordered_map<ImGuiID, MinimizeData> minimize_data;

namespace ui
{
    // Per-child: only show a scrollbar when autofit had to cap at max height.
    inline std::unordered_map<std::string, bool> child_needs_scroll;
    // Smooth scroll targets for capped child panels (wheel lerps toward these).
    inline std::unordered_map<std::string, float> child_scroll_target;

    inline std::vector<float> tab_rail_anim; // rail label glow (separate from content fade)
    inline float tab_page_alpha = 1.f;       // sub-page / enter fade within active tab
    inline float menu_shell_alpha = 1.f;     // whole-menu alpha (instant; no open fade)

    inline ImVec2 size = ImVec2(860, 720);
    inline ImVec2 size_main = ImVec2(860, 720);
    inline ImVec2 size_compact = ImVec2(620, 560);
    
    inline ImVec2 menu_pos = ImVec2(-1.f, -1.f);
    inline bool eat_menu_drag = false;
    inline float rounding = 12.f;

    // ---- Memory / Titan shell metrics -------------------------------
    inline float shell_pad = 0.f;       // no outer gap / accent frame
    inline float shell_frame = 0.f;     // no thick purple outer outline
    inline float header_h = 42.f;       // branded header strip
    inline float rail_h = 36.f;         // Memory UI mini tab rail height
    inline float content_pad = 12.f;    // inner content margin

    inline bool force_expand_children = false;
    inline float sidebar_w = 176.f;
    inline float sidebar_w_main = 176.f;
    inline float sidebar_w_compact = 144.f;
    inline bool compact = false;

    // External GUI skins — fixed size; chrome/cards only.
    inline int gui_style = 0; // 0 Module, 1 Modern, 2 Fitting, 3 Soft
    inline bool nav_sidebar = false;
    inline float card_rounding = 0.f;

    
    void apply_layout(float dt = 0.f);

    
    void initialize_fonts();

    
    void initialize_images();

    
    void render_background();

    
    void render_title();

    
    void render_title_cheat(std::string game_name);

    
    void render_build_date();

    
    void initialize_tabs();

    
    bool is_tab_selected(const std::string& tab_name);

    
    void render_tabs(float dt);

    
    void add_notification(const std::string& icon, const std::string& msg, const ImVec4& icon_color);
    
    
    void add_notification_ex(const std::string& icon, const std::string& msg,
        const ImVec4& icon_color, float duration, bool left, const ImVec4& bg);

    
    void render_notification();

    
    float get_tab_alpha(int index);

    void reset_positions(ImVec2 base_left, ImVec2 base_right, float space_x, float space_y);
    
    
    bool begin_child_left(const char* title, int height, const char* uid = nullptr, bool no_scrollbar = false);
    bool begin_child_right(const char* title, int height, const char* uid = nullptr, bool no_scrollbar = false);

    
    
    void autofit_child_height(const char* uid, int* height, int min_h = 160);

    
    void shift_right_cursor(float dy);

    
    float draw_tab_toolbar(const char* const* subtabs, int subtab_count, int* selected_sub);

    
    bool combo(const char* label, int* current_item, const char* items_separated_by_zeros);

    
    inline char feature_search[64] = {};
    inline bool feature_search_open = false; 
    inline float feature_search_anim = 1.f;
    inline bool suppress_next_sameline = false;
    inline bool last_feature_visible = true;
    bool feature_matches(const char* label);
    bool feature_search_active();

    
    
    
    inline int pending_font_family = -1;
    void apply_pending_font();

    
    void section_divider();
    // Same vertical step as section_divider, without drawing a line.
    void continue_row_gap();

    
    void render_tabs_content();

    
    void render_watermark();

    
    void render_outline();

    // Legacy floating panel (disabled — player list lives in the Players tab).
    void render_playerlist_panel();

    namespace tabs
    {
        void visuals(const TabCategory tab);
        void combat(const TabCategory tab);
        void legit(const TabCategory tab);
        void aim(const TabCategory tab);
        void misc(const TabCategory tab);
        void utility(const TabCategory tab);
        void mm2(const TabCategory tab);
        void playerlist(const TabCategory tab);
        void settings(const TabCategory tab);
        void config(const TabCategory tab);
    };

    namespace items
    {
        void text_shadow(ImDrawList* draw_list, ImVec2 pos, ImColor text_color, const char* text, ImFont* font, float font_size);
    };

    
    
    void text_line(const char* txt, ImVec4 col);

    
    
    void open_popup_left(const char* id);

    
    
    bool begin_popup_boxed(const char* id);
    void end_popup_boxed();

    
    
    void tooltip(const char* fmt, ...);

    
    std::string key_name(int vk);

    // Label for keybind pills: "press key..." / "always" / key name.
    // `always_mode` is the mode index that means Always (usually 2; InvSort uses 0).
    std::string keybind_label(int vk, bool awaiting, int mode, int always_mode = 2);

    // Right-align the next widget on the current line (keybind pills, etc.).
    // Vertically centers to the previous item's frame so checkbox + bind share one row.
    inline void same_line_right(float width, float height = -1.f)
    {
        const ImVec2 prev_min = ImGui::GetItemRectMin();
        const float prev_h = ImGui::GetItemRectSize().y;
        const float btn_h = height > 0.f ? height : ImGui::GetFrameHeight();
        const float win_pos_x = ImGui::GetWindowPos().x;
        const float scroll_x = ImGui::GetScrollX();
        const float content_right = win_pos_x - scroll_x + ImGui::GetWindowContentRegionMax().x;
        const float target_x = IM_FLOOR(content_right - width + 0.5f);
        // Center on the checkbox row so the pill lines up with the label, not the text top.
        float target_y = prev_min.y + (prev_h - btn_h) * 0.5f;
        target_y = IM_FLOOR(target_y + 0.5f);

        ImGui::SameLine(0.f, 0.f);
        ImGui::SetCursorScreenPos(ImVec2(target_x, target_y));
    }

    // Checkbox + optional right-aligned keybind on one vertically centered row.
    inline void align_toggle_row()
    {
        ImGui::AlignTextToFramePadding();
    }

    // Shared keybind pill used across tabs — fixed min width, rounded, theme colors.
    // `str_id` should be unique (e.g. "fly_bind"). Returns true when clicked.
    bool keybind_pill(const char* str_id, bool awaiting, const char* label);
};