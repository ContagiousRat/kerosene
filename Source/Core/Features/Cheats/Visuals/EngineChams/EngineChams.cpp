#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "EngineChams.h"
#include "EngineChamsRva.h"

#include "Driver/Driver.h"
#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"

#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#pragma optimize("", off)

namespace EngineChams
{
namespace
{

namespace MaterialLayer
{
    inline const auto& FillModeByte = Offsets::FastClusterMaterial::FillModeByte;
    inline const auto& MatFlags = Offsets::FastClusterMaterial::MatFlags;
    inline const auto& Param = Offsets::FastClusterMaterial::Param;
    inline const auto& Flags2 = Offsets::FastClusterMaterial::Flags2;
    inline const auto& ColorData = Offsets::FastClusterMaterial::ColorData;
    inline const auto& Stride = Offsets::FastClusterTechnique::Stride;
}

namespace TechniqueArray
{
    inline const auto& BeginOffset = Offsets::FastClusterTechnique::Begin;
    inline const auto& EndOffset = Offsets::FastClusterTechnique::End;
}

struct LayerBackup
{
    uint8_t fillmode;
    uint32_t matflags;
    uint32_t param;
    uint32_t flags2;
    uint32_t color;
};

struct EntityBackup
{
    uint32_t render_queue_id;
};

std::unordered_map<uintptr_t, LayerBackup> g_backups;
std::unordered_map<uintptr_t, EntityBackup> g_entity_backups;
std::unordered_map<uintptr_t, std::vector<uintptr_t>> g_entity_layers;
std::unordered_set<uintptr_t> g_known_entities;
std::unordered_set<uintptr_t> g_weapon_arm_entities;
std::mutex g_mtx;

std::uintptr_t g_last_base = 0;
std::uint32_t g_last_pid = 0;
std::uintptr_t g_cache_base = 0;
std::uint32_t g_cache_pid = 0;

constexpr std::size_t kMaxLayersPerEntity = 256;
constexpr std::size_t kMaxKnownEntities = 8192;

std::atomic<bool> g_stop{ false };
std::atomic<bool> g_started{ false };
std::atomic<bool> g_stopped{ false };

bool is_valid_ptr(uintptr_t ptr)
{
    return ptr >= 0x10000 && ptr < 0x7FFFFFFEFFFFull;
}

bool is_attached()
{
    if (!Driver || !Driver->Get_Handle())
        return false;
    return Driver->Get_Module() != 0;
}

bool is_valid_technique_array(uintptr_t entity);
bool class_engine_chams_enabled();

void restore_entity_locked(uintptr_t entity)
{
    const bool live = is_valid_technique_array(entity);

    auto layers_it = g_entity_layers.find(entity);
    if (layers_it != g_entity_layers.end())
    {
        if (live)
        {
            for (uintptr_t layer : layers_it->second)
            {
                if (!is_valid_ptr(layer))
                    continue;
                auto backup_it = g_backups.find(layer);
                if (backup_it == g_backups.end())
                    continue;

                const auto& b = backup_it->second;
                Driver->Write<uint8_t>(layer + MaterialLayer::FillModeByte, b.fillmode);
                Driver->Write<uint32_t>(layer + MaterialLayer::MatFlags, b.matflags);
                Driver->Write<uint32_t>(layer + MaterialLayer::Param, b.param);
                Driver->Write<uint32_t>(layer + MaterialLayer::Flags2, b.flags2);
                Driver->Write<uint32_t>(layer + MaterialLayer::ColorData, b.color);
                g_backups.erase(backup_it);
            }
        }
        else
        {
            for (uintptr_t layer : layers_it->second)
                g_backups.erase(layer);
        }
        g_entity_layers.erase(layers_it);
    }

    auto entity_backup_it = g_entity_backups.find(entity);
    if (entity_backup_it != g_entity_backups.end())
    {
        if (live && is_valid_ptr(entity))
        {
            Driver->Write<uint32_t>(entity + Offsets::FastClusterEntity::RenderQueueId,
                                    entity_backup_it->second.render_queue_id);
        }
        g_entity_backups.erase(entity_backup_it);
    }

    g_known_entities.erase(entity);
}

bool is_valid_technique_array(uintptr_t entity)
{
    if (!is_valid_ptr(entity))
        return false;
    if (!is_attached())
        return false;

    const uintptr_t mod_base = Driver->Get_Module();
    if (!mod_base)
        return false;

    uintptr_t base_address = mod_base;

    const uintptr_t vtable_va1 = base_address + Offsets::FastClusterEntity::VTableRva;
    const uintptr_t vtable_va2 = base_address + RVA::FastClusterEntity::VTableRva;
    const uintptr_t vtable_va3 = base_address + RVA::Chams::Confirmed::RenderEntityVTable;
    const uintptr_t vtable_va4 = base_address + Offsets::FastCluster::MeshEntityVTableRva;
    const uintptr_t vtable_va5 = base_address + RVA::Chams::Confirmed::FastClusterEntityVTable;
    const uintptr_t vtable_va6 = base_address + Offsets::FastClusterEntity::MeshVTableRva;

    const uintptr_t vt = Driver->Read<uintptr_t>(entity);
    if (vt != vtable_va1 && vt != vtable_va2 && vt != vtable_va3 && vt != vtable_va4 && vt != vtable_va5
        && vt != vtable_va6)
        return false;

    const uintptr_t arr = Driver->Read<uintptr_t>(entity + Offsets::FastClusterEntity::TechniqueArrayPtr);
    if (!is_valid_ptr(arr))
        return false;

    const uintptr_t begin = Driver->Read<uintptr_t>(arr + TechniqueArray::BeginOffset);
    const uintptr_t end = Driver->Read<uintptr_t>(arr + TechniqueArray::EndOffset);
    if (!is_valid_ptr(begin) || !is_valid_ptr(end) || end <= begin)
        return false;

    const size_t bytes = end - begin;
    if (bytes > 64 * 1024)
        return false;

    const size_t count = bytes / MaterialLayer::Stride;
    if (count == 0 || count > kMaxLayersPerEntity)
        return false;

    return true;
}

bool is_valid_cluster_vt(uintptr_t vt, uintptr_t base)
{
    return vt == base + Offsets::FastCluster::VTableRva
        || vt == base + Offsets::FastCluster::VTableRvaSub
        || vt == base + Offsets::FastCluster::VTableRvaAlt
        || vt == base + Offsets::FastCluster::VTableRvaSubAlt;
}

bool is_valid_cluster_binding_vt(uintptr_t vt, uintptr_t base)
{
    return vt == base + Offsets::FastClusterBinding::VTableRva;
}

uintptr_t resolve_cluster(uintptr_t node, uintptr_t base)
{
    if (!is_valid_ptr(node))
        return 0;
    uintptr_t vt = Driver->Read<uintptr_t>(node);
    if (!is_valid_ptr(vt))
        return 0;
    if (is_valid_cluster_vt(vt, base))
        return node;
    if (is_valid_cluster_binding_vt(vt, base))
    {
        uintptr_t owner = Driver->Read<uintptr_t>(node + Offsets::FastClusterBinding::Owner);
        if (is_valid_ptr(owner))
        {
            uintptr_t owner_vt = Driver->Read<uintptr_t>(owner);
            if (is_valid_cluster_vt(owner_vt, base))
                return owner;
        }
        for (int off = 0; off <= 0x200; off += 8)
        {
            uintptr_t p = Driver->Read<uintptr_t>(node + off);
            if (!is_valid_ptr(p))
                continue;
            uintptr_t p_vt = Driver->Read<uintptr_t>(p);
            if (is_valid_cluster_vt(p_vt, base))
                return p;
        }
    }
    return 0;
}

void collect_cluster_entities(uintptr_t cluster, uintptr_t base, std::unordered_set<uintptr_t>& out)
{
    if (!is_valid_ptr(cluster))
        return;
    for (int off = 0; off <= 0x3F0; off += 8)
    {
        uintptr_t b = Driver->Read<uintptr_t>(cluster + off);
        uintptr_t e = Driver->Read<uintptr_t>(cluster + off + 8);
        if (!is_valid_ptr(b) || !is_valid_ptr(e) || e <= b || ((e - b) & 7))
            continue;
        size_t count = (e - b) / 8;
        if (count < 1 || count > 4096)
            continue;

        bool found = false;
        const size_t check_n = (std::min)(count, static_cast<size_t>(8));
        for (size_t k = 0; k < check_n; ++k)
        {
            uintptr_t ent = Driver->Read<uintptr_t>(b + k * 8);
            if (!is_valid_ptr(ent))
                continue;
            uintptr_t vt = Driver->Read<uintptr_t>(ent);
            if (vt == base + Offsets::FastClusterEntity::VTableRva
                || vt == base + RVA::FastClusterEntity::VTableRva
                || vt == base + Offsets::FastCluster::MeshEntityVTableRva
                || vt == base + Offsets::FastClusterEntity::MeshVTableRva
                || vt == base + RVA::Chams::Confirmed::RenderEntityVTable
                || vt == base + RVA::Chams::Confirmed::FastClusterEntityVTable)
            {
                found = true;
                break;
            }
        }
        if (found)
        {
            for (size_t i = 0; i < count; ++i)
            {
                uintptr_t ent = Driver->Read<uintptr_t>(b + i * 8);
                if (is_valid_technique_array(ent))
                    out.insert(ent);
            }
            break;
        }
    }
}

bool is_part_class(const std::string& cls)
{
    return cls == "Part" || cls == "MeshPart" || cls == "UnionOperation"
        || cls == "CornerWedgePart" || cls == "WedgePart";
}

void scan_instance_parts(uintptr_t inst_addr, std::vector<uintptr_t>& out_parts, int depth)
{
    if (!is_valid_ptr(inst_addr) || depth > 4)
        return;
    SDK::Instance inst(inst_addr);
    for (const SDK::Instance& child : inst.Children())
    {
        if (!child.Address)
            continue;
        const std::string cls = child.Class();
        if (is_part_class(cls))
            out_parts.push_back(child.Address);
        if (cls == "Model" || cls == "Folder" || cls == "Tool" || cls == "Accessory")
            scan_instance_parts(child.Address, out_parts, depth + 1);
    }
}

void collect_weapon_arm_parts(std::vector<uintptr_t>& out_parts)
{
    if (!is_attached() || !Globals::Datamodel.Address)
        return;

    uintptr_t local_char = Globals::LocalPlayer.Character.Address;

    const auto is_part_name_arm = [](const std::string& name) {
        return name == "LeftUpperArm" || name == "LeftLowerArm" || name == "LeftHand" || name == "Left Arm"
            || name == "RightUpperArm" || name == "RightLowerArm" || name == "RightHand" || name == "Right Arm"
            || name == "LeftArm" || name == "RightArm" || name == "Arms" || name == "Arm";
    };

    if (is_valid_ptr(local_char))
    {
        SDK::Instance char_inst(local_char);
        for (const SDK::Instance& ch : char_inst.Children())
        {
            if (!ch.Address)
                continue;
            const std::string name = ch.Name();
            const std::string cls = ch.Class();
            if (is_part_name_arm(name))
                out_parts.push_back(ch.Address);
            if (cls == "Tool" || name.find("Weapon") != std::string::npos || name.find("Gun") != std::string::npos)
                scan_instance_parts(ch.Address, out_parts, 1);
        }
    }

    SDK::Instance ws = Globals::Workspace;
    if (!ws.Address)
    {
        ws = Globals::Datamodel.Find_First_Child_Of_Class("Workspace");
        if (!ws.Address)
            ws = Globals::Datamodel.Find_First_Child("Workspace");
    }
    if (!ws.Address)
        return;

    SDK::Instance vm_folder = ws.Find_First_Child("ViewModels");
    if (!vm_folder.Address)
        vm_folder = ws.Find_First_Child("Viewmodels");
    if (vm_folder.Address)
        scan_instance_parts(vm_folder.Address, out_parts, 1);

    SDK::Instance camera = ws.Find_First_Child_Of_Class("Camera");
    if (!camera.Address)
        camera = ws.Find_First_Child("Camera");
    if (camera.Address)
    {
        for (const SDK::Instance& ch : camera.Children())
        {
            if (!ch.Address)
                continue;
            const std::string name = ch.Name();
            const std::string cls = ch.Class();
            if (cls == "Model" || cls == "Folder" || cls == "Tool"
                || name.find("View") != std::string::npos || name.find("Arm") != std::string::npos
                || name.find("Weapon") != std::string::npos || name.find("Gun") != std::string::npos)
            {
                scan_instance_parts(ch.Address, out_parts, 1);
            }
        }
    }
}

static void push_part_addr(std::vector<uintptr_t>& parts, uintptr_t address)
{
    if (is_valid_ptr(address))
        parts.push_back(address);
}

void collect_player_chams_parts(std::vector<uintptr_t>& out_parts)
{
    if (!is_attached())
        return;
    const auto players = Globals::Player_Cache.get();
    if (!players)
        return;
    out_parts.reserve(out_parts.size() + players->size() * 32u);
    for (const SDK::Player& player : *players)
    {
        for (const SDK::CachedPrimitive& slot : player.Cached_Prims)
            push_part_addr(out_parts, slot.Address);
        push_part_addr(out_parts, player.Head.Address);
        push_part_addr(out_parts, player.HumanoidRootPart.Address);
        push_part_addr(out_parts, player.Torso.Address);
        push_part_addr(out_parts, player.UpperTorso.Address);
        push_part_addr(out_parts, player.LowerTorso.Address);
        push_part_addr(out_parts, player.LeftArm.Address);
        push_part_addr(out_parts, player.RightArm.Address);
        push_part_addr(out_parts, player.LeftLeg.Address);
        push_part_addr(out_parts, player.RightLeg.Address);
        push_part_addr(out_parts, player.LeftHand.Address);
        push_part_addr(out_parts, player.RightHand.Address);
        push_part_addr(out_parts, player.LeftLowerArm.Address);
        push_part_addr(out_parts, player.RightLowerArm.Address);
        push_part_addr(out_parts, player.LeftUpperArm.Address);
        push_part_addr(out_parts, player.RightUpperArm.Address);
        push_part_addr(out_parts, player.LeftFoot.Address);
        push_part_addr(out_parts, player.RightFoot.Address);
        push_part_addr(out_parts, player.LeftUpperLeg.Address);
        push_part_addr(out_parts, player.RightUpperLeg.Address);
        push_part_addr(out_parts, player.LeftLowerLeg.Address);
        push_part_addr(out_parts, player.RightLowerLeg.Address);
        for (const SDK::Instance& bone : player.Bones)
            push_part_addr(out_parts, bone.Address);
    }
}

void update_player_entities(uintptr_t base_address)
{
    std::vector<uintptr_t> parts;
    collect_player_chams_parts(parts);
    std::unordered_set<uintptr_t> new_entities;
    std::unordered_set<uintptr_t> seen_nodes;

    for (uintptr_t part : parts)
    {
        if (!is_valid_ptr(part))
            continue;
        uintptr_t node = Driver->Read<uintptr_t>(part + Offsets::BasePart::ClusterNode);
        if (!is_valid_ptr(node) || !seen_nodes.insert(node).second)
            continue;
        uintptr_t cluster = resolve_cluster(node, base_address);
        if (!is_valid_ptr(cluster))
            continue;
        collect_cluster_entities(cluster, base_address, new_entities);
    }

    if (new_entities.empty())
        return;

    std::lock_guard<std::mutex> lk(g_mtx);
    for (uintptr_t e : new_entities)
    {
        if (g_known_entities.size() >= kMaxKnownEntities)
            break;
        if (is_valid_technique_array(e))
            g_known_entities.insert(e);
    }
}

void update_weapon_arm_entities(uintptr_t base_address)
{
    std::vector<uintptr_t> parts;
    collect_weapon_arm_parts(parts);
    std::unordered_set<uintptr_t> new_entities;
    std::unordered_set<uintptr_t> seen_nodes;

    for (uintptr_t part : parts)
    {
        if (!is_valid_ptr(part))
            continue;
        uintptr_t node = Driver->Read<uintptr_t>(part + Offsets::BasePart::ClusterNode);
        if (!is_valid_ptr(node) || !seen_nodes.insert(node).second)
            continue;
        uintptr_t cluster = resolve_cluster(node, base_address);
        if (!is_valid_ptr(cluster))
            continue;
        collect_cluster_entities(cluster, base_address, new_entities);
    }

    std::lock_guard<std::mutex> lk(g_mtx);
    if (!Globals::Visuals::Engine_Chams_Weapons)
    {
        for (uintptr_t e : g_weapon_arm_entities)
            restore_entity_locked(e);
        g_weapon_arm_entities.clear();
    }
    else
    {
        for (auto it = g_weapon_arm_entities.begin(); it != g_weapon_arm_entities.end();)
        {
            if (!new_entities.count(*it))
            {
                restore_entity_locked(*it);
                it = g_weapon_arm_entities.erase(it);
            }
            else
            {
                ++it;
            }
        }
        for (uintptr_t e : new_entities)
        {
            g_weapon_arm_entities.insert(e);
            g_known_entities.insert(e);
        }
    }
}

void material_set(uintptr_t entity, bool is_weapon_or_arm = false)
{
    if (!is_valid_technique_array(entity))
        return;
    if (is_weapon_or_arm)
    {
        if (!Globals::Visuals::Engine_Chams_Weapons)
            return;
    }
    else if (!Globals::Visuals::Engine_Chams && !class_engine_chams_enabled())
    {
        return;
    }

    {
        std::lock_guard<std::mutex> lk(g_mtx);
        if (!g_entity_backups.count(entity))
        {
            EntityBackup b{};
            b.render_queue_id = Driver->Read<uint32_t>(entity + Offsets::FastClusterEntity::RenderQueueId);
            g_entity_backups[entity] = b;
            if (!g_cache_base)
            {
                g_cache_base = Driver->Get_Module();
                g_cache_pid = Driver->Get_Process();
            }
        }
    }

    const int style = is_weapon_or_arm ? Globals::Visuals::Engine_Chams_Weapons_Style
                                       : Globals::Visuals::Engine_Chams_Style;
    const int mode = is_weapon_or_arm ? Globals::Visuals::Engine_Chams_Weapons_Mode
                                      : Globals::Visuals::Engine_Chams_Mode;
    const float* col = is_weapon_or_arm
        ? Globals::Visuals::Colors::Engine_Chams_Weapons
        : Globals::Visuals::Colors::Engine_Chams;

    auto pack_color = [](const float* c) -> uint32_t
    {
        auto b = [](float x) -> uint32_t
        {
            const int v = (int)(x * 255.f + 0.5f);
            return (uint32_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
        };
        return b(c[0]) | (b(c[1]) << 8) | (b(c[2]) << 16) | (b(c[3]) << 24);
    };
    const uint32_t packed_color = pack_color(col ? col : Globals::Visuals::Colors::Engine_Chams);

    uint32_t queue_id = 10;
    if (mode == 0)
        queue_id = 10;
    else if (mode == 1)
        queue_id = 14;
    else if (mode == 2)
        queue_id = 13;
    else
        queue_id = static_cast<uint32_t>(Globals::Visuals::Engine_Chams_Queue_Id);

    if (!is_valid_technique_array(entity))
        return;

    Driver->Write<uint32_t>(entity + Offsets::FastClusterEntity::RenderQueueId, queue_id);

    const uintptr_t arr = Driver->Read<uintptr_t>(entity + Offsets::FastClusterEntity::TechniqueArrayPtr);
    const uintptr_t begin = Driver->Read<uintptr_t>(arr + TechniqueArray::BeginOffset);
    const uintptr_t end = Driver->Read<uintptr_t>(arr + TechniqueArray::EndOffset);
    if (!is_valid_ptr(arr) || !is_valid_ptr(begin) || !is_valid_ptr(end) || end <= begin)
        return;
    const size_t bytes = end - begin;
    if (bytes > 64 * 1024)
        return;
    const size_t count = bytes / MaterialLayer::Stride;
    if (count == 0 || count > kMaxLayersPerEntity)
        return;

    uint8_t selected_fill_mode = 0;
    uint32_t custom_param = 1;
    uint32_t custom_flags2 = 0;

    switch (style)
    {
    case 0:
        selected_fill_mode = 0;
        custom_flags2 = 0;
        break;
    case 1:
        selected_fill_mode = 1;
        custom_flags2 = 0;
        break;
    case 2:
        selected_fill_mode = 1;
        custom_flags2 = 0;
        break;
    case 3:
        selected_fill_mode = 0;
        custom_flags2 = 15;
        break;
    default:
        break;
    }

    for (size_t i = 0; i < count; ++i)
    {
        uintptr_t layer = begin + i * MaterialLayer::Stride;
        if (!is_valid_ptr(layer))
            continue;

        {
            std::lock_guard<std::mutex> lk(g_mtx);
            if (!g_backups.count(layer))
            {
                LayerBackup b{};
                b.fillmode = Driver->Read<uint8_t>(layer + MaterialLayer::FillModeByte);
                b.matflags = Driver->Read<uint32_t>(layer + MaterialLayer::MatFlags);
                b.param = Driver->Read<uint32_t>(layer + MaterialLayer::Param);
                b.flags2 = Driver->Read<uint32_t>(layer + MaterialLayer::Flags2);
                b.color = Driver->Read<uint32_t>(layer + MaterialLayer::ColorData);
                g_backups[layer] = b;
                g_entity_layers[entity].push_back(layer);
            }
        }

        Driver->Write<uint8_t>(layer + MaterialLayer::FillModeByte, selected_fill_mode);
        Driver->Write<uint32_t>(layer + MaterialLayer::MatFlags, 0);
        Driver->Write<uint32_t>(layer + MaterialLayer::Param, custom_param);
        Driver->Write<uint32_t>(layer + MaterialLayer::Flags2, custom_flags2);
        Driver->Write<uint32_t>(layer + MaterialLayer::ColorData, packed_color);
    }
}

void refresh_known_entities(bool want_player_engine)
{
    if (!is_attached())
        return;

    std::vector<uintptr_t> entities;
    std::unordered_set<uintptr_t> weapon_entities;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        entities.reserve(g_known_entities.size());
        for (uintptr_t e : g_known_entities)
            entities.push_back(e);
        weapon_entities = g_weapon_arm_entities;
    }

    for (uintptr_t e : entities)
    {
        if (!is_valid_technique_array(e))
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            restore_entity_locked(e);
            continue;
        }

        const bool is_vm = weapon_entities.count(e) > 0;
        if (is_vm)
        {
            if (Globals::Visuals::Engine_Chams_Weapons)
                material_set(e, true);
            else
            {
                std::lock_guard<std::mutex> lk(g_mtx);
                restore_entity_locked(e);
            }
        }
        else if (want_player_engine)
        {
            material_set(e, false);
        }
        else
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            restore_entity_locked(e);
        }
    }
}

