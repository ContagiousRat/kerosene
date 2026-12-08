#define IMGUI_DEFINE_MATH_OPERATORS

#include "gui.h"
#include "gui_font.h"
#include "fonts_web.h"
#include "gui_colors.h"

#include "imgui_freetype.h"
#include "Core/WebAuth/skStr.h"
#include "Core/Features/Cheats/MM2/MM2.h"
#include "Core/Features/PlayerList/AvatarCache.h"
#include "Core/Graphics/Graphics.h"
#include "Globals.hxx"
#include "features/visuals/ESPPreview.h"
#include "kerosene_bridge/JewsploitBridge.h"

#include <d3d11.h>
#include <shellapi.h>
#include <Windows.h>

#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "ole32.lib")


#pragma optimize("", off)

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <algorithm>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <cmath>

std::vector<TabCategory> categories;

namespace {

	struct ComboAnim
	{
		float open_anim = 0.f;
		float close_progress = 0.f;
		bool closing = false;
		bool was_open = false;
	};

	int s_font_family = 0;
}

// ---------------------------------------------------------------------------
//  Memory / Titan style primitives (flat, square, violet accent frame).
// ---------------------------------------------------------------------------
namespace
{
	inline ImU32 MemCol(const ImVec4& c) { return ImGui::GetColorU32(c); }
	inline ImU32 MemRGB(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

	inline ImVec4 MemLerpCol(const ImVec4& a, const ImVec4& b, float t)
	{
		t = ImClamp(t, 0.f, 1.f);
		return ImVec4(
			a.x + (b.x - a.x) * t,
			a.y + (b.y - a.y) * t,
			a.z + (b.z - a.z) * t,
			a.w + (b.w - a.w) * t);
	}

	inline float MemApproach(float cur, float target, float speed, float dt)
	{
		const float t = 1.f - expf(-speed * dt);
		cur = cur + (target - cur) * t;
		if (fabsf(cur - target) < 0.001f)
			cur = target;
		return cur;
	}

	// Memory UI fill_tab_rail_bg — gradient band behind mini tab boxes.
	void MemFillTabRailBg(ImDrawList* dl, const ImVec2& origin, const ImVec2& end)
	{
		const float x0 = std::floor(origin.x);
		const float y0 = std::floor(origin.y);
		const float x1 = std::floor(end.x);
		const float y1 = std::floor(end.y);
		const ImU32 top = MemCol(ui::colors::bg_tab_top);
		const ImU32 bot = MemRGB(16, 16, 18);
		dl->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x1, y1), top, top, bot, bot);
		dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + 1.f), MemCol(ui::colors::bg_band_hi1));
		dl->AddRectFilled(ImVec2(x0, y0 + 1.f), ImVec2(x1, y0 + 2.f), MemCol(ui::colors::bg_band_hi0));
	}

	void MemDrawTabSep(ImDrawList* dl, float x, float y0, float y1)
	{
		dl->AddRectFilled(ImVec2(x, y0), ImVec2(x + 1.f, y1), MemCol(ui::colors::sep));
	}

	void MemCrispRect(ImDrawList* dl, const ImVec2& a, const ImVec2& b, ImU32 col, float rounding = 0.f)
	{
		const ImDrawListFlags flags = dl->Flags;
		dl->Flags &= ~ImDrawListFlags_AntiAliasedLines;
		dl->AddRect(a, b, col, rounding, 0, 1.f);
		dl->Flags = flags;
	}

	// Soft moving sheen travelling along an accent bar.
	void MemAccentShine(ImDrawList* dl, float x0, float y, float x1, float h)
	{
		const float span = x1 - x0;
		if (span < 40.f)
			return;
		const float cycle = span + 320.f;
		float pos = (float)std::fmod(ImGui::GetTime() * 130.0, (double)cycle);
		const float cx = (x0 - 160.f) + pos;
		const float half = 150.f;
		const float a = cx - half;
		const float b = cx + half;
		if (b < x0 || a > x1)
			return;

		dl->PushClipRect(ImVec2(x0, y), ImVec2(x1, y + h), true);
		dl->AddRectFilledMultiColor(ImVec2(a, y), ImVec2(cx, y + h),
			MemRGB(255, 255, 255, 0), MemRGB(255, 255, 255, 48),
			MemRGB(255, 255, 255, 48), MemRGB(255, 255, 255, 0));
		dl->AddRectFilledMultiColor(ImVec2(cx, y), ImVec2(b, y + h),
			MemRGB(255, 255, 255, 48), MemRGB(255, 255, 255, 0),
			MemRGB(255, 255, 255, 0), MemRGB(255, 255, 255, 48));
		dl->PopClipRect();
	}

	void MemAccentBar(ImDrawList* dl, float x0, float y, float x1, float thickness, bool shine = true)
	{
		x0 = std::floor(x0);
		y = std::floor(y);
		x1 = std::floor(x1);
		thickness = (std::max)(1.f, std::floor(thickness + 0.5f));

		const ImU32 black = MemRGB(0, 0, 0, 255);
		dl->AddRectFilled(ImVec2(x0, y + 1.f), ImVec2(x1, y + 1.f + thickness), MemCol(ui::colors::main));
		dl->AddRectFilled(ImVec2(x0, y), ImVec2(x1, y + 1.f), black);
		dl->AddRectFilled(ImVec2(x0, y + 1.f + thickness), ImVec2(x1, y + 2.f + thickness), black);
		dl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + 1.f, y + 2.f + thickness), black);
		dl->AddRectFilled(ImVec2(x1 - 1.f, y), ImVec2(x1, y + 2.f + thickness), black);
		if (shine)
			MemAccentShine(dl, x0, y + 1.f, x1, thickness);
	}

	// 1px black / Npx accent / 1px black, then the inner shell fill (rounded).
	void MemAccentFrame(ImDrawList* dl, const ImVec2& a, const ImVec2& b, float thick)
	{
		const float r = ui::rounding;
		dl->AddRectFilled(a, b, MemRGB(0, 0, 0, 255), r);

		const ImVec2 ia(a.x + 1.f, a.y + 1.f);
		const ImVec2 ib(b.x - 1.f, b.y - 1.f);
		dl->AddRectFilled(ia, ib, MemCol(ui::colors::main), ImMax(0.f, r - 1.f));

		const ImVec2 ca(ia.x + thick, ia.y + thick);
		const ImVec2 cb(ib.x - thick, ib.y - thick);
		dl->AddRectFilled(ca, cb, MemCol(ui::colors::background), ImMax(0.f, r - 1.f - thick));
		MemCrispRect(dl, ca, cb, MemRGB(0, 0, 0, 255), ImMax(0.f, r - 1.f - thick));
	}

	void MemBandHighlight(ImDrawList* dl, const ImVec2& a, const ImVec2& b)
	{
		dl->AddRectFilled(ImVec2(a.x + 1.f, a.y + 1.f), ImVec2(b.x - 1.f, a.y + 2.f), MemCol(ui::colors::bg_band_hi0));
		dl->AddRectFilled(ImVec2(a.x + 1.f, a.y + 2.f), ImVec2(b.x - 1.f, a.y + 3.f), MemCol(ui::colors::bg_band_hi1));
	}

	inline ImVec2 MemShellOrigin()
	{
		const ImVec2 p = ImGui::GetWindowPos();
		return ImVec2(p.x + ui::shell_pad + ui::shell_frame,
			p.y + ui::shell_pad + ui::shell_frame);
	}

	inline ImVec2 MemShellSize()
	{
		return ImVec2(ui::size.x - (ui::shell_pad + ui::shell_frame) * 2.f,
			ui::size.y - (ui::shell_pad + ui::shell_frame) * 2.f);
	}

	struct CardRect { float x, y, w, h; };
	std::vector<CardRect> s_card_rects;

	// Memory UI draw_card outline: dark outer L/R/B + light inner inset.
	void MemStrokeCard(ImDrawList* dl, float x0, float y0, float x1, float y1, float accent_total)
	{
		const ImU32 dark = MemCol(ui::colors::card_outline_dark);
		const ImU32 light = MemCol(ui::colors::card_outline);
		dl->AddRectFilled(ImVec2(x0, y0 + accent_total), ImVec2(x0 + 1.f, y1), dark);
		dl->AddRectFilled(ImVec2(x1 - 1.f, y0 + accent_total), ImVec2(x1, y1), dark);
		dl->AddRectFilled(ImVec2(x0, y1 - 1.f), ImVec2(x1, y1), dark);
		dl->AddRectFilled(ImVec2(x0 + 1.f, y0 + accent_total), ImVec2(x0 + 2.f, y1 - 1.f), light);
		dl->AddRectFilled(ImVec2(x1 - 2.f, y0 + accent_total), ImVec2(x1 - 1.f, y1 - 1.f), light);
		dl->AddRectFilled(ImVec2(x0 + 1.f, y1 - 2.f), ImVec2(x1 - 1.f, y1 - 1.f), light);
	}

	// Cards stay in the same place — only chrome changes per gui style.
	void MemCard(ImDrawList* dl, float x, float y, float w, float h, const char* title)
	{
		x = std::floor(x);
		y = std::floor(y);
		w = std::floor(w);
		h = std::floor(h);
		if (h < 12.f)
			h = 12.f;

		const float x0 = x;
		const float y0 = y;
		const float x1 = x + w;
		const float y1 = y + h;
		const int style = ui::gui_style;
		const bool has_title = title && title[0] && !(title[0] == '#' && title[1] == '#');

		auto draw_title = [&](float tx, float ty) {
			if (!has_title)
				return;
			ImFont* f = font.spacegrotesk_medium[1] ? font.spacegrotesk_medium[1] : ImGui::GetFont();
			ImGui::PushFont(f);
			dl->AddText(ImVec2(IM_FLOOR(tx + 0.5f), IM_FLOOR(ty + 0.5f)),
				MemCol(ui::colors::text_muted), title);
			ImGui::PopFont();
		};

		if (style == 1)
		{
			// Modern — sharp panel, left accent rail.
			dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), MemCol(ui::colors::bg_card));
			dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + 3.f, y1), MemCol(ui::colors::main));
			dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), MemCol(ui::colors::card_outline_dark), 0.f, 0, 1.f);
			s_card_rects.push_back({ x, y, w, h });
			draw_title(x0 + 14.f, y0 + 8.f);
			return;
		}
		if (style == 2)
		{
			// Fitting — flat tile, thin top rule, hairline edge.
			dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), MemCol(ui::colors::bg_card));
			dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + 1.f), MemCol(ui::colors::main));
			dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), MemCol(ui::colors::sep), 0.f, 0, 1.f);
			s_card_rects.push_back({ x, y, w, h });
			draw_title(x0 + 12.f, y0 + 6.f);
			return;
		}
		if (style == 3)
		{
			// Soft — rounded card + soft border (same slot, different look).
			const float rr = ImMax(8.f, ui::card_rounding > 0.f ? ui::card_rounding : 10.f);
			dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), MemCol(ui::colors::bg_card), rr);
			dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), MemCol(ui::colors::card_outline), rr, 0, 1.25f);
			dl->AddRectFilled(ImVec2(x0 + 12.f, y0 + 8.f), ImVec2(x0 + 28.f, y0 + 12.f), MemCol(ui::colors::main), 3.f);
			s_card_rects.push_back({ x, y, w, h });
			draw_title(x0 + 34.f, y0 + 10.f);
			return;
		}

		// Module — original Memory accent-bar card.
		const float accent_h = 2.f;
		const float accent_total = 1.f + accent_h + 1.f;
		dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), MemCol(ui::colors::bg_card));
		MemAccentBar(dl, x0, y0, x1, accent_h, true);
		MemStrokeCard(dl, x0, y0, x1, y1, accent_total);
		s_card_rects.push_back({ x, y, w, h });
		draw_title(x0 + 20.f, y0 + accent_total + 1.f);
	}

	// Child content is drawn after the card, so redraw the outline on top.
	void FlushCardOutlines()
	{
		if (s_card_rects.empty())
			return;
		// Only Module uses the Memory restroke pass.
		if (ui::gui_style != 0)
		{
			s_card_rects.clear();
			return;
		}
		ImDrawList* fg = ImGui::GetForegroundDrawList();
		const ImVec2 menu_min = ImGui::GetWindowPos();
		const ImVec2 menu_max(menu_min.x + ui::size.x, menu_min.y + ui::size.y);
		fg->PushClipRect(
			ImVec2(menu_min.x - 2.f, menu_min.y - 2.f),
			ImVec2(menu_max.x + 2.f, menu_max.y + 2.f),
			false);

		const float accent_total = 1.f + 2.f + 1.f;
		const ImU32 dark = MemCol(ui::colors::card_outline_dark);
		float min_x = 1e9f;
		float max_r = -1e9f;
		for (const CardRect& c : s_card_rects)
		{
			MemStrokeCard(fg, c.x, c.y, c.x + c.w, c.y + c.h, accent_total);
			min_x = (std::min)(min_x, c.x);
			max_r = (std::max)(max_r, c.x + c.w);
		}

		float left_y0 = 1e9f, left_y1 = -1e9f;
		float right_y0 = 1e9f, right_y1 = -1e9f;
		for (const CardRect& c : s_card_rects)
		{
			if (c.x - min_x < 4.f)
			{
				left_y0 = (std::min)(left_y0, c.y);
				left_y1 = (std::max)(left_y1, c.y + c.h);
			}
			if ((c.x + c.w) > max_r - 4.f)
			{
				right_y0 = (std::min)(right_y0, c.y);
				right_y1 = (std::max)(right_y1, c.y + c.h);
			}
		}
		if (left_y1 > left_y0)
			fg->AddRectFilled(ImVec2(min_x, left_y0 + accent_total), ImVec2(min_x + 1.f, left_y1), dark);
		if (right_y1 > right_y0)
			fg->AddRectFilled(ImVec2(max_r - 1.f, right_y0 + accent_total), ImVec2(max_r, right_y1), dark);

		fg->PopClipRect();
		s_card_rects.clear();
	}
}

