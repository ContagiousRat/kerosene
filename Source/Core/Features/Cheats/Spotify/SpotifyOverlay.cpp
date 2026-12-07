#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "SpotifyOverlay.h"
#include "spotify_icon.hpp"
#include "Core/WebAuth/skStr.h"

#include "Globals.hxx"
#include "Core/Graphics/Graphics.h"

#include <Windows.h>
#include <WinHttp.h>
#include <TlHelp32.h>
#include <d3d11.h>
#include <wincodec.h>

// WinRT SMTC = real track + album art + pause state (window title alone is not enough).
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <imgui.h>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "windowsapp.lib")

#ifndef APPCOMMAND_MEDIA_PLAY_PAUSE
#define APPCOMMAND_MEDIA_PLAY_PAUSE 14
#endif
#ifndef APPCOMMAND_MEDIA_NEXTTRACK
#define APPCOMMAND_MEDIA_NEXTTRACK 11
#endif
#ifndef APPCOMMAND_MEDIA_PREVIOUSTRACK
#define APPCOMMAND_MEDIA_PREVIOUSTRACK 12
#endif
#ifndef WM_APPCOMMAND
#define WM_APPCOMMAND 0x0319
#endif

namespace SpotifyOverlay {
namespace {

struct Shared
{
    std::mutex mu;
    std::string song;
    std::string artist;
    std::string art_key;
    HWND hwnd = nullptr;
    DWORD pid = 0;
    bool playing = false;
    bool has_track = false; // keep panel up while paused
    bool spotify_open = false;
    std::vector<uint8_t> pending_art;
    std::string pending_art_key;
    bool art_dirty = false;
};

Shared g{};
ID3D11ShaderResourceView* g_icon = nullptr;
ID3D11ShaderResourceView* g_album = nullptr;
std::string g_album_key;
std::vector<float> g_wave(20, 0.2f);
std::atomic<bool> g_worker_started{ false };
std::atomic<bool> g_art_inflight{ false };
std::atomic<bool> g_panel_live{ false };
float g_hit_prev[4]{};
float g_hit_pause[4]{};
float g_hit_next[4]{};
float g_hit_panel[4]{};
std::mutex g_hit_mu;
bool g_dragging = false;
ImVec2 g_drag_grab{};

bool MouseInRect(float x0, float y0, float x1, float y1)
{
    POINT pt{};
    if (!GetCursorPos(&pt))
        return false;
    HWND overlay = Graphic && Graphic->Detail ? Graphic->Detail->Window : nullptr;
    if (overlay)
        ScreenToClient(overlay, &pt);
    return (float)pt.x >= x0 && (float)pt.x <= x1 && (float)pt.y >= y0 && (float)pt.y <= y1;
}

std::string GetWindowTextUtf8(HWND hwnd)
{
    const int n = GetWindowTextLengthW(hwnd);
    if (n <= 0)
        return {};
    std::wstring w(n + 1, 0);
    GetWindowTextW(hwnd, w.data(), n + 1);
    w.resize(wcslen(w.c_str()));
    if (w.empty())
        return {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(bytes, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), bytes, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
    return out;
}

std::string WideToUtf8(const std::wstring& w)
{
    if (w.empty())
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::string UrlEncode(const std::string& s)
{
    static const std::string hex = XS("0123456789ABCDEF");
    std::string out;
    out.reserve(s.size() * 3);
    for (unsigned char c : s)
    {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~')
            out.push_back((char)c);
        else if (c == ' ')
            out.push_back('+');
        else
        {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

bool HttpGetBytes(const std::wstring& host, const std::wstring& path, INTERNET_PORT port, std::vector<uint8_t>& out, size_t max_bytes)
{
    out.clear();
    HINTERNET net = WinHttpOpen(XSWL(L"Module/1.0").c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0);
    if (!net)
        return false;
    WinHttpSetTimeouts(net, 1500, 1500, 3000, 4000);
    HINTERNET con = WinHttpConnect(net, host.c_str(), port, 0);
    if (!con)
    {
        WinHttpCloseHandle(net);
        return false;
    }
    const DWORD flags = (port == INTERNET_DEFAULT_HTTPS_PORT) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(con, XSWL(L"GET").c_str(), path.c_str(), 0, 0, 0, flags);
    bool ok = false;
    if (req && WinHttpSendRequest(req, 0, 0, 0, 0, 0, 0) && WinHttpReceiveResponse(req, 0))
    {
        ok = true;
        for (;;)
        {
            DWORD av = 0;
            if (!WinHttpQueryDataAvailable(req, &av) || !av)
                break;
            if (out.size() + av > max_bytes)
            {
                ok = false;
                break;
            }
            const size_t at = out.size();
            out.resize(at + av);
            DWORD read = 0;
            if (!WinHttpReadData(req, out.data() + at, av, &read))
            {
                ok = false;
                break;
            }
            out.resize(at + read);
        }
    }
    if (req) WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(net);
    return ok && !out.empty();
}

bool HttpGetText(const std::string& host, const std::string& path, std::string& out)
{
    std::vector<uint8_t> bytes;
    if (!HttpGetBytes(Utf8ToWide(host), Utf8ToWide(path), INTERNET_DEFAULT_HTTPS_PORT, bytes, 256 * 1024))
        return false;
    out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
}

bool ParseUrl(const std::string& url, std::wstring& host, std::wstring& path, INTERNET_PORT& port)
{
    std::string u = url;
    port = INTERNET_DEFAULT_HTTPS_PORT;
    if (u.rfind(XS("https://").c_str(), 0) == 0)
        u = u.substr(8);
    else if (u.rfind(XS("http://").c_str(), 0) == 0)
    {
        u = u.substr(7);
        port = INTERNET_DEFAULT_HTTP_PORT;
    }
    else
        return false;
    const size_t slash = u.find('/');
    if (slash == std::string::npos)
        return false;
    host = Utf8ToWide(u.substr(0, slash));
    path = Utf8ToWide(u.substr(slash));
    return !host.empty() && !path.empty();
}

std::string ParseJsonString(const std::string& json, const char* key)
{
    const std::string needle = std::string("\"") + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos)
        return {};
    p = json.find(':', p + needle.size());
    if (p == std::string::npos)
        return {};
    p = json.find('"', p + 1);
    if (p == std::string::npos)
        return {};
    size_t q = p + 1;
    std::string out;
    while (q < json.size())
    {
        if (json[q] == '\\' && q + 1 < json.size())
        {
            out.push_back(json[q + 1]);
            q += 2;
            continue;
        }
        if (json[q] == '"')
            break;
        out.push_back(json[q++]);
    }
    return out;
}

DWORD FindSpotifyPidCached()
{
    static DWORD cached = 0;
    static auto last = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    if (cached && now - last < std::chrono::seconds(3))
    {
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, cached);
        if (h)
        {
            CloseHandle(h);
            return cached;
        }
        cached = 0;
    }
    last = now;
    cached = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe))
    {
        do
        {
            if (_wcsicmp(pe.szExeFile, XSWL(L"Spotify.exe").c_str()) == 0)
            {
                cached = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return cached;
}

bool LooksLikeTrackTitle(const std::string& title)
{
    if (title.empty())
        return false;
    if (title == XS("Spotify").c_str() || title == XS("Spotify Free").c_str() || title == XS("Spotify Premium").c_str())
        return false;
    return title.find(" - ") != std::string::npos || title.find(XS(" • ").c_str()) != std::string::npos;
}

void ParseTitle(const std::string& title, std::string& song, std::string& artist)
{
    const std::string dash = " - ";
    const std::string bullet = XS(" • ");
    const size_t d = title.find(dash);
    const size_t b = title.find(bullet);
    if (d != std::string::npos)
    {
        artist = title.substr(0, d);
        song = title.substr(d + dash.size());
    }
    else if (b != std::string::npos)
    {
        song = title.substr(0, b);
        artist = title.substr(b + bullet.size());
    }
    else
    {
        song = title;
        artist = {};
    }
    auto trim = [](std::string& s)
    {
        const auto a = s.find_first_not_of(XS(" \t\r\n").c_str());
        const auto z = s.find_last_not_of(XS(" \t\r\n").c_str());
        if (a == std::string::npos) { s.clear(); return; }
        s = s.substr(a, z - a + 1);
    };
    trim(artist);
    trim(song);
}

struct EnumCtx
{
    DWORD spotify_pid = 0;
    HWND hwnd = nullptr;
    std::string title;
    bool preferred = false;
    bool found = false;
};

BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lp)
{
    auto* ctx = reinterpret_cast<EnumCtx*>(lp);
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr)
        return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid || pid != ctx->spotify_pid)
        return TRUE;
    const std::string title = GetWindowTextUtf8(hwnd);
    if (title.empty())
        return TRUE;
    const bool preferred = LooksLikeTrackTitle(title);
    if (!ctx->found || (preferred && !ctx->preferred))
    {
        ctx->hwnd = hwnd;
        ctx->title = title;
        ctx->preferred = preferred;
        ctx->found = true;
        if (preferred)
            return FALSE;
    }
    return TRUE;
}

HWND FindSpotifyHwnd(DWORD pid, std::string* out_title)
{
    if (!pid)
        return nullptr;
    EnumCtx ctx{};
    ctx.spotify_pid = pid;
    EnumWindows(EnumProc, reinterpret_cast<LPARAM>(&ctx));
    if (!ctx.found)
        return nullptr;
    if (out_title)
        *out_title = ctx.title;
    return ctx.hwnd;
}

void SendMedia(HWND hwnd, int cmd)
{
    if (hwnd && IsWindow(hwnd))
    {
        SendMessageW(hwnd, WM_APPCOMMAND, (WPARAM)hwnd, MAKELONG(0, cmd));
        return;
    }
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = (cmd == APPCOMMAND_MEDIA_PLAY_PAUSE) ? VK_MEDIA_PLAY_PAUSE
        : (cmd == APPCOMMAND_MEDIA_NEXTTRACK) ? VK_MEDIA_NEXT_TRACK
        : VK_MEDIA_PREV_TRACK;
    SendInput(1, &in, sizeof(INPUT));
    in.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(INPUT));
}

ID3D11ShaderResourceView* CreateSrvFromBytes(const uint8_t* data, size_t size)
{
    if (!Graphic || !Graphic->Detail || !Graphic->Detail->Device || !data || size < 8)
        return nullptr;
    static thread_local bool com = false;
    if (!com)
    {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        com = SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
        if (!com)
            return nullptr;
    }

    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) || !factory)
        return nullptr;

    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    ID3D11Texture2D* tex = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;

