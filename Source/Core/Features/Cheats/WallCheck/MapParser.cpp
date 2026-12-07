#include "MapParser.h"
#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Core/WebAuth/skStr.h"


#pragma optimize("", off)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <chrono>
#include <cctype>

namespace MapParser {
namespace {

    enum class Part_Shape : std::uint8_t
    {
        Box = 0,
        Sphere,
        Cylinder,
        Wedge,
        Corner_Wedge,
        Truss,
        Mesh
    };

    struct Parsed_Part
    {
        SDK::Vector3 position{};
        SDK::Vector3 size{};
        SDK::Matrix3 rotation{};
        float radius = 0.f;
        float radius_sq = 0.f;
        Part_Shape shape = Part_Shape::Box;
    };

    struct Cell_Key
    {
        std::int16_t x = 0, y = 0, z = 0;
        bool operator==(const Cell_Key& o) const { return x == o.x && y == o.y && z == o.z; }
    };

    struct Cell_Hash
    {
        std::size_t operator()(const Cell_Key& k) const
        {
            return (static_cast<std::size_t>(k.x) * 73856093u)
                 ^ (static_cast<std::size_t>(k.y) * 19349663u)
                 ^ (static_cast<std::size_t>(k.z) * 83492791u);
        }
    };

    struct Snapshot
    {
        std::vector<Parsed_Part> parts;
        std::unordered_map<Cell_Key, std::vector<std::uint32_t>, Cell_Hash> grid;
    };

    constexpr float k_cell = 24.f;

    std::shared_mutex g_mutex;
    std::shared_ptr<const Snapshot> g_snap = std::make_shared<Snapshot>();

    Cell_Key Cell_Of(float x, float y, float z)
    {
        const Cell_Key out{
            static_cast<std::int16_t>(std::floor(x / k_cell)),
            static_cast<std::int16_t>(std::floor(y / k_cell)),
            static_cast<std::int16_t>(std::floor(z / k_cell))
        };
        return out;
    }

    SDK::Vector3 Inverse_Rotate(const SDK::Matrix3& r, const SDK::Vector3& v)
    {
        const SDK::Vector3 out{
            v.x * r.data[0] + v.y * r.data[3] + v.z * r.data[6],
            v.x * r.data[1] + v.y * r.data[4] + v.z * r.data[7],
            v.x * r.data[2] + v.y * r.data[5] + v.z * r.data[8]
        };
        return out;
    }

    bool Skip_Branch(const std::string& class_name)
    {
        const bool skip = class_name == XS("Players").c_str() || class_name == XS("Debris").c_str() || class_name == XS("Lighting").c_str()
            || class_name == XS("Teams").c_str() || class_name == XS("SoundService").c_str() || class_name == XS("StarterGui").c_str()
            || class_name == XS("Camera").c_str() || class_name == XS("Terrain").c_str();
        return skip;
    }

    bool Is_Part_Class(const std::string& class_name)
    {
        const bool is_part = class_name == XS("Part").c_str() || class_name == XS("MeshPart").c_str() || class_name == XS("WedgePart").c_str()
            || class_name == XS("CornerWedgePart").c_str() || class_name == XS("TrussPart").c_str()
            || class_name == XS("UnionOperation").c_str() || class_name == XS("NegateOperation").c_str()
            || class_name == XS("IntersectOperation").c_str() || class_name == XS("PartOperation").c_str();
        return is_part;
    }