std::string to_lower(const std::string& str) {
	std::string result = str;
	std::transform(result.begin(), result.end(), result.begin(),
		[](unsigned char c) { return std::tolower(c); });
	return result;
}

void ui::initialize_images()
{
	
	
}

void ui::initialize_fonts()
{
	ImGuiIO& io = ImGui::GetIO(); (void)io;
	io.IniFilename = NULL;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

	ImFontConfig spacegrotesk_cfg;
	spacegrotesk_cfg.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_ForceAutoHint | ImGuiFreeTypeBuilderFlags_LoadColor;

	spacegrotesk_cfg.Density = 1.f;
	spacegrotesk_cfg.OversampleH = 2;
	spacegrotesk_cfg.OversampleV = 2;
	spacegrotesk_cfg.PixelSnapH = true;
	spacegrotesk_cfg.FontDataOwnedByAtlas = false;

	
	// 0-4 embedded, 5-9 Windows fonts (external menu).
	static const struct { const unsigned char* data; unsigned int size; } kEmbedded[] = {
		{ PoppinsMedium, (unsigned int)sizeof(PoppinsMedium) },
		{ FontInter, (unsigned int)sizeof(FontInter) },
		{ FontManrope, (unsigned int)sizeof(FontManrope) },
		{ FontOutfit, (unsigned int)sizeof(FontOutfit) },
		{ FontSpaceGrotesk, (unsigned int)sizeof(FontSpaceGrotesk) },
	};
	static const int kEmbeddedCount = (int)(sizeof(kEmbedded) / sizeof(kEmbedded[0]));
	static const int kFamilyCount = 10;

	int fam = Globals::Settings::Font_Family;
	if (fam < 0 || fam >= kFamilyCount)
		fam = 0;
	s_font_family = fam;

	ImFontConfig text_cfg = spacegrotesk_cfg;
	auto add_size = [&](float px) -> ImFont* {
		if (fam < kEmbeddedCount)
		{
			return io.Fonts->AddFontFromMemoryTTF(
				(void*)kEmbedded[fam].data, (int)kEmbedded[fam].size, px, &text_cfg, io.Fonts->GetGlyphRangesCyrillic());
		}
		char windir[MAX_PATH]{};
		::GetWindowsDirectoryA(windir, MAX_PATH);
		const char* file = "segoeui.ttf";
		switch (fam)
		{
		case 5: file = "segoeui.ttf"; break;
		case 6: file = "consola.ttf"; break;
		case 7: file = "CascadiaMono.ttf"; break;
		case 8: file = "verdana.ttf"; break;
		case 9: file = "tahoma.ttf"; break;
		default: break;
		}
		char path[MAX_PATH]{};
		snprintf(path, sizeof(path), "%s\\Fonts\\%s", windir, file);
		ImFont* f = io.Fonts->AddFontFromFileTTF(path, px, &text_cfg, io.Fonts->GetGlyphRangesCyrillic());
		if (!f && fam == 7)
		{
			snprintf(path, sizeof(path), "%s\\Fonts\\CascadiaCode.ttf", windir);
			f = io.Fonts->AddFontFromFileTTF(path, px, &text_cfg, io.Fonts->GetGlyphRangesCyrillic());
		}
		if (!f)
		{
			f = io.Fonts->AddFontFromMemoryTTF(
				(void*)kEmbedded[0].data, (int)kEmbedded[0].size, px, &text_cfg, io.Fonts->GetGlyphRangesCyrillic());
		}
		return f;
	};

	font.montserrat_semibold[0] = add_size(22.f);
	font.spacegrotesk_medium[0] = add_size(24.0f);
	font.spacegrotesk_medium[1] = add_size(16.0f);
	font.spacegrotesk_medium[2] = add_size(20.0f);
	font.spacegrotesk_medium[3] = add_size(18.0f);
	font.tab_icon = io.Fonts->AddFontFromMemoryTTF(tab_font, sizeof(tab_font), 16.0f, &spacegrotesk_cfg, io.Fonts->GetGlyphRangesCyrillic());
	font.widget_icon[0] = io.Fonts->AddFontFromMemoryTTF(tab_font, sizeof(tab_font), 12.0f, &spacegrotesk_cfg, io.Fonts->GetGlyphRangesCyrillic());
	font.widget_icon[1] = io.Fonts->AddFontFromMemoryTTF(tab_font, sizeof(tab_font), 16.0f, &spacegrotesk_cfg, io.Fonts->GetGlyphRangesCyrillic());
	font.notification_icon = io.Fonts->AddFontFromMemoryTTF(notification_font, sizeof(notification_font), 12.0f, &spacegrotesk_cfg, io.Fonts->GetGlyphRangesCyrillic());

	// Lucide search icon — try next-to-exe, then Dependencies/Fonts.
	font.lucide = nullptr;
	{
		static const ImWchar kLucideSearchRange[] = { 0xE151, 0xE151, 0 };
		ImFontConfig icon_cfg = spacegrotesk_cfg;
		icon_cfg.FontDataOwnedByAtlas = false;
		icon_cfg.GlyphMinAdvanceX = 14.f;

		char module_path[MAX_PATH] = {};
		GetModuleFileNameA(nullptr, module_path, MAX_PATH);
		std::string dir = module_path;
		const size_t slash = dir.find_last_of("\\/");
		if (slash != std::string::npos)
			dir.resize(slash + 1);

		const char* candidates[] = {
			XS("lucide.ttf").c_str(),
			XS("Fonts\\lucide.ttf").c_str(),
			XS("Dependencies\\Fonts\\lucide.ttf").c_str(),
			XS("..\\Dependencies\\Fonts\\lucide.ttf").c_str(),
			XS("..\\chronic\\Dependencies\\Fonts\\lucide.ttf").c_str(),
			XS("chronic\\Dependencies\\Fonts\\lucide.ttf").c_str(),
			XS("..\\kerosene\\Dependencies\\Fonts\\lucide.ttf").c_str(),
			XS("kerosene\\Dependencies\\Fonts\\lucide.ttf").c_str(),
		};
		for (const char* rel : candidates)
		{
			const std::string full = dir + rel;

			// ImGui asserts inside AddFontFromFileTTF when the file cannot be opened.
			// Check candidates first so missing optional paths never abort startup.
			const DWORD full_attrs = GetFileAttributesA(full.c_str());
			if (full_attrs != INVALID_FILE_ATTRIBUTES &&
				(full_attrs & FILE_ATTRIBUTE_DIRECTORY) == 0)
			{
				font.lucide = io.Fonts->AddFontFromFileTTF(full.c_str(), 14.0f, &icon_cfg, kLucideSearchRange);
				if (font.lucide)
					break;
			}

			const DWORD rel_attrs = GetFileAttributesA(rel);
			if (rel_attrs != INVALID_FILE_ATTRIBUTES &&
				(rel_attrs & FILE_ATTRIBUTE_DIRECTORY) == 0)
			{
				font.lucide = io.Fonts->AddFontFromFileTTF(rel, 14.0f, &icon_cfg, kLucideSearchRange);
				if (font.lucide)
					break;
			}
		}
	}

	io.FontDefault = font.spacegrotesk_medium[1];
}