    auto cleanup = [&]()
    {
        if (converter) converter->Release();
        if (frame) frame->Release();
        if (decoder) decoder->Release();
        if (stream) stream->Release();
        if (factory) factory->Release();
        if (tex) tex->Release();
    };

    if (FAILED(factory->CreateStream(&stream)) || !stream) { cleanup(); return nullptr; }
    if (FAILED(stream->InitializeFromMemory((BYTE*)data, (DWORD)size))) { cleanup(); return nullptr; }
    if (FAILED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) || !decoder) { cleanup(); return nullptr; }
    if (FAILED(decoder->GetFrame(0, &frame)) || !frame) { cleanup(); return nullptr; }
    if (FAILED(factory->CreateFormatConverter(&converter)) || !converter) { cleanup(); return nullptr; }
    if (FAILED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) { cleanup(); return nullptr; }

    UINT w = 0, h = 0;
    converter->GetSize(&w, &h);
    if (!w || !h || w > 2048 || h > 2048) { cleanup(); return nullptr; }

    std::vector<uint8_t> pixels((size_t)w * h * 4);
    if (FAILED(converter->CopyPixels(nullptr, w * 4, (UINT)pixels.size(), pixels.data()))) { cleanup(); return nullptr; }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sub{};
    sub.pSysMem = pixels.data();
    sub.SysMemPitch = w * 4;
    if (FAILED(Graphic->Detail->Device->CreateTexture2D(&desc, &sub, &tex)) || !tex) { cleanup(); return nullptr; }

    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
    sd.Format = desc.Format;
    sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sd.Texture2D.MipLevels = 1;
    if (FAILED(Graphic->Detail->Device->CreateShaderResourceView(tex, &sd, &srv))) { cleanup(); return nullptr; }
    tex->Release();
    tex = nullptr;
    cleanup();
    return srv;
}