    std::string Lower_Copy(std::string s)
    {
        for (char& c : s)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    Part_Shape Classify_Shape(const SDK::Instance& inst, const std::string& class_name, const SDK::Vector3& size)
    {
        if (class_name == XS("WedgePart").c_str())
            return Part_Shape::Wedge;
        if (class_name == XS("CornerWedgePart").c_str())
            return Part_Shape::Corner_Wedge;
        if (class_name == XS("TrussPart").c_str())
            return Part_Shape::Truss;
        if (class_name == XS("UnionOperation").c_str() || class_name == XS("NegateOperation").c_str()
            || class_name == XS("IntersectOperation").c_str() || class_name == XS("PartOperation").c_str())
            return Part_Shape::Mesh;

        if (class_name == XS("Part").c_str())
        {
            const std::uint8_t shape = Driver->Read<std::uint8_t>(inst.Address + Offsets::BasePart::Shape);
            if (shape == 0)
                return Part_Shape::Sphere;
            if (shape == 2)
                return Part_Shape::Cylinder;
            return Part_Shape::Box;
        }

        const SDK::Instance mesh = inst.Find_First_Child_Of_Class(XS("SpecialMesh").c_str());
        if (mesh.Address)
        {
            
            
        }

        const std::string name = Lower_Copy(inst.Name());
        const bool round_hint =
            name.find(XS("sphere").c_str()) != std::string::npos || name.find(XS("ball").c_str()) != std::string::npos
            || name.find(XS("orb").c_str()) != std::string::npos || name.find(XS("round").c_str()) != std::string::npos
            || name.find(XS("dome").c_str()) != std::string::npos;
        const bool cyl_hint =
            name.find(XS("cylinder").c_str()) != std::string::npos || name.find(XS("pipe").c_str()) != std::string::npos
            || name.find(XS("tube").c_str()) != std::string::npos || name.find(XS("pole").c_str()) != std::string::npos
            || name.find(XS("column").c_str()) != std::string::npos || name.find(XS("barrel").c_str()) != std::string::npos;

        constexpr float tol = 0.02f;
        const float dxy = std::abs(size.x - size.y);
        const float dxz = std::abs(size.x - size.z);
        const float dyz = std::abs(size.y - size.z);
        const bool cube = dxy < tol && dxz < tol;
        const bool cyl = dxz < tol || dxy < tol || dyz < tol;

        if (round_hint && cube)
            return Part_Shape::Sphere;
        if (cyl_hint && cyl)
            return Part_Shape::Cylinder;

        return class_name == XS("MeshPart").c_str() ? Part_Shape::Mesh : Part_Shape::Box;
    }

    void Insert_Part(Snapshot& snap, const Parsed_Part& part)
    {
        const std::uint32_t idx = static_cast<std::uint32_t>(snap.parts.size());
        snap.parts.push_back(part);

        const float hx = part.size.x * 0.5f;
        const float hy = part.size.y * 0.5f;
        const float hz = part.size.z * 0.5f;
        const int x0 = static_cast<int>(std::floor((part.position.x - hx) / k_cell)) - 1;
        const int y0 = static_cast<int>(std::floor((part.position.y - hy) / k_cell)) - 1;
        const int z0 = static_cast<int>(std::floor((part.position.z - hz) / k_cell)) - 1;
        const int x1 = static_cast<int>(std::floor((part.position.x + hx) / k_cell)) + 1;
        const int y1 = static_cast<int>(std::floor((part.position.y + hy) / k_cell)) + 1;
        const int z1 = static_cast<int>(std::floor((part.position.z + hz) / k_cell)) + 1;

        for (int x = x0; x <= x1; ++x)
        {
            for (int y = y0; y <= y1; ++y)
            {
                for (int z = z0; z <= z1; ++z)
                {
                    Cell_Key key{
                        static_cast<std::int16_t>(x),
                        static_cast<std::int16_t>(y),
                        static_cast<std::int16_t>(z)
                    };
                    snap.grid[key].push_back(idx);
                }
            }
        }
    }

    bool Intersect_Part(const Parsed_Part& part, const SDK::Vector3& origin,
        const SDK::Vector3& dir, float max_dist)
    {
        const SDK::Vector3 to_center = part.position - origin;
        const float projection = to_center.dot(dir);
        if (projection < -1.0f)
            return false;
        if (projection > max_dist + 1.0f)
            return false;

        const float dist_sq = to_center.dot(to_center) - (projection * projection);
        if (dist_sq > part.radius_sq)
            return false;

        if (part.shape == Part_Shape::Sphere)
        {
            const float r = part.size.x * 0.5f;
            const float r_sq = r * r;
            const SDK::Vector3 oc = origin - part.position;
            
            if (oc.dot(oc) <= r_sq)
                return false;
            const float b = oc.dot(dir);
            const float c = oc.dot(oc) - r_sq;
            const float disc = b * b - c;
            if (disc < 0.f)
                return false;
            const float sqrt_d = std::sqrt(disc);
            float t = -b - sqrt_d;
            if (t < 0.f)
                t = -b + sqrt_d;
            return t >= 0.f && t <= max_dist;
        }

        const SDK::Vector3 local_origin = origin - part.position;
        const SDK::Vector3 ro = Inverse_Rotate(part.rotation, local_origin);
        const SDK::Vector3 rd = Inverse_Rotate(part.rotation, dir);

        if (part.shape == Part_Shape::Cylinder)
        {
            constexpr float tol = 0.02f;
            float r, h_half;
            int axis = 1;
            if (std::abs(part.size.x - part.size.z) < tol)
            {
                r = part.size.x * 0.5f; h_half = part.size.y * 0.5f; axis = 1;
            }
            else if (std::abs(part.size.x - part.size.y) < tol)
            {
                r = part.size.x * 0.5f; h_half = part.size.z * 0.5f; axis = 2;
            }
            else
            {
                r = part.size.y * 0.5f; h_half = part.size.x * 0.5f; axis = 0;
            }
            const float r_sq = r * r;

            
            {
                float radial_sq = 0.f, axial = 0.f;
                if (axis == 1) { radial_sq = ro.x * ro.x + ro.z * ro.z; axial = ro.y; }
                else if (axis == 2) { radial_sq = ro.x * ro.x + ro.y * ro.y; axial = ro.z; }
                else { radial_sq = ro.y * ro.y + ro.z * ro.z; axial = ro.x; }
                if (radial_sq <= r_sq && std::abs(axial) <= h_half)
                    return false;
            }

            float a, b, c_val, ro_axis, rd_axis;
            if (axis == 1)
            {
                a = rd.x * rd.x + rd.z * rd.z;
                b = 2.f * (ro.x * rd.x + ro.z * rd.z);
                c_val = ro.x * ro.x + ro.z * ro.z - r_sq;
                ro_axis = ro.y; rd_axis = rd.y;
            }
            else if (axis == 2)
            {
                a = rd.x * rd.x + rd.y * rd.y;
                b = 2.f * (ro.x * rd.x + ro.y * rd.y);
                c_val = ro.x * ro.x + ro.y * ro.y - r_sq;
                ro_axis = ro.z; rd_axis = rd.z;
            }
            else
            {
                a = rd.y * rd.y + rd.z * rd.z;
                b = 2.f * (ro.y * rd.y + ro.z * rd.z);
                c_val = ro.y * ro.y + ro.z * ro.z - r_sq;
                ro_axis = ro.x; rd_axis = rd.x;
            }

            if (std::abs(a) > 1e-4f)
            {
                const float disc = b * b - 4.f * a * c_val;
                if (disc >= 0.f)
                {
                    const float sqrt_d = std::sqrt(disc);
                    const float t0 = (-b - sqrt_d) / (2.f * a);
                    const float t1 = (-b + sqrt_d) / (2.f * a);
                    for (float t : { t0, t1 })
                    {
                        if (t >= 0.f && t <= max_dist)
                        {
                            const float p_axis = ro_axis + t * rd_axis;
                            if (std::abs(p_axis) <= h_half)
                                return true;
                        }
                    }
                }
            }

            if (std::abs(rd_axis) > 1e-4f)
            {
                auto hit_cap = [&](float t) -> bool
                {
                    if (t < 0.f || t > max_dist)
                        return false;
                    const SDK::Vector3 p = ro + rd * t;
                    float dist_sq_cap;
                    if (axis == 1) dist_sq_cap = p.x * p.x + p.z * p.z;
                    else if (axis == 2) dist_sq_cap = p.x * p.x + p.y * p.y;
                    else dist_sq_cap = p.y * p.y + p.z * p.z;
                    return dist_sq_cap <= r_sq;
                };
                if (hit_cap((h_half - ro_axis) / rd_axis))
                    return true;
                if (hit_cap((-h_half - ro_axis) / rd_axis))
                    return true;
            }
            return false;
        }

        if (part.shape == Part_Shape::Wedge)
        {
            const SDK::Vector3 hs = part.size * 0.5f;
            float tmin = -1e30f, tmax = 1e30f;
            auto clip = [&](float dist, float d)
            {
                if (std::abs(d) < 1e-6f)
                {
                    if (dist > 0.f)
                        tmax = -1.f;
                    return;
                }
                const float t = -dist / d;
                if (d > 0.f)
                    tmin = (std::max)(tmin, t);
                else
                    tmax = (std::min)(tmax, t);
            };
            clip(ro.x - hs.x, rd.x);
            clip(-ro.x - hs.x, -rd.x);
            clip(-ro.y - hs.y, -rd.y);
            clip(ro.z - hs.z, rd.z);
            const float n_y = part.size.z;
            const float n_z = -part.size.y;
            clip(ro.y * n_y + ro.z * n_z, rd.y * n_y + rd.z * n_z);
            
            if (tmin < 0.f && tmin <= tmax)
                return false;
            if (tmax < 0.f || tmin > tmax)
                return false;
            return tmin <= max_dist;
        }

        if (part.shape == Part_Shape::Corner_Wedge)
        {
            const SDK::Vector3 hs = part.size * 0.5f;
            float tmin = -1e30f, tmax = 1e30f;
            auto clip = [&](SDK::Vector3 n, float dist_from_origin)
            {
                const float d = rd.dot(n);
                const float o = ro.dot(n) - dist_from_origin;
                if (std::abs(d) < 1e-6f)
                {
                    if (o > 0.f)
                        tmax = -1.f;
                    return;
                }
                const float t = -o / d;
                if (d > 0.f)
                    tmin = (std::max)(tmin, t);
                else
                    tmax = (std::min)(tmax, t);
            };

            clip({ 0.f, -1.f, 0.f }, -hs.y);
            clip({ 0.f, 0.f, 1.f }, hs.z);
            clip({ -1.f, 0.f, 0.f }, -hs.x);

            SDK::Vector3 n4{ 0.f, -part.size.z, part.size.y };
            const float n4m = n4.magnitude();
            if (n4m > 1e-6f)
            {
                const SDK::Vector3 n4n = n4 / n4m;
                clip(n4n, n4.dot({ -hs.x, -hs.y, -hs.z }) / n4m);
            }
            SDK::Vector3 n5{ -part.size.y, -part.size.x, 0.f };
            const float n5m = n5.magnitude();
            if (n5m > 1e-6f)
            {
                const SDK::Vector3 n5n = n5 / n5m;
                clip(n5n, n5.dot({ hs.x, -hs.y, hs.z }) / n5m);
            }

            
            if (tmin < 0.f && tmin <= tmax)
                return false;
            if (tmax < 0.f || tmin > tmax)
                return false;
            return tmin <= max_dist;
        }

        const SDK::Vector3 hs = part.size * 0.5f;
        
        
        if (std::abs(ro.x) <= hs.x && std::abs(ro.y) <= hs.y && std::abs(ro.z) <= hs.z)
            return false;
        auto safe_inv = [](float v) -> float
        {
            return (std::abs(v) < 1e-8f) ? (v < 0.f ? -1e8f : 1e8f) : (1.f / v);
        };
        const SDK::Vector3 inv{ safe_inv(rd.x), safe_inv(rd.y), safe_inv(rd.z) };
        const float t1 = (-hs.x - ro.x) * inv.x;
        const float t2 = (hs.x - ro.x) * inv.x;
        const float t3 = (-hs.y - ro.y) * inv.y;
        const float t4 = (hs.y - ro.y) * inv.y;
        const float t5 = (-hs.z - ro.z) * inv.z;
        const float t6 = (hs.z - ro.z) * inv.z;
        const float tmin = (std::max)((std::max)((std::min)(t1, t2), (std::min)(t3, t4)), (std::min)(t5, t6));
        const float tmax = (std::min)((std::min)((std::max)(t1, t2), (std::max)(t3, t4)), (std::max)(t5, t6));
        if (tmax < 0.f || tmin > tmax)
            return false;
        if (tmin > max_dist)
            return false;
        return true;
    }

    template <typename Fn>
    void Visit_Ray_Cells(const SDK::Vector3& start, const SDK::Vector3& dir, float max_dist, Fn&& fn)
    {
        int ix = static_cast<int>(std::floor(start.x / k_cell));
        int iy = static_cast<int>(std::floor(start.y / k_cell));
        int iz = static_cast<int>(std::floor(start.z / k_cell));

        const int step_x = (dir.x > 0.f) ? 1 : ((dir.x < 0.f) ? -1 : 0);
        const int step_y = (dir.y > 0.f) ? 1 : ((dir.y < 0.f) ? -1 : 0);
        const int step_z = (dir.z > 0.f) ? 1 : ((dir.z < 0.f) ? -1 : 0);

        auto next_boundary = [](float p, float d, int cell, int step) -> float
        {
            if (step == 0)
                return 1e30f;
            const float edge = (step > 0) ? ((cell + 1) * k_cell) : (cell * k_cell);
            return (edge - p) / d;
        };

        float t_max_x = next_boundary(start.x, dir.x, ix, step_x);
        float t_max_y = next_boundary(start.y, dir.y, iy, step_y);
        float t_max_z = next_boundary(start.z, dir.z, iz, step_z);
        const float t_delta_x = (step_x == 0) ? 1e30f : (k_cell / std::abs(dir.x));
        const float t_delta_y = (step_y == 0) ? 1e30f : (k_cell / std::abs(dir.y));
        const float t_delta_z = (step_z == 0) ? 1e30f : (k_cell / std::abs(dir.z));

        float t = 0.f;
        for (int i = 0; i < 1024 && t <= max_dist + k_cell; ++i)
        {
            Cell_Key key{
                static_cast<std::int16_t>(ix),
                static_cast<std::int16_t>(iy),
                static_cast<std::int16_t>(iz)
            };
            if (fn(key))
                return;

            if (t_max_x < t_max_y)
            {
                if (t_max_x < t_max_z)
                {
                    t = t_max_x;
                    t_max_x += t_delta_x;
                    ix += step_x;
                }
                else
                {
                    t = t_max_z;
                    t_max_z += t_delta_z;
                    iz += step_z;
                }
            }
            else
            {
                if (t_max_y < t_max_z)
                {
                    t = t_max_y;
                    t_max_y += t_delta_y;
                    iy += step_y;
                }
                else
                {
                    t = t_max_z;
                    t_max_z += t_delta_z;
                    iz += step_z;
                }
            }
        }
    }

}