void ui::apply_pending_font()
{
	if (pending_font_family < 0)
		return;
	int fam = pending_font_family;
	pending_font_family = -1;
	if (fam < 0 || fam > 9)
		fam = 0;
	if (fam == s_font_family && font.spacegrotesk_medium[1] != nullptr)
		return;

	Globals::Settings::Font_Family = fam;
	ImGuiIO& io = ImGui::GetIO();
	ImGui_ImplDX11_InvalidateDeviceObjects();
	io.Fonts->Clear();
	initialize_fonts();
	io.Fonts->Build();
	ImGui_ImplDX11_CreateDeviceObjects();
	Tahoma_BoldXP = font.spacegrotesk_medium[1];
}

void ui::items::text_shadow(ImDrawList* draw_list, ImVec2 pos, ImColor text_color, const char* text, ImFont* font = nullptr, float font_size = 0.0f){
	ImVec2 shadow_offset = ImVec2(1.0f, 1.0f); 
	ImColor shadow_color = IM_COL32(0, 0, 0, text_color.Value.w * 255); 

	if (font == nullptr)
		font = ImGui::GetFont();

	// Use the passed font's own size — GetFontSize() is the active stack font
	// and mis-sizes sidebar icons / labels when a different ImFont* is drawn.
	if (font_size == 0.0f)
		font_size = font ? font->FontSize : ImGui::GetFontSize();

	pos.x = floorf(pos.x);
	pos.y = floorf(pos.y);

	draw_list->AddText(font, font_size, ImVec2(pos.x + shadow_offset.x, pos.y + shadow_offset.y), shadow_color, text);

	draw_list->AddText(font, font_size, pos, text_color, text);
}

void ui::text_line(const char* txt, ImVec4 col){
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems || !txt || !txt[0])
        return;

    ImGui::PushFont(font.spacegrotesk_medium[1]);
    const ImVec2 sz = ImGui::CalcTextSize(txt);
    const ImVec2 pos = window->DC.CursorPos;
    const ImRect bb(pos, ImVec2(pos.x + sz.x, pos.y + sz.y));
    ImGui::ItemSize(bb, 0.f);
    if (ImGui::ItemAdd(bb, 0))
        window->DrawList->AddText(pos, ImGui::GetColorU32(col), txt);
    ImGui::PopFont();
}

void ui::open_popup_left(const char* id)
{
    const ImVec2 rmin = ImGui::GetItemRectMin();
    const ImVec2 rmax = ImGui::GetItemRectMax();

    // Mode menus are short; flip upward when the bind sits near the bottom of
    // a card so "always" / last rows are not chopped by the next section.
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const float est_h = line * 3.6f + 20.f;
    float clip_b = ImGui::GetIO().DisplaySize.y;
    if (ImGuiWindow* root = ImGui::GetCurrentWindow() ? ImGui::GetCurrentWindow()->RootWindow : nullptr)
        clip_b = root->InnerClipRect.Max.y;

    float pivot_y = 0.f;
    float pos_y = rmin.y;
    if (rmin.y + est_h > clip_b - 6.f)
    {
        pivot_y = 1.f;
        pos_y = rmax.y;
    }

    ImGui::SetNextWindowPos(ImVec2(rmin.x - 4.f, pos_y), ImGuiCond_Always, ImVec2(1.f, pivot_y));
    ImGui::OpenPopup(id);
}

bool ui::begin_popup_boxed(const char* id)
{
    const bool opened = ImGui::IsPopupOpen(id);
    const float dt = ImClamp(ImGui::GetIO().DeltaTime, 0.f, 0.05f);
    struct PopFade { float t = 0.f; };
    static std::unordered_map<ImGuiID, PopFade> fades;
    PopFade& fade = fades[ImGui::GetID(id)];
    if (!opened)
        fade.t = 0.f;
    else
        fade.t = ImMin(1.f, fade.t + dt * 8.f);
    const float e = fade.t * fade.t * (3.f - 2.f * fade.t);

    // Hug the words. 18px is a step up from the 16px body, not a headline.
    if (font.spacegrotesk_medium[3])
        ImGui::PushFont(font.spacegrotesk_medium[3]);
    ImGui::SetNextWindowSizeConstraints(ImVec2(0.f, 0.f), ImVec2(220.f, 720.f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, 0.22f));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.09f, 0.09f, 0.11f, 0.98f));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.4f + 0.6f * e);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.f, 8.f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.f, 4.f));
    ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize
        | ImGuiWindowFlags_NoTitleBar
        | ImGuiWindowFlags_NoResize
        | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoScrollbar
        | ImGuiWindowFlags_NoScrollWithMouse;
    const bool open = ImGui::BeginPopup(id, flags);
    if (!open)
    {
        ImGui::PopStyleVar(4);
        ImGui::PopStyleColor(2);
        if (font.spacegrotesk_medium[3])
            ImGui::PopFont();
    }
    else
    {
        if (ImGuiWindow* w = ImGui::GetCurrentWindow())
            ImGui::BringWindowToDisplayFront(w);
        ImGui::PushItemWidth(-1.f);
    }
    return open;
}

void ui::end_popup_boxed()
{
    ImGui::PopItemWidth();
    ImGui::EndPopup();
    ImGui::PopStyleVar(4);
    ImGui::PopStyleColor(2);
    if (font.spacegrotesk_medium[3])
        ImGui::PopFont();
}

void ui::tooltip(const char* fmt, ...)
{
	(void)fmt;
	// Tooltips / hover comments disabled
}

std::string ui::keybind_label(int vk, bool awaiting, int mode, int always_mode)
{
    if (awaiting)
        return XS("press key...");
    if (mode == always_mode)
        return XS("always");
    return key_name(vk);
}