void restore_all()
{
    std::lock_guard<std::mutex> lk(g_mtx);

    const bool attached = is_attached();
    const bool same_session = attached && g_cache_base != 0
        && g_cache_base == Driver->Get_Module()
        && g_cache_pid != 0 && g_cache_pid == Driver->Get_Process();
    const bool can_write = same_session;

    for (auto& [addr, b] : g_backups)
    {
        if (can_write && is_valid_ptr(addr))
        {
            Driver->Write<uint8_t>(addr + MaterialLayer::FillModeByte, b.fillmode);
            Driver->Write<uint32_t>(addr + MaterialLayer::MatFlags, b.matflags);
            Driver->Write<uint32_t>(addr + MaterialLayer::Param, b.param);
            Driver->Write<uint32_t>(addr + MaterialLayer::Flags2, b.flags2);
            Driver->Write<uint32_t>(addr + MaterialLayer::ColorData, b.color);
        }
    }
    g_backups.clear();

    for (auto& [addr, b] : g_entity_backups)
    {
        if (can_write && is_valid_ptr(addr) && is_valid_technique_array(addr))
            Driver->Write<uint32_t>(addr + Offsets::FastClusterEntity::RenderQueueId, b.render_queue_id);
    }
    g_entity_backups.clear();
    g_entity_layers.clear();
    g_known_entities.clear();
    g_weapon_arm_entities.clear();
    g_cache_base = 0;
    g_cache_pid = 0;
}

