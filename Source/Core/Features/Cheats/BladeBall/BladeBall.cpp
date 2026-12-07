#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "BladeBall.h"

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "Core/WebAuth/skStr.h"
#include "ImGui/imgui.h"

#pragma optimize("", off)

namespace BladeBall
{
namespace
{
    std::atomic<std::uint64_t> s_latched_game{ 0 };
    std::atomic<bool> s_detected{ false };

    auto s_lastParry = std::chrono::steady_clock::now();
    std::uint64_t s_lastThreat = 0;
    int s_parryBurstLeft = 0;

    struct BallTrack
    {
        SDK::Vector3 Position{};
        SDK::Vector3 Velocity{};
        std::chrono::steady_clock::time_point Time{};
        bool Ready = false;
    };

    struct BallEntity
    {
        SDK::Instance Root{};   
        SDK::Instance Hit{};    
    };

    struct Threat
    {
        bool Valid = false;
        bool Targeting = false;
        std::uint64_t Address = 0;
        float Distance = FLT_MAX;
        float Speed = 0.f;
        float ApproachSpeed = 0.f;
        float TimeToImpactMs = FLT_MAX;
        float HorizDist = FLT_MAX;
    };

    std::unordered_map<std::uint64_t, BallTrack> s_tracks;
    std::mutex s_ballsMutex;
    std::vector<BallEntity> s_cachedBalls;
    auto s_lastBallScan = std::chrono::steady_clock::time_point{};
    float s_cachedPingMs = 70.f;
    auto s_lastPingRead = std::chrono::steady_clock::time_point{};

    std::uint64_t Read_Universe_Id()
    {
        if (!Globals::Datamodel.Address || !Driver)
            return 0;
        return Driver->Read<std::uint64_t>(
            Globals::Datamodel.Address + Offsets::DataModel::GameId);
    }

    bool Valid(const SDK::Vector3& v)
    {
        return !std::isnan(v.x) && !std::isnan(v.y) && !std::isnan(v.z) &&
            !(v.x == 0.f && v.y == 0.f && v.z == 0.f);
    }

