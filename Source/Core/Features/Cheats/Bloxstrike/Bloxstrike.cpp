#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "Bloxstrike.h"

#include <Windows.h>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "features/lua/vm/InstanceCreate.h"
#include "Core/WebAuth/skStr.h"


#pragma optimize("", off)

namespace Bloxstrike
{
namespace
{
    std::atomic<std::uint64_t> s_latched_game{ 0 };
    std::atomic<bool> s_rescan{ true };
    std::atomic<int> s_cmd{ 0 }; // 1=apply, 2=reapply

    std::mutex s_mtx;
    std::vector<std::string> s_weapons;
    std::unordered_map<std::string, std::vector<std::string>> s_skins;
    std::unordered_map<std::string, std::vector<std::string>> s_wears;

    std::uint64_t s_last_model = 0;
    std::string s_last_sig;
    int s_status = 0; // 0 idle, 1 ok, 2 no model, 3 no source

    bool Ok(std::uint64_t a)
    {
        return a >= 0x10000ull && a < 0x00007FFFFFFFFFFFull;
    }

    bool Ignore_Weapon(const std::string& n)
    {
        return n == XS("HE Grenade").c_str() || n == XS("Incendiary Grenade").c_str() || n == XS("Molotov").c_str() ||
            n == XS("Smoke Grenade").c_str() || n == XS("Flashbang").c_str() || n == XS("Decoy Grenade").c_str() ||
            n == "C4" || n == XS("CT Glove").c_str() || n == XS("T Glove").c_str();
    }

    bool Is_Knife_Name(const std::string& n)
    {
        return n == XS("CT Knife").c_str() || n == XS("T Knife").c_str() || n == XS("Karambit").c_str() ||
            n == XS("Butterfly Knife").c_str() || n == XS("M9 Bayonet").c_str() || n == XS("Flip Knife").c_str() ||
            n == XS("Gut Knife").c_str();
    }

    SDK::Instance Child(const SDK::Instance& p, const std::string& name)
    {
        if (!p.Address || name.empty())
            return {};
        return p.Find_First_Child(name);
    }

    SDK::Instance ReplicatedStorage()
    {
        if (!Globals::Datamodel.Address)
            return {};
        SDK::Instance dm(Globals::Datamodel.Address);
        SDK::Instance rs = dm.Find_First_Child(XS("ReplicatedStorage").c_str());
        if (!rs.Address)
            rs = dm.Find_First_Child_Of_Class(XS("ReplicatedStorage").c_str());
        return rs;
    }

    SDK::Instance Skins_Root()
    {
        SDK::Instance rs = ReplicatedStorage();
        if (!rs.Address)
            return {};
        SDK::Instance assets = Child(rs, XS("Assets").c_str());
        if (assets.Address)
        {
            SDK::Instance skins = Child(assets, XS("Skins").c_str());
            if (skins.Address)
                return skins;
        }
        return Child(rs, XS("Skins").c_str());
    }

    SDK::Instance CurrentCamera()
    {
        // Prefer live Workspace.CurrentCamera over cached address.
        if (Globals::Workspace.Address && Driver && Driver->Get_Handle())
        {
            const std::uint64_t live = Driver->Read<std::uint64_t>(
                Globals::Workspace.Address + Offsets::Workspace::CurrentCamera);
            if (Ok(live))
                return SDK::Instance(live);
        }
        if (Globals::Camera.Address)
            return SDK::Instance(Globals::Camera.Address);
        if (!Globals::Workspace.Address)
            return {};
        SDK::Instance ws(Globals::Workspace.Address);
        SDK::Instance cam = ws.Find_First_Child_Of_Class(XS("Camera").c_str());
        if (!cam.Address)
            cam = ws.Find_First_Child(XS("Camera").c_str());
        return cam;
    }

    std::string Wear_Key(const std::string& wep, const std::string& skin)
    {
        return wep + "|" + skin;
    }

