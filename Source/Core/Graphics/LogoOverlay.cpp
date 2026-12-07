#define NOMINMAX
#include "LogoOverlay.h"

#include "../../Globals.hxx"
#include "../WebAuth/skStr.h"

#include <Windows.h>
#include <d3d11.h>
#include <imgui.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <stb_image.h>

namespace LogoOverlay {
namespace {

std::mutex g_mtx;
std::vector<std::uint8_t> g_png;
std::atomic<bool> g_bytes_ready{ false };
std::atomic<bool> g_fetch_started{ false };

ID3D11ShaderResourceView* g_srv = nullptr;
int g_tex_w = 0;
int g_tex_h = 0;

std::wstring CachePath()
{
    char* ad = nullptr;
    size_t al = 0;
    _dupenv_s(&ad, &al, "LOCALAPPDATA");
    std::string base = (ad && ad[0]) ? std::string(ad) : std::string();
    if (ad)
        free(ad);
    if (base.empty())
        base = "C:\\";
    base += "\\Module";
    CreateDirectoryA(base.c_str(), nullptr);
    base += "\\logo.png";
    wchar_t w[MAX_PATH]{};
    MultiByteToWideChar(CP_UTF8, 0, base.c_str(), -1, w, MAX_PATH);
    return w;
}

bool ReadFileBytes(const std::wstring& path, std::vector<std::uint8_t>& out)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(f, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 4 * 1024 * 1024)
    {
        CloseHandle(f);
        return false;
    }
    out.resize((size_t)sz.QuadPart);
    DWORD rd = 0;
    const BOOL ok = ReadFile(f, out.data(), (DWORD)out.size(), &rd, nullptr);
    CloseHandle(f);
    if (!ok || rd != out.size())
    {
        out.clear();
        return false;
    }
    return true;
}

bool WriteFileBytes(const std::wstring& path, const std::vector<std::uint8_t>& data)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    DWORD wr = 0;
    const BOOL ok = WriteFile(f, data.data(), (DWORD)data.size(), &wr, nullptr);
    CloseHandle(f);
    return ok && wr == data.size();
}

ID3D11ShaderResourceView* CreateSrv(ID3D11Device* device, const std::uint8_t* data, size_t size, int* out_w, int* out_h)
{
    if (!device || !data || size < 8)
        return nullptr;
    int w = 0, h = 0, ch = 0;
    unsigned char* px = stbi_load_from_memory(data, (int)size, &w, &h, &ch, 4);
    if (!px || w <= 0 || h <= 0)
    {
        if (px)
            stbi_image_free(px);
        return nullptr;
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = (UINT)w;
    desc.Height = (UINT)h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{};
    init.pSysMem = px;
    init.SysMemPitch = (UINT)(w * 4);
    ID3D11Texture2D* tex = nullptr;
    HRESULT hr = device->CreateTexture2D(&desc, &init, &tex);
    stbi_image_free(px);
    if (FAILED(hr) || !tex)
        return nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    hr = device->CreateShaderResourceView(tex, nullptr, &srv);
    tex->Release();
    if (FAILED(hr) || !srv)
        return nullptr;
    if (out_w)
        *out_w = w;
    if (out_h)
        *out_h = h;
    return srv;
}

} // namespace

std::wstring ExeDirLogoPath()
{
    wchar_t mod[MAX_PATH]{};
    GetModuleFileNameW(nullptr, mod, MAX_PATH);
    std::wstring path(mod);
    const size_t slash = path.find_last_of(L"\\/");
    if (slash != std::wstring::npos)
        path.resize(slash + 1);
    path += L"assets\\logo.png";
    return path;
}

void StartPreload()
{
    if (g_fetch_started.exchange(true))
        return;

    // Seed purple Module mark immediately. Prefer the logo shipped next to the
    // exe so stale sparkle/Clarity caches cannot stick around.
    {
        std::vector<std::uint8_t> bundled;
        if (!ReadFileBytes(ExeDirLogoPath(), bundled))
            ReadFileBytes(CachePath(), bundled);
        if (!bundled.empty())
        {
            WriteFileBytes(CachePath(), bundled);
            std::lock_guard<std::mutex> lk(g_mtx);
            g_png.swap(bundled);
            g_bytes_ready.store(true);
        }
    }

}

void Tick(ID3D11Device* device)
{
    if (!device || !g_bytes_ready.load())
        return;
    std::vector<std::uint8_t> copy;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        copy = g_png;
        g_bytes_ready.store(false);
    }
    if (copy.empty())
        return;
    int tw = 0, th = 0;
    ID3D11ShaderResourceView* srv = CreateSrv(device, copy.data(), copy.size(), &tw, &th);
    if (!srv)
        return;
    if (g_srv)
        g_srv->Release();
    g_srv = srv;
    g_tex_w = tw;
    g_tex_h = th;
}

bool GetTexture(void** out_srv, int* out_w, int* out_h)
{
    if (!g_srv || g_tex_w <= 0 || g_tex_h <= 0)
        return false;
    if (out_srv)
        *out_srv = (void*)g_srv;
    if (out_w)
        *out_w = g_tex_w;
    if (out_h)
        *out_h = g_tex_h;
    return true;
}