    float Dot(const SDK::Vector3& a, const SDK::Vector3& b)
    {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    SDK::Vector3 Normalize(const SDK::Vector3& v)
    {
        const float len = v.magnitude();
        if (len < 0.001f || std::isnan(len))
            return {};
        return v / len;
    }

    SDK::Vector3 LocalPosition()
    {
        SDK::Instance part = Globals::LocalPlayer.HumanoidRootPart.Address
            ? Globals::LocalPlayer.HumanoidRootPart
            : Globals::LocalPlayer.Torso;
        if (!part.Address)
            part = Globals::LocalPlayer.Head;
        if (!part.Address)
            return {};

        const SDK::Vector3 pos = SDK::Part(part.Address).Get_PartPosition();
        return Valid(pos) ? pos : SDK::Vector3{};
    }

    std::uint64_t LocalCharacter()
    {
        return Globals::LocalPlayer.Character.Address;
    }

    bool IsPartClass(const std::string& klass)
    {
        return klass == XS("Part").c_str() || klass == XS("MeshPart").c_str() || klass == XS("UnionOperation").c_str() ||
            klass == XS("WedgePart").c_str() || klass == XS("CornerWedgePart").c_str();
    }

    SDK::Instance FindChildCaseInsensitive(const SDK::Instance& inst, const std::string& wanted)
    {
        if (!inst.Address)
            return {};

        std::string lowerWanted = wanted;
        std::transform(lowerWanted.begin(), lowerWanted.end(), lowerWanted.begin(),
            [](unsigned char c) { return (char)std::tolower(c); });

        for (const SDK::Instance& child : inst.Children())
        {
            if (!child.Address)
                continue;
            std::string name = child.Name();
            std::transform(name.begin(), name.end(), name.begin(),
                [](unsigned char c) { return (char)std::tolower(c); });
            if (name == lowerWanted)
                return child;
        }
        return {};
    }

    SDK::Instance FindNamedOnBall(const BallEntity& ball, const char* name)
    {
        SDK::Instance hit = FindChildCaseInsensitive(ball.Hit, name);
        if (hit.Address)
            return hit;
        if (ball.Root.Address && ball.Root.Address != ball.Hit.Address)
            return FindChildCaseInsensitive(ball.Root, name);
        return {};
    }

    SDK::Instance ResolveHitPart(const SDK::Instance& root)
    {
        if (!root.Address)
            return {};

        const std::string klass = root.Class();
        if (IsPartClass(klass))
            return root;

        
        static std::string kNames_s[] = { XS("Ball"), XS("Hitbox"), XS("Handle"), XS("Part"), XS("MeshPart"), XS("HumanoidRootPart") }; static const char* kNames[] = { kNames_s[0].c_str(), kNames_s[1].c_str(), kNames_s[2].c_str(), kNames_s[3].c_str(), kNames_s[4].c_str(), kNames_s[5].c_str() };
        for (const char* n : kNames)
        {
            SDK::Instance c = root.Find_First_Child(n);
            if (c.Address && IsPartClass(c.Class()))
                return c;
        }

        for (const SDK::Instance& child : root.Children())
        {
            if (!child.Address)
                continue;
            if (IsPartClass(child.Class()))
                return child;
            for (const SDK::Instance& nested : child.Children())
            {
                if (nested.Address && IsPartClass(nested.Class()))
                    return nested;
            }
        }
        return {};
    }

    bool LooksLikeBallRoot(const SDK::Instance& inst)
    {
        if (!inst.Address)
            return false;

        const std::string name = inst.Name();
        const std::string klass = inst.Class();
        std::string lower = name;
        std::transform(lower.begin(), lower.end(), lower.begin(),
            [](unsigned char c) { return (char)std::tolower(c); });

        const bool numeric = !name.empty() && std::all_of(name.begin(), name.end(),
            [](unsigned char c) { return std::isdigit(c) != 0; });
        const bool ballName = lower.find(XS("ball").c_str()) != std::string::npos;
        const bool hasTarget =
            FindChildCaseInsensitive(inst, XS("target").c_str()).Address != 0 ||
            FindChildCaseInsensitive(inst, XS("realtarget").c_str()).Address != 0 ||
            FindChildCaseInsensitive(inst, XS("zoomies").c_str()).Address != 0;

        if (IsPartClass(klass) && (numeric || ballName || hasTarget))
            return true;
        if ((klass == XS("Model").c_str() || klass == XS("Folder").c_str() || klass == XS("Configuration").c_str()) &&
            (numeric || ballName || hasTarget))
            return true;
        return false;
    }

    std::vector<BallEntity> ScanBalls()
    {
        std::vector<BallEntity> out;
        std::unordered_set<std::uint64_t> seenRoot;
        std::unordered_set<std::uint64_t> seenHit;
        if (!Globals::Workspace.Address)
            return out;

        auto push = [&](const SDK::Instance& root)
            {
                if (!root.Address || seenRoot.count(root.Address))
                    return;
                SDK::Instance hit = ResolveHitPart(root);
                if (!hit.Address)
                    return;
                if (seenHit.count(hit.Address))
                    return;
                seenRoot.insert(root.Address);
                seenHit.insert(hit.Address);
                out.push_back(BallEntity{ root, hit });
            };

        
        SDK::Instance ballsFolder = Globals::Workspace.Find_First_Child(XS("Balls").c_str());
        if (ballsFolder.Address)
        {
            for (const SDK::Instance& child : ballsFolder.Children())
            {
                if (!child.Address)
                    continue;
                push(child);
                
                if (!LooksLikeBallRoot(child))
                {
                    for (const SDK::Instance& nested : child.Children())
                    {
                        if (LooksLikeBallRoot(nested))
                            push(nested);
                    }
                }
            }
            if (!out.empty())
                return out;
        }

        
        for (const SDK::Instance& child : Globals::Workspace.Children())
        {
            if (!child.Address)
                continue;
            if (LooksLikeBallRoot(child))
                push(child);

            const std::string n = child.Name();
            std::string lower = n;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                [](unsigned char c) { return (char)std::tolower(c); });
            if (lower == XS("alive").c_str() || lower == XS("runtime").c_str() || lower.find(XS("ball").c_str()) != std::string::npos)
            {
                for (const SDK::Instance& nested : child.Children())
                {
                    if (LooksLikeBallRoot(nested))
                        push(nested);
                }
            }
        }
        return out;
    }

    void RefreshBalls(bool force = false)
    {
        const auto now = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> lock(s_ballsMutex);
            if (!force && now - s_lastBallScan < std::chrono::milliseconds(8))
                return;
            s_lastBallScan = now;
        }

