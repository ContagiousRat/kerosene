// Included from SkinChanger.cpp — Da Hood ReplicatedStorage.GunBeam bullet trails (@x92127).

namespace
{
    constexpr std::uintptr_t k_beam_keypoints = 0xF0;
    constexpr std::uintptr_t k_keypoint_size = 0x14;
    constexpr int k_max_keypoints = 8;

    struct beam_look_t
    {
        int count = 0;
        float time[k_max_keypoints]{};
        float rgb[k_max_keypoints][3]{};
        float emission = 0.f;
    };

    struct bullet_state_t
    {
        beam_look_t original{};
        beam_look_t ours{};
        bool written = false;
        std::string skin;
    };

    std::mutex g_bullet_mtx;
    bullet_state_t g_bullet;

    bool unit_float_beam(float v)
    {
        return std::isfinite(v) && v >= 0.f && v <= 1.f;
    }

    bool read_beam_look(std::uint64_t beam_addr, beam_look_t& out)
    {
        if (!beam_addr)
            return false;
        out = beam_look_t{};
        float previous = -1.f;
        bool closed = false;
        for (int k = 0; k < k_max_keypoints && !closed; ++k)
        {
            const std::uint64_t base = beam_addr + k_beam_keypoints + static_cast<std::uint64_t>(k) * k_keypoint_size;
            const float t = Driver->Read<float>(base);
            float c[3];
            for (int i = 0; i < 3; ++i)
                c[i] = Driver->Read<float>(base + 4 + static_cast<std::uint64_t>(i) * 4);
            if (!unit_float_beam(t) || !unit_float_beam(c[0]) || !unit_float_beam(c[1]) || !unit_float_beam(c[2]))
                return false;
            if (k == 0 ? std::fabs(t) > 1e-4f : t <= previous)
                return false;
            out.time[k] = t;
            for (int i = 0; i < 3; ++i)
                out.rgb[k][i] = c[i];
            ++out.count;
            previous = t;
            closed = std::fabs(t - 1.f) < 1e-4f;
        }
        if (!closed || out.count < 2)
            return false;
        out.emission = Driver->Read<float>(beam_addr + Offsets::Beam::LightEmission);
        return unit_float_beam(out.emission);
    }

    void write_beam_look(std::uint64_t beam_addr, const beam_look_t& look)
    {
        for (int k = 0; k < look.count; ++k)
        {
            const std::uint64_t base = beam_addr + k_beam_keypoints + static_cast<std::uint64_t>(k) * k_keypoint_size;
            for (int i = 0; i < 3; ++i)
                Driver->Write<float>(base + 4 + static_cast<std::uint64_t>(i) * 4, look.rgb[k][i]);
        }
        Driver->Write<float>(beam_addr + Offsets::Beam::LightEmission, look.emission);
    }

    bool same_beam_look(const beam_look_t& a, const beam_look_t& b)
    {
        if (a.count != b.count)
            return false;
        for (int k = 0; k < a.count; ++k)
            for (int i = 0; i < 3; ++i)
                if (std::fabs(a.rgb[k][i] - b.rgb[k][i]) > 1e-4f)
                    return false;
        return std::fabs(a.emission - b.emission) <= 1e-4f;
    }

    beam_look_t look_for_template(const beam_look_t& tmpl, const beam_look_t& skin)
    {
        beam_look_t out = tmpl;
        for (int k = 0; k < tmpl.count; ++k)
        {
            int best = 0;
            for (int j = 1; j < skin.count; ++j)
                if (std::fabs(skin.time[j] - tmpl.time[k]) < std::fabs(skin.time[best] - tmpl.time[k]))
                    best = j;
            for (int i = 0; i < 3; ++i)
                out.rgb[k][i] = skin.rgb[best][i];
        }
        out.emission = skin.emission;
        return out;
    }

    SDK::Instance dahood_replicated_storage()
    {
        if (!Globals::Datamodel.Address)
            return {};
        return Globals::Datamodel.Find_First_Child(XS("ReplicatedStorage").c_str());
    }