std::string ui::key_name(int vk)
{
    static char buf[64];
    std::string out;
    switch (vk)
    {
    case 0: out = XS("none"); break;
    case VK_LBUTTON: out = XS("mouse1"); break;
    case VK_RBUTTON: out = XS("mouse2"); break;
    case VK_MBUTTON: out = XS("mouse3"); break;
    case VK_XBUTTON1: out = XS("mouse4"); break;
    case VK_XBUTTON2: out = XS("mouse5"); break;
    case VK_LSHIFT: out = XS("lshift"); break;
    case VK_RSHIFT: out = XS("rshift"); break;
    case VK_LCONTROL: out = XS("lctrl"); break;
    case VK_RCONTROL: out = XS("rctrl"); break;
    case VK_LMENU: out = XS("lalt"); break;
    case VK_RMENU: out = XS("ralt"); break;
    case VK_SPACE: out = XS("space"); break;
    case VK_TAB: out = XS("tab"); break;
    case VK_CAPITAL: out = XS("caps"); break;
    case VK_ESCAPE: out = XS("esc"); break;
    case VK_RETURN: out = XS("enter"); break;
    case VK_BACK: out = XS("backspace"); break;
    case VK_INSERT: out = XS("insert"); break;
    case VK_DELETE: out = XS("delete"); break;
    case VK_HOME: out = XS("home"); break;
    case VK_END: out = XS("end"); break;
    case VK_PRIOR: out = XS("page up"); break;
    case VK_NEXT: out = XS("page down"); break;
    case VK_LEFT: out = XS("left"); break;
    case VK_RIGHT: out = XS("right"); break;
    case VK_UP: out = "up"; break;
    case VK_DOWN: out = XS("down"); break;
    case VK_SNAPSHOT: out = XS("print screen"); break;
    case VK_SCROLL: out = XS("scroll lock"); break;
    case VK_PAUSE: out = XS("pause"); break;
    case VK_NUMLOCK: out = XS("num lock"); break;
    case VK_NUMPAD0: out = XS("num 0"); break;
    case VK_NUMPAD1: out = XS("num 1"); break;
    case VK_NUMPAD2: out = XS("num 2"); break;
    case VK_NUMPAD3: out = XS("num 3"); break;
    case VK_NUMPAD4: out = XS("num 4"); break;
    case VK_NUMPAD5: out = XS("num 5"); break;
    case VK_NUMPAD6: out = XS("num 6"); break;
    case VK_NUMPAD7: out = XS("num 7"); break;
    case VK_NUMPAD8: out = XS("num 8"); break;
    case VK_NUMPAD9: out = XS("num 9"); break;
    case VK_MULTIPLY: out = XS("num *"); break;
    case VK_ADD: out = XS("num +"); break;
    case VK_SEPARATOR: out = XS("num sep"); break;
    case VK_SUBTRACT: out = XS("num -"); break;
    case VK_DECIMAL: out = XS("num ."); break;
    case VK_DIVIDE: out = XS("num /"); break;
    default: break;
    }

    if (out.empty() && vk > 0)
    {
        UINT scan = MapVirtualKeyA((UINT)vk, MAPVK_VK_TO_VSC);
        LONG lparam = (LONG)(scan << 16);
        
        switch (vk)
        {
        case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
        case VK_PRIOR: case VK_NEXT: case VK_LEFT: case VK_RIGHT:
        case VK_UP: case VK_DOWN: case VK_RCONTROL: case VK_RMENU:
        case VK_LWIN: case VK_RWIN: case VK_APPS: case VK_DIVIDE:
        case VK_NUMLOCK: case VK_SNAPSHOT:
            lparam |= (1L << 24);
            break;
        default: break;
        }

        if (scan != 0 && GetKeyNameTextA(lparam, buf, (int)sizeof(buf)) > 0)
            out = buf;
        else
        {
            const std::string fmt = XS("vk %d");
            std::snprintf(buf, sizeof(buf), fmt.c_str(), vk);
            out = buf;
        }
    }
    else if (out.empty())
    {
        out = XS("none");
    }
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = (char)::tolower((unsigned char)out[i]);
    return out;
}

struct Notification {
	std::string message;
	std::string icon;
	float alpha = 0.0f;
	float timer = 0.0f;
	bool fading_out = false;
	float duration = 3.0f;
	float target_y = 0.0f;
	float current_y = 0.0f;
	bool placed = false;
	ImVec4 bg_color = ui::colors::background_dark;
	ImVec4 icon_color = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
	bool left_side = false;
};

std::vector<Notification> notifications;
std::mutex notifications_mutex;

void ui::add_notification(const std::string& icon, const std::string& msg, const ImVec4& icon_color) {
	add_notification_ex(icon, msg, icon_color, 3.0f, false, ui::colors::background_dark);
}

void ui::add_notification_ex(const std::string& icon, const std::string& msg,
    const ImVec4& icon_color, float duration, bool left, const ImVec4& bg) {
	Notification note;
	note.message = msg;
	note.icon = icon;
	note.duration = duration;
	note.bg_color = bg;
	note.icon_color = icon_color;
	note.left_side = left;
	std::lock_guard<std::mutex> lock(notifications_mutex);
	notifications.push_back(std::move(note));
}

void ui::render_notification() {
	const float padding = 14.0f;
	const ImVec2 viewport_pos = ImGui::GetMainViewport()->WorkPos;
	const ImVec2 viewport_size = ImGui::GetMainViewport()->Size;
	float total_offset = 0.0f;
	float total_offset_left = 0.0f;
	std::lock_guard<std::mutex> lock(notifications_mutex);

	for (int i = 0; i < notifications.size(); ++i) {
		Notification& note = notifications[i];
		float delta = ImGui::GetIO().DeltaTime;
		note.timer += delta;

		if (!note.fading_out) {
			note.alpha = ImClamp(note.alpha + delta * 3.0f, 0.0f, 1.0f);
			if (note.timer >= note.duration)
				note.fading_out = true;
		}
		else {
			note.alpha = ImClamp(note.alpha - delta * 2.0f, 0.0f, 1.0f);
		}

		if (note.fading_out && note.alpha <= 0.0f) {
			notifications.erase(notifications.begin() + i);
			--i;
			continue;
		}

		ImGui::PushFont(font.notification_icon);
		ImVec2 icon_size = ImGui::CalcTextSize(note.icon.c_str());
		ImGui::PopFont();

		ImGui::PushFont(font.spacegrotesk_medium[1]);
		ImVec2 text_size = ImGui::CalcTextSize(note.message.c_str());
		ImGui::PopFont();

		ImVec2 box_size(
			10.f + icon_size.x + 10.f + 1.f + 8.f + text_size.x + 10.f,
			ImMax(icon_size.y, text_size.y) + 10.0f);

		
		float target_y = viewport_pos.y + padding + (note.left_side ? total_offset_left : total_offset);
		note.target_y = target_y;
		if (!note.placed)
		{
			note.current_y = target_y;
			note.placed = true;
		}
		else
		{
			const float k = ImClamp(delta * 10.0f, 0.0f, 1.0f);
			note.current_y += (note.target_y - note.current_y) * k;
		}

		ImVec2 pos = note.left_side
			? ImVec2(viewport_pos.x + 15.0f, note.current_y)
			: ImVec2(viewport_pos.x + viewport_size.x - box_size.x - padding, note.current_y);

		ImDrawList* draw = ImGui::GetForegroundDrawList();
		draw->AddRectFilled(ImVec2(pos.x, pos.y), ImVec2(pos.x + box_size.x, pos.y + box_size.y), ImColor(note.bg_color.x, note.bg_color.y, note.bg_color.z, note.alpha), 6.0f);
		draw->AddRect(ImVec2(pos.x, pos.y), ImVec2(pos.x + box_size.x, pos.y + box_size.y), ImGui::GetColorU32(ui::colors::outline), 6.0f);

		ImGui::PushFont(font.notification_icon);
		const float icon_y = floorf(pos.y + (box_size.y - icon_size.y) * 0.5f);
		draw->AddText(
			ImVec2(floorf(pos.x + 10), icon_y),
			ImColor(note.icon_color.x, note.icon_color.y, note.icon_color.z, note.alpha),
			note.icon.c_str()
		);
		ImGui::PopFont();

		float line_x = pos.x + 15 + icon_size.x + 5.0f;
		float line_y_start = pos.y + 5.0f;
		float line_y_end = pos.y + box_size.y - 5.0f;
		draw->AddLine(
			ImVec2(line_x - 1, line_y_start),
			ImVec2(line_x - 1, line_y_end),
			ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, note.alpha * 0.3f)),
			1.0f
		);

		ImGui::PushFont(font.spacegrotesk_medium[1]);
		const float msg_y = floorf(pos.y + (box_size.y - text_size.y) * 0.5f);
		draw->AddText(
			ImVec2(floorf(line_x + 8), msg_y),
			ImColor(1.0f, 1.0f, 1.0f, note.alpha),
			note.message.c_str()
		);
		ImGui::PopFont();

		if (note.left_side)
			total_offset_left += box_size.y + 5.0f;
		else
			total_offset += box_size.y + 5.0f;
	}
}

static float left_cursor_y = 0.0f;
static float right_cursor_y = 0.0f;
static ImVec2 base_pos_left = ImVec2(0, 0);
static ImVec2 base_pos_right = ImVec2(0, 0);
static float spacing_x = 12.0f; 
static float spacing_y = 8.0f; 

