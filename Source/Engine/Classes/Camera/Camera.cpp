#include "../../Engine.h"
#include <cmath>
#include <cstdint>


#pragma optimize("", off)

namespace SDK {

    SDK::Vector3 SDK::Camera::Get_CameraPos() const {

        const SDK::Vector3 out = Driver->Read<SDK::Vector3>(this->Address + Offsets::Camera::Position);
        return out;
    }

    SDK::Matrix3 SDK::Camera::Get_CameraRot() const {

        const SDK::Matrix3 out = Driver->Read<Matrix3>(this->Address + Offsets::Camera::Rotation);
        return out;
    }

    void SDK::Camera::Set_CameraPos(const SDK::Vector3& pos) const {

        Driver->Write<SDK::Vector3>(this->Address + Offsets::Camera::Position, pos);
    }

    void SDK::Camera::Set_CameraRot(const SDK::Matrix3& rot) const {

        Driver->Write<SDK::Matrix3>(this->Address + Offsets::Camera::Rotation, rot);
    }

    void SDK::Camera::Set_Subject(std::uintptr_t subject) const {

        if (this->Address)
            Driver->Write<std::uintptr_t>(this->Address + Offsets::Camera::CameraSubject, subject);
    }

    Vector2 SDK::Camera::FetchViewPort(Vector2 target_screen_pos, Vector2 screen_size) {

        
        const float mx = screen_size.x * 0.5f;
        const float my = screen_size.y * 0.5f;

        double TargetY = static_cast<double>(target_screen_pos.y);
        if (TargetY < 1.0) TargetY = 1.0;
        if (TargetY > static_cast<double>(screen_size.y) - 1.0) TargetY = static_cast<double>(screen_size.y) - 1.0;

        double Ratio = static_cast<double>(my) / TargetY;
        double VY = static_cast<double>(screen_size.y) * Ratio;
        if (VY > 32767.0) VY = 32767.0;
        if (VY < 1.0) VY = 1.0;

        Ratio = VY / static_cast<double>(screen_size.y);
        double VX = 2.0 * static_cast<double>(mx) - Ratio * (2.0 * static_cast<double>(target_screen_pos.x) - static_cast<double>(screen_size.x));
        if (VX > 32767.0) VX = 32767.0;
        if (VX < 1.0) VX = 1.0;

        Vector2 result;
        result.x = static_cast<float>(static_cast<std::int16_t>(std::lround(VX)));
        result.y = static_cast<float>(static_cast<std::int16_t>(std::lround(VY)));
        return result;
    }

    void SDK::Camera::SetViewPort(SDK::ViewPort Vp) const {

        Driver->Write<SDK::ViewPort>(this->Address + Offsets::Camera::Viewport, Vp);
    }
}

#pragma optimize("", on)