        std::vector<BallEntity> balls = ScanBalls();
        {
            std::lock_guard<std::mutex> lock(s_ballsMutex);
            s_cachedBalls = std::move(balls);
        }
    }

    std::vector<BallEntity> Balls()
    {
        std::lock_guard<std::mutex> lock(s_ballsMutex);
        return s_cachedBalls;
    }

    bool ValueTargetsLocal(const SDK::Instance& value)
    {
        if (!value.Address)
            return false;

        const std::uint64_t character = LocalCharacter();
        const std::string klass = value.Class();

        if (klass.find(XS("StringValue").c_str()) != std::string::npos)
        {
            const std::string name = Driver->Read_String(value.Address + Offsets::Misc::Value);
            if (name.empty())
                return false;
            if (!Globals::LocalPlayer.Name.empty() && name == Globals::LocalPlayer.Name)
                return true;
            if (!Globals::LocalPlayer.Display_Name.empty() && name == Globals::LocalPlayer.Display_Name)
                return true;
            return false;
        }

        
        const std::uint64_t ref = Driver->Read<std::uint64_t>(value.Address + Offsets::Misc::Value);
        if (!ref)
            return false;
        if (character && ref == character)
            return true;
        if (Globals::LocalPlayer.Player.Address && ref == Globals::LocalPlayer.Player.Address)
            return true;
        if (Globals::LocalPlayer.HumanoidRootPart.Address && ref == Globals::LocalPlayer.HumanoidRootPart.Address)
            return true;

        
        if (character)
        {
            SDK::Instance pointed(ref);
            for (int i = 0; i < 6 && pointed.Address; ++i)
            {
                if (pointed.Address == character)
                    return true;
                pointed = pointed.Parent();
            }
        }
        return false;
    }

    bool BallTargetsLocal(const BallEntity& ball)
    {
        static std::string kKeys_s[] = { XS("target"), XS("realtarget"), XS("Target"), XS("realTarget"), XS("aimed") }; static const char* kKeys[] = { kKeys_s[0].c_str(), kKeys_s[1].c_str(), kKeys_s[2].c_str(), kKeys_s[3].c_str(), kKeys_s[4].c_str() };
        for (const char* key : kKeys)
        {
            SDK::Instance v = FindNamedOnBall(ball, key);
            if (ValueTargetsLocal(v))
                return true;
        }
        return false;
    }

    bool BallPosition(const BallEntity& ball, SDK::Vector3& out)
    {
        if (!ball.Hit.Address)
            return false;
        out = SDK::Part(ball.Hit.Address).Get_PartPosition();
        return Valid(out);
    }

    SDK::Vector3 BallVelocity(const BallEntity& ball)
    {
        if (!ball.Hit.Address)
            return {};

        SDK::Vector3 velocity = SDK::Part(ball.Hit.Address).Get_Velocity();
        if (std::isnan(velocity.x) || std::isnan(velocity.y) || std::isnan(velocity.z))
            velocity = {};

        SDK::Instance zoomies = FindNamedOnBall(ball, XS("zoomies").c_str());
        if (!zoomies.Address)
            zoomies = FindNamedOnBall(ball, XS("Zoomies").c_str());
        if (zoomies.Address)
        {
            const SDK::Vector3 vectorVelocity =
                Driver->Read<SDK::Vector3>(zoomies.Address + Offsets::Misc::Value);
            if (!std::isnan(vectorVelocity.x) && !std::isnan(vectorVelocity.y) &&
                !std::isnan(vectorVelocity.z) &&
                vectorVelocity.magnitude() >= velocity.magnitude())
            {
                velocity = vectorVelocity;
            }
        }
        return velocity;
    }

    float EffectivePingMs()
    {
        const auto now = std::chrono::steady_clock::now();
        if (now - s_lastPingRead > std::chrono::milliseconds(500))
        {
            s_lastPingRead = now;
            const float live = ReadPingMs();
            if (live >= 0.f)
                s_cachedPingMs = live;
        }
        return s_cachedPingMs;
    }

