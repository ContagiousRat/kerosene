#include "../../Engine.h"


#pragma optimize("", off)

namespace SDK {

    SDK::Vector2 SDK::VisualEngine::Get_Dimensions() const {

        const SDK::Vector2 out = Driver->Read<SDK::Vector2>(this->Address + Offsets::VisualEngine::Dimensions);
        return out;
    }

    SDK::Matrix4 SDK::VisualEngine::Get_ViewMatrix() const {

        const SDK::Matrix4 out = Driver->Read<SDK::Matrix4>(this->Address + Offsets::VisualEngine::ViewMatrix);
        return out;
    }

    SDK::Vector2 SDK::VisualEngine::World_To_Screen(const SDK::Vector3& World)  const {

        SDK::Vector2 ScreenPosition = World_To_Screen_Unclamped(World);
        if (ScreenPosition.x < 0 || ScreenPosition.x > Get_Dimensions().x || ScreenPosition.y < 0 || ScreenPosition.y > Get_Dimensions().y)
            ScreenPosition = { -1, -1 };
        return ScreenPosition;
    }

    SDK::Vector2 SDK::VisualEngine::World_To_Screen_Unclamped(const SDK::Vector3& World)  const {

        SDK::Matrix4 ViewMatrix = Get_ViewMatrix();
        SDK::Vector2 Dimensions = Get_Dimensions();
        SDK::Vector4 Q;
        Q.x = (World.x * ViewMatrix.data[0]) + (World.y * ViewMatrix.data[1]) + (World.z * ViewMatrix.data[2]) + ViewMatrix.data[3];
        Q.y = (World.x * ViewMatrix.data[4]) + (World.y * ViewMatrix.data[5]) + (World.z * ViewMatrix.data[6]) + ViewMatrix.data[7];
        Q.z = (World.x * ViewMatrix.data[8]) + (World.y * ViewMatrix.data[9]) + (World.z * ViewMatrix.data[10]) + ViewMatrix.data[11];
        Q.w = (World.x * ViewMatrix.data[12]) + (World.y * ViewMatrix.data[13]) + (World.z * ViewMatrix.data[14]) + ViewMatrix.data[15];
        SDK::Vector2 out{ -1, -1 };
        if (Q.w >= 0.1f)
        {
            SDK::Vector3 NDC;
            NDC.x = Q.x / Q.w;
            NDC.y = Q.y / Q.w;
            NDC.z = Q.z / Q.w;
            out =
            {
                (Dimensions.x / 2 * NDC.x) + (Dimensions.x / 2),
                -(Dimensions.y / 2 * NDC.y) + (Dimensions.y / 2),
            };
        }
        return out;
    }
}

#pragma optimize("", on)