bool class_engine_chams_enabled()
{
    // Maple: ESP chams type 2 (engine). Module: memory parsing = FastCluster path.
    return false;
}

void tick_engine_chams()
{
    SYSTEM_INFO si{};
    GetSystemInfo(&si);

    uintptr_t max_va = (uintptr_t)si.lpMaximumApplicationAddress;
    MEMORY_BASIC_INFORMATION mbi{};
    static std::vector<uint8_t> buf;
    static bool was_enabled = false;
    static auto last_full_scan = std::chrono::steady_clock::now();

    HANDLE proc = Driver->Get_Handle();
    uintptr_t mod_base = Driver->Get_Module();
    uintptr_t base_address = mod_base;

    if (!proc || !base_address || !is_attached())
    {
        if (was_enabled)
        {
            restore_all();
            std::lock_guard<std::mutex> lk(g_mtx);
            g_known_entities.clear();
            g_weapon_arm_entities.clear();
            was_enabled = false;
        }
        return;
    }

    {
        const std::uint32_t cur_pid = Driver->Get_Process();
        if (was_enabled && (mod_base != g_last_base || cur_pid != g_last_pid))
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            g_backups.clear();
            g_entity_backups.clear();
            g_entity_layers.clear();
            g_known_entities.clear();
            g_weapon_arm_entities.clear();
            g_cache_base = 0;
            g_cache_pid = 0;
            was_enabled = false;
        }
        g_last_base = mod_base;
        g_last_pid = cur_pid;
    }

    const bool class_engine = class_engine_chams_enabled();
    const bool want_player_engine = Globals::Visuals::Engine_Chams || class_engine;
    const bool want_engine = want_player_engine || Globals::Visuals::Engine_Chams_Weapons;

    if (!want_engine)
    {
        if (was_enabled)
        {
            restore_all();
            std::lock_guard<std::mutex> lk(g_mtx);
            g_known_entities.clear();
            g_weapon_arm_entities.clear();
            was_enabled = false;
        }
        return;
    }

    if (!was_enabled)
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_backups.clear();
        g_entity_backups.clear();
        g_known_entities.clear();
        g_entity_layers.clear();
        g_weapon_arm_entities.clear();
        was_enabled = true;
        last_full_scan = std::chrono::steady_clock::now() - std::chrono::seconds(10);
    }

    if (want_player_engine)
        update_player_entities(base_address);

    if (Globals::Visuals::Engine_Chams_Weapons)
        update_weapon_arm_entities(base_address);

    const auto now = std::chrono::steady_clock::now();
    const bool do_full_scan = want_player_engine
        && std::chrono::duration_cast<std::chrono::milliseconds>(now - last_full_scan).count() >= 1000;

    if (do_full_scan)
    {
        last_full_scan = now;
        const uintptr_t vtable_va1 = base_address + Offsets::FastClusterEntity::VTableRva;
        const uintptr_t vtable_va2 = base_address + RVA::FastClusterEntity::VTableRva;
        const uintptr_t vtable_va3 = base_address + RVA::Chams::Confirmed::RenderEntityVTable;
        const uintptr_t vtable_va4 = base_address + Offsets::FastCluster::MeshEntityVTableRva;
        const uintptr_t vtable_va5 = base_address + RVA::Chams::Confirmed::FastClusterEntityVTable;
        const uintptr_t vtable_va6 = base_address + Offsets::FastClusterEntity::MeshVTableRva;

        uintptr_t addr = (uintptr_t)si.lpMinimumApplicationAddress;
        std::vector<uintptr_t> found_entities;

        while (addr < max_va)
        {
            if (VirtualQueryEx(proc, (LPCVOID)addr, &mbi, sizeof(mbi)) == 0)
                break;

            const bool readable_prot =
                mbi.Protect == PAGE_READWRITE
                || mbi.Protect == PAGE_EXECUTE_READWRITE
                || mbi.Protect == PAGE_WRITECOPY
                || mbi.Protect == PAGE_EXECUTE_WRITECOPY;

            const bool scannable =
                mbi.State == MEM_COMMIT
                && mbi.Type != MEM_IMAGE
                && readable_prot;

            if (scannable && mbi.RegionSize <= 64 * 1024 * 1024)
            {
                uintptr_t region_start = (uintptr_t)mbi.BaseAddress;
                size_t region_size = mbi.RegionSize;
                if (buf.size() < region_size)
                    buf.resize(region_size);

                SIZE_T got = 0;
                if (ReadProcessMemory(proc, (LPCVOID)region_start, buf.data(), region_size, &got) && got >= 16)
                {
                    for (size_t i = 0; i + 16 <= got; i += 8)
                    {
                        uintptr_t vt = *(const uintptr_t*)(buf.data() + i);
                        if (vt != vtable_va1 && vt != vtable_va2 && vt != vtable_va3 && vt != vtable_va4 && vt != vtable_va5
                            && vt != vtable_va6)
                            continue;

                        uintptr_t entity = region_start + i;
                        found_entities.push_back(entity);
                    }
                }
            }

            uintptr_t next = (uintptr_t)mbi.BaseAddress + mbi.RegionSize;
            if (next <= addr)
                break;
            addr = next;
        }

        if (!found_entities.empty())
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            for (uintptr_t entity : found_entities)
            {
                if (g_known_entities.size() >= kMaxKnownEntities)
                    break;
                if (is_valid_technique_array(entity))
                    g_known_entities.insert(entity);
            }
        }
    }

    refresh_known_entities(want_player_engine);
}

} // namespace

void RunService()
{
    g_started.store(true);
    if (g_stop.load())
    {
        g_stopped.store(true);
        return;
    }

    while (!g_stop.load())
    {
        try
        {
            tick_engine_chams();
        }
        catch (...)
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            g_backups.clear();
            g_entity_backups.clear();
            g_entity_layers.clear();
            g_known_entities.clear();
            g_weapon_arm_entities.clear();
            g_cache_base = 0;
            g_cache_pid = 0;
        }

        const bool want =
            Globals::Visuals::Engine_Chams
            || Globals::Visuals::Engine_Chams_Weapons
            || class_engine_chams_enabled();
        const bool attached = Driver && Driver->Get_Handle() && Driver->Get_Module();
        Sleep((want && attached) ? 1 : 16);
    }

    restore_all();
    g_stopped.store(true);
}

void Shutdown()
{
    g_stop.store(true);
    if (!g_started.load())
        return;
    for (int i = 0; i < 40 && !g_stopped.load(); ++i)
        Sleep(5);
}

} // namespace EngineChams

#pragma optimize("", on)