    Threat FindBestThreat(const SDK::Vector3& local)
    {
        Threat best{};
        const auto now = std::chrono::steady_clock::now();
        const float parryRange = std::max(8.f, Globals::BladeBall::ParryDistance);
        const float minApproach = std::max(0.5f, Globals::BladeBall::MinBallSpeed);
        const float ping = EffectivePingMs();
        const float timingWindow = std::clamp(Globals::BladeBall::ParryTimingMs, 60.f, 500.f) + ping * 0.55f;
        std::vector<std::uint64_t> seen;

        for (const BallEntity& ball : Balls())
        {
            SDK::Vector3 ballPos{};
            if (!BallPosition(ball, ballPos))
                continue;

            const float dist = local.distance(ballPos);
            const float horiz = std::sqrt(
                (ballPos.x - local.x) * (ballPos.x - local.x) +
                (ballPos.z - local.z) * (ballPos.z - local.z));
            const bool targeting = BallTargetsLocal(ball);

            
            if (!targeting && dist > std::max(parryRange * 1.85f, 45.f))
                continue;

            const std::uint64_t key = ball.Root.Address ? ball.Root.Address : ball.Hit.Address;
            seen.push_back(key);

            BallTrack& track = s_tracks[key];
            SDK::Vector3 velocity = BallVelocity(ball);
            if (track.Ready)
            {
                const float dt = std::chrono::duration<float>(now - track.Time).count();
                if (dt > 0.0008f && dt < 0.35f)
                {
                    const SDK::Vector3 sampled = (ballPos - track.Position) / dt;
                    if (sampled.magnitude() > velocity.magnitude() * 0.85f)
                        velocity = sampled;
                }
            }

            track.Position = ballPos;
            track.Velocity = velocity;
            track.Time = now;
            track.Ready = true;

            const SDK::Vector3 toLocal = local - ballPos;
            const SDK::Vector3 dirToLocal = Normalize(toLocal);
            const float speed = velocity.magnitude();
            const float approach = Dot(velocity, dirToLocal);
            const bool movingAtLocal = approach > minApproach;
            const bool movingGenerally = speed > minApproach;

            float tti = FLT_MAX;
            if (movingAtLocal)
                tti = (dist / approach) * 1000.f;
            else if (movingGenerally && dist > 0.01f)
                tti = (dist / speed) * 1000.f;

            
            if (tti < FLT_MAX / 2.f)
                tti = std::max(0.f, tti - ping * 0.45f);

            const bool ultraClose = dist <= std::max(10.f, parryRange * 0.40f);
            const bool inDistance = dist <= parryRange || horiz <= parryRange;
            const bool inTiming = Globals::BladeBall::PredictTiming &&
                (movingAtLocal || (targeting && movingGenerally)) &&
                tti <= timingWindow &&
                dist <= parryRange * 2.4f;
            const bool nearAndAimed = targeting && dist <= parryRange * 1.35f;

            if (!ultraClose && !inDistance && !inTiming && !nearAndAimed)
                continue;

            
            if (!targeting && !ultraClose && !(inTiming && movingAtLocal))
                continue;

            const bool better = !best.Valid ||
                (targeting && !best.Targeting) ||
                (targeting == best.Targeting && tti < best.TimeToImpactMs) ||
                (targeting == best.Targeting && tti == best.TimeToImpactMs && dist < best.Distance);

            if (better)
            {
                best.Valid = true;
                best.Targeting = targeting;
                best.Address = key;
                best.Distance = dist;
                best.Speed = speed;
                best.ApproachSpeed = approach;
                best.TimeToImpactMs = tti;
                best.HorizDist = horiz;
            }
        }

        for (auto it = s_tracks.begin(); it != s_tracks.end();)
        {
            const bool stillSeen = std::find(seen.begin(), seen.end(), it->first) != seen.end();
            const auto age = std::chrono::duration_cast<std::chrono::seconds>(now - it->second.Time).count();
            if (!stillSeen && age > 1)
                it = s_tracks.erase(it);
            else
                ++it;
        }

        return best;
    }

    HWND RobloxWindow()
    {
        HWND hwnd = FindWindowA(nullptr, XS("Roblox").c_str());
        if (hwnd)
            return hwnd;
        return FindWindowA(XS("WINDOWSCLIENT").c_str(), nullptr);
    }

    bool RobloxFocused()
    {
        const HWND rbx = RobloxWindow();
        if (!rbx)
            return false;
        const HWND fg = GetForegroundWindow();
        return fg == rbx || GetAncestor(fg, GA_ROOT) == rbx;
    }