bool IsSpotifyAppId(const std::string& app)
{
    std::string lower = app;
    for (char& c : lower)
        c = (char)tolower((unsigned char)c);
    return lower.find(XS("spotify").c_str()) != std::string::npos;
}

bool ReadSmtcThumbnail(const winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionMediaProperties& props,
    std::vector<uint8_t>& out)
{
    out.clear();
    try
    {
        const auto thumb = props.Thumbnail();
        if (!thumb)
            return false;
        const auto stream = thumb.OpenReadAsync().get();
        const uint64_t size = stream.Size();
        if (!size || size > 4ull * 1024ull * 1024ull)
            return false;
        winrt::Windows::Storage::Streams::DataReader reader(stream);
        const uint32_t n = reader.LoadAsync((uint32_t)size).get();
        if (!n)
            return false;
        out.resize(n);
        reader.ReadBytes(out);
        return !out.empty();
    }
    catch (...)
    {
        out.clear();
        return false;
    }
}

bool PollSmtc(std::string& song, std::string& artist, bool& playing, std::vector<uint8_t>& art)
{
    song.clear();
    artist.clear();
    playing = false;
    art.clear();
    try
    {
        static bool apt = false;
        if (!apt)
        {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            apt = true;
        }

        using namespace winrt::Windows::Media::Control;
        const auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        const auto sessions = manager.GetSessions();
        for (uint32_t i = 0; i < sessions.Size(); ++i)
        {
            const auto session = sessions.GetAt(i);
            const std::string app = winrt::to_string(session.SourceAppUserModelId());
            if (!IsSpotifyAppId(app))
                continue;

            const auto info = session.GetPlaybackInfo();
            playing = (info.PlaybackStatus() == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing);

            const auto props = session.TryGetMediaPropertiesAsync().get();
            song = winrt::to_string(props.Title());
            artist = winrt::to_string(props.Artist());
            if (song.empty() && artist.empty())
                continue;

            ReadSmtcThumbnail(props, art);
            return true;
        }
    }
    catch (...)
    {
    }
    return false;
}