bool instant_switch = false; 

void ui::apply_layout(float dt)
{
	(void)dt;

	// Fixed menu size/position — styles only change chrome (rounding, widgets, cards).
	int style = Globals::Settings::UI_Style;
	if (style < 0 || style > 3)
		style = 0;

	struct StylePack {
		float rounding;
		float frame_r;
		float card_r;
		float space_x;
		float space_y;
		float item_x;
		float item_y;
	};
	static const StylePack kStyles[4] = {
		{ 12.f,  6.f,  0.f, 12.f,  8.f,  8.f,  6.f }, // Module
		{  4.f,  2.f,  0.f, 12.f,  8.f, 10.f,  8.f }, // Modern — sharp
		{  8.f,  3.f,  0.f, 12.f,  6.f,  6.f,  4.f }, // Fitting — denser widgets
		{ 18.f, 12.f, 12.f, 12.f, 10.f, 10.f,  8.f }, // Soft — rounder
	};
	const StylePack& pack = kStyles[style];

	static int s_prev_style = -1;
	if (s_prev_style != style)
	{
		force_expand_children = true;
		s_prev_style = style;
	}

	gui_style = style;
	nav_sidebar = false;
	compact = false;

	// Never move/resize the shell — keep Module footprint.
	static const ImVec2 kSize(860.f, 720.f);
	size_main = kSize;
	size = kSize;
	sidebar_w_main = 176.f;
	sidebar_w = 176.f;
	header_h = 42.f;
	rail_h = 36.f;
	content_pad = 12.f;
	child_width = 300;
	shell_pad = 0.f;
	shell_frame = 0.f;

	rounding = pack.rounding;
	card_rounding = pack.card_r;
	spacing_x = pack.space_x;
	spacing_y = pack.space_y;

	ImGuiStyle& st = ImGui::GetStyle();
	st.WindowRounding = pack.rounding;
	st.ChildRounding = pack.card_r > 0.f ? pack.card_r : pack.rounding * 0.65f;
	st.FrameRounding = pack.frame_r;
	st.PopupRounding = pack.frame_r;
	st.ScrollbarRounding = pack.frame_r;
	st.GrabRounding = pack.frame_r;
	st.TabRounding = pack.frame_r;
	st.ItemSpacing = ImVec2(pack.item_x, pack.item_y);
	st.FramePadding = (style == 2) ? ImVec2(8.f, 4.f) : ImVec2(10.f, 6.f);
	st.WindowPadding = ImVec2(0.f, 0.f);
}

float ui::get_tab_alpha(int index)
{
	float target = (index == selected_tab_index) ? 1.0f : 0.0f;

	if (instant_switch)
		return target;

	if (tab_lerp_values.size() != categories.size())
		tab_lerp_values.resize(categories.size(), 0.0f);
	if (index < 0 || index >= (int)tab_lerp_values.size())
		return target;

	float& value = tab_lerp_values[index];
	// Instantly hide outgoing tabs so pages never overlap during fade-in.
	if (index != selected_tab_index)
	{
		value = 0.0f;
		return 0.0f;
	}

	const float speed = 22.0f;
	const float delta = ImGui::GetIO().DeltaTime;
	value = value + (target - value) * (1.0f - expf(-speed * delta));
	if (fabsf(value - target) < 0.002f)
		value = target;

	return value;
}

void ui::reset_positions(ImVec2 base_left, ImVec2 base_right, float space_x, float space_y)
{
	base_pos_left = base_left;
	base_pos_right = base_right;
	spacing_x = space_x;
	spacing_y = space_y;
	left_cursor_y = 0.0f;
	right_cursor_y = 0.0f;
}

void ui::section_divider()
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (!window || window->SkipItems)
        return;

    // Always sit below the last widget (checkbox or keybind pill) so the rule
    // cannot be painted across the pill.
    const ImVec2 last_min = ImGui::GetItemRectMin();
    const ImVec2 last_max = ImGui::GetItemRectMax();
    constexpr float gap = 6.f;
    const float y = IM_FLOOR(last_max.y + gap + 0.5f);

    const float x0 = window->ContentRegionRect.Min.x;
    float x1 = window->ContentRegionRect.Max.x;
    if (y <= last_max.y + 1.f)
        x1 = ImMin(x1, last_min.x - 8.f);

    if (x1 > x0 + 8.f)
    {
        window->DrawList->AddLine(
            ImVec2(x0, y), ImVec2(x1, y),
            ImGui::GetColorU32(ImVec4(1.f, 1.f, 1.f, 0.10f)), 1.f);
    }

    const float next_local = (y + gap + 1.f) - window->Pos.y + window->Scroll.y;
    ImGui::SetCursorPosY(next_local);
}

void ui::continue_row_gap()
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (!window || window->SkipItems)
        return;

    constexpr float gap = 6.f;
    const float y = IM_FLOOR(ImGui::GetItemRectMax().y + gap + 0.5f);
    const float next_local = (y + gap + 1.f) - window->Pos.y + window->Scroll.y;
    ImGui::SetCursorPosY(next_local);
}

bool ui::keybind_pill(const char* str_id, bool awaiting, const char* label)
{
    if (!str_id || !str_id[0])
        str_id = "##kb";
    if (!label)
        label = "";

    const ImVec2 prev_min = ImGui::GetItemRectMin();
    const float prev_h = ImGui::GetItemRectSize().y;
    const float frame_h = ImGui::GetFrameHeight();
    const float row_h = (prev_h >= 16.f && prev_h <= frame_h + 8.f) ? prev_h : frame_h;

    ImFont* pill_font = font.spacegrotesk_medium[3] ? font.spacegrotesk_medium[3] : ImGui::GetFont();
    ImGui::PushFont(pill_font);

    const float text_w = ImGui::CalcTextSize(label).x;
    const float always_w = ImGui::CalcTextSize("always").x;
    const float pad_x = 12.f;
    const float w = ImMax(ImMax(text_w, always_w) + pad_x * 2.f, 72.f);
    const float h = row_h;

    const float content_right = ImGui::GetWindowPos().x - ImGui::GetScrollX() + ImGui::GetWindowContentRegionMax().x;
    const float x = IM_FLOOR(content_right - w + 0.5f);
    const float y = IM_FLOOR(prev_min.y + (prev_h - h) * 0.5f + 0.5f);
    const float next_y = ImGui::GetCursorPosY();

    ImGui::SetCursorScreenPos(ImVec2(x, y));

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pad_x, 0.f));
    ImGui::PushStyleColor(ImGuiCol_Button, awaiting ? ui::colors::bg_active : ui::colors::keybind::background);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::colors::bg_hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui::colors::bg_active);
    ImGui::PushStyleColor(ImGuiCol_Border, ui::colors::keybind::outline_background);
    ImGui::PushStyleColor(ImGuiCol_Text, awaiting ? ui::colors::main : ui::colors::text);

    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s###kb_%s", label, str_id);
    const bool clicked = ImGui::Button(buf, ImVec2(w, h));

    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(3);
    ImGui::PopFont();

    // Next row stays under the checkbox. A taller or shifted pill must not push it.
    ImGui::SetCursorPosY(next_y);
    return clicked;
}

bool ui::feature_search_active()
{
	return feature_search[0] != '\0';
}

bool ui::feature_matches(const char* label)
{
	if (!label || !label[0])
	{
		suppress_next_sameline = false;
		return true;
	}
	if (!feature_search_active())
	{
		last_feature_visible = true;
		suppress_next_sameline = false;
		return true;
	}

	std::string visible = label;
	const size_t hash = visible.find("##");
	if (hash != std::string::npos)
		visible.resize(hash);

	bool match;
	if (visible.empty())
	{
		
		match = last_feature_visible;
	}
	else
	{
		const std::string hay = to_lower(visible);
		const std::string needle = to_lower(feature_search);
		match = hay.find(needle) != std::string::npos;
		last_feature_visible = match;
	}
	suppress_next_sameline = !match;
	return match;
}