    void SendParryInput()
    {
        
        
        INPUT mouse[2]{};
        mouse[0].type = INPUT_MOUSE;
        mouse[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        mouse[1].type = INPUT_MOUSE;
        mouse[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, mouse, sizeof(INPUT));

        if (Globals::BladeBall::PressF)
        {
            INPUT keys[2]{};
            keys[0].type = INPUT_KEYBOARD;
            keys[0].ki.wVk = 'F';
            keys[0].ki.wScan = MapVirtualKeyA('F', MAPVK_VK_TO_VSC);
            keys[1] = keys[0];
            keys[1].ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(2, keys, sizeof(INPUT));
        }

        if (HWND hwnd = RobloxWindow())
        {
            PostMessageA(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(8, 8));
            PostMessageA(hwnd, WM_LBUTTONUP, 0, MAKELPARAM(8, 8));
            if (Globals::BladeBall::PressF)
            {
                PostMessageA(hwnd, WM_KEYDOWN, 'F', 0);
                PostMessageA(hwnd, WM_KEYUP, 'F', 0);
            }
        }
    }

    void Parry(int count)
    {
        count = std::clamp(count, 1, 6);
        for (int i = 0; i < count; ++i)
        {
            SendParryInput();
            if (i + 1 < count)
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        s_lastParry = std::chrono::steady_clock::now();
    }

    bool ShouldParry(const Threat& threat, long long sinceMs, int cooldownMs)
    {
        if (!threat.Valid)
            return false;

        const float timingWindow = std::clamp(Globals::BladeBall::ParryTimingMs, 60.f, 500.f) +
            EffectivePingMs() * 0.55f;
        const float range = std::max(8.f, Globals::BladeBall::ParryDistance);

        const bool danger =
            threat.Distance <= 14.f ||
            threat.TimeToImpactMs <= 70.f ||
            (threat.Targeting && threat.TimeToImpactMs <= timingWindow * 0.55f);

        const bool timed =
            Globals::BladeBall::PredictTiming &&
            threat.TimeToImpactMs <= timingWindow &&
            (threat.ApproachSpeed > 1.f || threat.Speed > 8.f);

        const bool ranged =
            threat.Distance <= range &&
            (threat.Targeting || threat.ApproachSpeed > Globals::BladeBall::MinBallSpeed);

        if (!(danger || timed || ranged))
            return false;

        if (sinceMs >= cooldownMs)
            return true;

        
        if (danger && sinceMs >= 2)
            return true;

        
        if (threat.Address != 0 && threat.Address != s_lastThreat && sinceMs >= 4)
            return true;

        return Globals::BladeBall::ClashMode && danger && sinceMs >= 1;
    }

    ImU32 Color(const float col[4])
    {
        return ImGui::ColorConvertFloat4ToU32(ImVec4(col[0], col[1], col[2], col[3]));
    }

    ImU32 ColorAlpha(const float col[4], float alpha)
    {
        return ImGui::ColorConvertFloat4ToU32(ImVec4(col[0], col[1], col[2], std::clamp(col[3] * alpha, 0.f, 1.f)));
    }
}

bool IsBladeBall()
{
    const std::uint64_t place = Globals::GameID;
    const std::uint64_t latched = s_latched_game.load(std::memory_order_relaxed);

    if (place == kPlaceId || latched == kPlaceId)
    {
        s_detected.store(true, std::memory_order_relaxed);
        return true;
    }

    if (Read_Universe_Id() == kUniverseId)
    {
        s_detected.store(true, std::memory_order_relaxed);
        return true;
    }

    const bool ok = s_detected.load(std::memory_order_relaxed);
    return ok;
}

void NotifyPlace(std::uint64_t placeId)
{
    s_latched_game.store(placeId, std::memory_order_relaxed);
    if (placeId == 0)
        s_detected.store(false, std::memory_order_relaxed);
    else if (placeId == kPlaceId)
        s_detected.store(true, std::memory_order_relaxed);
    else if (Read_Universe_Id() == kUniverseId)
        s_detected.store(true, std::memory_order_relaxed);
    else
        s_detected.store(false, std::memory_order_relaxed);
}

void RunService()
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    for (;;)
    {

        if (!IsBladeBall())
        {
            s_lastThreat = 0;
            s_parryBurstLeft = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            continue;
        }

        if (!Globals::BladeBall::AutoParry)
        {
            s_lastThreat = 0;
            s_parryBurstLeft = 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
            continue;
        }

        RefreshBalls(false);

        const SDK::Vector3 local = LocalPosition();
        if (!Valid(local))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }

        const Threat threat = FindBestThreat(local);
        const auto now = std::chrono::steady_clock::now();
        const auto since = std::chrono::duration_cast<std::chrono::milliseconds>(now - s_lastParry).count();

        int cooldown = (int)std::max(1.f, Globals::BladeBall::ParryCooldownMs);
        if (threat.Valid)
        {
            if (threat.Distance <= 8.f || threat.TimeToImpactMs <= 40.f)
                cooldown = 1;
            else if (threat.Distance <= 16.f || threat.TimeToImpactMs <= 85.f)
                cooldown = std::min(cooldown, 4);
            else if (threat.ApproachSpeed >= 100.f || threat.Speed >= 120.f)
                cooldown = std::min(cooldown, 12);
            else if (Globals::BladeBall::ClashMode)
                cooldown = std::min(cooldown, 8);
        }

        if (ShouldParry(threat, since, cooldown))
        {
            
            if (!RobloxFocused())
            {
                if (HWND hwnd = RobloxWindow())
                    SetForegroundWindow(hwnd);
            }

            const bool danger = threat.Distance <= 14.f || threat.TimeToImpactMs <= 70.f;
            const bool fast = threat.ApproachSpeed > 90.f || threat.Speed > 110.f || threat.TimeToImpactMs <= 95.f;
            int clicks = 1;
            if (Globals::BladeBall::ClashMode)
                clicks = danger ? 4 : 2;
            else if (danger || fast)
                clicks = 3;
            else if (threat.Targeting)
                clicks = 2;

            Parry(clicks);
            s_lastThreat = threat.Address;
            s_parryBurstLeft = danger ? 3 : 0;
        }
        else if (s_parryBurstLeft > 0 && threat.Valid && since >= 2)
        {
            Parry(1);
            --s_parryBurstLeft;
        }

        if (!threat.Valid)
            s_lastThreat = 0;

        std::this_thread::sleep_for(std::chrono::milliseconds(threat.Valid ? 1 : 3));
    }
}

