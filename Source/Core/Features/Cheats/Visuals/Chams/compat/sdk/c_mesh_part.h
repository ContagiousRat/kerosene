#pragma once

#include "c_base_part.h"
#include "Core/WebAuth/skStr.h"

namespace sdk {
	class c_mesh_part : public c_base_part {
	public:
		using c_base_part::c_base_part;

		auto get_mesh_id() -> std::string {
			auto s = memory->read_string(this->address + Offsets::MeshPart::MeshId);
			if (!s.empty() && s != XS("Unknown").c_str())
				return s;

			auto address = memory->read<std::uint64_t>(this->address + Offsets::MeshPart::MeshId);
			if (address)
				return memory->read_string(address);

			return XS("Unknown").c_str();
		}
	};
}
