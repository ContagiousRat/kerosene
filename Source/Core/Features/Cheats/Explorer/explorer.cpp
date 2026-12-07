#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "explorer.h"
#include "explorer_decompiler_shared.hpp"
#include "gui.h"
#include "gui_colors.h"
#include "gui.hpp"

#include "Globals.hxx"
#include "Driver/Driver.h"
#include "Engine/Offsets/Offsets.h"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
	void notify(const std::string& msg)
	{
		if (msg.empty())
			return;
		const std::string out = (msg.rfind("successfully", 0) == 0) ? msg : (XS("successfully ").c_str() + msg);
		ui::add_notification("A", out, ui::colors::main);
	}

	bool is_script_class(const std::string& class_name)
	{
		return class_name.find("Script") != std::string::npos;
	}

	std::string safe_file_stem(std::string name)
	{
		const char* bad = "\\/:*?\"<>|[]";
		for (char& c : name)
		{
			if (static_cast<unsigned char>(c) < 32 || std::strchr(bad, c))
				c = '_';
		}
		if (name.size() > 80)
			name.resize(80);
		if (name.empty())
			name = "script";
		return name;
	}

	bool read_script_bytecode(std::uintptr_t addr, const std::string& class_name, std::vector<std::uint8_t>& out)
	{
		out.clear();
		if (!addr || !Driver)
			return false;

		const auto candidates = hacks::explorer::decompiler::inspect_script_bytecode(rbx::rinstance(addr), class_name);
		if (candidates.empty())
			return false;

		const auto& best = candidates.front();
		if (!best.data_ptr || best.size == 0 || best.size > (8u * 1024u * 1024u))
			return false;

		out.resize(best.size);
		const std::size_t got = Driver->ReadRaw(best.data_ptr, out.data(), best.size);
		if (got == 0)
		{
			out.clear();
			return false;
		}
		out.resize(got);
		return true;
	}

	std::string to_hex(const std::vector<std::uint8_t>& raw)
	{
		std::string hex;
		hex.reserve(raw.size() * 3);
		char buf[8];
		for (std::uint8_t byte : raw)
		{
			std::snprintf(buf, sizeof(buf), "%02X ", byte);
			hex += buf;
		}
		return hex;
	}

	struct bytecode_info_cache
	{
		std::mutex mu;
		std::uintptr_t addr = 0;
		std::string label = "None";
	};

	bytecode_info_cache g_bc;
	std::atomic<std::uint64_t> g_bc_ticket{ 0 };

	void kick_bytecode_info(std::uintptr_t addr, const std::string& class_name)
	{
		if (!is_script_class(class_name))
		{
			std::lock_guard<std::mutex> lock(g_bc.mu);
			g_bc.addr = addr;
			g_bc.label = "None";
			g_bc_ticket.fetch_add(1);
			return;
		}

		{
			std::lock_guard<std::mutex> lock(g_bc.mu);
			if (g_bc.addr == addr && !g_bc.label.empty() && g_bc.label != "...")
				return;
			if (g_bc.addr == addr && g_bc.label == "...")
				return;
			g_bc.addr = addr;
			g_bc.label = "...";
		}

		const std::uint64_t ticket = g_bc_ticket.fetch_add(1) + 1;
		std::thread([ticket, addr, class_name]() {
			std::vector<std::uint8_t> raw;
			std::string label = "0 bytes";
			if (read_script_bytecode(addr, class_name, raw))
				label = std::to_string(raw.size()) + " bytes";

			std::lock_guard<std::mutex> lock(g_bc.mu);
			if (g_bc_ticket.load() == ticket && g_bc.addr == addr)
				g_bc.label = std::move(label);
		}).detach();
	}

	void upsert_script_window(explorer::explorer_t* exp, const std::string& name, const std::string& code)
	{
		std::lock_guard<std::mutex> lock(exp->decompiled_mutex);
		for (auto& script : exp->decompiled_scripts)
		{
			if (script.name == name)
			{
				script.open = true;
				script.code = code;
				return;
			}
		}
		exp->decompiled_scripts.push_back({ name, code, true });
	}

	void trigger_script_decompile(explorer::explorer_t* exp, std::uintptr_t script_addr, const std::string& name, const std::string& class_name)
	{
		upsert_script_window(exp, name, "-- [Decompiling " + name + " (Luau)... please wait] --\n");
		notify("Decompiling " + name + "...");

		std::thread([exp, script_addr, name, class_name]() {
			const auto result = hacks::explorer::decompiler::decompile_script(
				rbx::rinstance(script_addr), name, class_name, "");

			std::string code = result.source_text;
			if (code.empty())
			{
				code = result.message.empty()
					? "-- Failed to decompile --\n"
					: "-- " + result.message + " --\n";
			}

			upsert_script_window(exp, name, code);
			notify(result.success ? ("Decompiled " + name) : (result.message.empty() ? "Decompile failed" : result.message));
		}).detach();
	}

	void trigger_script_disassemble(explorer::explorer_t* exp, std::uintptr_t script_addr, const std::string& name, const std::string& class_name)
	{
		const std::string win_name = name + " [Disassembly]";
		upsert_script_window(exp, win_name, "-- [Disassembling " + name + " (Luau Bytecode)... please wait] --\n");
		notify("Disassembling " + name + "...");

		std::thread([exp, script_addr, win_name, name, class_name]() {
			const auto result = hacks::explorer::decompiler::decompile_script(
				rbx::rinstance(script_addr), name, class_name, "");

			std::string code = result.disassembly_text;
			if (code.empty())
			{
				code = result.message.empty()
					? "-- No disassembly available --\n"
					: "-- " + result.message + " --\n";
			}

			upsert_script_window(exp, win_name, code);
			notify(result.disassembly_text.empty() ? ("Disassembly failed for " + name) : ("Disassembled " + name));
		}).detach();
	}

	bool copy_bytecode_hex(std::uintptr_t addr, const std::string& class_name)
	{
		std::vector<std::uint8_t> raw;
		if (!read_script_bytecode(addr, class_name, raw))
		{
			notify("No bytecode available.");
			return false;
		}

		const std::string hex = to_hex(raw);
		ImGui::SetClipboardText(hex.c_str());
		notify("Copied " + std::to_string(raw.size()) + " bytes bytecode!");
		return true;
	}

	explorer::node_t* find_node_by_address(explorer::node_t* node, std::uintptr_t address)
	{
		if (!node || !address)
			return nullptr;
		if (node->self.Address == address)
			return node;
		for (explorer::node_t* child : node->children)
		{
			if (explorer::node_t* found = find_node_by_address(child, address))
				return found;
		}
		return nullptr;
	}

	// SEH must live in a frame without C++ objects that need unwinding.
	void safe_ensure_children_loaded(explorer::explorer_t* exp, explorer::node_t* node)
	{
		if (!exp || !node)
			return;
		try
		{
			exp->ensure_children_loaded(node);
		}
		catch (...)
		{
			node->children_loaded = true;
		}
	}

	void push_opaque_panel_style()
	{
		ui::PushFloatingPanelStyle();
	}

	void pop_opaque_panel_style()
	{
		ui::PopFloatingPanelStyle();
	}
}

