#include "Cache.h"
#include "Core/WebAuth/skStr.h"

#include <vector>
#include <unordered_map>
#include <string>
#include <thread>
#include <chrono>
#include <atomic>
#include <mutex>
#include <cmath>
#include <iterator>
#include <memory>
#include <cctype>
#include <initializer_list>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#include <Miscellaneous/Output/Output.h>
#include "../../../Globals.hxx"
#include "PhantomForces/PhantomForces.h"
#include "../PlayerActions/PlayerActions.h"
#include "gui.h"
#include "Core/Features/Cheats/Arsenal/Arsenal.h"
#include "Core/Features/Cheats/MM2/MM2.h"
#include "Core/Features/Cheats/CounterBlox/CounterBlox.h"
#include "Core/Features/Cheats/BladeBall/BladeBall.h"
#include "Core/Features/Cheats/Rivals/Rivals.h"
#include "Core/Features/Cheats/Bloxstrike/Bloxstrike.h"
#include "Core/Features/PlayerList/AvatarCache.h"


#pragma optimize("", off)

namespace Cache {

    void Warm_Avatars_From_Players(const std::vector<SDK::Player>& players)
    {
        std::vector<std::uint64_t> ids;
        ids.reserve(players.size());
        for (const auto& p : players)
        {
            if (p.UserID && !(p.UserID & (1ULL << 63)))
                ids.push_back(p.UserID);
        }
        // Heads + full-body so playerlist / teleport preview is ready instantly.
        if (!ids.empty())
            AvatarCache::Preload(ids.data(), (int)ids.size(), true);
    }

    struct Part_Mapping {

        std::string_view Name;
        SDK::Instance SDK::Player::* Member;
    };

    const Part_Mapping Part_Mappings[] = {

        {"Humanoid", &SDK::Player::Humanoid},
        {"HumanoidRootPart", &SDK::Player::HumanoidRootPart},
        {"Head", &SDK::Player::Head},
        {"Torso", &SDK::Player::Torso},
        {"UpperTorso", &SDK::Player::UpperTorso},
        {"LowerTorso", &SDK::Player::LowerTorso},
        {"Left Arm", &SDK::Player::LeftArm},
        {"Right Arm", &SDK::Player::RightArm},
        {"Left Leg", &SDK::Player::LeftLeg},
        {"Right Leg", &SDK::Player::RightLeg},
        {"LeftUpperLeg", &SDK::Player::LeftUpperLeg},
        {"RightUpperLeg", &SDK::Player::RightUpperLeg},
        {"LeftLowerLeg", &SDK::Player::LeftLowerLeg},
        {"RightLowerLeg", &SDK::Player::RightLowerLeg},
        {"LeftFoot", &SDK::Player::LeftFoot},
        {"RightFoot", &SDK::Player::RightFoot},
        {"LeftHand", &SDK::Player::LeftHand},
        {"RightHand", &SDK::Player::RightHand},
        {"LeftUpperArm", &SDK::Player::LeftUpperArm},
        {"RightUpperArm", &SDK::Player::RightUpperArm},
        {"LeftLowerArm", &SDK::Player::LeftLowerArm},
        {"RightLowerArm", &SDK::Player::RightLowerArm}
    };

    std::unordered_map<std::string, SDK::Instance SDK::Player::*> Create_Part_Lookup() {

        std::unordered_map<std::string, SDK::Instance SDK::Player::*> Map;
        Map.reserve(sizeof(Part_Mappings) / sizeof(Part_Mappings[0]));
        for (const auto& Mapping : Part_Mappings) {
            Map.emplace(Mapping.Name, Mapping.Member);
        }
        return Map;
    }

    const auto Part_Lookup = Create_Part_Lookup();
    std::atomic<bool> References_Updated{ false };
    std::atomic<bool> Force_Rescan{ false };
    std::atomic<std::uint64_t> Current_GameID{ 0 };
    std::mutex Cache_Mutex;

