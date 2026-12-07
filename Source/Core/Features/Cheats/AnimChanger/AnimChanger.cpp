#include "AnimChanger.h"

#include <Windows.h>
#include <thread>
#include <chrono>
#include <string>
#include <algorithm>

#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"
#include "Core/WebAuth/skStr.h"


#pragma optimize("", off)

namespace AnimChanger
{
    namespace
    {
        constexpr int kPackCount = 11;

        const std::string kRunIds[kPackCount] = {
            "",
            XS("http://www.roblox.com/asset/?id=616163682").c_str(),
            XS("http://www.roblox.com/asset/?id=656118852").c_str(),
            XS("http://www.roblox.com/asset/?id=616140816").c_str(),
            XS("http://www.roblox.com/asset/?id=616010382").c_str(),
            XS("http://www.roblox.com/asset/?id=742638842").c_str(),
            XS("http://www.roblox.com/asset/?id=616117076").c_str(),
            XS("http://www.roblox.com/asset/?id=845386501").c_str(),
            XS("http://www.roblox.com/asset/?id=782842708").c_str(),
            XS("http://www.roblox.com/asset/?id=5319844329").c_str(),
            XS("http://www.roblox.com/asset/?id=10921320299").c_str(),
        };

        const std::string kWalkIds[kPackCount] = {
            "",
            XS("http://www.roblox.com/asset/?id=616168032").c_str(),
            XS("http://www.roblox.com/asset/?id=656121766").c_str(),
            XS("http://www.roblox.com/asset/?id=616146177").c_str(),
            XS("http://www.roblox.com/asset/?id=616013216").c_str(),
            XS("http://www.roblox.com/asset/?id=742640026").c_str(),
            XS("http://www.roblox.com/asset/?id=616122287").c_str(),
            XS("http://www.roblox.com/asset/?id=845403856").c_str(),
            XS("http://www.roblox.com/asset/?id=782843345").c_str(),
            XS("http://www.roblox.com/asset/?id=5319847204").c_str(),
            XS("http://www.roblox.com/asset/?id=10921326949").c_str(),
        };

        const std::string kJumpIds[kPackCount] = {
            "",
            XS("http://www.roblox.com/asset/?id=616161997").c_str(),
            XS("http://www.roblox.com/asset/?id=656117878").c_str(),
            XS("http://www.roblox.com/asset/?id=616139451").c_str(),
            XS("http://www.roblox.com/asset/?id=616008936").c_str(),
            XS("http://www.roblox.com/asset/?id=742637942").c_str(),
            XS("http://www.roblox.com/asset/?id=616115533").c_str(),
            XS("http://www.roblox.com/asset/?id=845398858").c_str(),
            XS("http://www.roblox.com/asset/?id=782847020").c_str(),
            XS("http://www.roblox.com/asset/?id=5319845932").c_str(),
            XS("http://www.roblox.com/asset/?id=10921323553").c_str(),
        };

        const std::string kFallIds[kPackCount] = {
            "",
            XS("http://www.roblox.com/asset/?id=616157476").c_str(),
            XS("http://www.roblox.com/asset/?id=656115606").c_str(),
            XS("http://www.roblox.com/asset/?id=616134815").c_str(),
            XS("http://www.roblox.com/asset/?id=616005863").c_str(),
            XS("http://www.roblox.com/asset/?id=742637151").c_str(),
            XS("http://www.roblox.com/asset/?id=616118211").c_str(),
            XS("http://www.roblox.com/asset/?id=845396048").c_str(),
            XS("http://www.roblox.com/asset/?id=782846423").c_str(),
            XS("http://www.roblox.com/asset/?id=5319839762").c_str(),
            XS("http://www.roblox.com/asset/?id=10921321317").c_str(),
        };

        const std::string kIdle1Ids[kPackCount] = {
            "",
            XS("http://www.roblox.com/asset/?id=616158929").c_str(),
            XS("http://www.roblox.com/asset/?id=656117400").c_str(),
            XS("http://www.roblox.com/asset/?id=616136790").c_str(),
            XS("http://www.roblox.com/asset/?id=616006778").c_str(),
            XS("http://www.roblox.com/asset/?id=742637544").c_str(),
            XS("http://www.roblox.com/asset/?id=616111295").c_str(),
            XS("http://www.roblox.com/asset/?id=845397899").c_str(),
            XS("http://www.roblox.com/asset/?id=782841498").c_str(),
            XS("http://www.roblox.com/asset/?id=5319828216").c_str(),
            XS("http://www.roblox.com/asset/?id=10921315373").c_str(),
        };

