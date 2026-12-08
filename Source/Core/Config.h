#pragma once

#include <Windows.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstring>
#include <cctype>

#include "Globals.hxx"
#include "Core/WebAuth/skStr.h"
#include "Core/Features/Cheats/Rivals/SkinChanger/SkinChanger.h"
#include "Core/Features/Cheats/SkinChanger/SkinChanger.h"

namespace fs = std::filesystem;

namespace ConfigManager
{
    inline void MigrateIniInto(const fs::path& fromDir, const fs::path& toDir)
    {
        std::error_code ec;
        if (!fs::exists(fromDir, ec) || !fs::is_directory(fromDir, ec))
            return;
        for (fs::directory_iterator it(fromDir, ec), end; it != end && !ec; it.increment(ec))
        {
            if (ec) break;
            const fs::path& p = it->path();
            if (!it->is_regular_file(ec) || ec) continue;
            const std::string ext = p.extension().string();
            const bool is_ini = _stricmp(ext.c_str(), XS(".ini").c_str()) == 0;
            const bool is_cfg = _stricmp(ext.c_str(), XS(".cfg").c_str()) == 0;
            if (!is_ini && !is_cfg)
                continue;
            // Skip meta pointer files
            const std::string stem = p.stem().string();
            if (_stricmp(stem.c_str(), XS("last").c_str()) == 0 || stem == XS(".last").c_str() || stem == XS("_last").c_str())
                continue;

            // Always land as .cfg in the destination.
            fs::path dest = toDir / (p.stem().string() + XS(".cfg").c_str());
            if (p == dest)
                continue;
            if (fs::exists(dest, ec))
            {
                if (is_ini)
                    fs::remove(p, ec); // drop duplicate legacy .ini
            }
            else if (is_ini || fromDir != toDir)
            {
                fs::rename(p, dest, ec);
            }
            ec.clear();
        }
    }

