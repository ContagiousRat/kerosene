#include "../../Engine.h"


#pragma optimize("", off)

namespace SDK {

    std::uint64_t SDK::Datamodel::Get_PlaceID() const {

        const std::uint64_t out = Driver->Read<uint64_t>(this->Address + Offsets::DataModel::PlaceId);
        return out;
    }

    std::uint64_t SDK::Datamodel::Get_GameID() const {

        const std::uint64_t out = Driver->Read<uint64_t>(this->Address + Offsets::DataModel::GameId);
        return out;
    }

    std::uint64_t SDK::Datamodel::Get_CreatorID() const {

        const std::uint64_t out = Driver->Read<uint64_t>(this->Address + Offsets::DataModel::CreatorId);
        return out;
    }

    std::uint64_t SDK::Datamodel::Get_ServerIP() const {

        const std::uint64_t out = Driver->Read<uint64_t>(this->Address + Offsets::DataModel::ServerIP);
        return out;
    }
}

#pragma optimize("", on)
