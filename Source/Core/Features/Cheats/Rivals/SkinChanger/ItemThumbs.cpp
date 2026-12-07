#include "ItemThumbs.h"
#include "ModulePaths.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

#include "stb_image.h"

#include "Compat/DebugConsole.h"

#pragma comment(lib, "winhttp.lib")

namespace itemthumbs
{
	namespace
	{
		enum class State { None, Queued, Ready, Failed };
		struct Thumb { State state = State::None; ID3D11ShaderResourceView* view = nullptr; ULONGLONG retry_at = 0; };

		std::mutex g_mx;
		std::condition_variable g_cv;
		ID3D11Device* g_device = nullptr;
		std::unordered_map<std::string, std::string> g_ids;   // name -> asset id
		std::unordered_map<std::string, Thumb> g_thumbs;      // asset id -> thumb
		std::deque<std::string> g_queue;                      // asset ids
		std::atomic<bool> g_quit{ false };
		bool g_started = false;

		std::string http_get(const std::wstring& host, const std::wstring& path)
		{
			std::string out;
			HINTERNET session = WinHttpOpen(L"kerosene/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
			if (!session) return out;
			WinHttpSetTimeouts(session, 5000, 5000, 8000, 8000);
			HINTERNET connect = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
			HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
				WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
			if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
				&& WinHttpReceiveResponse(request, nullptr))
			{
				DWORD status = 0, len = sizeof status;
				WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &len, nullptr);
				for (;;)
				{
					DWORD avail = 0;
					if (!WinHttpQueryDataAvailable(request, &avail) || !avail || out.size() + avail > (4u << 20)) break;
					const std::size_t old = out.size();
					out.resize(old + avail);
					DWORD read = 0;
					if (!WinHttpReadData(request, &out[old], avail, &read)) { out.resize(old); break; }
					out.resize(old + read);
					if (!read) break;
				}
				if (status != 200) out.clear();
			}
			if (request) WinHttpCloseHandle(request);
			if (connect) WinHttpCloseHandle(connect);
			WinHttpCloseHandle(session);
			return out;
		}

		std::filesystem::path cache_dir()
		{
			const std::string dir = rivals_skin_paths::ThumbsDir();
			if (dir.empty())
				return {};
			std::filesystem::path p = dir;
			std::error_code ec;
			std::filesystem::create_directories(p, ec);
			return p;
		}

		ID3D11ShaderResourceView* make_texture(const std::string& png)
		{
			int w = 0, h = 0, ch = 0;
			unsigned char* px = stbi_load_from_memory((const unsigned char*)png.data(), (int)png.size(), &w, &h, &ch, 4);
			if (!px || w <= 0 || h <= 0 || w > 1024 || h > 1024) { if (px) stbi_image_free(px); return nullptr; }
			ID3D11Device* dev = nullptr;
			{
				std::lock_guard<std::mutex> lk(g_mx);
				dev = g_device;
				if (dev) dev->AddRef();
			}
			ID3D11ShaderResourceView* view = nullptr;
			if (dev)
			{
				D3D11_TEXTURE2D_DESC d{};
				d.Width = (UINT)w; d.Height = (UINT)h; d.MipLevels = 1; d.ArraySize = 1;
				d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
				d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				D3D11_SUBRESOURCE_DATA s{ px, (UINT)w * 4, 0 };
				ID3D11Texture2D* tex = nullptr;
				if (SUCCEEDED(dev->CreateTexture2D(&d, &s, &tex)) && tex)
				{
					if (FAILED(dev->CreateShaderResourceView(tex, nullptr, &view))) view = nullptr;
					tex->Release();
				}
				dev->Release();
			}
			stbi_image_free(px);
			return view;
		}

		void finish(const std::string& id, ID3D11ShaderResourceView* view, bool retry)
		{
			std::lock_guard<std::mutex> lk(g_mx);
			Thumb& t = g_thumbs[id];
			if (view) { if (t.view) t.view->Release(); t.view = view; t.state = State::Ready; return; }
			// Pending on Roblox's side: ask again later; anything else is final
			// for this run (the card keeps its monogram).
			t.state = retry ? State::None : State::Failed;
			t.retry_at = GetTickCount64() + (retry ? 5000 : 0);
		}

		bool read_file(const std::filesystem::path& p, std::string& out)
		{
			std::ifstream f(p, std::ios::binary);
			if (!f) return false;
			out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
			return !out.empty();
		}