    void SetPlaceId(std::uint64_t placeId)
    {
        Current_GameID.store(placeId, std::memory_order_relaxed);
        Globals::GameID = placeId;
        Arsenal::NotifyPlace(placeId);
        MM2::NotifyPlace(placeId);
        CounterBlox::NotifyPlace(placeId);
        BladeBall::NotifyPlace(placeId);
        Rivals::NotifyPlace(placeId);
        Bloxstrike::NotifyPlace(placeId);
    }

    inline float Calculate_Distance(const SDK::Vector3& P1, const SDK::Vector3& P2) {

        float Dx = P1.x - P2.x;
        float Dy = P1.y - P2.y;
        float Dz = P1.z - P2.z;
        const float dist = std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
        return dist;
    }

    bool Valid_Position(const SDK::Vector3& Pos) {

        const bool valid = !std::isnan(Pos.x) && !std::isnan(Pos.y) && !std::isnan(Pos.z);
        return valid;
    }

    std::string Status_Key(const std::string& s)
    {
        std::string out;
        out.reserve(s.size());
        for (unsigned char c : s)
        {
            if (std::isalnum(c))
                out.push_back(static_cast<char>(std::tolower(c)));
        }
        return out;
    }

    bool Status_Key_In(const std::string& key, std::initializer_list<const char*> names)
    {
        bool found = false;
        for (const char* n : names)
        {
            if (key == n)
            {
                found = true;
                break;
            }
        }
        return found;
    }

    void Apply_Flag_Name(SDK::Player& Player, const std::string& key, bool on)
    {
            if (on && !key.empty())
            {
                if (Status_Key_In(key, { "ko", XS("knocked").c_str(), XS("knockedout").c_str(), XS("downed").c_str(), XS("down").c_str(),
                    XS("isknocked").c_str(), XS("isdowned").c_str(),
                    XS("unconscious").c_str(), XS("incapacitated").c_str(), XS("dbno").c_str(), XS("ragdoll").c_str() }))
                Player.KO = true;
            else if (Status_Key_In(key, { XS("grabbed").c_str(), XS("beinggrabbed").c_str(), XS("carried").c_str(), XS("carrying").c_str(),
                XS("hostage").c_str(), XS("held").c_str(), XS("grabbedby").c_str() }))
                Player.Grabbed = true;
        }
    }