    void Scan()
    {
        auto next = std::make_shared<Snapshot>();
        next->parts.reserve(8192);

        SDK::Instance workspace = Globals::Workspace;
        if (!workspace.Address)
        {
            std::unique_lock lock(g_mutex);
            g_snap = next;
            return;
        }

        std::vector<SDK::Instance> stack;
        stack.reserve(4096);
        stack.push_back(workspace);

        while (!stack.empty())
        {
            const SDK::Instance current = stack.back();
            stack.pop_back();
            if (!current.Address)
                continue;

            const std::string class_name = current.Class();
            if (Skip_Branch(class_name))
                continue;

            if (class_name == XS("Model").c_str() || class_name == XS("Accessory").c_str())
            {
                if (current.Find_First_Child_Of_Class(XS("Humanoid").c_str()).Address != 0)
                    continue;
                if (class_name == XS("Accessory").c_str())
                    continue;
            }

            if (Is_Part_Class(class_name))
            {
                const SDK::Part part(current.Address);
                const SDK::Part primitive = part.Get_Primitive();
                if (primitive.Address)
                {
                    const std::uint8_t flags = Driver->Read<std::uint8_t>(
                        primitive.Address + Offsets::Primitive::Flags);
                    const std::uint8_t solid_mask = static_cast<std::uint8_t>(
                        Offsets::PrimitiveFlags::CanCollide |
                        Offsets::PrimitiveFlags::CanQuery |
                        Offsets::PrimitiveFlags::CanTouch);
                    const SDK::Vector3 size = primitive.Get_Size();
                    const float max_axis = (std::max)({ size.x, size.y, size.z });
                    const bool solid = (flags & solid_mask) != 0 || max_axis >= 4.f;
                    if (solid)
                    {
                        if (size.x >= 0.5f || size.y >= 0.5f || size.z >= 0.5f)
                        {
                            Parsed_Part parsed;
                            parsed.position = primitive.Get_Position();
                            parsed.size = size;
                            parsed.rotation = primitive.Get_Rotation();
                            parsed.shape = Classify_Shape(current, class_name, size);
                            const float max_s = (std::max)({ size.x, size.y, size.z });
                            parsed.radius = max_s * 0.866f;
                            parsed.radius_sq = parsed.radius * parsed.radius;
                            Insert_Part(*next, parsed);
                        }
                    }
                }
            }

            const std::vector<SDK::Instance> children = current.Children();
            for (const auto& child : children)
                stack.push_back(child);
        }

        std::unique_lock lock(g_mutex);
        g_snap = std::move(next);
    }

