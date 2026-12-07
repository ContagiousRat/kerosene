#define NOMINMAX
#include "LocalAvatarPreview.h"

#include "Globals.hxx"

#include <WinHttp.h>
#include <Windows.h>
#include <wincrypt.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <stb_image.h>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "crypt32.lib")

namespace LocalAvatarPreview {
namespace {

constexpr int kFetchRounds = 30;

struct f3 { float x, y, z; };
struct f2 { float x, y; };
struct GpuVertex { f3 p; f3 n; f2 t; };

struct FrameConsts {
    DirectX::XMMATRIX w;
    DirectX::XMMATRIX v;
    DirectX::XMMATRIX pr;
    DirectX::XMFLOAT4 tint;
    float textured;
    float pad[3];
};

struct Surface {
    std::string tag;
    f3 base{ 1, 1, 1 };
    std::string tex;
};

struct BakedMesh {
    std::string tag;
    std::vector<GpuVertex> verts;
    std::vector<uint32_t> idx;
};

struct LiveMesh {
    ID3D11Buffer* vb = nullptr;
    ID3D11Buffer* ib = nullptr;
    uint32_t count = 0;
    std::string tag;
};

struct FaceRef { int p = 0; int t = 0; int n = 0; };

enum class Phase { Calm, Fetch, Wait, Pull, Bake, Paint, Done, Broke };

std::wstring Utf8ToWide(const std::string& s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
    return out;
}

bool ParseUrl(const std::string& url, std::wstring& host, INTERNET_PORT& port, std::wstring& path, bool& https)
{
    https = false;
    port = 80;
    host.clear();
    path.clear();
    std::string u = url;
    if (u.rfind("https://", 0) == 0) {
        https = true;
        port = INTERNET_DEFAULT_HTTPS_PORT;
        u = u.substr(8);
    } else if (u.rfind("http://", 0) == 0) {
        u = u.substr(7);
    } else {
        return false;
    }
    const size_t slash = u.find('/');
    std::string hostport = (slash == std::string::npos) ? u : u.substr(0, slash);
    path = Utf8ToWide((slash == std::string::npos) ? "/" : u.substr(slash));
    const size_t colon = hostport.find(':');
    if (colon != std::string::npos) {
        host = Utf8ToWide(hostport.substr(0, colon));
        port = (INTERNET_PORT)atoi(hostport.c_str() + colon + 1);
    } else {
        host = Utf8ToWide(hostport);
    }
    return !host.empty() && !path.empty();
}

struct Reply { DWORD code = 0; std::string body; std::string set_cookie; };

Reply HttpRequest(const std::string& method, const std::string& url,
                  const std::string& headers, const std::string& body)
{
    Reply out;
    std::wstring host, path;
    INTERNET_PORT port = 0;
    bool https = false;
    if (!ParseUrl(url, host, port, path, https))
        return out;

    HINTERNET net = WinHttpOpen(
        L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/122.0.0.0 Safari/537.36",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!net)
        return out;
    WinHttpSetTimeouts(net, 10000, 10000, 30000, 30000);

    HINTERNET con = WinHttpConnect(net, host.c_str(), port, 0);
    if (!con) {
        WinHttpCloseHandle(net);
        return out;
    }

    DWORD flags = https ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(con, Utf8ToWide(method).c_str(), path.c_str(),
                                       nullptr, nullptr, nullptr, flags);
    if (!req) {
        WinHttpCloseHandle(con);
        WinHttpCloseHandle(net);
        return out;
    }

    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
    DWORD decomp = WINHTTP_DECOMPRESSION_FLAG_GZIP | WINHTTP_DECOMPRESSION_FLAG_DEFLATE;
    WinHttpSetOption(req, WINHTTP_OPTION_DECOMPRESSION, &decomp, sizeof(decomp));

    std::wstring wh = Utf8ToWide(headers);
    BOOL ok = FALSE;
    if (body.empty()) {
        ok = WinHttpSendRequest(req, wh.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : wh.c_str(),
                                wh.empty() ? 0 : (DWORD)-1, nullptr, 0, 0, 0);
    } else {
        ok = WinHttpSendRequest(req, wh.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : wh.c_str(),
                                wh.empty() ? 0 : (DWORD)-1,
                                (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0);
    }

    if (ok && WinHttpReceiveResponse(req, nullptr)) {
        DWORD code = 0, clen = sizeof(code), ix = 0;
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &code, &clen, &ix))
            out.code = code;

        DWORD cookieLen = 0;
        WinHttpQueryHeaders(req, WINHTTP_QUERY_SET_COOKIE, WINHTTP_HEADER_NAME_BY_INDEX,
                            WINHTTP_NO_OUTPUT_BUFFER, &cookieLen, WINHTTP_NO_HEADER_INDEX);
        if (GetLastError() == ERROR_INSUFFICIENT_BUFFER && cookieLen > 0) {
            std::wstring cookie((cookieLen / sizeof(wchar_t)) + 1, 0);
            DWORD n = cookieLen;
            if (WinHttpQueryHeaders(req, WINHTTP_QUERY_SET_COOKIE, WINHTTP_HEADER_NAME_BY_INDEX,
                                    cookie.data(), &n, WINHTTP_NO_HEADER_INDEX)) {
                cookie.resize(n / sizeof(wchar_t));
                while (!cookie.empty() && cookie.back() == L'\0')
                    cookie.pop_back();
                const int bytes = WideCharToMultiByte(CP_UTF8, 0, cookie.c_str(), (int)cookie.size(),
                                                      nullptr, 0, nullptr, nullptr);
                out.set_cookie.resize(bytes);
                WideCharToMultiByte(CP_UTF8, 0, cookie.c_str(), (int)cookie.size(),
                                    out.set_cookie.data(), bytes, nullptr, nullptr);
                const auto cut = out.set_cookie.find(';');
                if (cut != std::string::npos)
                    out.set_cookie.erase(cut);
            }
        }

        for (;;) {
            DWORD av = 0;
            if (!WinHttpQueryDataAvailable(req, &av) || !av)
                break;
            if (out.body.size() + av > 48u * 1024u * 1024u)
                break;
            const size_t at = out.body.size();
            out.body.resize(at + av);
            DWORD rd = 0;
            if (!WinHttpReadData(req, out.body.data() + at, av, &rd)) {
                out.body.resize(at);
                break;
            }
            out.body.resize(at + rd);
        }
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(net);
    return out;
}

std::string JsonStringField(const std::string& json, const char* key); // defined below

bool Base64Decode(const std::string& in, std::vector<BYTE>& out)
{
    DWORD need = 0;
    if (!CryptStringToBinaryA(in.c_str(), (DWORD)in.size(), CRYPT_STRING_BASE64, nullptr, &need, nullptr, nullptr))
        return false;
    out.resize(need);
    return CryptStringToBinaryA(in.c_str(), (DWORD)in.size(), CRYPT_STRING_BASE64, out.data(), &need, nullptr, nullptr) == TRUE;
}

bool ReadRobloxSecurityCookie(std::string& out)
{
    out.clear();
    char local[MAX_PATH]{};
    if (!GetEnvironmentVariableA("LOCALAPPDATA", local, MAX_PATH))
        return false;
    const std::string path = std::string(local) + "\\Roblox\\LocalStorage\\RobloxCookies.dat";
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(file, &sz) || sz.QuadPart <= 0 || sz.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(file);
        return false;
    }
    std::string raw((size_t)sz.QuadPart, '\0');
    DWORD rd = 0;
    const BOOL ok = ReadFile(file, raw.data(), (DWORD)raw.size(), &rd, nullptr);
    CloseHandle(file);
    if (!ok || !rd)
        return false;
    raw.resize(rd);

    const std::string b64 = JsonStringField(raw, "CookiesData");
    if (b64.empty())
        return false;
    std::vector<BYTE> blob;
    if (!Base64Decode(b64, blob) || blob.empty())
        return false;

    DATA_BLOB in{ (DWORD)blob.size(), blob.data() };
    DATA_BLOB plain{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, 0, &plain) || !plain.pbData)
        return false;
    std::string text((char*)plain.pbData, (char*)plain.pbData + plain.cbData);
    LocalFree(plain.pbData);