    void Consider_Status_Instance(SDK::Player& Player, const SDK::Instance& inst)
    {
        if (!inst.Address)
            return;

        const std::string cls = inst.Class();
        const std::string key = Status_Key(inst.Name());
        if (key.empty())
            return;

        if (cls == XS("BoolValue").c_str())
        {
            Apply_Flag_Name(Player, key, Driver->Read<bool>(inst.Address + Offsets::Misc::Value));
        }
        else if (cls == XS("IntValue").c_str())
        {
            const int v = Driver->Read<int>(inst.Address + Offsets::Misc::Value);
            Apply_Flag_Name(Player, key, v != 0);
            if (Status_Key_In(key, { XS("armor").c_str(), XS("armour").c_str(), XS("defense").c_str(), XS("defence").c_str(), XS("shield").c_str(),
                XS("vest").c_str(), XS("kevlar").c_str(), XS("bodyarmor").c_str(), XS("bodyarmour").c_str() }))
            {
                Player.Armor = (float)(std::max)(0, v);
                if (Player.MaxArmor < Player.Armor)
                    Player.MaxArmor = (std::max)(Player.Armor, 100.f);
            }
            else if (Status_Key_In(key, { XS("maxarmor").c_str(), XS("maxarmour").c_str(), XS("maxdefense").c_str(), XS("maxdefence").c_str(),
                XS("maxshield").c_str(), XS("armormax").c_str(), XS("armourmax").c_str() }))
            {
                Player.MaxArmor = (float)(std::max)(0, v);
            }
        }
        else if (cls == XS("NumberValue").c_str() || cls == XS("DoubleConstrainedValue").c_str())
        {
            const double vd = Driver->Read<double>(inst.Address + Offsets::Misc::Value);
            const float v = std::isfinite(vd) ? (float)vd : 0.f;
            Apply_Flag_Name(Player, key, v != 0.f);
            if (Status_Key_In(key, { XS("armor").c_str(), XS("armour").c_str(), XS("defense").c_str(), XS("defence").c_str(), XS("shield").c_str(),
                XS("vest").c_str(), XS("kevlar").c_str(), XS("bodyarmor").c_str(), XS("bodyarmour").c_str() }))
            {
                Player.Armor = (std::max)(0.f, v);
                if (Player.MaxArmor < Player.Armor)
                    Player.MaxArmor = (std::max)(Player.Armor, 100.f);
            }
            else if (Status_Key_In(key, { XS("maxarmor").c_str(), XS("maxarmour").c_str(), XS("maxdefense").c_str(), XS("maxdefence").c_str(),
                XS("maxshield").c_str(), XS("armormax").c_str(), XS("armourmax").c_str() }))
            {
                Player.MaxArmor = (std::max)(0.f, v);
            }
        }
        else if (cls == XS("ObjectValue").c_str())
        {
            const std::uintptr_t obj = Driver->Read<std::uintptr_t>(inst.Address + Offsets::Misc::Value);
            if (obj && Status_Key_In(key, { XS("grabber").c_str(), XS("holder").c_str(), XS("carrier").c_str(), XS("grabbedby").c_str() }))
                Player.Grabbed = true;
        }
        else if (cls == XS("StringValue").c_str())
        {
            const std::string val = Status_Key(Driver->Read_String(inst.Address + Offsets::Misc::Value));
            if (val.empty())
                return;
            if (val == "ko" || val == XS("knocked").c_str() || val == XS("downed").c_str() || val == XS("down").c_str())
                Player.KO = true;
            else if (val == XS("grabbed").c_str() || val == XS("carried").c_str())
                Player.Grabbed = true;
        }
    }
}

void Cache::Fill_Status(SDK::Player& player)
{
    player.KO = false;
    player.Grabbed = false;
    player.Armor = 0.f;
    player.MaxArmor = 0.f;

    if (!player.Character.Address)
        return;

    if (!player.Humanoid.Address)
        player.Humanoid = player.Character.Find_First_Child_Of_Class(XS("Humanoid").c_str());

    if (player.Humanoid.Address)
    {
        SDK::Humanoid hum(player.Humanoid.Address);
        float hp = hum.Get_Health();
        float max_hp = hum.Get_MaxHealth();
        if (!std::isfinite(hp) || hp < 0.f)
            hp = 0.f;
        if (!std::isfinite(max_hp) || max_hp <= 0.f)
            max_hp = (hp > 0.f) ? hp : 100.f;
        if (hp > max_hp)
            max_hp = hp;
        player.Health = hp;
        player.MaxHealth = max_hp;
    }

    const auto children = player.Character.Children();
    for (const auto& child : children)
    {
        Consider_Status_Instance(player, child);

        const std::string cls = child.Class();
        if (cls != XS("Folder").c_str() && cls != XS("Configuration").c_str() && cls != XS("Model").c_str())
            continue;

        const std::string n = Status_Key(child.Name());
        if (n != XS("bodyeffects").c_str() && n != XS("status").c_str() && n != XS("states").c_str() && n != XS("values").c_str()
            && n != XS("info").c_str() && n != XS("effects").c_str() && n != XS("characterstatus").c_str())
            continue;

        for (const auto& nested : child.Children())
            Consider_Status_Instance(player, nested);
    }

    // Da Hood / similar: Character.BodyEffects.Defense
    if (player.Armor <= 0.f)
    {
        SDK::Instance be = player.Character.Find_First_Child(XS("BodyEffects").c_str());
        if (!be.Address)
            be = player.Character.Find_First_Child(XS("Body Effects").c_str());
        if (be.Address)
        {
            SDK::Instance def = be.Find_First_Child(XS("Defense").c_str());
            if (!def.Address) def = be.Find_First_Child(XS("Defence").c_str());
            if (!def.Address) def = be.Find_First_Child(XS("Armor").c_str());
            if (def.Address)
            {
                const std::string cls = def.Class();
                float v = -1.f;
                if (cls == XS("NumberValue").c_str() || cls == XS("DoubleConstrainedValue").c_str())
                {
                    const double d = Driver->Read<double>(def.Address + Offsets::Misc::Value);
                    if (std::isfinite(d)) v = (float)d;
                }
                else if (cls == XS("IntValue").c_str())
                {
                    v = (float)Driver->Read<int>(def.Address + Offsets::Misc::Value);
                }
                if (v >= 0.f)
                {
                    player.Armor = v;
                    if (player.MaxArmor < 100.f)
                        player.MaxArmor = 100.f;
                }
            }
        }
    }
}

