#include "../../Engine.h"


#pragma optimize("", off)

namespace SDK {

    SDK::Vector3 Part::Get_Position() const {

        const SDK::Vector3 out = Driver->Read<SDK::Vector3>(Address + Offsets::Primitive::Position);
        return out;
    }

    SDK::Matrix3 Part::Get_Rotation() const {

        SDK::Matrix3 out{};
        Part primitive = Get_Primitive();
        if (primitive.Address)
            out = Driver->Read<SDK::Matrix3>(primitive.Address + Offsets::Primitive::Rotation);
        return out;
    }

    SDK::Vector3 Part::Get_Size() const {

        const SDK::Vector3 out = Driver->Read<SDK::Vector3>(Address + Offsets::Primitive::Size);
        return out;
    }

    void Part::Set_Size(const SDK::Vector3& Size) const {

        Part primitive = Get_Primitive();
        if (primitive.Address)
            Driver->Write<SDK::Vector3>(primitive.Address + Offsets::Primitive::Size, Size);
    }

    SDK::Vector3 Part::Get_MoveDir() const {

        const SDK::Vector3 out = Driver->Read<SDK::Vector3>(Address + Offsets::Player::CameraMode);
        return out;
    }

    SDK::Vector3 Part::Get_Velocity() const {

        SDK::Vector3 out{};
        if (Address) {
            uintptr_t primitive = Driver->Read<uintptr_t>(Address + Offsets::BasePart::Primitive);
            if (primitive) out = Driver->Read<SDK::Vector3>(primitive + Offsets::Primitive::AssemblyLinearVelocity);
        }
        return out;
    }

    bool Part::Get_Anchored() const {

        const bool out = Driver->Read<bool>(Address + Offsets::PrimitiveFlags::Anchored);
        return out;
    }

    SDK::Vector3 Part::Get_CFrame() const {

        const SDK::Vector3 out = Driver->Read<SDK::Vector3>(Address + Offsets::Primitive::Rotation);
        return out;
    }

    Part Part::Get_Primitive() const {

        uintptr_t primitiveAddress = Driver->Read<uintptr_t>(Address + Offsets::BasePart::Primitive);
        return Part{ primitiveAddress };
    }

    SDK::Vector3 Part::Get_PartPosition() const {

        SDK::Vector3 out{};
        Part primitive = Get_Primitive();
        if (primitive.Address) out = Driver->Read<SDK::Vector3>(primitive.Address + Offsets::Primitive::Position);
        return out;
    }

    float Part::Get_Transparency() const {

        const float out = Driver->Read<float>(Address + Offsets::BasePart::Transparency);
        return out;
    }

    void Part::Write_Velocity(const SDK::Vector3& Velocity) const {

        Part primitive = Get_Primitive();
        if (primitive.Address) Driver->Write<SDK::Vector3>(primitive.Address + Offsets::Primitive::AssemblyLinearVelocity, Velocity);
    }

    void Part::Set_PartPosition(const SDK::Vector3& Position) const {

        Part primitive = Get_Primitive();
        if (primitive.Address) Driver->Write<SDK::Vector3>(primitive.Address + Offsets::Primitive::Position, Position);
    }

    void Part::Set_Rotation(const SDK::Matrix3& Rotation) const {

        Part primitive = Get_Primitive();
        if (primitive.Address)
            Driver->Write<SDK::Matrix3>(primitive.Address + Offsets::Primitive::Rotation, Rotation);
    }

    void Part::Set_MeshID(const std::string& MeshID) const {

        Driver->Write_String(Address + Offsets::MeshPart::MeshId, MeshID);
    }

    void Part::Set_Transparency(float Transparency) const {

        Driver->Write<float>(Address + Offsets::BasePart::Transparency, Transparency);
    }

    void Part::Write_MoveDir(const SDK::Vector3& MoveDir) const {

        Driver->Write<SDK::Vector3>(Address + Offsets::Player::CameraMode, MoveDir);
    }
}

#pragma optimize("", on)
