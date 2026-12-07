#pragma once

// Detect / attach Roblox launched via stock client or common bootstrappers:
// Bloxstrap, Fishstrap, Froststrap, Voidstrap, Lunastrap, Plexity, etc.
// Also supports Fishstrap/Bloxstrap Ansel rename (eurotrucks2.exe) — but only when
// the process path is a real Roblox install (never bare Euro Truck Simulator).

#include <Windows.h>
#include <TlHelp32.h>
#include <Psapi.h>
#include <ShlObj.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "Shell32.lib")

namespace RobloxClient
{
    inline const char* const kPlayerExeA[] = {
        "RobloxPlayerBeta.exe",
        "eurotrucks2.exe", // Bloxstrap / Fishstrap / Froststrap Ansel rename
    };

    inline const wchar_t* const kPlayerExeW[] = {
        L"RobloxPlayerBeta.exe",
        L"eurotrucks2.exe",
    };

    // Markers that prove a folder is a Roblox player build (not ETS2).
    inline const char* const kRobloxSidecars[] = {
        "RobloxPlayerBeta.dll",
        "RobloxCrashHandler.exe",
        "RobloxPlayerBeta.exe",
    };

    // LocalAppData relative roots that host player builds.
    // Covers stock + popular Bloxstrap forks (Versions + Voidstrap's RblxVersions +
    // older static Roblox\Player layouts some forks briefly used).
    inline const char* const kVersionsRoots[] = {
        "Roblox\\Versions",
        "Bloxstrap\\Versions",
        "Bloxstrap\\Roblox\\Player",
        "Fishstrap\\Versions",
        "Fishstrap\\Roblox\\Player",
        "Froststrap\\Versions",
        "Froststrap\\Roblox\\Player",
        "Voidstrap\\Versions",
        "Voidstrap\\RblxVersions",
        "Voidstrap\\Roblox\\Player",
        "Lunastrap\\Versions",
        "Plexity\\Versions",
        "Opal\\Versions",
        "Lune\\Versions",
        "Starstrap\\Versions",
        "Sinewave\\Versions",
    };

    // Bootstrapper app folders under LocalAppData (for State.json / PlayerState.json).
    inline const char* const kBootstrapperApps[] = {
        "Bloxstrap",
        "Fishstrap",
        "Froststrap",
        "Voidstrap",
        "Lunastrap",
        "Plexity",
        "Opal",
        "Lune",
        "Starstrap",
        "Sinewave",
    };

    inline bool IsPlayerExeA(const char* name)
    {
        if (!name || !name[0])
            return false;
        for (const char* exe : kPlayerExeA)
        {
            if (_stricmp(name, exe) == 0)
                return true;
        }
        return false;
    }

    inline bool IsPlayerExeW(const wchar_t* name)
    {
        if (!name || !name[0])
            return false;
        for (const wchar_t* exe : kPlayerExeW)
        {
            if (_wcsicmp(name, exe) == 0)
                return true;
        }
        return false;
    }

    inline bool LooksLikeVersionHash(const std::string& s)
    {
        if (s.size() != 8 + 16)
            return false;
        if (_strnicmp(s.c_str(), "version-", 8) != 0)
            return false;
        for (size_t i = 8; i < s.size(); ++i)
        {
            const char c = s[i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
                return false;
        }
        return true;
    }

    inline std::string ToLower(std::string s)
    {
        for (char& c : s)
        {
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c - 'A' + 'a');
        }
        return s;
    }

    inline bool PathHasBootstrapperHint(const std::string& path_lower)
    {
        static const char* hints[] = {
            "\\roblox\\",
            "\\bloxstrap\\",
            "\\fishstrap\\",
            "\\froststrap\\",
            "\\voidstrap\\",
            "\\lunastrap\\",
            "\\plexity\\",
            "\\opal\\",
            "\\lune\\",
            "\\starstrap\\",
            "\\sinewave\\",
            "\\rblxversions\\",
            "\\versions\\version-",
        };
        for (const char* h : hints)
        {
            if (path_lower.find(h) != std::string::npos)
                return true;
        }
        return false;
    }