namespace Cache {

    
    void Refresh_Session_State()
    {
        {
            std::lock_guard<std::mutex> lock(Cache_Mutex);
            Globals::Player_Cache = std::make_shared<const std::vector<SDK::Player>>();
        }
        Globals::Clear_Manual_Targets();
        Globals::Aim_Target_UserID.store(0);
        Globals::Clear_Whitelist();
        PlayerActions::SetAutoKill(0);
        References_Updated.store(true);
        
    }

    void Clear_Session_State()
    {
        {
            std::lock_guard<std::mutex> lock(Cache_Mutex);
            Globals::Player_Cache = std::make_shared<const std::vector<SDK::Player>>();
        }
        Globals::Clear_Manual_Targets();
        Globals::Aim_Target_UserID.store(0);
        Globals::Clear_Whitelist();
        PlayerActions::SetAutoKill(0);
        References_Updated.store(true);
    }

    void Rescan() {
        static std::uint64_t Stored_DM = 0;
        static std::uint64_t Stored_GameID = 0;

        while (true) {
            try {
                auto FakeDataModel = Driver->Read<std::uint64_t>(Driver->Get_Module() + Offsets::FakeDataModel::Pointer);
                const std::uint64_t DataModel = Driver->Read<std::uint64_t>(FakeDataModel + Offsets::FakeDataModel::RealDataModel);
                Globals::Datamodel.Address = DataModel;
                const std::uint64_t GameID = DataModel != 0
                    ? Driver->Read<uint64_t>(DataModel + Offsets::DataModel::PlaceId) : 0;

                
                if (DataModel != Stored_DM || GameID != Stored_GameID) {
                    Stored_DM = DataModel;
                    Stored_GameID = GameID;
                    SetPlaceId(GameID);

                    if (DataModel == 0) {
                        
                        Clear_Session_State();
                    }
                    else {
                        Globals::Players.Address = Globals::Datamodel.Find_First_Child_Of_Class(XS("Players").c_str()).Address;
                        auto Lightin = Globals::Datamodel.Find_First_Child_Of_Class(XS("Lighting").c_str());
                        Globals::Lighting = SDK::Lighting(Lightin.Address);
                        Globals::Workspace.Address = Globals::Datamodel.Find_First_Child_Of_Class(XS("Workspace").c_str()).Address;
                        std::this_thread::sleep_for(std::chrono::seconds(5));
                        
                        {
                            const std::uint64_t settled = Globals::Datamodel.Address
                                ? Driver->Read<uint64_t>(Globals::Datamodel.Address + Offsets::DataModel::PlaceId) : 0;
                            if (settled != 0 && settled != GameID)
                            {
                                Stored_GameID = settled;
                                SetPlaceId(settled);
                            }
                        }
                        Globals::Camera.Address = Globals::Workspace.Find_First_Child_Of_Class(XS("Camera").c_str()).Address;

                        Refresh_Session_State();

                        Output::Success(XS("Process Found -> %u").c_str(), Driver->Get_Process());
                        Output::Success(XS("Attached To Process -> 0x%llx").c_str(), Driver->Get_Handle());
                        Output::Success(XS("Base Module Address -> 0x%llx").c_str(), Driver->Get_Module());
                        Output::Fang(XS("Datamodel Address -> 0x%llx").c_str(), Globals::Datamodel);
                        Output::Fang(XS("VisualEngine Address -> 0x%llx").c_str(), Globals::VisualEngine);
                        Output::Fang(XS("Players Address -> 0x%llx").c_str(), Globals::Players);
                        Output::Fang(XS("LocalPlayer Address -> 0x%llx").c_str(), Globals::LocalPlayer);
                        Output::Fang(XS("Workspace Address -> 0x%llx").c_str(), Globals::Workspace);
                        Output::Fang(XS("Camera Address -> 0x%llx").c_str(), Globals::Camera);
                        Output::Fang(XS("Lighting Address -> 0x%llx").c_str(), Globals::Lighting);
                    }
                }
            }
            catch (...) {}

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    void Cache_Data(SDK::Player& Player, const SDK::Vector3& Local_Pos, bool Is_Local) {
        if (Player.Character.Address == 0) return;

        auto Children = Player.Character.Children();
        for (const auto& Part : Children) {

            std::string PartName = Part.Name();
            auto it = Part_Lookup.find(PartName);
            if (it != Part_Lookup.end()) {

                Player.*(it->second) = Part;

                SDK::CachedPrimitive Slot;
                Slot.Address = Part.Address;
                Slot.Name = std::move(PartName);

                SDK::Part PrimPart(Part.Address);
                SDK::Part Primitive = PrimPart.Get_Primitive();
                if (Primitive.Address) {
                    Slot.Position = Primitive.Get_Position();
                    Slot.Rotation = Primitive.Get_Rotation();
                    Slot.Size = Primitive.Get_Size();
                }

                Player.Cached_Prims.emplace_back(std::move(Slot));
            }
        }

        if (Player.Humanoid.Address) {

            SDK::Humanoid Humanoid(Player.Humanoid.Address);
            Player.Rig_Type = Humanoid.Get_RigType();
        }

        Fill_Status(Player);

        Player.Tool_Name.clear();
        SDK::Instance Tool = Player.Character.Find_First_Child_Of_Class(XS("Tool").c_str());
        if (Tool.Address) {

            Player.Tool_Name = Tool.Name();
        }

        if (!Is_Local && Player.Head.Address != 0 && Globals::Camera.Address != 0) {

            SDK::Part Head(Player.Head.Address);
            SDK::Vector3 Head_Pos = Head.Get_PartPosition();

            SDK::Camera Camera(Globals::Camera.Address);
            SDK::Vector3 Camera_Pos = Camera.Get_CameraPos();

            if (Valid_Position(Head_Pos) && Valid_Position(Camera_Pos)) {
                Player.Distance = Calculate_Distance(Head_Pos, Camera_Pos);
            }
        }
    }

    
    void Append_Workspace_Bots(std::vector<SDK::Player>& Players, const SDK::Vector3& Local_Pos) {

        if (Globals::Workspace.Address == 0)
            return;

        SDK::Instance Workspace(Globals::Workspace.Address);

        
        std::vector<std::uintptr_t> RealChars;
        if (Globals::Players.Address != 0) {
            for (const auto& P : Globals::Players.Children()) {
                if (!P.Address) continue;
                SDK::Players RealPlayer(P.Address);
                RealChars.push_back(RealPlayer.Character().Address);
            }
        }

        std::vector<SDK::Instance> Models;

        for (const auto& Child : Workspace.Children()) {

            if (!Child.Address) continue;
            if (Child.Class() != XS("Model").c_str()) continue;

            auto Humanoid = Child.Find_First_Child_Of_Class(XS("Humanoid").c_str());
            if (!Humanoid.Address) continue;
            auto Root = Child.Find_First_Child(XS("HumanoidRootPart").c_str());
            if (!Root.Address) continue;

            
            if (Globals::LocalPlayer.Character.Address != 0 &&
                Child.Address == Globals::LocalPlayer.Character.Address)
                continue;

            
            bool IsRealPlayer = false;
            for (const auto Addr : RealChars) {
                if (Addr == Child.Address) {
                    IsRealPlayer = true;
                    break;
                }
            }
            if (IsRealPlayer) continue;

            Models.push_back(Child);
        }

        for (const auto& Model : Models) {

            SDK::Player Player{};
            Player.Character = Model;
            Player.Name = Model.Name();
            
            
            Player.UserID = static_cast<std::uint64_t>(Model.Address) | (1ULL << 63);
            Player.Local_Player = false;

            Cache_Data(Player, Local_Pos, false);

            if (Player.HumanoidRootPart.Address != 0) {
                Players.push_back(std::move(Player));
            }
        }
    }

    void Update_Cache(const SDK::Vector3& Local_Pos, const std::string& Local_Name) {
        if (Globals::Players.Address == 0)
            return;

        SDK::Players Local_SDK_Player = Globals::Players.Get_Local_Player();
        SDK::Instance Local_Inst(Local_SDK_Player.Address);

        auto Player_Instances = Globals::Players.Children();

        // Membership change → warm avatars for newcomers immediately.
        static size_t s_last_player_count = 0;
        const bool membership_changed = (Player_Instances.size() != s_last_player_count);
        s_last_player_count = Player_Instances.size();

        std::vector<SDK::Player> Players;

        Players.reserve(Player_Instances.size());

        for (const auto& Instance : Player_Instances) {

            SDK::Player Player{};
            Player.Player = SDK::Players(Instance.Address);
            Player.Character = Player.Player.Character();
            Player.Name = Instance.Name();
            Player.UserID = Player.Player.Get_UserID();
            // Get_UserID can be 0 (bad offset / NPCs) — synthetic key keeps target/whitelist working.
            if (Player.UserID == 0)
            {
                const auto addr = Player.Character.Address ? Player.Character.Address : Instance.Address;
                if (addr)
                    Player.UserID = static_cast<std::uint64_t>(addr) | (1ULL << 63);
            }
            Player.Display_Name = Player.Player.Get_DisplayName();
            Player.Team = SDK::Instance(Player.Player.Get_Team());
            Player.Local_Player = false;

            Cache_Data(Player, Local_Pos, false);

            const bool is_local =
                (Local_Inst.Address && Instance.Address == Local_Inst.Address) ||
                (Player.HumanoidRootPart.Address != 0 &&
                 Player.HumanoidRootPart.Address == Globals::LocalPlayer.HumanoidRootPart.Address);
            Player.Local_Player = is_local;

            // Keep everyone in the playerlist cache (join/leave). Team / self
            // filtering belongs to ESP draw, not the shared player snapshot.
            Players.push_back(std::move(Player));
        }

        Append_Workspace_Bots(Players, Local_Pos);

        // Only warm on join/leave — every-tick Preload was spawning HTTP workers forever.
        if (membership_changed)
            Warm_Avatars_From_Players(Players);

        // Auto untarget / unwhitelist anyone who left (also drops stale synthetic keys).
        Globals::Prune_Absent_Players(Players);

        std::lock_guard<std::mutex> Lock(Cache_Mutex);
        Globals::Player_Cache = std::make_shared<const std::vector<SDK::Player>>(std::move(Players));
    }

    void Runtime() {
        if (Globals::Players.Address == 0)
            return;

        SDK::Players LocalPlayerInstance = Globals::Players.Get_Local_Player();
        SDK::Instance LocalPlayer2(LocalPlayerInstance.Address);
        if (LocalPlayer2.Address == 0)
            return;

        SDK::Instance Player_Instance(LocalPlayer2);

        SDK::Player LocalPlayer{};
        LocalPlayer.Player = SDK::Players(Player_Instance.Address);
        LocalPlayer.Character = Player_Instance.Character();
        LocalPlayer.Name = Player_Instance.Name();
        LocalPlayer.UserID = LocalPlayer.Player.Get_UserID();
        if (LocalPlayer.UserID == 0)
        {
            const auto addr = LocalPlayer.Character.Address ? LocalPlayer.Character.Address : Player_Instance.Address;
            if (addr)
                LocalPlayer.UserID = static_cast<std::uint64_t>(addr) | (1ULL << 63);
        }
        LocalPlayer.Display_Name = LocalPlayer.Player.Get_DisplayName();
        LocalPlayer.Team = SDK::Instance(LocalPlayer.Player.Get_Team());
        LocalPlayer.Local_Player = true;

        SDK::Vector3 Local_Position{};
        Cache_Data(LocalPlayer, Local_Position, true);

        if (LocalPlayer.HumanoidRootPart.Address != 0) {
            SDK::Part Local_HumanoidRootPart(LocalPlayer.HumanoidRootPart.Address);
            Local_Position = Local_HumanoidRootPart.Get_PartPosition();
        }

        Globals::LocalPlayer = LocalPlayer;

        Globals::GameID = Current_GameID.load();

        if (Globals::GameID == 292439477) {
            std::vector<SDK::Player> players;

            // CachePlayers already runs every tick — do NOT spawn RescanCache threads
            // (they captured stack refs and left UserID at 0, breaking target/whitelist).
            CachePlayers(players, Local_Position, LocalPlayer.Name);
            Warm_Avatars_From_Players(players);
            {
                std::lock_guard<std::mutex> lock(Cache_Mutex);
                Globals::Player_Cache = std::make_shared<const std::vector<SDK::Player>>(std::move(players));
            }
        }
        else {
            Update_Cache(Local_Position, LocalPlayer.Name);
        }
    }
}

std::mutex Cache::Quick_Mutex;
std::vector<Cache::Quick_Prim> Cache::Quick_Prims;
std::shared_ptr<const std::unordered_map<std::uintptr_t, Cache::Quick_Prim>> Cache::Quick_Map =
    std::make_shared<const std::unordered_map<std::uintptr_t, Cache::Quick_Prim>>();

void Cache::Refresh_Quick_Prims()
{
    if (!Globals::Visuals::AnyPlayerEsp())
        return;

    const auto Snapshot = Globals::Player_Cache.get();
    if (!Snapshot)
        return;

    
    // Always cache every bone so ESP draw never falls back to slow live driver reads.
    std::shared_ptr<const std::unordered_map<std::uintptr_t, Quick_Prim>> PrevMap;
    {
        std::lock_guard<std::mutex> Lock(Quick_Mutex);
        PrevMap = Quick_Map;
    }

    auto Next = std::make_shared<std::unordered_map<std::uintptr_t, Quick_Prim>>();
    Next->reserve(Snapshot->size() * 28u);

    auto push_part = [&](std::uintptr_t address, const SDK::CachedPrimitive* slot)
    {
        if (!address)
            return;

        const std::uintptr_t prim =
            Driver->Read<std::uintptr_t>(address + Offsets::BasePart::Primitive);
        if (!prim)
            return;

        Quick_Prim QP;
        QP.Address = address;
        QP.Position = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
        QP.Velocity = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::AssemblyLinearVelocity);
        // Rotation must be live — stale Cached_Prims rotation makes boxes trail turns.
        QP.Rotation = Driver->Read<SDK::Matrix3>(prim + Offsets::Primitive::Rotation);
        QP.Sampled_Ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();

        if (slot && (slot->Size.x != 0.f || slot->Size.y != 0.f || slot->Size.z != 0.f))
        {
            QP.Size = slot->Size;
        }
        else if (PrevMap)
        {
            if (const auto it = PrevMap->find(address); it != PrevMap->end()
                && (it->second.Size.x != 0.f || it->second.Size.y != 0.f || it->second.Size.z != 0.f))
            {
                QP.Size = it->second.Size;
            }
            else
            {
                QP.Size = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Size);
            }
        }
        else
        {
            QP.Size = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Size);
        }

