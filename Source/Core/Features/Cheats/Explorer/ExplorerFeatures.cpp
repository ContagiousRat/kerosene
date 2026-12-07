#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "ExplorerFeatures.h"
#include "Core/Features/Cheats/Lua/LuaExec.h"
#include "explorer.h"
#include "../ServerBrowser/serverbrowser.h"

#include "Globals.hxx"
#include "Core/Graphics/Graphics.h"
#include "gui.h"
#include "gui_colors.h"
#include "imgui_internal.h"
#include "hashes.hpp"
#include "gui.hpp"

#include <Windows.h>

#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	struct hit_rect
	{
		float x0 = 1.f;
		float y0 = 1.f;
		float x1 = 0.f;
		float y1 = 0.f;
	};

	hit_rect g_slots[4]{};

	bool mouse_in_rect(const hit_rect& rect)
	{
		if (rect.x0 > rect.x1 || rect.y0 > rect.y1)
			return false;

		POINT pt{};
		if (!GetCursorPos(&pt))
			return false;

		HWND overlay = (Graphic && Graphic->Detail) ? Graphic->Detail->Window : nullptr;
		if (overlay)
			ScreenToClient(overlay, &pt);

		const float x = static_cast<float>(pt.x);
		const float y = static_cast<float>(pt.y);
		return x >= rect.x0 && x <= rect.x1 && y >= rect.y0 && y <= rect.y1;
	}

	void CaptureNamedWindow(const char* name, int slot)
	{
		if (!name || !GImGui)
			return;

		ImGuiWindow* window = ImGui::FindWindowByName(name);
		if (!window || !window->Active)
			return;

		ExplorerFeatures::SetWindowHitRect(
			slot,
			window->Pos.x,
			window->Pos.y,
			window->Pos.x + window->Size.x,
			window->Pos.y + window->Size.y);
	}

	void CaptureDecompiledWindows()
	{
		if (!GImGui)
			return;

		struct rect
		{
			float x0, y0, x1, y1;
		};

		std::vector<rect> rects;
		ImGuiContext& g = *GImGui;
		for (int i = 0; i < g.Windows.Size; ++i)
		{
			ImGuiWindow* window = g.Windows[i];
			if (!window || !window->Active || (window->Flags & ImGuiWindowFlags_ChildWindow))
				continue;
			if (!std::strstr(window->Name, "###decompile_"))
				continue;

			rects.push_back({
				window->Pos.x,
				window->Pos.y,
				window->Pos.x + window->Size.x,
				window->Pos.y + window->Size.y
			});
		}

		if (!rects.empty())
			ExplorerFeatures::SetWindowHitRect(2, rects[0].x0, rects[0].y0, rects[0].x1, rects[0].y1);

		if (rects.size() < 2)
			return;

		rect united = rects[1];
		for (std::size_t i = 2; i < rects.size(); ++i)
		{
			if (rects[i].x0 < united.x0) united.x0 = rects[i].x0;
			if (rects[i].y0 < united.y0) united.y0 = rects[i].y0;
			if (rects[i].x1 > united.x1) united.x1 = rects[i].x1;
			if (rects[i].y1 > united.y1) united.y1 = rects[i].y1;
		}
		ExplorerFeatures::SetWindowHitRect(3, united.x0, united.y0, united.x1, united.y1);
	}

	void notify(const std::string& msg)
	{
		if (msg.empty())
			return;
		const std::string out = (msg.rfind("successfully", 0) == 0) ? msg : (XS("successfully ").c_str() + msg);
		ui::add_notification("A", out, ui::colors::main);
	}

	void push_opaque_panel_style()
	{
		ui::PushFloatingPanelStyle();
	}

	void pop_opaque_panel_style()
	{
		ui::PopFloatingPanelStyle();
	}

	void prime_server_list(serverbrowser::c_server_browser* browser)
	{
		bool input_empty = false;
		bool idle_ready = false;
		{
			std::lock_guard<std::mutex> lock(browser->mtx);
			input_empty = browser->input_place_id[0] == '\0';
			idle_ready = browser->all_servers.empty() && !browser->is_loading && browser->status_message == "Ready";
		}
		if (!input_empty && !idle_ready)
			return;

		const double now = ImGui::GetTime();
		static double next_try = 0.0;
		if (now < next_try)
			return;
		next_try = now + 1.5;

		if (input_empty)
			browser->refresh_current_game();

		const std::uint64_t pid = browser->get_target_place_id();
		bool still_idle = false;
		{
			std::lock_guard<std::mutex> lock(browser->mtx);
			still_idle = browser->all_servers.empty() && !browser->is_loading;
		}
		if (pid > 0 && still_idle)
		{
			browser->cursor_history.clear();
			browser->current_page = 1;
			browser->fetch_servers_async(pid);
		}
	}

	void render_servers_tab(serverbrowser::c_server_browser* browser)
	{
		char place_buf[128]{};
		char filter_buf[128]{};
		{
			std::lock_guard<std::mutex> lock(browser->mtx);
			std::memcpy(place_buf, browser->input_place_id, sizeof(place_buf));
			std::memcpy(filter_buf, browser->search_filter, sizeof(filter_buf));
		}

		ImGui::TextUnformatted("Place ID");
		if (ui::FloatingPanelInput("##sb_place_host", "Place ID", place_buf, (int)sizeof(place_buf)))
		{
			std::lock_guard<std::mutex> lock(browser->mtx);
			std::memcpy(browser->input_place_id, place_buf, sizeof(place_buf));
		}

		ImGui::TextUnformatted("Filter");
		if (ui::FloatingPanelInput("##sb_filter_host", "Filter", filter_buf, (int)sizeof(filter_buf)))
		{
			std::lock_guard<std::mutex> lock(browser->mtx);
			std::memcpy(browser->search_filter, filter_buf, sizeof(filter_buf));
			browser->apply_filter();
		}

		struct snap_t
		{
			bool loading = false;
			std::string status;
			std::string next_cursor;
			std::string active_job;
			int page = 1;
			int sort = 0;
			bool exclude = false;
			std::vector<serverbrowser::server_entry_t> rows;
		} snap;

		{
			std::lock_guard<std::mutex> lock(browser->mtx);
			snap.loading = browser->is_loading;
			snap.status = browser->status_message;
			snap.next_cursor = browser->next_cursor;
			snap.active_job = browser->active_job_id;
			snap.page = browser->current_page;
			snap.sort = browser->sort_mode;
			snap.exclude = browser->exclude_full;
			snap.rows = browser->filtered_servers;
		}

		// Child chrome now insets this card; keep the footer tall enough for rescan/sort/paging.
		const float controls_h = 224.f;
		const float spacing = ImGui::GetStyle().ItemSpacing.y;
		float list_h = ImGui::GetContentRegionAvail().y - controls_h - spacing;
		if (list_h < 80.f)
			list_h = 80.f;

		if (ImGui::BeginChild("Server List", "##sb_list", ImVec2(0.f, list_h), true))
		{
			if (snap.loading)
			{
				ImGui::TextColored(ui::colors::main, "%s", snap.status.c_str());
			}
			else if (snap.rows.empty())
			{
				if (!snap.status.empty() && snap.status != "Ready")
				{
					ImGui::TextColored(ui::colors::main, "%s", snap.status.c_str());
					ImGui::Dummy(ImVec2(0.f, 4.f));
				}
				if (snap.status.find("Found") != std::string::npos)
					ImGui::TextDisabled("No servers match the active filters.");
				else if (snap.status == "Ready" || snap.status.empty())
					ImGui::TextDisabled("Click Rescan to scan for active servers.");
			}
			else
			{
				const std::uint64_t place_id = browser->get_target_place_id();
				for (std::size_t i = 0; i < snap.rows.size(); ++i)
				{
					const auto& server = snap.rows[i];
					const bool current = !snap.active_job.empty() && server.id == snap.active_job;

					std::ostringstream title;
					title << "#" << (i + 1) << " | " << server.playing << "/" << server.max_players << " Players";
					if (server.ping > 0)
						title << " | " << server.ping << "ms";
					if (server.fps > 0.f)
						title << " | " << static_cast<int>(server.fps) << " FPS";
					if (current)
						title << " [CURRENT]";

					ImGui::PushID(static_cast<int>(i));
					if (current)
						ImGui::TextColored(ui::colors::main, "%s", title.str().c_str());
					else
						ImGui::TextUnformatted(title.str().c_str());

					const float gap = ImGui::GetStyle().ItemSpacing.x;
					const float button_w = (float)(int)((ImGui::GetContentRegionAvail().x - gap * 2.f) / 3.f);
					if (ImGui::Button("Join", ImVec2(button_w, 0.f)))
						browser->join_server(place_id, server.id);
					ImGui::SameLine();
					if (ImGui::Button("Copy ID", ImVec2(button_w, 0.f)))
						browser->copy_job_id(server.id);
					ImGui::SameLine();
					if (ImGui::Button("Script", ImVec2(button_w, 0.f)))
						browser->copy_teleport_script(place_id, server.id);
					ImGui::Dummy(ImVec2(0.f, 6.f));
					ImGui::PopID();
				}
			}
		}
		ImGui::EndChild();

		if (ImGui::BeginChild("Controls", "##sb_controls", ImVec2(0.f, 0.f), true))
		{
			if (ImGui::Button("Rescan", ImVec2(ImGui::GetContentRegionAvail().x, 28.f)))
			{
				browser->refresh_current_game();
				const std::uint64_t pid = browser->get_target_place_id();
				if (pid > 0)
				{
					browser->cursor_history.clear();
					browser->current_page = 1;
					browser->fetch_servers_async(pid);
					notify("Rescanning Place " + std::to_string(pid));
				}
				else
				{
					notify("No active Place ID found");
				}
			}

			const char* sort_names[] = { "Lowest Players", "Highest Players", "Lowest Ping", "Highest FPS" };
			int sort_mode = snap.sort;
			ImGui::TextUnformatted("Sort");
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
			if (ImGui::Combo("##sb_sort", &sort_mode, sort_names, IM_ARRAYSIZE(sort_names)))
			{
				std::lock_guard<std::mutex> lock(browser->mtx);
				browser->sort_mode = sort_mode;
				browser->apply_filter();
			}

			bool exclude = snap.exclude;
			if (ImGui::Checkbox("Exclude Full", &exclude))
			{
				std::lock_guard<std::mutex> lock(browser->mtx);
				browser->exclude_full = exclude;
				browser->apply_filter();
			}

			ImGui::Text("Page %d", snap.page);
			if (snap.page > 1)
			{
				if (ImGui::Button("<< Prev Page"))
					browser->prev_page();
				ImGui::SameLine();
			}
			if (!snap.next_cursor.empty())
			{
				if (ImGui::Button("Next Page >>"))
					browser->next_page();
			}
		}
		ImGui::EndChild();
	}

	void render_join_tab(serverbrowser::c_server_browser* browser)
	{
		static char custom_job_id[128] = "";

		std::uint64_t active_place = 0;
		std::string active_job;
		std::string status;
		{
			std::lock_guard<std::mutex> lock(browser->mtx);
			active_place = browser->active_place_id;
			active_job = browser->active_job_id;
			status = browser->status_message;
		}

		if (ImGui::BeginChild("Quick Join", "##sb_join", ImVec2(0.f, 0.f), true))
		{
			ImGui::TextDisabled("Direct Connect to Server Instance:");
			ui::FloatingPanelInput("##sb_job_host", "Job ID", custom_job_id, (int)sizeof(custom_job_id));

			const float gap = ImGui::GetStyle().ItemSpacing.x;
			const float half = (float)(int)((ImGui::GetContentRegionAvail().x - gap) * 0.5f);
			if (ImGui::Button("Join via Job ID", ImVec2(half, 0.f)))
			{
				const std::uint64_t pid = browser->get_target_place_id();
				if (pid > 0 && custom_job_id[0] != '\0')
					browser->join_server(pid, custom_job_id);
				else
					notify("Enter valid Place ID & Job ID");
			}
			ImGui::SameLine();
			if (ImGui::Button("Copy Teleport", ImVec2(half, 0.f)))
			{
				const std::uint64_t pid = browser->get_target_place_id();
				if (pid > 0 && custom_job_id[0] != '\0')
					browser->copy_teleport_script(pid, custom_job_id);
				else
					notify("Enter valid Place ID & Job ID");
			}

			ImGui::Dummy(ImVec2(0.f, 10.f));
			ImGui::TextColored(ui::colors::main, "Current Session Info:");

			std::ostringstream info;
			info << "Active Place ID: " << active_place << "\n";
			info << "Active Job ID:\n" << (active_job.empty() ? "None / Not in Game" : active_job) << "\n";
			info << "Status: " << status;
			ImGui::TextDisabled("%s", info.str().c_str());

			if (!active_job.empty())
			{
				const float gap2 = ImGui::GetStyle().ItemSpacing.x;
				const float half2 = (float)(int)((ImGui::GetContentRegionAvail().x - gap2) * 0.5f);
				if (ImGui::Button("Copy Current Job ID", ImVec2(half2, 0.f)))
					browser->copy_job_id(active_job);
				ImGui::SameLine();
				if (ImGui::Button("Rejoin Current Server", ImVec2(half2, 0.f)))
					browser->join_server(active_place, active_job);
			}
		}
		ImGui::EndChild();
	}

	bool panel_close(bool* open)
	{
		const ImVec2 wpos = ImGui::GetWindowPos();
		const ImVec2 wsize = ImGui::GetWindowSize();
		const ImVec2 bmin(wpos.x + wsize.x - 28.f, wpos.y + 11.f);
		ImGui::SetCursorScreenPos(bmin);
		const bool pressed = ImGui::InvisibleButton("##panel_close", ImVec2(16.f, 16.f));
		const bool hovered = ImGui::IsItemHovered();
		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImU32 col = hovered ? (ImU32)gui.text.to_im_color() : (ImU32)gui.text_disabled.to_im_color();
		dl->AddLine(bmin + ImVec2(3.f, 3.f), bmin + ImVec2(13.f, 13.f), col, hovered ? 1.7f : 1.3f);
		dl->AddLine(bmin + ImVec2(13.f, 3.f), bmin + ImVec2(3.f, 13.f), col, hovered ? 1.7f : 1.3f);
		if (pressed && open)
			*open = false;
		return pressed;
	}

	void render_navbar()
	{
		struct item
		{
			const char* icon;
			bool* on;
			const char* tip;
		};
		item items[] = {
			{ reinterpret_cast<const char*>(ICON_FA_USERS), &Globals::Settings::Playerlist_Enabled, "Player List" },
			{ reinterpret_cast<const char*>(ICON_FA_COLUMNS), &Globals::Settings::Explorer, "Explorer" },
			{ reinterpret_cast<const char*>(ICON_FA_TERMINAL), &Globals::Settings::Lua_Executor, "Lua Executor" },
			{ reinterpret_cast<const char*>(ICON_FA_QUESTION), &Globals::Settings::Server_Browser, "Server Browser" },
			{ reinterpret_cast<const char*>(ICON_FA_MUSIC), &Globals::Settings::Spotify_Overlay, "Spotify" },
			{ reinterpret_cast<const char*>(ICON_FA_USER), &Globals::Settings::Visualize_Watermark, "Watermark" },
		};
		constexpr int count = (int)(sizeof(items) / sizeof(items[0]));
		const float s = ImMax(1.f, gui.m_scale);
		const float button = IM_ROUND(32.f * s);
		const float gap = IM_ROUND(6.f * s);
		const float pad = IM_ROUND(7.f * s);
		const float width = button * count + gap * (count - 1) + pad * 2.f;
		const float height = button + pad * 2.f;
		const float round = IM_ROUND(height * 0.5f);

		ImGuiIO& io = ImGui::GetIO();
		static ImVec2 pos(0.f, 18.f);
		static bool placed = false;
		static bool dragging = false;
		if (!placed)
		{
			pos = ImVec2(IM_ROUND((io.DisplaySize.x - width) * 0.5f), IM_ROUND(18.f * s));
			placed = true;
		}
		pos.x = IM_ROUND(pos.x);
		pos.y = IM_ROUND(pos.y);

		ImGui::SetNextWindowPos(pos, ImGuiCond_Always);
		ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, round);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
		ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.f, 0.f, 0.f, 0.f));
		const ImGuiWindowFlags flags =
			ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBringToFrontOnFocus;
		if (!ImGui::Begin("##module_navbar", nullptr, flags))
		{
			ImGui::End();
			ImGui::PopStyleColor();
			ImGui::PopStyleVar(3);
			return;
		}

		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 origin(IM_ROUND(ImGui::GetWindowPos().x), IM_ROUND(ImGui::GetWindowPos().y));
		const ImVec2 plate_max(origin.x + width, origin.y + height);

		ImVec4 plate = gui.panel_body.to_vec4(1.f, false);
		plate.w = 1.f;
		ImVec4 edge = gui.border.to_vec4(1.f, false);
		edge.w = ImMax(edge.w, 0.22f);
		dl->AddRectFilled(origin, plate_max, ImGui::GetColorU32(plate), round);
		dl->AddRect(origin, plate_max, ImGui::GetColorU32(edge), round, 0, 1.f);

		ImFont* font = ImGui::GetFont();
		bool over_button = false;
		for (int i = 0; i < count; ++i)
		{
			const ImVec2 bmin(
				IM_ROUND(origin.x + pad + (button + gap) * i),
				IM_ROUND(origin.y + pad));
			ImGui::SetCursorScreenPos(bmin);
			ImGui::PushID(i);
			const bool pressed = ImGui::InvisibleButton("##nav", ImVec2(button, button));
			const bool hovered = ImGui::IsItemHovered();
			ImGui::PopID();
			over_button = over_button || hovered;
			if (pressed)
				*items[i].on = !*items[i].on;
			if (hovered)
				ImGui::SetTooltip("%s", items[i].tip);

			const bool active = *items[i].on;
			ImVec4 well = gui.frame_inactive.to_vec4(1.f, false);
			well.w = ImMax(well.w, 0.08f);
			if (active)
			{
				well = gui.accent_color.to_vec4(1.f, false);
				well.w = 0.28f;
			}
			else if (hovered)
			{
				well = gui.button_hovered.to_vec4(1.f, false);
				well.w = ImMax(well.w, 0.14f);
			}
			dl->AddRectFilled(bmin, bmin + ImVec2(button, button), ImGui::GetColorU32(well), button * 0.5f);

			const ImU32 icon_col = active
				? (ImU32)gui.accent_color.to_im_color()
				: (hovered ? (ImU32)gui.text.to_im_color() : (ImU32)gui.text_disabled.to_im_color());
			const float icon_size = font->FontSize;
			const ImVec2 icon_sz = font->CalcTextSizeA(icon_size, FLT_MAX, 0.f, items[i].icon);
			dl->AddText(font, icon_size,
				ImVec2(IM_ROUND(bmin.x + (button - icon_sz.x) * 0.5f), IM_ROUND(bmin.y + (button - icon_sz.y) * 0.5f)),
				icon_col, items[i].icon);
		}

		const bool bar_hover = ImGui::IsMouseHoveringRect(origin, ImVec2(origin.x + width, origin.y + height), true);
		if (!io.MouseDown[0])
			dragging = false;
		else if (!dragging && bar_hover && !over_button && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			dragging = true;
		if (dragging)
		{
			pos.x = ImClamp(pos.x + io.MouseDelta.x, 0.f, ImMax(0.f, io.DisplaySize.x - width));
			pos.y = ImClamp(pos.y + io.MouseDelta.y, 0.f, ImMax(0.f, io.DisplaySize.y - height));
		}

		ImGuiWindow* window = ImGui::GetCurrentWindow();
		ImGui::End();
		if (window && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
			ImGui::BringWindowToDisplayFront(window);
		ImGui::PopStyleColor();
		ImGui::PopStyleVar(3);
	}

	void render_server_browser()
	{
		serverbrowser::c_server_browser* browser = serverbrowser::browser;
		if (!browser)
			return;

		prime_server_list(browser);

		ImGui::SetNextWindowSize(ImVec2(540.f, 600.f), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSizeConstraints(ImVec2(420.f, 380.f), ImGui::GetIO().DisplaySize);
		ImGui::SetNextWindowPos(ImVec2(120.f, 80.f), ImGuiCond_FirstUseEver);

		push_opaque_panel_style();
		ImGui::SetNextWindowBgAlpha(1.0f);
		if (!ImGui::Begin("Server Browser", &Globals::Settings::Server_Browser,
			ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar))
		{
			ImGui::End();
			pop_opaque_panel_style();
			return;
		}
		ui::PaintFloatingPanelPlate();

		ImDrawList* dl = ImGui::GetWindowDrawList();
		const ImVec2 wpos = ImGui::GetWindowPos();
		const ImVec2 wsize = ImGui::GetWindowSize();
		const float header_h = 38.f;
		dl->AddRectFilled(wpos, ImVec2(wpos.x + wsize.x, wpos.y + header_h),
			(ImU32)gui.panel_top.to_im_color(1.f, false), 16.f, ImDrawFlags_RoundCornersTop);
		dl->AddText(ImVec2(wpos.x + 16.f, wpos.y + 11.f), (ImU32)gui.accent_color.to_im_color(), "server browser");

		ImGui::SetCursorScreenPos(wpos);
		ImGui::InvisibleButton("##server_drag", ImVec2(ImMax(1.f, wsize.x - 36.f), header_h));
		if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
			ImGui::SetWindowPos(wpos + ImGui::GetIO().MouseDelta);
		panel_close(&Globals::Settings::Server_Browser);

		ImGui::SetCursorScreenPos(ImVec2(wpos.x + 12.f, wpos.y + header_h + 8.f));
		if (ImGui::BeginTabBar("##server_browser_tabs"))
		{
			if (ImGui::BeginTabItem("Servers"))
			{
				render_servers_tab(browser);
				ImGui::EndTabItem();
			}
			if (ImGui::BeginTabItem("Join"))
			{
				render_join_tab(browser);
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}

		ImGui::End();
		pop_opaque_panel_style();
	}
}

void ExplorerFeatures::SetWindowHitRect(int slot, float x0, float y0, float x1, float y1)
{
	if (slot < 0 || slot >= 4)
		return;
	g_slots[slot] = { x0, y0, x1, y1 };
}

bool ExplorerFeatures::WantsMouse()
{
	// Menu open → overlay already accepts clicks (Graphics clears WS_EX_TRANSPARENT).
	if (Graphic && Graphic->Running)
		return false;

	// Live window bounds (previous frame) so pinned explorer / server browser stay clickable.
	if (GImGui)
	{
		const char* names[] = { "Game Explorer", "Server Browser" };
		for (const char* name : names)
		{
			ImGuiWindow* window = ImGui::FindWindowByName(name);
			if (!window || !window->Active || window->Hidden)
				continue;
			const hit_rect rect{
				window->Pos.x,
				window->Pos.y,
				window->Pos.x + window->Size.x,
				window->Pos.y + window->Size.y
			};
			if (mouse_in_rect(rect))
				return true;
		}
	}

	for (const hit_rect& slot : g_slots)
	{
		if (mouse_in_rect(slot))
			return true;
	}
	return false;
}

void ExplorerFeatures::Render()
{
	for (int slot = 0; slot < 4; ++slot)
		SetWindowHitRect(slot, 1.f, 1.f, 0.f, 0.f);

	// Close with the main menu (pin no longer keeps it open after menu close).
	const bool menu_open = Graphic && Graphic->Running;
	if (menu_open)
	{
		// Visuals render before the menu shell; sync theme so floating panels match.
		if (Globals::Settings::UI_Theme < 0 || Globals::Settings::UI_Theme > 8)
			Globals::Settings::UI_Theme = 1;
		ui::current_theme = Globals::Settings::UI_Theme;
		ui::ApplyCustomTheme(
			Globals::Settings::UI_Accent,
			Globals::Settings::UI_Background,
			Globals::Settings::UI_Panel);
	}
	if (!menu_open)
	{
		Globals::Settings::Explorer = false;
		Globals::Settings::Explorer_Pinned = false;
		Globals::Settings::Server_Browser = false;
	}
	const bool show_explorer = Globals::Settings::Explorer && menu_open;

	// Defer Datamodel cache a few frames after explorer becomes visible so menu
	// open never contends with GetChildren (kick stays async via explorer::run).
	static int s_explorer_defer = 0;
	static bool s_explorer_was_show = false;
	if (show_explorer && !s_explorer_was_show)
		s_explorer_defer = 3;
	else if (!show_explorer)
		s_explorer_defer = 0;
	s_explorer_was_show = show_explorer;
	if (s_explorer_defer > 0)
		--s_explorer_defer;

	if (show_explorer && explorer::explorer)
	{
		bool need_cache = false;
		{
			std::lock_guard<std::mutex> lock(explorer::explorer->tree_mutex);
			need_cache = explorer::explorer->root == nullptr;
		}
		if (need_cache && s_explorer_defer <= 0 && !explorer::explorer->is_refreshing.load())
			explorer::run();
		explorer::explorer->render_window(&Globals::Settings::Explorer);
		CaptureNamedWindow("Game Explorer", 0);
	}

	if (explorer::explorer && menu_open)
		explorer::explorer->render_decompiled_windows();
	else if (explorer::explorer && !menu_open)
	{
		std::lock_guard<std::mutex> lock(explorer::explorer->decompiled_mutex);
		explorer::explorer->decompiled_scripts.clear();
	}
	if (menu_open)
		CaptureDecompiledWindows();

	if (Globals::Settings::Server_Browser && menu_open)
	{
		render_server_browser();
		CaptureNamedWindow("Server Browser", 1);
	}

	LuaExec::Render();
	LuaExec::RenderPlayerList();
	// Top overlay dock (playerlist/explorer/lua/spotify/…) removed — use Settings → Tools.
}