    std::istringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == '#')
            continue;
        std::vector<std::string> cols;
        size_t start = 0;
        for (;;) {
            size_t tab = line.find('\t', start);
            if (tab == std::string::npos) {
                cols.push_back(line.substr(start));
                break;
            }
            cols.push_back(line.substr(start, tab - start));
            start = tab + 1;
        }
        if (cols.size() >= 7 && cols[5] == ".ROBLOSECURITY" && !cols[6].empty()) {
            out = cols[6];
            return true;
        }
    }
    return false;
}

std::string GetCdnUrl(const std::string& hash)
{
    if (hash.empty())
        return {};
    int i = 31;
    const int n = (int)std::min<size_t>(38, hash.size());
    for (int t = 0; t < n; ++t)
        i ^= (unsigned char)hash[(size_t)t];
    return "https://t" + std::to_string(i % 8) + ".rbxcdn.com/" + hash;
}

bool MaybeGunzip(std::string& body)
{
    if (body.size() < 10)
        return false;
    const auto* b = (const unsigned char*)body.data();
    if (!(b[0] == 0x1f && b[1] == 0x8b))
        return false;
    // Skip gzip header (+ optional extra/name/comment/hcrc) to the deflate stream.
    size_t off = 10;
    const unsigned flags = b[3];
    if (flags & 4) { // FEXTRA
        if (off + 2 > body.size())
            return false;
        const unsigned xlen = (unsigned)b[off] | ((unsigned)b[off + 1] << 8);
        off += 2 + xlen;
    }
    if (flags & 8) { // FNAME
        while (off < body.size() && body[off])
            ++off;
        ++off;
    }
    if (flags & 16) { // FCOMMENT
        while (off < body.size() && body[off])
            ++off;
        ++off;
    }
    if (flags & 2) // FHCRC
        off += 2;
    if (off >= body.size())
        return false;
    int outlen = 0;
    char* decoded = stbi_zlib_decode_noheader_malloc(body.data() + off, (int)(body.size() - off), &outlen);
    if (!decoded || outlen <= 0) {
        if (decoded)
            free(decoded);
        return false;
    }
    body.assign(decoded, decoded + outlen);
    free(decoded);
    return true;
}

Reply Fetch(const std::string& url, const std::string& cookie)
{
    std::string hdrs = "Accept: application/json,*/*\r\nReferer: https://www.roblox.com/\r\n";
    if (!cookie.empty() &&
        (url.find("roblox.com") != std::string::npos || url.find("rbxcdn.com") != std::string::npos))
        hdrs += "Cookie: .ROBLOSECURITY=" + cookie + "\r\n";
    Reply r = HttpRequest("GET", url, hdrs, {});
    if (!r.body.empty())
        MaybeGunzip(r.body);
    return r;
}

std::vector<std::string> ParseQuotedStrings(const std::string& arr)
{
    std::vector<std::string> out;
    size_t p = 0;
    while (p < arr.size()) {
        const size_t a = arr.find('"', p);
        if (a == std::string::npos)
            break;
        size_t b = a + 1;
        std::string s;
        for (; b < arr.size(); ++b) {
            if (arr[b] == '\\' && b + 1 < arr.size()) {
                s.push_back(arr[b + 1]);
                ++b;
                continue;
            }
            if (arr[b] == '"')
                break;
            s.push_back(arr[b]);
        }
        if (!s.empty())
            out.push_back(std::move(s));
        p = (b < arr.size()) ? b + 1 : arr.size();
    }
    return out;
}