    // Convert leftover .ini configs in the active folder to .cfg.
    inline void MigrateLocalIniToCfg(const fs::path& dir)
    {
        std::error_code ec;
        if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec))
            return;
        for (fs::directory_iterator it(dir, ec), end; it != end && !ec; it.increment(ec))
        {
            if (ec) break;
            const fs::path& p = it->path();
            if (!it->is_regular_file(ec) || ec) continue;
            if (_stricmp(p.extension().string().c_str(), XS(".ini").c_str()) != 0)
                continue;
            const std::string stem = p.stem().string();
            if (_stricmp(stem.c_str(), XS("last").c_str()) == 0)
                continue;
            fs::path dest = dir / (stem + XS(".cfg").c_str());
            if (fs::exists(dest, ec))
                fs::remove(p, ec);
            else
                fs::rename(p, dest, ec);
            ec.clear();
        }
    }

    // Create %APPDATA%\Module\{config,configs,themes,spotify_themes,info}
    // and %LOCALAPPDATA%\Module on every launch.
    inline void EnsureModuleFolders()
    {
        auto mk_tree = [](const char* env_name, bool full_tree)
        {
            char* env = nullptr;
            size_t n = 0;
            if (_dupenv_s(&env, &n, env_name) != 0 || !env || !env[0])
            {
                if (env) free(env);
                return;
            }
            std::string root = std::string(env) + "\\Module";
            free(env);
            CreateDirectoryA(root.c_str(), nullptr);
            if (full_tree)
            {
                static const char* kSubs[] = {
                    "config", "configs", "themes", "spotify_themes", "info"
                };
                for (const char* sub : kSubs)
                    CreateDirectoryA((root + "\\" + sub).c_str(), nullptr);

                const std::string info = root + "\\info\\README.txt";
                if (GetFileAttributesA(info.c_str()) == INVALID_FILE_ATTRIBUTES)
                {
                    FILE* f = nullptr;
                    if (fopen_s(&f, info.c_str(), "wb") == 0 && f)
                    {
                        static const char msg[] =
                            "Module data folder\r\n"
                            "------------------\r\n"
                            "config\\          saved configs\r\n"
                            "configs\\         config aliases\r\n"
                            "themes\\          menu / custom themes\r\n"
                            "spotify_themes\\  Spotify menu art\r\n"
                            "info\\            notes / version\r\n";
                        fwrite(msg, 1, sizeof msg - 1, f);
                        fclose(f);
                    }
                }
            }
        };
        mk_tree("APPDATA", true);
        mk_tree("LOCALAPPDATA", false);
        CreateDirectoryA(".\\Module", nullptr);
        CreateDirectoryA(".\\Module\\config", nullptr);
        CreateDirectoryA(".\\Module\\spotify_themes", nullptr);
    }

    inline std::string GetConfigDir()
    {
        EnsureModuleFolders();
        try
        {
            char* appdata = nullptr;
            size_t size = 0;
            const std::string _appdata_env = XS("APPDATA");
            if (_dupenv_s(&appdata, &size, _appdata_env.c_str()) == 0 && appdata)
            {
                const std::string brand = XS("Module");
                const std::string cfg = XS("config");
                fs::path root = fs::path(appdata) / brand;
                fs::path dir = root / cfg;
                free(appdata);
                std::error_code ec;
                CreateDirectoryA(root.string().c_str(), nullptr);
                CreateDirectoryA(dir.string().c_str(), nullptr);
                if (!fs::exists(dir, ec))
                    fs::create_directories(dir, ec);
                MigrateIniInto(root, dir);
                MigrateLocalIniToCfg(dir);
                return dir.string() + "\\";
            }
        }
        catch (...)
        {
        }
        try
        {
            const std::string brand = XS("Module");
            const std::string cfg = XS("config");
            fs::path base = fs::path(XS(".\\").c_str());
            fs::path root = base / brand;
            fs::path fallback = root / cfg;
            std::error_code ec;
            CreateDirectoryA(root.string().c_str(), nullptr);
            CreateDirectoryA(fallback.string().c_str(), nullptr);
            if (!fs::exists(fallback, ec))
                fs::create_directories(fallback, ec);
            MigrateIniInto(root, fallback);
            MigrateLocalIniToCfg(fallback);
            return fallback.string() + "\\";
        }
        catch (...)
        {
            CreateDirectoryA(".\\Module", nullptr);
            CreateDirectoryA(".\\Module\\config", nullptr);
            return XS(".\\Module\\config\\").c_str();
        }
    }

    // Bump when config key layout changes; Load upgrades older files in-place.
    inline constexpr int kConfigFormatVersion = 2;

    inline std::string SanitizeName(std::string name)
    {
        while (!name.empty() && (name.front() == ' ' || name.front() == '\t'))
            name.erase(name.begin());
        while (!name.empty() && (name.back() == ' ' || name.back() == '\t'))
            name.pop_back();

        std::string out;
        out.reserve(name.size());
        for (unsigned char c : name)
        {
            if (std::isalnum(c) || c == '_' || c == '-' || c == ' ')
                out.push_back((char)c);
        }
        if (out.size() > 48)
            out.resize(48);
        return out;
    }

    inline std::string ConfigExt()
    {
        return XS(".cfg").c_str();
    }

    inline std::string LastConfigFile()
    {
        // Meta pointer (not a user config). Avoid "last.cfg" colliding with a config named last.
        return GetConfigDir() + XS(".last").c_str();
    }

    inline void MigrateLastPointer()
    {
        const std::string neu = LastConfigFile();
        const std::string old = GetConfigDir() + XS("last.cfg").c_str();
        if (GetFileAttributesA(neu.c_str()) != INVALID_FILE_ATTRIBUTES)
            return;
        if (GetFileAttributesA(old.c_str()) == INVALID_FILE_ATTRIBUTES)
            return;
        MoveFileA(old.c_str(), neu.c_str());
    }

    inline void SetLastConfigName(const std::string& raw_name)
    {
        MigrateLastPointer();
        const std::string name = SanitizeName(raw_name);
        const std::string path = LastConfigFile();
        if (name.empty())
        {
            DeleteFileA(path.c_str());
            return;
        }
        HANDLE f = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE)
            return;
        DWORD written = 0;
        WriteFile(f, name.data(), (DWORD)name.size(), &written, nullptr);
        CloseHandle(f);
    }

    inline std::string GetLastConfigName()
    {
        MigrateLastPointer();
        const std::string path = LastConfigFile();
        HANDLE f = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE)
            return {};
        char buf[64]{};
        DWORD read = 0;
        ReadFile(f, buf, sizeof(buf) - 1, &read, nullptr);
        CloseHandle(f);
        return SanitizeName(std::string(buf, read));
    }

    inline bool IsConfigFile(const fs::path& p)
    {
        const std::string ext = p.extension().string();
        if (_stricmp(ext.c_str(), XS(".cfg").c_str()) == 0)
        {
            const std::string stem = p.stem().string();
            // Skip meta pointer leftovers
            return _stricmp(stem.c_str(), XS("last").c_str()) != 0 && stem != XS(".last").c_str() && stem != XS("_last").c_str();
        }
        return _stricmp(ext.c_str(), XS(".ini").c_str()) == 0; // legacy readable until migrated
    }

    inline std::string FindNewestConfigName()
    {
        try
        {
            const fs::path dir = GetConfigDir();
            std::error_code ec;
            if (!fs::exists(dir, ec))
                return {};
            std::string best;
            fs::file_time_type bestTime{};
            bool have = false;
            for (fs::directory_iterator it(dir, ec), end; it != end && !ec; it.increment(ec))
            {
                if (!it->is_regular_file(ec) || ec || !IsConfigFile(it->path()))
                    continue;
                const auto wt = it->last_write_time(ec);
                if (ec) { ec.clear(); continue; }
                if (!have || wt > bestTime)
                {
                    have = true;
                    bestTime = wt;
                    best = it->path().stem().string();
                }
            }
            return SanitizeName(best);
        }
        catch (...)
        {
            return {};
        }
    }

    inline bool FindConfigFile(const std::string& raw_name, std::string& out_path, std::string& out_stem)
    {
        out_path.clear();
        out_stem.clear();
        const std::string want = SanitizeName(raw_name);
        std::string trimmed = raw_name;
        while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t'))
            trimmed.erase(trimmed.begin());
        while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t'))
            trimmed.pop_back();
        if (want.empty() && trimmed.empty())
            return false;

        try
        {
            const fs::path dir = GetConfigDir();
            MigrateLocalIniToCfg(dir);
            std::error_code ec;

            auto try_path = [&](const std::string& stem) -> bool
            {
                if (stem.empty())
                    return false;
                fs::path p = dir / (stem + ConfigExt());
                if (fs::exists(p, ec) && !ec)
                {
                    out_path = p.string();
                    out_stem = SanitizeName(stem);
                    if (out_stem.empty())
                        out_stem = stem;
                    return true;
                }
                // Legacy .ini fallback
                p = dir / (stem + XS(".ini").c_str());
                if (fs::exists(p, ec) && !ec)
                {
                    out_path = p.string();
                    out_stem = SanitizeName(stem);
                    if (out_stem.empty())
                        out_stem = stem;
                    return true;
                }
                return false;
            };

            if (try_path(want) || try_path(trimmed))
                return true;

            if (!fs::exists(dir, ec))
                return false;

            for (fs::directory_iterator it(dir, ec), end; it != end && !ec; it.increment(ec))
            {
                if (!it->is_regular_file(ec) || ec || !IsConfigFile(it->path()))
                    continue;
                const std::string stem = it->path().stem().string();
                const std::string stem_san = SanitizeName(stem);
                if ((!want.empty() && (_stricmp(stem.c_str(), want.c_str()) == 0 ||
                                       _stricmp(stem_san.c_str(), want.c_str()) == 0)) ||
                    (!trimmed.empty() && (_stricmp(stem.c_str(), trimmed.c_str()) == 0 ||
                                          _stricmp(stem_san.c_str(), trimmed.c_str()) == 0)))
                {
                    out_path = it->path().string();
                    out_stem = stem_san.empty() ? stem : stem_san;
                    return true;
                }
            }
        }
        catch (...)
        {
        }
        return false;
    }

    inline bool Exists(const std::string& name)
    {
        std::string path, stem;
        return FindConfigFile(name, path, stem);
    }

    inline void Refresh(std::vector<std::string>& list)
    {
        list.clear();
        try
        {
            const fs::path dir = GetConfigDir();
            MigrateLocalIniToCfg(dir);
            if (!fs::exists(dir))
                return;

            for (auto& entry : fs::directory_iterator(dir))
            {
                std::error_code ec;
                if (entry.is_regular_file(ec) && IsConfigFile(entry.path()))
                    list.push_back(entry.path().stem().string());
            }
            std::sort(list.begin(), list.end());
        }
        catch (...)
        {
        }
    }

    inline bool Delete(const std::string& name)
    {
        if (name.empty())
            return false;
        try
        {
            const fs::path dir = GetConfigDir();
            fs::path p = dir / (name + ConfigExt());
            fs::path legacy = dir / (name + XS(".ini").c_str());
            std::error_code ec;
            bool ok = false;
            if (fs::exists(p, ec) && !ec)
                ok = fs::remove(p, ec) && !ec;
            if (fs::exists(legacy, ec) && !ec)
                ok = (fs::remove(legacy, ec) && !ec) || ok;
            if (ok)
            {
                const std::string last = GetLastConfigName();
                if (_stricmp(last.c_str(), name.c_str()) == 0)
                    SetLastConfigName({});
            }
            return ok;
        }
        catch (...)
        {
            return false;
        }
    }

    // Batch INI I/O — WritePrivateProfile/GetPrivateProfile per-key freezes the UI.
    inline thread_local std::map<std::string, std::map<std::string, std::string>>* g_ini_write = nullptr;
    inline thread_local const std::unordered_map<std::string, std::unordered_map<std::string, std::string>>* g_ini_read = nullptr;

    static void WriteKV(const char* sec, const char* key, const std::string& val, const char* path)
    {
        if (g_ini_write)
        {
            (*g_ini_write)[sec][key] = val;
            return;
        }
        WritePrivateProfileStringA(sec, key, val.c_str(), path);
    }

    static bool FlushIniWrite(const char* path)
    {
        if (!g_ini_write)
            return false;
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out)
            return false;
        for (const auto& sec : *g_ini_write)
        {
            out << '[' << sec.first << XS("]\r\n").c_str();
            for (const auto& kv : sec.second)
                out << kv.first << '=' << kv.second << XS("\r\n").c_str();
            out << XS("\r\n").c_str();
        }
        out.flush();
        return static_cast<bool>(out);
    }

    static bool ParseIniFile(const char* path, std::unordered_map<std::string, std::unordered_map<std::string, std::string>>& out)
    {
        out.clear();
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;
        std::string line;
        std::string section;
        while (std::getline(in, line))
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty() || line[0] == ';' || line[0] == '#')
                continue;
            if (line.front() == '[' && line.back() == ']')
            {
                section = line.substr(1, line.size() - 2);
                continue;
            }
            const size_t eq = line.find('=');
            if (eq == std::string::npos || section.empty())
                continue;
            out[section][line.substr(0, eq)] = line.substr(eq + 1);
        }
        return true;
    }

    static bool ReadKV(const char* sec, const char* key, std::string& out, const char* path)
    {
        if (g_ini_read)
        {
            const auto sit = g_ini_read->find(sec);
            if (sit == g_ini_read->end())
                return false;
            const auto kit = sit->second.find(key);
            if (kit == sit->second.end())
                return false;
            out = kit->second;
            return true;
        }
        char buf[256];
        GetPrivateProfileStringA(sec, key, XS("\x01").c_str(), buf, sizeof(buf), path);
        if (buf[0] == '\x01' && buf[1] == '\0')
            return false;
        out = buf;
        return true;
    }

    static void WriteStr(const char* sec, const char* key, const std::string& val, const char* path)
    {
        WriteKV(sec, key, val, path);
    }
    static void WriteBool(const char* sec, const char* key, bool v, const char* path)
    {
        WriteKV(sec, key, v ? "1" : "0", path);
    }
    static void WriteFloat(const char* sec, const char* key, float v, const char* path)
    {
        WriteKV(sec, key, std::to_string(v), path);
    }
    static void WriteInt(const char* sec, const char* key, int v, const char* path)
    {
        WriteKV(sec, key, std::to_string(v), path);
    }
    static void WriteColor(const char* sec, const char* key, float col[4], const char* path)
    {
        for (int i = 0; i < 4; i++)
            WriteKV(sec, (std::string(key) + std::to_string(i)).c_str(), std::to_string(col[i]), path);
    }

    static bool ReadBool(const char* sec, const char* key, bool def, const char* path)
    {
        std::string s;
        if (!ReadKV(sec, key, s, path))
            return def;
        return s == "1" || _stricmp(s.c_str(), XS("true").c_str()) == 0;
    }
    static float ReadFloat(const char* sec, const char* key, float def, const char* path)
    {
        std::string s;
        if (!ReadKV(sec, key, s, path))
            return def;
        try { return std::stof(s); }
        catch (...) { return def; }
    }
    static int ReadInt(const char* sec, const char* key, int def, const char* path)
    {
        std::string s;
        if (!ReadKV(sec, key, s, path))
            return def;
        try { return std::stoi(s); }
        catch (...) { return def; }
    }
    static void ReadStr(const char* sec, const char* key, const std::string& def, std::string& out, const char* path)
    {
        if (!ReadKV(sec, key, out, path))
            out = def;
    }
    static void ReadColor(const char* sec, const char* key, float col[4], const char* path)
    {
        for (int i = 0; i < 4; i++)
            col[i] = ReadFloat(sec, (std::string(key) + std::to_string(i)).c_str(), col[i], path);
    }

    inline bool Save(const std::string& raw_name)
    {
        try
        {
        const std::string name = SanitizeName(raw_name);
        if (name.empty())
            return false;

        std::string p = GetConfigDir() + name + ConfigExt();
        const char* path = p.c_str();

        std::map<std::string, std::map<std::string, std::string>> write_buf;
        g_ini_write = &write_buf;

        WriteInt(XS("Meta").c_str(), XS("FormatVersion").c_str(), kConfigFormatVersion, path);

        WriteBool(XS("Settings").c_str(), XS("Team_Check").c_str(), Globals::Settings::Team_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Wall_Check").c_str(), Globals::Settings::Wall_Check, path);
        WriteBool(XS("Settings").c_str(), XS("KO_Check").c_str(), Globals::Settings::KO_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Grabbed_Check").c_str(), Globals::Settings::Grabbed_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Distance_Limiter").c_str(), Globals::Settings::Distance_Limiter, path);
        WriteFloat(XS("Settings").c_str(), XS("Limit_Distance").c_str(), Globals::Settings::Limit_Distance, path);
        WriteBool(XS("Settings").c_str(), XS("Client_Check").c_str(), Globals::Settings::Client_Check, path);
        WriteBool(XS("Settings").c_str(), XS("NPC_Check").c_str(), Globals::Settings::NPC_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Streamproof").c_str(), Globals::Settings::Streamproof, path);
        WriteBool(XS("Settings").c_str(), XS("Explorer").c_str(), Globals::Settings::Explorer, path);
        WriteBool(XS("Settings").c_str(), XS("Explorer_Pinned").c_str(), Globals::Settings::Explorer_Pinned, path);
        WriteBool(XS("Settings").c_str(), XS("Server_Browser").c_str(), Globals::Settings::Server_Browser, path);
        WriteBool(XS("Settings").c_str(), XS("Lua_Executor").c_str(), Globals::Settings::Lua_Executor, path);
        WriteBool(XS("Settings").c_str(), XS("Hide_Console").c_str(), Globals::Settings::Hide_Console, path);
        WriteBool(XS("Settings").c_str(), XS("Safe_Mode").c_str(), Globals::Settings::Safe_Mode, path);
        // v2: old Show_Keybinds_List was often left on; new key defaults off until toggled.
        WriteBool(XS("Settings").c_str(), XS("Show_Keybinds_List_v2").c_str(), Globals::Settings::Show_Keybinds_List, path);
        WriteStr(XS("Settings").c_str(), XS("Spotify_Menu_Theme").c_str(), Globals::Settings::Spotify_Menu_Theme, path);
        WriteBool(XS("Settings").c_str(), XS("Show_Features_List").c_str(), Globals::Settings::Show_Features_List, path);
        WriteBool(XS("Settings").c_str(), XS("Playerlist_Enabled").c_str(), Globals::Settings::Playerlist_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("Visualize_Watermark").c_str(), Globals::Settings::Visualize_Watermark, path);
        WriteBool(XS("Settings").c_str(), XS("Watermark_Show_Ping").c_str(), Globals::Settings::Watermark_Show_Ping, path);
        WriteFloat(XS("Settings").c_str(), XS("Watermark_X").c_str(), Globals::Settings::Watermark_X, path);
        WriteFloat(XS("Settings").c_str(), XS("Watermark_Y").c_str(), Globals::Settings::Watermark_Y, path);
        WriteColor(XS("Settings").c_str(), XS("Watermark_Color").c_str(), Globals::Settings::Watermark_Color, path);
        WriteStr(XS("Settings").c_str(), XS("Watermark_Title").c_str(), Globals::Settings::Watermark_Title, path);
        WriteBool(XS("Settings").c_str(), XS("Logo_Enabled").c_str(), Globals::Settings::Logo_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("Logo_Spinning").c_str(), Globals::Settings::Logo_Spinning, path);
        WriteBool(XS("Settings").c_str(), XS("Logo_Text_Enabled").c_str(), Globals::Settings::Logo_Text_Enabled, path);
        WriteStr(XS("Settings").c_str(), XS("Logo_Text").c_str(), Globals::Settings::Logo_Text, path);
        WriteFloat(XS("Settings").c_str(), XS("Logo_Size").c_str(), Globals::Settings::Logo_Size, path);
        WriteFloat(XS("Settings").c_str(), XS("Logo_X").c_str(), Globals::Settings::Logo_X, path);
        WriteFloat(XS("Settings").c_str(), XS("Logo_Y").c_str(), Globals::Settings::Logo_Y, path);
        WriteFloat(XS("Settings").c_str(), XS("Logo_Opacity").c_str(), Globals::Settings::Logo_Opacity, path);
        WriteBool(XS("Settings").c_str(), XS("MaxFPS_Enabled").c_str(), Globals::Settings::MaxFPS_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("MaxFPS_Value").c_str(), Globals::Settings::MaxFPS_Value, path);
        WriteBool(XS("Settings").c_str(), XS("DisplayFPS_Enabled").c_str(), Globals::Settings::DisplayFPS_Enabled, path);
        WriteFloat(XS("Settings").c_str(), XS("DisplayFPS_Size").c_str(), Globals::Settings::DisplayFPS_Size, path);
        WriteInt(XS("Settings").c_str(), XS("Optimization").c_str(), Globals::Settings::Optimization, path);
        WriteBool(XS("Settings").c_str(), XS("Vsync").c_str(), Globals::Settings::Vsync, path);
        WriteInt(XS("Settings").c_str(), XS("Menu_Key").c_str(), Globals::Settings::Menu_Key, path);
        WriteInt(XS("Settings").c_str(), XS("UI_Theme").c_str(), Globals::Settings::UI_Theme, path);
        WriteColor(XS("Settings").c_str(), XS("UI_Accent").c_str(), Globals::Settings::UI_Accent, path);
        WriteColor(XS("Settings").c_str(), XS("UI_Background").c_str(), Globals::Settings::UI_Background, path);
        WriteColor(XS("Settings").c_str(), XS("UI_Panel").c_str(), Globals::Settings::UI_Panel, path);
        WriteInt(XS("Settings").c_str(), XS("Font_Family").c_str(), Globals::Settings::Font_Family, path);
        WriteInt(XS("Settings").c_str(), XS("UI_Style").c_str(), Globals::Settings::UI_Style, path);
        WriteBool(XS("Settings").c_str(), XS("Compact_UI").c_str(), Globals::Settings::Compact_UI, path);

        WriteBool(XS("Settings").c_str(), XS("Silent_Aim").c_str(), Globals::Settings::Silent_Aim, path);
        WriteInt(XS("Settings").c_str(), XS("Silent_Aim_Method").c_str(), Globals::Settings::Silent_Aim_Method, path);
        WriteInt(XS("Settings").c_str(), XS("Silent_Aim_Mode").c_str(), Globals::Settings::Silent_Aim_Mode, path);
        WriteInt(XS("Settings").c_str(), XS("Silent_Aim_Key_Mode").c_str(), Globals::Settings::Silent_Aim_Key_Mode, path);
        WriteInt(XS("Settings").c_str(), XS("Silent_Aim_Part").c_str(), Globals::Settings::Silent_Aim_Part, path);
        WriteInt(XS("Settings").c_str(), XS("Silent_Aim_Closest_Points").c_str(), Globals::Settings::Silent_Aim_Closest_Points, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_Fov_Vis").c_str(), Globals::Settings::Silent_Aim_Fov_Vis, path);
        WriteFloat(XS("Settings").c_str(), XS("Silent_Aim_Fov").c_str(), Globals::Settings::Silent_Aim_Fov, path);
        WriteInt(XS("Settings").c_str(), XS("Silent_Aim_Key").c_str(), Globals::Settings::Silent_Aim_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Silent_Aim_Target_Key").c_str(), Globals::Settings::Silent_Aim_Target_Key, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_Target_Hold").c_str(), Globals::Settings::Silent_Aim_Target_Hold, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_Tracer").c_str(), Globals::Settings::Silent_Aim_Tracer, path);
        WriteInt(XS("Settings").c_str(), XS("Silent_Aim_Tracer_Origin").c_str(), Globals::Settings::Silent_Aim_Tracer_Origin, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_Tracer_Curvy").c_str(), Globals::Settings::Silent_Aim_Tracer_Curvy, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_Highlight").c_str(), Globals::Settings::Silent_Aim_Highlight, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_HUD").c_str(), Globals::Settings::Silent_Aim_HUD, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_No_Spread").c_str(), Globals::Settings::Silent_Aim_No_Spread, path);
        WriteFloat(XS("Settings").c_str(), XS("Silent_Aim_Hitchance").c_str(), Globals::Settings::Silent_Aim_Hitchance, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_Spread").c_str(), Globals::Settings::Silent_Aim_Spread, path);
        WriteFloat(XS("Settings").c_str(), XS("Silent_Aim_Spread_X").c_str(), Globals::Settings::Silent_Aim_Spread_X, path);
        WriteFloat(XS("Settings").c_str(), XS("Silent_Aim_Spread_Y").c_str(), Globals::Settings::Silent_Aim_Spread_Y, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_Prediction").c_str(), Globals::Settings::Silent_Aim_Prediction, path);
        WriteFloat(XS("Settings").c_str(), XS("Silent_Aim_Pred_Speed").c_str(), Globals::Settings::Silent_Aim_Pred_Speed, path);
        WriteFloat(XS("Settings").c_str(), XS("Silent_Aim_Prediction_X").c_str(), Globals::Settings::Silent_Aim_Prediction_X, path);
        WriteFloat(XS("Settings").c_str(), XS("Silent_Aim_Prediction_Y").c_str(), Globals::Settings::Silent_Aim_Prediction_Y, path);
        WriteFloat(XS("Settings").c_str(), XS("Silent_Aim_Prediction_Z").c_str(), Globals::Settings::Silent_Aim_Prediction_Z, path);
        WriteBool(XS("Settings").c_str(), XS("Silent_Aim_Wallbang").c_str(), Globals::Settings::Silent_Aim_Wallbang, path);
        WriteInt(XS("Settings").c_str(), XS("Silent_Aim_Wallbang_Method").c_str(), Globals::Settings::Silent_Aim_Wallbang_Method, path);

        WriteBool(XS("Settings").c_str(), XS("Aimbot").c_str(), Globals::Settings::Aimbot, path);
        WriteInt(XS("Settings").c_str(), XS("Aimbot_Key").c_str(), Globals::Settings::Aimbot_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Aimbot_Mode").c_str(), Globals::Settings::Aimbot_Mode, path);
        WriteInt(XS("Settings").c_str(), XS("Aimbot_Aim_Mode").c_str(), Globals::Settings::Aimbot_Aim_Mode, path);
        WriteInt(XS("Settings").c_str(), XS("Aimbot_Part").c_str(), Globals::Settings::Aimbot_Part, path);
        WriteInt(XS("Settings").c_str(), XS("Aimbot_Air_Part").c_str(), Globals::Settings::Aimbot_Air_Part, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Mouse_Sensitivity").c_str(), Globals::Settings::Aimbot_Mouse_Sensitivity, path);
        WriteInt(XS("Settings").c_str(), XS("Aimbot_Mouse_Mode").c_str(), Globals::Settings::Aimbot_Mouse_Mode, path);
        WriteInt(XS("Settings").c_str(), XS("Aimbot_Camera_Mode").c_str(), Globals::Settings::Aimbot_Camera_Mode, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Sticky").c_str(), Globals::Settings::Aimbot_Sticky, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Smooth").c_str(), Globals::Settings::Aimbot_Smooth, path);
        WriteInt(XS("Settings").c_str(), XS("Aimbot_Smooth_Style").c_str(), Globals::Settings::Aimbot_Smooth_Style, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Smooth_X").c_str(), Globals::Settings::Aimbot_Smooth_X, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Smooth_Y").c_str(), Globals::Settings::Aimbot_Smooth_Y, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Speed").c_str(), Globals::Settings::Aimbot_Speed, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Prediction").c_str(), Globals::Settings::Aimbot_Prediction, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Pred_X").c_str(), Globals::Settings::Aimbot_Pred_X, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Pred_Y").c_str(), Globals::Settings::Aimbot_Pred_Y, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Pred_Z").c_str(), Globals::Settings::Aimbot_Pred_Z, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Jump_Prediction").c_str(), Globals::Settings::Aimbot_Jump_Prediction, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Jump_Prediction_Value").c_str(), Globals::Settings::Aimbot_Jump_Prediction_Value, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Fall_Prediction").c_str(), Globals::Settings::Aimbot_Fall_Prediction, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Fall_Prediction_Value").c_str(), Globals::Settings::Aimbot_Fall_Prediction_Value, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Shake").c_str(), Globals::Settings::Aimbot_Shake, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Shake_X").c_str(), Globals::Settings::Aimbot_Shake_X, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Shake_Y").c_str(), Globals::Settings::Aimbot_Shake_Y, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Fov_Vis").c_str(), Globals::Settings::Aimbot_Fov_Vis, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Fov_Fill").c_str(), Globals::Settings::Aimbot_Fov_Fill, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Fov_Rainbow").c_str(), Globals::Settings::Aimbot_Fov_Rainbow, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Fov").c_str(), Globals::Settings::Aimbot_Fov, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Fov_Check").c_str(), Globals::Settings::Aimbot_Fov_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Use_Fov").c_str(), Globals::Settings::Aimbot_Use_Fov, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Team_Check").c_str(), Globals::Settings::Aimbot_Team_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Wall_Check").c_str(), Globals::Settings::Aimbot_Wall_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Knock_Check").c_str(), Globals::Settings::Aimbot_Knock_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Forcefield_Check").c_str(), Globals::Settings::Aimbot_Forcefield_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Dead_Check").c_str(), Globals::Settings::Aimbot_Dead_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Disable_On_Kill").c_str(), Globals::Settings::Aimbot_Disable_On_Kill, path);
        WriteInt(XS("Settings").c_str(), XS("Aimbot_Priorities").c_str(), Globals::Settings::Aimbot_Priorities, path);
        WriteBool(XS("Settings").c_str(), XS("Aimbot_Health_Check").c_str(), Globals::Settings::Aimbot_Health_Check, path);
        WriteFloat(XS("Settings").c_str(), XS("Aimbot_Min_Health").c_str(), Globals::Settings::Aimbot_Min_Health, path);

        WriteBool(XS("Settings").c_str(), XS("Triggerbot").c_str(), Globals::Settings::Triggerbot, path);
        WriteInt(XS("Settings").c_str(), XS("Triggerbot_Key").c_str(), Globals::Settings::Triggerbot_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Triggerbot_Mode").c_str(), Globals::Settings::Triggerbot_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("Triggerbot_Delay").c_str(), Globals::Settings::Triggerbot_Delay, path);
        WriteFloat(XS("Settings").c_str(), XS("Triggerbot_Cursor_Threshold").c_str(), Globals::Settings::Triggerbot_Cursor_Threshold, path);
        WriteBool(XS("Settings").c_str(), XS("Triggerbot_NPC_Check").c_str(), Globals::Settings::Triggerbot_NPC_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Triggerbot_Team_Check").c_str(), Globals::Settings::Triggerbot_Team_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Triggerbot_Knocked_Check").c_str(), Globals::Settings::Triggerbot_Knocked_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Triggerbot_Wall_Check").c_str(), Globals::Settings::Triggerbot_Wall_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Triggerbot_Range_Limit").c_str(), Globals::Settings::Triggerbot_Range_Limit, path);
        WriteFloat(XS("Settings").c_str(), XS("Triggerbot_Max_Range").c_str(), Globals::Settings::Triggerbot_Max_Range, path);
        WriteBool(XS("Settings").c_str(), XS("Triggerbot_Friend_Check").c_str(), Globals::Settings::Triggerbot_Friend_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Triggerbot_Knife_Check").c_str(), Globals::Settings::Triggerbot_Knife_Check, path);

        WriteBool(XS("Settings").c_str(), XS("Hitbox_Expander").c_str(), Globals::Settings::Hitbox_Expander, path);
        WriteBool(XS("Settings").c_str(), XS("Hitbox_Visualize").c_str(), Globals::Settings::Hitbox_Visualize, path);
        WriteBool(XS("Settings").c_str(), XS("Hitbox_Pass_Through").c_str(), Globals::Settings::Hitbox_Pass_Through, path);
        WriteBool(XS("Settings").c_str(), XS("Hitbox_Blood").c_str(), Globals::Settings::Hitbox_Blood, path);
        WriteInt(XS("Settings").c_str(), XS("Hitbox_Blood_Mode").c_str(), Globals::Settings::Hitbox_Blood_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("Hitbox_Size").c_str(), Globals::Settings::Hitbox_Size, path);
        WriteBool(XS("Settings").c_str(), XS("Hitbox_Team_Check").c_str(), Globals::Settings::Hitbox_Team_Check, path);
        WriteBool(XS("Settings").c_str(), XS("Hitbox_NPC_Check").c_str(), Globals::Settings::Hitbox_NPC_Check, path);
        WriteColor(XS("Settings").c_str(), XS("Hitbox_Color").c_str(), Globals::Settings::Hitbox_Color, path);

        WriteBool(XS("Settings").c_str(), XS("AutoShoot_Enabled").c_str(), Globals::Settings::AutoShoot_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("AutoShoot_Key").c_str(), Globals::Settings::AutoShoot_Key, path);
        WriteInt(XS("Settings").c_str(), XS("AutoShoot_Mode").c_str(), Globals::Settings::AutoShoot_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("AutoShoot_Delay").c_str(), Globals::Settings::AutoShoot_Delay, path);

        WriteBool(XS("Settings").c_str(), XS("Skin_Changer").c_str(), Globals::Settings::Skin_Changer, path);
        WriteBool(XS("Settings").c_str(), XS("Skin_Bullet_Beams").c_str(), Globals::Settings::Skin_Bullet_Beams, path);
        for (int i = 0; i < SkinChanger::k_dahood_weapon_slots; ++i)
            WriteStr(XS("Settings").c_str(), (XS("Skin_Weapon_Name").c_str() + std::to_string(i)).c_str(),
                Globals::Settings::Skin_Weapon_Name[i], path);

        WriteBool(XS("Settings").c_str(), XS("Rivals_Skin_Changer").c_str(), Globals::Settings::Rivals_Skin_Changer, path);
        WriteBool(XS("Settings").c_str(), XS("Rivals_Skin_Reapply").c_str(), Globals::Settings::Rivals_Skin_Reapply, path);
        WriteBool(XS("Settings").c_str(), XS("Rivals_Skin_Strip").c_str(), Globals::Settings::Rivals_Skin_Strip, path);
        WriteBool(XS("Settings").c_str(), XS("Rivals_Skin_Follow").c_str(), Globals::Settings::Rivals_Skin_Follow, path);
        WriteBool(XS("Settings").c_str(), XS("Rivals_Skin_Misfit").c_str(), Globals::Settings::Rivals_Skin_Misfit, path);
        WriteStr(XS("Settings").c_str(), XS("Rivals_Skin_Picks").c_str(), skinchanger::save_selections(), path);
        WriteStr(XS("Settings").c_str(), XS("Rivals_Skin_Favs").c_str(), skinchanger::save_favourites(), path);
        WriteBool(XS("Settings").c_str(), XS("Rivals_Wrap_Enabled").c_str(), Globals::Settings::Rivals_Wrap_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("Rivals_Wrap_ApplyAll").c_str(), Globals::Settings::Rivals_Wrap_ApplyAll, path);
        WriteStr(XS("Settings").c_str(), XS("Rivals_Wrap_AllName").c_str(), Globals::Settings::Rivals_Wrap_AllName, path);
        WriteStr(XS("Settings").c_str(), XS("Rivals_Wrap_Picks").c_str(), skinchanger::save_wraps(), path);
        WriteBool(XS("Settings").c_str(), XS("Bloxstrike_Skin_Changer").c_str(), Globals::Settings::Bloxstrike_Skin_Changer, path);
        WriteInt(XS("Settings").c_str(), XS("Bloxstrike_Weapon").c_str(), Globals::Settings::Bloxstrike_Weapon, path);
        WriteInt(XS("Settings").c_str(), XS("Bloxstrike_Skin").c_str(), Globals::Settings::Bloxstrike_Skin, path);
        WriteInt(XS("Settings").c_str(), XS("Bloxstrike_Wear").c_str(), Globals::Settings::Bloxstrike_Wear, path);

        WriteBool(XS("Settings").c_str(), XS("AnimationChanger_Enabled").c_str(), Globals::Settings::AnimationChanger_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Animation_Preset").c_str(), Globals::Settings::Animation_Preset, path);
        WriteInt(XS("Settings").c_str(), XS("Animation_Run").c_str(), Globals::Settings::Animation_Run, path);
        WriteInt(XS("Settings").c_str(), XS("Animation_Walk").c_str(), Globals::Settings::Animation_Walk, path);
        WriteInt(XS("Settings").c_str(), XS("Animation_Jump").c_str(), Globals::Settings::Animation_Jump, path);
        WriteInt(XS("Settings").c_str(), XS("Animation_Fall").c_str(), Globals::Settings::Animation_Fall, path);
        WriteInt(XS("Settings").c_str(), XS("Animation_Idle1").c_str(), Globals::Settings::Animation_Idle1, path);
        WriteInt(XS("Settings").c_str(), XS("Animation_Climb").c_str(), Globals::Settings::Animation_Climb, path);
        WriteInt(XS("Settings").c_str(), XS("Animation_Swim").c_str(), Globals::Settings::Animation_Swim, path);

        WriteBool(XS("Settings").c_str(), XS("Arsenal_FastFire").c_str(), Globals::Settings::Arsenal_FastFire, path);
        WriteBool(XS("Settings").c_str(), XS("Arsenal_NoRecoil").c_str(), Globals::Settings::Arsenal_NoRecoil, path);
        WriteBool(XS("Settings").c_str(), XS("Arsenal_AllAuto").c_str(), Globals::Settings::Arsenal_AllAuto, path);
        WriteBool(XS("Settings").c_str(), XS("Arsenal_InfiniteAmmo").c_str(), Globals::Settings::Arsenal_InfiniteAmmo, path);
        WriteBool(XS("Settings").c_str(), XS("CB_NoSpread").c_str(), Globals::Settings::CB_NoSpread, path);
        WriteFloat(XS("Settings").c_str(), XS("CB_SpreadAmount").c_str(), Globals::Settings::CB_SpreadAmount, path);
        WriteBool(XS("Settings").c_str(), XS("CB_InfiniteAmmo").c_str(), Globals::Settings::CB_InfiniteAmmo, path);
        WriteInt(XS("Settings").c_str(), XS("CB_AmmoValue").c_str(), Globals::Settings::CB_AmmoValue, path);

        WriteBool(XS("Settings").c_str(), XS("MM2_MurderCheck").c_str(), Globals::Settings::MM2_MurderCheck, path);
        WriteBool(XS("Settings").c_str(), XS("MM2_SheriffCheck").c_str(), Globals::Settings::MM2_SheriffCheck, path);
        WriteBool(XS("Settings").c_str(), XS("MM2_TeamESP").c_str(), Globals::Settings::MM2_TeamESP, path);
        WriteBool(XS("Settings").c_str(), XS("MM2_Kill").c_str(), Globals::Settings::MM2_Kill, path);
        WriteBool(XS("Settings").c_str(), XS("MM2_KillAll").c_str(), Globals::Settings::MM2_KillAll, path);

        WriteBool(XS("BladeBall").c_str(), XS("AutoParry").c_str(), Globals::BladeBall::AutoParry, path);
        WriteBool(XS("BladeBall").c_str(), XS("ClashMode").c_str(), Globals::BladeBall::ClashMode, path);
        WriteBool(XS("BladeBall").c_str(), XS("PressF").c_str(), Globals::BladeBall::PressF, path);
        WriteBool(XS("BladeBall").c_str(), XS("PredictTiming").c_str(), Globals::BladeBall::PredictTiming, path);
        WriteBool(XS("BladeBall").c_str(), XS("BallEsp").c_str(), Globals::BladeBall::BallEsp, path);
        WriteBool(XS("BladeBall").c_str(), XS("DrawParryRange").c_str(), Globals::BladeBall::DrawParryRange, path);
        WriteFloat(XS("BladeBall").c_str(), XS("ParryDistance").c_str(), Globals::BladeBall::ParryDistance, path);
        WriteFloat(XS("BladeBall").c_str(), XS("MinBallSpeed").c_str(), Globals::BladeBall::MinBallSpeed, path);
        WriteFloat(XS("BladeBall").c_str(), XS("ParryTimingMs").c_str(), Globals::BladeBall::ParryTimingMs, path);
        WriteFloat(XS("BladeBall").c_str(), XS("ParryCooldownMs").c_str(), Globals::BladeBall::ParryCooldownMs, path);
        WriteColor(XS("BladeBall").c_str(), XS("ParryRangeColor").c_str(), Globals::BladeBall::ParryRangeColor, path);
        WriteColor(XS("BladeBall").c_str(), XS("BallEspColor").c_str(), Globals::BladeBall::BallEspColor, path);

        WriteBool(XS("Settings").c_str(), XS("Orbit_Enabled").c_str(), Globals::Settings::Orbit_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Orbit_Key").c_str(), Globals::Settings::Orbit_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Orbit_Mode").c_str(), Globals::Settings::Orbit_Mode, path);
        WriteInt(XS("Settings").c_str(), XS("Orbit_Type").c_str(), Globals::Settings::Orbit_Type, path);
        WriteFloat(XS("Settings").c_str(), XS("Orbit_Radius").c_str(), Globals::Settings::Orbit_Radius, path);
        WriteFloat(XS("Settings").c_str(), XS("Orbit_Speed").c_str(), Globals::Settings::Orbit_Speed, path);
        WriteFloat(XS("Settings").c_str(), XS("Orbit_Height").c_str(), Globals::Settings::Orbit_Height, path);
        WriteFloat(XS("Settings").c_str(), XS("Orbit_MaxDistance").c_str(), Globals::Settings::Orbit_MaxDistance, path);
        WriteBool(XS("Settings").c_str(), XS("Orbit_Spectate").c_str(), Globals::Settings::Orbit_Spectate, path);
        WriteBool(XS("Settings").c_str(), XS("Orbit_Return_To_Origin").c_str(), Globals::Settings::Orbit_Return_To_Origin, path);

        WriteBool(XS("Settings").c_str(), XS("HipHeight_Enabled").c_str(), Globals::Settings::HipHeight_Enabled, path);
        WriteFloat(XS("Settings").c_str(), XS("HipHeight_Value").c_str(), Globals::Settings::HipHeight_Value, path);
        WriteBool(XS("Settings").c_str(), XS("FOV_Enabled").c_str(), Globals::Settings::FOV_Enabled, path);
        WriteFloat(XS("Settings").c_str(), XS("FOV_Value").c_str(), Globals::Settings::FOV_Value, path);
        WriteInt(XS("Settings").c_str(), XS("FOV_Key").c_str(), Globals::Settings::FOV_Key, path);
        WriteInt(XS("Settings").c_str(), XS("FOV_Key_Mode").c_str(), Globals::Settings::FOV_Key_Mode, path);
        WriteBool(XS("Settings").c_str(), XS("Zoom_Enabled").c_str(), Globals::Settings::Zoom_Enabled, path);
        WriteFloat(XS("Settings").c_str(), XS("Zoom_Value").c_str(), Globals::Settings::Zoom_Value, path);
        WriteInt(XS("Settings").c_str(), XS("Zoom_Key").c_str(), Globals::Settings::Zoom_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Zoom_Key_Mode").c_str(), Globals::Settings::Zoom_Key_Mode, path);
        WriteBool(XS("Settings").c_str(), XS("Ambient_Enabled").c_str(), Globals::Settings::Ambient_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("Disable_Shadows").c_str(), Globals::Settings::Disable_Shadows, path);
        WriteColor(XS("Settings").c_str(), XS("Ambient_Color").c_str(), Globals::Settings::Ambient_Color, path);
        WriteColor(XS("Settings").c_str(), XS("Outdoor_Ambient_Color").c_str(), Globals::Settings::Outdoor_Ambient_Color, path);
        WriteFloat(XS("Settings").c_str(), XS("Ambient_Brightness").c_str(), Globals::Settings::Ambient_Brightness, path);
        WriteBool(XS("Settings").c_str(), XS("ClockTime_Enabled").c_str(), Globals::Settings::ClockTime_Enabled, path);
        WriteFloat(XS("Settings").c_str(), XS("ClockTime_Value").c_str(), Globals::Settings::ClockTime_Value, path);
        WriteBool(XS("Settings").c_str(), XS("Exposure_Enabled").c_str(), Globals::Settings::Exposure_Enabled, path);
        WriteFloat(XS("Settings").c_str(), XS("Exposure_Value").c_str(), Globals::Settings::Exposure_Value, path);
        WriteBool(XS("Settings").c_str(), XS("Skybox_Enabled").c_str(), Globals::Settings::Skybox_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Skybox_Preset").c_str(), Globals::Settings::Skybox_Preset, path);
        WriteBool(XS("Settings").c_str(), XS("InfJump_Enabled").c_str(), Globals::Settings::InfJump_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("InfJump_Key").c_str(), Globals::Settings::InfJump_Key, path);
        WriteInt(XS("Settings").c_str(), XS("InfJump_Mode").c_str(), Globals::Settings::InfJump_Mode, path);
        WriteBool(XS("Settings").c_str(), XS("Macro_Enabled").c_str(), Globals::Settings::Macro_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Macro_Key").c_str(), Globals::Settings::Macro_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Macro_Mode").c_str(), Globals::Settings::Macro_Mode, path);
        WriteInt(XS("Settings").c_str(), XS("Macro_Perspective").c_str(), Globals::Settings::Macro_Perspective, path);
        WriteFloat(XS("Settings").c_str(), XS("Macro_Delay").c_str(), Globals::Settings::Macro_Delay, path);
        WriteBool(XS("Settings").c_str(), XS("RapidFire_Enabled").c_str(), Globals::Settings::RapidFire_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("RapidFire_Discover_Ms").c_str(), Globals::Settings::RapidFire_Discover_Ms, path);
        WriteFloat(XS("Settings").c_str(), XS("RapidFire_Cooldown").c_str(), Globals::Settings::RapidFire_Cooldown, path);
        WriteInt(XS("Settings").c_str(), XS("RapidFire_Game").c_str(), Globals::Settings::RapidFire_Game, path);
        WriteBool(XS("Settings").c_str(), XS("RapidFire_HitboxExp").c_str(), Globals::Settings::RapidFire_HitboxExp, path);
        WriteBool(XS("Settings").c_str(), XS("RapidFire_NoSpread").c_str(), Globals::Settings::RapidFire_NoSpread, path);
        WriteBool(XS("Settings").c_str(), XS("RapidFire_FastReload").c_str(), Globals::Settings::RapidFire_FastReload, path);
        WriteBool(XS("Settings").c_str(), XS("RapidFire_AutoReload").c_str(), Globals::Settings::RapidFire_AutoReload, path);
        WriteInt(XS("Settings").c_str(), XS("RapidFire_Value_Offset").c_str(), (int)Globals::Settings::RapidFire_Value_Offset, path);
        WriteBool(XS("Settings").c_str(), XS("Spotify_Overlay").c_str(), Globals::Settings::Spotify_Overlay, path);
        WriteFloat(XS("Settings").c_str(), XS("Spotify_X").c_str(), Globals::Settings::Spotify_X, path);
        WriteFloat(XS("Settings").c_str(), XS("Spotify_Y").c_str(), Globals::Settings::Spotify_Y, path);
        WriteBool(XS("Settings").c_str(), XS("Purchase_Notifier").c_str(), Globals::Settings::Purchase_Notifier, path);
        WriteBool(XS("Settings").c_str(), XS("AntiAim_Enabled").c_str(), Globals::Settings::AntiAim_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("AntiAim_Key").c_str(), Globals::Settings::AntiAim_Key, path);
        WriteInt(XS("Settings").c_str(), XS("AntiAim_Mode").c_str(), Globals::Settings::AntiAim_Mode, path);
        WriteBool(XS("Settings").c_str(), XS("Desync_Enabled").c_str(), Globals::Settings::Desync_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Desync_Key").c_str(), Globals::Settings::Desync_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Desync_Mode").c_str(), Globals::Settings::Desync_Mode, path);
        WriteBool(XS("Settings").c_str(), XS("Desync_Visualizer").c_str(), Globals::Settings::Desync_Visualizer, path);
        WriteColor(XS("Settings").c_str(), XS("Desync_Visualizer_Color").c_str(), Globals::Settings::Desync_Visualizer_Color, path);
        WriteFloat(XS("Settings").c_str(), XS("Desync_Visualizer_Thickness").c_str(), Globals::Settings::Desync_Visualizer_Thickness, path);
        WriteBool(XS("Settings").c_str(), XS("Desync_Visualizer_Pulse").c_str(), Globals::Settings::Desync_Visualizer_Pulse, path);
        WriteBool(XS("Settings").c_str(), XS("TpBack_Enabled").c_str(), Globals::Settings::TpBack_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("TpBack_Key").c_str(), Globals::Settings::TpBack_Key, path);
        WriteInt(XS("Settings").c_str(), XS("TpBack_Mode").c_str(), Globals::Settings::TpBack_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("TpBack_Y_Offset").c_str(), Globals::Settings::TpBack_Y_Offset, path);
        WriteBool(XS("Settings").c_str(), XS("TpBack_Teleport").c_str(), Globals::Settings::TpBack_Teleport, path);
        WriteBool(XS("Settings").c_str(), XS("TpBack_Auto_Clear").c_str(), Globals::Settings::TpBack_Auto_Clear, path);
        WriteBool(XS("Settings").c_str(), XS("TpBack_Show_Marker").c_str(), Globals::Settings::TpBack_Show_Marker, path);
        WriteBool(XS("Settings").c_str(), XS("VoidHide_Enabled").c_str(), Globals::Settings::VoidHide_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("VoidHide_Key").c_str(), Globals::Settings::VoidHide_Key, path);
        WriteInt(XS("Settings").c_str(), XS("VoidHide_Mode").c_str(), Globals::Settings::VoidHide_Mode, path);
        WriteBool(XS("Settings").c_str(), XS("VoidSpam_Enabled").c_str(), Globals::Settings::VoidSpam_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("VoidSpam_Key").c_str(), Globals::Settings::VoidSpam_Key, path);
        WriteInt(XS("Settings").c_str(), XS("VoidSpam_Mode").c_str(), Globals::Settings::VoidSpam_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("VoidSpam_Speed").c_str(), Globals::Settings::VoidSpam_Speed, path);
        WriteBool(XS("Settings").c_str(), XS("RageBot_Enabled").c_str(), Globals::Settings::RageBot_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("RageBot_Key").c_str(), Globals::Settings::RageBot_Key, path);
        WriteInt(XS("Settings").c_str(), XS("RageBot_Mode").c_str(), Globals::Settings::RageBot_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("RageBot_Click_Interval").c_str(), Globals::Settings::RageBot_Click_Interval, path);
        WriteFloat(XS("Settings").c_str(), XS("RageBot_Attack_Duration").c_str(), Globals::Settings::RageBot_Attack_Duration, path);
        WriteFloat(XS("Settings").c_str(), XS("RageBot_Target_Height").c_str(), Globals::Settings::RageBot_Target_Height, path);

        WriteBool(XS("Settings").c_str(), XS("BushHide_Enabled").c_str(), Globals::Settings::BushHide_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("BushHide_Key").c_str(), Globals::Settings::BushHide_Key, path);
        WriteInt(XS("Settings").c_str(), XS("BushHide_Mode").c_str(), Globals::Settings::BushHide_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("BushHide_Saved_X").c_str(), Globals::Settings::BushHide_Saved_X, path);
        WriteFloat(XS("Settings").c_str(), XS("BushHide_Saved_Y").c_str(), Globals::Settings::BushHide_Saved_Y, path);
        WriteFloat(XS("Settings").c_str(), XS("BushHide_Saved_Z").c_str(), Globals::Settings::BushHide_Saved_Z, path);
        WriteBool(XS("Settings").c_str(), XS("TeleportTo_Enabled").c_str(), Globals::Settings::TeleportTo_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("TeleportTo_Key").c_str(), Globals::Settings::TeleportTo_Key, path);
        WriteInt(XS("Settings").c_str(), XS("TeleportTo_Mode").c_str(), Globals::Settings::TeleportTo_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("TeleportTo_Y_Offset").c_str(), Globals::Settings::TeleportTo_Y_Offset, path);
        WriteFloat(XS("Settings").c_str(), XS("TeleportTo_Speed").c_str(), Globals::Settings::TeleportTo_Speed, path);
        WriteBool(XS("Settings").c_str(), XS("FreezePlayer_Enabled").c_str(), Globals::Settings::FreezePlayer_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("FreezePlayer_Key").c_str(), Globals::Settings::FreezePlayer_Key, path);
        WriteInt(XS("Settings").c_str(), XS("FreezePlayer_Mode").c_str(), Globals::Settings::FreezePlayer_Mode, path);
        WriteBool(XS("Settings").c_str(), XS("Headless_Enabled").c_str(), Globals::Settings::Headless_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("Head_Transparency_Enabled").c_str(), Globals::Settings::Head_Transparency_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("Korblox_Enabled").c_str(), Globals::Settings::Korblox_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("AntiAFK_Enabled").c_str(), Globals::Settings::AntiAFK_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("AntiStomp").c_str(), Globals::Settings::AntiStomp, path);
        WriteBool(XS("Settings").c_str(), XS("InvSort_Enabled").c_str(), Globals::Settings::InvSort_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("InvSort_Key").c_str(), Globals::Settings::InvSort_Key, path);
        WriteInt(XS("Settings").c_str(), XS("InvSort_Mode").c_str(), Globals::Settings::InvSort_Mode, path);
        WriteStr(XS("Settings").c_str(), XS("InvSort_Slot1").c_str(), Globals::Settings::InvSort_Slot1, path);
        WriteStr(XS("Settings").c_str(), XS("InvSort_Slot2").c_str(), Globals::Settings::InvSort_Slot2, path);
        WriteStr(XS("Settings").c_str(), XS("InvSort_Slot3").c_str(), Globals::Settings::InvSort_Slot3, path);
        WriteStr(XS("Settings").c_str(), XS("InvSort_Slot4").c_str(), Globals::Settings::InvSort_Slot4, path);
        WriteStr(XS("Settings").c_str(), XS("InvSort_Slot5").c_str(), Globals::Settings::InvSort_Slot5, path);
        WriteStr(XS("Settings").c_str(), XS("InvSort_Slot6").c_str(), Globals::Settings::InvSort_Slot6, path);
        WriteBool(XS("Settings").c_str(), XS("Notify_Enabled").c_str(), Globals::Settings::Notify_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("Notify_Hit").c_str(), Globals::Settings::Notify_Hit, path);
        WriteBool(XS("Settings").c_str(), XS("Notify_Kill").c_str(), Globals::Settings::Notify_Kill, path);
        WriteInt(XS("Settings").c_str(), XS("Notify_Position").c_str(), Globals::Settings::Notify_Position, path);
        WriteFloat(XS("Settings").c_str(), XS("Notify_Duration").c_str(), Globals::Settings::Notify_Duration, path);
        WriteBool(XS("Settings").c_str(), XS("Spinbot_Enabled").c_str(), Globals::Settings::Spinbot_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Spinbot_Key").c_str(), Globals::Settings::Spinbot_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Spinbot_Mode").c_str(), Globals::Settings::Spinbot_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("Spinbot_Speed").c_str(), Globals::Settings::Spinbot_Speed, path);

        WriteBool(XS("Settings").c_str(), XS("Noclip_Enabled").c_str(), Globals::Settings::Noclip_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Noclip_Key").c_str(), Globals::Settings::Noclip_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Noclip_Mode").c_str(), Globals::Settings::Noclip_Mode, path);

        WriteBool(XS("Settings").c_str(), XS("NoJumpCooldown_Enabled").c_str(), Globals::Settings::NoJumpCooldown_Enabled, path);
        WriteBool(XS("Settings").c_str(), XS("Jump_Enabled").c_str(), Globals::Settings::Jump_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Jump_Key").c_str(), Globals::Settings::Jump_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Jump_Mode").c_str(), Globals::Settings::Jump_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("Jump_Value").c_str(), Globals::Settings::Jump_Value, path);

        WriteBool(XS("Settings").c_str(), XS("Freecam_Enabled").c_str(), Globals::Settings::Freecam_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Freecam_Key").c_str(), Globals::Settings::Freecam_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Freecam_Mode").c_str(), Globals::Settings::Freecam_Mode, path);
        WriteFloat(XS("Settings").c_str(), XS("Freecam_Speed").c_str(), Globals::Settings::Freecam_Speed, path);
        WriteFloat(XS("Settings").c_str(), XS("Freecam_Sensitivity").c_str(), Globals::Settings::Freecam_Sensitivity, path);

        WriteBool(XS("Settings").c_str(), XS("Fly_Enabled").c_str(), Globals::Settings::Fly_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("Fly_Key").c_str(), Globals::Settings::Fly_Key, path);
        WriteInt(XS("Settings").c_str(), XS("Fly_Mode").c_str(), Globals::Settings::Fly_Mode, path);
        WriteInt(XS("Settings").c_str(), XS("Fly_Type").c_str(), Globals::Settings::Fly_Type, path);
        WriteFloat(XS("Settings").c_str(), XS("Fly_Speed").c_str(), Globals::Settings::Fly_Speed, path);
        WriteBool(XS("Settings").c_str(), XS("WalkSpeed_Enabled").c_str(), Globals::Settings::WalkSpeed_Enabled, path);
        WriteInt(XS("Settings").c_str(), XS("WalkSpeed_Key").c_str(), Globals::Settings::WalkSpeed_Key, path);
        WriteInt(XS("Settings").c_str(), XS("WalkSpeed_Mode").c_str(), Globals::Settings::WalkSpeed_Mode, path);
        WriteInt(XS("Settings").c_str(), XS("WalkSpeed_Type").c_str(), Globals::Settings::WalkSpeed_Type, path);
        WriteFloat(XS("Settings").c_str(), XS("WalkSpeed_Speed").c_str(), Globals::Settings::WalkSpeed_Speed, path);

        WriteBool(XS("Settings").c_str(), XS("TickRate_Enabled").c_str(), Globals::Settings::TickRate_Enabled, path);
        WriteFloat(XS("Settings").c_str(), XS("TickRate_Value").c_str(), Globals::Settings::TickRate_Value, path);
        WriteInt(XS("Settings").c_str(), XS("TickRate_Key").c_str(), Globals::Settings::TickRate_Key, path);
        WriteInt(XS("Settings").c_str(), XS("TickRate_Mode").c_str(), Globals::Settings::TickRate_Mode, path);

        WriteBool(XS("Settings").c_str(), XS("Hitsound").c_str(), Globals::Settings::Hitsound, path);
        WriteInt(XS("Settings").c_str(), XS("Hitsound_Type").c_str(), Globals::Settings::Hitsound_Type, path);
        WriteInt(XS("Settings").c_str(), XS("Hitsound_Method").c_str(), Globals::Settings::Hitsound_Method, path);
        WriteBool(XS("Settings").c_str(), XS("Hit_Tracers").c_str(), Globals::Settings::Hit_Tracers, path);
        WriteInt(XS("Settings").c_str(), XS("Hit_Tracers_Method").c_str(), Globals::Settings::Hit_Tracers_Method, path);
        WriteColor(XS("Settings").c_str(), XS("Hit_Tracers_Color").c_str(), Globals::Settings::Hit_Tracers_Color, path);
        WriteFloat(XS("Settings").c_str(), XS("Hit_Tracers_Duration").c_str(), Globals::Settings::Hit_Tracers_Duration, path);
        WriteBool(XS("Settings").c_str(), XS("Hit_Tracers_Curvy").c_str(), Globals::Settings::Hit_Tracers_Curvy, path);

        WriteBool(XS("Visuals").c_str(), XS("Enabled").c_str(), Globals::Visuals::Enabled, path);
        WriteBool(XS("Visuals").c_str(), XS("Esp_Preview_Enabled").c_str(), Globals::Visuals::Esp_Preview_Enabled, path);
        WriteBool(XS("Visuals").c_str(), XS("Esp_Preview_Opt_Out").c_str(), Globals::Visuals::Esp_Preview_Opt_Out, path);
        WriteInt(XS("Visuals").c_str(), XS("Esp_Preview_Mode").c_str(), Globals::Visuals::Esp_Preview_Mode, path);
        WriteBool(XS("Visuals").c_str(), XS("Esp_Preview_Spinning").c_str(), Globals::Visuals::Esp_Preview_Spinning, path);
        WriteBool(XS("Visuals").c_str(), XS("Esp_Preview_Freeze").c_str(), Globals::Visuals::Esp_Preview_Freeze, path);
        WriteFloat(XS("Visuals").c_str(), XS("Esp_Preview_Spin_Speed").c_str(), Globals::Visuals::Esp_Preview_Spin_Speed, path);
        WriteBool(XS("Visuals").c_str(), XS("Client_Esp").c_str(), Globals::Visuals::Client_Esp, path);
        WriteBool(XS("Visuals").c_str(), XS("Box").c_str(), Globals::Visuals::Box, path);
        WriteBool(XS("Visuals").c_str(), XS("Box_Fill").c_str(), Globals::Visuals::Box_Fill, path);
        WriteFloat(XS("Visuals").c_str(), XS("Box_Fill_Transparency").c_str(), Globals::Visuals::Box_Fill_Transparency, path);
        WriteBool(XS("Visuals").c_str(), XS("Box_Fill_Gradient").c_str(), Globals::Visuals::Box_Fill_Gradient, path);
        WriteBool(XS("Visuals").c_str(), XS("Box_Fill_Gradient_Rotate").c_str(), Globals::Visuals::Box_Fill_Gradient_Rotate, path);
        WriteBool(XS("Visuals").c_str(), XS("Healthbar").c_str(), Globals::Visuals::Healthbar, path);
        WriteBool(XS("Visuals").c_str(), XS("Health").c_str(), Globals::Visuals::Health, path);
        WriteBool(XS("Visuals").c_str(), XS("Name").c_str(), Globals::Visuals::Name, path);
        WriteBool(XS("Visuals").c_str(), XS("Distance").c_str(), Globals::Visuals::Distance, path);
        WriteBool(XS("Visuals").c_str(), XS("Rig_Type").c_str(), Globals::Visuals::Rig_Type, path);
        WriteBool(XS("Visuals").c_str(), XS("Tool").c_str(), Globals::Visuals::Tool, path);
        WriteBool(XS("Visuals").c_str(), XS("Movement_Status").c_str(), Globals::Visuals::Movement_Status, path);
        WriteBool(XS("Visuals").c_str(), XS("Wall_Check").c_str(), Globals::Visuals::Wall_Check, path);
        WriteBool(XS("Visuals").c_str(), XS("HeadDot").c_str(), Globals::Visuals::HeadDot, path);
        WriteColor(XS("Visuals").c_str(), XS("HeadDot_Color").c_str(), Globals::Visuals::HeadDot_Color, path);
        WriteFloat(XS("Visuals").c_str(), XS("HeadDot_Thickness").c_str(), Globals::Visuals::HeadDot_Thickness, path);
        WriteBool(XS("Visuals").c_str(), XS("Skeleton").c_str(), Globals::Visuals::Skeleton, path);
        WriteBool(XS("Visuals").c_str(), XS("Chams").c_str(), Globals::Visuals::Chams, path);
        WriteBool(XS("Visuals").c_str(), XS("ChamsFade").c_str(), Globals::Visuals::ChamsFade, path);
        WriteBool(XS("Visuals").c_str(), XS("Chams_Fill").c_str(), Globals::Visuals::Chams_Fill, path);
        WriteFloat(XS("Visuals").c_str(), XS("Chams_Fill_Transparency").c_str(), Globals::Visuals::Chams_Fill_Transparency, path);
        WriteBool(XS("Visuals").c_str(), XS("Chams_Outline").c_str(), Globals::Visuals::Chams_Outline, path);
        WriteBool(XS("Visuals").c_str(), XS("Chams_Glow").c_str(), Globals::Visuals::Chams_Glow, path);
        WriteFloat(XS("Visuals").c_str(), XS("Chams_Glow_Strength").c_str(), Globals::Visuals::Chams_Glow_Strength, path);
        WriteInt(XS("Visuals").c_str(), XS("Chams_Shader").c_str(), Globals::Visuals::Chams_Shader, path);
        WriteInt(XS("Visuals").c_str(), XS("Chams_Mode").c_str(), Globals::Visuals::Chams_Mode, path);
        WriteBool(XS("Visuals").c_str(), XS("Chams_Occlusion").c_str(), Globals::Visuals::Chams_Occlusion, path);
        WriteInt(XS("Visuals").c_str(), XS("Chams_OccludedMode").c_str(), Globals::Visuals::Chams_OccludedMode, path);
        WriteInt(XS("Visuals").c_str(), XS("Chams_OutlineStyle").c_str(), Globals::Visuals::Chams_OutlineStyle, path);
        WriteInt(XS("Visuals").c_str(), XS("Chams_ParsingType").c_str(), Globals::Visuals::Chams_ParsingType, path);
        WriteFloat(XS("Visuals").c_str(), XS("Chams_FresnelPower").c_str(), Globals::Visuals::Chams_FresnelPower, path);
        WriteFloat(XS("Visuals").c_str(), XS("Chams_OutlineFade").c_str(), Globals::Visuals::Chams_OutlineFade, path);
        WriteFloat(XS("Visuals").c_str(), XS("Chams_HeadScale").c_str(), Globals::Visuals::Chams_HeadScale, path);
        WriteFloat(XS("Visuals").c_str(), XS("Chams_ClientHeadScale").c_str(), Globals::Visuals::Chams_ClientHeadScale, path);
        WriteBool(XS("Visuals").c_str(), XS("Native_Chams").c_str(), Globals::Visuals::Native_Chams, path);
        WriteInt(XS("Visuals").c_str(), XS("Native_Chams_Shader").c_str(), Globals::Visuals::Native_Chams_Shader, path);
        WriteBool(XS("Visuals").c_str(), XS("Native_Chams_Walls").c_str(), Globals::Visuals::Native_Chams_Walls, path);
        WriteBool(XS("Visuals").c_str(), XS("Native_Chams_Glow").c_str(), Globals::Visuals::Native_Chams_Glow, path);
        WriteFloat(XS("Visuals").c_str(), XS("Native_Chams_Glow_Strength").c_str(), Globals::Visuals::Native_Chams_Glow_Strength, path);
        WriteBool(XS("Visuals").c_str(), XS("Sky_Shader_Enabled").c_str(), Globals::Visuals::Sky_Shader_Enabled, path);
        WriteInt(XS("Visuals").c_str(), XS("Sky_Shader_Mode").c_str(), Globals::Visuals::Sky_Shader_Mode, path);
        WriteBool(XS("Visuals").c_str(), XS("Sky_Shader_Tint").c_str(), Globals::Visuals::Sky_Shader_Tint, path);
        WriteColor(XS("Visuals").c_str(), XS("Sky_Shader_Tint_Color").c_str(), Globals::Visuals::Sky_Shader_Tint_Color, path);
        WriteBool(XS("Visuals").c_str(), XS("Sky_Shader_Paused").c_str(), Globals::Visuals::Sky_Shader_Paused, path);
        WriteBool(XS("Visuals").c_str(), XS("Engine_Chams").c_str(), Globals::Visuals::Engine_Chams, path);
        WriteInt(XS("Visuals").c_str(), XS("Engine_Chams_Style").c_str(), Globals::Visuals::Engine_Chams_Style, path);
        WriteInt(XS("Visuals").c_str(), XS("Engine_Chams_Mode").c_str(), Globals::Visuals::Engine_Chams_Mode, path);
        WriteInt(XS("Visuals").c_str(), XS("Engine_Chams_Color_Index").c_str(), Globals::Visuals::Engine_Chams_Color_Index, path);
        WriteInt(XS("Visuals").c_str(), XS("Engine_Chams_Queue_Id").c_str(), Globals::Visuals::Engine_Chams_Queue_Id, path);
        WriteBool(XS("Visuals").c_str(), XS("Engine_Chams_Weapons").c_str(), Globals::Visuals::Engine_Chams_Weapons, path);
        WriteInt(XS("Visuals").c_str(), XS("Engine_Chams_Weapons_Style").c_str(), Globals::Visuals::Engine_Chams_Weapons_Style, path);
        WriteInt(XS("Visuals").c_str(), XS("Engine_Chams_Weapons_Mode").c_str(), Globals::Visuals::Engine_Chams_Weapons_Mode, path);
        WriteInt(XS("Visuals").c_str(), XS("Engine_Chams_Weapons_Color_Index").c_str(), Globals::Visuals::Engine_Chams_Weapons_Color_Index, path);
        WriteColor(XS("Visuals").c_str(), XS("Engine_Chams_Color").c_str(), Globals::Visuals::Colors::Engine_Chams, path);
        WriteColor(XS("Visuals").c_str(), XS("Engine_Chams_Weapons_Color").c_str(), Globals::Visuals::Colors::Engine_Chams_Weapons, path);
        WriteBool(XS("Visuals").c_str(), XS("World_Chams").c_str(), Globals::Visuals::World_Chams, path);
        WriteInt(XS("Visuals").c_str(), XS("World_Chams_Style").c_str(), Globals::Visuals::World_Chams_Style, path);
        WriteInt(XS("Visuals").c_str(), XS("World_Chams_Palette").c_str(), Globals::Visuals::World_Chams_Palette, path);
        WriteBool(XS("Visuals").c_str(), XS("Map_Chams").c_str(), Globals::Visuals::Map_Chams, path);
        WriteInt(XS("Visuals").c_str(), XS("Map_Chams_Theme").c_str(), Globals::Visuals::Map_Chams_Theme, path);
        WriteFloat(XS("Visuals").c_str(), XS("Map_Chams_Color_Strength").c_str(), Globals::Visuals::Map_Chams_Color_Strength, path);
        WriteFloat(XS("Visuals").c_str(), XS("Map_Chams_Shine").c_str(), Globals::Visuals::Map_Chams_Shine, path);
        WriteFloat(XS("Visuals").c_str(), XS("Map_Reflection_Strength").c_str(), Globals::Visuals::Map_Reflection_Strength, path);
        WriteBool(XS("Visuals").c_str(), XS("Map_Reflect_Sky").c_str(), Globals::Visuals::Map_Reflect_Sky, path);
        WriteBool(XS("Visuals").c_str(), XS("Map_Reflect_Objects").c_str(), Globals::Visuals::Map_Reflect_Objects, path);
        WriteFloat(XS("Visuals").c_str(), XS("Map_RTX_Sharpness").c_str(), Globals::Visuals::Map_RTX_Sharpness, path);
        WriteFloat(XS("Visuals").c_str(), XS("Map_RTX_Fresnel").c_str(), Globals::Visuals::Map_RTX_Fresnel, path);
        WriteBool(XS("Visuals").c_str(), XS("Glow").c_str(), Globals::Visuals::Glow, path);
        WriteFloat(XS("Visuals").c_str(), XS("Glow_Strength").c_str(), Globals::Visuals::Glow_Strength, path);
        WriteBool(XS("Visuals").c_str(), XS("Snapline").c_str(), Globals::Visuals::Snapline, path);
        WriteInt(XS("Visuals").c_str(), XS("Snapline_Origin").c_str(), Globals::Visuals::Snapline_Origin, path);
        WriteBool(XS("Visuals").c_str(), XS("Snapline_Curvy").c_str(), Globals::Visuals::Snapline_Curvy, path);
        WriteBool(XS("Visuals").c_str(), XS("CircleESP").c_str(), Globals::Visuals::CircleESP, path);
        WriteBool(XS("Visuals").c_str(), XS("CircleESP_Box").c_str(), Globals::Visuals::CircleESP_Box, path);
        WriteBool(XS("Visuals").c_str(), XS("Radar").c_str(), Globals::Visuals::Radar, path);
        WriteBool(XS("Visuals").c_str(), XS("Radar_Show_Map").c_str(), Globals::Visuals::Radar_Show_Map, path);
        WriteBool(XS("Visuals").c_str(), XS("Radar_Show_Rings").c_str(), Globals::Visuals::Radar_Show_Rings, path);
        WriteBool(XS("Visuals").c_str(), XS("Radar_Show_Names").c_str(), Globals::Visuals::Radar_Show_Names, path);
        WriteBool(XS("Visuals").c_str(), XS("Radar_Show_Distance").c_str(), Globals::Visuals::Radar_Show_Distance, path);
        WriteBool(XS("Visuals").c_str(), XS("Radar_Outline").c_str(), Globals::Visuals::Radar_Outline, path);
        WriteFloat(XS("Visuals").c_str(), XS("Radar_Size").c_str(), Globals::Visuals::Radar_Size, path);
        WriteFloat(XS("Visuals").c_str(), XS("Radar_Range").c_str(), Globals::Visuals::Radar_Range, path);
        WriteFloat(XS("Visuals").c_str(), XS("Radar_Marker_Size").c_str(), Globals::Visuals::Radar_Marker_Size, path);
        WriteInt(XS("Visuals").c_str(), XS("Radar_Player_Style").c_str(), Globals::Visuals::Radar_Player_Style, path);
        WriteBool(XS("Visuals").c_str(), XS("Trail").c_str(), Globals::Visuals::Trail, path);
        WriteInt(XS("Visuals").c_str(), XS("Trail_Key").c_str(), Globals::Visuals::Trail_Key, path);
        WriteInt(XS("Visuals").c_str(), XS("Trail_Mode").c_str(), Globals::Visuals::Trail_Mode, path);
        WriteFloat(XS("Visuals").c_str(), XS("Trail_Duration").c_str(), Globals::Visuals::Trail_Duration, path);
        WriteFloat(XS("Visuals").c_str(), XS("Trail_Thickness").c_str(), Globals::Visuals::Trail_Thickness, path);
        WriteFloat(XS("Visuals").c_str(), XS("Trail_Min_Distance").c_str(), Globals::Visuals::Trail_Min_Distance, path);
        WriteBool(XS("Visuals").c_str(), XS("Trail_Fade").c_str(), Globals::Visuals::Trail_Fade, path);
        WriteBool(XS("Visuals").c_str(), XS("Trail_Rainbow").c_str(), Globals::Visuals::Trail_Rainbow, path);
        WriteBool(XS("Visuals").c_str(), XS("Trail_Glow").c_str(), Globals::Visuals::Trail_Glow, path);
        WriteInt(XS("Visuals").c_str(), XS("Trail_Follow_Part").c_str(), Globals::Visuals::Trail_Follow_Part, path);
        WriteBool(XS("Visuals").c_str(), XS("Weather").c_str(), Globals::Visuals::Weather, path);
        WriteInt(XS("Visuals").c_str(), XS("Weather_Mode").c_str(), Globals::Visuals::Weather_Mode, path);
        WriteInt(XS("Visuals").c_str(), XS("Weather_Snow_Count").c_str(), Globals::Visuals::Weather_Snow_Count, path);
        WriteFloat(XS("Visuals").c_str(), XS("Weather_Snow_Speed").c_str(), Globals::Visuals::Weather_Snow_Speed, path);
        WriteInt(XS("Visuals").c_str(), XS("Weather_Rain_Count").c_str(), Globals::Visuals::Weather_Rain_Count, path);
        WriteFloat(XS("Visuals").c_str(), XS("Weather_Rain_Speed").c_str(), Globals::Visuals::Weather_Rain_Speed, path);
        WriteFloat(XS("Visuals").c_str(), XS("Weather_Rain_Thickness").c_str(), Globals::Visuals::Weather_Rain_Thickness, path);
        WriteBool(XS("Visuals").c_str(), XS("ChinaHat").c_str(), Globals::Visuals::ChinaHat, path);
        WriteBool(XS("Visuals").c_str(), XS("ChinaHat_Rainbow").c_str(), Globals::Visuals::ChinaHat_Rainbow, path);
        WriteBool(XS("Visuals").c_str(), XS("Sonar").c_str(), Globals::Visuals::Sonar, path);
        WriteBool(XS("Visuals").c_str(), XS("Crosshair").c_str(), Globals::Visuals::Crosshair, path);
        WriteInt(XS("Visuals").c_str(), XS("Crosshair_Style").c_str(), Globals::Visuals::Crosshair_Style, path);
        WriteFloat(XS("Visuals").c_str(), XS("Crosshair_Size").c_str(), Globals::Visuals::Crosshair_Size, path);
        WriteFloat(XS("Visuals").c_str(), XS("Crosshair_Gap").c_str(), Globals::Visuals::Crosshair_Gap, path);
        WriteFloat(XS("Visuals").c_str(), XS("Crosshair_Thickness").c_str(), Globals::Visuals::Crosshair_Thickness, path);
        WriteBool(XS("Visuals").c_str(), XS("Crosshair_Outline").c_str(), Globals::Visuals::Crosshair_Outline, path);
        WriteBool(XS("Visuals").c_str(), XS("ViewAngles").c_str(), Globals::Visuals::ViewAngles, path);
        WriteFloat(XS("Visuals").c_str(), XS("ViewAngles_Thickness").c_str(), Globals::Visuals::ViewAngles_Thickness, path);
        WriteFloat(XS("Visuals").c_str(), XS("ViewAngles_Length").c_str(), Globals::Visuals::ViewAngles_Length, path);
        WriteBool(XS("Visuals").c_str(), XS("OffscreenArrows").c_str(), Globals::Visuals::OffscreenArrows, path);
        WriteFloat(XS("Visuals").c_str(), XS("OffscreenArrows_Radius").c_str(), Globals::Visuals::OffscreenArrows_Radius, path);
        WriteFloat(XS("Visuals").c_str(), XS("OffscreenArrows_Size").c_str(), Globals::Visuals::OffscreenArrows_Size, path);
        WriteBool(XS("Visuals").c_str(), XS("OffscreenArrows_Distance").c_str(), Globals::Visuals::OffscreenArrows_Distance, path);
        WriteBool(XS("Visuals").c_str(), XS("Highlight_Enabled").c_str(), Globals::Visuals::Highlight_Enabled, path);
        WriteFloat(XS("Visuals").c_str(), XS("Highlight_Fill_Transparency").c_str(), Globals::Visuals::Highlight_Fill_Transparency, path);
        WriteFloat(XS("Visuals").c_str(), XS("Highlight_Outline_Transparency").c_str(), Globals::Visuals::Highlight_Outline_Transparency, path);
        WriteInt(XS("Visuals").c_str(), XS("Highlight_Depth").c_str(), Globals::Visuals::Highlight_Depth, path);
        WriteFloat(XS("Visuals").c_str(), XS("Sonar_Range").c_str(), Globals::Visuals::Sonar_Range, path);
        WriteFloat(XS("Visuals").c_str(), XS("Sonar_Thickness").c_str(), Globals::Visuals::Sonar_Thickness, path);
        WriteFloat(XS("Visuals").c_str(), XS("Esp_Scale").c_str(), Globals::Visuals::Esp_Scale, path);
        WriteBool(XS("Visuals").c_str(), XS("Fog").c_str(), Globals::Visuals::Fog, path);
        WriteFloat(XS("Visuals").c_str(), XS("Fog_Start").c_str(), Globals::Visuals::Fog_Start, path);
        WriteFloat(XS("Visuals").c_str(), XS("Fog_End").c_str(), Globals::Visuals::Fog_End, path);
        WriteBool(XS("Visuals").c_str(), XS("Fog_Rainbow").c_str(), Globals::Visuals::Fog_Rainbow, path);
        WriteFloat(XS("Visuals").c_str(), XS("Fog_Rainbow_Speed").c_str(), Globals::Visuals::Fog_Rainbow_Speed, path);
        WriteBool(XS("Visuals").c_str(), XS("Fog_Glow").c_str(), Globals::Visuals::Fog_Glow, path);
        WriteFloat(XS("Visuals").c_str(), XS("Fog_Glow_Intensity").c_str(), Globals::Visuals::Fog_Glow_Intensity, path);
        WriteFloat(XS("Visuals").c_str(), XS("Render_Distance").c_str(), Globals::Visuals::Render_Distance, path);
        WriteInt(XS("Visuals").c_str(), XS("ChamsFadeSpeed").c_str(), Globals::Visuals::ChamsFadeSpeed, path);
        WriteInt(XS("Visuals").c_str(), XS("BoxFillSpeed").c_str(), Globals::Visuals::BoxFillSpeed, path);
        WriteInt(XS("Visuals").c_str(), XS("Healthbar_Type").c_str(), Globals::Visuals::Healthbar_Type, path);
        WriteInt(XS("Visuals").c_str(), XS("Box_Type").c_str(), Globals::Visuals::Box_Type, path);
        WriteInt(XS("Visuals").c_str(), XS("Box_Fill_Type").c_str(), Globals::Visuals::Box_Fill_Type, path);
        WriteInt(XS("Visuals").c_str(), XS("Name_Type").c_str(), Globals::Visuals::Name_Type, path);
        WriteInt(XS("Visuals").c_str(), XS("Gap").c_str(), Globals::Visuals::Gap, path);
        WriteInt(XS("Visuals").c_str(), XS("Thickness").c_str(), Globals::Visuals::Thickness, path);
        WriteColor(XS("Visuals").c_str(), XS("Box").c_str(), Globals::Visuals::Colors::Box, path);
        WriteColor(XS("Visuals").c_str(), XS("BoxFill_Top").c_str(), Globals::Visuals::Colors::BoxFill_Top, path);
        WriteColor(XS("Visuals").c_str(), XS("BoxFill_Bottom").c_str(), Globals::Visuals::Colors::BoxFill_Bottom, path);
        WriteColor(XS("Visuals").c_str(), XS("Healthbar").c_str(), Globals::Visuals::Colors::Healthbar, path);
        WriteColor(XS("Visuals").c_str(), XS("Name").c_str(), Globals::Visuals::Colors::Name, path);
        WriteColor(XS("Visuals").c_str(), XS("Distance").c_str(), Globals::Visuals::Colors::Distance, path);
        WriteColor(XS("Visuals").c_str(), XS("Rig_Type").c_str(), Globals::Visuals::Colors::Rig_Type, path);
        WriteColor(XS("Visuals").c_str(), XS("Tool").c_str(), Globals::Visuals::Colors::Tool, path);
        WriteColor(XS("Visuals").c_str(), XS("Movement_Status").c_str(), Globals::Visuals::Colors::Movement_Status, path);
        WriteColor(XS("Visuals").c_str(), XS("Health").c_str(), Globals::Visuals::Colors::Health, path);
        WriteColor(XS("Visuals").c_str(), XS("Skeleton").c_str(), Globals::Visuals::Colors::Skeleton, path);
        WriteColor(XS("Visuals").c_str(), XS("Glow").c_str(), Globals::Visuals::Colors::Glow, path);
        WriteColor(XS("Visuals").c_str(), XS("Snapline").c_str(), Globals::Visuals::Colors::Snapline, path);
        WriteColor(XS("Visuals").c_str(), XS("CircleESP").c_str(), Globals::Visuals::Colors::CircleESP, path);
        WriteColor(XS("Visuals").c_str(), XS("Radar").c_str(), Globals::Visuals::Colors::Radar, path);
        WriteColor(XS("Visuals").c_str(), XS("Radar_Team").c_str(), Globals::Visuals::Colors::Radar_Team, path);
        WriteColor(XS("Visuals").c_str(), XS("Radar_Local").c_str(), Globals::Visuals::Colors::Radar_Local, path);
        WriteColor(XS("Visuals").c_str(), XS("Radar_Map").c_str(), Globals::Visuals::Colors::Radar_Map, path);
        WriteColor(XS("Visuals").c_str(), XS("Trail").c_str(), Globals::Visuals::Colors::Trail, path);
        WriteColor(XS("Visuals").c_str(), XS("Weather_Rain").c_str(), Globals::Visuals::Colors::Weather_Rain, path);
        WriteColor(XS("Visuals").c_str(), XS("ChinaHat").c_str(), Globals::Visuals::Colors::ChinaHat, path);
        WriteColor(XS("Visuals").c_str(), XS("Sonar").c_str(), Globals::Visuals::Colors::Sonar, path);
        WriteColor(XS("Visuals").c_str(), XS("Crosshair").c_str(), Globals::Visuals::Colors::Crosshair, path);
        WriteColor(XS("Visuals").c_str(), XS("Crosshair_Outline").c_str(), Globals::Visuals::Colors::Crosshair_Outline, path);
        WriteColor(XS("Visuals").c_str(), XS("ViewAngles").c_str(), Globals::Visuals::Colors::ViewAngles, path);
        WriteColor(XS("Visuals").c_str(), XS("OffscreenArrows").c_str(), Globals::Visuals::Colors::OffscreenArrows, path);
        WriteColor(XS("Visuals").c_str(), XS("Highlight_Fill").c_str(), Globals::Visuals::Highlight_Fill, path);
        WriteColor(XS("Visuals").c_str(), XS("Highlight_Outline").c_str(), Globals::Visuals::Highlight_Outline, path);
        WriteColor(XS("Visuals").c_str(), XS("Sonar_Dot").c_str(), Globals::Visuals::Colors::Sonar_Dot, path);
        WriteColor(XS("Visuals").c_str(), XS("Fog").c_str(), Globals::Visuals::Colors::Fog, path);
        WriteColor(XS("Visuals").c_str(), XS("Fog_Glow").c_str(), Globals::Visuals::Colors::Fog_Glow, path);
        WriteColor(XS("Visuals").c_str(), XS("Chams").c_str(), Globals::Visuals::Colors::Chams, path);
        WriteColor(XS("Visuals").c_str(), XS("ChamsOutline").c_str(), Globals::Visuals::Colors::ChamsOutline, path);
        WriteColor(XS("Visuals").c_str(), XS("ChamsFresnel").c_str(), Globals::Visuals::Colors::ChamsFresnel, path);
        WriteColor(XS("Visuals").c_str(), XS("ChamsOccluded").c_str(), Globals::Visuals::Colors::ChamsOccluded, path);
        WriteColor(XS("Visuals").c_str(), XS("ChamsOccludedFresnel").c_str(), Globals::Visuals::Colors::ChamsOccludedFresnel, path);
        WriteColor(XS("Visuals").c_str(), XS("Colors_Native_Chams").c_str(), Globals::Visuals::Colors::Native_Chams, path);
        WriteColor(XS("Visuals").c_str(), XS("Colors_Native_Glow").c_str(), Globals::Visuals::Colors::Native_Glow, path);
        WriteColor(XS("Visuals").c_str(), XS("World_Chams").c_str(), Globals::Visuals::Colors::World_Chams, path);
        WriteColor(XS("Visuals").c_str(), XS("Map_Chams").c_str(), Globals::Visuals::Colors::Map_Chams, path);
        WriteColor(XS("Visuals").c_str(), XS("Healthbar_Top").c_str(), Globals::Visuals::Colors::Healthbar_Top, path);
        WriteColor(XS("Visuals").c_str(), XS("Healthbar_Middle").c_str(), Globals::Visuals::Colors::Healthbar_Middle, path);
        WriteColor(XS("Visuals").c_str(), XS("Healthbar_Bottom").c_str(), Globals::Visuals::Colors::Healthbar_Bottom, path);

        const bool wrote = FlushIniWrite(path);
        g_ini_write = nullptr;
        if (!wrote)
            return false;

        std::error_code ec;
        if (!fs::exists(p, ec) || ec)
            return false;
        SetLastConfigName(name);
        // Drop legacy .ini sibling after successful .cfg save.
        {
            std::error_code ec2;
            fs::path legacy = fs::path(GetConfigDir()) / (name + XS(".ini").c_str());
            if (fs::exists(legacy, ec2) && !ec2)
                fs::remove(legacy, ec2);
        }
        return true;
        }
        catch (...)
        {
            g_ini_write = nullptr;
            return false;
        }
    }

    inline bool Load(const std::string& raw_name, bool upgrade = true)
    {
        try
        {
        std::string p;
        std::string name;
        if (!FindConfigFile(raw_name, p, name))
            return false;
        if (name.empty())
            name = SanitizeName(raw_name);
        if (name.empty())
            return false;

        const char* path = p.c_str();
        std::unordered_map<std::string, std::unordered_map<std::string, std::string>> read_buf;
        if (!ParseIniFile(path, read_buf))
            return false;
        g_ini_read = &read_buf;

        Globals::Settings::Team_Check = ReadBool(XS("Settings").c_str(), XS("Team_Check").c_str(), Globals::Settings::Team_Check, path);
        Globals::Settings::Wall_Check = ReadBool(XS("Settings").c_str(), XS("Wall_Check").c_str(), Globals::Settings::Wall_Check, path);
        Globals::Settings::KO_Check = ReadBool(XS("Settings").c_str(), XS("KO_Check").c_str(), Globals::Settings::KO_Check, path);
        Globals::Settings::Grabbed_Check = ReadBool(XS("Settings").c_str(), XS("Grabbed_Check").c_str(), Globals::Settings::Grabbed_Check, path);
        Globals::Settings::Distance_Limiter = ReadBool(XS("Settings").c_str(), XS("Distance_Limiter").c_str(), Globals::Settings::Distance_Limiter, path);
        Globals::Settings::Limit_Distance = ReadFloat(XS("Settings").c_str(), XS("Limit_Distance").c_str(), Globals::Settings::Limit_Distance, path);
        Globals::Settings::Client_Check = ReadBool(XS("Settings").c_str(), XS("Client_Check").c_str(), Globals::Settings::Client_Check, path);
        Globals::Settings::NPC_Check = ReadBool(XS("Settings").c_str(), XS("NPC_Check").c_str(), Globals::Settings::NPC_Check, path);
        Globals::Settings::Streamproof = ReadBool(XS("Settings").c_str(), XS("Streamproof").c_str(), Globals::Settings::Streamproof, path);
        Globals::Settings::Explorer = ReadBool(XS("Settings").c_str(), XS("Explorer").c_str(), Globals::Settings::Explorer, path);
        if (!Globals::Settings::Explorer)
            Globals::Settings::Explorer = ReadBool(XS("Settings").c_str(), XS("Dex_Explorer").c_str(), Globals::Settings::Explorer, path);
        Globals::Settings::Explorer_Pinned = ReadBool(XS("Settings").c_str(), XS("Explorer_Pinned").c_str(), Globals::Settings::Explorer_Pinned, path);
        Globals::Settings::Server_Browser = ReadBool(XS("Settings").c_str(), XS("Server_Browser").c_str(), Globals::Settings::Server_Browser, path);
        Globals::Settings::Lua_Executor = ReadBool(XS("Settings").c_str(), XS("Lua_Executor").c_str(), Globals::Settings::Lua_Executor, path);
        Globals::Settings::Hide_Console = ReadBool(XS("Settings").c_str(), XS("Hide_Console").c_str(), Globals::Settings::Hide_Console, path);
        Globals::Settings::Safe_Mode = ReadBool(XS("Settings").c_str(), XS("Safe_Mode").c_str(), Globals::Settings::Safe_Mode, path);
        if (Globals::Settings::Safe_Mode)
            Globals::Settings::EnforceSafeModeRage();
        Globals::Settings::Show_Keybinds_List = ReadBool(XS("Settings").c_str(), XS("Show_Keybinds_List_v2").c_str(), false, path);
        {
            std::string theme;
            ReadStr(XS("Settings").c_str(), XS("Spotify_Menu_Theme").c_str(), Globals::Settings::Spotify_Menu_Theme, theme, path);
            // Migrate the old checkbox: on → live track wash.
            if (theme.empty() && ReadBool(XS("Settings").c_str(), XS("Save_Spotify_Background").c_str(), false, path))
                theme = "live";
            strncpy_s(Globals::Settings::Spotify_Menu_Theme, sizeof(Globals::Settings::Spotify_Menu_Theme),
                theme.c_str(), _TRUNCATE);
        }
        Globals::Settings::Show_Features_List = ReadBool(XS("Settings").c_str(), XS("Show_Features_List").c_str(), Globals::Settings::Show_Features_List, path);
        Globals::Settings::Playerlist_Enabled = ReadBool(XS("Settings").c_str(), XS("Playerlist_Enabled").c_str(), Globals::Settings::Playerlist_Enabled, path);
        Globals::Settings::Visualize_Watermark = ReadBool(XS("Settings").c_str(), XS("Visualize_Watermark").c_str(), Globals::Settings::Visualize_Watermark, path);
        Globals::Settings::Watermark_Show_Ping = ReadBool(XS("Settings").c_str(), XS("Watermark_Show_Ping").c_str(), Globals::Settings::Watermark_Show_Ping, path);
        Globals::Settings::Watermark_X = ReadFloat(XS("Settings").c_str(), XS("Watermark_X").c_str(), Globals::Settings::Watermark_X, path);
        Globals::Settings::Watermark_Y = ReadFloat(XS("Settings").c_str(), XS("Watermark_Y").c_str(), Globals::Settings::Watermark_Y, path);
        ReadColor(XS("Settings").c_str(), XS("Watermark_Color").c_str(), Globals::Settings::Watermark_Color, path);
        Globals::Settings::Logo_Enabled = ReadBool(XS("Settings").c_str(), XS("Logo_Enabled").c_str(), Globals::Settings::Logo_Enabled, path);
        Globals::Settings::Logo_Spinning = ReadBool(XS("Settings").c_str(), XS("Logo_Spinning").c_str(), Globals::Settings::Logo_Spinning, path);
        Globals::Settings::Logo_Text_Enabled = ReadBool(XS("Settings").c_str(), XS("Logo_Text_Enabled").c_str(), Globals::Settings::Logo_Text_Enabled, path);
        {
            std::string lt;
            ReadStr(XS("Settings").c_str(), XS("Logo_Text").c_str(), Globals::Settings::Logo_Text, lt, path);
            if (!lt.empty())
                strncpy_s(Globals::Settings::Logo_Text, sizeof(Globals::Settings::Logo_Text), lt.c_str(), _TRUNCATE);
        }
        Globals::Settings::Logo_Size = ReadFloat(XS("Settings").c_str(), XS("Logo_Size").c_str(), Globals::Settings::Logo_Size, path);
        Globals::Settings::Logo_X = ReadFloat(XS("Settings").c_str(), XS("Logo_X").c_str(), Globals::Settings::Logo_X, path);
        Globals::Settings::Logo_Y = ReadFloat(XS("Settings").c_str(), XS("Logo_Y").c_str(), Globals::Settings::Logo_Y, path);
        Globals::Settings::Logo_Opacity = ReadFloat(XS("Settings").c_str(), XS("Logo_Opacity").c_str(), Globals::Settings::Logo_Opacity, path);
        if (Globals::Settings::Logo_Size < 24.f) Globals::Settings::Logo_Size = 24.f;
        if (Globals::Settings::Logo_Size > 512.f) Globals::Settings::Logo_Size = 512.f;
        if (Globals::Settings::Logo_Opacity < 0.05f) Globals::Settings::Logo_Opacity = 0.05f;
        if (Globals::Settings::Logo_Opacity > 1.f) Globals::Settings::Logo_Opacity = 1.f;
        {
            std::string Title;
            ReadStr(XS("Settings").c_str(), XS("Watermark_Title").c_str(), Globals::Settings::Watermark_Title, Title, path);
            strncpy_s(Globals::Settings::Watermark_Title, sizeof(Globals::Settings::Watermark_Title),
                Title.c_str(), _TRUNCATE);
            if (_stricmp(Globals::Settings::Watermark_Title, XS("stepping for").c_str()) == 0
                || _stricmp(Globals::Settings::Watermark_Title, XS("kerosene").c_str()) == 0)
                Globals::Settings::Watermark_Title[0] = '\0';
        }
        Globals::Settings::MaxFPS_Enabled = ReadBool(XS("Settings").c_str(), XS("MaxFPS_Enabled").c_str(), Globals::Settings::MaxFPS_Enabled, path);
        Globals::Settings::MaxFPS_Value = ReadInt(XS("Settings").c_str(), XS("MaxFPS_Value").c_str(), Globals::Settings::MaxFPS_Value, path);
        Globals::Settings::DisplayFPS_Enabled = ReadBool(XS("Settings").c_str(), XS("DisplayFPS_Enabled").c_str(), Globals::Settings::DisplayFPS_Enabled, path);
        Globals::Settings::DisplayFPS_Size = ReadFloat(XS("Settings").c_str(), XS("DisplayFPS_Size").c_str(), Globals::Settings::DisplayFPS_Size, path);
        Globals::Settings::Optimization = ReadInt(XS("Settings").c_str(), XS("Optimization").c_str(), Globals::Settings::Optimization, path);
        if (Globals::Settings::Optimization < 0 || Globals::Settings::Optimization > 2)
            Globals::Settings::Optimization = 0;
        Globals::Settings::Vsync = ReadBool(XS("Settings").c_str(), XS("Vsync").c_str(), Globals::Settings::Vsync, path);
        Globals::Settings::Menu_Key = ReadInt(XS("Settings").c_str(), XS("Menu_Key").c_str(), Globals::Settings::Menu_Key, path);
        if (Globals::Settings::Menu_Key <= 0 || Globals::Settings::Menu_Key == VK_F8)
            Globals::Settings::Menu_Key = VK_F4;
        Globals::Settings::UI_Theme = ReadInt(XS("Settings").c_str(), XS("UI_Theme").c_str(), Globals::Settings::UI_Theme, path);
        if (Globals::Settings::UI_Theme < 0 || Globals::Settings::UI_Theme > 8)
            Globals::Settings::UI_Theme = 0;
        // Migrate old Obsidian index (1) if it was the previous default name slot.
        ReadColor(XS("Settings").c_str(), XS("UI_Accent").c_str(), Globals::Settings::UI_Accent, path);
        ReadColor(XS("Settings").c_str(), XS("UI_Background").c_str(), Globals::Settings::UI_Background, path);
        ReadColor(XS("Settings").c_str(), XS("UI_Panel").c_str(), Globals::Settings::UI_Panel, path);
        Globals::Settings::Font_Family = ReadInt(XS("Settings").c_str(), XS("Font_Family").c_str(), Globals::Settings::Font_Family, path);
        if (Globals::Settings::Font_Family < 0 || Globals::Settings::Font_Family > 9)
            Globals::Settings::Font_Family = 0;
        Globals::Settings::UI_Style = ReadInt(XS("Settings").c_str(), XS("UI_Style").c_str(), Globals::Settings::UI_Style, path);
        if (Globals::Settings::UI_Style < 0 || Globals::Settings::UI_Style > 3)
            Globals::Settings::UI_Style = 0;
        Globals::Settings::Compact_UI = ReadBool(XS("Settings").c_str(), XS("Compact_UI").c_str(), Globals::Settings::Compact_UI, path);

        Globals::Settings::Silent_Aim = ReadBool(XS("Settings").c_str(), XS("Silent_Aim").c_str(), Globals::Settings::Silent_Aim, path);
        Globals::Settings::Silent_Aim_Method = ReadInt(XS("Settings").c_str(), XS("Silent_Aim_Method").c_str(), Globals::Settings::Silent_Aim_Method, path);
        Globals::Settings::Silent_Aim_Mode = ReadInt(XS("Settings").c_str(), XS("Silent_Aim_Mode").c_str(), Globals::Settings::Silent_Aim_Mode, path);
        Globals::Settings::Silent_Aim_Key_Mode = ReadInt(XS("Settings").c_str(), XS("Silent_Aim_Key_Mode").c_str(), Globals::Settings::Silent_Aim_Key_Mode, path);
        Globals::Settings::Silent_Aim_Part = ReadInt(XS("Settings").c_str(), XS("Silent_Aim_Part").c_str(), Globals::Settings::Silent_Aim_Part, path);
        Globals::Settings::Silent_Aim_Closest_Points = ReadInt(XS("Settings").c_str(), XS("Silent_Aim_Closest_Points").c_str(), Globals::Settings::Silent_Aim_Closest_Points, path);
        Globals::Settings::Silent_Aim_Fov_Vis = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_Fov_Vis").c_str(), Globals::Settings::Silent_Aim_Fov_Vis, path);
        Globals::Settings::Silent_Aim_Fov = ReadFloat(XS("Settings").c_str(), XS("Silent_Aim_Fov").c_str(), Globals::Settings::Silent_Aim_Fov, path);
        Globals::Settings::Silent_Aim_Key = ReadInt(XS("Settings").c_str(), XS("Silent_Aim_Key").c_str(), Globals::Settings::Silent_Aim_Key, path);
        Globals::Settings::Silent_Aim_Target_Key = ReadInt(XS("Settings").c_str(), XS("Silent_Aim_Target_Key").c_str(), Globals::Settings::Silent_Aim_Target_Key, path);
        Globals::Settings::Silent_Aim_Target_Hold = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_Target_Hold").c_str(), Globals::Settings::Silent_Aim_Target_Hold, path);
        Globals::Settings::Silent_Aim_Tracer = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_Tracer").c_str(), Globals::Settings::Silent_Aim_Tracer, path);
        Globals::Settings::Silent_Aim_Tracer_Origin = ReadInt(XS("Settings").c_str(), XS("Silent_Aim_Tracer_Origin").c_str(), Globals::Settings::Silent_Aim_Tracer_Origin, path);
        Globals::Settings::Silent_Aim_Tracer_Curvy = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_Tracer_Curvy").c_str(), Globals::Settings::Silent_Aim_Tracer_Curvy, path);
        Globals::Settings::Silent_Aim_Highlight = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_Highlight").c_str(), Globals::Settings::Silent_Aim_Highlight, path);
        Globals::Settings::Silent_Aim_HUD = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_HUD").c_str(), Globals::Settings::Silent_Aim_HUD, path);
        Globals::Settings::Silent_Aim_No_Spread = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_No_Spread").c_str(), Globals::Settings::Silent_Aim_No_Spread, path);
        Globals::Settings::Silent_Aim_Hitchance = ReadFloat(XS("Settings").c_str(), XS("Silent_Aim_Hitchance").c_str(), Globals::Settings::Silent_Aim_Hitchance, path);
        Globals::Settings::Silent_Aim_Spread = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_Spread").c_str(), Globals::Settings::Silent_Aim_Spread, path);
        Globals::Settings::Silent_Aim_Spread_X = ReadFloat(XS("Settings").c_str(), XS("Silent_Aim_Spread_X").c_str(), Globals::Settings::Silent_Aim_Spread_X, path);
        Globals::Settings::Silent_Aim_Spread_Y = ReadFloat(XS("Settings").c_str(), XS("Silent_Aim_Spread_Y").c_str(), Globals::Settings::Silent_Aim_Spread_Y, path);
        Globals::Settings::Silent_Aim_Prediction = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_Prediction").c_str(), Globals::Settings::Silent_Aim_Prediction, path);
        Globals::Settings::Silent_Aim_Pred_Speed = ReadFloat(XS("Settings").c_str(), XS("Silent_Aim_Pred_Speed").c_str(), Globals::Settings::Silent_Aim_Pred_Speed, path);
        Globals::Settings::Silent_Aim_Prediction_X = ReadFloat(XS("Settings").c_str(), XS("Silent_Aim_Prediction_X").c_str(), Globals::Settings::Silent_Aim_Prediction_X, path);
        Globals::Settings::Silent_Aim_Prediction_Y = ReadFloat(XS("Settings").c_str(), XS("Silent_Aim_Prediction_Y").c_str(), Globals::Settings::Silent_Aim_Prediction_Y, path);
        Globals::Settings::Silent_Aim_Prediction_Z = ReadFloat(XS("Settings").c_str(), XS("Silent_Aim_Prediction_Z").c_str(), Globals::Settings::Silent_Aim_Prediction_Z, path);
        Globals::Settings::Silent_Aim_Wallbang = ReadBool(XS("Settings").c_str(), XS("Silent_Aim_Wallbang").c_str(), Globals::Settings::Silent_Aim_Wallbang, path);
        Globals::Settings::Silent_Aim_Wallbang_Method = ReadInt(XS("Settings").c_str(), XS("Silent_Aim_Wallbang_Method").c_str(), Globals::Settings::Silent_Aim_Wallbang_Method, path);
        if (Globals::Settings::Silent_Aim_Wallbang_Method < 0 || Globals::Settings::Silent_Aim_Wallbang_Method > 1)
            Globals::Settings::Silent_Aim_Wallbang_Method = 0;

        Globals::Settings::Aimbot = ReadBool(XS("Settings").c_str(), XS("Aimbot").c_str(), Globals::Settings::Aimbot, path);
        Globals::Settings::Aimbot_Key = ReadInt(XS("Settings").c_str(), XS("Aimbot_Key").c_str(), Globals::Settings::Aimbot_Key, path);
        Globals::Settings::Aimbot_Mode = ReadInt(XS("Settings").c_str(), XS("Aimbot_Mode").c_str(), Globals::Settings::Aimbot_Mode, path);
        Globals::Settings::Aimbot_Aim_Mode = ReadInt(XS("Settings").c_str(), XS("Aimbot_Aim_Mode").c_str(), Globals::Settings::Aimbot_Aim_Mode, path);
        Globals::Settings::Aimbot_Part = ReadInt(XS("Settings").c_str(), XS("Aimbot_Part").c_str(), Globals::Settings::Aimbot_Part, path);
        Globals::Settings::Aimbot_Air_Part = ReadInt(XS("Settings").c_str(), XS("Aimbot_Air_Part").c_str(), Globals::Settings::Aimbot_Air_Part, path);
        Globals::Settings::Aimbot_Mouse_Sensitivity = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Mouse_Sensitivity").c_str(), Globals::Settings::Aimbot_Mouse_Sensitivity, path);
        Globals::Settings::Aimbot_Mouse_Mode = ReadInt(XS("Settings").c_str(), XS("Aimbot_Mouse_Mode").c_str(), Globals::Settings::Aimbot_Mouse_Mode, path);
        Globals::Settings::Aimbot_Camera_Mode = ReadInt(XS("Settings").c_str(), XS("Aimbot_Camera_Mode").c_str(), Globals::Settings::Aimbot_Camera_Mode, path);
        Globals::Settings::Aimbot_Sticky = ReadBool(XS("Settings").c_str(), XS("Aimbot_Sticky").c_str(), Globals::Settings::Aimbot_Sticky, path);
        Globals::Settings::Aimbot_Smooth = ReadBool(XS("Settings").c_str(), XS("Aimbot_Smooth").c_str(), Globals::Settings::Aimbot_Smooth, path);
        Globals::Settings::Aimbot_Smooth_Style = ReadInt(XS("Settings").c_str(), XS("Aimbot_Smooth_Style").c_str(), Globals::Settings::Aimbot_Smooth_Style, path);
        Globals::Settings::Aimbot_Smooth_X = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Smooth_X").c_str(), Globals::Settings::Aimbot_Smooth_X, path);
        Globals::Settings::Aimbot_Smooth_Y = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Smooth_Y").c_str(), Globals::Settings::Aimbot_Smooth_Y, path);
        Globals::Settings::Aimbot_Speed = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Speed").c_str(), Globals::Settings::Aimbot_Speed, path);
        Globals::Settings::Aimbot_Prediction = ReadBool(XS("Settings").c_str(), XS("Aimbot_Prediction").c_str(), Globals::Settings::Aimbot_Prediction, path);
        Globals::Settings::Aimbot_Pred_X = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Pred_X").c_str(), Globals::Settings::Aimbot_Pred_X, path);
        Globals::Settings::Aimbot_Pred_Y = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Pred_Y").c_str(), Globals::Settings::Aimbot_Pred_Y, path);
        Globals::Settings::Aimbot_Pred_Z = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Pred_Z").c_str(), Globals::Settings::Aimbot_Pred_Z, path);
        Globals::Settings::Aimbot_Jump_Prediction = ReadBool(XS("Settings").c_str(), XS("Aimbot_Jump_Prediction").c_str(), Globals::Settings::Aimbot_Jump_Prediction, path);
        Globals::Settings::Aimbot_Jump_Prediction_Value = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Jump_Prediction_Value").c_str(), Globals::Settings::Aimbot_Jump_Prediction_Value, path);
        Globals::Settings::Aimbot_Fall_Prediction = ReadBool(XS("Settings").c_str(), XS("Aimbot_Fall_Prediction").c_str(), Globals::Settings::Aimbot_Fall_Prediction, path);
        Globals::Settings::Aimbot_Fall_Prediction_Value = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Fall_Prediction_Value").c_str(), Globals::Settings::Aimbot_Fall_Prediction_Value, path);
        Globals::Settings::Aimbot_Shake = ReadBool(XS("Settings").c_str(), XS("Aimbot_Shake").c_str(), Globals::Settings::Aimbot_Shake, path);
        Globals::Settings::Aimbot_Shake_X = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Shake_X").c_str(), Globals::Settings::Aimbot_Shake_X, path);
        Globals::Settings::Aimbot_Shake_Y = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Shake_Y").c_str(), Globals::Settings::Aimbot_Shake_Y, path);
        Globals::Settings::Aimbot_Fov_Vis = ReadBool(XS("Settings").c_str(), XS("Aimbot_Fov_Vis").c_str(), Globals::Settings::Aimbot_Fov_Vis, path);
        Globals::Settings::Aimbot_Fov_Fill = ReadBool(XS("Settings").c_str(), XS("Aimbot_Fov_Fill").c_str(), Globals::Settings::Aimbot_Fov_Fill, path);
        Globals::Settings::Aimbot_Fov_Rainbow = ReadBool(XS("Settings").c_str(), XS("Aimbot_Fov_Rainbow").c_str(), Globals::Settings::Aimbot_Fov_Rainbow, path);
        Globals::Settings::Aimbot_Fov = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Fov").c_str(), Globals::Settings::Aimbot_Fov, path);
        Globals::Settings::Aimbot_Fov_Check = ReadBool(XS("Settings").c_str(), XS("Aimbot_Fov_Check").c_str(), Globals::Settings::Aimbot_Fov_Check, path);
        Globals::Settings::Aimbot_Use_Fov = ReadBool(XS("Settings").c_str(), XS("Aimbot_Use_Fov").c_str(), Globals::Settings::Aimbot_Use_Fov, path);
        Globals::Settings::Aimbot_Team_Check = ReadBool(XS("Settings").c_str(), XS("Aimbot_Team_Check").c_str(), Globals::Settings::Aimbot_Team_Check, path);
        Globals::Settings::Aimbot_Wall_Check = ReadBool(XS("Settings").c_str(), XS("Aimbot_Wall_Check").c_str(), Globals::Settings::Aimbot_Wall_Check, path);
        Globals::Settings::Aimbot_Knock_Check = ReadBool(XS("Settings").c_str(), XS("Aimbot_Knock_Check").c_str(), Globals::Settings::Aimbot_Knock_Check, path);
        Globals::Settings::Aimbot_Forcefield_Check = ReadBool(XS("Settings").c_str(), XS("Aimbot_Forcefield_Check").c_str(), Globals::Settings::Aimbot_Forcefield_Check, path);
        Globals::Settings::Aimbot_Dead_Check = ReadBool(XS("Settings").c_str(), XS("Aimbot_Dead_Check").c_str(), Globals::Settings::Aimbot_Dead_Check, path);
        Globals::Settings::Aimbot_Disable_On_Kill = ReadBool(XS("Settings").c_str(), XS("Aimbot_Disable_On_Kill").c_str(), Globals::Settings::Aimbot_Disable_On_Kill, path);
        Globals::Settings::Aimbot_Priorities = ReadInt(XS("Settings").c_str(), XS("Aimbot_Priorities").c_str(), Globals::Settings::Aimbot_Priorities, path);
        Globals::Settings::Aimbot_Health_Check = ReadBool(XS("Settings").c_str(), XS("Aimbot_Health_Check").c_str(), Globals::Settings::Aimbot_Health_Check, path);
        Globals::Settings::Aimbot_Min_Health = ReadFloat(XS("Settings").c_str(), XS("Aimbot_Min_Health").c_str(), Globals::Settings::Aimbot_Min_Health, path);

        Globals::Settings::Triggerbot = ReadBool(XS("Settings").c_str(), XS("Triggerbot").c_str(), Globals::Settings::Triggerbot, path);
        Globals::Settings::Triggerbot_Key = ReadInt(XS("Settings").c_str(), XS("Triggerbot_Key").c_str(), Globals::Settings::Triggerbot_Key, path);
        Globals::Settings::Triggerbot_Mode = ReadInt(XS("Settings").c_str(), XS("Triggerbot_Mode").c_str(), Globals::Settings::Triggerbot_Mode, path);
        Globals::Settings::Triggerbot_Delay = ReadFloat(XS("Settings").c_str(), XS("Triggerbot_Delay").c_str(), Globals::Settings::Triggerbot_Delay, path);
        Globals::Settings::Triggerbot_Cursor_Threshold = ReadFloat(XS("Settings").c_str(), XS("Triggerbot_Cursor_Threshold").c_str(), Globals::Settings::Triggerbot_Cursor_Threshold, path);
        Globals::Settings::Triggerbot_NPC_Check = ReadBool(XS("Settings").c_str(), XS("Triggerbot_NPC_Check").c_str(), Globals::Settings::Triggerbot_NPC_Check, path);
        Globals::Settings::Triggerbot_Team_Check = ReadBool(XS("Settings").c_str(), XS("Triggerbot_Team_Check").c_str(), Globals::Settings::Triggerbot_Team_Check, path);
        Globals::Settings::Triggerbot_Knocked_Check = ReadBool(XS("Settings").c_str(), XS("Triggerbot_Knocked_Check").c_str(), Globals::Settings::Triggerbot_Knocked_Check, path);
        Globals::Settings::Triggerbot_Wall_Check = ReadBool(XS("Settings").c_str(), XS("Triggerbot_Wall_Check").c_str(), Globals::Settings::Triggerbot_Wall_Check, path);
        Globals::Settings::Triggerbot_Range_Limit = ReadBool(XS("Settings").c_str(), XS("Triggerbot_Range_Limit").c_str(), Globals::Settings::Triggerbot_Range_Limit, path);
        Globals::Settings::Triggerbot_Max_Range = ReadFloat(XS("Settings").c_str(), XS("Triggerbot_Max_Range").c_str(), Globals::Settings::Triggerbot_Max_Range, path);
        Globals::Settings::Triggerbot_Friend_Check = ReadBool(XS("Settings").c_str(), XS("Triggerbot_Friend_Check").c_str(), Globals::Settings::Triggerbot_Friend_Check, path);
        Globals::Settings::Triggerbot_Knife_Check = ReadBool(XS("Settings").c_str(), XS("Triggerbot_Knife_Check").c_str(), Globals::Settings::Triggerbot_Knife_Check, path);

        Globals::Settings::Hitbox_Expander = ReadBool(XS("Settings").c_str(), XS("Hitbox_Expander").c_str(), Globals::Settings::Hitbox_Expander, path);
        Globals::Settings::Hitbox_Visualize = ReadBool(XS("Settings").c_str(), XS("Hitbox_Visualize").c_str(), Globals::Settings::Hitbox_Visualize, path);
        Globals::Settings::Hitbox_Pass_Through = ReadBool(XS("Settings").c_str(), XS("Hitbox_Pass_Through").c_str(), Globals::Settings::Hitbox_Pass_Through, path);
        Globals::Settings::Hitbox_Blood = ReadBool(XS("Settings").c_str(), XS("Hitbox_Blood").c_str(), Globals::Settings::Hitbox_Blood, path);
        Globals::Settings::Hitbox_Blood_Mode = ReadInt(XS("Settings").c_str(), XS("Hitbox_Blood_Mode").c_str(), Globals::Settings::Hitbox_Blood_Mode, path);
        Globals::Settings::Hitbox_Size = ReadFloat(XS("Settings").c_str(), XS("Hitbox_Size").c_str(), Globals::Settings::Hitbox_Size, path);
        Globals::Settings::Hitbox_Team_Check = ReadBool(XS("Settings").c_str(), XS("Hitbox_Team_Check").c_str(), Globals::Settings::Hitbox_Team_Check, path);
        Globals::Settings::Hitbox_NPC_Check = ReadBool(XS("Settings").c_str(), XS("Hitbox_NPC_Check").c_str(), Globals::Settings::Hitbox_NPC_Check, path);
        ReadColor(XS("Settings").c_str(), XS("Hitbox_Color").c_str(), Globals::Settings::Hitbox_Color, path);

        Globals::Settings::AutoShoot_Enabled = ReadBool(XS("Settings").c_str(), XS("AutoShoot_Enabled").c_str(), Globals::Settings::AutoShoot_Enabled, path);
        Globals::Settings::AutoShoot_Key = ReadInt(XS("Settings").c_str(), XS("AutoShoot_Key").c_str(), Globals::Settings::AutoShoot_Key, path);
        Globals::Settings::AutoShoot_Mode = ReadInt(XS("Settings").c_str(), XS("AutoShoot_Mode").c_str(), Globals::Settings::AutoShoot_Mode, path);
        Globals::Settings::AutoShoot_Delay = ReadFloat(XS("Settings").c_str(), XS("AutoShoot_Delay").c_str(), Globals::Settings::AutoShoot_Delay, path);

        Globals::Settings::Skin_Changer = ReadBool(XS("Settings").c_str(), XS("Skin_Changer").c_str(), Globals::Settings::Skin_Changer, path);
        Globals::Settings::Skin_Bullet_Beams = ReadBool(XS("Settings").c_str(), XS("Skin_Bullet_Beams").c_str(), Globals::Settings::Skin_Bullet_Beams, path);
        for (int i = 0; i < SkinChanger::k_dahood_weapon_slots; ++i)
        {
            std::string name;
            ReadStr(XS("Settings").c_str(), (XS("Skin_Weapon_Name").c_str() + std::to_string(i)).c_str(), "", name, path);
            if (name.empty() && i < 4)
            {
                const int legacy = ReadInt(XS("Settings").c_str(), (XS("Skin_Weapon").c_str() + std::to_string(i)).c_str(), 0, path);
                static std::string k_legacy_s[] = { XS("Galaxy"), XS("Inferno"), XS("Matrix"), XS("RedDeath"), XS("GoldGlory") };
                static const char* k_legacy[] = { k_legacy_s[0].c_str(), k_legacy_s[1].c_str(), k_legacy_s[2].c_str(), k_legacy_s[3].c_str(), k_legacy_s[4].c_str() };
                if (legacy > 0 && legacy < 6)
                    name = k_legacy[legacy];
            }
            strncpy_s(Globals::Settings::Skin_Weapon_Name[i],
                sizeof(Globals::Settings::Skin_Weapon_Name[i]), name.c_str(), _TRUNCATE);
        }
        // Legacy UI stored DB/Rev/Tac in slots 0/1/2 — map to canonical weapon indices.
        {
            const int k_db = 15;
            const int k_rev = 10;
            const int k_tac = 2;
            if (Globals::Settings::Skin_Weapon_Name[k_db][0] == '\0'
                && Globals::Settings::Skin_Weapon_Name[0][0] != '\0')
            {
                strncpy_s(Globals::Settings::Skin_Weapon_Name[k_db],
                    sizeof(Globals::Settings::Skin_Weapon_Name[k_db]),
                    Globals::Settings::Skin_Weapon_Name[0], _TRUNCATE);
                Globals::Settings::Skin_Weapon_Name[0][0] = '\0';
            }
            if (Globals::Settings::Skin_Weapon_Name[k_rev][0] == '\0'
                && Globals::Settings::Skin_Weapon_Name[1][0] != '\0')
            {
                strncpy_s(Globals::Settings::Skin_Weapon_Name[k_rev],
                    sizeof(Globals::Settings::Skin_Weapon_Name[k_rev]),
                    Globals::Settings::Skin_Weapon_Name[1], _TRUNCATE);
                Globals::Settings::Skin_Weapon_Name[1][0] = '\0';
            }
        }
        {
            auto merge_legacy_key = [&](const char* key, int weapon_index) {
                if (Globals::Settings::Skin_Weapon_Name[weapon_index][0] != '\0')
                    return;
                std::string legacy;
                ReadStr(XS("Settings").c_str(), key, "", legacy, path);
                if (!legacy.empty())
                    strncpy_s(Globals::Settings::Skin_Weapon_Name[weapon_index],
                        sizeof(Globals::Settings::Skin_Weapon_Name[weapon_index]),
                        legacy.c_str(), _TRUNCATE);
            };
            merge_legacy_key(XS("Skin_DB").c_str(), 15);
            merge_legacy_key(XS("Skin_Revolver").c_str(), 10);
            merge_legacy_key(XS("Skin_Tac").c_str(), 2);
        }

        Globals::Settings::Rivals_Skin_Changer = ReadBool(XS("Settings").c_str(), XS("Rivals_Skin_Changer").c_str(), Globals::Settings::Rivals_Skin_Changer, path);
        Globals::Settings::Rivals_Skin_Reapply = ReadBool(XS("Settings").c_str(), XS("Rivals_Skin_Reapply").c_str(), Globals::Settings::Rivals_Skin_Reapply, path);
        Globals::Settings::Rivals_Skin_Strip = ReadBool(XS("Settings").c_str(), XS("Rivals_Skin_Strip").c_str(), Globals::Settings::Rivals_Skin_Strip, path);
        Globals::Settings::Rivals_Skin_Follow = ReadBool(XS("Settings").c_str(), XS("Rivals_Skin_Follow").c_str(), Globals::Settings::Rivals_Skin_Follow, path);
        Globals::Settings::Rivals_Skin_Misfit = ReadBool(XS("Settings").c_str(), XS("Rivals_Skin_Misfit").c_str(), Globals::Settings::Rivals_Skin_Misfit, path);
        {
            std::string picks, favs;
            ReadStr(XS("Settings").c_str(), XS("Rivals_Skin_Picks").c_str(), Globals::Settings::Rivals_Skin_Picks, picks, path);
            ReadStr(XS("Settings").c_str(), XS("Rivals_Skin_Favs").c_str(), Globals::Settings::Rivals_Skin_Favs, favs, path);
            skinchanger::load_selections(picks);
            skinchanger::load_favourites(favs);
        }
        Globals::Settings::Rivals_Wrap_Enabled = ReadBool(XS("Settings").c_str(), XS("Rivals_Wrap_Enabled").c_str(), Globals::Settings::Rivals_Wrap_Enabled, path);
        Globals::Settings::Rivals_Wrap_ApplyAll = ReadBool(XS("Settings").c_str(), XS("Rivals_Wrap_ApplyAll").c_str(), Globals::Settings::Rivals_Wrap_ApplyAll, path);
        {
            std::string wrap_name, wrap_picks;
            ReadStr(XS("Settings").c_str(), XS("Rivals_Wrap_AllName").c_str(), "", wrap_name, path);
            strncpy_s(Globals::Settings::Rivals_Wrap_AllName, sizeof(Globals::Settings::Rivals_Wrap_AllName), wrap_name.c_str(), _TRUNCATE);
            ReadStr(XS("Settings").c_str(), XS("Rivals_Wrap_Picks").c_str(), "", wrap_picks, path);
            skinchanger::load_wraps(wrap_picks);
        }
        Globals::Settings::Bloxstrike_Skin_Changer = ReadBool(XS("Settings").c_str(), XS("Bloxstrike_Skin_Changer").c_str(), Globals::Settings::Bloxstrike_Skin_Changer, path);
        Globals::Settings::Bloxstrike_Weapon = ReadInt(XS("Settings").c_str(), XS("Bloxstrike_Weapon").c_str(), Globals::Settings::Bloxstrike_Weapon, path);
        Globals::Settings::Bloxstrike_Skin = ReadInt(XS("Settings").c_str(), XS("Bloxstrike_Skin").c_str(), Globals::Settings::Bloxstrike_Skin, path);
        Globals::Settings::Bloxstrike_Wear = ReadInt(XS("Settings").c_str(), XS("Bloxstrike_Wear").c_str(), Globals::Settings::Bloxstrike_Wear, path);

        Globals::Settings::AnimationChanger_Enabled = ReadBool(XS("Settings").c_str(), XS("AnimationChanger_Enabled").c_str(), Globals::Settings::AnimationChanger_Enabled, path);
        Globals::Settings::Animation_Preset = ReadInt(XS("Settings").c_str(), XS("Animation_Preset").c_str(), Globals::Settings::Animation_Preset, path);
        Globals::Settings::Animation_Run = ReadInt(XS("Settings").c_str(), XS("Animation_Run").c_str(), Globals::Settings::Animation_Run, path);
        Globals::Settings::Animation_Walk = ReadInt(XS("Settings").c_str(), XS("Animation_Walk").c_str(), Globals::Settings::Animation_Walk, path);
        Globals::Settings::Animation_Jump = ReadInt(XS("Settings").c_str(), XS("Animation_Jump").c_str(), Globals::Settings::Animation_Jump, path);
        Globals::Settings::Animation_Fall = ReadInt(XS("Settings").c_str(), XS("Animation_Fall").c_str(), Globals::Settings::Animation_Fall, path);
        Globals::Settings::Animation_Idle1 = ReadInt(XS("Settings").c_str(), XS("Animation_Idle1").c_str(), Globals::Settings::Animation_Idle1, path);
        Globals::Settings::Animation_Climb = ReadInt(XS("Settings").c_str(), XS("Animation_Climb").c_str(), Globals::Settings::Animation_Climb, path);
        Globals::Settings::Animation_Swim = ReadInt(XS("Settings").c_str(), XS("Animation_Swim").c_str(), Globals::Settings::Animation_Swim, path);

        Globals::Settings::Arsenal_FastFire = ReadBool(XS("Settings").c_str(), XS("Arsenal_FastFire").c_str(), Globals::Settings::Arsenal_FastFire, path);
        Globals::Settings::Arsenal_NoRecoil = ReadBool(XS("Settings").c_str(), XS("Arsenal_NoRecoil").c_str(), Globals::Settings::Arsenal_NoRecoil, path);
        Globals::Settings::Arsenal_AllAuto = ReadBool(XS("Settings").c_str(), XS("Arsenal_AllAuto").c_str(), Globals::Settings::Arsenal_AllAuto, path);
        Globals::Settings::Arsenal_InfiniteAmmo = ReadBool(XS("Settings").c_str(), XS("Arsenal_InfiniteAmmo").c_str(), Globals::Settings::Arsenal_InfiniteAmmo, path);
        Globals::Settings::CB_NoSpread = ReadBool(XS("Settings").c_str(), XS("CB_NoSpread").c_str(), Globals::Settings::CB_NoSpread, path);
        Globals::Settings::CB_SpreadAmount = ReadFloat(XS("Settings").c_str(), XS("CB_SpreadAmount").c_str(), Globals::Settings::CB_SpreadAmount, path);
        Globals::Settings::CB_InfiniteAmmo = ReadBool(XS("Settings").c_str(), XS("CB_InfiniteAmmo").c_str(), Globals::Settings::CB_InfiniteAmmo, path);
        Globals::Settings::CB_AmmoValue = ReadInt(XS("Settings").c_str(), XS("CB_AmmoValue").c_str(), Globals::Settings::CB_AmmoValue, path);

        Globals::Settings::MM2_MurderCheck = ReadBool(XS("Settings").c_str(), XS("MM2_MurderCheck").c_str(), Globals::Settings::MM2_MurderCheck, path);
        Globals::Settings::MM2_SheriffCheck = ReadBool(XS("Settings").c_str(), XS("MM2_SheriffCheck").c_str(), Globals::Settings::MM2_SheriffCheck, path);
        Globals::Settings::MM2_TeamESP = ReadBool(XS("Settings").c_str(), XS("MM2_TeamESP").c_str(), Globals::Settings::MM2_TeamESP, path);
        Globals::Settings::MM2_Kill = ReadBool(XS("Settings").c_str(), XS("MM2_Kill").c_str(), Globals::Settings::MM2_Kill, path);
        Globals::Settings::MM2_KillAll = ReadBool(XS("Settings").c_str(), XS("MM2_KillAll").c_str(), Globals::Settings::MM2_KillAll, path);

        Globals::BladeBall::AutoParry = ReadBool(XS("BladeBall").c_str(), XS("AutoParry").c_str(), Globals::BladeBall::AutoParry, path);
        Globals::BladeBall::ClashMode = ReadBool(XS("BladeBall").c_str(), XS("ClashMode").c_str(), Globals::BladeBall::ClashMode, path);
        Globals::BladeBall::PressF = ReadBool(XS("BladeBall").c_str(), XS("PressF").c_str(), Globals::BladeBall::PressF, path);
        Globals::BladeBall::PredictTiming = ReadBool(XS("BladeBall").c_str(), XS("PredictTiming").c_str(), Globals::BladeBall::PredictTiming, path);
        Globals::BladeBall::BallEsp = ReadBool(XS("BladeBall").c_str(), XS("BallEsp").c_str(), Globals::BladeBall::BallEsp, path);
        Globals::BladeBall::DrawParryRange = ReadBool(XS("BladeBall").c_str(), XS("DrawParryRange").c_str(), Globals::BladeBall::DrawParryRange, path);
        Globals::BladeBall::ParryDistance = ReadFloat(XS("BladeBall").c_str(), XS("ParryDistance").c_str(), Globals::BladeBall::ParryDistance, path);
        Globals::BladeBall::MinBallSpeed = ReadFloat(XS("BladeBall").c_str(), XS("MinBallSpeed").c_str(), Globals::BladeBall::MinBallSpeed, path);
        Globals::BladeBall::ParryTimingMs = ReadFloat(XS("BladeBall").c_str(), XS("ParryTimingMs").c_str(), Globals::BladeBall::ParryTimingMs, path);
        Globals::BladeBall::ParryCooldownMs = ReadFloat(XS("BladeBall").c_str(), XS("ParryCooldownMs").c_str(), Globals::BladeBall::ParryCooldownMs, path);
        ReadColor(XS("BladeBall").c_str(), XS("ParryRangeColor").c_str(), Globals::BladeBall::ParryRangeColor, path);
        ReadColor(XS("BladeBall").c_str(), XS("BallEspColor").c_str(), Globals::BladeBall::BallEspColor, path);

        Globals::Settings::Orbit_Enabled = ReadBool(XS("Settings").c_str(), XS("Orbit_Enabled").c_str(), Globals::Settings::Orbit_Enabled, path);
        Globals::Settings::Orbit_Key = ReadInt(XS("Settings").c_str(), XS("Orbit_Key").c_str(), Globals::Settings::Orbit_Key, path);
        Globals::Settings::Orbit_Mode = ReadInt(XS("Settings").c_str(), XS("Orbit_Mode").c_str(), Globals::Settings::Orbit_Mode, path);
        Globals::Settings::Orbit_Type = ReadInt(XS("Settings").c_str(), XS("Orbit_Type").c_str(), Globals::Settings::Orbit_Type, path);
        Globals::Settings::Orbit_Radius = ReadFloat(XS("Settings").c_str(), XS("Orbit_Radius").c_str(), Globals::Settings::Orbit_Radius, path);
        Globals::Settings::Orbit_Speed = ReadFloat(XS("Settings").c_str(), XS("Orbit_Speed").c_str(), Globals::Settings::Orbit_Speed, path);
        Globals::Settings::Orbit_Height = ReadFloat(XS("Settings").c_str(), XS("Orbit_Height").c_str(), Globals::Settings::Orbit_Height, path);
        Globals::Settings::Orbit_MaxDistance = ReadFloat(XS("Settings").c_str(), XS("Orbit_MaxDistance").c_str(), Globals::Settings::Orbit_MaxDistance, path);
        Globals::Settings::Orbit_Spectate = ReadBool(XS("Settings").c_str(), XS("Orbit_Spectate").c_str(), Globals::Settings::Orbit_Spectate, path);
        Globals::Settings::Orbit_Return_To_Origin = ReadBool(XS("Settings").c_str(), XS("Orbit_Return_To_Origin").c_str(), Globals::Settings::Orbit_Return_To_Origin, path);

        Globals::Settings::HipHeight_Enabled = ReadBool(XS("Settings").c_str(), XS("HipHeight_Enabled").c_str(), Globals::Settings::HipHeight_Enabled, path);
        Globals::Settings::HipHeight_Value = ReadFloat(XS("Settings").c_str(), XS("HipHeight_Value").c_str(), Globals::Settings::HipHeight_Value, path);
        Globals::Settings::FOV_Enabled = ReadBool(XS("Settings").c_str(), XS("FOV_Enabled").c_str(), Globals::Settings::FOV_Enabled, path);
        Globals::Settings::FOV_Value = ReadFloat(XS("Settings").c_str(), XS("FOV_Value").c_str(), Globals::Settings::FOV_Value, path);
        Globals::Settings::FOV_Key = ReadInt(XS("Settings").c_str(), XS("FOV_Key").c_str(), Globals::Settings::FOV_Key, path);
        Globals::Settings::FOV_Key_Mode = ReadInt(XS("Settings").c_str(), XS("FOV_Key_Mode").c_str(), Globals::Settings::FOV_Key_Mode, path);
        Globals::Settings::Zoom_Enabled = ReadBool(XS("Settings").c_str(), XS("Zoom_Enabled").c_str(), Globals::Settings::Zoom_Enabled, path);
        Globals::Settings::Zoom_Value = ReadFloat(XS("Settings").c_str(), XS("Zoom_Value").c_str(), Globals::Settings::Zoom_Value, path);
        Globals::Settings::Zoom_Key = ReadInt(XS("Settings").c_str(), XS("Zoom_Key").c_str(), Globals::Settings::Zoom_Key, path);
        Globals::Settings::Zoom_Key_Mode = ReadInt(XS("Settings").c_str(), XS("Zoom_Key_Mode").c_str(), Globals::Settings::Zoom_Key_Mode, path);
        if (Globals::Settings::Zoom_Key_Mode < 0 || Globals::Settings::Zoom_Key_Mode > 2)
            Globals::Settings::Zoom_Key_Mode = 0;
        Globals::Settings::Ambient_Enabled = ReadBool(XS("Settings").c_str(), XS("Ambient_Enabled").c_str(), Globals::Settings::Ambient_Enabled, path);
        Globals::Settings::Disable_Shadows = ReadBool(XS("Settings").c_str(), XS("Disable_Shadows").c_str(), Globals::Settings::Disable_Shadows, path);
        ReadColor(XS("Settings").c_str(), XS("Ambient_Color").c_str(), Globals::Settings::Ambient_Color, path);
        ReadColor(XS("Settings").c_str(), XS("Outdoor_Ambient_Color").c_str(), Globals::Settings::Outdoor_Ambient_Color, path);
        Globals::Settings::Ambient_Brightness = ReadFloat(XS("Settings").c_str(), XS("Ambient_Brightness").c_str(), Globals::Settings::Ambient_Brightness, path);
        Globals::Settings::ClockTime_Enabled = ReadBool(XS("Settings").c_str(), XS("ClockTime_Enabled").c_str(), Globals::Settings::ClockTime_Enabled, path);
        Globals::Settings::ClockTime_Value = ReadFloat(XS("Settings").c_str(), XS("ClockTime_Value").c_str(), Globals::Settings::ClockTime_Value, path);
        Globals::Settings::Exposure_Enabled = ReadBool(XS("Settings").c_str(), XS("Exposure_Enabled").c_str(), Globals::Settings::Exposure_Enabled, path);
        Globals::Settings::Exposure_Value = ReadFloat(XS("Settings").c_str(), XS("Exposure_Value").c_str(), Globals::Settings::Exposure_Value, path);
        Globals::Settings::Skybox_Enabled = ReadBool(XS("Settings").c_str(), XS("Skybox_Enabled").c_str(), Globals::Settings::Skybox_Enabled, path);
        Globals::Settings::Skybox_Preset = ReadInt(XS("Settings").c_str(), XS("Skybox_Preset").c_str(), Globals::Settings::Skybox_Preset, path);
        Globals::Settings::InfJump_Enabled = ReadBool(XS("Settings").c_str(), XS("InfJump_Enabled").c_str(), Globals::Settings::InfJump_Enabled, path);
        Globals::Settings::InfJump_Key = ReadInt(XS("Settings").c_str(), XS("InfJump_Key").c_str(), Globals::Settings::InfJump_Key, path);
        Globals::Settings::InfJump_Mode = ReadInt(XS("Settings").c_str(), XS("InfJump_Mode").c_str(), Globals::Settings::InfJump_Mode, path);
        Globals::Settings::Macro_Enabled = ReadBool(XS("Settings").c_str(), XS("Macro_Enabled").c_str(), Globals::Settings::Macro_Enabled, path);
        Globals::Settings::Macro_Key = ReadInt(XS("Settings").c_str(), XS("Macro_Key").c_str(), Globals::Settings::Macro_Key, path);
        Globals::Settings::Macro_Mode = ReadInt(XS("Settings").c_str(), XS("Macro_Mode").c_str(), Globals::Settings::Macro_Mode, path);
        Globals::Settings::Macro_Perspective = ReadInt(XS("Settings").c_str(), XS("Macro_Perspective").c_str(), Globals::Settings::Macro_Perspective, path);
        Globals::Settings::Macro_Delay = ReadFloat(XS("Settings").c_str(), XS("Macro_Delay").c_str(), Globals::Settings::Macro_Delay, path);
        Globals::Settings::RapidFire_Enabled = ReadBool(XS("Settings").c_str(), XS("RapidFire_Enabled").c_str(), Globals::Settings::RapidFire_Enabled, path);
        Globals::Settings::RapidFire_Discover_Ms = ReadInt(XS("Settings").c_str(), XS("RapidFire_Discover_Ms").c_str(), Globals::Settings::RapidFire_Discover_Ms, path);
        {
            std::string rapid_cd_key;
            if (ReadKV(XS("Settings").c_str(), XS("RapidFire_Cooldown").c_str(), rapid_cd_key, path))
                Globals::Settings::RapidFire_Cooldown = ReadFloat(XS("Settings").c_str(), XS("RapidFire_Cooldown").c_str(), 0.001f, path);
            else
            {
                const int legacy_ms = ReadInt(XS("Settings").c_str(), XS("RapidFire_Delay_Ms").c_str(), 100, path);
                Globals::Settings::RapidFire_Cooldown = (std::max)(legacy_ms, 1) / 1000.0f;
            }
        }
        Globals::Settings::RapidFire_Game = ReadInt(XS("Settings").c_str(), XS("RapidFire_Game").c_str(), Globals::Settings::RapidFire_Game, path);
        Globals::Settings::RapidFire_HitboxExp = ReadBool(XS("Settings").c_str(), XS("RapidFire_HitboxExp").c_str(), Globals::Settings::RapidFire_HitboxExp, path);
        Globals::Settings::RapidFire_NoSpread = ReadBool(XS("Settings").c_str(), XS("RapidFire_NoSpread").c_str(), Globals::Settings::RapidFire_NoSpread, path);
        Globals::Settings::RapidFire_FastReload = ReadBool(XS("Settings").c_str(), XS("RapidFire_FastReload").c_str(), Globals::Settings::RapidFire_FastReload, path);
        Globals::Settings::RapidFire_AutoReload = ReadBool(XS("Settings").c_str(), XS("RapidFire_AutoReload").c_str(), Globals::Settings::RapidFire_AutoReload, path);
        Globals::Settings::RapidFire_Value_Offset = (std::uint32_t)ReadInt(XS("Settings").c_str(), XS("RapidFire_Value_Offset").c_str(), (int)Globals::Settings::RapidFire_Value_Offset, path);
        Globals::Settings::Spotify_Overlay = ReadBool(XS("Settings").c_str(), XS("Spotify_Overlay").c_str(), Globals::Settings::Spotify_Overlay, path);
        Globals::Settings::Spotify_X = ReadFloat(XS("Settings").c_str(), XS("Spotify_X").c_str(), Globals::Settings::Spotify_X, path);
        Globals::Settings::Spotify_Y = ReadFloat(XS("Settings").c_str(), XS("Spotify_Y").c_str(), Globals::Settings::Spotify_Y, path);
        Globals::Settings::Purchase_Notifier = ReadBool(XS("Settings").c_str(), XS("Purchase_Notifier").c_str(), Globals::Settings::Purchase_Notifier, path);
        Globals::Settings::AntiAim_Enabled = ReadBool(XS("Settings").c_str(), XS("AntiAim_Enabled").c_str(), Globals::Settings::AntiAim_Enabled, path);
        Globals::Settings::AntiAim_Key = ReadInt(XS("Settings").c_str(), XS("AntiAim_Key").c_str(), Globals::Settings::AntiAim_Key, path);
        Globals::Settings::AntiAim_Mode = ReadInt(XS("Settings").c_str(), XS("AntiAim_Mode").c_str(), Globals::Settings::AntiAim_Mode, path);
        Globals::Settings::Desync_Enabled = ReadBool(XS("Settings").c_str(), XS("Desync_Enabled").c_str(), Globals::Settings::Desync_Enabled, path);
        Globals::Settings::Desync_Key = ReadInt(XS("Settings").c_str(), XS("Desync_Key").c_str(), Globals::Settings::Desync_Key, path);
        Globals::Settings::Desync_Mode = ReadInt(XS("Settings").c_str(), XS("Desync_Mode").c_str(), Globals::Settings::Desync_Mode, path);
        if (Globals::Settings::Desync_Mode < 0 || Globals::Settings::Desync_Mode > 2)
            Globals::Settings::Desync_Mode = 0;
        Globals::Settings::Desync_Visualizer = ReadBool(XS("Settings").c_str(), XS("Desync_Visualizer").c_str(), Globals::Settings::Desync_Visualizer, path);
        ReadColor(XS("Settings").c_str(), XS("Desync_Visualizer_Color").c_str(), Globals::Settings::Desync_Visualizer_Color, path);
        Globals::Settings::Desync_Visualizer_Thickness = ReadFloat(XS("Settings").c_str(), XS("Desync_Visualizer_Thickness").c_str(), Globals::Settings::Desync_Visualizer_Thickness, path);
        Globals::Settings::Desync_Visualizer_Pulse = ReadBool(XS("Settings").c_str(), XS("Desync_Visualizer_Pulse").c_str(), Globals::Settings::Desync_Visualizer_Pulse, path);
        Globals::Settings::TpBack_Enabled = ReadBool(XS("Settings").c_str(), XS("TpBack_Enabled").c_str(), Globals::Settings::TpBack_Enabled, path);
        Globals::Settings::TpBack_Key = ReadInt(XS("Settings").c_str(), XS("TpBack_Key").c_str(), Globals::Settings::TpBack_Key, path);
        Globals::Settings::TpBack_Mode = ReadInt(XS("Settings").c_str(), XS("TpBack_Mode").c_str(), Globals::Settings::TpBack_Mode, path);
        if (Globals::Settings::TpBack_Mode < 0 || Globals::Settings::TpBack_Mode > 2)
            Globals::Settings::TpBack_Mode = 0;
        Globals::Settings::TpBack_Y_Offset = ReadFloat(XS("Settings").c_str(), XS("TpBack_Y_Offset").c_str(), Globals::Settings::TpBack_Y_Offset, path);
        Globals::Settings::TpBack_Teleport = ReadBool(XS("Settings").c_str(), XS("TpBack_Teleport").c_str(), Globals::Settings::TpBack_Teleport, path);
        Globals::Settings::TpBack_Auto_Clear = ReadBool(XS("Settings").c_str(), XS("TpBack_Auto_Clear").c_str(), Globals::Settings::TpBack_Auto_Clear, path);
        Globals::Settings::TpBack_Show_Marker = ReadBool(XS("Settings").c_str(), XS("TpBack_Show_Marker").c_str(), Globals::Settings::TpBack_Show_Marker, path);
        Globals::Settings::VoidHide_Enabled = ReadBool(XS("Settings").c_str(), XS("VoidHide_Enabled").c_str(), Globals::Settings::VoidHide_Enabled, path);
        Globals::Settings::VoidHide_Key = ReadInt(XS("Settings").c_str(), XS("VoidHide_Key").c_str(), Globals::Settings::VoidHide_Key, path);
        Globals::Settings::VoidHide_Mode = ReadInt(XS("Settings").c_str(), XS("VoidHide_Mode").c_str(), Globals::Settings::VoidHide_Mode, path);
        Globals::Settings::VoidSpam_Enabled = ReadBool(XS("Settings").c_str(), XS("VoidSpam_Enabled").c_str(), Globals::Settings::VoidSpam_Enabled, path);
        Globals::Settings::VoidSpam_Key = ReadInt(XS("Settings").c_str(), XS("VoidSpam_Key").c_str(), Globals::Settings::VoidSpam_Key, path);
        Globals::Settings::VoidSpam_Mode = ReadInt(XS("Settings").c_str(), XS("VoidSpam_Mode").c_str(), Globals::Settings::VoidSpam_Mode, path);
        Globals::Settings::VoidSpam_Speed = ReadFloat(XS("Settings").c_str(), XS("VoidSpam_Speed").c_str(), Globals::Settings::VoidSpam_Speed, path);
        Globals::Settings::RageBot_Enabled = ReadBool(XS("Settings").c_str(), XS("RageBot_Enabled").c_str(), Globals::Settings::RageBot_Enabled, path);
        Globals::Settings::RageBot_Key = ReadInt(XS("Settings").c_str(), XS("RageBot_Key").c_str(), Globals::Settings::RageBot_Key, path);
        Globals::Settings::RageBot_Mode = ReadInt(XS("Settings").c_str(), XS("RageBot_Mode").c_str(), Globals::Settings::RageBot_Mode, path);
        if (Globals::Settings::RageBot_Mode < 0 || Globals::Settings::RageBot_Mode > 1) Globals::Settings::RageBot_Mode = 0;
        Globals::Settings::RageBot_Click_Interval = ReadFloat(XS("Settings").c_str(), XS("RageBot_Click_Interval").c_str(), Globals::Settings::RageBot_Click_Interval, path);
        Globals::Settings::RageBot_Attack_Duration = ReadFloat(XS("Settings").c_str(), XS("RageBot_Attack_Duration").c_str(), Globals::Settings::RageBot_Attack_Duration, path);
        Globals::Settings::RageBot_Target_Height = ReadFloat(XS("Settings").c_str(), XS("RageBot_Target_Height").c_str(), Globals::Settings::RageBot_Target_Height, path);

        Globals::Settings::BushHide_Enabled = ReadBool(XS("Settings").c_str(), XS("BushHide_Enabled").c_str(), Globals::Settings::BushHide_Enabled, path);
        Globals::Settings::BushHide_Key = ReadInt(XS("Settings").c_str(), XS("BushHide_Key").c_str(), Globals::Settings::BushHide_Key, path);
        Globals::Settings::BushHide_Mode = ReadInt(XS("Settings").c_str(), XS("BushHide_Mode").c_str(), Globals::Settings::BushHide_Mode, path);
        Globals::Settings::BushHide_Saved_X = ReadFloat(XS("Settings").c_str(), XS("BushHide_Saved_X").c_str(), Globals::Settings::BushHide_Saved_X, path);
        Globals::Settings::BushHide_Saved_Y = ReadFloat(XS("Settings").c_str(), XS("BushHide_Saved_Y").c_str(), Globals::Settings::BushHide_Saved_Y, path);
        Globals::Settings::BushHide_Saved_Z = ReadFloat(XS("Settings").c_str(), XS("BushHide_Saved_Z").c_str(), Globals::Settings::BushHide_Saved_Z, path);
        Globals::Settings::TeleportTo_Enabled = ReadBool(XS("Settings").c_str(), XS("TeleportTo_Enabled").c_str(), Globals::Settings::TeleportTo_Enabled, path);
        Globals::Settings::TeleportTo_Key = ReadInt(XS("Settings").c_str(), XS("TeleportTo_Key").c_str(), Globals::Settings::TeleportTo_Key, path);
        Globals::Settings::TeleportTo_Mode = ReadInt(XS("Settings").c_str(), XS("TeleportTo_Mode").c_str(), Globals::Settings::TeleportTo_Mode, path);
        Globals::Settings::TeleportTo_Y_Offset = ReadFloat(XS("Settings").c_str(), XS("TeleportTo_Y_Offset").c_str(), Globals::Settings::TeleportTo_Y_Offset, path);
        Globals::Settings::TeleportTo_Speed = ReadFloat(XS("Settings").c_str(), XS("TeleportTo_Speed").c_str(), Globals::Settings::TeleportTo_Speed, path);
        Globals::Settings::FreezePlayer_Enabled = ReadBool(XS("Settings").c_str(), XS("FreezePlayer_Enabled").c_str(), Globals::Settings::FreezePlayer_Enabled, path);
        Globals::Settings::FreezePlayer_Key = ReadInt(XS("Settings").c_str(), XS("FreezePlayer_Key").c_str(), Globals::Settings::FreezePlayer_Key, path);
        Globals::Settings::FreezePlayer_Mode = ReadInt(XS("Settings").c_str(), XS("FreezePlayer_Mode").c_str(), Globals::Settings::FreezePlayer_Mode, path);
        Globals::Settings::Headless_Enabled = ReadBool(XS("Settings").c_str(), XS("Headless_Enabled").c_str(), Globals::Settings::Headless_Enabled, path);
        Globals::Settings::Head_Transparency_Enabled = ReadBool(XS("Settings").c_str(), XS("Head_Transparency_Enabled").c_str(), Globals::Settings::Head_Transparency_Enabled, path);
        Globals::Settings::Korblox_Enabled = ReadBool(XS("Settings").c_str(), XS("Korblox_Enabled").c_str(), Globals::Settings::Korblox_Enabled, path);
        Globals::Settings::AntiAFK_Enabled = ReadBool(XS("Settings").c_str(), XS("AntiAFK_Enabled").c_str(), Globals::Settings::AntiAFK_Enabled, path);
        Globals::Settings::AntiStomp = ReadBool(XS("Settings").c_str(), XS("AntiStomp").c_str(), Globals::Settings::AntiStomp, path);
        Globals::Settings::InvSort_Enabled = ReadBool(XS("Settings").c_str(), XS("InvSort_Enabled").c_str(), Globals::Settings::InvSort_Enabled, path);
        Globals::Settings::InvSort_Key = ReadInt(XS("Settings").c_str(), XS("InvSort_Key").c_str(), Globals::Settings::InvSort_Key, path);
        Globals::Settings::InvSort_Mode = ReadInt(XS("Settings").c_str(), XS("InvSort_Mode").c_str(), Globals::Settings::InvSort_Mode, path);
        {
            auto load_slot = [&](const char* key, char* dst, std::size_t cap) {
                std::string slot;
                ReadStr(XS("Settings").c_str(), key, dst ? dst : "", slot, path);
                std::size_t i = 0;
                if (!dst || cap == 0)
                    return;
                for (; i + 1 < cap && i < slot.size(); ++i)
                    dst[i] = slot[i];
                dst[i] = '\0';
            };
            load_slot(XS("InvSort_Slot1").c_str(), Globals::Settings::InvSort_Slot1, sizeof(Globals::Settings::InvSort_Slot1));
            load_slot(XS("InvSort_Slot2").c_str(), Globals::Settings::InvSort_Slot2, sizeof(Globals::Settings::InvSort_Slot2));
            load_slot(XS("InvSort_Slot3").c_str(), Globals::Settings::InvSort_Slot3, sizeof(Globals::Settings::InvSort_Slot3));
            load_slot(XS("InvSort_Slot4").c_str(), Globals::Settings::InvSort_Slot4, sizeof(Globals::Settings::InvSort_Slot4));
            load_slot(XS("InvSort_Slot5").c_str(), Globals::Settings::InvSort_Slot5, sizeof(Globals::Settings::InvSort_Slot5));
            load_slot(XS("InvSort_Slot6").c_str(), Globals::Settings::InvSort_Slot6, sizeof(Globals::Settings::InvSort_Slot6));
        }
        Globals::Settings::Notify_Enabled = ReadBool(XS("Settings").c_str(), XS("Notify_Enabled").c_str(), Globals::Settings::Notify_Enabled, path);
        Globals::Settings::Notify_Hit = ReadBool(XS("Settings").c_str(), XS("Notify_Hit").c_str(), Globals::Settings::Notify_Hit, path);
        Globals::Settings::Notify_Kill = ReadBool(XS("Settings").c_str(), XS("Notify_Kill").c_str(), Globals::Settings::Notify_Kill, path);
        Globals::Settings::Notify_Position = ReadInt(XS("Settings").c_str(), XS("Notify_Position").c_str(), Globals::Settings::Notify_Position, path);
        Globals::Settings::Notify_Duration = ReadFloat(XS("Settings").c_str(), XS("Notify_Duration").c_str(), Globals::Settings::Notify_Duration, path);
        Globals::Settings::Spinbot_Enabled = ReadBool(XS("Settings").c_str(), XS("Spinbot_Enabled").c_str(), Globals::Settings::Spinbot_Enabled, path);
        Globals::Settings::Spinbot_Key = ReadInt(XS("Settings").c_str(), XS("Spinbot_Key").c_str(), Globals::Settings::Spinbot_Key, path);
        Globals::Settings::Spinbot_Mode = ReadInt(XS("Settings").c_str(), XS("Spinbot_Mode").c_str(), Globals::Settings::Spinbot_Mode, path);
        Globals::Settings::Spinbot_Speed = ReadFloat(XS("Settings").c_str(), XS("Spinbot_Speed").c_str(), Globals::Settings::Spinbot_Speed, path);

        Globals::Settings::Noclip_Enabled = ReadBool(XS("Settings").c_str(), XS("Noclip_Enabled").c_str(), Globals::Settings::Noclip_Enabled, path);
        Globals::Settings::Noclip_Key = ReadInt(XS("Settings").c_str(), XS("Noclip_Key").c_str(), Globals::Settings::Noclip_Key, path);
        Globals::Settings::Noclip_Mode = ReadInt(XS("Settings").c_str(), XS("Noclip_Mode").c_str(), Globals::Settings::Noclip_Mode, path);

        Globals::Settings::NoJumpCooldown_Enabled = ReadBool(XS("Settings").c_str(), XS("NoJumpCooldown_Enabled").c_str(), Globals::Settings::NoJumpCooldown_Enabled, path);
        Globals::Settings::Jump_Enabled = ReadBool(XS("Settings").c_str(), XS("Jump_Enabled").c_str(), Globals::Settings::Jump_Enabled, path);
        Globals::Settings::Jump_Key = ReadInt(XS("Settings").c_str(), XS("Jump_Key").c_str(), Globals::Settings::Jump_Key, path);
        Globals::Settings::Jump_Mode = ReadInt(XS("Settings").c_str(), XS("Jump_Mode").c_str(), Globals::Settings::Jump_Mode, path);
        Globals::Settings::Jump_Value = ReadFloat(XS("Settings").c_str(), XS("Jump_Value").c_str(), Globals::Settings::Jump_Value, path);

        Globals::Settings::Freecam_Enabled = ReadBool(XS("Settings").c_str(), XS("Freecam_Enabled").c_str(), Globals::Settings::Freecam_Enabled, path);
        Globals::Settings::Freecam_Key = ReadInt(XS("Settings").c_str(), XS("Freecam_Key").c_str(), Globals::Settings::Freecam_Key, path);
        Globals::Settings::Freecam_Mode = ReadInt(XS("Settings").c_str(), XS("Freecam_Mode").c_str(), Globals::Settings::Freecam_Mode, path);
        Globals::Settings::Freecam_Speed = ReadFloat(XS("Settings").c_str(), XS("Freecam_Speed").c_str(), Globals::Settings::Freecam_Speed, path);
        Globals::Settings::Freecam_Sensitivity = ReadFloat(XS("Settings").c_str(), XS("Freecam_Sensitivity").c_str(), Globals::Settings::Freecam_Sensitivity, path);

        Globals::Settings::Fly_Enabled = ReadBool(XS("Settings").c_str(), XS("Fly_Enabled").c_str(), Globals::Settings::Fly_Enabled, path);
        Globals::Settings::Fly_Key = ReadInt(XS("Settings").c_str(), XS("Fly_Key").c_str(), Globals::Settings::Fly_Key, path);
        Globals::Settings::Fly_Mode = ReadInt(XS("Settings").c_str(), XS("Fly_Mode").c_str(), Globals::Settings::Fly_Mode, path);
        Globals::Settings::Fly_Type = ReadInt(XS("Settings").c_str(), XS("Fly_Type").c_str(), Globals::Settings::Fly_Type, path);
        Globals::Settings::Fly_Speed = ReadFloat(XS("Settings").c_str(), XS("Fly_Speed").c_str(), Globals::Settings::Fly_Speed, path);
        Globals::Settings::WalkSpeed_Enabled = ReadBool(XS("Settings").c_str(), XS("WalkSpeed_Enabled").c_str(), Globals::Settings::WalkSpeed_Enabled, path);
        Globals::Settings::WalkSpeed_Key = ReadInt(XS("Settings").c_str(), XS("WalkSpeed_Key").c_str(), Globals::Settings::WalkSpeed_Key, path);
        Globals::Settings::WalkSpeed_Mode = ReadInt(XS("Settings").c_str(), XS("WalkSpeed_Mode").c_str(), Globals::Settings::WalkSpeed_Mode, path);
        Globals::Settings::WalkSpeed_Type = ReadInt(XS("Settings").c_str(), XS("WalkSpeed_Type").c_str(), Globals::Settings::WalkSpeed_Type, path);
        Globals::Settings::WalkSpeed_Speed = ReadFloat(XS("Settings").c_str(), XS("WalkSpeed_Speed").c_str(), Globals::Settings::WalkSpeed_Speed, path);

        Globals::Settings::TickRate_Enabled = ReadBool(XS("Settings").c_str(), XS("TickRate_Enabled").c_str(), Globals::Settings::TickRate_Enabled, path);
        Globals::Settings::TickRate_Value = ReadFloat(XS("Settings").c_str(), XS("TickRate_Value").c_str(), Globals::Settings::TickRate_Value, path);
        Globals::Settings::TickRate_Key = ReadInt(XS("Settings").c_str(), XS("TickRate_Key").c_str(), Globals::Settings::TickRate_Key, path);
        Globals::Settings::TickRate_Mode = ReadInt(XS("Settings").c_str(), XS("TickRate_Mode").c_str(), Globals::Settings::TickRate_Mode, path);

        Globals::Settings::Hitsound = ReadBool(XS("Settings").c_str(), XS("Hitsound").c_str(), Globals::Settings::Hitsound, path);
        Globals::Settings::Hitsound_Type = ReadInt(XS("Settings").c_str(), XS("Hitsound_Type").c_str(), Globals::Settings::Hitsound_Type, path);
        Globals::Settings::Hitsound_Method = ReadInt(XS("Settings").c_str(), XS("Hitsound_Method").c_str(), Globals::Settings::Hitsound_Method, path);
        Globals::Settings::Hit_Tracers = ReadBool(XS("Settings").c_str(), XS("Hit_Tracers").c_str(), Globals::Settings::Hit_Tracers, path);
        Globals::Settings::Hit_Tracers_Method = ReadInt(XS("Settings").c_str(), XS("Hit_Tracers_Method").c_str(), Globals::Settings::Hit_Tracers_Method, path);
        ReadColor(XS("Settings").c_str(), XS("Hit_Tracers_Color").c_str(), Globals::Settings::Hit_Tracers_Color, path);
        Globals::Settings::Hit_Tracers_Duration = ReadFloat(XS("Settings").c_str(), XS("Hit_Tracers_Duration").c_str(), Globals::Settings::Hit_Tracers_Duration, path);
        Globals::Settings::Hit_Tracers_Curvy = ReadBool(XS("Settings").c_str(), XS("Hit_Tracers_Curvy").c_str(), Globals::Settings::Hit_Tracers_Curvy, path);

        Globals::Visuals::Enabled = ReadBool(XS("Visuals").c_str(), XS("Enabled").c_str(), Globals::Visuals::Enabled, path);
        Globals::Visuals::Esp_Preview_Enabled = ReadBool(XS("Visuals").c_str(), XS("Esp_Preview_Enabled").c_str(), Globals::Visuals::Esp_Preview_Enabled, path);
        Globals::Visuals::Esp_Preview_Opt_Out = ReadBool(XS("Visuals").c_str(), XS("Esp_Preview_Opt_Out").c_str(), Globals::Visuals::Esp_Preview_Opt_Out, path);
        Globals::Visuals::Esp_Preview_Mode = ReadInt(XS("Visuals").c_str(), XS("Esp_Preview_Mode").c_str(), Globals::Visuals::Esp_Preview_Mode, path);
        // Arsenal-only preview — migrate any saved "Current" (0) selection.
        Globals::Visuals::Esp_Preview_Mode = 1;
        Globals::Visuals::Esp_Preview_Spinning = ReadBool(XS("Visuals").c_str(), XS("Esp_Preview_Spinning").c_str(), Globals::Visuals::Esp_Preview_Spinning, path);
        Globals::Visuals::Esp_Preview_Freeze = ReadBool(XS("Visuals").c_str(), XS("Esp_Preview_Freeze").c_str(), Globals::Visuals::Esp_Preview_Freeze, path);
        Globals::Visuals::Esp_Preview_Spin_Speed = ReadFloat(XS("Visuals").c_str(), XS("Esp_Preview_Spin_Speed").c_str(), Globals::Visuals::Esp_Preview_Spin_Speed, path);
        if (Globals::Visuals::Esp_Preview_Spin_Speed < 0.05f)
            Globals::Visuals::Esp_Preview_Spin_Speed = 0.05f;
        if (Globals::Visuals::Esp_Preview_Spin_Speed > 5.f)
            Globals::Visuals::Esp_Preview_Spin_Speed = 5.f;
        Globals::Visuals::Client_Esp = ReadBool(XS("Visuals").c_str(), XS("Client_Esp").c_str(), Globals::Visuals::Client_Esp, path);
        Globals::Visuals::Box = ReadBool(XS("Visuals").c_str(), XS("Box").c_str(), Globals::Visuals::Box, path);
        Globals::Visuals::Box_Fill = ReadBool(XS("Visuals").c_str(), XS("Box_Fill").c_str(), Globals::Visuals::Box_Fill, path);
        Globals::Visuals::Box_Fill_Transparency = ReadFloat(XS("Visuals").c_str(), XS("Box_Fill_Transparency").c_str(), Globals::Visuals::Box_Fill_Transparency, path);
        Globals::Visuals::Box_Fill_Gradient = ReadBool(XS("Visuals").c_str(), XS("Box_Fill_Gradient").c_str(), Globals::Visuals::Box_Fill_Gradient, path);
        Globals::Visuals::Box_Fill_Gradient_Rotate = ReadBool(XS("Visuals").c_str(), XS("Box_Fill_Gradient_Rotate").c_str(), Globals::Visuals::Box_Fill_Gradient_Rotate, path);
        Globals::Visuals::Healthbar = ReadBool(XS("Visuals").c_str(), XS("Healthbar").c_str(), Globals::Visuals::Healthbar, path);
        Globals::Visuals::Health = ReadBool(XS("Visuals").c_str(), XS("Health").c_str(), Globals::Visuals::Health, path);
        Globals::Visuals::Name = ReadBool(XS("Visuals").c_str(), XS("Name").c_str(), Globals::Visuals::Name, path);
        Globals::Visuals::Distance = ReadBool(XS("Visuals").c_str(), XS("Distance").c_str(), Globals::Visuals::Distance, path);
        Globals::Visuals::Rig_Type = ReadBool(XS("Visuals").c_str(), XS("Rig_Type").c_str(), Globals::Visuals::Rig_Type, path);
        Globals::Visuals::Tool = ReadBool(XS("Visuals").c_str(), XS("Tool").c_str(), Globals::Visuals::Tool, path);
        Globals::Visuals::Movement_Status = ReadBool(XS("Visuals").c_str(), XS("Movement_Status").c_str(), Globals::Visuals::Movement_Status, path);
        Globals::Visuals::Wall_Check = ReadBool(XS("Visuals").c_str(), XS("Wall_Check").c_str(), Globals::Visuals::Wall_Check, path);
        Globals::Visuals::HeadDot = ReadBool(XS("Visuals").c_str(), XS("HeadDot").c_str(), Globals::Visuals::HeadDot, path);
        ReadColor(XS("Visuals").c_str(), XS("HeadDot_Color").c_str(), Globals::Visuals::HeadDot_Color, path);
        Globals::Visuals::HeadDot_Thickness = ReadFloat(XS("Visuals").c_str(), XS("HeadDot_Thickness").c_str(), Globals::Visuals::HeadDot_Thickness, path);
        Globals::Visuals::Skeleton = ReadBool(XS("Visuals").c_str(), XS("Skeleton").c_str(), Globals::Visuals::Skeleton, path);
        Globals::Visuals::Chams = ReadBool(XS("Visuals").c_str(), XS("Chams").c_str(), Globals::Visuals::Chams, path);
        Globals::Visuals::ChamsFade = ReadBool(XS("Visuals").c_str(), XS("ChamsFade").c_str(), Globals::Visuals::ChamsFade, path);
        Globals::Visuals::Chams_Fill = ReadBool(XS("Visuals").c_str(), XS("Chams_Fill").c_str(), Globals::Visuals::Chams_Fill, path);
        Globals::Visuals::Chams_Fill_Transparency = ReadFloat(XS("Visuals").c_str(), XS("Chams_Fill_Transparency").c_str(), Globals::Visuals::Chams_Fill_Transparency, path);
        Globals::Visuals::Chams_Outline = ReadBool(XS("Visuals").c_str(), XS("Chams_Outline").c_str(), Globals::Visuals::Chams_Outline, path);
        Globals::Visuals::Chams_Glow = ReadBool(XS("Visuals").c_str(), XS("Chams_Glow").c_str(), Globals::Visuals::Chams_Glow, path);
        Globals::Visuals::Chams_Glow_Strength = ReadFloat(XS("Visuals").c_str(), XS("Chams_Glow_Strength").c_str(), Globals::Visuals::Chams_Glow_Strength, path);
        Globals::Visuals::Chams_Shader = ReadInt(XS("Visuals").c_str(), XS("Chams_Shader").c_str(), Globals::Visuals::Chams_Shader, path);
        Globals::Visuals::Chams_Mode = ReadInt(XS("Visuals").c_str(), XS("Chams_Mode").c_str(), Globals::Visuals::Chams_Mode, path);
        Globals::Visuals::Chams_Occlusion = ReadBool(XS("Visuals").c_str(), XS("Chams_Occlusion").c_str(), Globals::Visuals::Chams_Occlusion, path);
        Globals::Visuals::Chams_OccludedMode = ReadInt(XS("Visuals").c_str(), XS("Chams_OccludedMode").c_str(), Globals::Visuals::Chams_OccludedMode, path);
        Globals::Visuals::Chams_OutlineStyle = ReadInt(XS("Visuals").c_str(), XS("Chams_OutlineStyle").c_str(), Globals::Visuals::Chams_OutlineStyle, path);
        Globals::Visuals::Chams_ParsingType = ReadInt(XS("Visuals").c_str(), XS("Chams_ParsingType").c_str(), Globals::Visuals::Chams_ParsingType, path);
        Globals::Visuals::Chams_FresnelPower = ReadFloat(XS("Visuals").c_str(), XS("Chams_FresnelPower").c_str(), Globals::Visuals::Chams_FresnelPower, path);
        Globals::Visuals::Chams_OutlineFade = ReadFloat(XS("Visuals").c_str(), XS("Chams_OutlineFade").c_str(), Globals::Visuals::Chams_OutlineFade, path);
        Globals::Visuals::Chams_HeadScale = ReadFloat(XS("Visuals").c_str(), XS("Chams_HeadScale").c_str(), Globals::Visuals::Chams_HeadScale, path);
        Globals::Visuals::Chams_ClientHeadScale = ReadFloat(XS("Visuals").c_str(), XS("Chams_ClientHeadScale").c_str(), Globals::Visuals::Chams_ClientHeadScale, path);
        Globals::Visuals::Native_Chams = ReadBool(XS("Visuals").c_str(), XS("Native_Chams").c_str(), Globals::Visuals::Native_Chams, path);
        Globals::Visuals::Native_Chams_Shader = ReadInt(XS("Visuals").c_str(), XS("Native_Chams_Shader").c_str(), Globals::Visuals::Native_Chams_Shader, path);
        Globals::Visuals::Native_Chams_Walls = ReadBool(XS("Visuals").c_str(), XS("Native_Chams_Walls").c_str(), Globals::Visuals::Native_Chams_Walls, path);
        Globals::Visuals::Native_Chams_Glow = ReadBool(XS("Visuals").c_str(), XS("Native_Chams_Glow").c_str(), Globals::Visuals::Native_Chams_Glow, path);
        Globals::Visuals::Native_Chams_Glow_Strength = ReadFloat(XS("Visuals").c_str(), XS("Native_Chams_Glow_Strength").c_str(), Globals::Visuals::Native_Chams_Glow_Strength, path);
        Globals::Visuals::Sky_Shader_Enabled = ReadBool(XS("Visuals").c_str(), XS("Sky_Shader_Enabled").c_str(), Globals::Visuals::Sky_Shader_Enabled, path);
        Globals::Visuals::Sky_Shader_Mode = ReadInt(XS("Visuals").c_str(), XS("Sky_Shader_Mode").c_str(), Globals::Visuals::Sky_Shader_Mode, path);
        Globals::Visuals::Sky_Shader_Tint = ReadBool(XS("Visuals").c_str(), XS("Sky_Shader_Tint").c_str(), Globals::Visuals::Sky_Shader_Tint, path);
        ReadColor(XS("Visuals").c_str(), XS("Sky_Shader_Tint_Color").c_str(), Globals::Visuals::Sky_Shader_Tint_Color, path);
        Globals::Visuals::Sky_Shader_Paused = ReadBool(XS("Visuals").c_str(), XS("Sky_Shader_Paused").c_str(), Globals::Visuals::Sky_Shader_Paused, path);
        Globals::Visuals::Engine_Chams = ReadBool(XS("Visuals").c_str(), XS("Engine_Chams").c_str(), Globals::Visuals::Engine_Chams, path);
        Globals::Visuals::Engine_Chams_Style = ReadInt(XS("Visuals").c_str(), XS("Engine_Chams_Style").c_str(), Globals::Visuals::Engine_Chams_Style, path);
        Globals::Visuals::Engine_Chams_Mode = ReadInt(XS("Visuals").c_str(), XS("Engine_Chams_Mode").c_str(), Globals::Visuals::Engine_Chams_Mode, path);
        Globals::Visuals::Engine_Chams_Color_Index = ReadInt(XS("Visuals").c_str(), XS("Engine_Chams_Color_Index").c_str(), Globals::Visuals::Engine_Chams_Color_Index, path);
        Globals::Visuals::Engine_Chams_Queue_Id = ReadInt(XS("Visuals").c_str(), XS("Engine_Chams_Queue_Id").c_str(), Globals::Visuals::Engine_Chams_Queue_Id, path);
        Globals::Visuals::Engine_Chams_Weapons = ReadBool(XS("Visuals").c_str(), XS("Engine_Chams_Weapons").c_str(), Globals::Visuals::Engine_Chams_Weapons, path);
        Globals::Visuals::Engine_Chams_Weapons_Style = ReadInt(XS("Visuals").c_str(), XS("Engine_Chams_Weapons_Style").c_str(), Globals::Visuals::Engine_Chams_Weapons_Style, path);
        Globals::Visuals::Engine_Chams_Weapons_Mode = ReadInt(XS("Visuals").c_str(), XS("Engine_Chams_Weapons_Mode").c_str(), Globals::Visuals::Engine_Chams_Weapons_Mode, path);
        Globals::Visuals::Engine_Chams_Weapons_Color_Index = ReadInt(XS("Visuals").c_str(), XS("Engine_Chams_Weapons_Color_Index").c_str(), Globals::Visuals::Engine_Chams_Weapons_Color_Index, path);
        ReadColor(XS("Visuals").c_str(), XS("Engine_Chams_Color").c_str(), Globals::Visuals::Colors::Engine_Chams, path);
        ReadColor(XS("Visuals").c_str(), XS("Engine_Chams_Weapons_Color").c_str(), Globals::Visuals::Colors::Engine_Chams_Weapons, path);
        Globals::Visuals::World_Chams = ReadBool(XS("Visuals").c_str(), XS("World_Chams").c_str(), Globals::Visuals::World_Chams, path);
        Globals::Visuals::World_Chams_Style = ReadInt(XS("Visuals").c_str(), XS("World_Chams_Style").c_str(), Globals::Visuals::World_Chams_Style, path);
        Globals::Visuals::World_Chams_Palette = ReadInt(XS("Visuals").c_str(), XS("World_Chams_Palette").c_str(), Globals::Visuals::World_Chams_Palette, path);
        Globals::Visuals::Map_Chams = ReadBool(XS("Visuals").c_str(), XS("Map_Chams").c_str(), Globals::Visuals::Map_Chams, path);
        Globals::Visuals::Map_Chams_Theme = ReadInt(XS("Visuals").c_str(), XS("Map_Chams_Theme").c_str(), Globals::Visuals::Map_Chams_Theme, path);
        Globals::Visuals::Map_Chams_Color_Strength = ReadFloat(XS("Visuals").c_str(), XS("Map_Chams_Color_Strength").c_str(), Globals::Visuals::Map_Chams_Color_Strength, path);
        Globals::Visuals::Map_Chams_Shine = ReadFloat(XS("Visuals").c_str(), XS("Map_Chams_Shine").c_str(), Globals::Visuals::Map_Chams_Shine, path);
        Globals::Visuals::Map_Reflection_Strength = ReadFloat(XS("Visuals").c_str(), XS("Map_Reflection_Strength").c_str(), Globals::Visuals::Map_Reflection_Strength, path);
        Globals::Visuals::Map_Reflect_Sky = ReadBool(XS("Visuals").c_str(), XS("Map_Reflect_Sky").c_str(), Globals::Visuals::Map_Reflect_Sky, path);
        Globals::Visuals::Map_Reflect_Objects = ReadBool(XS("Visuals").c_str(), XS("Map_Reflect_Objects").c_str(), Globals::Visuals::Map_Reflect_Objects, path);
        Globals::Visuals::Map_RTX_Sharpness = ReadFloat(XS("Visuals").c_str(), XS("Map_RTX_Sharpness").c_str(), Globals::Visuals::Map_RTX_Sharpness, path);
        Globals::Visuals::Map_RTX_Fresnel = ReadFloat(XS("Visuals").c_str(), XS("Map_RTX_Fresnel").c_str(), Globals::Visuals::Map_RTX_Fresnel, path);
        Globals::Visuals::Glow = ReadBool(XS("Visuals").c_str(), XS("Glow").c_str(), Globals::Visuals::Glow, path);
        Globals::Visuals::Glow_Strength = ReadFloat(XS("Visuals").c_str(), XS("Glow_Strength").c_str(), Globals::Visuals::Glow_Strength, path);
        Globals::Visuals::Snapline = ReadBool(XS("Visuals").c_str(), XS("Snapline").c_str(), Globals::Visuals::Snapline, path);
        Globals::Visuals::Snapline_Origin = ReadInt(XS("Visuals").c_str(), XS("Snapline_Origin").c_str(), Globals::Visuals::Snapline_Origin, path);
        Globals::Visuals::Snapline_Curvy = ReadBool(XS("Visuals").c_str(), XS("Snapline_Curvy").c_str(), Globals::Visuals::Snapline_Curvy, path);
        Globals::Visuals::CircleESP = ReadBool(XS("Visuals").c_str(), XS("CircleESP").c_str(), Globals::Visuals::CircleESP, path);
        Globals::Visuals::CircleESP_Box = ReadBool(XS("Visuals").c_str(), XS("CircleESP_Box").c_str(), Globals::Visuals::CircleESP_Box, path);
        Globals::Visuals::Radar = ReadBool(XS("Visuals").c_str(), XS("Radar").c_str(), Globals::Visuals::Radar, path);
        Globals::Visuals::Radar_Show_Map = ReadBool(XS("Visuals").c_str(), XS("Radar_Show_Map").c_str(), Globals::Visuals::Radar_Show_Map, path);
        Globals::Visuals::Radar_Show_Rings = ReadBool(XS("Visuals").c_str(), XS("Radar_Show_Rings").c_str(), Globals::Visuals::Radar_Show_Rings, path);
        Globals::Visuals::Radar_Show_Names = ReadBool(XS("Visuals").c_str(), XS("Radar_Show_Names").c_str(), Globals::Visuals::Radar_Show_Names, path);
        Globals::Visuals::Radar_Show_Distance = ReadBool(XS("Visuals").c_str(), XS("Radar_Show_Distance").c_str(), Globals::Visuals::Radar_Show_Distance, path);
        Globals::Visuals::Radar_Outline = ReadBool(XS("Visuals").c_str(), XS("Radar_Outline").c_str(), Globals::Visuals::Radar_Outline, path);
        Globals::Visuals::Radar_Size = ReadFloat(XS("Visuals").c_str(), XS("Radar_Size").c_str(), Globals::Visuals::Radar_Size, path);
        Globals::Visuals::Radar_Range = ReadFloat(XS("Visuals").c_str(), XS("Radar_Range").c_str(), Globals::Visuals::Radar_Range, path);
        Globals::Visuals::Radar_Marker_Size = ReadFloat(XS("Visuals").c_str(), XS("Radar_Marker_Size").c_str(), Globals::Visuals::Radar_Marker_Size, path);
        Globals::Visuals::Radar_Player_Style = ReadInt(XS("Visuals").c_str(), XS("Radar_Player_Style").c_str(), Globals::Visuals::Radar_Player_Style, path);
        Globals::Visuals::Trail = ReadBool(XS("Visuals").c_str(), XS("Trail").c_str(), Globals::Visuals::Trail, path);
        Globals::Visuals::Trail_Key = ReadInt(XS("Visuals").c_str(), XS("Trail_Key").c_str(), Globals::Visuals::Trail_Key, path);
        Globals::Visuals::Trail_Mode = ReadInt(XS("Visuals").c_str(), XS("Trail_Mode").c_str(), Globals::Visuals::Trail_Mode, path);
        Globals::Visuals::Trail_Duration = ReadFloat(XS("Visuals").c_str(), XS("Trail_Duration").c_str(), Globals::Visuals::Trail_Duration, path);
        Globals::Visuals::Trail_Thickness = ReadFloat(XS("Visuals").c_str(), XS("Trail_Thickness").c_str(), Globals::Visuals::Trail_Thickness, path);
        Globals::Visuals::Trail_Min_Distance = ReadFloat(XS("Visuals").c_str(), XS("Trail_Min_Distance").c_str(), Globals::Visuals::Trail_Min_Distance, path);
        Globals::Visuals::Trail_Fade = ReadBool(XS("Visuals").c_str(), XS("Trail_Fade").c_str(), Globals::Visuals::Trail_Fade, path);
        Globals::Visuals::Trail_Rainbow = ReadBool(XS("Visuals").c_str(), XS("Trail_Rainbow").c_str(), Globals::Visuals::Trail_Rainbow, path);
        Globals::Visuals::Trail_Glow = ReadBool(XS("Visuals").c_str(), XS("Trail_Glow").c_str(), Globals::Visuals::Trail_Glow, path);
        Globals::Visuals::Trail_Follow_Part = ReadInt(XS("Visuals").c_str(), XS("Trail_Follow_Part").c_str(), Globals::Visuals::Trail_Follow_Part, path);
        Globals::Visuals::Weather = ReadBool(XS("Visuals").c_str(), XS("Weather").c_str(), Globals::Visuals::Weather, path);
        Globals::Visuals::Weather_Mode = ReadInt(XS("Visuals").c_str(), XS("Weather_Mode").c_str(), Globals::Visuals::Weather_Mode, path);
        Globals::Visuals::Weather_Snow_Count = ReadInt(XS("Visuals").c_str(), XS("Weather_Snow_Count").c_str(), Globals::Visuals::Weather_Snow_Count, path);
        Globals::Visuals::Weather_Snow_Speed = ReadFloat(XS("Visuals").c_str(), XS("Weather_Snow_Speed").c_str(), Globals::Visuals::Weather_Snow_Speed, path);
        Globals::Visuals::Weather_Rain_Count = ReadInt(XS("Visuals").c_str(), XS("Weather_Rain_Count").c_str(), Globals::Visuals::Weather_Rain_Count, path);
        Globals::Visuals::Weather_Rain_Speed = ReadFloat(XS("Visuals").c_str(), XS("Weather_Rain_Speed").c_str(), Globals::Visuals::Weather_Rain_Speed, path);
        Globals::Visuals::Weather_Rain_Thickness = ReadFloat(XS("Visuals").c_str(), XS("Weather_Rain_Thickness").c_str(), Globals::Visuals::Weather_Rain_Thickness, path);
        Globals::Visuals::ChinaHat = ReadBool(XS("Visuals").c_str(), XS("ChinaHat").c_str(), Globals::Visuals::ChinaHat, path);
        Globals::Visuals::ChinaHat_Rainbow = ReadBool(XS("Visuals").c_str(), XS("ChinaHat_Rainbow").c_str(), Globals::Visuals::ChinaHat_Rainbow, path);
        Globals::Visuals::Sonar = ReadBool(XS("Visuals").c_str(), XS("Sonar").c_str(), Globals::Visuals::Sonar, path);
        Globals::Visuals::Crosshair = ReadBool(XS("Visuals").c_str(), XS("Crosshair").c_str(), Globals::Visuals::Crosshair, path);
        Globals::Visuals::Crosshair_Style = ReadInt(XS("Visuals").c_str(), XS("Crosshair_Style").c_str(), Globals::Visuals::Crosshair_Style, path);
        Globals::Visuals::Crosshair_Size = ReadFloat(XS("Visuals").c_str(), XS("Crosshair_Size").c_str(), Globals::Visuals::Crosshair_Size, path);
        Globals::Visuals::Crosshair_Gap = ReadFloat(XS("Visuals").c_str(), XS("Crosshair_Gap").c_str(), Globals::Visuals::Crosshair_Gap, path);
        Globals::Visuals::Crosshair_Thickness = ReadFloat(XS("Visuals").c_str(), XS("Crosshair_Thickness").c_str(), Globals::Visuals::Crosshair_Thickness, path);
        Globals::Visuals::Crosshair_Outline = ReadBool(XS("Visuals").c_str(), XS("Crosshair_Outline").c_str(), Globals::Visuals::Crosshair_Outline, path);
        Globals::Visuals::ViewAngles = ReadBool(XS("Visuals").c_str(), XS("ViewAngles").c_str(), Globals::Visuals::ViewAngles, path);
        Globals::Visuals::ViewAngles_Thickness = ReadFloat(XS("Visuals").c_str(), XS("ViewAngles_Thickness").c_str(), Globals::Visuals::ViewAngles_Thickness, path);
        Globals::Visuals::ViewAngles_Length = ReadFloat(XS("Visuals").c_str(), XS("ViewAngles_Length").c_str(), Globals::Visuals::ViewAngles_Length, path);
        Globals::Visuals::OffscreenArrows = ReadBool(XS("Visuals").c_str(), XS("OffscreenArrows").c_str(), Globals::Visuals::OffscreenArrows, path);
        Globals::Visuals::OffscreenArrows_Radius = ReadFloat(XS("Visuals").c_str(), XS("OffscreenArrows_Radius").c_str(), Globals::Visuals::OffscreenArrows_Radius, path);
        Globals::Visuals::OffscreenArrows_Size = ReadFloat(XS("Visuals").c_str(), XS("OffscreenArrows_Size").c_str(), Globals::Visuals::OffscreenArrows_Size, path);
        Globals::Visuals::OffscreenArrows_Distance = ReadBool(XS("Visuals").c_str(), XS("OffscreenArrows_Distance").c_str(), Globals::Visuals::OffscreenArrows_Distance, path);
        Globals::Visuals::Highlight_Enabled = ReadBool(XS("Visuals").c_str(), XS("Highlight_Enabled").c_str(), Globals::Visuals::Highlight_Enabled, path);
        Globals::Visuals::Highlight_Fill_Transparency = ReadFloat(XS("Visuals").c_str(), XS("Highlight_Fill_Transparency").c_str(), Globals::Visuals::Highlight_Fill_Transparency, path);
        Globals::Visuals::Highlight_Outline_Transparency = ReadFloat(XS("Visuals").c_str(), XS("Highlight_Outline_Transparency").c_str(), Globals::Visuals::Highlight_Outline_Transparency, path);
        Globals::Visuals::Highlight_Depth = ReadInt(XS("Visuals").c_str(), XS("Highlight_Depth").c_str(), Globals::Visuals::Highlight_Depth, path);
        Globals::Visuals::Sonar_Range = ReadFloat(XS("Visuals").c_str(), XS("Sonar_Range").c_str(), Globals::Visuals::Sonar_Range, path);
        Globals::Visuals::Sonar_Thickness = ReadFloat(XS("Visuals").c_str(), XS("Sonar_Thickness").c_str(), Globals::Visuals::Sonar_Thickness, path);
        Globals::Visuals::Esp_Scale = ReadFloat(XS("Visuals").c_str(), XS("Esp_Scale").c_str(), Globals::Visuals::Esp_Scale, path);
        if (Globals::Visuals::Esp_Scale < 0.5f || Globals::Visuals::Esp_Scale > 2.5f)
            Globals::Visuals::Esp_Scale = 1.f;
        Globals::Visuals::Fog = ReadBool(XS("Visuals").c_str(), XS("Fog").c_str(), Globals::Visuals::Fog, path);
        Globals::Visuals::Fog = false; // hard-off — lighting invalidate crashes
        Globals::Visuals::Fog_Start = ReadFloat(XS("Visuals").c_str(), XS("Fog_Start").c_str(), Globals::Visuals::Fog_Start, path);
        Globals::Visuals::Fog_End = ReadFloat(XS("Visuals").c_str(), XS("Fog_End").c_str(), Globals::Visuals::Fog_End, path);
        Globals::Visuals::Fog_Rainbow = ReadBool(XS("Visuals").c_str(), XS("Fog_Rainbow").c_str(), Globals::Visuals::Fog_Rainbow, path);
        Globals::Visuals::Fog_Rainbow_Speed = ReadFloat(XS("Visuals").c_str(), XS("Fog_Rainbow_Speed").c_str(), Globals::Visuals::Fog_Rainbow_Speed, path);
        Globals::Visuals::Fog_Glow = ReadBool(XS("Visuals").c_str(), XS("Fog_Glow").c_str(), Globals::Visuals::Fog_Glow, path);
        Globals::Visuals::Fog_Glow_Intensity = ReadFloat(XS("Visuals").c_str(), XS("Fog_Glow_Intensity").c_str(), Globals::Visuals::Fog_Glow_Intensity, path);
        Globals::Visuals::Render_Distance = ReadFloat(XS("Visuals").c_str(), XS("Render_Distance").c_str(), Globals::Visuals::Render_Distance, path);
        Globals::Visuals::ChamsFadeSpeed = ReadInt(XS("Visuals").c_str(), XS("ChamsFadeSpeed").c_str(), Globals::Visuals::ChamsFadeSpeed, path);
        Globals::Visuals::BoxFillSpeed = ReadInt(XS("Visuals").c_str(), XS("BoxFillSpeed").c_str(), Globals::Visuals::BoxFillSpeed, path);
        Globals::Visuals::Healthbar_Type = ReadInt(XS("Visuals").c_str(), XS("Healthbar_Type").c_str(), Globals::Visuals::Healthbar_Type, path);
        Globals::Visuals::Box_Type = ReadInt(XS("Visuals").c_str(), XS("Box_Type").c_str(), Globals::Visuals::Box_Type, path);
        Globals::Visuals::Box_Fill_Type = ReadInt(XS("Visuals").c_str(), XS("Box_Fill_Type").c_str(), Globals::Visuals::Box_Fill_Type, path);
        Globals::Visuals::Name_Type = ReadInt(XS("Visuals").c_str(), XS("Name_Type").c_str(), Globals::Visuals::Name_Type, path);
        Globals::Visuals::Gap = ReadInt(XS("Visuals").c_str(), XS("Gap").c_str(), Globals::Visuals::Gap, path);
        Globals::Visuals::Thickness = ReadInt(XS("Visuals").c_str(), XS("Thickness").c_str(), Globals::Visuals::Thickness, path);
        ReadColor(XS("Visuals").c_str(), XS("Box").c_str(), Globals::Visuals::Colors::Box, path);
        ReadColor(XS("Visuals").c_str(), XS("BoxFill_Top").c_str(), Globals::Visuals::Colors::BoxFill_Top, path);
        ReadColor(XS("Visuals").c_str(), XS("BoxFill_Bottom").c_str(), Globals::Visuals::Colors::BoxFill_Bottom, path);
        ReadColor(XS("Visuals").c_str(), XS("Healthbar").c_str(), Globals::Visuals::Colors::Healthbar, path);
        ReadColor(XS("Visuals").c_str(), XS("Name").c_str(), Globals::Visuals::Colors::Name, path);
        ReadColor(XS("Visuals").c_str(), XS("Distance").c_str(), Globals::Visuals::Colors::Distance, path);
        ReadColor(XS("Visuals").c_str(), XS("Rig_Type").c_str(), Globals::Visuals::Colors::Rig_Type, path);
        ReadColor(XS("Visuals").c_str(), XS("Tool").c_str(), Globals::Visuals::Colors::Tool, path);
        ReadColor(XS("Visuals").c_str(), XS("Movement_Status").c_str(), Globals::Visuals::Colors::Movement_Status, path);
        ReadColor(XS("Visuals").c_str(), XS("Health").c_str(), Globals::Visuals::Colors::Health, path);
        ReadColor(XS("Visuals").c_str(), XS("Skeleton").c_str(), Globals::Visuals::Colors::Skeleton, path);
        ReadColor(XS("Visuals").c_str(), XS("Glow").c_str(), Globals::Visuals::Colors::Glow, path);
        ReadColor(XS("Visuals").c_str(), XS("Snapline").c_str(), Globals::Visuals::Colors::Snapline, path);
        ReadColor(XS("Visuals").c_str(), XS("CircleESP").c_str(), Globals::Visuals::Colors::CircleESP, path);
        ReadColor(XS("Visuals").c_str(), XS("Radar").c_str(), Globals::Visuals::Colors::Radar, path);
        ReadColor(XS("Visuals").c_str(), XS("Radar_Team").c_str(), Globals::Visuals::Colors::Radar_Team, path);
        ReadColor(XS("Visuals").c_str(), XS("Radar_Local").c_str(), Globals::Visuals::Colors::Radar_Local, path);
        ReadColor(XS("Visuals").c_str(), XS("Radar_Map").c_str(), Globals::Visuals::Colors::Radar_Map, path);
        ReadColor(XS("Visuals").c_str(), XS("Trail").c_str(), Globals::Visuals::Colors::Trail, path);
        ReadColor(XS("Visuals").c_str(), XS("Weather_Rain").c_str(), Globals::Visuals::Colors::Weather_Rain, path);
        ReadColor(XS("Visuals").c_str(), XS("ChinaHat").c_str(), Globals::Visuals::Colors::ChinaHat, path);
        ReadColor(XS("Visuals").c_str(), XS("Sonar").c_str(), Globals::Visuals::Colors::Sonar, path);
        ReadColor(XS("Visuals").c_str(), XS("Crosshair").c_str(), Globals::Visuals::Colors::Crosshair, path);
        ReadColor(XS("Visuals").c_str(), XS("Crosshair_Outline").c_str(), Globals::Visuals::Colors::Crosshair_Outline, path);
        ReadColor(XS("Visuals").c_str(), XS("ViewAngles").c_str(), Globals::Visuals::Colors::ViewAngles, path);
        ReadColor(XS("Visuals").c_str(), XS("OffscreenArrows").c_str(), Globals::Visuals::Colors::OffscreenArrows, path);
        ReadColor(XS("Visuals").c_str(), XS("Highlight_Fill").c_str(), Globals::Visuals::Highlight_Fill, path);
        ReadColor(XS("Visuals").c_str(), XS("Highlight_Outline").c_str(), Globals::Visuals::Highlight_Outline, path);
        ReadColor(XS("Visuals").c_str(), XS("Sonar_Dot").c_str(), Globals::Visuals::Colors::Sonar_Dot, path);
        ReadColor(XS("Visuals").c_str(), XS("Fog").c_str(), Globals::Visuals::Colors::Fog, path);
        ReadColor(XS("Visuals").c_str(), XS("Fog_Glow").c_str(), Globals::Visuals::Colors::Fog_Glow, path);
        ReadColor(XS("Visuals").c_str(), XS("Chams").c_str(), Globals::Visuals::Colors::Chams, path);
        ReadColor(XS("Visuals").c_str(), XS("ChamsOutline").c_str(), Globals::Visuals::Colors::ChamsOutline, path);
        ReadColor(XS("Visuals").c_str(), XS("ChamsFresnel").c_str(), Globals::Visuals::Colors::ChamsFresnel, path);
        ReadColor(XS("Visuals").c_str(), XS("ChamsOccluded").c_str(), Globals::Visuals::Colors::ChamsOccluded, path);
        ReadColor(XS("Visuals").c_str(), XS("ChamsOccludedFresnel").c_str(), Globals::Visuals::Colors::ChamsOccludedFresnel, path);
        ReadColor(XS("Visuals").c_str(), XS("Colors_Native_Chams").c_str(), Globals::Visuals::Colors::Native_Chams, path);
        ReadColor(XS("Visuals").c_str(), XS("Colors_Native_Glow").c_str(), Globals::Visuals::Colors::Native_Glow, path);
        ReadColor(XS("Visuals").c_str(), XS("World_Chams").c_str(), Globals::Visuals::Colors::World_Chams, path);
        ReadColor(XS("Visuals").c_str(), XS("Map_Chams").c_str(), Globals::Visuals::Colors::Map_Chams, path);
        ReadColor(XS("Visuals").c_str(), XS("Healthbar_Top").c_str(), Globals::Visuals::Colors::Healthbar_Top, path);
        ReadColor(XS("Visuals").c_str(), XS("Healthbar_Middle").c_str(), Globals::Visuals::Colors::Healthbar_Middle, path);
        ReadColor(XS("Visuals").c_str(), XS("Healthbar_Bottom").c_str(), Globals::Visuals::Colors::Healthbar_Bottom, path);

        const int fileVer = ReadInt(XS("Meta").c_str(), XS("FormatVersion").c_str(), 0, path);
        g_ini_read = nullptr;
        SetLastConfigName(name);

        // Never rewrite on Load — Save freezes ESP/overlay for a long hitch.
        // Format upgrades can be written the next time the user explicitly Saves.
        (void)upgrade;
        (void)fileVer;

        return true;
        }
        catch (...)
        {
            g_ini_read = nullptr;
            return false;
        }
    }

    inline bool AutoLoadLast()
    {
        std::string name = GetLastConfigName();
        if (name.empty() || !Exists(name))
            name = FindNewestConfigName();
        if (name.empty() || !Exists(name))
            return false;
        return Load(name, true);
    }
}
