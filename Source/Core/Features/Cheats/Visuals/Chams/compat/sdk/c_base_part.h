#pragma once

#include "c_instance.h"
#include "../math.h"

#include "Core/Features/Cache/Cache.h"

#include <cstring>
#include <memory>
#include <mutex>

namespace sdk {
	class c_base_part : public c_instance {
	public:
		using c_instance::c_instance;

		auto get_primitive() -> std::uint64_t {
			return memory->read<std::uint64_t>(this->address + Offsets::BasePart::Primitive);
		}

		// Prefer Quick_Map (same source ESP uses) so chams sit on the character.
		bool from_quick_map(math::vector3& pos, math::matrix3x3& rot, math::vector3& sz) const
		{
			if (!this->address)
				return false;
			// Copy shared_ptr under mutex when available; fall back to atomic-ish load.
			std::shared_ptr<const std::unordered_map<std::uintptr_t, Cache::Quick_Prim>> map;
			{
				std::lock_guard<std::mutex> lk(Cache::Quick_Mutex);
				map = Cache::Quick_Map;
			}
			if (!map)
				return false;
			auto it = map->find(static_cast<std::uintptr_t>(this->address));
			if (it == map->end())
				return false;
			const auto& qp = it->second;
			if (!qp.Address)
				return false;
			const auto ep = Cache::Extrapolated_Position(qp);
			pos = { ep.x, ep.y, ep.z };
			std::memcpy(rot.m, qp.Rotation.data, sizeof(float) * 9);
			sz = { qp.Size.x, qp.Size.y, qp.Size.z };
			return sz.x > 0.001f || sz.y > 0.001f || sz.z > 0.001f;
		}

		auto get_position() -> math::vector3 {
			math::vector3 pos{}, sz{};
			math::matrix3x3 rot{};
			if (from_quick_map(pos, rot, sz))
				return pos;
			auto primitive = this->get_primitive();
			if (!primitive)
				return {};
			return memory->read<math::vector3>(primitive + Offsets::Primitive::Position);
		}

		auto get_rotation() -> math::matrix3x3 {
			math::vector3 pos{}, sz{};
			math::matrix3x3 rot{};
			if (from_quick_map(pos, rot, sz))
				return rot;
			auto primitive = this->get_primitive();
			if (!primitive)
				return {};
			return memory->read<math::matrix3x3>(primitive + Offsets::Primitive::Rotation);
		}

		auto get_size() -> math::vector3 {
			math::vector3 pos{}, sz{};
			math::matrix3x3 rot{};
			if (from_quick_map(pos, rot, sz))
				return sz;
			auto primitive = this->get_primitive();
			if (!primitive)
				return {};
			return memory->read<math::vector3>(primitive + Offsets::Primitive::Size);
		}
	};
}