std::string JsonStringField(const std::string& json, const char* key)
{
    const std::string needle = std::string("\"") + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos)
        return {};
    p = json.find(':', p + needle.size());
    if (p == std::string::npos)
        return {};
    p = json.find_first_not_of(" \t\r\n", p + 1);
    if (p == std::string::npos || json[p] != '"')
        return {};
    ++p;
    std::string out;
    for (; p < json.size(); ++p) {
        if (json[p] == '\\' && p + 1 < json.size()) {
            out.push_back(json[p + 1]);
            ++p;
            continue;
        }
        if (json[p] == '"')
            break;
        out.push_back(json[p]);
    }
    return out;
}

float JsonFloatField(const std::string& json, const char* key, float def)
{
    const std::string needle = std::string("\"") + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos)
        return def;
    p = json.find(':', p + needle.size());
    if (p == std::string::npos)
        return def;
    p = json.find_first_not_of(" \t\r\n", p + 1);
    if (p == std::string::npos)
        return def;
    try {
        return std::stof(json.substr(p));
    } catch (...) {
        return def;
    }
}

std::string JsonObjectField(const std::string& json, const char* key)
{
    const std::string needle = std::string("\"") + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos)
        return {};
    p = json.find('{', p + needle.size());
    if (p == std::string::npos)
        return {};
    int depth = 0;
    for (size_t i = p; i < json.size(); ++i) {
        if (json[i] == '{')
            ++depth;
        else if (json[i] == '}') {
            --depth;
            if (depth == 0)
                return json.substr(p, i - p + 1);
        }
    }
    return {};
}

std::string JsonArrayField(const std::string& json, const char* key)
{
    const std::string needle = std::string("\"") + key + "\"";
    size_t p = json.find(needle);
    if (p == std::string::npos)
        return {};
    p = json.find('[', p + needle.size());
    if (p == std::string::npos)
        return {};
    int depth = 0;
    for (size_t i = p; i < json.size(); ++i) {
        if (json[i] == '[')
            ++depth;
        else if (json[i] == ']') {
            --depth;
            if (depth == 0)
                return json.substr(p, i - p + 1);
        }
    }
    return {};
}

std::unordered_map<std::string, std::string> BuildTextureLinks(const std::vector<std::string>& hashes)
{
    std::unordered_map<std::string, std::string> link;
    for (const auto& h : hashes) {
        const std::string url = GetCdnUrl(h);
        if (!h.empty() && !url.empty())
            link[h] = url;
    }
    return link;
}

std::string RewriteMtl(const std::string& src, const std::unordered_map<std::string, std::string>& link)
{
    std::istringstream in(src);
    std::ostringstream out;
    std::string ln;
    while (std::getline(in, ln)) {
        if (!ln.empty() && ln.back() == '\r')
            ln.pop_back();
        // Roblox ships alpha maps that punch holes through the mesh — drop them.
        if (ln.rfind("map_d ", 0) == 0 || ln.rfind("map_d\t", 0) == 0)
            continue;
        std::string head, tail;
        if (ln.rfind("map_Kd ", 0) == 0) {
            head = "map_Kd ";
            tail = ln.substr(7);
        } else if (ln.rfind("map_Kd\t", 0) == 0) {
            head = "map_Kd ";
            tail = ln.substr(7);
        } else if (ln.rfind("map_Ka ", 0) == 0) {
            head = "map_Ka ";
            tail = ln.substr(7);
        } else if (ln.rfind("map_Ks ", 0) == 0) {
            head = "map_Ks ";
            tail = ln.substr(7);
        }
        if (!head.empty()) {
            auto a = tail.find_first_not_of(" \t");
            auto b = tail.find_last_not_of(" \t");
            if (a != std::string::npos) {
                std::string id = tail.substr(a, b - a + 1);
                auto it = link.find(id);
                if (it != link.end())
                    ln = head + it->second;
                else {
                    // MTL may reference a bare hash not listed under textures[].
                    const std::string url = GetCdnUrl(id);
                    if (!url.empty())
                        ln = head + url;
                }
            }
        }
        out << ln << '\n';
    }
    return out.str();
}

std::map<std::string, Surface> ReadMtl(const std::string& src)
{
    std::map<std::string, Surface> out;
    std::istringstream in(src);
    std::string ln, active;
    while (std::getline(in, ln)) {
        if (!ln.empty() && ln.back() == '\r')
            ln.pop_back();
        std::istringstream ls(ln);
        std::string op;
        if (!(ls >> op))
            continue;
        if (op == "newmtl") {
            ls >> active;
            out[active] = Surface{ active };
        } else if (op == "Kd" && !active.empty()) {
            ls >> out[active].base.x >> out[active].base.y >> out[active].base.z;
        } else if (op == "map_Kd" && !active.empty()) {
            ls >> out[active].tex;
        }
    }
    return out;
}

FaceRef SplitFace(const std::string& tok)
{
    FaceRef f;
    auto s1 = tok.find('/');
    if (s1 == std::string::npos) {
        f.p = std::stoi(tok);
        return f;
    }
    f.p = std::stoi(tok.substr(0, s1));
    auto s2 = tok.find('/', s1 + 1);
    if (s2 == std::string::npos)
        f.t = std::stoi(tok.substr(s1 + 1));
    else {
        if (s2 > s1 + 1)
            f.t = std::stoi(tok.substr(s1 + 1, s2 - s1 - 1));
        f.n = std::stoi(tok.substr(s2 + 1));
    }
    return f;
}

