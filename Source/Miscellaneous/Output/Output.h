#pragma once
#include <windows.h>
#include <cstdio>
#include <ctime>
#include <string>
#include <utility>
#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"

namespace Output
{
    inline void Enable_Vt()
    {
        HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        GetConsoleMode(h, &mode);
        mode |= 0x0004;
        SetConsoleMode(h, mode);
    }

    inline std::string Timestamp()
    {
        std::time_t t = std::time(nullptr);
        std::tm bt{};
        localtime_s(&bt, &t);
        char buf[16]{};
        std::snprintf(buf, sizeof(buf), XS("[%02d:%02d:%02d]").c_str(), bt.tm_hour, bt.tm_min, bt.tm_sec);
        return std::string(buf);
    }

    inline void Write_Prefix(const char* color, const char* tag)
    {
        auto ts = Timestamp();
        std::printf(XS("%s %s[%s] ").c_str(), ts.c_str(), color, tag);
        fflush(stdout);
    }

    inline const char* Accent_Color()
    {
        static char buf[32];
        int r = static_cast<int>(Globals::Settings::UI_Accent[0] * 255.f + 0.5f);
        int g = static_cast<int>(Globals::Settings::UI_Accent[1] * 255.f + 0.5f);
        int b = static_cast<int>(Globals::Settings::UI_Accent[2] * 255.f + 0.5f);
        if (r < 0) r = 0; else if (r > 255) r = 255;
        if (g < 0) g = 0; else if (g > 255) g = 255;
        if (b < 0) b = 0; else if (b > 255) b = 255;
        std::snprintf(buf, sizeof(buf), XS("\033[38;2;%d;%d;%dm").c_str(), r, g, b);
        return buf;
    }

    template<typename... A>
    inline void VFormat(const char* fmt, A&&... args)
    {
        std::printf(fmt, std::forward<A>(args)...);
        std::printf(XS("\033[0m\n").c_str());
        fflush(stdout);
    }

    template<typename... A>
    inline void Info(const char* fmt, A&&... args)
    {
        Write_Prefix(XS("\033[38;2;130;143;168m").c_str(), XS("INFO").c_str());
        VFormat(fmt, std::forward<A>(args)...);
    }

    template<typename... A>
    inline void Debug(const char* fmt, A&&... args)
    {
        Write_Prefix(XS("\033[38;2;130;143;168m").c_str(), XS("DEBUG").c_str());
        VFormat(fmt, std::forward<A>(args)...);
    }

    template<typename... A>
    inline void Warning(const char* fmt, A&&... args)
    {
        Write_Prefix(XS("\033[93m").c_str(), XS("WARN").c_str());
        VFormat(fmt, std::forward<A>(args)...);
    }

    template<typename... A>
    inline void Error(const char* fmt, A&&... args)
    {
        Write_Prefix(XS("\033[91m").c_str(), XS("ERROR").c_str());
        VFormat(fmt, std::forward<A>(args)...);
    }

    template<typename... A>
    inline void Success(const char* fmt, A&&... args)
    {
        Write_Prefix(XS("\033[92m").c_str(), XS(" OK ").c_str());
        VFormat(fmt, std::forward<A>(args)...);
    }

    template<typename... A>
    inline void Fang(const char* fmt, A&&... args)
    {
        Write_Prefix(Accent_Color(), XS("Module").c_str());
        VFormat(fmt, std::forward<A>(args)...);
    }
}