void explorer::explorer_t::free_tree(node_t* node)
{
	if (!node)
		return;

	for (node_t* child : node->children)
	{
		if (!child)
			continue;
		free_tree(child);
		delete child;
	}
	node->children.clear();
}

void explorer::run()
{
	if (!explorer)
		return;
	if (Globals::Datamodel.Address && !explorer->is_refreshing.exchange(true))
	{
		std::thread([]() {
			if (explorer)
				explorer->cache();
		}).detach();
	}
}

void explorer::explorer_t::cache()
{
	node_t* new_root = nullptr;

	try
	{
		if (Globals::Datamodel.Address)
		{
			new_root = new node_t{};
			new_root->parent = nullptr;
			new_root->self = SDK::Instance(Globals::Datamodel.Address);
			new_root->name = new_root->self.Name();
			new_root->class_name = new_root->self.Class();
			if (new_root->name.empty())
				new_root->name = "DataModel";
			if (new_root->class_name.empty())
				new_root->class_name = "DataModel";
			new_root->children_loaded = true;

			for (SDK::Instance& child : Globals::Datamodel.GetChildren<SDK::Instance>())
			{
				if (!child.Address)
					continue;

				node_t* child_node = new node_t{};
				child_node->parent = new_root;
				child_node->self = child;
				child_node->name = child.Name();
				child_node->class_name = child.Class();
				child_node->children_loaded = false;
				new_root->children.push_back(child_node);
			}
		}
	}
	catch (...)
	{
		if (new_root)
		{
			free_tree(new_root);
			delete new_root;
			new_root = nullptr;
		}
	}

	node_t* old_root = nullptr;
	{
		std::lock_guard<std::mutex> lock(tree_mutex);
		const std::uintptr_t keep_addr = selected_node ? selected_node->self.Address : 0;
		old_root = root;
		root = new_root;
		selected_node = keep_addr ? find_node_by_address(new_root, keep_addr) : nullptr;
	}

	if (old_root)
	{
		free_tree(old_root);
		delete old_root;
	}

	is_refreshing = false;
}