std::vector<BakedMesh> ReadObj(const std::string& src, std::vector<f3>& positions)
{
    std::vector<f3> P, N;
    std::vector<f2> T;
    std::map<std::string, BakedMesh> groups;
    std::map<std::string, std::map<std::string, uint32_t>> seen;
    std::string tag = "Default";

    std::istringstream in(src);
    std::string ln;
    while (std::getline(in, ln)) {
        if (!ln.empty() && ln.back() == '\r')
            ln.pop_back();
        if (ln.empty() || ln[0] == '#')
            continue;
        std::istringstream ls(ln);
        std::string op;
        if (!(ls >> op))
            continue;
        if (op == "v") {
            f3 v;
            ls >> v.x >> v.y >> v.z;
            P.push_back(v);
            positions.push_back(v);
        } else if (op == "vt") {
            f2 v;
            ls >> v.x >> v.y;
            T.push_back(v);
        } else if (op == "vn") {
            f3 v;
            ls >> v.x >> v.y >> v.z;
            N.push_back(v);
        } else if (op == "usemtl") {
            ls >> tag;
        } else if (op == "f") {
            std::vector<FaceRef> corners;
            std::string tok;
            while (ls >> tok)
                corners.push_back(SplitFace(tok));
            if (corners.size() < 3)
                continue;
            if (!groups.count(tag))
                groups[tag] = BakedMesh{ tag };
            BakedMesh& g = groups[tag];
            auto& memo = seen[tag];
            auto bake = [&](const FaceRef& c) -> uint32_t {
                std::string k = std::to_string(c.p) + "_" + std::to_string(c.t) + "_" + std::to_string(c.n);
                auto hit = memo.find(k);
                if (hit != memo.end())
                    return hit->second;
                GpuVertex v{};
                if (c.p > 0 && c.p <= (int)P.size())
                    v.p = P[c.p - 1];
                if (c.t > 0 && c.t <= (int)T.size())
                    v.t = T[c.t - 1];
                if (c.n > 0 && c.n <= (int)N.size())
                    v.n = N[c.n - 1];
                uint32_t ix = (uint32_t)g.verts.size();
                g.verts.push_back(v);
                memo[k] = ix;
                return ix;
            };
            uint32_t first = bake(corners[0]);
            for (size_t i = 1; i + 1 < corners.size(); ++i) {
                g.idx.push_back(first);
                g.idx.push_back(bake(corners[i]));
                g.idx.push_back(bake(corners[i + 1]));
            }
        }
    }
    auto ensure_normals = [](BakedMesh& g) {
        bool any = false;
        for (const auto& v : g.verts) {
            if (std::fabs(v.n.x) + std::fabs(v.n.y) + std::fabs(v.n.z) > 1e-5f) {
                any = true;
                break;
            }
        }
        if (any)
            return;
        std::vector<f3> acc(g.verts.size(), f3{ 0, 0, 0 });
        for (size_t i = 0; i + 2 < g.idx.size(); i += 3) {
            const auto& a = g.verts[g.idx[i]];
            const auto& b = g.verts[g.idx[i + 1]];
            const auto& c = g.verts[g.idx[i + 2]];
            const f3 e1{ b.p.x - a.p.x, b.p.y - a.p.y, b.p.z - a.p.z };
            const f3 e2{ c.p.x - a.p.x, c.p.y - a.p.y, c.p.z - a.p.z };
            const f3 n{
                e1.y * e2.z - e1.z * e2.y,
                e1.z * e2.x - e1.x * e2.z,
                e1.x * e2.y - e1.y * e2.x
            };
            for (int k = 0; k < 3; ++k) {
                const uint32_t id = g.idx[i + k];
                acc[id].x += n.x;
                acc[id].y += n.y;
                acc[id].z += n.z;
            }
        }
        for (size_t i = 0; i < g.verts.size(); ++i) {
            const float len = std::sqrt(acc[i].x * acc[i].x + acc[i].y * acc[i].y + acc[i].z * acc[i].z);
            if (len > 1e-8f)
                g.verts[i].n = { acc[i].x / len, acc[i].y / len, acc[i].z / len };
            else
                g.verts[i].n = { 0.0f, 1.0f, 0.0f };
        }
    };

    std::vector<BakedMesh> out;
    for (auto& kv : groups) {
        if (kv.second.verts.empty())
            continue;
        ensure_normals(kv.second);
        out.push_back(std::move(kv.second));
    }
    return out;
}

ID3D11ShaderResourceView* DecodeImage(ID3D11Device* dev, const std::string& bytes)
{
    int w = 0, h = 0, ch = 0;
    unsigned char* px = stbi_load_from_memory(
        (const stbi_uc*)bytes.data(), (int)bytes.size(), &w, &h, &ch, 4);
    if (!px)
        return nullptr;
    D3D11_TEXTURE2D_DESC d{};
    d.Width = (UINT)w;
    d.Height = (UINT)h;
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{};
    init.pSysMem = px;
    init.SysMemPitch = (UINT)(w * 4);
    ID3D11Texture2D* tex = nullptr;
    HRESULT hr = dev->CreateTexture2D(&d, &init, &tex);
    stbi_image_free(px);
    if (FAILED(hr) || !tex)
        return nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    hr = dev->CreateShaderResourceView(tex, nullptr, &srv);
    tex->Release();
    return SUCCEEDED(hr) ? srv : nullptr;
}

static const char* kShaders = R"(
cbuffer Frame : register(b0)
{
    matrix W;
    matrix V;
    matrix P;
    float4 base;
    float mapped;
    float3 unused;
};

struct Vin { float3 p : POSITION; float3 n : NORMAL; float2 u : TEXCOORD; };
struct Pin { float4 p : SV_POSITION; float3 n : NORMAL; float2 u : TEXCOORD; };

Texture2D skin : register(t0);
SamplerState smp : register(s0);

Pin VS(Vin i)
{
    Pin o;
    float4 wp = mul(float4(i.p, 1.0f), W);
    wp = mul(wp, V);
    o.p = mul(wp, P);
    o.n = mul(i.n, (float3x3)W);
    o.u = float2(i.u.x, 1.0f - i.u.y);
    return o;
}