void FetchArtworkFallbackAsync(const std::string& song, const std::string& artist, const std::string& key)
{
    bool expected = false;
    if (!g_art_inflight.compare_exchange_strong(expected, true))
        return;

    std::thread([song, artist, key]()
    {
        std::string art_url;
        const std::string q1 = UrlEncode(artist + " " + song);
        const std::string q2 = UrlEncode(song);
        std::string json;
        if (HttpGetText(XS("itunes.apple.com").c_str(), XS("/search?term=").c_str() + q1 + XS("&entity=song&limit=1").c_str(), json) ||
            HttpGetText(XS("itunes.apple.com").c_str(), XS("/search?term=").c_str() + q2 + XS("&entity=song&limit=1").c_str(), json))
        {
            art_url = ParseJsonString(json, XS("artworkUrl100").c_str());
            if (art_url.empty())
                art_url = ParseJsonString(json, XS("artworkUrl60").c_str());
            auto pos = art_url.find(XS("100x100").c_str());
            if (pos != std::string::npos)
                art_url.replace(pos, 7, XS("300x300").c_str());
            pos = art_url.find(XS("60x60").c_str());
            if (pos != std::string::npos)
                art_url.replace(pos, 5, XS("300x300").c_str());
        }
        if (art_url.empty() &&
            HttpGetText(XS("api.deezer.com").c_str(), XS("/search?q=").c_str() + q1 + XS("&limit=1").c_str(), json))
        {
            // "cover_medium":"https://..."
            art_url = ParseJsonString(json, XS("cover_medium").c_str());
            if (art_url.empty())
                art_url = ParseJsonString(json, XS("cover").c_str());
        }

        std::vector<uint8_t> bytes;
        if (!art_url.empty())
        {
            std::wstring host, path;
            INTERNET_PORT port = INTERNET_DEFAULT_HTTPS_PORT;
            if (ParseUrl(art_url, host, path, port))
                HttpGetBytes(host, path, port, bytes, 2 * 1024 * 1024);
        }

        if (!bytes.empty())
        {
            std::lock_guard<std::mutex> lk(g.mu);
            if (g.art_key == key)
            {
                g.pending_art = std::move(bytes);
                g.pending_art_key = key;
                g.art_dirty = true;
            }
        }
        g_art_inflight = false;
    }).detach();
}

void PushArt(const std::string& key, std::vector<uint8_t>&& bytes)
{
    if (bytes.empty())
        return;
    std::lock_guard<std::mutex> lk(g.mu);
    if (g.art_key != key)
        return;
    g.pending_art = std::move(bytes);
    g.pending_art_key = key;
    g.art_dirty = true;
}