void explorer::explorer_t::ensure_children_loaded(node_t* node)
{
	if (!node || node->children_loaded)
		return;

	node->children_loaded = true;
	if (!node->self.Address)
		return;

	for (SDK::Instance& child : node->self.GetChildren<SDK::Instance>())
	{
		if (!child.Address)
			continue;

		node_t* child_node = new node_t{};
		child_node->parent = node;
		child_node->self = child;
		child_node->name = child.Name();
		child_node->class_name = child.Class();
		child_node->children_loaded = false;
		node->children.push_back(child_node);
	}
}

void explorer::explorer_t::destroy_node(node_t* node)
{
	if (!node || !node->parent)
		return;

	if (selected_node)
	{
		for (node_t* walk = selected_node; walk; walk = walk->parent)
		{
			if (walk == node)
			{
				selected_node = nullptr;
				break;
			}
		}
	}

	if (Driver && node->self.Address)
		Driver->Write<uintptr_t>(node->self.Address + Offsets::Instance::Parent, 0);

	auto& siblings = node->parent->children;
	siblings.erase(std::remove(siblings.begin(), siblings.end(), node), siblings.end());
	free_tree(node);
	delete node;
}

void explorer::explorer_t::render_node(node_t* node)
{
	if (!node || !root)
		return;

	const bool is_root = (node == root);
	if (!is_root && filter[0])
	{
		auto has = [](const std::string& hay, const char* needle) {
			if (!needle || !needle[0])
				return true;
			std::string h = hay;
			std::string n = needle;
			auto lower = [](unsigned char c) { return static_cast<char>(std::tolower(c)); };
			std::transform(h.begin(), h.end(), h.begin(), lower);
			std::transform(n.begin(), n.end(), n.begin(), lower);
			return h.find(n) != std::string::npos;
		};
		const bool self = has(node->name, filter) || has(node->class_name, filter);
		bool child = false;
		if (!self)
		{
			for (node_t* c : node->children)
			{
				if (c && (has(c->name, filter) || has(c->class_name, filter)))
				{
					child = true;
					break;
				}
			}
		}
		if (!self && !child)
			return;
	}
	// Unloaded nodes must stay expandable (▶), never Leaf bullets — children load on open.
	const bool may_have_children = !node->children_loaded || !node->children.empty();
	const bool is_selected = (node == selected_node);

	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick;
	if (is_selected)
		flags |= ImGuiTreeNodeFlags_Selected;
	if (is_root)
		flags |= ImGuiTreeNodeFlags_DefaultOpen;
	if (!may_have_children)
		flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;

	// Stable id from instance address (survives pointer churn better than PushID(node*) alone).
	const void* node_id = reinterpret_cast<const void*>(
		node->self.Address ? node->self.Address : reinterpret_cast<std::uintptr_t>(node));

	char label_buf[256];
	std::snprintf(label_buf, sizeof(label_buf), "%s [%s]", node->name.c_str(), node->class_name.c_str());

	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 2.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, 2.0f));

	const bool open = ImGui::TreeNodeEx(node_id, flags, "%s", label_buf);

	// Select on any click/toggle — IsItemClicked alone can miss under overlay hover quirks.
	if (ImGui::IsItemClicked(ImGuiMouseButton_Left) || ImGui::IsItemToggledOpen())
		selected_node = node;
	else if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
		selected_node = node;

	bool want_delete = false;
	if (ImGui::BeginPopupContextItem("##explorer_node_ctx"))
	{
		selected_node = node;

		if (ImGui::MenuItem("Decompile (Luau)"))
			trigger_script_decompile(this, node->self.Address, node->name, node->class_name);
		if (ImGui::MenuItem("Disassemble"))
			trigger_script_disassemble(this, node->self.Address, node->name, node->class_name);

		ImGui::Separator();

		if (ImGui::MenuItem("Copy Path"))
		{
			ImGui::SetClipboardText(node->get_path().c_str());
			notify("Copied path to clipboard!");
		}
		if (ImGui::MenuItem("Copy Name"))
		{
			ImGui::SetClipboardText(node->name.c_str());
			notify("Copied name to clipboard!");
		}
		if (ImGui::MenuItem("Copy Classname"))
		{
			ImGui::SetClipboardText(node->class_name.c_str());
			notify("Copied class to clipboard!");
		}
		if (ImGui::MenuItem("Copy Address"))
		{
			char addr_buf[32];
			std::snprintf(addr_buf, sizeof(addr_buf), "0x%llX", static_cast<unsigned long long>(node->self.Address));
			ImGui::SetClipboardText(addr_buf);
			notify("Copied address to clipboard!");
		}
		if (ImGui::MenuItem("Copy Bytecode (Hex)"))
			copy_bytecode_hex(node->self.Address, node->class_name);

		ImGui::Separator();
		if (ImGui::MenuItem("Delete Instance", nullptr, false, node->parent != nullptr))
			want_delete = true;

		ImGui::EndPopup();
	}

	ImGui::PopStyleVar(2);

	if (want_delete)
	{
		if (open && may_have_children)
			ImGui::TreePop();
		destroy_node(node);
		notify("Removed instance from explorer.");
		return;
	}

	if (open)
	{
		safe_ensure_children_loaded(this, node);
		for (std::size_t i = 0; i < node->children.size();)
		{
			node_t* child = node->children[i];
			const std::size_t before = node->children.size();
			render_node(child);
			if (i < node->children.size() && node->children[i] == child)
				++i;
			else if (node->children.size() >= before)
				++i;
		}
		if (may_have_children)
			ImGui::TreePop();
	}
}