        (*Next)[address] = QP;
    };

    for (const auto& Player : *Snapshot)
    {
        std::unordered_map<std::uintptr_t, const SDK::CachedPrimitive*> SlotMap;
        SlotMap.reserve(Player.Cached_Prims.size() * 2);
        for (const auto& Slot : Player.Cached_Prims)
            SlotMap.emplace(Slot.Address, &Slot);

        auto slot_of = [&](std::uintptr_t addr) -> const SDK::CachedPrimitive*
        {
            const auto it = SlotMap.find(addr);
            return it != SlotMap.end() ? it->second : nullptr;
        };

        for (const auto& Mapping : Part_Mappings)
        {
            const SDK::Instance& Inst = Player.*(Mapping.Member);
            push_part(Inst.Address, slot_of(Inst.Address));
        }
        for (const auto& Bone : Player.Bones)
            push_part(Bone.Address, nullptr);
    }

    std::vector<Quick_Prim> Flat;
    Flat.reserve(Next->size());
    for (const auto& kv : *Next)
        Flat.push_back(kv.second);

    {
        std::lock_guard<std::mutex> Lock(Quick_Mutex);
        Quick_Prims = std::move(Flat);
        Quick_Map = std::shared_ptr<const std::unordered_map<std::uintptr_t, Quick_Prim>>(Next);
    }
}

