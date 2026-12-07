#include "SelfDestruct.h"

#include <Windows.h>
#include <cwctype>
#include <filesystem>
#include <string>
#include <vector>

#include "Globals.hxx"
#include "Core/Features/Cheats/Visuals/WorldChams/WorldChams.h"
#include "Core/Features/Cheats/Visuals/EngineChams/EngineChams.h"
#include "Core/Features/Cheats/Visuals/SkyShader/SkyShader.h"
#include "Core/Features/Cheats/Rivals/SkinChanger/SkinChanger.h"
#include "Core/Features/Cheats/Rivals/SkinChanger/RivalsSkinChangerUI.h"
#include "Core/Features/Cheats/SkinChanger/SkinChanger.h"
#include "Core/WebAuth/skStr.h"

namespace fs = std::filesystem;

namespace SelfDestruct
{
namespace
{

std::wstring ExePath()
{
    wchar_t exe[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return {};
    return exe;
}

std::wstring ExeDir()
{
    std::wstring full = ExePath();
    const auto slash = full.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
        return {};
    full.resize(slash);
    return full;
}

bool ContainsI(const std::wstring& text, const wchar_t* needle)
{
    if (!needle || !needle[0])
        return false;
    const std::wstring n = needle;
    if (text.size() < n.size())
        return false;
    for (std::size_t i = 0; i + n.size() <= text.size(); ++i)
    {
        bool match = true;
        for (std::size_t k = 0; k < n.size(); ++k)
        {
            if (std::towlower(text[i + k]) != std::towlower(n[k]))
            {
                match = false;
                break;
            }
        }
        if (match)
            return true;
    }
    return false;
}

bool DirHasSource(const fs::path& dir)
{
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec))
        return true;
    for (const auto& entry : fs::directory_iterator(dir, ec))
    {
        if (ec)
            return true;
        const auto ext = entry.path().extension().wstring();
        const auto name = entry.path().filename().wstring();
        if (ContainsI(ext, L".cpp") || ContainsI(ext, L".h") || ContainsI(ext, L".hpp")
            || ContainsI(ext, L".hxx") || ContainsI(name, L".vcxproj") || ContainsI(ext, L".sln"))
            return true;
    }
    return false;
}

void WipeFile(const fs::path& path)
{
    std::error_code ec;
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    fs::remove(path, ec);
}

void WipeTempProfiles()
{
    wchar_t temp[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, temp))
        return;
    std::error_code ec;
    const fs::path root(temp);
    if (!fs::exists(root, ec))
        return;
    for (const auto& entry : fs::directory_iterator(root, ec))
    {
        if (ec)
            break;
        const std::wstring name = entry.path().filename().wstring();
        if (!ContainsI(name, L"kerosene") && !ContainsI(name, L"module"))
            continue;
        SetFileAttributesW(entry.path().c_str(), FILE_ATTRIBUTE_NORMAL);
        if (entry.is_directory(ec))
            fs::remove_all(entry.path(), ec);
        else
            WipeFile(entry.path());
    }
}

void WipeBuildArtifacts()
{
    const std::wstring dir = ExeDir();
    if (dir.empty())
        return;
    const fs::path root(dir);
    if (DirHasSource(root))
        return;
    const bool build_dir = ContainsI(dir, L"\\x64\\") || ContainsI(dir, L"\\Release")
        || ContainsI(dir, L"\\Debug") || ContainsI(dir, L"\\Build");
    if (!build_dir)
        return;

    const std::wstring self = ExePath();
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(root, ec))
    {
        if (ec || !entry.is_regular_file(ec))
            continue;
        if (_wcsicmp(entry.path().c_str(), self.c_str()) == 0)
            continue;
        const std::wstring ext = entry.path().extension().wstring();
        const bool artifact = ContainsI(ext, L".pdb") || ContainsI(ext, L".ilk")
            || ContainsI(ext, L".exp") || ContainsI(ext, L".obj") || ContainsI(ext, L".iobj")
            || ContainsI(ext, L".ipdb") || ContainsI(ext, L".idb") || ContainsI(ext, L".map")
            || ContainsI(ext, L".cfg") || ContainsI(ext, L".tlog");
        if (artifact)
            WipeFile(entry.path());
    }
}

}

void Run()
{
    Globals::Settings::Reset_Features();
    Globals::Visuals::Reset_Features();
    Globals::BladeBall::Reset();
    WorldChams::Shutdown();
    EngineChams::Shutdown();
    SkyShader::Shutdown();
    skinchanger::shutdown();
    g_SkinChanger.RestoreBulletBeams();
    RivalsSkinUI::ShutdownThumbs();

    WipeTempProfiles();
    WipeBuildArtifacts();

    ExitProcess(0);
}
}
