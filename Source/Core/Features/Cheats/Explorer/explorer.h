#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <string>
#include <string_view>
#include <vector>
#include <memory>
#include <atomic>
#include <mutex>
#include <cstdint>
#include <d3d11.h>

#include "Engine/Engine.h"

namespace explorer
{
	struct node_t
	{
		SDK::Instance self;
		std::string name;
		std::string class_name;
		node_t* parent = nullptr;
		std::vector<node_t*> children;
		bool children_loaded = false;

		std::string get_path()
		{
			std::string path = name;
			node_t* curr = parent;
			while (curr && curr->parent)
			{
				path = curr->name + "." + path;
				curr = curr->parent;
			}
			return path;
		}
	};

	struct decompiled_script_t
	{
		std::string name;
		std::string code;
		bool open = true;
	};

	struct icon_texture_t
	{
		ID3D11ShaderResourceView* texture = nullptr;
		int width = 0;
		int height = 0;
	};

	class explorer_t
	{
	public:
		node_t* root = nullptr;
		node_t* selected_node = nullptr;
		std::atomic<bool> is_refreshing{ false };
		bool textures_loaded = false;
		char filter[128]{};

		std::mutex tree_mutex;
		std::mutex decompiled_mutex;
		std::vector<decompiled_script_t> decompiled_scripts;

		void free_tree(node_t* node);
		void cache();
		void ensure_children_loaded(node_t* node);
		void destroy_node(node_t* node);
		void render_node(node_t* node);
		void render_properties();
		void render_settings();
		void render_path();
		void render_address();
		void render_part_properties();
		void render_special_mesh_properties();
		void render_script_properties(std::string_view class_name);
		void render_value_holder_properties(std::string_view class_name);
		void render_decompiled_windows();
		std::string dump_game_to_file();
		void render_window(bool* p_open);

		void load_all_icons();
		icon_texture_t* get_icon_for_classname(const std::string& class_name);
	};

	inline std::unique_ptr<explorer_t> explorer = std::make_unique<explorer_t>();

	void run();
}