    void Scan_Locked()
    {
        s_weapons.clear();
        s_skins.clear();
        s_wears.clear();

        SDK::Instance root = Skins_Root();
        if (!root.Address)
            return;

        for (auto& wep_folder : root.Children())
        {
            if (!wep_folder.Address)
                continue;
            const std::string wep = wep_folder.Name();
            if (wep.empty() || Ignore_Weapon(wep))
                continue;

            s_weapons.push_back(wep);
            auto& skins = s_skins[wep];
            for (auto& skin_folder : wep_folder.Children())
            {
                if (!skin_folder.Address)
                    continue;
                const std::string skin = skin_folder.Name();
                if (skin.empty())
                    continue;
                skins.push_back(skin);

                SDK::Instance cam = Child(skin_folder, XS("Camera").c_str());
                auto& wears = s_wears[Wear_Key(wep, skin)];
                if (cam.Address)
                {
                    for (auto& wear : cam.Children())
                    {
                        if (!wear.Address)
                            continue;
                        const std::string wn = wear.Name();
                        if (!wn.empty())
                            wears.push_back(wn);
                    }
                }
                if (wears.empty())
                    wears.push_back(XS("Factory New").c_str());
            }
        }
    }

    void Ensure_Scan()
    {
        if (!s_rescan.exchange(false) && !s_weapons.empty())
            return;
        std::lock_guard<std::mutex> lock(s_mtx);
        Scan_Locked();
    }

    // Wear folder children are SurfaceAppearances named after parts (BloxStrike layout).
    SDK::Instance Find_Wear_Source(const std::string& wep, const std::string& skin, const std::string& wear)
    {
        SDK::Instance root = Skins_Root();
        if (!root.Address)
            return {};
        SDK::Instance wep_f = Child(root, wep);
        if (!wep_f.Address)
            return {};
        SDK::Instance skin_f = Child(wep_f, skin);
        if (!skin_f.Address)
            return {};
        SDK::Instance cam = Child(skin_f, XS("Camera").c_str());
        if (!cam.Address)
            return skin_f;
        if (!wear.empty())
        {
            SDK::Instance w = Child(cam, wear);
            if (w.Address)
                return w;
        }
        // Prefer Factory New, else first child.
        SDK::Instance fn = Child(cam, XS("Factory New").c_str());
        if (fn.Address)
            return fn;
        for (auto& c : cam.Children())
        {
            if (c.Address)
                return c;
        }
        return cam;
    }

    void CollectParts(SDK::Instance inst, std::vector<SDK::Instance>& out, int depth)
    {
        if (!inst.Address || depth < 0 || out.size() > 200)
            return;
        const std::string cls = inst.Class();
        if (cls == XS("MeshPart").c_str() || cls == XS("Part").c_str() || cls == XS("WedgePart").c_str() ||
            cls == XS("UnionOperation").c_str() || cls == XS("CornerWedgePart").c_str())
            out.push_back(inst);
        for (auto& c : inst.Children())
            CollectParts(c, out, depth - 1);
    }

    void CopyContentField(std::uint64_t dst, std::uint64_t src, std::uint64_t off)
    {
        if (!Ok(dst) || !Ok(src) || !Driver)
            return;
        // Content objects are typically 0x18–0x28; copy a safe window.
        for (std::uint64_t i = 0; i < 0x28; i += 8)
            Driver->Write<std::uint64_t>(dst + off + i, Driver->Read<std::uint64_t>(src + off + i));
    }

    void CopySurfaceAppearance(SDK::Instance src_sa, SDK::Instance dst_sa)
    {
        if (!src_sa.Address || !dst_sa.Address || !Driver)
            return;
        CopyContentField(dst_sa.Address, src_sa.Address, Offsets::SurfaceAppearance::ColorMap);
        CopyContentField(dst_sa.Address, src_sa.Address, Offsets::SurfaceAppearance::NormalMap);
        CopyContentField(dst_sa.Address, src_sa.Address, Offsets::SurfaceAppearance::MetalnessMap);
        CopyContentField(dst_sa.Address, src_sa.Address, Offsets::SurfaceAppearance::RoughnessMap);
        CopyContentField(dst_sa.Address, src_sa.Address, Offsets::SurfaceAppearance::EmissiveMaskContent);
        Driver->Write<float>(dst_sa.Address + Offsets::SurfaceAppearance::EmissiveStrength,
            Driver->Read<float>(src_sa.Address + Offsets::SurfaceAppearance::EmissiveStrength));
        Driver->Write<std::uint32_t>(dst_sa.Address + Offsets::SurfaceAppearance::AlphaMode,
            Driver->Read<std::uint32_t>(src_sa.Address + Offsets::SurfaceAppearance::AlphaMode));
        // Color / EmissiveTint
        for (std::uint64_t i = 0; i < 12; i += 4)
        {
            Driver->Write<float>(dst_sa.Address + Offsets::SurfaceAppearance::Color + i,
                Driver->Read<float>(src_sa.Address + Offsets::SurfaceAppearance::Color + i));
            Driver->Write<float>(dst_sa.Address + Offsets::SurfaceAppearance::EmissiveTint + i,
                Driver->Read<float>(src_sa.Address + Offsets::SurfaceAppearance::EmissiveTint + i));
        }
    }

