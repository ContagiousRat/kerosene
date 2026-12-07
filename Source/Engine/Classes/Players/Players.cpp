#include "../../Engine.h"


#pragma optimize("", off)

namespace SDK {

    std::uint64_t SDK::Players::Get_UserID() const {

        std::uint64_t userId = Driver->Read<std::uint64_t>(this->Address + Offsets::Player::UserId);
        return userId;
    }

    std::uint64_t SDK::Players::Get_Team() const {

        const std::uint64_t out = Driver->Read<uint64_t>(this->Address + Offsets::Player::Team);
        return out;
    }

    SDK::Players SDK::Players::Get_Local_Player() const {

        std::uint64_t local_address = Driver->Read<std::uint64_t>(this->Address + Offsets::Player::LocalPlayer);
        return SDK::Players{ local_address };
    }

    SDK::Instance SDK::Instance::Character() const {

        SDK::Instance out;
        if (this->Address)
            out = Driver->Read<SDK::Players>(this->Address + Offsets::Player::ModelInstance);
        return out;
    }


    std::string Players::Get_DisplayName() const
    {
        std::string out = "?";
        if (this->Address)
            out = Driver->Read_String(this->Address + Offsets::Player::DisplayName);
        return out;
    }
}

#pragma optimize("", on)
