#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace math {
	struct vector2 {
	public:
		float x, y;

		auto operator+(const vector2& other) const -> vector2 {
			return { this->x + other.x, this->y + other.y };
		}

		auto operator-(const vector2& other) const -> vector2 {
			return { this->x - other.x, this->y - other.y };
		}

		auto operator*(float scalar) const -> vector2 {
			return { this->x * scalar, this->y * scalar };
		}

		auto operator/(float scalar) const -> vector2 {
			return { this->x / scalar, this->y / scalar };
		}

		auto operator-() const -> vector2 {
			return { -this->x, -this->y };
		}

		auto operator+=(const vector2& other) -> vector2& {
			this->x += other.x;
			this->y += other.y;
			return *this;
		}

		auto operator-=(const vector2& other) -> vector2& {
			this->x -= other.x;
			this->y -= other.y;
			return *this;
		}

		auto operator*=(float scalar) -> vector2& {
			this->x *= scalar;
			this->y *= scalar;
			return *this;
		}

		auto operator/=(float scalar) -> vector2& {
			this->x /= scalar;
			this->y /= scalar;
			return *this;
		}

		auto operator==(const vector2& other) const -> bool {
			return this->x == other.x && this->y == other.y;
		}

		auto operator!=(const vector2& other) const -> bool {
			return !(*this == other);
		}


		[[nodiscard]] auto magnitude() -> float {
			return std::sqrt(this->x * this->x + this->y * this->y);
		}

		[[nodiscard]] auto distance_to(vector2 more) -> float {
			return (*this - more).magnitude();
		}

		[[nodiscard]] auto dot(vector2 more) -> float {
			return this->x * more.x + this->y * more.y;
		}
	};

	struct vector3 {
		float x, y, z;

		auto operator+(const vector3& other) const -> vector3 {
			return { this->x + other.x, this->y + other.y, this->z + other.z };
		}

		auto operator-(const vector3& other) const -> vector3 {
			return { this->x - other.x, this->y - other.y, this->z - other.z };
		}

		auto operator*(float scalar) const -> vector3 {
			return { this->x * scalar, this->y * scalar, this->z * scalar };
		}

		auto operator/(float scalar) const -> vector3 {
			return { this->x / scalar, this->y / scalar, this->z / scalar };
		}

		auto operator-() const -> vector3 {
			return { -this->x, -this->y, -this->z };
		}

		auto operator+=(const vector3& other) -> vector3& {
			this->x += other.x;
			this->y += other.y;
			this->z += other.z;
			return *this;
		}

		auto operator-=(const vector3& other) -> vector3& {
			this->x -= other.x;
			this->y -= other.y;
			this->z -= other.z;
			return *this;
		}

		auto operator*=(float scalar) -> vector3& {
			this->x *= scalar;
			this->y *= scalar;
			this->z *= scalar;
			return *this;
		}

		auto operator/=(float scalar) -> vector3& {
			this->x /= scalar;
			this->y /= scalar;
			this->z /= scalar;
			return *this;
		}

		auto operator==(const vector3& other) const -> bool {
			return this->x == other.x && this->y == other.y && this->z == other.z;
		}

		auto operator!=(const vector3& other) const -> bool {
			return !(*this == other);
		}

		auto magnitude() const -> float {
			return std::sqrt(this->x * this->x + this->y * this->y + this->z * this->z);
		}

		auto distance_to(const vector3& other) const -> float {
			return (*this - other).magnitude();
		}

		auto dot(const vector3& other) const -> float {
			return this->x * other.x + this->y * other.y + this->z * other.z;
		}

		auto cross(const vector3& other) const -> vector3 {
			return {
				this->y * other.z - this->z * other.y,
				this->z * other.x - this->x * other.z,
				this->x * other.y - this->y * other.x
			};
		}

		auto unit() const -> vector3 {
			auto mag = this->magnitude();
			if (mag == 0.f)
				return {};

			return *this / mag;
		}
	};

	struct matrix3x3 {
		float m[9]{};

		auto operator*(const vector3& vec) const -> vector3 {
			return {
				this->m[0] * vec.x + this->m[1] * vec.y + this->m[2] * vec.z,
				this->m[3] * vec.x + this->m[4] * vec.y + this->m[5] * vec.z,
				this->m[6] * vec.x + this->m[7] * vec.y + this->m[8] * vec.z
			};
		}

		auto operator*(const matrix3x3& other) const -> matrix3x3 {
			matrix3x3 out{};
			for (auto row = 0; row < 3; row++) {
				for (auto col = 0; col < 3; col++) {
					out.m[row * 3 + col] =
						this->m[row * 3 + 0] * other.m[0 * 3 + col] +
						this->m[row * 3 + 1] * other.m[1 * 3 + col] +
						this->m[row * 3 + 2] * other.m[2 * 3 + col];
				}
			}
			return out;
		}

		auto get_column(int index) const -> vector3 {
			return { this->m[index], this->m[index + 3], this->m[index + 6] };
		}

		auto get_right() const -> vector3 {
			return this->get_column(0);
		}

		auto get_up() const -> vector3 {
			return this->get_column(1);
		}

		auto get_look() const -> vector3 {
			return this->get_column(2);
		}
	};

	struct matrix4x4 {
		float m[16]{};

		auto operator*(const matrix4x4& other) const -> matrix4x4 {
			matrix4x4 out{};
			for (auto row = 0; row < 4; row++) {
				for (auto col = 0; col < 4; col++) {
					out.m[row * 4 + col] =
						this->m[row * 4 + 0] * other.m[0 * 4 + col] +
						this->m[row * 4 + 1] * other.m[1 * 4 + col] +
						this->m[row * 4 + 2] * other.m[2 * 4 + col] +
						this->m[row * 4 + 3] * other.m[3 * 4 + col];
				}
			}
			return out;
		}

		auto multiply_point(const vector3& vec) const -> vector3 {
			auto w = this->m[12] * vec.x + this->m[13] * vec.y + this->m[14] * vec.z + this->m[15];
			auto inv_w = (w == 0.f) ? 1.f : 1.f / w;

			return {
				(this->m[0] * vec.x + this->m[1] * vec.y + this->m[2] * vec.z + this->m[3]) * inv_w,
				(this->m[4] * vec.x + this->m[5] * vec.y + this->m[6] * vec.z + this->m[7]) * inv_w,
				(this->m[8] * vec.x + this->m[9] * vec.y + this->m[10] * vec.z + this->m[11]) * inv_w
			};
		}
	};

	struct screen_point {
		vector2 position{};
		bool on_screen = false;
	};

	inline auto world_to_screen(const matrix4x4& view_projection, const vector3& world_position, const vector2& viewport_size) -> screen_point {
		const auto& m = view_projection.m;

		auto clip_x = m[0] * world_position.x + m[1] * world_position.y + m[2] * world_position.z + m[3];
		auto clip_y = m[4] * world_position.x + m[5] * world_position.y + m[6] * world_position.z + m[7];
		auto clip_w = m[12] * world_position.x + m[13] * world_position.y + m[14] * world_position.z + m[15];

		if (clip_w < 0.01f)
			return {};

		auto inv_w = 1.0f / clip_w;
		auto ndc_x = clip_x * inv_w;
		auto ndc_y = clip_y * inv_w;

		screen_point result;
		result.position.x = (ndc_x * 0.5f + 0.5f) * viewport_size.x;
		result.position.y = (1.0f - (ndc_y * 0.5f + 0.5f)) * viewport_size.y;
		result.on_screen = true;
		return result;
	}

	inline auto lead_target(const vector3& shooter, const vector3& target, const vector3& target_vel,
	                        float projectile_speed, const vector3& mult, float bullet_drop = 0.0f) -> vector3 {
		auto to_target = target - shooter;
		auto dist = to_target.magnitude();
		if (dist < 1e-3f)
			return target;

		if (projectile_speed <= 0.0f) {
			auto t = dist / 2000.0f;
			auto lead = target + vector3{ target_vel.x * t * mult.x, target_vel.y * t * mult.y, target_vel.z * t * mult.z };
			if (bullet_drop > 0.0f)
				lead.y += 0.5f * bullet_drop * t * t;
			return lead;
		}

		auto dir = to_target / dist;
		auto v_proj = target_vel.dot(dir);
		auto vel_sq = target_vel.dot(target_vel) - v_proj * v_proj;
		auto proj_sq = projectile_speed * projectile_speed;

		if (proj_sq <= vel_sq) {
			auto t = dist / projectile_speed;
			auto lead = target + vector3{ target_vel.x * t * mult.x, target_vel.y * t * mult.y, target_vel.z * t * mult.z };
			if (bullet_drop > 0.0f)
				lead.y += 0.5f * bullet_drop * t * t;
			return lead;
		}

		auto t = dist / std::sqrt(proj_sq - vel_sq);
		auto lead = target + vector3{ target_vel.x * t * mult.x, target_vel.y * t * mult.y, target_vel.z * t * mult.z };
		if (bullet_drop > 0.0f)
			lead.y += 0.5f * bullet_drop * t * t;
		return lead;
	}

	enum class aim_style_t : std::uint8_t {
		linear = 0,
		spring,
		exponential,
		cubed,
		bezier,
		humanized
	};

	inline auto alpha_linear(float t) -> float {
		return t;
	}

	inline auto alpha_exp(float t) -> float {
		return 1.0f - std::exp(-t * 4.0f);
	}

	inline auto alpha_cubed(float t) -> float {
		auto inv = 1.0f - t;
		return 1.0f - inv * inv * inv;
	}

	inline auto bezier_component(float t, float a, float b, float c, float d) -> float {
		auto u = 1.0f - t;
		return u * u * u * a + 3.0f * u * u * t * b + 3.0f * u * t * t * c + t * t * t * d;
	}

	inline auto alpha_bezier(float t) -> float {
		auto lo = 0.0f, hi = 1.0f, mid = t;
		for (int i = 0; i < 16; i++) {
			mid = (lo + hi) * 0.5f;
			auto x = bezier_component(mid, 0.0f, 0.42f, 0.58f, 1.0f);
			if (x < t) lo = mid; else hi = mid;
		}
		return std::clamp(bezier_component(mid, 0.0f, 0.0f, 1.0f, 1.0f), 0.0f, 1.0f);
	}

	inline auto alpha_humanized(float t) -> float {
		auto lo = 0.0f;
		auto hi = 1.0f;
		auto mid = t;
		for (int i = 0; i < 12; i++) {
			mid = (lo + hi) * 0.5f;
			auto x = bezier_component(mid, 0.0f, 0.25f, 0.25f, 1.0f);
			if (x < t)
				lo = mid;
			else
				hi = mid;
		}
		return std::clamp(bezier_component(mid, 0.0f, 0.1f, 1.0f, 1.0f), 0.0f, 1.0f);
	}

	inline auto alpha_from_style(aim_style_t style, float t) -> float {
		t = std::clamp(t, 0.01f, 1.0f);
		switch (style) {
		case aim_style_t::exponential: return alpha_exp(t);
		case aim_style_t::cubed:       return alpha_cubed(t);
		case aim_style_t::bezier:      return alpha_bezier(t);
		case aim_style_t::humanized:   return alpha_humanized(t);
		case aim_style_t::spring:      return alpha_exp(t);
		case aim_style_t::linear:
		default:                       return alpha_linear(t);
		}
	}

	inline auto spring_update(float& pos, float& vel, float target, float stiffness, float damping, float dt) -> void {
		if (dt <= 0.0f)
			dt = 0.016f;
		auto force = -stiffness * (pos - target) - damping * vel;
		vel += force * dt;
		pos += vel * dt;
	}

	enum class target_mode_t : std::uint8_t {
		closest_crosshair = 0,
		closest_player,
		lowest_health,
		highest_health
	};

	inline auto score_target(target_mode_t mode, float screen_dsq, float world_dist, float health, float max_health) -> float {
		switch (mode) {
		case target_mode_t::closest_player:    return world_dist;
		case target_mode_t::lowest_health:     return health;
		case target_mode_t::highest_health:    return max_health > 0.0f ? max_health - health : 0.0f;
		case target_mode_t::closest_crosshair:
		default:                               return screen_dsq;
		}
	}

	inline auto in_fov_circle(const vector2& screen, const vector2& cursor, float radius) -> bool {
		auto dx = screen.x - cursor.x;
		auto dy = screen.y - cursor.y;
		return dx * dx + dy * dy <= radius * radius;
	}

	inline auto in_deadzone(const vector2& screen, const vector2& cursor, float radius) -> bool {
		auto dx = screen.x - cursor.x;
		auto dy = screen.y - cursor.y;
		return dx * dx + dy * dy <= radius * radius;
	}

	inline auto smart_fov_radius(float base_fov, float distance, float max_distance) -> float {
		if (max_distance <= 0.0f || distance >= max_distance)
			return base_fov * 0.4f;
		auto t = std::clamp(distance / max_distance, 0.0f, 1.0f);
		return base_fov * (1.0f - t * 0.6f);
	}

	inline auto scatter_point(const vector3& center, float scale, std::uint32_t seed) -> vector3 {
		if (scale <= 0.0f)
			return center;
		auto hash = [](std::uint32_t n) -> float {
			n = (n ^ 61) ^ (n >> 16);
			n = n + (n << 3);
			n = n ^ (n >> 4);
			n = n * 0x27d4eb2d;
			n = n ^ (n >> 15);
			return static_cast<float>(n) / 4294967295.0f;
		};
		auto r = (hash(seed) - 0.5f) * 2.0f * scale;
		auto rx = r * (hash(seed * 7 + 1) - 0.5f);
		auto ry = r * (hash(seed * 13 + 3) - 0.5f);
		auto rz = r * (hash(seed * 29 + 5) - 0.5f);
		return { center.x + rx, center.y + ry, center.z + rz };
	}

	inline auto roll_hitchance(float percent, std::uint32_t seed) -> bool {
		if (percent >= 100.0f)
			return true;
		if (percent <= 0.0f)
			return false;
		seed = (seed ^ 61) ^ (seed >> 16);
		seed = seed + (seed << 3);
		seed = seed ^ (seed >> 4);
		seed = seed * 0x27d4eb2d;
		seed = seed ^ (seed >> 15);
		auto roll = (static_cast<float>(seed) / 4294967295.0f) * 100.0f;
		return roll <= percent;
	}
}