    SDK::Instance Ensure_SA(SDK::Instance part)
    {
        if (!part.Address)
            return {};
        SDK::Instance sa = part.Find_First_Child_Of_Class(XS("SurfaceAppearance").c_str());
        if (sa.Address)
            return sa;
        for (auto& c : part.Children())
        {
            if (c.Class() == XS("SurfaceAppearance").c_str())
                return c;
        }

        // Create one if missing so we can paint the skin.
        std::uint64_t addr = 0;
        if (Cheat::Features::InstanceCreate::New(XS("SurfaceAppearance").c_str(), part.Address, &addr) && Ok(addr))
            return SDK::Instance(addr);
        return {};
    }

    bool Looks_Like_SA(SDK::Instance inst)
    {
        if (!inst.Address)
            return false;
        const std::string cls = inst.Class();
        return cls == XS("SurfaceAppearance").c_str();
    }

    // source = wear folder whose children are SAs named like parts.
    int Apply_Source_To_Model(SDK::Instance model, SDK::Instance source)
    {
        if (!model.Address || !source.Address)
            return 0;

        int painted = 0;
        std::vector<SDK::Instance> parts;
        CollectParts(model, parts, 14);

        // Prefer Weapon folder parts when present.
        SDK::Instance weapon_folder = Child(model, XS("Weapon").c_str());
        if (weapon_folder.Address)
        {
            parts.clear();
            CollectParts(weapon_folder, parts, 12);
            // Still include glove/arm parts on the root model.
            CollectParts(model, parts, 6);
        }

        for (auto& part : parts)
        {
            if (!part.Address)
                continue;
            const std::string name = part.Name();
            if (name.empty())
                continue;

            // BloxStrike: wearFolder[part.Name] is a SurfaceAppearance.
            SDK::Instance src_sa = Child(source, name);
            if (!Looks_Like_SA(src_sa))
            {
                // Fallback: nested under a part with the same name.
                SDK::Instance src_part = Child(source, name);
                if (src_part.Address)
                {
                    src_sa = src_part.Find_First_Child_Of_Class(XS("SurfaceAppearance").c_str());
                    if (!src_sa.Address)
                    {
                        for (auto& c : src_part.Children())
                        {
                            if (Looks_Like_SA(c))
                            {
                                src_sa = c;
                                break;
                            }
                        }
                    }
                }
            }
            if (!src_sa.Address)
                continue;

            SDK::Instance dst_sa = Ensure_SA(part);
            if (!dst_sa.Address)
                continue;

            CopySurfaceAppearance(src_sa, dst_sa);
            ++painted;

            // MeshPart texture / mesh when available.
            if (part.Class() == XS("MeshPart").c_str() && Driver)
            {
                // Some skins store MeshId/Texture on a sibling MeshPart under source.
                SDK::Instance src_mesh = Child(source, name);
                if (src_mesh.Address && src_mesh.Class() == XS("MeshPart").c_str())
                {
                    Driver->Write<std::uint64_t>(part.Address + Offsets::MeshPart::MeshId,
                        Driver->Read<std::uint64_t>(src_mesh.Address + Offsets::MeshPart::MeshId));
                    Driver->Write<std::uint64_t>(part.Address + Offsets::MeshPart::Texture,
                        Driver->Read<std::uint64_t>(src_mesh.Address + Offsets::MeshPart::Texture));
                }
            }
        }

        // Also paint Left/Right Arm glove meshes from Sports Gloves-style sources.
        for (const char* arm : { XS("Left Arm").c_str(), XS("Right Arm").c_str() })
        {
            SDK::Instance arm_inst = Child(model, arm);
            if (!arm_inst.Address)
                continue;
            SDK::Instance glove = Child(arm_inst, XS("Glove").c_str());
            if (!glove.Address)
                continue;
            SDK::Instance src_arm = Child(source, arm);
            if (!src_arm.Address)
                continue;
            SDK::Instance src_sa = src_arm.Find_First_Child_Of_Class(XS("SurfaceAppearance").c_str());
            if (!src_sa.Address && Looks_Like_SA(src_arm))
                src_sa = src_arm;
            if (!src_sa.Address)
                continue;
            SDK::Instance dst_sa = Ensure_SA(glove);
            if (!dst_sa.Address)
                continue;
            CopySurfaceAppearance(src_sa, dst_sa);
            ++painted;
        }

        return painted;
    }

