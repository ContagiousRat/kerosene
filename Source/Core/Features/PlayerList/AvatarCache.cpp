#include "AvatarCache.h"
#include "Core/WebAuth/skStr.h"

#include "Core/Graphics/Graphics.h"

#include <WinHttp.h>
#include <wincodec.h>
#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace AvatarCache {
namespace {

    struct Entry
    {
        ID3D11ShaderResourceView* srv = nullptr;
        std::atomic<int> state{ 0 }; 
        std::vector<uint8_t> pending_png;
        std::mutex png_mu;
    };

    std::mutex g_mu;
    std::unordered_map<std::uint64_t, Entry*> g_map;
    std::unordered_map<std::uint64_t, Entry*> g_full_map;
    std::atomic<int> g_inflight{ 0 };
    constexpr int kMaxInflight = 6;

    std::wstring Utf8ToWide(const std::string& s)
    {
        if (s.empty())
            return {};
        const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
        std::wstring out(n, 0);
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
        return out;
    }

    bool HttpGetBytes(const std::wstring& host, const std::wstring& path,
        INTERNET_PORT port, std::vector<uint8_t>& out, size_t max_bytes)
    {
        out.clear();
        HINTERNET net = WinHttpOpen(XSWL(L"Module/1.0").c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0);
        if (!net)
            return false;
        WinHttpSetTimeouts(net, 2000, 2000, 4000, 6000);
        HINTERNET con = WinHttpConnect(net, host.c_str(), port, 0);
        if (!con)
        {
            WinHttpCloseHandle(net);
            return false;
        }
        HINTERNET req = WinHttpOpenRequest(con, XSWL(L"GET").c_str(), path.c_str(), 0, 0, 0,
            port == INTERNET_DEFAULT_HTTPS_PORT ? WINHTTP_FLAG_SECURE : 0);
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
                DWORD rd = 0;
                if (!WinHttpReadData(req, out.data() + at, av, &rd))
                {
                    ok = false;
                    break;
                }
                out.resize(at + rd);
            }
        }
        if (req)
            WinHttpCloseHandle(req);
        WinHttpCloseHandle(con);
        WinHttpCloseHandle(net);
        return ok && !out.empty();
    }

    bool HttpGetText(const std::string& host, const std::string& path, std::string& out)
    {
        std::vector<uint8_t> bytes;
        if (!HttpGetBytes(Utf8ToWide(host), Utf8ToWide(path), INTERNET_DEFAULT_HTTPS_PORT, bytes, 65536))
            return false;
        out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        return true;
    }

    bool ParseHostPath(const std::string& url, std::wstring& host, std::wstring& path)
    {
        
        const std::string prefix = XS("https://");
        if (url.rfind(prefix, 0) != 0)
            return false;
        const size_t slash = url.find('/', prefix.size());
        if (slash == std::string::npos)
            return false;
        host = Utf8ToWide(url.substr(prefix.size(), slash - prefix.size()));
        path = Utf8ToWide(url.substr(slash));
        return !host.empty() && !path.empty();
    }

    std::string ParseImageUrl(const std::string& json)
    {
        const size_t p = json.find(XS("imageUrl").c_str());
        if (p == std::string::npos)
            return {};
        const size_t q1 = json.find('"', p + 9);
        const size_t q2 = (q1 == std::string::npos) ? std::string::npos : json.find('"', q1 + 1);
        if (q1 == std::string::npos || q2 == std::string::npos)
            return {};
        std::string url = json.substr(q1 + 1, q2 - q1 - 1);
        if (url.rfind(XS("http").c_str(), 0) != 0)
            return {};
        return url;
    }

    std::string FetchHeadshotUrl(std::uint64_t uid)
    {
        const std::string path =
            XS("/v1/users/avatar-headshot?userIds=") + std::to_string(uid) +
            XS("&size=48x48&format=Png&isCircular=false").c_str();
        std::string json;
        if (!HttpGetText(XS("thumbnails.roblox.com").c_str(), path, json))
            return {};
        return ParseImageUrl(json);
    }

    // Profile /v1/users/avatar uses the player's custom thumbnail stance + yRot
    // (often facing away). Outfit renders use the default Rthro idle, facing forward.
    std::uint64_t ParseOutfitId(const std::string& json, size_t start)
    {
        const size_t id_key = json.find(XS("\"id\"").c_str(), start);
        if (id_key == std::string::npos)
            return 0;
        size_t p = id_key + 4;
        while (p < json.size() && (json[p] == ' ' || json[p] == ':' || json[p] == '\t'))
            ++p;
        if (p >= json.size() || json[p] < '0' || json[p] > '9')
            return 0;
        std::uint64_t id = 0;
        while (p < json.size() && json[p] >= '0' && json[p] <= '9')
        {
            id = id * 10ull + (std::uint64_t)(json[p] - '0');
            ++p;
        }
        return id;
    }

    std::string FetchOutfitThumbnailUrl(std::uint64_t outfit_id)
    {
        if (!outfit_id)
            return {};
        const std::string path =
            XS("/v1/users/outfits?userOutfitIds=") + std::to_string(outfit_id) +
            XS("&size=420x420&format=Png&isCircular=false").c_str();
        std::string json;
        if (!HttpGetText(XS("thumbnails.roblox.com").c_str(), path, json))
            return {};
        if (json.find(XS("Pending").c_str()) != std::string::npos &&
            json.find(XS("Completed").c_str()) == std::string::npos)
            return {};
        if (json.find(XS("Error").c_str()) != std::string::npos &&
            json.find(XS("imageUrl").c_str()) == std::string::npos)
            return {};
        return ParseImageUrl(json);
    }

    void CollectIdsInRange(const std::string& json, size_t from, size_t to, std::unordered_set<std::uint64_t>& out)
    {
        if (from >= json.size() || to > json.size() || from >= to)
            return;
        size_t p = from;
        while (p + 4 < to)
        {
            const size_t id_key = json.find(XS("\"id\"").c_str(), p);
            if (id_key == std::string::npos || id_key >= to)
                break;
            size_t q = id_key + 4;
            while (q < to && (json[q] == ' ' || json[q] == ':' || json[q] == '\t'))
                ++q;
            if (q >= to || json[q] < '0' || json[q] > '9')
            {
                p = id_key + 4;
                continue;
            }
            std::uint64_t id = 0;
            while (q < to && json[q] >= '0' && json[q] <= '9')
            {
                id = id * 10ull + (std::uint64_t)(json[q] - '0');
                ++q;
            }
            // Asset ids are large; skip tiny enums / color ids mistaken as assets.
            if (id >= 1000)
                out.insert(id);
            p = q;
        }
    }

    void CollectAssetIds(const std::string& json, std::unordered_set<std::uint64_t>& out)
    {
        // currently-wearing: {"assetIds":[1,2,3]}
        const size_t asset_ids = json.find(XS("\"assetIds\"").c_str());
        if (asset_ids != std::string::npos)
        {
            const size_t lb = json.find('[', asset_ids);
            const size_t rb = (lb == std::string::npos) ? std::string::npos : json.find(']', lb);
            if (lb != std::string::npos && rb != std::string::npos)
            {
                size_t p = lb + 1;
                while (p < rb)
                {
                    while (p < rb && (json[p] < '0' || json[p] > '9'))
                        ++p;
                    if (p >= rb)
                        break;
                    std::uint64_t id = 0;
                    while (p < rb && json[p] >= '0' && json[p] <= '9')
                    {
                        id = id * 10ull + (std::uint64_t)(json[p] - '0');
                        ++p;
                    }
                    if (id >= 1000)
                        out.insert(id);
                }
            }
        }

        // avatar / outfit details: "assets":[ {"id":...}, ... ]
        const size_t assets = json.find(XS("\"assets\"").c_str());
        if (assets != std::string::npos)
        {
            const size_t lb = json.find('[', assets);
            const size_t rb = (lb == std::string::npos) ? std::string::npos : json.find(']', lb);
            if (lb != std::string::npos && rb != std::string::npos)
                CollectIdsInRange(json, lb, rb, out);
        }
    }

    bool FetchWearingAssets(std::uint64_t uid, std::unordered_set<std::uint64_t>& out)
    {
        out.clear();
        std::string json;
        if (HttpGetText(XS("avatar.roblox.com").c_str(),
                XS("/v1/users/").c_str() + std::to_string(uid) + XS("/currently-wearing").c_str(), json))
            CollectAssetIds(json, out);
        if (out.empty() &&
            HttpGetText(XS("avatar.roblox.com").c_str(),
                XS("/v1/users/").c_str() + std::to_string(uid) + XS("/avatar").c_str(), json))
            CollectAssetIds(json, out);
        return !out.empty();
    }

    int ScoreOutfitMatch(const std::unordered_set<std::uint64_t>& wearing,
        const std::unordered_set<std::uint64_t>& outfit)
    {
        if (wearing.empty() || outfit.empty())
            return 0;
        int overlap = 0;
        for (std::uint64_t id : wearing)
        {
            if (outfit.count(id))
                ++overlap;
        }
        return overlap;
    }

    // Outfit thumbs = default idle, camera facing the avatar (what profile stance is not).
    // Pick the saved outfit that best matches what they currently wear.
    bool TryMatchingOutfitThumbnail(std::uint64_t uid, std::string& out_url)
    {
        std::unordered_set<std::uint64_t> wearing;
        if (!FetchWearingAssets(uid, wearing))
            return false;

        std::string outfits_json;
        const std::string list_path =
            XS("/v1/users/") + std::to_string(uid) + XS("/outfits?page=1&itemsPerPage=50").c_str();
        if (!HttpGetText(XS("avatar.roblox.com").c_str(), list_path, outfits_json))
            return false;

        std::uint64_t best_id = 0;
        int best_score = 0;
        size_t cursor = 0;
        for (int n = 0; n < 30; ++n)
        {
            const size_t id_at = outfits_json.find(XS("\"id\"").c_str(), cursor);
            if (id_at == std::string::npos)
                break;
            const std::uint64_t outfit_id = ParseOutfitId(outfits_json, id_at);
            cursor = id_at + 4;
            if (!outfit_id || outfit_id == uid || outfit_id < 1000)
                continue;

            std::string details;
            if (!HttpGetText(XS("avatar.roblox.com").c_str(),
                    XS("/v1/outfits/").c_str() + std::to_string(outfit_id) + XS("/details").c_str(), details))
                continue;

            std::unordered_set<std::uint64_t> outfit_assets;
            CollectAssetIds(details, outfit_assets);
            const int score = ScoreOutfitMatch(wearing, outfit_assets);
            if (score > best_score)
            {
                best_score = score;
                best_id = outfit_id;
                // Perfect / near-perfect match — stop early.
                if (score >= (int)wearing.size() && score >= 3)
                    break;
            }
        }

        // Need a real clothing match — don't grab a random joke outfit.
        // Half of currently-worn assets (min 2) is enough to prefer idle-forward
        // over the profile stance thumbnail.
        const int need = (wearing.size() <= 2)
            ? (int)wearing.size()
            : (std::max)(2, (int)(wearing.size() / 2));
        if (!best_id || best_score < need)
            return false;

        out_url = FetchOutfitThumbnailUrl(best_id);
        return !out_url.empty();
    }

    std::string FetchFullBodyUrl(std::uint64_t uid)
    {
        // Profile /v1/users/avatar keeps custom stance (back-facing emotes).
        // Outfit renders always use default idle facing the camera.
        std::string url;
        if (TryMatchingOutfitThumbnail(uid, url))
            return url;

        // No saved outfit matches what you wear → Roblox only exposes the
        // profile full-body (custom stance). Still return it as a last resort.
        const std::string path =
            XS("/v1/users/avatar?userIds=") + std::to_string(uid) +
            XS("&size=420x420&format=Png&isCircular=false").c_str();
        std::string json;
        if (!HttpGetText(XS("thumbnails.roblox.com").c_str(), path, json))
            return {};
        return ParseImageUrl(json);
    }

    ID3D11ShaderResourceView* CreateSrvFromPng(const uint8_t* data, size_t size)
    {
        if (!Graphic || !Graphic->Detail || !Graphic->Detail->Device || !data || size < 8)
            return nullptr;

        // WIC requires COM on this thread; missing init was a sporadic crash on select.
        static thread_local bool s_com = false;
        if (!s_com)
        {
            const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            s_com = SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
            if (!s_com)
                return nullptr;
        }

        IWICImagingFactory* factory = nullptr;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&factory))) || !factory)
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

        if (FAILED(factory->CreateStream(&stream)) || !stream)
        {
            cleanup();
            return nullptr;
        }
        if (FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(data), (DWORD)size)))
        {
            cleanup();
            return nullptr;
        }
        if (FAILED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) || !decoder)
        {
            cleanup();
            return nullptr;
        }
        if (FAILED(decoder->GetFrame(0, &frame)) || !frame)
        {
            cleanup();
            return nullptr;
        }
        if (FAILED(factory->CreateFormatConverter(&converter)) || !converter)
        {
            cleanup();
            return nullptr;
        }
        if (FAILED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA,
                WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
        {
            cleanup();
            return nullptr;
        }

        UINT w = 0, h = 0;
        converter->GetSize(&w, &h);
        if (w == 0 || h == 0 || w > 1024 || h > 1024)
        {
            cleanup();
            return nullptr;
        }

        std::vector<uint8_t> pixels((size_t)w * h * 4);
        if (FAILED(converter->CopyPixels(nullptr, w * 4, (UINT)pixels.size(), pixels.data())))
        {
            cleanup();
            return nullptr;
        }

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

        if (FAILED(Graphic->Detail->Device->CreateTexture2D(&desc, &sub, &tex)) || !tex)
        {
            cleanup();
            return nullptr;
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
        srv_desc.Format = desc.Format;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv_desc.Texture2D.MipLevels = 1;
        if (FAILED(Graphic->Detail->Device->CreateShaderResourceView(tex, &srv_desc, &srv)))
        {
            cleanup();
            return nullptr;
        }

        tex->Release();
        tex = nullptr;
        cleanup();
        return srv;
    }

    void WorkerFetch(std::uint64_t uid, Entry* e, bool full_body)
    {
        const std::string url = full_body ? FetchFullBodyUrl(uid) : FetchHeadshotUrl(uid);
        std::wstring host, path;
        std::vector<uint8_t> png;
        if (!url.empty() && ParseHostPath(url, host, path))
            HttpGetBytes(host, path, INTERNET_DEFAULT_HTTPS_PORT, png, 512 * 1024);

        if (png.empty())
        {
            e->state.store(3);
            g_inflight.fetch_sub(1);
            return;
        }
        {
            std::lock_guard<std::mutex> lk(e->png_mu);
            e->pending_png = std::move(png);
        }
        e->state.store(2); // ready for GPU upload on the render thread
        g_inflight.fetch_sub(1);
    }

    Entry* FindOrCreate(std::unordered_map<std::uint64_t, Entry*>& map, std::uint64_t user_id)
    {
        std::lock_guard<std::mutex> lk(g_mu);
        auto it = map.find(user_id);
        if (it != map.end())
            return it->second;
        Entry* e = new Entry();
        map.emplace(user_id, e);
        return e;
    }

    void EnsureStarted(std::uint64_t uid, Entry* e, bool full_body)
    {
        if (!e)
            return;
        if (g_inflight.load() >= kMaxInflight)
            return;
        // Retry failed downloads (common right after someone joins).
        int st = e->state.load();
        if (st == 3)
            e->state.compare_exchange_strong(st, 0);
        int expected = 0;
        if (!e->state.compare_exchange_strong(expected, 1))
            return;
        g_inflight.fetch_add(1);
        std::thread(WorkerFetch, uid, e, full_body).detach();
    }

    void Request(std::unordered_map<std::uint64_t, Entry*>& map, std::uint64_t user_id, bool full_body)
    {
        if (user_id == 0 || (user_id & (1ULL << 63)))
            return;
        Entry* e = FindOrCreate(map, user_id);
        if (e->srv)
            return;
        const int st = e->state.load();
        if (st == 0 || st == 3)
            EnsureStarted(user_id, e, full_body);
    }

    // Peek only — never creates GPU resources (safe during rapid clicks).
    ID3D11ShaderResourceView* Peek(std::unordered_map<std::uint64_t, Entry*>& map,
        std::uint64_t user_id, bool full_body)
    {
        if (user_id == 0 || (user_id & (1ULL << 63)))
            return nullptr;
        Entry* e = FindOrCreate(map, user_id);
        if (e->srv)
            return e->srv;
        const int st = e->state.load();
        if (st == 0 || st == 3)
            EnsureStarted(user_id, e, full_body);
        return e->srv;
    }

    int UploadPending(std::unordered_map<std::uint64_t, Entry*>& map, int budget)
    {
        if (budget <= 0)
            return 0;

        std::vector<Entry*> ready;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            ready.reserve(map.size());
            for (auto& kv : map)
            {
                Entry* e = kv.second;
                if (!e || e->srv)
                    continue;
                if (e->state.load() == 2)
                    ready.push_back(e);
            }
        }

        int uploaded = 0;
        for (Entry* e : ready)
        {
            if (uploaded >= budget)
                break;
            if (e->srv || e->state.load() != 2)
                continue;

            std::vector<uint8_t> png;
            {
                std::lock_guard<std::mutex> lk(e->png_mu);
                png.swap(e->pending_png);
            }
            if (png.empty())
            {
                // Another pump already took it, or empty payload.
                if (!e->srv)
                    e->state.store(3);
                continue;
            }

            ID3D11ShaderResourceView* srv = CreateSrvFromPng(png.data(), png.size());
            if (!srv)
            {
                e->state.store(3);
                continue;
            }
            e->srv = srv;
            ++uploaded;
        }
        return uploaded;
    }

}