void RenderEsp()
{
    if (!IsBladeBall())
    {
        return;
    }
    if (!Globals::BladeBall::BallEsp && !Globals::BladeBall::DrawParryRange)
    {
        return;
    }

    const SDK::Vector3 local = LocalPosition();
    if (!Valid(local) || !Globals::VisualEngine.Address)
    {
        return;
    }

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const float range = std::max(1.f, Globals::BladeBall::ParryDistance);

    if (Globals::BladeBall::DrawParryRange)
    {
        constexpr int kSegments = 64;
        ImVec2 points[kSegments + 1]{};
        int count = 0;
        bool closed = true;
        const float pulse = (sinf((float)ImGui::GetTime() * 4.2f) + 1.f) * .5f;

        for (int i = 0; i <= kSegments; ++i)
        {
            const float a = (float)i / (float)kSegments * 6.28318530718f;
            const SDK::Vector3 point{
                local.x + cosf(a) * range,
                local.y,
                local.z + sinf(a) * range
            };
            SDK::Vector2 screen = Globals::VisualEngine.World_To_Screen(point);
            if (screen.x <= -0.5f || screen.y <= -0.5f)
            {
                closed = false;
                continue;
            }
            points[count++] = { screen.x, screen.y };
        }

        if (count > 1)
        {
            const ImDrawFlags flags = closed ? ImDrawFlags_Closed : ImDrawFlags_None;
            dl->AddPolyline(points, count, ColorAlpha(Globals::BladeBall::ParryRangeColor, .13f + pulse * .05f),
                flags, 7.5f);
            dl->AddPolyline(points, count, ColorAlpha(Globals::BladeBall::ParryRangeColor, .28f),
                flags, 3.2f);
            dl->AddPolyline(points, count, Color(Globals::BladeBall::ParryRangeColor),
                flags, 1.25f);
        }
    }

    if (!Globals::BladeBall::BallEsp)
    {
        return;
    }

    RefreshBalls();

    SDK::Vector2 localScreen = Globals::VisualEngine.World_To_Screen(local);
    if (localScreen.x <= -0.5f || localScreen.y <= -0.5f)
    {
        return;
    }

    const ImU32 lineColor = Color(Globals::BladeBall::BallEspColor);
    const ImU32 lineGlow = ColorAlpha(Globals::BladeBall::BallEspColor, .22f);
    const ImU32 aimColor = IM_COL32(255, 60, 60, 255);
    for (const BallEntity& ball : Balls())
    {
        SDK::Vector3 ballPos{};
        if (!BallPosition(ball, ballPos))
            continue;

        SDK::Vector2 ballScreen = Globals::VisualEngine.World_To_Screen(ballPos);
        if (ballScreen.x <= -0.5f || ballScreen.y <= -0.5f)
            continue;

        const bool aimed = BallTargetsLocal(ball);
        const ImU32 col = aimed ? aimColor : lineColor;
        const ImU32 glow = aimed ? IM_COL32(255, 60, 60, 60) : lineGlow;
        dl->AddLine({ localScreen.x, localScreen.y }, { ballScreen.x, ballScreen.y }, glow, 5.f);
        dl->AddLine({ localScreen.x, localScreen.y }, { ballScreen.x, ballScreen.y }, col, 1.6f);
        dl->AddCircleFilled({ ballScreen.x, ballScreen.y }, 7.f, glow, 24);
        dl->AddCircleFilled({ ballScreen.x, ballScreen.y }, 3.8f, col, 18);
    }
}