    bool Is_Visible(const SDK::Vector3& start, const SDK::Vector3& end)
    {
        if (!Globals::Settings::Wall_Check &&
            !Globals::Settings::Triggerbot_Wall_Check &&
            !Globals::Settings::Aimbot_Wall_Check)
            return true;

        std::shared_ptr<const Snapshot> snap;
        {
            std::shared_lock lock(g_mutex);
            snap = g_snap;
        }
        // Fail open when the map has not scanned yet — otherwise Wall Check blanks aimbot.
        if (!snap || snap->parts.empty())
            return true; 

        const SDK::Vector3 delta = end - start;
        const float full = delta.magnitude();
        if (full < 0.2f)
            return true;
        const SDK::Vector3 dir = delta / full;
        constexpr float k_skin = 0.45f;
        const float max_dist = full - k_skin;
        if (max_dist < 0.05f)
            return true;
        std::vector<std::uint8_t> seen(snap->parts.size(), 0);
        bool blocked = false;

        Visit_Ray_Cells(start, dir, max_dist, [&](const Cell_Key& key) -> bool
        {
            const auto it = snap->grid.find(key);
            if (it == snap->grid.end())
                return false;

            for (const std::uint32_t idx : it->second)
            {
                if (idx >= seen.size() || seen[idx])
                    continue;
                seen[idx] = 1;
                if (Intersect_Part(snap->parts[idx], start, dir, max_dist))
                {
                    blocked = true;
                    return true;
                }
            }
            return false;
        });

        return !blocked;
    }