float ui::draw_tab_toolbar(const char* const* subtabs, int subtab_count, int* selected_sub)
{
	// Memory UI draw_subrail — equal-width mini tab boxes with muted→accent lerp.
	ImFont* sub_font = font.spacegrotesk_medium[1] ? font.spacegrotesk_medium[1] : ImGui::GetFont();
	ImGui::PushFont(sub_font);

	const float bar_h = 32.f;
	const ImVec2 local = ImGui::GetCursorPos();
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	const float avail = ImGui::GetContentRegionAvail().x;
	const ImVec2 end(origin.x + avail, origin.y + bar_h);
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float dt = ImGui::GetIO().DeltaTime;

	MemFillTabRailBg(dl, origin, end);
	dl->AddRectFilled(ImVec2(origin.x, end.y - 1.f), ImVec2(end.x, end.y), MemCol(ui::colors::sep));

	static float s_sub_anim[16] = {};
	static int s_prev_sub = -1;
	static int s_prev_n = -1;
	const int n = (subtabs && subtab_count > 0 && selected_sub) ? subtab_count : 0;
	if (n > 0)
	{
		if (*selected_sub < 0) *selected_sub = 0;
		if (*selected_sub >= n) *selected_sub = n - 1;

		if (*selected_sub != s_prev_sub || n != s_prev_n)
		{
			// Keep page fully opaque — no see-through to chrome / previous content.
			ui::tab_page_alpha = 1.f;
			s_prev_sub = *selected_sub;
			s_prev_n = n;
		}

		const float seg_w = avail / (float)n;
		const int anim_n = (n < 16) ? n : 16;
		for (int i = 0; i < anim_n; ++i)
		{
			const ImVec2 a(origin.x + seg_w * (float)i, origin.y);
			ImGui::SetCursorScreenPos(a);
			ImGui::PushID(i);
			if (ImGui::InvisibleButton(XS("##subt").c_str(), ImVec2(seg_w, bar_h)))
				*selected_sub = i;
			ImGui::PopID();

			const bool hovered = ImGui::IsItemHovered();
			if (hovered)
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

			const bool active = (*selected_sub == i);
			const float target = active ? 1.f : (hovered ? 0.35f : 0.f);
			s_sub_anim[i] = MemApproach(s_sub_anim[i], target, 22.f, dt);

			const ImVec4 col = MemLerpCol(ui::colors::text_muted, ui::colors::main, s_sub_anim[i]);
			const ImVec2 ts = ImGui::CalcTextSize(subtabs[i]);
			dl->AddText(
				ImVec2(a.x + (seg_w - ts.x) * 0.5f, a.y + (bar_h - ts.y) * 0.5f),
				MemCol(col), subtabs[i]);
		}

		for (int i = 1; i < n; ++i)
			MemDrawTabSep(dl, origin.x + seg_w * (float)i, origin.y, end.y - 1.f);
	}
	else
	{
		s_prev_sub = -1;
		s_prev_n = 0;
	}
	ui::tab_page_alpha = 1.f;
	ImGui::PopFont();

	const float base_y = local.y + bar_h + 10.f;
	ImGui::SetCursorPos(ImVec2(local.x, base_y));
	ImGui::Dummy(ImVec2(1.f, 0.f));

	const float edge = 6.f;
	const float gap = 12.f;
	ui::reset_positions(
		ImVec2(edge, base_y),
		ImVec2(edge + (float)child_width + gap, base_y),
		gap, gap);
	return base_y;
}

static void ApplySmoothChildScroll(const char* uid, bool allow_scroll)
{
	// Wheel scrolling is eased inside ImGui::Begin. A second smoother here
	// fought that one and snapped the panel back.
	(void)uid;
	(void)allow_scroll;
}

bool ui::begin_child_left(const char* title, int height, const char* uid, bool no_scrollbar){
	const char* id = (uid && uid[0]) ? uid : title;
	const float card_x = base_pos_left.x;
	const float card_y = base_pos_left.y + left_cursor_y;

	// Do not clip cards to the visible remainder — that disabled wheel scroll when
	// toggling features grew content past the viewport. Let main_content scroll instead.
	float use_h = (float)height;
	if (use_h < 40.f)
		use_h = 40.f;

	const bool allow_scroll = no_scrollbar ? false :
		(uid && uid[0] && ui::child_needs_scroll[uid]);

	ImGui::SetCursorPos(ImVec2(IM_FLOOR(card_x + 0.5f), IM_FLOOR(card_y + 0.5f)));
	{
		const ImVec2 sp = ImGui::GetCursorScreenPos();
		MemCard(ImGui::GetWindowDrawList(), sp.x, sp.y, (float)child_width, use_h, title);
	}

	const bool untitled = !title || !title[0] || (title[0] == '#' && title[1] == '#');
	const float head = untitled ? 8.f : 30.f;
	const float inset = 6.f;
	ImGui::SetCursorPos(ImVec2(IM_FLOOR(card_x + inset + 0.5f), IM_FLOOR(card_y + head + 0.5f)));
	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGuiWindowFlags child_flags = ImGuiWindowFlags_NoBackground;
	if (!allow_scroll)
		child_flags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
	const bool ret = ImGui::BeginChild(title, id,
		ImVec2((float)child_width - inset * 2.f, ImMax(4.f, use_h - head - inset)), false, child_flags);
	ImGui::PopStyleColor(2);
	ApplySmoothChildScroll(id, allow_scroll);

	left_cursor_y += use_h + spacing_y;
	return ret;
}

bool ui::begin_child_right(const char* title, int height, const char* uid, bool no_scrollbar)
{
	const char* id = (uid && uid[0]) ? uid : title;
	const float card_x = base_pos_right.x;
	const float card_y = base_pos_right.y + right_cursor_y;

	float use_h = (float)height;
	if (use_h < 40.f)
		use_h = 40.f;

	const bool allow_scroll = no_scrollbar ? false :
		(uid && uid[0] && ui::child_needs_scroll[uid]);

	ImGui::SetCursorPos(ImVec2(IM_FLOOR(card_x + 0.5f), IM_FLOOR(card_y + 0.5f)));
	{
		const ImVec2 sp = ImGui::GetCursorScreenPos();
		MemCard(ImGui::GetWindowDrawList(), sp.x, sp.y, (float)child_width, use_h, title ? title : "");
	}

	const bool untitled = !title || !title[0] || (title[0] == '#' && title[1] == '#');
	const float head = untitled ? 8.f : 30.f;
	const float inset = 6.f;
	ImGui::SetCursorPos(ImVec2(IM_FLOOR(card_x + inset + 0.5f), IM_FLOOR(card_y + head + 0.5f)));
	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGuiWindowFlags child_flags = ImGuiWindowFlags_NoBackground;
	if (!allow_scroll)
		child_flags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
	const bool ret = ImGui::BeginChild(title, id,
		ImVec2((float)child_width - inset * 2.f, ImMax(4.f, use_h - head - inset)), false, child_flags);
	ImGui::PopStyleColor(2);
	ApplySmoothChildScroll(id, allow_scroll);

	right_cursor_y += use_h + spacing_y;
	return ret;
}

void ui::autofit_child_height(const char* uid, int* height, int min_h)
{
	if (!uid || !uid[0] || !height)
		return;

	ImGuiContext& g = *GImGui;
	ImGuiWindow* parent = g.CurrentWindow;
	if (!parent)
		return;
	const ImGuiID cid = parent->GetID(uid);
	ImGuiWindow* w = nullptr;
	for (int i = 0; i < g.Windows.Size; ++i)
	{
		ImGuiWindow* cand = g.Windows[i];
		if (cand && cand->ChildId == cid && cand->ParentWindow == parent)
		{
			w = cand;
			break;
		}
	}
	if (!w || w->ContentSize.y <= 0.f)
		return;

	const float inner_h = w->InnerRect.GetHeight();
	const float content = w->ContentSize.y;
	// A dummy that only fills the child (player preview) must not resize it.
	if (inner_h > 48.f && content >= inner_h - 6.f && content <= inner_h + 4.f)
	{
		ui::child_needs_scroll[uid] = false;
		return;
	}

	const int floor_h = (min_h > 36) ? 36 : min_h;
	const float head = ui::compact ? 24.f : 30.f;
	int fit = (int)ceilf(content + w->WindowPadding.y * 2.f + head + 6.f);
	if (fit < floor_h)
		fit = floor_h;

	ui::child_needs_scroll[uid] = false;

	// Always snap — leftover padding was fighting the layout every frame.
	*height = fit;
}

void ui::shift_right_cursor(float dy)
{
	right_cursor_y += dy;
}

bool ui::combo(const char* label, int* current_item, const char* items_separated_by_zeros)
{
	std::vector<const char*> items;
	const char* p = items_separated_by_zeros;
	while (p && *p)
	{
		items.push_back(p);
		p += std::strlen(p) + 1;
	}
	if (items.empty())
		return false;

	if (*current_item < 0)
		*current_item = 0;
	if (*current_item >= (int)items.size())
		*current_item = (int)items.size() - 1;

	ImGuiID id = ImGui::GetID(label);
	static std::unordered_map<ImGuiID, ComboAnim> anims;
	ComboAnim& st = anims[id];
	const float dt = ImClamp(ImGui::GetIO().DeltaTime, 0.f, 0.05f);

	bool changed = false;
	if (ImGui::BeginCombo(label, items[*current_item]))
	{
		if (!st.was_open)
		{
			st.open_anim = 0.f;
			st.close_progress = 0.f;
			st.closing = false;
			st.was_open = true;
		}

		float alpha;
		if (st.closing)
		{
			st.close_progress = ImMin(1.f, st.close_progress + dt * 8.f);
			alpha = 1.f - st.close_progress;
			if (alpha <= 0.02f)
				ImGui::CloseCurrentPopup();
		}
		else
		{
			st.open_anim = ImMin(1.f, st.open_anim + dt * 10.f);
			alpha = st.open_anim;
		}

		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
		for (int i = 0; i < (int)items.size(); ++i)
		{
			if (ImGui::Selectable(items[i], (i == *current_item)))
			{
				if (!st.closing)
				{
					*current_item = i;
					changed = true;
					st.closing = true;
					st.close_progress = 0.f;
				}
			}
		}
		ImGui::PopStyleVar();
		ImGui::EndCombo();
	}
	else
	{
		st.was_open = false;
		st.closing = false;
		st.open_anim = 0.f;
	}
	return changed;
}