void explorer::explorer_t::render_properties()
{
	const float* accent = Globals::Settings::UI_Accent;
	ImGui::TextColored(ImVec4(accent[0], accent[1], accent[2], 1.f), "details");
	ImGui::Separator();
	if (!selected_node)
	{
		ImGui::TextDisabled("Select an instance from the hierarchy tree.");
		return;
	}

	ImGui::TextColored(ui::colors::text, "Information");
	ImGui::Spacing();

	const float left_col_w = 75.0f;
	auto render_info_row = [&](const char* label, const std::string& value, bool is_input_box = false) {
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 4.0f);
		ImGui::TextColored(ui::colors::text_disabled, "%s", label);
		ImGui::SameLine(left_col_w + 4.0f);

		if (is_input_box)
		{
			char name_buf[256];
			std::snprintf(name_buf, sizeof(name_buf), "%s", value.c_str());
			ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 4.0f);
			if (ImGui::InputText("##prop_name_box", name_buf, sizeof(name_buf)))
				selected_node->name = name_buf;
		}
		else
		{
			ImGui::TextColored(ui::colors::text, "%s", value.c_str());
		}
	};

	const std::string path_str = selected_node->get_path();
	render_info_row("Path", path_str);
	render_info_row("Name", selected_node->name, true);
	render_info_row("Class", selected_node->class_name);
	render_info_row("Parent", selected_node->parent ? selected_node->parent->name : "None");

	char addr_buf[32];
	std::snprintf(addr_buf, sizeof(addr_buf), "0x%llX", static_cast<unsigned long long>(selected_node->self.Address));
	render_info_row("Address", addr_buf);

	if (selected_node->children_loaded)
		render_info_row("Children", std::to_string(selected_node->children.size()));
	else
		render_info_row("Children", "not loaded");

	kick_bytecode_info(selected_node->self.Address, selected_node->class_name);
	std::string bytecode_str = "None";
	{
		std::lock_guard<std::mutex> lock(g_bc.mu);
		if (g_bc.addr == selected_node->self.Address && !g_bc.label.empty())
			bytecode_str = g_bc.label;
	}
	render_info_row("Bytecode", bytecode_str);

	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();

	const float spacing = ImGui::GetStyle().ItemSpacing.x;
	auto row_width = [&]() {
		return (float)(int)((ImGui::GetContentRegionAvail().x - spacing) * 0.5f);
	};

	const float half_name = row_width();
	if (ImGui::Button("Copy name", ImVec2(half_name, 0.f)))
	{
		ImGui::SetClipboardText(selected_node->name.c_str());
		notify("Copied name to clipboard!");
	}
	ImGui::SameLine();
	if (ImGui::Button("Copy Classname", ImVec2(half_name, 0.f)))
	{
		ImGui::SetClipboardText(selected_node->class_name.c_str());
		notify("Copied class name to clipboard!");
	}

	const float half_path = row_width();
	if (ImGui::Button("Copy Path", ImVec2(half_path, 0.f)))
	{
		ImGui::SetClipboardText(path_str.c_str());
		notify("Copied path to clipboard!");
	}
	ImGui::SameLine();
	if (ImGui::Button("Copy Folder", ImVec2(half_path, 0.f)))
	{
		const std::string folder_path = selected_node->parent ? selected_node->parent->get_path() : "game";
		ImGui::SetClipboardText(folder_path.c_str());
		notify("Copied folder path to clipboard!");
	}

	const float half_addr = row_width();
	if (ImGui::Button("Copy Address", ImVec2(half_addr, 0.f)))
	{
		ImGui::SetClipboardText(addr_buf);
		notify("Copied address to clipboard!");
	}
	ImGui::SameLine();
	if (ImGui::Button("Dump Children", ImVec2(half_addr, 0.f)))
	{
		ensure_children_loaded(selected_node);
		std::string dump;
		auto dump_rec = [&](node_t* n, int depth, auto& self_ref) -> void {
			if (!n)
				return;
			char line_addr[32];
			std::snprintf(line_addr, sizeof(line_addr), "0x%llX", static_cast<unsigned long long>(n->self.Address));
			dump += std::string(static_cast<std::size_t>(depth * 2), ' ');
			dump += "[" + n->class_name + "] " + n->name + " (" + line_addr + ")\n";
			for (node_t* child : n->children)
				self_ref(child, depth + 1, self_ref);
		};
		for (node_t* child : selected_node->children)
			dump_rec(child, 0, dump_rec);
		if (dump.empty())
			dump = "-- No children found --\n";
		ImGui::SetClipboardText(dump.c_str());
		notify("Dumped " + std::to_string(selected_node->children.size()) + " children to clipboard!");
	}

	const float half_refresh = row_width();
	if (ImGui::Button("Refresh", ImVec2(half_refresh, 0.f)))
	{
		for (node_t* child : selected_node->children)
		{
			free_tree(child);
			delete child;
		}
		selected_node->children.clear();
		selected_node->children_loaded = false;
		ensure_children_loaded(selected_node);
		notify("Refreshed " + selected_node->name);
	}
	ImGui::SameLine();
	if (ImGui::Button("Decompile", ImVec2(half_refresh, 0.f)))
		trigger_script_decompile(this, selected_node->self.Address, selected_node->name, selected_node->class_name);

	const float half_disasm = row_width();
	if (ImGui::Button("Disassemble", ImVec2(half_disasm, 0.f)))
		trigger_script_disassemble(this, selected_node->self.Address, selected_node->name, selected_node->class_name);
	ImGui::SameLine();
	if (ImGui::Button("Copy Bytecode", ImVec2(half_disasm, 0.f)))
		copy_bytecode_hex(selected_node->self.Address, selected_node->class_name);

	if (ImGui::Button("Delete Instance", ImVec2(ImGui::GetContentRegionAvail().x, 0.f)))
	{
		if (selected_node->parent)
		{
			node_t* dying = selected_node;
			destroy_node(dying);
			notify("Removed instance from explorer.");
		}
		else
		{
			notify("Cannot delete root.");
		}
	}
}

