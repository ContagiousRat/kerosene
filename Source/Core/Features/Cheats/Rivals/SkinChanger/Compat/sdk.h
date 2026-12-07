#pragma once

#include "Compat/memory.h"
#include "Compat/offsets.h"
#include "Core/WebAuth/skStr.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace rbx {
	class instance_t {
	public:
		std::uint64_t address = 0;

		instance_t() = default;
		explicit instance_t(std::uint64_t addr) noexcept : address(addr) {}

		std::string get_name() const
		{
			if (!address)
				return {};
			std::uint64_t name_container = memory->read<std::uint64_t>(address + Offsets::Instance::NameContainer);
			if (name_container)
				return memory->read_string(name_container + Offsets::Instance::Name);
			return XS("unknown").c_str();
		}

		std::string get_class_name() const
		{
			if (!address)
				return {};
			static std::unordered_map<std::uint64_t, std::string> cache;
			std::uint64_t class_descriptor = memory->read<std::uint64_t>(address + Offsets::Instance::ClassDescriptor);
			auto it = cache.find(class_descriptor);
			if (it != cache.end())
				return it->second;
			std::uint64_t class_name = memory->read<std::uint64_t>(class_descriptor + Offsets::Instance::ClassName);
			std::string resolved = class_name ? memory->read_string(class_name) : XS("unknown").c_str();
			cache.emplace(class_descriptor, resolved);
			return resolved;
		}

		std::vector<instance_t> get_children() const
		{
			std::vector<instance_t> children;
			if (!address)
				return children;

			std::uint64_t header = memory->read<std::uint64_t>(address + Offsets::Instance::ChildrenStart);
			if (!header || header < 0x10000)
				return children;

			std::uint64_t begin = memory->read<std::uint64_t>(header);
			std::uint64_t end = memory->read<std::uint64_t>(header + Offsets::Instance::ChildrenEnd);
			if (!begin || begin >= end)
				return children;

			const std::uint64_t byte_count = end - begin;
			const std::uint64_t count = byte_count / Offsets::Instance::ChildrenStride;
			if (!count || count > 4096)
				return children;

			children.reserve(static_cast<size_t>(count));
			const auto ingest = [&](const std::uint64_t* raw) {
				for (std::uint64_t i = 0; i < count; ++i)
				{
					const std::uint64_t child = raw[i * 2];
					if (child)
						children.emplace_back(child);
				}
			};

			if (count <= 64)
			{
				std::uint64_t raw[64 * 2]{};
				if (memory->read_raw(begin, raw, static_cast<std::uint32_t>(byte_count)))
					ingest(raw);
			}
			else
			{
				std::vector<std::uint64_t> raw(static_cast<size_t>(count * 2));
				if (memory->read_raw(begin, raw.data(), static_cast<std::uint32_t>(byte_count)))
					ingest(raw.data());
			}
			return children;
		}

		instance_t find_first_child(const std::string& child_name) const
		{
			for (const auto& child : get_children())
				if (child.get_name() == child_name)
					return child;
			return {};
		}

		instance_t find_first_child_by_class(const std::string& class_name) const
		{
			for (const auto& child : get_children())
				if (child.get_class_name() == class_name)
					return child;
			return {};
		}
	};
}

// Chams-style alias for template read<>.
namespace sdk {
	class c_instance : public rbx::instance_t {
	public:
		using rbx::instance_t::instance_t;
	};
}