float4 PS(Pin i) : SV_Target
{
    float3 n = normalize(i.n);
    float3 L = normalize(float3(0.45f, 0.85f, -0.35f));
    float3 H = normalize(L + float3(0.0f, 0.18f, -1.0f));
    float ndotl = saturate(dot(n, L));
    float wrap = saturate(ndotl * 0.55f + 0.45f);
    float spec = pow(saturate(dot(n, H)), 28.0f) * 0.20f;
    float4 col = base;
    if (mapped > 0.5f) {
        float4 tex = skin.Sample(smp, i.u);
        // Drop Roblox alpha punch-through so limbs stay solid.
        col = float4(tex.rgb * base.rgb, 1.0f);
    }
    float3 lit = col.rgb * (0.30f + wrap * 0.80f) + spec;
    return float4(saturate(lit), 1.0f);
}
)";

struct App {
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    unsigned width = 600;
    unsigned height = 900;

    ID3D11Texture2D* rtTex = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    ID3D11Texture2D* depthTex = nullptr;
    ID3D11DepthStencilView* dsv = nullptr;
    ID3D11DepthStencilState* depth = nullptr;
    ID3D11VertexShader* vs = nullptr;
    ID3D11PixelShader* ps = nullptr;
    ID3D11InputLayout* layout = nullptr;
    ID3D11Buffer* ubo = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    ID3D11RasterizerState* raster = nullptr;

    float dist = 15.0f, yaw = 0.0f, pitch = 1.5f, fov = 70.0f;
    f3 focus{ 0, 0, 0 };
    bool spin = true;
    float spinPause = 0.0f;

    std::vector<LiveMesh> meshes;
    std::map<std::string, ID3D11ShaderResourceView*> images;
    std::map<std::string, Surface> surfaces;

    std::string cookie;
    std::atomic<Phase> phase{ Phase::Calm };
    std::mutex gate;
    std::vector<BakedMesh> pendingMeshes;
    std::map<std::string, Surface> pendingSurfaces;
    std::map<std::string, std::string> pendingImages;
    bool pending = false;

    // Camera params produced on worker (applied with commit)
    float pendingDist = 15.0f, pendingYaw = 0.0f, pendingPitch = 1.5f, pendingFov = 70.0f;
    f3 pendingFocus{ 0, 0, 0 };

    std::atomic<bool> fetching{ false };
    std::uint64_t appliedUid = 0;
    std::uint64_t requestedUid = 0;
    std::atomic<ULONGLONG> retryAfterMs{ 0 };
    bool gpuReady = false;

    void DropTargets()
    {
        if (rtv) { rtv->Release(); rtv = nullptr; }
        if (srv) { srv->Release(); srv = nullptr; }
        if (rtTex) { rtTex->Release(); rtTex = nullptr; }
        if (dsv) { dsv->Release(); dsv = nullptr; }
        if (depthTex) { depthTex->Release(); depthTex = nullptr; }
    }

    bool MakeTargets()
    {
        DropTargets();
        D3D11_TEXTURE2D_DESC td{};
        td.Width = width;
        td.Height = height;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(dev->CreateTexture2D(&td, nullptr, &rtTex)))
            return false;
        if (FAILED(dev->CreateRenderTargetView(rtTex, nullptr, &rtv)))
            return false;
        if (FAILED(dev->CreateShaderResourceView(rtTex, nullptr, &srv)))
            return false;

