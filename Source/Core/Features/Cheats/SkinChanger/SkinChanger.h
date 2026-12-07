#pragma once

#include <string>
#include <vector>

#include "Engine/Engine.h"

class SkinChanger
{
public:
    static constexpr int k_dahood_weapon_slots = 16;
    SkinChanger();
    ~SkinChanger() = default;

    void Initialize();
    void InitializeSkins();

    const std::string& GetWeaponName(int weapon_index) const;
    int ResolveSkinIndex(const std::string& skin_name) const;
    std::string GetTextureId(const std::string& weapon_name, int skin_index) const;
    std::string GetTextureIdByName(const std::string& weapon_name, const std::string& skin_name) const;

    // Unique non-placeholder skins available for a given weapon (for UI dropdowns).
    std::vector<std::string> GetSkinNamesForWeapon(const std::string& weapon_name) const;
    int GetSkinCount() const;
    const char* GetSkinNameAt(int index) const;

    SDK::Instance GetCharacter();
    SDK::Instance FindWeaponInCharacter(const std::string& weapon_name);

    SDK::Instance GetBackpack();
    SDK::Instance GetStarterGear();
    SDK::Instance FindWeaponInBackpack(const std::string& weapon_name);
    SDK::Instance FindWeaponInStarterGear(const std::string& weapon_name);

    void SetWeaponTexture(SDK::Instance weapon, const std::string& texture_id);
    void ApplyWeapon(const std::string& weapon_name, int skin_index);
    void ApplyWeaponByName(const std::string& weapon_name, const std::string& skin_name);
    
    void RequestApply(const char* weapon_name, const char* skin_name);
    void Update();
    void UpdateBulletBeams();
    void RestoreBulletBeams();
    int HeldWeaponIndex() const;

private:
    char pending_weapon_[8][48]{};
    char pending_skin_[8][64]{};
    bool pending_slot_[8]{};
    int pending_count_ = 0;
    std::uint64_t last_character_ = 0;

    struct weapon_texture
    {
        std::string weapon_name;
        std::string texture_id;
    };

    struct SkinData
    {
        std::string skin_name;
        std::vector<weapon_texture> textures;
    };

    std::vector<SkinData> skins;

    static const std::vector<std::string> k_weapon_names;

    SDK::Instance character;
    SDK::Instance backpack;
    SDK::Instance starter_gear;
};

inline SkinChanger g_SkinChanger;