void ui::render_tabs_content()
{
	const ImVec2 pos = ImGui::GetWindowPos();

	const float inner = ui::shell_pad + ui::shell_frame;
	const float top = inner + ui::header_h + ui::rail_h;
	const float edge = 6.f;
	const float gap = 12.f;
	const float side = inner + 10.f;

	const ImVec2 content_pos(pos.x + side, pos.y + top + 6.f);
	const ImVec2 content_size(
		ui::size.x - side * 2.f,
		ui::size.y - top - inner - 6.f);

	const float avail_w = content_size.x;
	float target_width = (avail_w > edge * 2.f + gap + 80.f)
		? ((avail_w - edge * 2.f - gap) * 0.5f)
		: 280.f;

	static float current_width = 280.0f;
	static bool s_was_compact = ui::compact;
	if (s_was_compact != ui::compact || ui::force_expand_children)
	{
		current_width = target_width;
		s_was_compact = ui::compact;
	}
	else
	{
		const float delta = ImGui::GetIO().DeltaTime;
		current_width = ImLerp(current_width, target_width, ImClamp(delta * 10.0f, 0.0f, 1.0f));
	}

	// Pixel-align columns so left/right cards never sit on half-pixels.
	child_width = IM_FLOOR(current_width + 0.5f);

	ImGui::SetCursorScreenPos(ImVec2(IM_FLOOR(content_pos.x + 0.5f), IM_FLOOR(content_pos.y + 0.5f)));

	// Allow wheel + thin scrollbar so expanded settings remain reachable.
	ImGuiWindowFlags content_flags = ImGuiWindowFlags_NoBackground;

	if (ImGui::BeginChild("", XS("main_content").c_str(), content_size, false, content_flags))
	{
		has_scrollbar = false;

		ImVec2 base_left(edge, 4.0f);
		ImVec2 base_right(edge + child_width + gap, 4.0f);
		reset_positions(base_left, base_right, gap, gap);

		last_feature_visible = true;
		suppress_next_sameline = false;

		// Solid page — no alpha fade (avoids seeing menu chrome / prior tab bleed).
		ui::tab_page_alpha = 1.f;
		const ImVec2 page_origin = ImGui::GetCursorPos();
		const ImVec2 page_screen = ImGui::GetCursorScreenPos();
		{
			ImDrawList* dl = ImGui::GetWindowDrawList();
			const ImVec2 avail = ImGui::GetContentRegionAvail();
			dl->AddRectFilled(page_screen,
				ImVec2(page_screen.x + avail.x, page_screen.y + avail.y),
				MemCol(ui::colors::background));
		}

		// Warm ESP preview GPU once so Visuals opens without hitch.
		static bool s_tabs_warmed = false;
		if (!s_tabs_warmed)
		{
			s_tabs_warmed = true;
			JewsploitBridge::SyncDeviceFromChronic();
			Cheat::Visuals::ESPPreview::Initialize();
		}

		for (int i = 0; i < (int)categories.size(); ++i)
		{
			if (i != selected_tab_index)
			{
				if (i >= 0 && i < (int)tab_lerp_values.size())
					tab_lerp_values[i] = 0.f;
				continue;
			}

			ImGui::SetCursorPos(page_origin);
			reset_positions(
				ImVec2(edge, 4.0f),
				ImVec2(edge + child_width + gap, 4.0f),
				gap, gap);

			const auto& tab = categories[i];
			if (tab.name == XS("Aiming").c_str())
				ui::tabs::combat(tab);
			else if (tab.name == XS("Misc").c_str())
				ui::tabs::misc(tab);
			else if (tab.name == XS("Utility").c_str())
				ui::tabs::utility(tab);
			else if (tab.name == XS("MM2").c_str())
				ui::tabs::mm2(tab);
			else if (tab.name == XS("Visuals").c_str())
				ui::tabs::visuals(tab);
			else if (tab.name == XS("Players").c_str())
				ui::tabs::playerlist(tab);
			else if (tab.name == XS("Settings").c_str())
				ui::tabs::settings(tab);
			else if (tab.name == XS("Config").c_str())
				ui::tabs::config(tab);
		}

		// Extend content height so wheel can reach cards grown by feature toggles.
		const float bottom = ImMax(left_cursor_y, right_cursor_y) + 8.f;
		ImGui::SetCursorPos(ImVec2(0.f, bottom));
		ImGui::Dummy(ImVec2(1.f, 1.f));
	}

	ImGui::EndChild();

	// Mode popups (toggle/hold/always) must sit above card chrome. Re-front any
	// open popup after every child has been submitted, and skip foreground
	// outlines while a popup is open so borders/accents don't slice through it.
	{
		ImGuiContext& g = *GImGui;
		const bool popup_open = g.OpenPopupStack.Size > 0;
		if (popup_open)
		{
			for (int i = 0; i < g.OpenPopupStack.Size; ++i)
			{
				if (ImGuiWindow* w = g.OpenPopupStack[i].Window)
					ImGui::BringWindowToDisplayFront(w);
			}
		}
		else
		{
			FlushCardOutlines();
		}
		if (popup_open)
			s_card_rects.clear();
	}
	ui::force_expand_children = false;
}

void ui::render_watermark()
{
	const float top_height = 50.0f;
	const float left_padding = 12.0f;
	const ImVec2 extra_padding = ImVec2(10, 6);
	const ImVec2 pos = ImVec2(10, 4);

	const char* watermark_text = ImGui::GetCurrentWindow()->Name;
	ImDrawList* draw_list = ImGui::GetForegroundDrawList();

	ImGui::PushFont(font.montserrat_semibold[0]);
	ImVec2 watermark_size = ImGui::CalcTextSize(watermark_text);
	ImGui::PopFont();

	ImGui::PushFont(font.spacegrotesk_medium[1]);
	std::string user_text = XS("Module  |  preview build  |  FPS: ") + std::to_string((int)ImGui::GetIO().Framerate);
	ImVec2 username_size = ImGui::CalcTextSize(user_text.c_str());
	ImGui::PopFont();

	float text_height = ImMax(watermark_size.y, username_size.y);
	float centered_y = pos.y + (top_height - text_height) * 0.5f;
	ImVec2 start_pos = ImVec2(pos.x + left_padding, centered_y);

	float separator_width = 1.0f;
	float spacing = 8.0f;

	float total_width = watermark_size.x + spacing + separator_width + spacing + username_size.x;

	ImVec2 bg_min = ImVec2(start_pos.x - extra_padding.x, start_pos.y - extra_padding.y);
	ImVec2 bg_max = ImVec2(start_pos.x + total_width + extra_padding.x,
		start_pos.y + text_height + extra_padding.y);

	draw_list->AddRectFilled(bg_min, bg_max, ImGui::GetColorU32(ui::colors::background), 3.0f);
	draw_list->AddRect(bg_min, bg_max, ImGui::GetColorU32(ui::colors::outline), 3.0f);

	ImGui::PushFont(font.montserrat_semibold[0]);

	const float title_y = start_pos.y + (text_height - watermark_size.y) * 0.5f;
	std::string text_str = watermark_text;
	size_t dot_pos = text_str.find('.');

	if (dot_pos != std::string::npos)
	{
		std::string first_part = text_str.substr(0, dot_pos);
		std::string second_part = text_str.substr(dot_pos);

		ui::items::text_shadow(draw_list, ImVec2(start_pos.x, title_y), ImColor(250, 250, 250), first_part.c_str());

		float first_width = ImGui::CalcTextSize(first_part.c_str()).x;
		ImVec2 second_pos = ImVec2(start_pos.x + first_width, title_y);
		ui::items::text_shadow(draw_list, second_pos, ImGui::GetColorU32(ui::colors::main), second_part.c_str());
	}
	else
	{
		ui::items::text_shadow(draw_list, ImVec2(start_pos.x, title_y), ImColor(250, 250, 250), watermark_text);
	}
	ImGui::PopFont();

	ImVec4 white_transparent = ImVec4(1.f, 1.f, 1.f, 0.6f);
	ImU32 separator_color = ImGui::GetColorU32(white_transparent);

	float line_height = 10.0f;

	ImVec2 separator_start = ImVec2(
		start_pos.x + watermark_size.x + spacing,
		start_pos.y + (text_height - line_height) * 0.5f
	);
	ImVec2 separator_end = ImVec2(
		separator_start.x,
		separator_start.y + line_height
	);

	draw_list->AddLine(separator_start, separator_end, separator_color, separator_width);

	ImGui::PushFont(font.spacegrotesk_medium[1]);
	const float user_y = start_pos.y + (text_height - username_size.y) * 0.5f;
	ImVec2 user_pos = ImVec2(separator_start.x + separator_width + spacing, user_y);

	ImVec4 col_start = ui::colors::text;
	ImVec4 col_end = ui::colors::main;

	int length = (int)user_text.size();
	ImVec2 cursor_pos = user_pos;

	for (int i = 0; i < length; i++)
	{
		float t = (length > 1) ? (float)i / (length - 1) : 0.0f;

		ImVec4 col = ImVec4(
			col_start.x + (col_end.x - col_start.x) * t,
			col_start.y + (col_end.y - col_start.y) * t,
			col_start.z + (col_end.z - col_start.z) * t,
			1.0f);

		char letter[2] = { user_text[i], '\0' };

		ui::items::text_shadow(draw_list, cursor_pos, ImColor(col), letter);

		ImVec2 letter_size = ImGui::CalcTextSize(letter);
		cursor_pos.x += letter_size.x;
	}

	ImGui::PopFont();
}