    SDK::Instance dahood_skin_beam(const SDK::Instance& storage, const char* skin)
    {
        SDK::Instance node = storage;
        for (const char* step : { "SkinAssets", "GunBeam" })
        {
            if (!node.Address)
                return {};
            node = node.Find_First_Child(step);
        }
        if (!node.Address || !skin || !skin[0])
            return {};

        SDK::Instance folder = node.Find_First_Child(skin);
        if (!folder.Address)
        {
            if (std::strcmp(skin, "RedDeath") == 0)
                folder = node.Find_First_Child("Red Death");
            else if (std::strcmp(skin, "GoldGlory") == 0)
                folder = node.Find_First_Child("Gold Glory");
        }
        if (!folder.Address)
            return {};
        return folder.Find_First_Child(XS("GunBeam").c_str());
    }

    void restore_bullets_locked(std::uint64_t tmpl_addr)
    {
        beam_look_t current{};
        if (g_bullet.written && tmpl_addr && read_beam_look(tmpl_addr, current) && same_beam_look(current, g_bullet.ours))
            write_beam_look(tmpl_addr, g_bullet.original);
        g_bullet.written = false;
        g_bullet.skin.clear();
    }
}

void SkinChanger::RestoreBulletBeams()
{
    try
    {
        std::lock_guard<std::mutex> lock(g_bullet_mtx);
        if (!g_bullet.written)
            return;
        const SDK::Instance storage = dahood_replicated_storage();
        const SDK::Instance tmpl = storage.Address ? storage.Find_First_Child(XS("GunBeam").c_str()) : SDK::Instance{};
        restore_bullets_locked(tmpl.Address);
    }
    catch (...)
    {
    }
}

int SkinChanger::HeldWeaponIndex() const
{
    if (!Globals::LocalPlayer.Character.Address)
        return -1;
    SDK::Instance character(Globals::LocalPlayer.Character.Address);
    for (const SDK::Instance& child : character.Children())
    {
        if (!child.Address || child.Class() != XS("Tool").c_str())
            continue;
        const std::string name = child.Name();
        for (int i = 0; i < static_cast<int>(k_weapon_names.size()); ++i)
        {
            if (name == k_weapon_names[static_cast<size_t>(i)])
            {
                return i;
            }
        }
    }
    return -1;
}

void SkinChanger::UpdateBulletBeams()
{
    if (!Globals::Settings::Skin_Changer || !Globals::Settings::Skin_Bullet_Beams)
    {
        RestoreBulletBeams();
        return;
    }

    const SDK::Instance storage = dahood_replicated_storage();
    const SDK::Instance tmpl = storage.Address ? storage.Find_First_Child(XS("GunBeam").c_str()) : SDK::Instance{};
    if (!tmpl.Address)
    {
        RestoreBulletBeams();
        return;
    }

    const int held = HeldWeaponIndex();
    const char* skin_name = nullptr;
    if (held >= 0)
    {
        const char* pick = Globals::Settings::Skin_Weapon_Name[held];
        if (pick && pick[0])
        {
            const int idx = ResolveSkinIndex(pick);
            if (idx > 0)
                skin_name = GetSkinNameAt(idx - 1);
        }
    }

    std::lock_guard<std::mutex> lock(g_bullet_mtx);
    beam_look_t current{};
    if (!read_beam_look(tmpl.Address, current))
    {
        g_bullet.written = false;
        return;
    }

    beam_look_t skin_look{};
    if (!skin_name || !skin_name[0])
    {
        restore_bullets_locked(tmpl.Address);
        return;
    }

    const SDK::Instance skin_beam = dahood_skin_beam(storage, skin_name);
    if (!skin_beam.Address || !read_beam_look(skin_beam.Address, skin_look))
    {
        restore_bullets_locked(tmpl.Address);
        return;
    }

    const beam_look_t target = look_for_template(current, skin_look);
    if (!g_bullet.written || !same_beam_look(current, g_bullet.ours))
        g_bullet.original = current;
    if (!same_beam_look(current, target))
        write_beam_look(tmpl.Address, target);
    g_bullet.ours = target;
    g_bullet.written = true;
    g_bullet.skin = skin_name;
}