void WorkerLoop()
{
    HWND cached_hwnd = nullptr;
    DWORD cached_pid = 0;
    auto last_enum = std::chrono::steady_clock::time_point{};

    while (true)
    {
        if (!Globals::Settings::Spotify_Overlay)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
            continue;
        }

        std::string song, artist;
        bool playing = false;
        bool has_track = false;
        std::vector<uint8_t> smtc_art;
        const bool smtc_ok = PollSmtc(song, artist, playing, smtc_art);
        if (smtc_ok && !song.empty())
            has_track = true;

        const DWORD pid = FindSpotifyPidCached();
        const auto now = std::chrono::steady_clock::now();
        std::string title;
        if (!cached_hwnd || !IsWindow(cached_hwnd) || cached_pid != pid ||
            now - last_enum > std::chrono::seconds(2))
        {
            cached_hwnd = FindSpotifyHwnd(pid, &title);
            cached_pid = pid;
            last_enum = now;
        }
        else if (cached_hwnd)
        {
            title = GetWindowTextUtf8(cached_hwnd);
        }

        // Window-title fallback / supplement (some Spotify builds lag SMTC).
        if (!has_track && LooksLikeTrackTitle(title))
        {
            ParseTitle(title, song, artist);
            has_track = !song.empty();
            playing = has_track;
        }
        else if (has_track && !playing && LooksLikeTrackTitle(title))
        {
            // Title still shows the track ⇒ treat as playing if SMTC said paused incorrectly.
            playing = true;
        }
        else if (!LooksLikeTrackTitle(title) && has_track)
        {
            // Title is just "Spotify" while paused — keep last song/artist from SMTC.
            playing = false;
        }

        std::string art_key;
        bool need_fallback_art = false;
        {
            std::lock_guard<std::mutex> lk(g.mu);
            g.hwnd = cached_hwnd;
            g.pid = pid;
            g.spotify_open = pid != 0;
            g.playing = playing;

            if (has_track)
            {
                // Keep previous track text if SMTC briefly blanks on pause.
                if (!song.empty())
                    g.song = song;
                if (!artist.empty())
                    g.artist = artist;
                g.has_track = !g.song.empty();
                art_key = g.song + "|" + g.artist;
                if (art_key != g.art_key)
                {
                    g.art_key = art_key;
                    need_fallback_art = smtc_art.empty();
                }
            }
            else if (!g.has_track)
            {
                // No track yet — leave song empty; Draw shows a waiting panel.
            }
        }

        if (!smtc_art.empty() && !art_key.empty())
            PushArt(art_key, std::move(smtc_art));
        else if (need_fallback_art && !art_key.empty())
        {
            std::string s, a;
            {
                std::lock_guard<std::mutex> lk(g.mu);
                s = g.song;
                a = g.artist;
            }
            FetchArtworkFallbackAsync(s, a, art_key);
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(400));
    }
}

void EnsureWorker()
{
    bool expected = false;
    if (g_worker_started.compare_exchange_strong(expected, true))
        std::thread(WorkerLoop).detach();
}

void PulseWave(bool playing)
{
    // Time-based (not per-frame) so uncapped menu FPS can't make the bars thrash.
    const float dt = (std::min)(0.05f, (std::max)(0.f, ImGui::GetIO().DeltaTime));
    static float t = 0.f;
    if (playing)
        t += dt * 3.2f;
    const float smooth = 1.f - expf(-dt * 10.f);
    for (int i = 0; i < (int)g_wave.size(); ++i)
    {
        const float target = playing
            ? (sinf(t + i * 0.35f) * 0.28f + 0.42f)
            : 0.16f;
        g_wave[i] += (target - g_wave[i]) * smooth;
        g_wave[i] = (std::min)(0.95f, (std::max)(0.05f, g_wave[i]));
    }
}

std::string Truncate(const std::string& s, float max_w)
{
    if (s.empty())
        return s;
    if (ImGui::CalcTextSize(s.c_str()).x <= max_w)
        return s;
    std::string out = s;
    while (out.size() > 1)
    {
        out.pop_back();
        const std::string trial = out + "...";
        if (ImGui::CalcTextSize(trial.c_str()).x <= max_w)
            return trial;
    }
    return "...";
}

bool PointIn(const ImVec2& p, const ImVec2& a, const ImVec2& b)
{
    return p.x >= a.x && p.x <= b.x && p.y >= a.y && p.y <= b.y;
}