void ui::render_background()
{
	const ImVec2 pos = ImGui::GetWindowPos();
	const ImVec2 wmax(pos.x + ui::size.x, pos.y + ui::size.y);
	const float r = ui::rounding;

	ImDrawList* dl = ImGui::GetWindowDrawList();
	dl->AddRectFilled(pos, wmax, MemCol(ui::colors::background), r);

	const ImVec2 origin = MemShellOrigin();
	const ImVec2 ssize = MemShellSize();
	const float inner_r = ImMax(0.f, r - ui::shell_pad - ui::shell_frame);

	const ImVec2 hmax(origin.x + ssize.x, origin.y + ui::header_h);
	dl->AddRectFilled(origin, hmax, MemCol(ui::colors::bg_header), inner_r, ImDrawFlags_RoundCornersTop);
	dl->AddRectFilledMultiColor(
		origin, hmax,
		IM_COL32(255, 255, 255, 10), IM_COL32(255, 255, 255, 10),
		IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0));
	dl->AddRectFilled(ImVec2(origin.x, hmax.y - 1.f), ImVec2(hmax.x, hmax.y), IM_COL32(0, 0, 0, 220));

	const ImVec2 rmin(origin.x, hmax.y);
	const ImVec2 rmax(origin.x + ssize.x, hmax.y + ui::rail_h);
	MemFillTabRailBg(dl, rmin, rmax);
	dl->AddRectFilled(ImVec2(rmin.x, rmax.y - 1.f), ImVec2(rmax.x, rmax.y), MemCol(ui::colors::sep));
}

void ui::render_title()
{
	
}

void ui::render_title_cheat(std::string game_name)
{
	
	(void)game_name;
}

void ui::render_build_date()
{
	
}

void ui::initialize_tabs()
{
	categories.clear();

	categories.push_back(TabCategory{
		XS("Aiming").c_str(), "A"
		});

	categories.push_back(TabCategory{
		XS("Visuals").c_str(), "D"
	});

	categories.push_back(TabCategory{
		XS("Misc").c_str(), "C"
		});

	categories.push_back(TabCategory{
		XS("Utility").c_str(), "H"
		});

	categories.push_back(TabCategory{
		XS("MM2").c_str(), "I"
		});

	categories.push_back(TabCategory{
		XS("Players").c_str(), "P"
	});

	categories.push_back(TabCategory{
		XS("Config").c_str(), "F"
		});

	categories.push_back(TabCategory{
		XS("Settings").c_str(), "E"
		});

	tab_lerp_values.assign(categories.size(), 0.0f);
	ui::tab_rail_anim.assign(categories.size(), 0.0f);
	if (!tab_lerp_values.empty())
		tab_lerp_values[0] = 1.f;
	if (!ui::tab_rail_anim.empty())
		ui::tab_rail_anim[0] = 1.f;
	ui::tab_page_alpha = 1.f;
	ui::force_expand_children = true;
}

bool ui::is_tab_selected(const std::string& tab_name) {
	bool sel = false;
	if (selected_tab_index >= 0 && selected_tab_index < static_cast<int>(categories.size())) {
		sel = categories[selected_tab_index].name == tab_name;
	}
	return sel;
}

void ui::render_tabs(float dt)
{
	(void)dt;
	if (tab_lerp_values.size() != categories.size())
		tab_lerp_values.resize(categories.size(), 0.0f);
	if (ui::tab_rail_anim.size() != categories.size())
		ui::tab_rail_anim.resize(categories.size(), 0.0f);

	const ImVec2 origin = MemShellOrigin();
	const ImVec2 ssize = MemShellSize();
	ImDrawList* dl = ImGui::GetWindowDrawList();
	const float header_cy = origin.y + ui::header_h * 0.5f;

	{
		ImGui::PushFont(font.spacegrotesk_medium[2] ? font.spacegrotesk_medium[2] : font.spacegrotesk_medium[1]);
		const std::string brand = XS("Module");
		const ImVec2 bsz = ImGui::CalcTextSize(brand.c_str());
		const float bx = IM_FLOOR(origin.x + (ssize.x - bsz.x) * 0.5f + 0.5f);
		const float by = IM_FLOOR(header_cy - ImGui::GetFontSize() * 0.5f + 0.5f);
		dl->AddText(ImVec2(bx, by), ImGui::GetColorU32(ui::colors::main), brand.c_str());
		ImGui::PopFont();
	}

	{
		feature_search[0] = '\0';
		feature_search_open = false;
		const std::string invite = XS("discord.gg/modulewtf");
		const std::string invite_url = XS("https://discord.gg/modulewtf");
		const std::string open_verb = XS("open");
		const std::string discord_id = XS("##Module_discord");
		ImGui::PushFont(font.spacegrotesk_medium[1] ? font.spacegrotesk_medium[1] : ImGui::GetFont());
		const ImVec2 tsz = ImGui::CalcTextSize(invite.c_str());
		const float tx = IM_FLOOR(origin.x + ssize.x - 12.f - tsz.x + 0.5f);
		const float ty = IM_FLOOR(origin.y + (ui::header_h - tsz.y) * 0.5f + 0.5f);

		ImGui::SetCursorScreenPos(ImVec2(tx, ty));
		ImGui::InvisibleButton(discord_id.c_str(), ImVec2(tsz.x + 4.f, tsz.y + 2.f));
		const bool hovered = ImGui::IsItemHovered();
		if (hovered)
			ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
		if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
			ShellExecuteA(nullptr, open_verb.c_str(), invite_url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);

		dl->AddText(ImVec2(tx, ty),
			ImGui::GetColorU32(hovered ? ui::colors::main : ui::colors::text_muted),
			invite.c_str());
		ImGui::PopFont();
	}

	std::vector<int> vis;
	vis.reserve(categories.size());
	for (int i = 0; i < (int)categories.size(); ++i)
	{
		if (categories[i].name == XS("MM2").c_str() && !MM2::IsMM2())
			continue;
		vis.push_back(i);
	}

	const float rail_y = origin.y + ui::header_h;
	const int n = (int)vis.size();
	if (n > 0)
	{
		const float seg_w = ssize.x / (float)n;
		const float dt_rail = ImGui::GetIO().DeltaTime;
		static int s_prev_tab = -1;
		ImGui::PushFont(font.spacegrotesk_medium[1]);
		for (int k = 0; k < n; ++k)
		{
			const int i = vis[k];
			const ImVec2 a(origin.x + seg_w * (float)k, rail_y);

			ImGui::SetCursorScreenPos(a);
			ImGui::PushID(i);
			if (ImGui::InvisibleButton(XS("##cat").c_str(), ImVec2(seg_w, ui::rail_h)))
			{
				if (selected_tab_index != i)
				{
					selected_tab_index = i;
					ui::tab_page_alpha = 1.f;
					ui::force_expand_children = true;
					ui::eat_menu_drag = true;
				}
			}
			ImGui::PopID();

			const bool hovered = ImGui::IsItemHovered();
			const bool active = (selected_tab_index == i);
			if (hovered)
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

			const float target = active ? 1.f : (hovered ? 0.35f : 0.f);
			ui::tab_rail_anim[i] = MemApproach(ui::tab_rail_anim[i], target, 22.f, dt_rail);

			const char* label = categories[i].name.c_str();
			const ImVec2 ts = ImGui::CalcTextSize(label);
			const ImVec4 col = MemLerpCol(ui::colors::text_muted, ui::colors::main, ui::tab_rail_anim[i]);
			dl->AddText(
				ImVec2(a.x + (seg_w - ts.x) * 0.5f, a.y + (ui::rail_h - ts.y) * 0.5f),
				MemCol(col), label);
		}
		if (s_prev_tab != selected_tab_index)
		{
			ui::tab_page_alpha = 1.f;
			s_prev_tab = selected_tab_index;
		}

		for (int k = 1; k < n; ++k)
			MemDrawTabSep(dl, origin.x + seg_w * (float)k, rail_y, rail_y + ui::rail_h - 1.f);

		ImGui::PopFont();
	}

}

void ui::render_outline()
{
	const ImVec2 pos(ImGui::GetWindowPos());
	const ImVec2 wmax(pos.x + ui::size.x, pos.y + ui::size.y);
	MemCrispRect(ImGui::GetWindowDrawList(), pos, wmax, IM_COL32(0, 0, 0, 255), ui::rounding);
}

#pragma optimize("", on)
