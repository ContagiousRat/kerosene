#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <Windows.h>
#include <Psapi.h>
#include <d3d11.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "imgui.h"

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Driver/Driver.h"
#include "gui.h"
#include "gui_colors.h"

class memify {
public:
    HANDLE GetHandle() const { return Driver ? Driver->Get_Handle() : nullptr; }

    uintptr_t GetBase(const char* module_name)
    {
        if (!Driver)
            return 0;
        const std::uint64_t base = Driver->GetModuleBase(module_name);
        return static_cast<uintptr_t>(base);
    }

    template <typename T>
    T Read(uintptr_t address) const
    {
        if (!Driver)
            return {};
        return Driver->Read<T>(static_cast<std::uint64_t>(address));
    }

    size_t ReadRaw(uintptr_t address, void* buffer, size_t size) const
    {
        if (!Driver || !buffer || size == 0)
            return 0;
        return Driver->ReadRaw(static_cast<std::uint64_t>(address), buffer, size);
    }

    size_t WriteRaw(uintptr_t address, const void* buffer, size_t size) const
    {
        if (!Driver || !buffer || size == 0)
            return 0;
        return Driver->WriteRaw(static_cast<std::uint64_t>(address), buffer, size);
    }

    bool is_valid_address(uintptr_t address) const
    {
        return address >= 0x10000ull && address < 0x00007FFFFFFFFFFFull;
    }
};

inline memify mem;

namespace rbx {

class rinstance {
public:
    uintptr_t self = 0;

    rinstance() = default;
    explicit rinstance(uintptr_t address) : self(address) {}
    explicit rinstance(const SDK::Instance& instance) : self(instance.Address) {}

    std::string GetName() const
    {
        if (!self)
            return {};
        return SDK::Instance(self).Name();
    }

    std::string GetClass() const
    {
        if (!self)
            return {};
        return SDK::Instance(self).Class();
    }

    std::vector<rinstance> GetChildren() const
    {
        std::vector<rinstance> out;
        if (!self)
            return out;
        for (const SDK::Instance& child : SDK::Instance(self).Children())
            out.emplace_back(child.Address);
        return out;
    }

    rinstance Parent() const
    {
        if (!self)
            return {};
        return rinstance(SDK::Instance(self).Parent().Address);
    }
};

} // namespace rbx

namespace globals {

inline rbx::rinstance datamodel{};
inline bool remote_spy_stub = false;

inline void refresh_datamodel()
{
    datamodel.self = Globals::Datamodel.Address;
}

namespace esp {
inline bool& explorer = Globals::Settings::Explorer;
inline bool& remote_spy = remote_spy_stub;
} // namespace esp

} // namespace globals

namespace charm {

inline ImU32 col32(const ImVec4& c, int alpha = -1)
{
    const int a = (alpha >= 0) ? alpha : static_cast<int>(c.w * 255.f);
    return IM_COL32(
        static_cast<int>(c.x * 255.f),
        static_cast<int>(c.y * 255.f),
        static_cast<int>(c.z * 255.f),
        a);
}

struct theme_color {
    ImU32 transform() const { return value; }
    theme_color modulate_normal(int alpha) const
    {
        theme_color out = *this;
        out.value = (value & 0x00FFFFFFu) | (static_cast<ImU32>(alpha) << 24);
        return out;
    }
    ImU32 value = IM_COL32(16, 16, 16, 255);
};

struct theme_stub {
    int window_rounding = 0;
    theme_color backround{ IM_COL32(16, 16, 16, 255) };
    theme_color outliner{ IM_COL32(34, 34, 34, 255) };
};

inline theme_stub g_theme_instance{};
inline theme_stub* g_theme = &g_theme_instance;

inline void sync_theme_from_ui()
{
    g_theme_instance.window_rounding = static_cast<int>(ui::rounding);
    g_theme_instance.backround.value = col32(ui::colors::background);
    g_theme_instance.outliner.value = col32(ui::colors::outline);
}

} // namespace charm

namespace framework {

struct font_ref {
    ImFont* get_font() const
    {
        if (font.spacegrotesk_medium[0])
            return font.spacegrotesk_medium[0];
        return ImGui::GetFont();
    }
};

struct fonts_holder {
    font_ref poppins_regular;
};

inline fonts_holder fonts_instance{};
inline fonts_holder* fonts = &fonts_instance;

} // namespace framework

namespace blur {

struct blur_stub {
    void add_blur(int, int, int, int, int, float) const {}
};

inline blur_stub g_blur;

} // namespace blur