void DrawIconButton(ImDrawList* draw, const ImVec2& c, float r, int kind, bool hover)
{
    const ImU32 fill = hover ? IM_COL32(90, 70, 110, 255) : IM_COL32(52, 52, 58, 255);
    const ImU32 fg = IM_COL32(245, 245, 248, 255);
    draw->AddCircleFilled(c, r, fill, 22);
    if (kind == 0) // prev
    {
        draw->AddTriangleFilled(ImVec2(c.x + 3.5f, c.y - 5.5f), ImVec2(c.x + 3.5f, c.y + 5.5f), ImVec2(c.x - 5.f, c.y), fg);
        draw->AddRectFilled(ImVec2(c.x - 6.f, c.y - 5.5f), ImVec2(c.x - 4.f, c.y + 5.5f), fg, 1.f);
    }
    else if (kind == 1) // pause
    {
        draw->AddRectFilled(ImVec2(c.x - 4.5f, c.y - 5.5f), ImVec2(c.x - 1.5f, c.y + 5.5f), fg, 1.f);
        draw->AddRectFilled(ImVec2(c.x + 1.5f, c.y - 5.5f), ImVec2(c.x + 4.5f, c.y + 5.5f), fg, 1.f);
    }
    else if (kind == 2) // play
    {
        draw->AddTriangleFilled(ImVec2(c.x - 3.5f, c.y - 6.f), ImVec2(c.x - 3.5f, c.y + 6.f), ImVec2(c.x + 6.f, c.y), fg);
    }
    else // next
    {
        draw->AddTriangleFilled(ImVec2(c.x - 3.5f, c.y - 5.5f), ImVec2(c.x - 3.5f, c.y + 5.5f), ImVec2(c.x + 5.f, c.y), fg);
        draw->AddRectFilled(ImVec2(c.x + 4.f, c.y - 5.5f), ImVec2(c.x + 6.f, c.y + 5.5f), fg, 1.f);
    }
}

} // namespace

bool PanelRect(float& x0, float& y0, float& x1, float& y1)
{
    if (!Globals::Settings::Spotify_Overlay)
        return false;
    if (g_panel_live.load(std::memory_order_relaxed))
    {
        std::lock_guard<std::mutex> lk(g_hit_mu);
        x0 = g_hit_panel[0];
        y0 = g_hit_panel[1];
        x1 = g_hit_panel[2];
        y1 = g_hit_panel[3];
        return x1 > x0 && y1 > y0;
    }

    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float panel_w = 360.f;
    const float panel_h = 128.f;
    float x = Globals::Settings::Spotify_X;
    float y = Globals::Settings::Spotify_Y;
    if (y < 0.f)
        y = (screen.y - panel_h) * 0.5f;
    x = (std::min)((std::max)(4.f, screen.x - panel_w - 4.f), (std::max)(4.f, x));
    y = (std::min)((std::max)(4.f, screen.y - panel_h - 4.f), (std::max)(4.f, y));
    x0 = x;
    y0 = y;
    x1 = x + panel_w;
    y1 = y + panel_h;
    return true;
}

bool WantsMouse()
{
    if (!Globals::Settings::Spotify_Overlay || !g_panel_live.load(std::memory_order_relaxed))
        return false;
    // While the main menu is open the overlay already accepts clicks.
    if (Graphic && Graphic->Running)
        return false;
    std::lock_guard<std::mutex> lk(g_hit_mu);
    return MouseInRect(g_hit_prev[0], g_hit_prev[1], g_hit_prev[2], g_hit_prev[3])
        || MouseInRect(g_hit_pause[0], g_hit_pause[1], g_hit_pause[2], g_hit_pause[3])
        || MouseInRect(g_hit_next[0], g_hit_next[1], g_hit_next[2], g_hit_next[3]);
}