float ReadPingMs()
{
    float out = -1.f;
    if (!Globals::Datamodel.Address || !Driver || !Driver->Get_Handle())
    {
        return out;
    }

    auto Find_Ping = [](SDK::Instance root, int depth, auto&& self) -> SDK::Instance
    {
        if (!root.Address || depth > 6)
            return {};
        for (auto child : root.Children())
        {
            if (!child.Address)
                continue;
            const std::string n = child.Name();
            if (_stricmp(n.c_str(), XS("Ping").c_str()) == 0 ||
                _stricmp(n.c_str(), XS("Data Ping").c_str()) == 0 ||
                _stricmp(n.c_str(), XS("DataPing").c_str()) == 0)
                return child;
            SDK::Instance nested = self(child, depth + 1, self);
            if (nested.Address)
                return nested;
        }
        return {};
    };

    SDK::Instance stats = Globals::Datamodel.Find_First_Child_Of_Class(XS("Stats").c_str());
    if (!stats.Address)
        stats = Globals::Datamodel.Find_First_Child(XS("Stats").c_str());
    if (!stats.Address)
    {
        return out;
    }

    SDK::Instance ping_inst = Find_Ping(stats, 0, Find_Ping);
    if (ping_inst.Address)
    {
        const double v = Driver->Read<double>(ping_inst.Address + Offsets::StatsItem::Value);
        if (v > 0.0 && v < 5000.0)
            out = (v < 10.0) ? (float)(v * 1000.0) : (float)v;
    }
    return out;
}

void ApplyBestSettings()
{
    float ping = ReadPingMs();
    if (ping < 0.f)
        ping = 70.f;
    ping = std::clamp(ping, 15.f, 300.f);
    s_cachedPingMs = ping;

    Globals::BladeBall::PredictTiming = true;
    Globals::BladeBall::PressF = true;
    Globals::BladeBall::ClashMode = ping >= 100.f;
    Globals::BladeBall::BallEsp = true;
    Globals::BladeBall::DrawParryRange = true;
    Globals::BladeBall::MinBallSpeed = 2.f;

    
    if (ping < 45.f)
    {
        Globals::BladeBall::ParryDistance = 28.f;
        Globals::BladeBall::ParryTimingMs = 175.f;
        Globals::BladeBall::ParryCooldownMs = 18.f;
        Globals::BladeBall::ClashMode = false;
    }
    else if (ping < 80.f)
    {
        Globals::BladeBall::ParryDistance = 34.f;
        Globals::BladeBall::ParryTimingMs = 220.f;
        Globals::BladeBall::ParryCooldownMs = 12.f;
    }
    else if (ping < 120.f)
    {
        Globals::BladeBall::ParryDistance = 44.f;
        Globals::BladeBall::ParryTimingMs = 280.f;
        Globals::BladeBall::ParryCooldownMs = 6.f;
        Globals::BladeBall::ClashMode = true;
    }
    else
    {
        Globals::BladeBall::ParryDistance = 58.f;
        Globals::BladeBall::ParryTimingMs = 360.f;
        Globals::BladeBall::ParryCooldownMs = 3.f;
        Globals::BladeBall::ClashMode = true;
    }
}
}

#pragma optimize("", on)