    std::string Selected_Weapon()
    {
        std::lock_guard<std::mutex> lock(s_mtx);
        const int i = Globals::Settings::Bloxstrike_Weapon;
        if (i < 0 || i >= (int)s_weapons.size())
            return {};
        return s_weapons[(size_t)i];
    }

    std::string Selected_Skin(const std::string& wep)
    {
        std::lock_guard<std::mutex> lock(s_mtx);
        auto it = s_skins.find(wep);
        if (it == s_skins.end())
            return {};
        const int i = Globals::Settings::Bloxstrike_Skin;
        if (i < 0 || i >= (int)it->second.size())
            return {};
        return it->second[(size_t)i];
    }

    std::string Selected_Wear(const std::string& wep, const std::string& skin)
    {
        std::lock_guard<std::mutex> lock(s_mtx);
        auto it = s_wears.find(Wear_Key(wep, skin));
        if (it == s_wears.end() || it->second.empty())
            return XS("Factory New").c_str();
        const int i = Globals::Settings::Bloxstrike_Wear;
        if (i < 0 || i >= (int)it->second.size())
            return it->second.front();
        return it->second[(size_t)i];
    }

    std::string Lower(std::string s)
    {
        for (char& c : s)
            c = (char)std::tolower((unsigned char)c);
        return s;
    }

    bool Model_Matches(const std::string& model_name, const std::string& wep)
    {
        if (model_name == wep)
            return true;
        if (Lower(model_name) == Lower(wep))
            return true;
        if (Is_Knife_Name(wep) && (model_name == XS("CT Knife").c_str() || model_name == XS("T Knife").c_str()))
            return true;
        return false;
    }

    // Score how many source SA names exist as parts on the model.
    int Score_Model(SDK::Instance model, SDK::Instance source)
    {
        if (!model.Address || !source.Address)
            return 0;
        int score = 0;
        for (auto& sa : source.Children())
        {
            if (!Looks_Like_SA(sa))
                continue;
            const std::string n = sa.Name();
            if (n.empty())
                continue;
            if (Child(model, n).Address)
                ++score;
            else
            {
                SDK::Instance weapon_folder = Child(model, XS("Weapon").c_str());
                if (weapon_folder.Address && Child(weapon_folder, n).Address)
                    ++score;
            }
        }
        return score;
    }

    int Paint_Model(SDK::Instance model, SDK::Instance source)
    {
        int total = 0;
        // Burst a few times — viewmodel parts spawn in over a couple frames.
        for (int pass = 0; pass < 8; ++pass)
        {
            total += Apply_Source_To_Model(model, source);
            if (pass < 7)
                Sleep(20);
        }
        return total;
    }

    int Apply_Now(bool force)
    {
        Ensure_Scan();

        const std::string wep = Selected_Weapon();
        if (wep.empty())
            return 3;
        const std::string skin = Selected_Skin(wep);
        if (skin.empty())
            return 3;
        const std::string wear = Selected_Wear(wep, skin);
        const std::string sig = wep + "|" + skin + "|" + wear;

        SDK::Instance source = Find_Wear_Source(wep, skin, wear);
        if (!source.Address)
            return 3;

        SDK::Instance cam = CurrentCamera();
        if (!cam.Address)
            return 2;

        SDK::Instance matched{};
        int best_score = -1;
        for (auto& model : cam.Children())
        {
            if (!model.Address)
                continue;
            const std::string name = model.Name();
            if (Model_Matches(name, wep))
            {
                matched = model;
                best_score = 1000;
                break;
            }
            const int sc = Score_Model(model, source);
            if (sc > best_score)
            {
                best_score = sc;
                matched = model;
            }
        }

        // Fallback: also check Workspace for a held tool / viewmodel clone.
        if ((!matched.Address || best_score <= 0) && Globals::Workspace.Address)
        {
            SDK::Instance ws(Globals::Workspace.Address);
            for (auto& model : ws.Children())
            {
                if (!model.Address)
                    continue;
                if (Model_Matches(model.Name(), wep))
                {
                    matched = model;
                    best_score = 1000;
                    break;
                }
            }
        }

        if (!matched.Address || best_score <= 0)
            return 2;

        if (!force && matched.Address == s_last_model && sig == s_last_sig)
            return 1;

        const int total = Paint_Model(matched, source);
        s_last_model = matched.Address;
        s_last_sig = sig;
        return total > 0 ? 1 : 3;
    }