    void Clear()
    {
        std::unique_lock lock(g_mutex);
        g_snap = std::make_shared<Snapshot>();
    }

    std::size_t Count()
    {
        std::shared_lock lock(g_mutex);
        const std::size_t n = g_snap ? g_snap->parts.size() : 0;
        return n;
    }

    void Query_Dots(std::vector<Map_Dot>& out, float min_radius, std::size_t max_count)
    {
        out.clear();
        std::shared_ptr<const Snapshot> snap;
        {
            std::shared_lock lock(g_mutex);
            snap = g_snap;
        }
        if (!snap || snap->parts.empty())
            return;
        const std::size_t n = snap->parts.size();
        std::size_t stride = 1;
        if (max_count > 0 && n > max_count)
            stride = (n + max_count - 1) / max_count;
        out.reserve((std::min)(n, max_count));
        for (std::size_t i = 0; i < n; i += stride)
        {
            const Parsed_Part& p = snap->parts[i];
            const float r = (std::max)(p.size.x, p.size.z) * 0.5f;
            if (!(r >= min_radius) || !std::isfinite(p.position.x) || !std::isfinite(p.position.z))
                continue;
            out.push_back(Map_Dot{ p.position.x, p.position.z, r });
            if (out.size() >= max_count)
                break;
        }
    }

    void RunService()
    {
        
        
        while (true)
        {
            try
            {
                const bool need_geometry =
                    Globals::Settings::Wall_Check ||
                    Globals::Settings::Triggerbot_Wall_Check ||
                    Globals::Settings::Aimbot_Wall_Check ||
                    (Globals::Visuals::Radar && Globals::Visuals::Radar_Show_Map);

                if (need_geometry)
                    Scan();
                else
                    Clear();
            }
            catch (...) {}

            const bool keep_hot =
                Globals::Settings::Wall_Check ||
                Globals::Settings::Triggerbot_Wall_Check ||
                Globals::Settings::Aimbot_Wall_Check ||
                (Globals::Visuals::Radar && Globals::Visuals::Radar_Show_Map);

            std::this_thread::sleep_for(std::chrono::milliseconds(keep_hot ? 1500 : 400));
        }
    }
}

#pragma optimize("", on)
