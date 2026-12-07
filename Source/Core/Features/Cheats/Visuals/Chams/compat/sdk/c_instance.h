#pragma once

#include "../memory.h"
#include "../offsets.h"
#include "Core/WebAuth/skStr.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace sdk {
	inline std::unordered_map<std::uint64_t, std::string> g_class_name_cache;

	class c_instance {
	public:
		std::uint64_t address = 0;

		c_instance() = default;
		explicit c_instance(std::uint64_t address) noexcept : address(address) {}

		auto get_name() -> std::string {
			uint64_t name_container = memory->read<uint64_t>(this->address + Offsets::Instance::NameContainer);
			if (name_container)
				return memory->read_string(name_container + Offsets::Instance::Name);
			return XS("unknown").c_str();
		}

		auto get_class_name() -> std::string {
			uint64_t class_descriptor = memory->read<uint64_t>(this->address + Offsets::Instance::ClassDescriptor);
			auto cached = g_class_name_cache.find(class_descriptor);
			if (cached != g_class_name_cache.end())
				return cached->second;

			uint64_t class_name = memory->read<uint64_t>(class_descriptor + Offsets::Instance::ClassName);
			std::string resolved = class_name ? memory->read_string(class_name) : XS("unknown").c_str();
			g_class_name_cache.emplace(class_descriptor, resolved);
			return resolved;
		}

		auto get_children() -> std::vector<c_instance> {
			std::vector<c_instance> children;
			if (!this->address)
				return children;

			uint64_t header = memory->read<uint64_t>(this->address + Offsets::Instance::ChildrenStart);
			if (!header || header < 0x10000)
				return children;

			uint64_t begin = memory->read<uint64_t>(header);
			uint64_t end = memory->read<uint64_t>(header + Offsets::Instance::ChildrenEnd);
			if (!begin || begin < 0x10000 || begin >= end)
				return children;

			uint64_t byte_count = end - begin;
			uint64_t count = byte_count / 0x10;
			constexpr uint64_t max_children = 4096;
			if (!count || count > max_children || byte_count > max_children * 0x10)
				return children;

			children.reserve(static_cast<size_t>(count));
			auto extract = [&](const uint64_t* raw) {
				for (uint64_t i = 0; i < count; i++) {
					c_instance child{};
					child.address = raw[i * 2];
					if (child.address)
						children.push_back(child);
				}
			};

			constexpr uint64_t stack_limit = 64;
			if (count <= stack_limit) {
				uint64_t raw[stack_limit * 2];
				memory->read_raw(begin, raw, static_cast<std::uint32_t>(byte_count));
				extract(raw);
				return children;
			}

			std::vector<uint64_t> raw(count * 2);
			memory->read_raw(begin, raw.data(), static_cast<std::uint32_t>(byte_count));
			extract(raw.data());
			return children;
		}

		auto find_first_child(std::string child_name) -> c_instance {
			for (auto child : this->get_children()) {
				if (child.get_name() == child_name)
					return child;
			}
			return c_instance();
		}

		auto find_first_child_by_class(std::string class_name) -> c_instance {
			for (auto child : this->get_children()) {
				if (child.get_class_name() == class_name)
					return child;
			}
			return c_instance();
		}

		auto get_parent() -> c_instance {
			return memory->read<c_instance>(this->address + Offsets::Instance::Parent);
		}

		auto get_this() -> c_instance {
			return memory->read<c_instance>(this->address + Offsets::Instance::This);
		}
	};
}
