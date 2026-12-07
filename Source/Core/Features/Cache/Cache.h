#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <string_view>

#include <atomic>
#include <cmath>
#include <array>
#include <memory>
#include <chrono>

#include "../../../Engine/Engine.h"

namespace Cache
{
    extern std::mutex Mutex;
    extern std::atomic<bool> Is_Running;
    void RunService();
    void Refresh_Quick_Prims();
    // Queue an immediate full player-list rebuild (next cache tick).
    void RequestForceRescan();
    
    void SetPlaceId(std::uint64_t placeId);

    struct Quick_Prim
    {
        std::uintptr_t Address = 0;
        SDK::Vector3 Position{};
        SDK::Vector3 Velocity{};
        SDK::Matrix3 Rotation{};
        SDK::Vector3 Size{};
        // steady_clock nanos when Position was sampled (draw-side extrapolate)
        std::int64_t Sampled_Ns = 0;
    };

    extern std::mutex Quick_Mutex;
    extern std::vector<Quick_Prim> Quick_Prims;
    
    extern std::shared_ptr<const std::unordered_map<std::uintptr_t, Quick_Prim>> Quick_Map;

    // Boxes trail when the cache thread is stuck in a full rescan — extrapolate.
    inline SDK::Vector3 Extrapolated_Position(const Quick_Prim& qp)
    {
        if (qp.Sampled_Ns == 0)
            return qp.Position;
        using clock = std::chrono::steady_clock;
        const auto sampled = clock::time_point(std::chrono::nanoseconds(qp.Sampled_Ns));
        float dt = std::chrono::duration<float>(clock::now() - sampled).count();
        if (dt < 0.f) dt = 0.f;
        if (dt > 0.08f) dt = 0.08f;
        return SDK::Vector3{
            qp.Position.x + qp.Velocity.x * dt,
            qp.Position.y + qp.Velocity.y * dt,
            qp.Position.z + qp.Velocity.z * dt
        };
    }
}

namespace SDK
{
    struct CachedPrimitive
    {
        std::uintptr_t Address = 0;
        SDK::Vector3 Position{};
        SDK::Matrix3 Rotation{};
        SDK::Vector3 Size{};
        std::string Name;
    };

    inline constexpr std::size_t Part_Count = 22;

    class Player
    {
    public:
		bool PartsCached = false;
        bool Local_Player;

        float Health = 0.f;
        float MaxHealth = 0.f;
        float Armor = 0.f;
        float MaxArmor = 0.f;
        float Distance = 0.f;
        bool KO = false;
        bool Grabbed = false;

        std::uint8_t Rig_Type;

        SDK::Instance Team;
        std::string Name;
        std::string Display_Name;
        std::string Tool_Name;
        std::vector<SDK::Instance> Children;
        std::vector<SDK::Instance> Bones;
        SDK::Players Player;
        SDK::Instance Character;
        std::uint64_t UserID;
        SDK::Instance Head;
        SDK::Instance HumanoidRootPart;
        SDK::Instance Humanoid;

        std::vector<CachedPrimitive> Cached_Prims;

        SDK::Instance LeftArm;
        SDK::Instance RightArm;

        SDK::Instance LeftHand;
        SDK::Instance RightHand;
        SDK::Instance LeftLowerArm;
        SDK::Instance RightLowerArm;
        SDK::Instance LeftUpperArm;
        SDK::Instance RightUpperArm;

        SDK::Instance LeftFoot;
        SDK::Instance RightFoot;
        SDK::Instance RightUpperLeg;
        SDK::Instance LeftUpperLeg;
        SDK::Instance LeftLowerLeg;
        SDK::Instance RightLowerLeg;

        SDK::Instance UpperTorso;
        SDK::Instance LowerTorso;
        SDK::Instance Torso;

        SDK::Instance LeftLeg;
        SDK::Instance RightLeg;
    };
}

namespace Cache
{
    void Fill_Status(SDK::Player& player);
}