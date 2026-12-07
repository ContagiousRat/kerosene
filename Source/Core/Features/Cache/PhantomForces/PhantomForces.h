#pragma once
#include <iostream>
#include <vector>
#include <mutex>
#include <cmath>
#include <chrono>
#include <thread>
#include "../Cache.h"
#include <Globals.hxx>
#include "Core/WebAuth/skStr.h"

std::mutex CMutex;

inline float CalcDistance(const SDK::Vector3& P1, const SDK::Vector3& P2) {
    float Dx = P1.x - P2.x;
    float Dy = P1.y - P2.y;
    float Dz = P1.z - P2.z;
    return std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
}

inline bool IsValidPos(const SDK::Vector3& Pos) {
    return !std::isnan(Pos.x) && !std::isnan(Pos.y) && !std::isnan(Pos.z);
}

std::vector<SDK::Instance> GetPlayers() {
    std::vector<SDK::Instance> TargetPlayers;

    const std::uint64_t WorkspaceAddr = Globals::Workspace.Address;
    if (!WorkspaceAddr) return TargetPlayers;

    SDK::Instance Workspace(WorkspaceAddr);
    SDK::Instance PlayersFolder = Workspace.Find_First_Child(XS("Players").c_str());
    if (!PlayersFolder.Address) return TargetPlayers;

    auto Teams = PlayersFolder.GetChildren<SDK::Instance>();
    if (Teams.size() != 2) return TargetPlayers;

    const std::uint64_t LocalPlayerAddr = Globals::Players.Get_Local_Player().Address;
    if (!LocalPlayerAddr) return TargetPlayers;

    if (!Globals::Settings::Team_Check) {
        for (auto& Team : Teams) {
            for (auto& Player : Team.GetChildren<SDK::Instance>()) {
                if (Player.Class() == XS("Model").c_str()) {
                    TargetPlayers.push_back(Player);
                }
            }
        }
    }
    else {
        SDK::Instance LocalPlayer(LocalPlayerAddr);
        SDK::Instance LocalChar = LocalPlayer.Character();

        for (auto& Team : Teams) {
            bool local_team = false;
            auto Members = Team.GetChildren<SDK::Instance>();
            for (auto& Member : Members) {
                if (LocalChar.Address && Member.Address == LocalChar.Address) {
                    local_team = true;
                    break;
                }
            }

            if (local_team)
                continue;

            for (auto& Member : Members) {
                if (Member.Class() == XS("Model").c_str())
                    TargetPlayers.push_back(Member);
            }
        }
    }

    return TargetPlayers;
}

void CachePlayers(std::vector<SDK::Player>& Players, const SDK::Vector3& LocalPos, const std::string& LocalName) {
    std::lock_guard<std::mutex> Lock(CMutex);

    Players.clear();

    auto PlayerModels = GetPlayers();

    for (auto& Model : PlayerModels) {
        if (Model.Class() != XS("Model").c_str()) continue;

        SDK::Player Player{};
        Player.Character = Model;
        // Stable key — PF models have no Player.UserId; without this, target/whitelist no-op.
        Player.UserID = static_cast<std::uint64_t>(Model.Address) | (1ULL << 63);
        Player.Bones.clear();

        for (auto& Child : Model.GetChildren<SDK::Instance>()) {
            std::string ClassName = Child.Class();

            if (ClassName == XS("Folder").c_str()) {
                for (auto& Part : Child.GetChildren<SDK::Instance>()) {
                    std::string PartClass = Part.Class();
                    if (PartClass == XS("Part").c_str() || PartClass == XS("MeshPart").c_str()) {
                        Player.Bones.push_back(Part);
                    }
                }
            }
            else if (ClassName == XS("Part").c_str() || ClassName == XS("MeshPart").c_str()) {
                Player.Bones.push_back(Child);
            }
        }

        if (!Player.Bones.empty()) {
            Player.HumanoidRootPart = Player.Bones[0];
        }

        Player.Cached_Prims.clear();
        Player.Cached_Prims.reserve(Player.Bones.size());
        for (auto& BonePart : Player.Bones) {
            SDK::CachedPrimitive Slot;
            Slot.Address = BonePart.Address;
            Slot.Name = BonePart.Name();

            SDK::Part PrimPart(BonePart.Address);
            SDK::Part Primitive = PrimPart.Get_Primitive();
            if (Primitive.Address) {
                Slot.Position = Primitive.Get_Position();
                Slot.Rotation = Primitive.Get_Rotation();
                Slot.Size = Primitive.Get_Size();
            }

            Player.Cached_Prims.emplace_back(std::move(Slot));
        }

        for (auto& Part : Player.Bones) {
            for (auto& Child : Part.GetChildren<SDK::Instance>()) {
                if (Child.Class() == XS("BillboardGui").c_str()) {
                    Player.Head = Part;
                    SDK::Instance TextLabel = Child.Find_First_Child_Of_Class(XS("TextLabel").c_str());
                    if (TextLabel.Address != 0) {
                        Player.Name = TextLabel.Text();
                    }
                    break;
                }
            }
            if (Player.Head.Address != 0) break;
        }

        if (Player.HumanoidRootPart.Address != 0) {
            SDK::Part Root(Player.HumanoidRootPart.Address);
            SDK::Vector3 PlayerPos = Root.Get_PartPosition();
            if (IsValidPos(PlayerPos) && IsValidPos(LocalPos)) {
                Player.Distance = CalcDistance(LocalPos, PlayerPos);
            }
        }

        Cache::Fill_Status(Player);

        if (!Player.Name.empty() && Player.Name != LocalName) {
            Players.push_back(std::move(Player));
        }
    }
}

void RescanCache(std::vector<SDK::Player>& Players, const SDK::Vector3& LocalPos, const std::string& LocalName) {
    std::thread([&Players, &LocalPos, &LocalName]() {
        while (true) {
            CachePlayers(Players, LocalPos, LocalName);
            std::this_thread::sleep_for(std::chrono::seconds(30));
        }
        }).detach();
}