ID3D11ShaderResourceView* Get(std::uint64_t user_id)
{
    return Peek(g_map, user_id, false);
}

ID3D11ShaderResourceView* GetFull(std::uint64_t user_id)
{
    // Bump when full-body URL strategy changes so stale wrong outfits (e.g. joke
    // avatars) are dropped once per process.
    static constexpr int kFullBodyGen = 3;
    static int s_applied_gen = 0;
    if (s_applied_gen != kFullBodyGen)
    {
        s_applied_gen = kFullBodyGen;
        std::lock_guard<std::mutex> lk(g_mu);
        for (auto& kv : g_full_map)
        {
            Entry* e = kv.second;
            if (!e)
                continue;
            if (e->srv)
            {
                e->srv->Release();
                e->srv = nullptr;
            }
            e->state.store(0);
            std::lock_guard<std::mutex> pk(e->png_mu);
            e->pending_png.clear();
        }
    }
    return Peek(g_full_map, user_id, true);
}

ID3D11ShaderResourceView* GetDiscord()
{
    return nullptr;
}

void Tick(const std::uint64_t* live_ids, int count)
{
    // Always warm head + full-body so player preview is instant on select.
    Preload(live_ids, count, true);
}

void Preload(const std::uint64_t* user_ids, int count, bool include_full_body)
{
    if (!user_ids || count <= 0)
        return;
    for (int i = 0; i < count; ++i)
    {
        const std::uint64_t id = user_ids[i];
        if (!id || (id & (1ULL << 63)))
            continue;
        Request(g_map, id, false);
        if (include_full_body)
            Request(g_full_map, id, true);
    }
}

void Pump(int max_uploads)
{
    if (max_uploads < 1)
        max_uploads = 1;
    // Upload heads and full-bodies in parallel batches so previews are ready.
    int left = max_uploads;
    const int heads = UploadPending(g_map, (std::max)(1, left / 2));
    left -= heads;
    if (left > 0)
        UploadPending(g_full_map, left);
    else
        UploadPending(g_full_map, (std::max)(1, max_uploads / 2));
}

} 