		// One batch: cached files first, then one thumbnail request for the
		// rest and one download per image.
		void run_batch(std::vector<std::string> ids)
		{
			const auto dir = cache_dir();
			std::vector<std::string> missing;
			for (const auto& id : ids)
			{
				std::string png;
				if (!dir.empty() && read_file(dir / (id + ".png"), png)) finish(id, make_texture(png), false);
				else missing.push_back(id);
			}
			if (missing.empty()) return;

			std::wstring path = L"/v1/assets?assetIds=";
			for (std::size_t i = 0; i < missing.size(); ++i)
				path += (i ? L"," : L"") + std::wstring(missing[i].begin(), missing[i].end());
			path += L"&returnPolicy=PlaceHolder&size=150x150&format=Png&isCircular=false";
			const std::string json = http_get(L"thumbnails.roblox.com", path);
			if (json.empty())
			{
				debug::log("thumbs", "thumbnail request for %zu ids returned nothing; retrying later", missing.size());
				for (const auto& id : missing) finish(id, nullptr, true);
				return;
			}
			for (const auto& id : missing)
			{
				const std::size_t at = json.find("\"targetId\":" + id + ",");
				if (at == std::string::npos) { finish(id, nullptr, false); continue; }
				const std::size_t next = json.find("\"targetId\":", at + 11);
				const std::string obj = json.substr(at, next == std::string::npos ? std::string::npos : next - at);
				if (obj.find("\"state\":\"Completed\"") == std::string::npos)
				{
					finish(id, nullptr, obj.find("\"state\":\"Pending\"") != std::string::npos);
					continue;
				}
				std::size_t u = obj.find("\"imageUrl\":\"");
				if (u == std::string::npos) { finish(id, nullptr, false); continue; }
				u += 12;
				std::string url = obj.substr(u, obj.find('"', u) - u);
				for (std::size_t p = url.find("\\u0026"); p != std::string::npos; p = url.find("\\u0026", p)) url.replace(p, 6, "&");
				if (url.rfind("https://", 0) != 0) { finish(id, nullptr, false); continue; }
				const std::string rest = url.substr(8);
				const std::size_t slash = rest.find('/');
				const std::string host = rest.substr(0, slash), file = slash == std::string::npos ? "/" : rest.substr(slash);
				const std::string png = http_get(std::wstring(host.begin(), host.end()), std::wstring(file.begin(), file.end()));
				ID3D11ShaderResourceView* view = png.empty() ? nullptr : make_texture(png);
				if (view && !dir.empty())
				{
					std::ofstream f(dir / (id + ".png"), std::ios::binary);
					f.write(png.data(), (std::streamsize)png.size());
				}
				finish(id, view, false);
			}
		}

		void worker()
		{
			while (!g_quit)
			{
				std::vector<std::string> batch;
				{
					std::unique_lock<std::mutex> lk(g_mx);
					g_cv.wait_for(lk, std::chrono::seconds(1), [] { return g_quit || !g_queue.empty(); });
					while (!g_queue.empty() && batch.size() < 40) { batch.push_back(g_queue.front()); g_queue.pop_front(); }
				}
				if (g_quit) break;
				if (batch.empty()) continue;
				run_batch(std::move(batch));
				// At most one thumbnail request a second.
				std::this_thread::sleep_for(std::chrono::milliseconds(1000));
			}
		}
	}

	namespace
	{
		// The name -> id map is kept in thumbs\index.tsv so the cards have
		// their pictures from start-up, before (or without) a read of the
		// game's catalogue - in the lobby the definitions may not be found.
		std::filesystem::path index_path()
		{
			const auto dir = cache_dir();
			return dir.empty() ? std::filesystem::path{} : dir / "index.tsv";
		}

		void load_index()
		{
			const auto p = index_path();
			if (p.empty()) return;
			std::ifstream f(p);
			std::string line;
			std::size_t n = 0;
			while (std::getline(f, line))
			{
				const std::size_t tab = line.find('\t');
				if (tab == std::string::npos || tab == 0 || tab + 1 >= line.size()) continue;
				const std::string id = line.substr(tab + 1);
				if (id.find_first_not_of("0123456789") != std::string::npos) continue;
				g_ids.emplace(line.substr(0, tab), id);   // live reads replace these later
				++n;
			}
			if (n) debug::log("thumbs", "loaded %zu cached icon ids", n);
		}

		void save_index_locked()
		{
			const auto p = index_path();
			if (p.empty()) return;
			const auto tmp = p.string() + ".tmp";
			{
				std::ofstream f(tmp, std::ios::trunc);
				if (!f) return;
				for (const auto& kv : g_ids)
					if (kv.first.find_first_of("\t\r\n") == std::string::npos)
						f << kv.first << '\t' << kv.second << '\n';
			}
			std::error_code ec;
			std::filesystem::rename(tmp, p, ec);
		}
	}

	void init(ID3D11Device* device)
	{
		std::lock_guard<std::mutex> lk(g_mx);
		g_device = device;
		static bool loaded = false;
		if (!loaded) { loaded = true; load_index(); }
	}

	void shutdown()
	{
		g_quit = true;
		g_cv.notify_all();
		std::lock_guard<std::mutex> lk(g_mx);
		for (auto& kv : g_thumbs) if (kv.second.view) { kv.second.view->Release(); kv.second.view = nullptr; }
		g_thumbs.clear();
		g_queue.clear();
		g_device = nullptr;
	}

	void set_ids(std::unordered_map<std::string, std::string> ids)
	{
		std::lock_guard<std::mutex> lk(g_mx);
		bool changed = false;
		for (auto& kv : ids)
		{
			auto it = g_ids.find(kv.first);
			if (it != g_ids.end() && it->second == kv.second) continue;
			g_ids[kv.first] = std::move(kv.second);
			changed = true;
		}
		if (changed) save_index_locked();
	}

	bool has_ids()
	{
		std::lock_guard<std::mutex> lk(g_mx);
		return !g_ids.empty();
	}

	ImTextureID get(const std::string& name)
	{
		std::lock_guard<std::mutex> lk(g_mx);
		if (!g_device || g_quit) return nullptr;
		auto it = g_ids.find(name);
		if (it == g_ids.end()) return nullptr;
		Thumb& t = g_thumbs[it->second];
		if (t.state == State::Ready) return (ImTextureID)t.view;
		if (t.state == State::None && GetTickCount64() >= t.retry_at)
		{
			t.state = State::Queued;
			g_queue.push_back(it->second);
			if (!g_started)
			{
				g_started = true;
				std::thread(worker).detach();
			}
			g_cv.notify_one();
		}
		return nullptr;
	}
}
