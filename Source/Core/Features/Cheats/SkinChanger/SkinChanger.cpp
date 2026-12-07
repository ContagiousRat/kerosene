
#include "SkinChanger.h"
#include "Core/WebAuth/skStr.h"
#include "Globals.hxx"
#include <chrono>
#include <cctype>
#include <cstring>
#include <mutex>
#include <string>
#include <algorithm>

namespace
{


#pragma optimize("", off)
    constexpr int k_default_skin = 0;

    std::string Normalize_Skin_Key(std::string s)
    {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
            s.erase(s.begin());
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
            s.pop_back();

        std::string out;
        out.reserve(s.size());
        for (unsigned char c : s)
        {
            if (c == ' ' || c == '_' || c == '-')
                continue;
            out.push_back(static_cast<char>(std::tolower(c)));
        }
        return out;
    }

    SDK::Instance Safe_Find_Child(SDK::Instance parent, const char* name)
    {
        if (!parent.Address || !name || !name[0])
            return {};

        const auto start = Driver->Read<std::uintptr_t>(parent.Address + Offsets::Instance::ChildrenStart);
        if (!start || start < 0x10000)
            return {};

        const auto end = Driver->Read<std::uintptr_t>(start + Offsets::Instance::ChildrenEnd);
        auto instances = Driver->Read<std::uintptr_t>(start);
        if (!instances || instances < 0x10000)
            return {};

        for (int i = 0; i < 512 && instances != end; ++i, instances += 16)
        {
            const SDK::Instance child = Driver->Read<SDK::Instance>(instances);
            if (!child.Address)
                continue;
            if (child.Name() == name)
                return child;
        }
        return {};
    }

    bool Looks_Like_Asset_String(const std::string& s)
    {
        if (s.empty() || s == XS("Unknown").c_str() || s.size() > 200)
            return false;
        auto p0 = XS("rbxassetid://");
        auto p1 = XS("http://www.roblox.com/asset/?id=");
        auto p2 = XS("https://www.roblox.com/asset/?id=");
        auto p3 = XS("https://assetdelivery.roblox.com/v1/asset/?id=");
        const bool hit = s.rfind(p0, 0) == 0 || s.rfind(p1, 0) == 0 ||
            s.rfind(p2, 0) == 0 || s.rfind(p3, 0) == 0;
        WipeString(p0);
        WipeString(p1);
        WipeString(p2);
        WipeString(p3);
        return hit;
    }

    bool Write_Asset_Id(std::uint64_t address, const std::string& numeric_id)
    {
        if (!address || numeric_id.empty())
            return false;

        const std::string full = XS("rbxassetid://") + numeric_id;

        const RbxString str = Driver->Read<RbxString>(address);
        if (str.Capacity == 0 || str.Capacity > (16ull * 1024 * 1024))
            return false;

        std::size_t usable = static_cast<std::size_t>(str.Capacity);
        if (str.Length <= 15 && str.Capacity <= 15)
            usable = 15;

        if (full.size() > usable)
            return false;

        const std::string current = Driver->Read_String(address);
        if (current == full)
            return false;

        if (!Looks_Like_Asset_String(current))
        {
            Driver->Write_String(address, full);
            return true;
        }

        Driver->Write_String(address, full);
        return true;
    }

    void Apply_Texture_To_Tools(SDK::Instance container, const std::string& weapon_name, const std::string& texture_id)
    {
        if (!container.Address || weapon_name.empty() || texture_id.empty())
            return;

        const auto start = Driver->Read<std::uintptr_t>(container.Address + Offsets::Instance::ChildrenStart);
        if (!start || start < 0x10000)
            return;

        const auto end = Driver->Read<std::uintptr_t>(start + Offsets::Instance::ChildrenEnd);
        auto instances = Driver->Read<std::uintptr_t>(start);
        if (!instances || instances < 0x10000)
            return;

        for (int i = 0; i < 256 && instances != end; ++i, instances += 16)
        {
            const SDK::Instance child = Driver->Read<SDK::Instance>(instances);
            if (!child.Address || child.Name() != weapon_name)
                continue;
            if (child.Class() != XS("Tool").c_str())
                continue;
            for (const char* part_name : { XS("Default").c_str(), XS("Handle").c_str() })
            {
                SDK::Instance part = Safe_Find_Child(child, part_name);
                if (!part.Address)
                    continue;
                Write_Asset_Id(part.Address + Offsets::MeshPart::Texture, texture_id);
            }
        }
    }
}