void Draw(ImDrawList* draw)
{
    if (!Globals::Settings::Spotify_Overlay || !draw)
    {
        g_panel_live = false;
        g_dragging = false;
        return;
    }

    EnsureWorker();

    if (!g_icon)
        g_icon = CreateSrvFromBytes(SpotifyIcon::spotify, sizeof(SpotifyIcon::spotify));

    std::string song, artist;
    HWND hwnd = nullptr;
    bool playing = false;
    bool has_track = false;
    bool spotify_open = false;
    std::vector<uint8_t> art_bytes;
    std::string art_key;
    bool art_dirty = false;
    {
        std::lock_guard<std::mutex> lk(g.mu);
        playing = g.playing;
        has_track = g.has_track;
        spotify_open = g.spotify_open;
        song = g.song;
        artist = g.artist;
        hwnd = g.hwnd;
        if (g.art_dirty)
        {
            art_bytes = std::move(g.pending_art);
            art_key = g.pending_art_key;
            g.art_dirty = false;
            art_dirty = true;
        }
    }

    // Only swap textures when we actually received image bytes (never clear on failed fetch).
    if (art_dirty && !art_bytes.empty())
    {
        if (g_album)
        {
            g_album->Release();
            g_album = nullptr;
        }
        g_album = CreateSrvFromBytes(art_bytes.data(), art_bytes.size());
        g_album_key = g_album ? art_key : std::string{};
    }

    // Show immediately when toggled: waiting / paused / playing.
    if (!has_track && !spotify_open)
    {
        song = XS("Spotify").c_str();
        artist = XS("Waiting for track...").c_str();
    }
    else if (!has_track)
    {
        song = song.empty() ? XS("Spotify").c_str() : song;
        artist = artist.empty() ? (playing ? XS("Playing...").c_str() : XS("Paused").c_str()) : artist;
    }

    PulseWave(playing);

    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float panel_w = 360.f;
    const float panel_h = 128.f;
    const bool menu_open = Graphic && Graphic->Running;

    float x = Globals::Settings::Spotify_X;
    float y = Globals::Settings::Spotify_Y;
    if (y < 0.f)
        y = (screen.y - panel_h) * 0.5f;
    x = (std::min)((std::max)(4.f, screen.x - panel_w - 4.f), (std::max)(4.f, x));
    y = (std::min)((std::max)(4.f, screen.y - panel_h - 4.f), (std::max)(4.f, y));

    const ImVec2 mouse = ImGui::GetIO().MousePos;
    ImVec2 p0(x, y);
    ImVec2 p1(x + panel_w, y + panel_h);

    // Drag anywhere on the panel (except transport buttons) while the main GUI is open.
    const float btn_r_early = 12.f;
    const float text_x_early = x + 14.f + 76.f + 14.f;
    const float text_max_w_early = panel_w - (text_x_early - x) - 16.f;
    const float mid_early = text_x_early + text_max_w_early * 0.5f;
    const float btn_y_early = y + 70.f;
    const float gap_early = 36.f;
    auto OverBtn = [&](float cx) {
        return PointIn(mouse,
            ImVec2(cx - btn_r_early, btn_y_early - btn_r_early),
            ImVec2(cx + btn_r_early, btn_y_early + btn_r_early));
    };
    const bool over_btn = OverBtn(mid_early - gap_early) || OverBtn(mid_early) || OverBtn(mid_early + gap_early);
    const bool over_panel = PointIn(mouse, p0, p1);

    if (menu_open)
    {
        if (g_dragging)
        {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                x = mouse.x - g_drag_grab.x;
                y = mouse.y - g_drag_grab.y;
                x = (std::min)((std::max)(4.f, screen.x - panel_w - 4.f), (std::max)(4.f, x));
                y = (std::min)((std::max)(4.f, screen.y - panel_h - 4.f), (std::max)(4.f, y));
                Globals::Settings::Spotify_X = x;
                Globals::Settings::Spotify_Y = y;
                p0 = ImVec2(x, y);
                p1 = ImVec2(x + panel_w, y + panel_h);
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            }
            else
            {
                g_dragging = false;
            }
        }
        else if (over_panel && !over_btn && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            g_dragging = true;
            g_drag_grab = ImVec2(mouse.x - x, mouse.y - y);
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
        else if (over_panel && !over_btn)
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
    }
    else
    {
        g_dragging = false;
    }

    // Match Module Obsidian chrome (silver on black) — no purple accent.
    draw->AddRectFilled(p0, p1, IM_COL32(14, 14, 17, 235), 10.f);
    draw->AddRect(p0, p1, IM_COL32(38, 38, 42, 180), 10.f, 0, 1.2f);
    if (menu_open && (over_panel || g_dragging))
        draw->AddRect(p0, p1, IM_COL32(210, 214, 220, g_dragging ? 200 : 110), 10.f, 0, 1.4f);

    const float art = 76.f;
    const ImVec2 a0(x + 14.f, y + (panel_h - art) * 0.5f);
    const ImVec2 a1(a0.x + art, a0.y + art);
    draw->AddRectFilled(a0, a1, IM_COL32(40, 40, 46, 255), 8.f);
    if (g_album)
    {
        draw->AddImageRounded((ImTextureID)g_album, a0, a1, ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 8.f);
    }
    else if (g_icon)
    {
        const float icon = 42.f;
        const ImVec2 c((a0.x + a1.x) * 0.5f, (a0.y + a1.y) * 0.5f);
        draw->AddImageRounded((ImTextureID)g_icon,
            ImVec2(c.x - icon * 0.5f, c.y - icon * 0.5f),
            ImVec2(c.x + icon * 0.5f, c.y + icon * 0.5f),
            ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 6.f);
    }

    const float text_x = a1.x + 14.f;
    const float text_max_w = p1.x - text_x - 16.f;
    const std::string song_t = Truncate(song.empty() ? XS("Unknown Song").c_str() : song, text_max_w);
    const std::string artist_t = Truncate(artist.empty() ? XS("Unknown Artist").c_str() : artist, text_max_w);
    draw->AddText(ImVec2(text_x, y + 16.f), IM_COL32(235, 235, 240, 255), song_t.c_str());
    draw->AddText(ImVec2(text_x, y + 38.f), IM_COL32(160, 160, 168, 255), artist_t.c_str());

    const float btn_y = y + 70.f;
    const float btn_r = 12.f;
    const float gap = 36.f;
    const float mid = text_x + text_max_w * 0.5f;
    const ImVec2 prev_c(mid - gap, btn_y);
    const ImVec2 pause_c(mid, btn_y);
    const ImVec2 next_c(mid + gap, btn_y);

    {
        std::lock_guard<std::mutex> lk(g_hit_mu);
        g_hit_prev[0] = prev_c.x - btn_r; g_hit_prev[1] = prev_c.y - btn_r;
        g_hit_prev[2] = prev_c.x + btn_r; g_hit_prev[3] = prev_c.y + btn_r;
        g_hit_pause[0] = pause_c.x - btn_r; g_hit_pause[1] = pause_c.y - btn_r;
        g_hit_pause[2] = pause_c.x + btn_r; g_hit_pause[3] = pause_c.y + btn_r;
        g_hit_next[0] = next_c.x - btn_r; g_hit_next[1] = next_c.y - btn_r;
        g_hit_next[2] = next_c.x + btn_r; g_hit_next[3] = next_c.y + btn_r;
        g_hit_panel[0] = p0.x; g_hit_panel[1] = p0.y;
        g_hit_panel[2] = p1.x; g_hit_panel[3] = p1.y;
        g_panel_live = true;
    }

    const bool hover_prev = PointIn(mouse, ImVec2(prev_c.x - btn_r, prev_c.y - btn_r), ImVec2(prev_c.x + btn_r, prev_c.y + btn_r));
    const bool hover_pause = PointIn(mouse, ImVec2(pause_c.x - btn_r, pause_c.y - btn_r), ImVec2(pause_c.x + btn_r, pause_c.y + btn_r));
    const bool hover_next = PointIn(mouse, ImVec2(next_c.x - btn_r, next_c.y - btn_r), ImVec2(next_c.x + btn_r, next_c.y + btn_r));

    DrawIconButton(draw, prev_c, btn_r, 0, hover_prev);
    DrawIconButton(draw, pause_c, btn_r, playing ? 1 : 2, hover_pause);
    DrawIconButton(draw, next_c, btn_r, 3, hover_next);

    if (!g_dragging && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        if (hover_prev)
            SendMedia(hwnd, APPCOMMAND_MEDIA_PREVIOUSTRACK);
        else if (hover_pause)
            SendMedia(hwnd, APPCOMMAND_MEDIA_PLAY_PAUSE);
        else if (hover_next)
            SendMedia(hwnd, APPCOMMAND_MEDIA_NEXTTRACK);
    }

    // Stable dash row — fixed bar width so layout can't explode.
    const float vx = text_x;
    const float vy = y + panel_h - 20.f;
    const float vw = (std::max)(40.f, text_max_w);
    const int bars = (int)g_wave.size();
    const float gap_b = 2.5f;
    const float bw = (std::max)(1.5f, (vw - gap_b * (bars - 1)) / (float)bars);
    for (int i = 0; i < bars; ++i)
    {
        const float h = 3.f + g_wave[i] * 10.f;
        const float bx = vx + i * (bw + gap_b);
        if (bx + bw > vx + vw + 0.5f)
            break;
        draw->AddRectFilled(ImVec2(bx, vy + 10.f - h), ImVec2(bx + bw, vy + 10.f),
            IM_COL32(210, 214, 220, playing ? 210 : 120), 1.2f);
    }
}

} // namespace SpotifyOverlay