        const std::string kClimbIds[kPackCount] = {
            "",
            XS("http://www.roblox.com/asset/?id=616156119").c_str(),
            XS("http://www.roblox.com/asset/?id=656114359").c_str(),
            XS("http://www.roblox.com/asset/?id=616133594").c_str(),
            XS("http://www.roblox.com/asset/?id=616003713").c_str(),
            XS("http://www.roblox.com/asset/?id=742636889").c_str(),
            XS("http://www.roblox.com/asset/?id=616120861").c_str(),
            XS("http://www.roblox.com/asset/?id=845392038").c_str(),
            XS("http://www.roblox.com/asset/?id=782843869").c_str(),
            XS("http://www.roblox.com/asset/?id=5319816685").c_str(),
            XS("http://www.roblox.com/asset/?id=10921318498").c_str(),
        };

        const std::string kSwimIds[kPackCount] = {
            "",
            XS("http://www.roblox.com/asset/?id=616165109").c_str(),
            XS("http://www.roblox.com/asset/?id=656119721").c_str(),
            XS("http://www.roblox.com/asset/?id=616143378").c_str(),
            XS("http://www.roblox.com/asset/?id=616011509").c_str(),
            XS("http://www.roblox.com/asset/?id=742639220").c_str(),
            XS("http://www.roblox.com/asset/?id=616119360").c_str(),
            XS("http://www.roblox.com/asset/?id=845401742").c_str(),
            XS("http://www.roblox.com/asset/?id=782845186").c_str(),
            XS("http://www.roblox.com/asset/?id=5319850266").c_str(),
            XS("http://www.roblox.com/asset/?id=10921325269").c_str(),
        };

        int Clamp_Pack(int index)
        {
            const int clamped = std::clamp(index, 0, kPackCount - 1);
            return clamped;
        }

        void Write_Anim(const SDK::Instance& anim_instance, const std::string ids[], int pack)
        {
            if (anim_instance.Address && Driver && Driver->Get_Handle())
            {
                const int index = Clamp_Pack(pack);
                if (index != 0)
                    Driver->Write_String(anim_instance.Address + Offsets::Misc::AnimationId, ids[index]);
            }
        }
    }

    void RunService()
    {
        while (true)
        {
            if (!Globals::Settings::AnimationChanger_Enabled || !Driver || !Driver->Get_Handle())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            const std::uint64_t character = Globals::LocalPlayer.Character.Address;
            if (!character)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            const SDK::Instance animate = SDK::Instance(character).Find_First_Child(XS("Animate").c_str());
            if (!animate.Address)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            Write_Anim(animate.Find_First_Child(XS("run").c_str()).Find_First_Child(XS("RunAnim").c_str()), kRunIds, Globals::Settings::Animation_Run);
            Write_Anim(animate.Find_First_Child(XS("walk").c_str()).Find_First_Child(XS("WalkAnim").c_str()), kWalkIds, Globals::Settings::Animation_Walk);
            Write_Anim(animate.Find_First_Child(XS("jump").c_str()).Find_First_Child(XS("JumpAnim").c_str()), kJumpIds, Globals::Settings::Animation_Jump);
            Write_Anim(animate.Find_First_Child(XS("fall").c_str()).Find_First_Child(XS("FallAnim").c_str()), kFallIds, Globals::Settings::Animation_Fall);
            Write_Anim(animate.Find_First_Child(XS("idle").c_str()).Find_First_Child(XS("Animation1").c_str()), kIdle1Ids, Globals::Settings::Animation_Idle1);
            Write_Anim(animate.Find_First_Child(XS("climb").c_str()).Find_First_Child(XS("ClimbAnim").c_str()), kClimbIds, Globals::Settings::Animation_Climb);
            Write_Anim(animate.Find_First_Child(XS("swim").c_str()).Find_First_Child(XS("SwimAnim").c_str()), kSwimIds, Globals::Settings::Animation_Swim);

            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        }
    }
}

#pragma optimize("", on)