void explorer::explorer_t::render_settings()
{
	const bool refreshing = is_refreshing.load();
	if (refreshing)
		ImGui::BeginDisabled();

	if (ImGui::Button("Refresh"))
	{
		explorer::run();
		notify("Refreshing...");
	}
	ImGui::SameLine();
	ui::FloatingPanelInput("##explorer_filter", "Filter name / class", filter, IM_ARRAYSIZE(filter));

	if (refreshing)
		ImGui::EndDisabled();
}

void explorer::explorer_t::render_path()
{
}

void explorer::explorer_t::render_address()
{
}

void explorer::explorer_t::render_part_properties()
{
}

void explorer::explorer_t::render_special_mesh_properties()
{
}

void explorer::explorer_t::render_script_properties(std::string_view)
{
}

void explorer::explorer_t::render_value_holder_properties(std::string_view)
{
}

void explorer::explorer_t::render_decompiled_windows()
{
	std::lock_guard<std::mutex> lock(decompiled_mutex);
	for (std::size_t i = 0; i < decompiled_scripts.size();)
	{
		if (!decompiled_scripts[i].open)
		{
			decompiled_scripts.erase(decompiled_scripts.begin() + static_cast<std::ptrdiff_t>(i));
			continue;
		}

		decompiled_script_t& script = decompiled_scripts[i];
		std::string id = script.name;
		for (char& c : id)
		{
			if (c == '#' || c == '/')
				c = '_';
		}
		const std::string win_title = script.name + "###decompile_" + id;

		ImGui::SetNextWindowSize(ImVec2(620.f, 480.f), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSizeConstraints(ImVec2(450.f, 350.f), ImGui::GetIO().DisplaySize);
		push_opaque_panel_style();
		if (ImGui::Begin(win_title.c_str(), &script.open, ImGuiWindowFlags_NoCollapse))
		{
			ui::PaintFloatingPanelPlate();
			if (ImGui::Button("Copy"))
			{
				ImGui::SetClipboardText(script.code.c_str());
				notify("Script copied to clipboard!");
			}
			ImGui::SameLine();
			if (ImGui::Button("Save"))
			{
				char temp[MAX_PATH]{};
				std::string path = "script.luau";
				if (GetTempPathA(MAX_PATH, temp))
					path = std::string(temp) + safe_file_stem(script.name) + ".luau";

				std::ofstream out(path, std::ios::binary);
				if (out)
				{
					out << script.code;
					notify("Saved to " + path);
				}
				else
				{
					notify("Failed to save script.");
				}
			}

			ImGui::Spacing();
			const float body_h = ImGui::GetContentRegionAvail().y;
			if (ImGui::BeginChild("Source", "##decompile_source", ImVec2(0.f, body_h), true, ImGuiWindowFlags_HorizontalScrollbar))
				ImGui::TextUnformatted(script.code.c_str());
			ImGui::EndChild();
		}
		ImGui::End();
		pop_opaque_panel_style();
		++i;
	}
}

std::string explorer::explorer_t::dump_game_to_file()
{
	if (!Globals::Datamodel.Address)
		return {};

	char temp[MAX_PATH]{};
	if (!GetTempPathA(MAX_PATH, temp))
		return {};

	const std::uint64_t game_id = Globals::Datamodel.Get_GameID();
	const std::uint64_t place_id = Globals::Datamodel.Get_PlaceID();
	const std::uint64_t target_id = game_id ? game_id : place_id;
	const std::string full_path = std::string(temp) + "dump_" + std::to_string(target_id) + ".txt";

	std::ofstream out(full_path);
	if (!out)
		return {};

	out << "====================================================\n";
	out << "Game Hierarchy Explorer Dump\n";
	out << "Game ID   : " << game_id << "\n";
	out << "Place ID  : " << place_id << "\n";
	out << "DataModel : 0x" << std::hex << Globals::Datamodel.Address << std::dec << "\n";
	out << "====================================================\n\n";

	auto dump_recursive = [&](SDK::Instance instance, int depth, auto& self_ref) -> void {
		if (!instance.Address || depth > 10)
			return;

		out << std::string(static_cast<std::size_t>(depth * 2), ' ')
			<< "[" << instance.Class() << "] " << instance.Name()
			<< " (0x" << std::hex << instance.Address << std::dec << ")\n";

		for (SDK::Instance& child : instance.GetChildren<SDK::Instance>())
			self_ref(child, depth + 1, self_ref);
	};

	for (SDK::Instance& child : Globals::Datamodel.GetChildren<SDK::Instance>())
		dump_recursive(child, 0, dump_recursive);

	return full_path;
}

void explorer::explorer_t::render_window(bool* p_open)
{
	if (!p_open || !*p_open)
		return;

	if (!textures_loaded)
		load_all_icons();

	ImGui::SetNextWindowSize(ImVec2(720.f, 480.f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints(ImVec2(520.f, 360.f), ImGui::GetIO().DisplaySize);
	ImGui::SetNextWindowPos(ImVec2(60.f, 60.f), ImGuiCond_FirstUseEver);

	push_opaque_panel_style();
	ImGui::SetNextWindowBgAlpha(1.0f);
	if (!ImGui::Begin("Game Explorer", p_open,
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
	dl->AddText(ImVec2(wpos.x + 16.f, wpos.y + 11.f), (ImU32)gui.accent_color.to_im_color(), "explorer");
	dl->AddRect(wpos, ImVec2(wpos.x + wsize.x, wpos.y + wsize.y),
		(ImU32)gui.border.to_im_color(1.f, false), 16.f, 0, 1.f);

	ImGui::SetCursorScreenPos(wpos);
	ImGui::InvisibleButton("##explorer_drag", ImVec2(ImMax(1.f, wsize.x - 36.f), header_h));
	if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
	{
		const ImVec2 delta = ImGui::GetIO().MouseDelta;
		ImGui::SetWindowPos(ImVec2(wpos.x + delta.x, wpos.y + delta.y));
	}
	{
		const ImVec2 bmin(wpos.x + wsize.x - 28.f, wpos.y + 11.f);
		ImGui::SetCursorScreenPos(bmin);
		if (ImGui::InvisibleButton("##explorer_close", ImVec2(16.f, 16.f)) && p_open)
			*p_open = false;
		const bool hovered = ImGui::IsItemHovered();
		const ImU32 col = hovered ? (ImU32)gui.text.to_im_color() : (ImU32)gui.text_disabled.to_im_color();
		dl->AddLine(bmin + ImVec2(3.f, 3.f), bmin + ImVec2(13.f, 13.f), col, hovered ? 1.7f : 1.3f);
		dl->AddLine(bmin + ImVec2(13.f, 3.f), bmin + ImVec2(3.f, 13.f), col, hovered ? 1.7f : 1.3f);
	}

	ImGui::SetCursorPos(ImVec2(12.f, header_h + 10.f));
	render_settings();

	const float spacing = ImGui::GetStyle().ItemSpacing.x;
	const float avail_h = ImGui::GetContentRegionAvail().y;
	const float total_w = ImGui::GetContentRegionAvail().x;
	float left_w = (float)(int)((total_w - spacing) * 0.58f);
	float right_w = total_w - left_w - spacing;
	if (left_w < 40.f)
		left_w = 40.f;
	if (right_w < 40.f)
		right_w = 40.f;

	std::lock_guard<std::mutex> lock(tree_mutex);

	const ImVec2 panes_origin = ImGui::GetCursorScreenPos();
	ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(ui::colors::bg_panel.x, ui::colors::bg_panel.y, ui::colors::bg_panel.z, 1.f));
	if (ImGui::BeginChild("Hierarchy", "##explorer_hierarchy", ImVec2(left_w, avail_h), true, ImGuiWindowFlags_HorizontalScrollbar))
	{
		const float* accent = Globals::Settings::UI_Accent;
		ImGui::TextColored(ImVec4(accent[0], accent[1], accent[2], 1.f), "hierarchy");
		ImGui::Separator();
		if (root)
			render_node(root);
		else if (is_refreshing.load())
			ImGui::TextDisabled("Scanning game...");
		else
			ImGui::TextDisabled("No hierarchy cached.");
	}
	ImGui::EndChild();

	ImGui::SetCursorScreenPos(ImVec2(panes_origin.x + left_w + spacing, panes_origin.y));
	if (ImGui::BeginChild("Properties", "##explorer_properties", ImVec2(right_w, avail_h), true))
		render_properties();
	ImGui::EndChild();
	ImGui::PopStyleColor();

	ImGui::End();
	pop_opaque_panel_style();
}
