#include "discord.h"

#include <Windows.h>
#include <winhttp.h>

#include <cstdlib>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <future>
#include <chrono>
#include <algorithm>
#include <vector>

#pragma comment(lib, "winhttp.lib")

namespace
{
    constexpr std::uint64_t default_application_id = 0ull;

    std::mutex bytes_mutex;
    std::vector<unsigned char> image_bytes;
    std::string avatar_url;
    std::string username;
    std::future<void> worker;
    std::chrono::steady_clock::time_point next_refresh{};
    bool ready = false;

    bool read_exact(HANDLE pipe, void* dest, DWORD size)
    {
        auto* out = static_cast<unsigned char*>(dest);
        DWORD got = 0;
        const ULONGLONG deadline = GetTickCount64() + 2000;
        while (got < size)
        {
            DWORD available = 0;
            if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr))
                return false;
            if (!available) {
                if (GetTickCount64() >= deadline) return false;
                Sleep(10);
                continue;
            }
            DWORD chunk = 0;
            const BOOL ok = ReadFile(pipe, out + got, (std::min)(size - got, available), &chunk, nullptr);
            if (!ok && GetLastError() != ERROR_MORE_DATA)
                return false;
            if (chunk == 0)
                return false;
            got += chunk;
        }
        return true;
    }

    std::wstring widen(const std::string& text)
    {
        if (text.empty())
            return {};

        const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        std::wstring wide(static_cast<std::size_t>(size), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
        return wide;
    }

    std::string json_string_after(const std::string& json, const std::string& key, std::size_t from)
    {
        const std::size_t key_at = json.find(key, from);
        if (key_at == std::string::npos)
            return {};

        const std::size_t colon = json.find(':', key_at + key.size());
        if (colon == std::string::npos)
            return {};

        std::size_t value = colon + 1;
        while (value < json.size() && (json[value] == ' ' || json[value] == '\t'))
            ++value;

        if (value >= json.size())
            return {};
        if (json.compare(value, 4, "null") == 0)
            return {};
        if (json[value] != '"')
            return {};

        ++value;
        std::string out;
        while (value < json.size() && json[value] != '"')
        {
            out.push_back(json[value]);
            ++value;
        }
        return out;
    }

    std::vector<unsigned char> fetch_url(const std::wstring& url, int redirects = 0)
    {
        std::vector<unsigned char> data;
        if (url.empty() || redirects > 3)
            return data;

        URL_COMPONENTS parts{};
        parts.dwStructSize = sizeof(parts);

        wchar_t host[256]{};
        wchar_t path[2048]{};
        wchar_t extra[1024]{};

        parts.lpszHostName = host;
        parts.dwHostNameLength = _countof(host);
        parts.lpszUrlPath = path;
        parts.dwUrlPathLength = _countof(path);
        parts.lpszExtraInfo = extra;
        parts.dwExtraInfoLength = _countof(extra);

        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts))
            return data;

        const std::wstring request_path = std::wstring(path) + extra;

        HINTERNET session = WinHttpOpen(L"ModuleProfile/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
        if (!session)
            return data;

        WinHttpSetTimeouts(session, 3000, 3000, 5000, 5000);

        HINTERNET connection = WinHttpConnect(session, host, parts.nPort, 0);
        HINTERNET request = nullptr;
        if (connection)
        {
            request = WinHttpOpenRequest(
                connection,
                L"GET",
                request_path.c_str(),
                nullptr,
                WINHTTP_NO_REFERER,
                WINHTTP_DEFAULT_ACCEPT_TYPES,
                parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
        }

        if (request &&
            WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(request, nullptr))
        {
            DWORD status = 0;
            DWORD status_size = sizeof(status);
            WinHttpQueryHeaders(
                request,
                WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &status,
                &status_size,
                WINHTTP_NO_HEADER_INDEX);

            if (status == 301 || status == 302 || status == 307 || status == 308)
            {
                wchar_t location[2048]{};
                DWORD location_size = sizeof(location);
                if (WinHttpQueryHeaders(
                        request,
                        WINHTTP_QUERY_LOCATION,
                        WINHTTP_HEADER_NAME_BY_INDEX,
                        location,
                        &location_size,
                        WINHTTP_NO_HEADER_INDEX))
                {
                    WinHttpCloseHandle(request);
                    WinHttpCloseHandle(connection);
                    WinHttpCloseHandle(session);
                    return fetch_url(location, redirects + 1);
                }
            }

            DWORD available = 0;
            while (status == 200 && WinHttpQueryDataAvailable(request, &available) && available)
            {
                if (available > 4u * 1024u * 1024u - data.size()) { data.clear(); break; }
                std::vector<unsigned char> chunk(available);
                DWORD read = 0;
                if (!WinHttpReadData(request, chunk.data(), available, &read) || read == 0)
                    break;
                data.insert(data.end(), chunk.begin(), chunk.begin() + read);
            }
        }

        if (request)
            WinHttpCloseHandle(request);
        if (connection)
            WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return data;
    }

    bool read_connected_user(std::uint64_t client_id, std::string& user_id, std::string& avatar_hash, std::string& display_name)
    {
        HANDLE pipe = INVALID_HANDLE_VALUE;
        for (int index = 0; index < 10; ++index)
        {
            wchar_t name[64]{};
            swprintf_s(name, L"\\\\.\\pipe\\discord-ipc-%d", index);
            pipe = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (pipe != INVALID_HANDLE_VALUE)
                break;
        }

        if (pipe == INVALID_HANDLE_VALUE)
            return false;

        COMMTIMEOUTS timeouts{};
        timeouts.ReadTotalTimeoutConstant = 2000;
        SetCommTimeouts(pipe, &timeouts);

        const std::string hello = "{\"v\":1,\"client_id\":\"" + std::to_string(client_id) + "\"}";
        struct FrameHeader
        {
            std::uint32_t opcode;
            std::uint32_t length;
        };

        FrameHeader header{ 0, static_cast<std::uint32_t>(hello.size()) };
        DWORD written = 0;
        const bool sent =
            WriteFile(pipe, &header, sizeof(header), &written, nullptr) && written == sizeof(header) &&
            WriteFile(pipe, hello.data(), header.length, &written, nullptr) && written == header.length;

        if (!sent)
        {
            CloseHandle(pipe);
            return false;
        }

        bool found = false;
        for (int frame = 0; frame < 6 && !found; ++frame)
        {
            FrameHeader incoming{};
            if (!read_exact(pipe, &incoming, sizeof(incoming)) || incoming.length > (1u << 20))
                break;

            std::string json(incoming.length, '\0');
            if (!read_exact(pipe, json.data(), incoming.length))
                break;

            if (incoming.opcode == 3)
            {
                FrameHeader pong{ 4, incoming.length };
                WriteFile(pipe, &pong, sizeof(pong), &written, nullptr);
                WriteFile(pipe, json.data(), incoming.length, &written, nullptr);
                continue;
            }

            const std::size_t user_at = json.find("\"user\"");
            if (user_at == std::string::npos)
                continue;

            user_id = json_string_after(json, "\"id\"", user_at);
            avatar_hash = json_string_after(json, "\"avatar\"", user_at);

            const std::string global_name = json_string_after(json, "\"global_name\"", user_at);
            const std::string name = json_string_after(json, "\"username\"", user_at);
            display_name = !global_name.empty() ? global_name : name;
            found = !user_id.empty();
        }

        CloseHandle(pipe);
        return found;
    }

    void fetch_connected_avatar()
    {
        std::vector<unsigned char> downloaded;
        std::string user_id;
        std::string avatar_hash;
        std::string display_name;

        if (read_connected_user(default_application_id, user_id, avatar_hash, display_name))
        {
            std::string url;
            if (avatar_hash.empty())
            {
                const unsigned long long id_value = std::strtoull(user_id.c_str(), nullptr, 10);
                url = "https://cdn.discordapp.com/embed/avatars/" + std::to_string((id_value >> 22) % 6) + ".png";
            }
            else
            {
                url = "https://cdn.discordapp.com/avatars/" + user_id + "/" + avatar_hash + ".png?size=128";
            }

            bool needs_image;
            {
                std::lock_guard lock(bytes_mutex);
                if (!display_name.empty()) username = display_name;
                needs_image = avatar_url != url;
            }
            if (needs_image) downloaded = fetch_url(widen(url));

            std::lock_guard lock(bytes_mutex);
            if (!display_name.empty())
                username = display_name;
            if (!downloaded.empty()) {
                avatar_url = url;
                image_bytes = std::move(downloaded);
            }
            ready = true;
            return;
        }

        std::lock_guard lock(bytes_mutex);
        ready = true;
    }
}

// Called on the render thread; IPC and HTTP stay on a single background worker.
void discord_start()
{
    const auto now = std::chrono::steady_clock::now();
    if (worker.valid()) {
        if (worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        try { worker.get(); } catch (...) { /* Keep the last valid profile. */ }
    }
    if (now < next_refresh) return;
    next_refresh = now + std::chrono::seconds(30);
    worker = std::async(std::launch::async, fetch_connected_avatar);
}

void discord_stop()
{
    if (worker.valid()) {
        try { worker.get(); } catch (...) {}
    }
}
bool discord_ready()
{
    std::lock_guard lock(bytes_mutex);
    return ready;
}

std::string discord_username()
{
    std::lock_guard lock(bytes_mutex);
    return username;
}

std::vector<unsigned char> discord_take_image()
{
    std::lock_guard lock(bytes_mutex);
    if (!ready || image_bytes.empty())
        return {};

    std::vector<unsigned char> bytes;
    bytes.swap(image_bytes);
    return bytes;
}