void Shutdown()
{
    if (g_srv)
    {
        g_srv->Release();
        g_srv = nullptr;
    }
    g_tex_w = g_tex_h = 0;
}

void Render(bool roblox_focused, bool menu_open)
{
    if (!Globals::Settings::Logo_Enabled || !roblox_focused)
        return;

    const bool have_tex = g_srv && g_tex_w > 0 && g_tex_h > 0;
    const bool draw_text = Globals::Settings::Logo_Text_Enabled && Globals::Settings::Logo_Text[0];
    if (!have_tex && !draw_text)
        return;

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 disp = ImGui::GetIO().DisplaySize;

    float size = Globals::Settings::Logo_Size;
    if (size < 24.f)
        size = 24.f;
    if (size > 512.f)
        size = 512.f;

    float draw_w = size;
    float draw_h = size;
    if (have_tex)
    {
        const float aspect = (float)g_tex_w / (float)g_tex_h;
        draw_w = size;
        draw_h = size / aspect;
        if (aspect < 1.f)
        {
            draw_h = size;
            draw_w = size * aspect;
        }
    }
    else
    {
        draw_w = 8.f;
        draw_h = 8.f;
    }

    const float max_x = (disp.x - draw_w - 4.f > 4.f) ? (disp.x - draw_w - 4.f) : 4.f;
    const float max_y = (disp.y - draw_h - 4.f > 4.f) ? (disp.y - draw_h - 4.f) : 4.f;

    float x = Globals::Settings::Logo_X;
    float y = Globals::Settings::Logo_Y;
    // Default: bottom-right corner.
    if (x < 0.f)
        x = max_x;
    if (y < 0.f)
        y = max_y;
    if (x < 4.f) x = 4.f;
    if (x > max_x) x = max_x;
    if (y < 4.f) y = 4.f;
    if (y > max_y) y = max_y;

    float opacity = Globals::Settings::Logo_Opacity;
    if (opacity < 0.05f)
        opacity = 0.05f;
    if (opacity > 1.f)
        opacity = 1.f;
    const ImU32 col = IM_COL32(255, 255, 255, (int)(opacity * 255.f + 0.5f));

    ImVec2 p0(x, y);
    ImVec2 p1(x + draw_w, y + draw_h);

    static bool dragging = false;
    static ImVec2 grab{};
    if (menu_open)
    {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const bool over = mouse.x >= p0.x && mouse.x <= p1.x && mouse.y >= p0.y && mouse.y <= p1.y;
        if (dragging)
        {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                x = mouse.x - grab.x;
                y = mouse.y - grab.y;
                if (x < 4.f) x = 4.f;
                if (x > max_x) x = max_x;
                if (y < 4.f) y = 4.f;
                if (y > max_y) y = max_y;
                Globals::Settings::Logo_X = x;
                Globals::Settings::Logo_Y = y;
                p0 = ImVec2(x, y);
                p1 = ImVec2(x + draw_w, y + draw_h);
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            }
            else
            {
                dragging = false;
            }
        }
        else if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            dragging = true;
            grab = ImVec2(mouse.x - x, mouse.y - y);
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
        else if (over)
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
    }
    else
    {
        dragging = false;
    }

    if (have_tex)
    {
        if (Globals::Settings::Logo_Spinning)
        {
            // Flat screen-space spin — keeps full width (no edge-on needle).
            const float ang = -(float)ImGui::GetTime() * 1.15f;
            const float cx = (p0.x + p1.x) * 0.5f;
            const float cy = (p0.y + p1.y) * 0.5f;
            const float hw = draw_w * 0.5f;
            const float hh = draw_h * 0.5f;
            const float c = std::cos(ang);
            const float s = std::sin(ang);
            auto rot = [&](float lx, float ly) -> ImVec2 {
                return ImVec2(cx + lx * c - ly * s, cy + lx * s + ly * c);
            };
            const ImVec2 tl = rot(-hw, -hh);
            const ImVec2 tr = rot(hw, -hh);
            const ImVec2 br = rot(hw, hh);
            const ImVec2 bl = rot(-hw, hh);
            dl->AddImageQuad((ImTextureID)g_srv, tl, tr, br, bl,
                ImVec2(0, 0), ImVec2(1, 0), ImVec2(1, 1), ImVec2(0, 1), col);
        }
        else
        {
            dl->AddImage((ImTextureID)g_srv, p0, p1, ImVec2(0, 0), ImVec2(1, 1), col);
        }
    }

    if (draw_text)
    {
        const char* txt = Globals::Settings::Logo_Text;
        const ImVec2 ts = ImGui::CalcTextSize(txt);
        float tx = p0.x + (draw_w - ts.x) * 0.5f;
        float ty = p1.y + 4.f;
        if (tx < 4.f) tx = 4.f;
        if (tx + ts.x > disp.x - 4.f) tx = disp.x - 4.f - ts.x;
        if (ty + ts.y > disp.y - 4.f) ty = p0.y - ts.y - 4.f;
        const ImU32 shadow = IM_COL32(0, 0, 0, (int)(opacity * 180.f + 0.5f));
        dl->AddText(ImVec2(tx + 1.f, ty + 1.f), shadow, txt);
        dl->AddText(ImVec2(tx, ty), col, txt);
    }
}

} // namespace LogoOverlay
