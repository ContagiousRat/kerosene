#include "../../Engine.h"

#include <cmath>
#include <cstring>

#pragma optimize("", off)

namespace SDK {

namespace
{
    bool Reasonable_Health(float v)
    {
        if (!std::isfinite(v) || v < 0.f || v > 100000.f)
            return false;
        // Reject integer-bitcast denormals (wrong field read as float).
        if (v != 0.f && v < 0.01f)
            return false;
        if (std::fpclassify(v) == FP_SUBNORMAL)
            return false;
        return true;
    }

    bool Looks_Like_User_Pointer(std::uint64_t v)
    {
        // Real heap pointers are canonical user-space; exclude float bit-patterns
        // like 100.f (0x42C80000) that sit in the low 32-bit range.
        return v >= 0x0000000100000000ull && v < 0x00007FFFFFFFFFFFull;
    }

    float Decrypt_Xor_Float(std::uint64_t humanoid, std::uintptr_t offset)
    {
        const std::uint64_t key = Driver->Read<std::uint64_t>(humanoid + offset);
        if (!Looks_Like_User_Pointer(key))
            return -1.f;

        const std::uint64_t enc = Driver->Read<std::uint64_t>(key);
        const std::uint64_t dec = key ^ enc;

        float f32 = 0.f;
        std::memcpy(&f32, &dec, sizeof(f32));
        if (Reasonable_Health(f32))
            return f32;

        const std::uint32_t hi = static_cast<std::uint32_t>(dec >> 32);
        std::memcpy(&f32, &hi, sizeof(f32));
        if (Reasonable_Health(f32))
            return f32;

        return -1.f;
    }

    // Returns health, or -1 if this offset does not look like health.
    float Try_Health_At(std::uint64_t humanoid, std::uintptr_t offset)
    {
        if (!humanoid || !Driver || !Driver->Get_Handle())
            return -1.f;

        // Current clients (imtheo): plain float at Humanoid::Health / MaxHealth.
        const float direct = Driver->Read<float>(humanoid + offset);
        if (Reasonable_Health(direct))
            return direct;

        // Legacy XOR-through-pointer (older clients).
        return Decrypt_Xor_Float(humanoid, offset);
    }
}

    float Humanoid::Get_Health() const
    {
        float out = 0.f;
        if (this->Address)
        {
            const float v = Try_Health_At(this->Address, Offsets::Humanoid::Health);
            if (v >= 0.f)
                out = v;
        }
        return out;
    }

    float Humanoid::Get_MaxHealth() const
    {
        float out = 100.f;
        if (this->Address)
        {
            const float v = Try_Health_At(this->Address, Offsets::Humanoid::MaxHealth);
            out = (v > 0.f) ? v : 100.f;
        }
        return out;
    }

    void Humanoid::Kill() const
    {
        if (this->Address && Driver && Driver->Get_Handle())
            Driver->Write<float>(this->Address + Offsets::Humanoid::Health, 0.f);
    }

    int Humanoid::Get_RigType() const
    {
        int out = 0;
        if (this->Address)
            out = Driver->Read<int>(this->Address + Offsets::Humanoid::RigType);
        return out;
    }

    float Humanoid::Get_Jump_Power() const
    {
        float out = 0.0f;
        if (this->Address)
            out = Driver->Read<float>(this->Address + Offsets::Humanoid::JumpPower);
        return out;
    }

    void Humanoid::Set_Jump_Power(float Value) const
    {
        if (this->Address)
            Driver->Write<float>(this->Address + Offsets::Humanoid::JumpPower, Value);
    }

    void Humanoid::Set_Use_Jump_Power(bool Value) const
    {
        if (this->Address)
            Driver->Write<bool>(this->Address + Offsets::Humanoid::UseJumpPower, Value);
    }

    int Humanoid::Get_State() const
    {
        int out = 16;
        if (this->Address)
        {
            const uintptr_t machine = Driver->Read<uintptr_t>(this->Address + Offsets::Humanoid::HumanoidState);
            if (machine)
                out = static_cast<int>(Driver->Read<std::uint8_t>(machine + Offsets::Humanoid::HumanoidStateID));
        }
        return out;
    }
}

#pragma optimize("", on)
