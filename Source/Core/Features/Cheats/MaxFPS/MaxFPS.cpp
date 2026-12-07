#include "MaxFPS.h"

#include <chrono>
#include <thread>

#include "Globals.hxx"
#include "Engine/Offsets/Offsets.h"
#include "../../../../Driver/Driver.h"

#pragma optimize("", off)

namespace MaxFPS
{
    
    
    void RunService()
    {

        int last_max_fps = -1;

        while (true)
        {

            if (!Driver || !Driver->Get_Handle())
            {
                last_max_fps = -1;
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                continue;
            }

            if (!Globals::Settings::MaxFPS_Enabled)
            {
                last_max_fps = -1;
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            const int max_fps = Globals::Settings::MaxFPS_Value;
            if (max_fps == last_max_fps)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            last_max_fps = max_fps;

            if (max_fps <= 0)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            const std::uintptr_t base = Driver->Get_Module();
            if (!base)
            {
                last_max_fps = -1;
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            const std::uintptr_t task_scheduler =
                Driver->Read<std::uintptr_t>(base + Offsets::TaskScheduler::Pointer);
            if (!task_scheduler || task_scheduler < 0x10000)
            {
                last_max_fps = -1;
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }

            Driver->Write<double>(
                task_scheduler + Offsets::TaskScheduler::MaxFPS,
                1.0 / static_cast<double>(max_fps));

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

    }
}

#pragma optimize("", on)
