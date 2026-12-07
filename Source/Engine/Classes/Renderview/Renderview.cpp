#include "../../Engine.h"
#include <Globals.hxx>


#pragma optimize("", off)

namespace SDK {

    std::uint64_t Renderview::GetRenderview() {

        auto Rv1 = Driver->Read<std::uintptr_t>(Globals::Datamodel.Address + Offsets::DataModel::ToRenderView1);
        auto Rv2 = Driver->Read<std::uintptr_t>(Rv1 + Offsets::DataModel::ToRenderView2);
        auto Rv3 = Driver->Read<std::uintptr_t>(Rv2 + Offsets::DataModel::ToRenderView3);
        return Rv3;
    }

    void Renderview::InvalidateLighting() {

        // Offsets still at 0 write into RenderView base and crash the client.
        const std::uint64_t lighting_off = Offsets::RenderView::LightingValid;
        const std::uint64_t sky_off = Offsets::RenderView::SkyValid;
        if (lighting_off == 0 && sky_off == 0)
        {
            return;
        }

        const std::uint64_t rv = Globals::Renderview.GetRenderview();
        if (!rv)
        {
            return;
        }

        if (lighting_off != 0)
            Driver->Write<std::uint8_t>(rv + lighting_off, 0);
        if (sky_off != 0)
            Driver->Write<std::uint8_t>(rv + sky_off, 0);
    }

    void Renderview::ValidateSkybox() {

        const std::uint64_t lighting_off = Offsets::RenderView::LightingValid;
        const std::uint64_t sky_off = Offsets::RenderView::SkyValid;
        if (lighting_off == 0 && sky_off == 0)
        {
            return;
        }

        const std::uint64_t rv = Globals::Renderview.GetRenderview();
        if (!rv)
        {
            return;
        }
        if (lighting_off != 0)
            Driver->Write<std::uint8_t>(rv + lighting_off, 0);
        if (sky_off != 0)
            Driver->Write<std::uint8_t>(rv + sky_off, 0);
    }
}

#pragma optimize("", on)