    inline bool FolderHasSidecar(const std::string& folder)
    {
        for (const char* name : kRobloxSidecars)
        {
            const std::string path = folder + "\\" + name;
            const DWORD attrs = GetFileAttributesA(path.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY))
                return true;
        }
        return false;
    }

    inline bool FolderHasPlayerExe(const std::string& folder)
    {
        for (const char* exe : kPlayerExeA)
        {
            const std::string path = folder + "\\" + exe;
            const DWORD attrs = GetFileAttributesA(path.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY))
                return true;
        }
        return false;
    }

    // True Roblox client folder (rejects random eurotrucks2.exe from ETS2).
    inline bool IsRobloxInstallFolder(const std::string& folder)
    {
        if (folder.empty())
            return false;
        if (FolderHasSidecar(folder))
            return true;
        return PathHasBootstrapperHint(ToLower(folder + "\\"));
    }

    inline bool QueryProcessImagePath(DWORD pid, std::string& out_path)
    {
        out_path.clear();
        HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!proc)
            return false;
        wchar_t wpath[MAX_PATH * 2]{};
        DWORD n = static_cast<DWORD>(sizeof(wpath) / sizeof(wpath[0]));
        bool ok = false;
        if (QueryFullProcessImageNameW(proc, 0, wpath, &n) && n > 0)
        {
            char path[MAX_PATH * 4]{};
            if (WideCharToMultiByte(CP_UTF8, 0, wpath, -1, path,
                                    static_cast<int>(sizeof(path)), nullptr, nullptr) > 0)
            {
                out_path = path;
                ok = true;
            }
        }
        CloseHandle(proc);
        return ok;
    }

    inline std::string ParentDir(const std::string& path)
    {
        const auto sep = path.find_last_of("\\/");
        if (sep == std::string::npos)
            return {};
        return path.substr(0, sep);
    }

    inline std::string FileName(const std::string& path)
    {
        const auto sep = path.find_last_of("\\/");
        if (sep == std::string::npos)
            return path;
        return path.substr(sep + 1);
    }

    // Walk path segments for version-XXXXXXXXXXXXXXXX.
    inline std::string VersionFromPath(const std::string& path)
    {
        std::string cur = path;
        for (int i = 0; i < 8 && !cur.empty(); ++i)
        {
            const std::string leaf = FileName(cur);
            if (LooksLikeVersionHash(leaf))
                return leaf;
            cur = ParentDir(cur);
        }
        return {};
    }

    inline std::string ExtractVersionGuidJson(const std::string& json)
    {
        // Prefer "VersionGuid":"version-...."
        const char* keys[] = { "\"VersionGuid\"", "\"PlayerVersionGuid\"", "\"versionGuid\"" };
        for (const char* key : keys)
        {
            const size_t k = json.find(key);
            if (k == std::string::npos)
                continue;
            const size_t q1 = json.find('"', json.find(':', k));
            if (q1 == std::string::npos)
                continue;
            const size_t q2 = json.find('"', q1 + 1);
            if (q2 == std::string::npos || q2 <= q1 + 1)
                continue;
            std::string v = json.substr(q1 + 1, q2 - q1 - 1);
            if (LooksLikeVersionHash(v))
                return v;
        }
        // Nested Player.VersionGuid style — grab first version- hash in file.
        const size_t p = json.find("version-");
        if (p != std::string::npos && p + 24 <= json.size())
        {
            std::string v = json.substr(p, 24);
            if (LooksLikeVersionHash(v))
                return v;
        }
        return {};
    }

    inline std::string ReadVersionGuidFile(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return {};
        std::string body((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (body.size() > 2 * 1024 * 1024)
            body.resize(2 * 1024 * 1024);
        return ExtractVersionGuidJson(body);
    }

    inline std::string LocalAppData()
    {
        char local[MAX_PATH]{};
        if (FAILED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local)))
            return {};
        return local;
    }

    // Read VersionGuid from bootstrapper state files (PlayerState.json / RobloxState.json / State.json).
    inline std::string VersionFromBootstrapperState()
    {
        const std::string base = LocalAppData();
        if (base.empty())
            return {};

        static const char* files[] = {
            "PlayerState.json",
            "RobloxState.json",
            "State.json",
        };

        for (const char* app : kBootstrapperApps)
        {
            for (const char* file : files)
            {
                const std::string v = ReadVersionGuidFile(base + "\\" + app + "\\" + file);
                if (!v.empty())
                    return v;
            }
        }
        return {};
    }

    inline bool IsRealRobloxProcess(DWORD pid, const wchar_t* exe_name, std::string* path_out = nullptr)
    {
        std::string path;
        if (!QueryProcessImagePath(pid, path) || path.empty())
            return false;
        if (path_out)
            *path_out = path;

        const std::string folder = ParentDir(path);
        // RobloxPlayerBeta is unambiguous. eurotrucks2 needs install proof.
        if (_wcsicmp(exe_name, L"RobloxPlayerBeta.exe") == 0)
            return IsRobloxInstallFolder(folder) || PathHasBootstrapperHint(ToLower(path));

        return IsRobloxInstallFolder(folder);
    }

    inline SIZE_T WorkingSet(DWORD pid)
    {
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
        if (!h)
            h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h)
            return 0;
        PROCESS_MEMORY_COUNTERS pmc{};
        SIZE_T ws = 0;
        if (GetProcessMemoryInfo(h, &pmc, sizeof(pmc)))
            ws = pmc.WorkingSetSize;
        CloseHandle(h);
        return ws;
    }

    struct Found
    {
        std::uint32_t pid = 0;
        std::string exe;  // RobloxPlayerBeta.exe / eurotrucks2.exe
        std::string path; // full image path
        std::string version; // version-xxxxxxxx if known
    };

    inline Found& Attached()
    {
        static Found s;
        return s;
    }

    inline Found FindRunning()
    {
        Found best{};
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE)
            return best;

        PROCESSENTRY32W pe{};
        pe.dwSize = sizeof(pe);
        SIZE_T best_ws = 0;
        if (Process32FirstW(snap, &pe))
        {
            do
            {
                if (!IsPlayerExeW(pe.szExeFile))
                    continue;

                std::string path;
                if (!IsRealRobloxProcess(pe.th32ProcessID, pe.szExeFile, &path))
                    continue;

                const SIZE_T ws = WorkingSet(pe.th32ProcessID);
                if (!best.pid || ws >= best_ws)
                {
                    best.pid = pe.th32ProcessID;
                    best_ws = ws;
                    best.path = path;
                    char narrow[64]{};
                    WideCharToMultiByte(CP_UTF8, 0, pe.szExeFile, -1, narrow,
                                        static_cast<int>(sizeof(narrow)), nullptr, nullptr);
                    best.exe = narrow;
                    best.version = VersionFromPath(path);
                    if (best.version.empty())
                        best.version = VersionFromBootstrapperState();
                }
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
        return best;
    }

    inline bool IsRunning()
    {
        return FindRunning().pid != 0;
    }

    // Collect every Versions/RblxVersions/Player-style root under LocalAppData.
    inline std::vector<std::string> EnumInstallRoots()
    {
        std::vector<std::string> roots;
        const std::string base = LocalAppData();
        if (base.empty())
            return roots;

        auto add_if_dir = [&](const std::string& p)
        {
            const DWORD a = GetFileAttributesA(p.c_str());
            if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY))
                return;
            for (const auto& e : roots)
            {
                if (_stricmp(e.c_str(), p.c_str()) == 0)
                    return;
            }
            roots.push_back(p);
        };

        for (const char* rel : kVersionsRoots)
            add_if_dir(base + "\\" + rel);

        // Catch unknown *strap forks: %LOCALAPPDATA%\*strap*\Versions and \RblxVersions
        WIN32_FIND_DATAA fd{};
        HANDLE h = FindFirstFileA((base + "\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE)
        {
            do
            {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                    continue;
                if (fd.cFileName[0] == '.')
                    continue;
                std::string name = fd.cFileName;
                const std::string lower = ToLower(name);
                const bool strap =
                    lower.find("strap") != std::string::npos ||
                    lower == "plexity" || lower == "opal" || lower == "lune" ||
                    lower == "sinewave";
                if (!strap)
                    continue;
                add_if_dir(base + "\\" + name + "\\Versions");
                add_if_dir(base + "\\" + name + "\\RblxVersions");
                add_if_dir(base + "\\" + name + "\\Roblox\\Player");
                add_if_dir(base + "\\" + name + "\\Roblox\\Versions");
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        return roots;
    }

    template <typename DriverPtr>
    inline std::uint64_t ModuleBase(DriverPtr driver)
    {
        if (!driver || !driver->Get_Handle())
            return 0;

        if (const std::uint64_t cached = driver->Get_Module())
            return cached;

        if (!Attached().exe.empty())
        {
            if (const std::uint64_t m = driver->GetModuleBase(Attached().exe))
                return m;
        }

        for (const char* exe : kPlayerExeA)
        {
            if (const std::uint64_t m = driver->GetModuleBase(exe))
                return m;
        }
        return 0;
    }
}