    void Tick()
    {
        if (!Globals::Settings::Bloxstrike_Skin_Changer)
        {
            s_last_model = 0;
            s_last_sig.clear();
            return;
        }

        const int cmd = s_cmd.exchange(0);
        if (cmd == 1 || cmd == 2)
        {
            s_status = Apply_Now(true);
            return;
        }

        // Auto-apply when a new matching viewmodel appears.
        Ensure_Scan();
        const std::string wep = Selected_Weapon();
        if (wep.empty())
            return;

        SDK::Instance cam = CurrentCamera();
        if (!cam.Address)
            return;

        for (auto& model : cam.Children())
        {
            if (!model.Address)
                continue;
            if (!Model_Matches(model.Name(), wep))
                continue;

            const std::string skin = Selected_Skin(wep);
            const std::string wear = Selected_Wear(wep, skin);
            const std::string sig = wep + "|" + skin + "|" + wear;
            if (model.Address == s_last_model && sig == s_last_sig)
                return;

            if (model.Address != s_last_model)
            {
                s_last_model = model.Address;
                s_last_sig.clear();
                return; // wait one tick for parts
            }

            s_status = Apply_Now(true);
            return;
        }
    }
}

bool IsBloxstrike()
{
    const std::uint64_t live = Globals::GameID;
    const std::uint64_t latched = s_latched_game.load(std::memory_order_relaxed);
    const bool ok = latched == kPlaceId || live == kPlaceId;
    return ok;
}

void NotifyPlace(std::uint64_t placeId)
{
    s_latched_game.store(placeId, std::memory_order_relaxed);
    if (placeId != kPlaceId)
    {
        s_last_model = 0;
        s_last_sig.clear();
        Globals::Settings::Bloxstrike_Skin_Changer = false;
    }
    else
    {
        s_rescan.store(true);
    }
}

void Get_Weapons(std::vector<std::string>& out)
{
    Ensure_Scan();
    std::lock_guard<std::mutex> lock(s_mtx);
    out = s_weapons;
}

void Get_Skins(const std::string& weapon, std::vector<std::string>& out)
{
    Ensure_Scan();
    std::lock_guard<std::mutex> lock(s_mtx);
    out.clear();
    auto it = s_skins.find(weapon);
    if (it != s_skins.end())
        out = it->second;
}

void Get_Wears(const std::string& weapon, const std::string& skin, std::vector<std::string>& out)
{
    Ensure_Scan();
    std::lock_guard<std::mutex> lock(s_mtx);
    out.clear();
    auto it = s_wears.find(Wear_Key(weapon, skin));
    if (it != s_wears.end())
        out = it->second;
    if (out.empty())
        out.push_back(XS("Factory New").c_str());
}

void Request_Rescan()
{
    s_rescan.store(true);
    s_last_model = 0;
    s_last_sig.clear();
}

void Request_Apply()
{
    s_last_model = 0;
    s_last_sig.clear();
    s_cmd.store(1);
}

void Request_Reapply()
{
    s_last_model = 0;
    s_last_sig.clear();
    s_cmd.store(2);
}

void RunService()
{
    while (true)
    {

        const std::uint64_t id = Globals::GameID;
        if (id != s_latched_game.load(std::memory_order_relaxed))
            s_latched_game.store(id, std::memory_order_relaxed);

        if (!IsBloxstrike())
        {
            Globals::Settings::Bloxstrike_Skin_Changer = false;
            s_last_model = 0;
            s_last_sig.clear();
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            continue;
        }

        try
        {
            Tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        catch (...)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }
    }
}
}

#pragma optimize("", on)