void Cache::RequestForceRescan()
{
    Force_Rescan.store(true, std::memory_order_relaxed);
}

void Cache::RunService()
{
    
    
    std::thread(Rescan).detach();
    timeBeginPeriod(1);

    // ESP positions must NOT share a thread with Runtime() — a full player
    // rescan can take tens of ms and leaves boxes stuck mid-sprint.
    std::thread([]()
    {
        timeBeginPeriod(1);
        while (true)
        {
            try
            {
                if (Globals::Visuals::AnyPlayerEsp())
                {
                    Refresh_Quick_Prims();
                    // Size cache only — ESP draws live positions. Zero delay when on.
                    std::this_thread::sleep_for(std::chrono::milliseconds(0));
                }
                else
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(16));
                }
            }
            catch (...)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
    }).detach();

    auto Full_Timer = std::chrono::steady_clock::now();

    while (true)
        {
            try
            {
            if (References_Updated.exchange(false))
            {
                std::lock_guard<std::mutex> lock(Cache_Mutex);
                Globals::Player_Cache = std::make_shared<const std::vector<SDK::Player>>();
                Full_Timer = std::chrono::steady_clock::now();
            }

            const int opt = Globals::Settings::Optimization;
            const bool esp_on = Globals::Visuals::AnyPlayerEsp();
            // When ESP is on, rebuild the player snapshot faster so names/tools
            // stay fresh; positions are live-read on draw so this is not the lag source.
            const auto full_interval = esp_on
                ? std::chrono::milliseconds(0)
                : (opt == 0 ? std::chrono::milliseconds(40)
                    : opt == 1 ? std::chrono::milliseconds(28)
                    : std::chrono::milliseconds(18));

            const auto Now = std::chrono::steady_clock::now();
            const bool force = Force_Rescan.exchange(false);
            if (force || (Now - Full_Timer) >= full_interval)
            {
                Runtime();
                Full_Timer = Now;
            }
            }
            catch (...) {}

        std::this_thread::sleep_for(std::chrono::milliseconds(
            Globals::Visuals::AnyPlayerEsp() ? 0 : 16));
    }
}

#pragma optimize("", on)