const std::vector<std::string> SkinChanger::k_weapon_names = {
    XS("[SilencerAR]").c_str(), XS("[SMG]").c_str(), XS("[TacticalShotgun]").c_str(), XS("[AK47]").c_str(),
    XS("[AUG]").c_str(), XS("[AR]").c_str(), XS("[Glock]").c_str(), XS("[Shotgun]").c_str(),
    XS("[Silencer]").c_str(), XS("[P90]").c_str(), XS("[Revolver]").c_str(), XS("[RPG]").c_str(),
    XS("[LMG]").c_str(), XS("[Flamethrower]").c_str(), XS("[DrumGun]").c_str(), XS("[Double-Barrel SG]").c_str(),
};

SkinChanger::SkinChanger()
{
    Initialize();
}

void SkinChanger::Initialize()
{
    InitializeSkins();
}

void SkinChanger::InitializeSkins()
{
    skins.clear();

    auto Add_Skin = [this](const std::string& name, const std::vector<weapon_texture>& textures)
    {
        if (textures.empty())
            return;
        SkinData data;
        data.skin_name = name;
        data.textures = textures;
        skins.push_back(std::move(data));
    };
    Add_Skin(XS("Hero").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Electric").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("BlueWrap").c_str(), {
        { XS("[Revolver]").c_str(), "11691558717" },
        { XS("[Double-Barrel SG]").c_str(), "11698398802" },
        { XS("[TacticalShotgun]").c_str(), "11698585498" }
    });
    Add_Skin(XS("Ruby").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Biohazard").c_str(), {
        { XS("[Revolver]").c_str(), "8174086219" },
        { XS("[Double-Barrel SG]").c_str(), "8212375936" },
        { XS("[TacticalShotgun]").c_str(), "9203513612" }
    });
    Add_Skin(XS("Inferno").c_str(), {
        { XS("[Revolver]").c_str(), "9370404463" },
        { XS("[Double-Barrel SG]").c_str(), "9401416743" },
        { XS("[TacticalShotgun]").c_str(), "9402244359" },
        { XS("[Knife]").c_str(), "9370404463" }
    });
    Add_Skin(XS("Toon").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Portal").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Valentine").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[TacticalShotgun]").c_str(), "12115525020" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Midnight").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("DHStars").c_str(), {
        { XS("[Double-Barrel SG]").c_str(), "9379871038" }
    });
    Add_Skin(XS("GoldGlory").c_str(), {
        { XS("[Revolver]").c_str(), "8173955378" },
        { XS("[Double-Barrel SG]").c_str(), "8212394280" },
        { XS("[TacticalShotgun]").c_str(), "9203647967" },
        { XS("[Knife]").c_str(), "8173955378" }
    });
    Add_Skin(XS("VideoGame").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Kitty").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Venom").c_str(), {
        { XS("[Revolver]").c_str(), "9370655779" },
        { XS("[Double-Barrel SG]").c_str(), "9401418244" },
        { XS("[TacticalShotgun]").c_str(), "9402258939" }
    });
    Add_Skin(XS("Glassy").c_str(), {
        { XS("[Revolver]").c_str(), "9381241993" },
        { XS("[Double-Barrel SG]").c_str(), "9401514811" },
        { XS("[TacticalShotgun]").c_str(), "9402335893" }
    });
    Add_Skin(XS("GPOIce").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("SnowWrap").c_str(), {
        { XS("[Revolver]").c_str(), "11698051393" },
        { XS("[Double-Barrel SG]").c_str(), "11698411164" },
        { XS("[TacticalShotgun]").c_str(), "11698590246" }
    });
    Add_Skin(XS("Cutesy").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("BattlewornYellowish").c_str(), {
        { XS("[Revolver]").c_str(), "8175111007" }
    });
    Add_Skin(XS("Xmas").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("PremiumRed").c_str(), {
        { XS("[Revolver]").c_str(), "9381169424" },
        { XS("[Double-Barrel SG]").c_str(), "9401505985" },
        { XS("[TacticalShotgun]").c_str(), "9402318974" }
    });
    Add_Skin(XS("Icey").c_str(), {
        { XS("[Revolver]").c_str(), "8174472966" },
        { XS("[Double-Barrel SG]").c_str(), "8212348203" },
        { XS("[TacticalShotgun]").c_str(), "9203412138" },
        { XS("[Knife]").c_str(), "8174472966" }
    });
    Add_Skin(XS("BattlewornLilac").c_str(), {
        { XS("[Revolver]").c_str(), "8175141275" }
    });
    Add_Skin(XS("PurpleYellowWrap").c_str(), {
        { XS("[Revolver]").c_str(), "11691734370" },
        { XS("[Double-Barrel SG]").c_str(), "11698405675" },
        { XS("[TacticalShotgun]").c_str(), "11698587778" }
    });
    Add_Skin(XS("PinkFuchsia").c_str(), {
        { XS("[Revolver]").c_str(), "9379588832" },
        { XS("[Double-Barrel SG]").c_str(), "9401454599" },
        { XS("[TacticalShotgun]").c_str(), "9402291717" }
    });
    Add_Skin(XS("Love").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("BattlewornGreen").c_str(), {
        { XS("[Revolver]").c_str(), "8174665752" },
        { XS("[Double-Barrel SG]").c_str(), "8212275962" },
        { XS("[TacticalShotgun]").c_str(), "9202807512" }
    });
    Add_Skin(XS("RGBButterfly").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Toy").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("WhiteStripes").c_str(), {
        { XS("[Revolver]").c_str(), "9378802766" },
        { XS("[Double-Barrel SG]").c_str(), "9401449568" },
        { XS("[TacticalShotgun]").c_str(), "9402283247" }
    });
    Add_Skin(XS("Fantasy").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("RedDeath").c_str(), {
        { XS("[Revolver]").c_str(), "8173928665" },
        { XS("[Double-Barrel SG]").c_str(), "8212384179" },
        { XS("[TacticalShotgun]").c_str(), "9203641766" },
        { XS("[Knife]").c_str(), "8173928665" }
    });
    Add_Skin(XS("BattlewornRed").c_str(), {
        { XS("[Revolver]").c_str(), "8175126370" },
        { XS("[TacticalShotgun]").c_str(), "9202860371" }
    });
    Add_Skin(XS("BattlewornPurple").c_str(), {
        { XS("[Revolver]").c_str(), "8174703251" },
        { XS("[Double-Barrel SG]").c_str(), "8212279414" },
        { XS("[TacticalShotgun]").c_str(), "9202833643" }
    });
    Add_Skin(XS("Flower").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Penguin").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("BlackWhite").c_str(), {
        { XS("[Revolver]").c_str(), "8174185468" },
        { XS("[Double-Barrel SG]").c_str(), "8213280304" },
        { XS("[TacticalShotgun]").c_str(), "9203220557" }
    });
    Add_Skin(XS("Cupid").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Halloween23").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("GoldenAge").c_str(), {
        { XS("[Revolver]").c_str(), "8173955378" },
        { XS("[Double-Barrel SG]").c_str(), "8212394280" },
        { XS("[Knife]").c_str(), "8173955378" }
    });
    Add_Skin(XS("Ethereal").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Doll").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Spooky").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Mystical").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("ChristmasWrap").c_str(), {
        { XS("[Revolver]").c_str(), "11691406715" },
        { XS("[Double-Barrel SG]").c_str(), "11698395299" },
        { XS("[TacticalShotgun]").c_str(), "11698582341" }
    });
    Add_Skin(XS("Candy").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("8BIT").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Soul").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Shadow").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("PremiumYellow").c_str(), {
        { XS("[Revolver]").c_str(), "9381205789" },
        { XS("[Double-Barrel SG]").c_str(), "9401510373" },
        { XS("[TacticalShotgun]").c_str(), "9402324986" }
    });
    Add_Skin(XS("Shortcake").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Arcane").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("WebHero").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Future").c_str(), {
        { XS("[Revolver]").c_str(), "8174245185" },
        { XS("[Double-Barrel SG]").c_str(), "8212323155" },
        { XS("[TacticalShotgun]").c_str(), "9203241308" }
    });
    Add_Skin(XS("Brainrot").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Tact").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Moth").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Beary").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Bubu").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Duck").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Blossom").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Crow").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Arcade").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Cat").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("JungleBlaster").c_str(), {
        { XS("[Revolver]").c_str(), "9370252940" },
        { XS("[Double-Barrel SG]").c_str(), "9401115062" },
        { XS("[TacticalShotgun]").c_str(), "9402233425" }
    });
    Add_Skin(XS("Fish").c_str(), {
        { XS("[Double-Barrel SG]").c_str(), "11982219253" }
    });
    Add_Skin(XS("RedSkull").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Luck").c_str(), {
        { XS("[Revolver]").c_str(), "12804964131" },
        { XS("[Double-Barrel SG]").c_str(), "12805836044" },
        { XS("[TacticalShotgun]").c_str(), "12806214848" },
        { XS("[Knife]").c_str(), "12804964131" }
    });
    Add_Skin(XS("Frozen").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Undead").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("RedHot").c_str(), {
        { XS("[Revolver]").c_str(), "9367918526" },
        { XS("[Double-Barrel SG]").c_str(), "9400904953" },
        { XS("[TacticalShotgun]").c_str(), "9402226585" }
    });
    Add_Skin(XS("Water").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Unicorn").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("BattlewornOrange").c_str(), {
        { XS("[Double-Barrel SG]").c_str(), "8212282697" },
        { XS("[TacticalShotgun]").c_str(), "9202877794" }
    });
    Add_Skin(XS("Matrix").c_str(), {
        { XS("[Revolver]").c_str(), "9380928144" },
        { XS("[Double-Barrel SG]").c_str(), "9401457713" },
        { XS("[TacticalShotgun]").c_str(), "9402295362" }
    });
    Add_Skin(XS("Danger").c_str(), {
        { XS("[Revolver]").c_str(), "8174602579" },
        { XS("[Double-Barrel SG]").c_str(), "8212316849" },
        { XS("[TacticalShotgun]").c_str(), "9203188586" }
    });
    Add_Skin(XS("Cartoon").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Rainbow").c_str(), {
        { XS("[Revolver]").c_str(), "12898879990" },
        { XS("[Double-Barrel SG]").c_str(), "12899533307" },
        { XS("[TacticalShotgun]").c_str(), "12899678631" },
        { XS("[Knife]").c_str(), "12898879990" }
    });
    Add_Skin(XS("Devil").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin("1984", {
        { XS("[Revolver]").c_str(), "9370759030" },
        { XS("[Double-Barrel SG]").c_str(), "9401429541" },
        { XS("[TacticalShotgun]").c_str(), "9402269596" }
    });
    Add_Skin(XS("Jellyfish").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Samurai").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Sushi").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("BattlewornPink").c_str(), {
        { XS("[Revolver]").c_str(), "8174725170" },
        { XS("[Double-Barrel SG]").c_str(), "8212290557" },
        { XS("[TacticalShotgun]").c_str(), "9202903532" }
    });
    Add_Skin(XS("Gothic").c_str(), {
        { XS("[Revolver]").c_str(), "12110413906" },
        { XS("[Double-Barrel SG]").c_str(), "12114956009" },
        { XS("[Knife]").c_str(), "12110413906" }
    });
    Add_Skin(XS("Patriot").c_str(), {
        { XS("[Revolver]").c_str(), "9381087467" },
        { XS("[Double-Barrel SG]").c_str(), "9401462565" },
        { XS("[TacticalShotgun]").c_str(), "9402301039" }
    });
    Add_Skin(XS("BattlewornSilver").c_str(), {
        { XS("[Double-Barrel SG]").c_str(), "8212286567" }
    });
    Add_Skin(XS("RedTiger").c_str(), {
        { XS("[Revolver]").c_str(), "9370881350" },
        { XS("[Double-Barrel SG]").c_str(), "9401436298" },
        { XS("[TacticalShotgun]").c_str(), "9402275753" }
    });
    Add_Skin(XS("Galaxy").c_str(), {
        { XS("[Revolver]").c_str(), "9370936730" },
        { XS("[Double-Barrel SG]").c_str(), "9401441647" },
        { XS("[TacticalShotgun]").c_str(), "9402279010" },
        { XS("[Knife]").c_str(), "9370936730" }
    });

    const char* k_pack_weapons[16] = {
        "[SilencerAR]", "[SMG]", "[TacticalShotgun]", "[AK47]", "[AUG]", "[AR]", "[Glock]", "[Shotgun]",
        "[Silencer]", "[P90]", "[Revolver]", "[RPG]", "[LMG]", "[Flamethrower]", "[DrumGun]", "[Double-Barrel SG]"
    };
    auto merge_sixteen = [&](const char* skin_name, const char* ids[16]) {
        for (auto& skin : skins)
        {
            if (skin.skin_name != skin_name)
                continue;
            for (int i = 0; i < 16; ++i)
            {
                const std::string w = k_pack_weapons[i];
                bool have = false;
                for (auto& wt : skin.textures)
                {
                    if (wt.weapon_name == w)
                    {
                        wt.texture_id = ids[i];
                        have = true;
                        break;
                    }
                }
                if (!have)
                    skin.textures.push_back({ w, ids[i] });
            }
            return;
        }
    };
    {
        const char* galaxy[16] = {
            "9402007158", "9387614760", "9402279010", "9402132929", "9401832956", "9402007158", "9401709916", "9387933478",
            "9401709916", "9399887933", "9370936730", "9399842353", "9400170566", "9400558000", "9381577172", "9401441647"
        };
        const char* inferno[16] = {
            "9401972413", "9387593777", "9402244359", "9402094255", "9401802930", "9401972413", "9401670081", "9387831940",
            "9401670081", "9399878713", "9370404463", "9399831924", "9400160302", "9400503673", "9381496666", "9401416743"
        };
        const char* matrix[16] = {
            "9402023983", "9387681455", "9402295362", "9402147406", "9401855319", "9402023983", "9401727978", "9387945198",
            "9401727978", "9399894480", "9380928144", "9399850204", "9400178599", "9400582867", "9381601709", "9401457713"
        };
        const char* reddeath[16] = {
            "8213168054", "8199875638", "9203641766", "8213572965", "8212802637", "8213168054", "8212637463", "8200647420",
            "8212637463", "8205381104", "8173928665", "8201055935", "8205713344", "8206707126", "8186385983", "8212384179"
        };
        const char* goldglory[16] = {
            "8213175568", "8199883519", "9203647967", "8213606202", "8212809463", "8213175568", "8212667115", "8200657428",
            "8212667115", "8205397990", "8173955378", "8201059812", "8205719479", "8208010648", "8186168230", "8212394280"
        };
        merge_sixteen("Galaxy", galaxy);
        merge_sixteen("Inferno", inferno);
        merge_sixteen("Matrix", matrix);
        merge_sixteen("RedDeath", reddeath);
        merge_sixteen("GoldGlory", goldglory);
    }

}

