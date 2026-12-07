#include "mesh_fetch.h"
#include "gzip_inflate.h"
#include "mesh_cache.h"
#include "mesh_file.h"
#include "Core/WebAuth/skStr.h"

#include "compat/memory.h"
#include "compat/logging.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#define NOMINMAX
#include <windows.h>
#include <winhttp.h>

#pragma comment(lib, "winhttp.lib")

namespace cheat {
namespace mesh_fetch {

namespace {

std::mutex g_cookie_mutex;
std::string g_cookie;
std::mutex g_queue_mutex;
std::queue<std::string> g_queue;
std::unordered_set<std::string> g_pending;
std::atomic<bool> g_running{ false };

auto to_wide(const std::string& s) -> std::wstring {
	if (s.empty()) return {};
	int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
	if (n <= 0) return {};
	std::wstring w(static_cast<std::size_t>(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
	return w;
}

auto cookie_header_value() -> std::string {
	std::lock_guard<std::mutex> lk(g_cookie_mutex);
	if (g_cookie.empty()) return {};
	std::string c = g_cookie;
	while (!c.empty() && (c.back() == '\r' || c.back() == '\n' || c.back() == ' ' || c.back() == ';'))
		c.pop_back();
	std::size_t start = 0;
	while (start < c.size() && (c[start] == ' ' || c[start] == '\t')) ++start;
	c = c.substr(start);
	const std::string marker = XS(".ROBLOSECURITY");
	const std::string prefix = XS(".ROBLOSECURITY=");
	if (c.find(marker) == std::string::npos)
		c = prefix + c;
	return c;
}

auto split_url(const std::string& url, std::wstring& host, std::wstring& path) -> bool {
	std::size_t proto = url.find("://");
	if (proto == std::string::npos) return false;
	std::string rest = url.substr(proto + 3);
	std::size_t slash = rest.find('/');
	if (slash == std::string::npos) return false;
	host = to_wide(rest.substr(0, slash));
	path = to_wide(rest.substr(slash));
	return !host.empty() && !path.empty();
}

auto http_get(const std::wstring& host, const std::wstring& path,
              std::vector<std::uint8_t>& out, int* status_out) -> bool {
	out.clear();
	HINTERNET session = WinHttpOpen(XSWL(L"Roblox/WinInet").c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
		WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (!session) return false;

	DWORD timeout = 15000;
	WinHttpSetOption(session, WINHTTP_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
	WinHttpSetOption(session, WINHTTP_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
	WinHttpSetOption(session, WINHTTP_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));

	HINTERNET connect = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
	if (!connect) { WinHttpCloseHandle(session); return false; }

	HINTERNET request = WinHttpOpenRequest(connect, XSWL(L"GET").c_str(), path.c_str(), nullptr,
		WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
	if (!request) {
		WinHttpCloseHandle(connect);
		WinHttpCloseHandle(session);
		return false;
	}

	DWORD decompression = WINHTTP_DECOMPRESSION_FLAG_GZIP | WINHTTP_DECOMPRESSION_FLAG_DEFLATE;
	WinHttpSetOption(request, WINHTTP_OPTION_DECOMPRESSION, &decompression, sizeof(decompression));

	std::wstring headers = XSWL(L"Accept: */*\r\nAccept-Encoding: gzip, deflate\r\nReferer: https://www.roblox.com/\r\n");
	std::string cookie = cookie_header_value();
	if (!cookie.empty())
	{
		headers += XSWL(L"Cookie: ");
		headers += to_wide(cookie);
		headers += XSWL(L"\r\n");
	}
	WinHttpAddRequestHeaders(request, headers.c_str(), static_cast<DWORD>(headers.size()),
		WINHTTP_ADDREQ_FLAG_ADD);

	bool ok = false;
	if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
	    WinHttpReceiveResponse(request, nullptr)) {
		DWORD status = 0;
		DWORD status_len = sizeof(status);
		WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
			nullptr, &status, &status_len, nullptr);
		if (status_out) *status_out = static_cast<int>(status);
		if (status == 200) {
			DWORD avail = 0;
			while (WinHttpQueryDataAvailable(request, &avail) && avail) {
				std::size_t old = out.size();
				out.resize(old + avail);
				DWORD read_bytes = 0;
				if (!WinHttpReadData(request, out.data() + old, avail, &read_bytes)) {
					out.resize(old);
					break;
				}
				if (read_bytes < avail) out.resize(old + read_bytes);
			}
			ok = !out.empty();
		}
	}

	WinHttpCloseHandle(request);
	WinHttpCloseHandle(connect);
	WinHttpCloseHandle(session);
	return ok;
}

auto extract_json_string(const std::string& json, const char* key) -> std::string {
	std::string search = std::string("\"") + key + "\"";
	std::size_t pos = json.find(search);
	if (pos == std::string::npos) return {};
	pos = json.find(':', pos);
	if (pos == std::string::npos) return {};
	pos = json.find('"', pos);
	if (pos == std::string::npos) return {};
	std::size_t start = pos + 1;
	std::size_t end = json.find('"', start);
	if (end == std::string::npos) return {};
	return json.substr(start, end - start);
}

auto parse_asset_id_from_url(const std::string& url) -> std::uint64_t {
	if (url.empty()) return 0;
	auto parse_at = [&](std::size_t off) -> std::uint64_t {
		if (off >= url.size() || url[off] < '0' || url[off] > '9') return 0;
		return std::strtoull(url.c_str() + off, nullptr, 10);
	};
	for (std::size_t i = 0; i + 3 <= url.size(); ++i) {
		if ((url[i] == '?' || url[i] == '&') &&
		    url[i + 1] == 'i' && url[i + 2] == 'd' && url[i + 3] == '=') {
			std::uint64_t id = parse_at(i + 4);
			if (id) return id;
		}
	}
	if (url.size() >= 3 && url[0] == 'i' && url[1] == 'd' && url[2] == '=') {
		std::uint64_t id = parse_at(3);
		if (id) return id;
	}
	std::size_t scheme = url.find("://");
	if (scheme != std::string::npos) {
		std::uint64_t id = parse_at(scheme + 3);
		if (id) return id;
	}
	return 0;
}

auto is_mesh_uri(const std::string& s) -> bool {
	if (s.size() < 5 || s.size() > 512) return false;
	if (s.rfind(XS("rbxassetid://").c_str(), 0) == 0) return true;
	if (s.rfind(XS("rbxasset://").c_str(), 0) == 0) return true;
	if (s.rfind(XS("http://").c_str(), 0) == 0 || s.rfind(XS("https://").c_str(), 0) == 0) return true;
	if (s.rfind(XS("www.roblox.com").c_str(), 0) == 0) return true;
	for (char c : s) {
		if (c < '0' || c > '9') return false;
	}
	return s.size() >= 5 && s.size() <= 18;
}

auto maybe_gunzip(std::vector<std::uint8_t>& data) -> void {
	if (!gzip_inflate::is_gzip(data)) return;
	std::vector<std::uint8_t> out;
	if (gzip_inflate::decompress(data, out) && !out.empty())
		data = std::move(out);
}

auto roblox_install_dir() -> std::wstring {
	HANDLE h = memory->get_process_handle();
	if (!h) return {};
	wchar_t exe_path[MAX_PATH] = {};
	DWORD len = MAX_PATH;
	if (!QueryFullProcessImageNameW(h, 0, exe_path, &len)) return {};
	std::wstring p(exe_path, len);
	auto slash = p.find_last_of(L"\\/");
	if (slash == std::wstring::npos) return {};
	return p.substr(0, slash);
}

auto load_builtin_mesh_file(const std::string& rbxasset_uri, std::vector<std::uint8_t>& out) -> bool {
	out.clear();
	if (rbxasset_uri.rfind(XS("rbxasset://").c_str(), 0) != 0) return false;
	std::string rel = rbxasset_uri.substr(11);
	if (rel.empty()) return false;
	for (char& c : rel)
		if (c == '/') c = '\\';

	auto dir = roblox_install_dir();
	if (dir.empty()) return false;

	std::wstring path = dir + XSWL(L"\\content\\").c_str() + std::wstring(rel.begin(), rel.end());
	HANDLE fh = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (fh == INVALID_HANDLE_VALUE) return false;

	DWORD size = GetFileSize(fh, nullptr);
	if (size == INVALID_FILE_SIZE || size == 0 || size > 64 * 1024 * 1024) {
		CloseHandle(fh);
		return false;
	}

	out.resize(size);
	DWORD read_bytes = 0;
	BOOL ok = ReadFile(fh, out.data(), size, &read_bytes, nullptr);
	CloseHandle(fh);
	if (!ok || read_bytes != size) {
		out.clear();
		return false;
	}
	return out.size() >= 8 && std::memcmp(out.data(), XS("version ").c_str(), 8) == 0;
}

auto download_mesh_bytes(std::uint64_t asset_id, std::vector<std::uint8_t>& out,
                         int* status_out, int depth = 0) -> bool {
	if (!asset_id || depth > 2) return false;
	std::vector<std::uint8_t> api_response;
	int status = 0;
	std::wstring path = XSWL(L"/v1/asset/?id=") + std::to_wstring(asset_id);
	bool ok = http_get(XSWL(L"assetdelivery.roblox.com").c_str(), path, api_response, &status);
	if (!ok) {
		path = XSWL(L"/v2/asset/?id=").c_str() + std::to_wstring(asset_id);
		ok = http_get(XSWL(L"assetdelivery.roblox.com").c_str(), path, api_response, &status);
	}
	if (status_out) *status_out = status;
	if (!ok) return false;

	if (api_response.size() >= 8 &&
	    std::memcmp(api_response.data(), XS("version ").c_str(), 8) == 0) {
		out = std::move(api_response);
		return true;
	}

	std::string response(reinterpret_cast<const char*>(api_response.data()), api_response.size());
	std::uint64_t nested = parse_asset_id_from_url(response);
	if (nested && nested != asset_id)
		return download_mesh_bytes(nested, out, status_out, depth + 1);

	std::string location = extract_json_string(response, XS("location").c_str());
	if (location.empty()) location = extract_json_string(response, XS("url").c_str());
	if (location.empty()) {
		std::size_t http = response.find(XS("http").c_str());
		if (http != std::string::npos) {
			std::size_t end = response.find('"', http);
			if (end != std::string::npos)
				location = response.substr(http, end - http);
		}
	}
	if (location.empty()) return false;

	std::wstring host, loc_path;
	if (!split_url(location, host, loc_path)) return false;
	ok = http_get(host, loc_path, out, &status);
	if (status_out) *status_out = status;
	if (!ok) return false;

	if (out.size() >= 8 &&
	    (std::memcmp(out.data(), XS("version ").c_str(), 8) == 0 || gzip_inflate::is_gzip(out)))
		return true;

	nested = parse_asset_id_from_url(
		std::string(reinterpret_cast<const char*>(out.data()), out.size()));
	if (nested && nested != asset_id)
		return download_mesh_bytes(nested, out, status_out, depth + 1);
	return false;
}

void worker_loop() {
	while (g_running.load()) {
		std::string id;
		{
			std::unique_lock<std::mutex> lk(g_queue_mutex);
			if (g_queue.empty()) {
				lk.unlock();
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
				continue;
			}
			id = g_queue.front();
			g_queue.pop();
		}

		std::uint64_t asset_id = parse_asset_id_from_url(id);
		if (!asset_id && id.rfind(XS("rbxasset://").c_str(), 0) != 0) {
			std::lock_guard<std::mutex> lk(g_queue_mutex);
			g_pending.erase(id);
			continue;
		}

		if (!asset_id && id.rfind(XS("rbxasset://").c_str(), 0) == 0) {
			std::vector<std::uint8_t> bytes;
			if (!load_builtin_mesh_file(id, bytes)) {
				std::lock_guard<std::mutex> lk(g_queue_mutex);
				g_pending.erase(id);
				continue;
			}
			cached_mesh mesh;
			if (!mesh_file::parse(bytes, mesh)) {
				std::lock_guard<std::mutex> lk(g_queue_mutex);
				g_pending.erase(id);
				continue;
			}
			mesh.asset_id = id;
			auto shared = std::make_shared<cached_mesh>(std::move(mesh));
			mesh_cache::get().insert(id, shared);
			std::lock_guard<std::mutex> lk(g_queue_mutex);
			g_pending.erase(id);
			continue;
		}

		std::vector<std::uint8_t> bytes;
		int status = 0;
		bool ok = false;
		if (asset_id)
			ok = download_mesh_bytes(asset_id, bytes, &status);

		if (!ok) {
			std::lock_guard<std::mutex> lk(g_queue_mutex);
			g_pending.erase(id);
			continue;
		}

		maybe_gunzip(bytes);

		cached_mesh mesh;
		ok = mesh_file::parse(bytes, mesh);
		if (!ok) {
			std::lock_guard<std::mutex> lk(g_queue_mutex);
			g_pending.erase(id);
			continue;
		}

		mesh.asset_id = asset_id ? std::to_string(asset_id) : id;
		auto shared = std::make_shared<cached_mesh>(std::move(mesh));
		mesh_cache::get().insert(id, shared);

		{
			std::lock_guard<std::mutex> lk(g_queue_mutex);
			g_pending.erase(id);
		}
	}
}

} // anonymous namespace

bool fetch_and_cache(const std::string& mesh_id) {
	if (mesh_id.empty() || !is_mesh_uri(mesh_id)) return false;

	std::string key = mesh_id;
	if (key.rfind(XS("rbxassetid://").c_str(), 0) == 0)
		key = key.substr(13);
	if (key.empty()) return false;

	{
		std::lock_guard<std::mutex> lk(g_queue_mutex);
		if (g_pending.count(key)) return false;
		g_pending.insert(key);
		g_queue.push(key);
	}

	bool expected = false;
	if (g_running.compare_exchange_strong(expected, true)) {
		std::thread([] { worker_loop(); g_running.store(false); }).detach();
	}
	return true;
}

void set_cookie(const std::string& cookie) {
	std::lock_guard<std::mutex> lk(g_cookie_mutex);
	g_cookie = cookie;
}

std::string get_cookie() {
	std::lock_guard<std::mutex> lk(g_cookie_mutex);
	return g_cookie;
}

} // namespace mesh_fetch
} // namespace cheat