        D3D11_TEXTURE2D_DESC dd{};
        dd.Width = width;
        dd.Height = height;
        dd.MipLevels = 1;
        dd.ArraySize = 1;
        dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        dd.SampleDesc.Count = 1;
        dd.Usage = D3D11_USAGE_DEFAULT;
        dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(dev->CreateTexture2D(&dd, nullptr, &depthTex)))
            return false;
        if (FAILED(dev->CreateDepthStencilView(depthTex, nullptr, &dsv)))
            return false;
        return true;
    }

    bool CreatePipeline()
    {
        D3D11_DEPTH_STENCIL_DESC zd{};
        zd.DepthEnable = TRUE;
        zd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        zd.DepthFunc = D3D11_COMPARISON_LESS;
        if (FAILED(dev->CreateDepthStencilState(&zd, &depth)))
            return false;

        ID3DBlob *vsb = nullptr, *psb = nullptr, *err = nullptr;
        HRESULT hr = D3DCompile(kShaders, strlen(kShaders), nullptr, nullptr, nullptr,
                                "VS", "vs_4_0", 0, 0, &vsb, &err);
        if (FAILED(hr)) {
            if (err) err->Release();
            return false;
        }
        hr = D3DCompile(kShaders, strlen(kShaders), nullptr, nullptr, nullptr,
                        "PS", "ps_4_0", 0, 0, &psb, &err);
        if (FAILED(hr)) {
            if (err) err->Release();
            vsb->Release();
            return false;
        }
        if (FAILED(dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs)) ||
            FAILED(dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps))) {
            vsb->Release();
            psb->Release();
            return false;
        }
        D3D11_INPUT_ELEMENT_DESC fmt[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        hr = dev->CreateInputLayout(fmt, ARRAYSIZE(fmt), vsb->GetBufferPointer(), vsb->GetBufferSize(), &layout);
        vsb->Release();
        psb->Release();
        if (FAILED(hr))
            return false;

        D3D11_BUFFER_DESC ub{};
        ub.ByteWidth = sizeof(FrameConsts);
        ub.Usage = D3D11_USAGE_DYNAMIC;
        ub.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        ub.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(dev->CreateBuffer(&ub, nullptr, &ubo)))
            return false;

        D3D11_SAMPLER_DESC sp{};
        sp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sp.AddressU = sp.AddressV = sp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sp.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sp.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(dev->CreateSamplerState(&sp, &sampler)))
            return false;

        D3D11_RASTERIZER_DESC rz{};
        rz.FillMode = D3D11_FILL_SOLID;
        rz.CullMode = D3D11_CULL_NONE;
        rz.DepthClipEnable = TRUE;
        if (FAILED(dev->CreateRasterizerState(&rz, &raster)))
            return false;

        return MakeTargets();
    }

    void ClearMeshes()
    {
        for (auto& m : meshes) {
            if (m.vb) m.vb->Release();
            if (m.ib) m.ib->Release();
        }
        meshes.clear();
        for (auto& kv : images)
            if (kv.second)
                kv.second->Release();
        images.clear();
        surfaces.clear();
    }

    void Commit()
    {
        std::lock_guard<std::mutex> l(gate);
        if (!pending)
            return;

        ClearMeshes();
        for (auto& kv : pendingImages)
            if (auto* tex = DecodeImage(dev, kv.second))
                images[kv.first] = tex;
        surfaces = std::move(pendingSurfaces);

        for (auto& src : pendingMeshes) {
            LiveMesh m;
            m.tag = src.tag;
            m.count = (uint32_t)src.idx.size();
            D3D11_BUFFER_DESC vd{};
            vd.ByteWidth = (UINT)(src.verts.size() * sizeof(GpuVertex));
            vd.Usage = D3D11_USAGE_IMMUTABLE;
            vd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA vsrc{};
            vsrc.pSysMem = src.verts.data();
            if (FAILED(dev->CreateBuffer(&vd, &vsrc, &m.vb)))
                continue;
            D3D11_BUFFER_DESC id{};
            id.ByteWidth = (UINT)(src.idx.size() * sizeof(uint32_t));
            id.Usage = D3D11_USAGE_IMMUTABLE;
            id.BindFlags = D3D11_BIND_INDEX_BUFFER;
            D3D11_SUBRESOURCE_DATA isrc{};
            isrc.pSysMem = src.idx.data();
            if (FAILED(dev->CreateBuffer(&id, &isrc, &m.ib))) {
                m.vb->Release();
                continue;
            }
            meshes.push_back(m);
        }

        dist = pendingDist;
        yaw = pendingYaw;
        pitch = pendingPitch;
        fov = pendingFov;
        focus = pendingFocus;
        spin = true;
        spinPause = 0.0f;

        pending = false;
        phase = Phase::Done;
        gpuReady = !meshes.empty();
    }

    void Worker(std::string uid)
    {
        if (cookie.empty() && !ReadRobloxSecurityCookie(cookie)) {
            phase = Phase::Broke;
            fetching = false;
            return;
        }

        phase = Phase::Fetch;
        std::string payload;
        const std::string api =
            "https://thumbnails.roblox.com/v1/users/avatar-3d?userId=" + uid;
        for (int i = 0; i < kFetchRounds; ++i) {
            auto r = Fetch(api, cookie);
            if (r.code == 401 || r.code == 403) {
                // Cookie expired / rotated — refresh once.
                cookie.clear();
                if (!ReadRobloxSecurityCookie(cookie)) {
                    phase = Phase::Broke;
                    fetching = false;
                    return;
                }
                r = Fetch(api, cookie);
            }
            if (r.body.empty()) {
                phase = Phase::Broke;
                fetching = false;
                return;
            }
            const std::string st = JsonStringField(r.body, "state");
            if (st == "Completed") {
                payload = r.body;
                break;
            }
            if (st == "Blocked" || r.body.find("\"errors\"") != std::string::npos) {
                phase = Phase::Broke;
                fetching = false;
                return;
            }
            phase = Phase::Wait;
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        if (payload.empty()) {
            phase = Phase::Broke;
            fetching = false;
            return;
        }

        const std::string imageUrl = JsonStringField(payload, "imageUrl");
        if (imageUrl.empty()) {
            phase = Phase::Broke;
            fetching = false;
            return;
        }

        phase = Phase::Pull;
        std::string modelJson = Fetch(imageUrl, cookie).body;
        if (modelJson.empty() || modelJson[0] != '{') {
            // Some CDNs still hand back gzip if WinHTTP decompression is unavailable.
            phase = Phase::Broke;
            fetching = false;
            return;
        }

        const std::string objHash = JsonStringField(modelJson, "obj");
        const std::string mtlHash = JsonStringField(modelJson, "mtl");
        const std::string objUrl = GetCdnUrl(objHash);
        const std::string mtlUrl = GetCdnUrl(mtlHash);
        if (objUrl.empty() || mtlUrl.empty()) {
            phase = Phase::Broke;
            fetching = false;
            return;
        }

        const std::string camera = JsonObjectField(modelJson, "camera");
        const std::string aabb = JsonObjectField(modelJson, "aabb");
        const std::string camPos = JsonObjectField(camera, "position");
        const std::string loObj = JsonObjectField(aabb, "min");
        const std::string hiObj = JsonObjectField(aabb, "max");

        float localFov = JsonFloatField(camera, "fov", 70.0f);
        f3 cam{
            JsonFloatField(camPos, "x", 0.0f),
            JsonFloatField(camPos, "y", 0.0f),
            JsonFloatField(camPos, "z", 0.0f)
        };
        f3 lo{
            JsonFloatField(loObj, "x", -5.0f),
            JsonFloatField(loObj, "y", -5.0f),
            JsonFloatField(loObj, "z", -5.0f)
        };
        f3 hi{
            JsonFloatField(hiObj, "x", 5.0f),
            JsonFloatField(hiObj, "y", 5.0f),
            JsonFloatField(hiObj, "z", 5.0f)
        };
        f3 localFocus{ (lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f };
        float ox = cam.x - localFocus.x, oy = cam.y - localFocus.y, oz = cam.z - localFocus.z;
        float localDist = std::sqrt(ox * ox + oy * oy + oz * oz);
        if (localDist < 1.0f)
            localDist = 8.0f;
        // Slight pull-back so the full body reads as a solid figure, not a thin stick.
        localDist *= 1.12f;
        float localYaw = std::atan2(oz, ox);
        float localPitch = std::acos(std::max(-1.0f, std::min(1.0f, oy / localDist)));

        std::string obj = Fetch(objUrl, cookie).body;
        std::string mtl = Fetch(mtlUrl, cookie).body;
        if (obj.empty() || mtl.empty()) {
            phase = Phase::Broke;
            fetching = false;
            return;
        }

        auto hashes = ParseQuotedStrings(JsonArrayField(modelJson, "textures"));
        auto links = BuildTextureLinks(hashes);
        // Also map map_Kd hashes discovered while rewriting.
        std::string fixed = RewriteMtl(mtl, links);
        auto mats = ReadMtl(fixed);

        // Collect every texture URL referenced by materials (covers hashes not in textures[]).
        for (const auto& kv : mats) {
            if (kv.second.tex.empty())
                continue;
            if (links.count(kv.second.tex))
                continue;
            if (kv.second.tex.rfind("https://", 0) == 0)
                links[kv.second.tex] = kv.second.tex;
            else {
                const std::string url = GetCdnUrl(kv.second.tex);
                if (!url.empty())
                    links[kv.second.tex] = url;
            }
        }

        std::map<std::string, std::string> blobs;
        for (auto& kv : links) {
            std::string raw = Fetch(kv.second, cookie).body;
            if (!raw.empty())
                blobs[kv.second] = std::move(raw);
        }

        phase = Phase::Bake;
        std::vector<f3> pts;
        auto baked = ReadObj(obj, pts);
        if (baked.empty()) {
            phase = Phase::Broke;
            fetching = false;
            return;
        }
        if (!pts.empty()) {
            f3 mn = pts[0], mx = pts[0];
            for (auto& p : pts) {
                mn.x = std::min(mn.x, p.x); mn.y = std::min(mn.y, p.y); mn.z = std::min(mn.z, p.z);
                mx.x = std::max(mx.x, p.x); mx.y = std::max(mx.y, p.y); mx.z = std::max(mx.z, p.z);
            }
            localFocus = { (mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, (mn.z + mx.z) * 0.5f };
            const float dx = mx.x - mn.x, dy = mx.y - mn.y, dz = mx.z - mn.z;
            const float span = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (span > 0.1f)
                localDist = std::max(localDist, span * 1.35f);
        }

        phase = Phase::Paint;
        {
            std::lock_guard<std::mutex> l(gate);
            pendingMeshes = std::move(baked);
            pendingSurfaces = std::move(mats);
            pendingImages = std::move(blobs);
            pendingDist = localDist;
            pendingYaw = localYaw;
            pendingPitch = localPitch;
            pendingFov = localFov;
            pendingFocus = localFocus;
            pending = true;
        }
        fetching = false;
    }

    void RenderFrame()
    {
        if (!rtv || !dsv || !ctx || meshes.empty())
            return;

        // Save a minimal amount of pipeline state so we don't stomp the main UI.
        ID3D11RenderTargetView* oldRtv = nullptr;
        ID3D11DepthStencilView* oldDsv = nullptr;
        ctx->OMGetRenderTargets(1, &oldRtv, &oldDsv);
        D3D11_VIEWPORT oldVp{};
        UINT nVp = 1;
        ctx->RSGetViewports(&nVp, &oldVp);

        float bg[4] = { 0.06f, 0.06f, 0.07f, 1.0f };
        ctx->OMSetRenderTargets(1, &rtv, dsv);
        ctx->ClearRenderTargetView(rtv, bg);
        ctx->ClearDepthStencilView(dsv, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);

        D3D11_VIEWPORT vp{};
        vp.Width = (float)width;
        vp.Height = (float)height;
        vp.MaxDepth = 1.0f;
        ctx->RSSetViewports(1, &vp);
        ctx->OMSetDepthStencilState(depth, 1);

        float sp = sinf(pitch), cp = cosf(pitch);
        float sy = sinf(yaw), cy = cosf(yaw);
        DirectX::XMVECTOR at = DirectX::XMVectorSet(focus.x, focus.y, focus.z, 1.0f);
        DirectX::XMVECTOR eye = DirectX::XMVectorSet(
            focus.x + dist * sp * cy,
            focus.y + dist * cp,
            focus.z + dist * sp * sy, 1.0f);
        DirectX::XMVECTOR up = DirectX::XMVectorSet(0, 1, 0, 0);
        DirectX::XMMATRIX vw = DirectX::XMMatrixLookAtLH(eye, at, up);
        DirectX::XMMATRIX pj = DirectX::XMMatrixPerspectiveFovLH(
            fov * DirectX::XM_PI / 180.0f, (float)width / (float)height, 0.1f, 1000.0f);
        DirectX::XMMATRIX wd = DirectX::XMMatrixIdentity();

        ctx->IASetInputLayout(layout);
        ctx->VSSetShader(vs, nullptr, 0);
        ctx->PSSetShader(ps, nullptr, 0);
        ctx->PSSetSamplers(0, 1, &sampler);
        ctx->RSSetState(raster);
        ID3D11ShaderResourceView* blank = nullptr;
        ctx->PSSetShaderResources(0, 1, &blank);

        for (auto& m : meshes) {
            DirectX::XMFLOAT4 col(1, 1, 1, 1);
            float mapped = 0.0f;
            auto surf = surfaces.find(m.tag);
            if (surf != surfaces.end()) {
                col = DirectX::XMFLOAT4(surf->second.base.x, surf->second.base.y, surf->second.base.z, 1.0f);
                if (!surf->second.tex.empty()) {
                    auto tx = images.find(surf->second.tex);
                    if (tx != images.end() && tx->second) {
                        ctx->PSSetShaderResources(0, 1, &tx->second);
                        mapped = 1.0f;
                    } else {
                        ctx->PSSetShaderResources(0, 1, &blank);
                    }
                } else {
                    ctx->PSSetShaderResources(0, 1, &blank);
                }
            } else {
                ctx->PSSetShaderResources(0, 1, &blank);
            }

            D3D11_MAPPED_SUBRESOURCE mm{};
            if (SUCCEEDED(ctx->Map(ubo, 0, D3D11_MAP_WRITE_DISCARD, 0, &mm))) {
                auto* cb = (FrameConsts*)mm.pData;
                cb->w = DirectX::XMMatrixTranspose(wd);
                cb->v = DirectX::XMMatrixTranspose(vw);
                cb->pr = DirectX::XMMatrixTranspose(pj);
                cb->tint = col;
                cb->textured = mapped;
                ctx->Unmap(ubo, 0);
            }
            ctx->VSSetConstantBuffers(0, 1, &ubo);
            ctx->PSSetConstantBuffers(0, 1, &ubo);
            UINT stride = sizeof(GpuVertex), off = 0;
            ctx->IASetVertexBuffers(0, 1, &m.vb, &stride, &off);
            ctx->IASetIndexBuffer(m.ib, DXGI_FORMAT_R32_UINT, 0);
            ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            ctx->DrawIndexed(m.count, 0, 0);
        }

        ctx->OMSetRenderTargets(1, &oldRtv, oldDsv);
        if (nVp)
            ctx->RSSetViewports(nVp, &oldVp);
        if (oldRtv) oldRtv->Release();
        if (oldDsv) oldDsv->Release();
        ID3D11ShaderResourceView* nullSrv = nullptr;
        ctx->PSSetShaderResources(0, 1, &nullSrv);
    }

    void ReleaseAll()
    {
        ClearMeshes();
        DropTargets();
        if (depth) { depth->Release(); depth = nullptr; }
        if (raster) { raster->Release(); raster = nullptr; }
        if (sampler) { sampler->Release(); sampler = nullptr; }
        if (ubo) { ubo->Release(); ubo = nullptr; }
        if (layout) { layout->Release(); layout = nullptr; }
        if (vs) { vs->Release(); vs = nullptr; }
        if (ps) { ps->Release(); ps = nullptr; }
        dev = nullptr;
        ctx = nullptr;
        gpuReady = false;
    }
};

App g_app;

bool IsRealRobloxUid(std::uint64_t uid)
{
    return uid != 0 && (uid & (1ULL << 63)) == 0;
}

} // anon

void Initialize(ID3D11Device* device, ID3D11DeviceContext* ctx, unsigned width, unsigned height)
{
    if (!device || !ctx)
        return;
    if (g_app.dev)
        return;
    g_app.dev = device;
    g_app.ctx = ctx;
    g_app.width = width ? width : 600;
    g_app.height = height ? height : 900;
    g_app.CreatePipeline();
}

void Shutdown()
{
    Reset();
    g_app.ReleaseAll();
}

void Reset()
{
    g_app.appliedUid = 0;
    g_app.requestedUid = 0;
    g_app.fetching = false;
    g_app.retryAfterMs = 0;
    g_app.phase = Phase::Calm;
    {
        std::lock_guard<std::mutex> l(g_app.gate);
        g_app.pending = false;
        g_app.pendingMeshes.clear();
        g_app.pendingSurfaces.clear();
        g_app.pendingImages.clear();
    }
    g_app.ClearMeshes();
    g_app.gpuReady = false;
}

void Tick()
{
    if (!g_app.dev || !g_app.ctx)
        return;

    g_app.Commit();

    const std::uint64_t uid = Globals::LocalPlayer.UserID;
    if (!IsRealRobloxUid(uid))
        return;

    const ULONGLONG now = GetTickCount64();
    if (uid != g_app.appliedUid && uid != g_app.requestedUid && !g_app.fetching.load() &&
        now >= g_app.retryAfterMs.load())
    {
        g_app.requestedUid = uid;
        g_app.fetching = true;
        g_app.phase = Phase::Fetch;
        std::thread([uid]() {
            g_app.Worker(std::to_string(uid));
            if (g_app.phase.load() == Phase::Broke) {
                g_app.requestedUid = 0;
                g_app.retryAfterMs = GetTickCount64() + 12000ull;
            }
        }).detach();
    }

    if (g_app.gpuReady && g_app.requestedUid != 0)
        g_app.appliedUid = g_app.requestedUid;
}

void Update(float dt_seconds)
{
    if (!g_app.gpuReady)
        return;
    if (g_app.spinPause > 0.0f) {
        g_app.spinPause -= dt_seconds;
        if (g_app.spinPause < 0.0f)
            g_app.spinPause = 0.0f;
    } else if (g_app.spin) {
        float speed = Globals::Visuals::Esp_Preview_Spin_Speed;
        if (speed < 0.05f) speed = 0.05f;
        if (speed > 5.f) speed = 5.f;
        if (Globals::Visuals::Esp_Preview_Freeze)
            speed = 0.f;
        g_app.yaw += 0.45f * dt_seconds * speed;
    }
    g_app.RenderFrame();
}

void AddRotationDelta(float dyaw, float dpitch)
{
    g_app.yaw -= dyaw;
    g_app.pitch -= dpitch;
    if (g_app.pitch < 0.1f)
        g_app.pitch = 0.1f;
    if (g_app.pitch > DirectX::XM_PI - 0.1f)
        g_app.pitch = DirectX::XM_PI - 0.1f;
    g_app.spin = false;
}

void AddZoom(float delta)
{
    g_app.dist -= delta * 8.0f;
    if (g_app.dist < 1.0f)
        g_app.dist = 1.0f;
    if (g_app.dist > 80.0f)
        g_app.dist = 80.0f;
}

void SetAutoSpin(bool on)
{
    g_app.spin = on;
    if (on)
        g_app.spinPause = 0.0f;
}

bool IsAutoSpinning()
{
    return g_app.spin;
}

void NotifyManualInput()
{
    g_app.spinPause = 2.0f;
}

void* GetTextureID()
{
    return g_app.gpuReady ? (void*)g_app.srv : nullptr;
}

bool IsReady()
{
    return g_app.gpuReady && g_app.srv != nullptr;
}

} // namespace LocalAvatarPreview