#include "SkinChangerBeam.inl"

const std::string& SkinChanger::GetWeaponName(int weapon_index) const
{
    if (weapon_index >= 0 && weapon_index < static_cast<int>(k_weapon_names.size()))
        return k_weapon_names[weapon_index];

    static const std::string empty;
    return empty;
}

int SkinChanger::ResolveSkinIndex(const std::string& skin_name) const
{
    int out = k_default_skin;
    const std::string key = Normalize_Skin_Key(skin_name);
    if (!key.empty() && key != XS("default").c_str() && key != XS("none").c_str())
    {
        // Exact normalized match only — no fuzzy/partial so wrong skins never apply.
        for (int i = 0; i < static_cast<int>(skins.size()); ++i)
        {
            if (Normalize_Skin_Key(skins[i].skin_name) == key)
            {
                out = i + 1;
                break;
            }
        }
    }
    return out;
}

namespace {
    bool Is_Placeholder_Texture(const std::string& id)
    {
        // Shared stub IDs reused across unfinished skins — applying them looks like "wrong skin".
        return id.empty()
            || id == "12110413906"
            || id == "12114956009";
    }
}

std::vector<std::string> SkinChanger::GetSkinNamesForWeapon(const std::string& weapon_name) const
{
    std::vector<std::string> names;
    std::vector<std::string> seen_ids;
    names.reserve(skins.size());
    for (const auto& skin : skins)
    {
        for (const auto& wt : skin.textures)
        {
            if (wt.weapon_name != weapon_name)
                continue;
            if (Is_Placeholder_Texture(wt.texture_id))
                break;
            bool dup = false;
            for (const auto& id : seen_ids)
            {
                if (id == wt.texture_id)
                {
                    dup = true;
                    break;
                }
            }
            if (dup)
                break;
            seen_ids.push_back(wt.texture_id);
            names.push_back(skin.skin_name);
            break;
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

int SkinChanger::GetSkinCount() const
{
    return static_cast<int>(skins.size());
}

const char* SkinChanger::GetSkinNameAt(int index) const
{
    if (index < 0 || index >= static_cast<int>(skins.size()))
        return "";
    return skins[static_cast<size_t>(index)].skin_name.c_str();
}

std::string SkinChanger::GetTextureId(const std::string& weapon_name, int skin_index) const
{
    std::string out;
    if (skin_index > k_default_skin && skin_index <= static_cast<int>(skins.size()))
    {
        const SkinData& skin = skins[skin_index - 1];
        for (const auto& wt : skin.textures)
        {
            if (wt.weapon_name == weapon_name)
            {
                out = wt.texture_id;
                break;
            }
        }
    }
    return out;
}

std::string SkinChanger::GetTextureIdByName(const std::string& weapon_name, const std::string& skin_name) const
{
    std::string out = GetTextureId(weapon_name, ResolveSkinIndex(skin_name));
    return out;
}

    SDK::Instance SkinChanger::GetCharacter()
    {
        if (Globals::LocalPlayer.Character.Address)
        {
            character = Globals::LocalPlayer.Character;
            return character;
        }

        SDK::Players Local = Globals::Players.Get_Local_Player();
        if (!Local.Address)
        {
            character = SDK::Instance();
            return character;
        }

        character = Local.Character();
        return character;
    }

SDK::Instance SkinChanger::FindWeaponInCharacter(const std::string& weapon_name)
{
    SDK::Instance out;
    if (character.Address)
        out = Safe_Find_Child(character, weapon_name.c_str());
    return out;
}

    SDK::Instance SkinChanger::GetBackpack()
    {
        SDK::Players Local = Globals::Players.Get_Local_Player();
        if (!Local.Address)
        {
            backpack = SDK::Instance();
            return backpack;
        }

        backpack = Safe_Find_Child(Local, XS("Backpack").c_str());
        return backpack;
    }

    SDK::Instance SkinChanger::GetStarterGear()
    {
        SDK::Players Local = Globals::Players.Get_Local_Player();
        if (!Local.Address)
        {
            starter_gear = SDK::Instance();
            return starter_gear;
        }

        starter_gear = Safe_Find_Child(Local, XS("StarterGear").c_str());
        return starter_gear;
    }

SDK::Instance SkinChanger::FindWeaponInBackpack(const std::string& weapon_name)
{
    SDK::Instance out;
    if (backpack.Address)
        out = Safe_Find_Child(backpack, weapon_name.c_str());
    return out;
}

SDK::Instance SkinChanger::FindWeaponInStarterGear(const std::string& weapon_name)
{
    SDK::Instance out;
    if (starter_gear.Address)
        out = Safe_Find_Child(starter_gear, weapon_name.c_str());
    return out;
}

void SkinChanger::SetWeaponTexture(SDK::Instance weapon, const std::string& texture_id)
{
    if (weapon.Address && !texture_id.empty())
    {
        for (const char* name : { XS("Default").c_str(), XS("Handle").c_str() })
        {
            SDK::Instance part = Safe_Find_Child(weapon, name);
            if (!part.Address)
                continue;
            Write_Asset_Id(part.Address + Offsets::MeshPart::Texture, texture_id);
        }
    }
}

void SkinChanger::ApplyWeapon(const std::string& weapon_name, int skin_index)
{
    if (skin_index > k_default_skin && skin_index <= static_cast<int>(skins.size()))
    {
        const std::string texture_id = GetTextureId(weapon_name, skin_index);
        if (!texture_id.empty() && Globals::Datamodel.Address)
        {
            GetCharacter();
            Apply_Texture_To_Tools(character, weapon_name, texture_id);
            GetBackpack();
            Apply_Texture_To_Tools(backpack, weapon_name, texture_id);
            GetStarterGear();
            Apply_Texture_To_Tools(starter_gear, weapon_name, texture_id);
        }
    }
}

void SkinChanger::ApplyWeaponByName(const std::string& weapon_name, const std::string& skin_name)
{
    ApplyWeapon(weapon_name, ResolveSkinIndex(skin_name));
}

void SkinChanger::RequestApply(const char* weapon_name, const char* skin_name)
{
    if (!weapon_name || !weapon_name[0] || !skin_name || !skin_name[0])
        return;
    if (std::strcmp(weapon_name, XS("[Knife]").c_str()) == 0)
        return;
    if (pending_count_ >= 8)
        return;

    const int i = pending_count_++;
    strncpy_s(pending_weapon_[i], weapon_name, _TRUNCATE);
    strncpy_s(pending_skin_[i], skin_name, _TRUNCATE);
    pending_slot_[i] = true;
}

namespace
{
    void Apply_One_Pending(const char* weapon, const char* skin)
    {
        g_SkinChanger.ApplyWeaponByName(weapon, skin);
    }

    void Safe_Apply_One(const char* weapon, const char* skin)
    {
        try
        {
            Apply_One_Pending(weapon, skin);
        }
        catch (...)
        {
        }
    }
}

void SkinChanger::Update()
{
    
    if (pending_count_ > 0)
    {
        const int n = pending_count_;
        pending_count_ = 0;

        for (int i = 0; i < n; ++i)
        {
            if (!pending_slot_[i])
                continue;
            pending_slot_[i] = false;
            Safe_Apply_One(pending_weapon_[i], pending_skin_[i]);
        }
    }

    if (!Globals::Settings::Skin_Changer)
    {
        last_character_ = 0;
        RestoreBulletBeams();
        return;
    }

    GetCharacter();
    const std::uint64_t char_addr = character.Address;
    const bool respawned = char_addr && char_addr != last_character_;
    if (char_addr)
        last_character_ = char_addr;
    else if (!char_addr)
        last_character_ = 0; 

    
    static auto last_reapply = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    const auto interval = respawned
        ? std::chrono::milliseconds(0)
        : std::chrono::milliseconds(750);
    if (!respawned && now - last_reapply < interval)
        return;
    last_reapply = now;

    for (int i = 0; i < static_cast<int>(k_weapon_names.size()); ++i)
    {
        const char* typed = Globals::Settings::Skin_Weapon_Name[i];
        if (!typed || !typed[0])
            continue;
        Safe_Apply_One(k_weapon_names[i].c_str(), typed);
    }

    UpdateBulletBeams();
}

#pragma optimize("", on)
