#include "main_api.hpp"
#include "stb/stb_image.h"
#include <Windows.h>
#include <WinHttp.h>
#include <chrono>
#include <algorithm>
#include <thread>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <cctype>

#pragma comment(lib, "winhttp.lib")

namespace {

std::wstring Utf8ToWideHttpx(const std::string& s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), out.data(), n);
    return out;
}

bool ParseHostPathx(const std::string& url, std::wstring& host, std::wstring& path)
{
    const std::string prefix = "https://";
    if (url.rfind(prefix, 0) != 0)
        return false;
    const size_t slash = url.find('/', prefix.size());
    if (slash == std::string::npos)
        return false;
    host = Utf8ToWideHttpx(url.substr(prefix.size(), slash - prefix.size()));
    path = Utf8ToWideHttpx(url.substr(slash));
    return !host.empty() && !path.empty();
}

}

struct jval;
using jobj = std::vector<std::pair<std::string, jval>>;
using jarr = std::vector<jval>;

struct jval {
    enum class t { null, num, str, obj, arr } type = t::null;
    double num = 0.0;
    std::string str;
    jobj obj;
    jarr arr;

    const jval* get(const std::string& key) const {
        if (type != t::obj) return nullptr;
        for (const auto& kv : obj)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    template <typename T>
    bool as_num(T& out) const {
        if (type != t::num) return false;
        out = static_cast<T>(num);
        return true;
    }
    bool as_str(std::string& out) const {
        if (type != t::str) return false;
        out = str;
        return true;
    }
};

namespace {

class jparse {
public:
    explicit jparse(const std::string& s) : s_(s), p_(0) {}
    bool run(jval& out) {
        skip_ws();
        return parse_value(out);
    }
private:
    const std::string& s_;
    size_t p_;

    void skip_ws() {
        while (p_ < s_.size() && (s_[p_] == ' ' || s_[p_] == '\t' || s_[p_] == '\n' || s_[p_] == '\r'))
            ++p_;
    }

    bool parse_value(jval& out) {
        skip_ws();
        if (p_ >= s_.size()) return false;
        const char c = s_[p_];
        if (c == '{') return parse_object(out);
        if (c == '[') return parse_array(out);
        if (c == '"') return parse_string(out);
        return parse_number(out);
    }

    bool parse_string(jval& out) {
        if (p_ >= s_.size() || s_[p_] != '"') return false;
        ++p_;
        std::string v;
        while (p_ < s_.size() && s_[p_] != '"') {
            if (s_[p_] == '\\' && p_ + 1 < s_.size()) {
                const char e = s_[p_ + 1];
                switch (e) {
                case 'n': v.push_back('\n'); break;
                case 't': v.push_back('\t'); break;
                case 'r': v.push_back('\r'); break;
                case '\\': v.push_back('\\'); break;
                case '"': v.push_back('"'); break;
                case '/': v.push_back('/'); break;
                case 'u': {
                    if (p_ + 6 > s_.size()) return false;
                    const char* hex = s_.c_str() + p_ + 2;
                    unsigned cp = 0;
                    for (int i = 0; i < 4; ++i) {
                        const char c = hex[i];
                        cp <<= 4;
                        if (c >= '0' && c <= '9') cp |= (unsigned)(c - '0');
                        else if (c >= 'a' && c <= 'f') cp |= (unsigned)(c - 'a' + 10);
                        else if (c >= 'A' && c <= 'F') cp |= (unsigned)(c - 'A' + 10);
                        else return false;
                    }
                    char buf[4];
                    int n = 0;
                    if (cp < 0x80) buf[n++] = (char)cp;
                    else if (cp < 0x800) { buf[n++] = (char)(0xC0 | (cp >> 6)); buf[n++] = (char)(0x80 | (cp & 0x3F)); }
                    else if (cp < 0x10000) { buf[n++] = (char)(0xE0 | (cp >> 12)); buf[n++] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[n++] = (char)(0x80 | (cp & 0x3F)); }
                    else { buf[n++] = (char)(0xF0 | (cp >> 18)); buf[n++] = (char)(0x80 | ((cp >> 12) & 0x3F)); buf[n++] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[n++] = (char)(0x80 | (cp & 0x3F)); }
                    v.append(buf, n);
                    p_ += 5;
                    continue;
                }
                default: return false;
                }
                p_ += 2;
                continue;
            }
            v.push_back(s_[p_]);
            ++p_;
        }
        if (p_ >= s_.size()) return false;
        ++p_;
        out.type = jval::t::str;
        out.str = std::move(v);
        return true;
    }

    bool parse_number(jval& out) {
        size_t start = p_;
        if (p_ < s_.size() && (s_[p_] == '-' || s_[p_] == '+')) ++p_;
        while (p_ < s_.size() && (std::isdigit((unsigned char)s_[p_]))) ++p_;
        if (p_ < s_.size() && s_[p_] == '.') {
            ++p_;
            while (p_ < s_.size() && std::isdigit((unsigned char)s_[p_])) ++p_;
        }
        if (p_ < s_.size() && (s_[p_] == 'e' || s_[p_] == 'E')) {
            ++p_;
            if (p_ < s_.size() && (s_[p_] == '-' || s_[p_] == '+')) ++p_;
            while (p_ < s_.size() && std::isdigit((unsigned char)s_[p_])) ++p_;
        }
        if (p_ == start) return false;
        out.type = jval::t::num;
        out.num = std::strtod(s_.c_str() + start, nullptr);
        return true;
    }

    bool parse_object(jval& out) {
        if (p_ >= s_.size() || s_[p_] != '{') return false;
        ++p_;
        out.type = jval::t::obj;
        skip_ws();
        if (p_ < s_.size() && s_[p_] == '}') { ++p_; return true; }
        for (;;) {
            skip_ws();
            jval key;
            if (!parse_string(key)) return false;
            skip_ws();
            if (p_ >= s_.size() || s_[p_] != ':') return false;
            ++p_;
            jval val;
            if (!parse_value(val)) return false;
            out.obj.emplace_back(std::move(key.str), std::move(val));
            skip_ws();
            if (p_ >= s_.size()) return false;
            if (s_[p_] == ',') { ++p_; continue; }
            if (s_[p_] == '}') { ++p_; return true; }
            return false;
        }
    }

    bool parse_array(jval& out) {
        if (p_ >= s_.size() || s_[p_] != '[') return false;
        ++p_;
        out.type = jval::t::arr;
        skip_ws();
        if (p_ < s_.size() && s_[p_] == ']') { ++p_; return true; }
        for (;;) {
            jval val;
            if (!parse_value(val)) return false;
            out.arr.push_back(std::move(val));
            skip_ws();
            if (p_ >= s_.size()) return false;
            if (s_[p_] == ',') { ++p_; continue; }
            if (s_[p_] == ']') { ++p_; return true; }
            return false;
        }
    }
};

bool parse_json(const std::string& s, jval& out)
{
    if (s.empty() || s[0] != '{')
        return false;
    jparse p(s);
    return p.run(out);
}

}

c_avatar_3d_api::~c_avatar_3d_api() {
    if (running_.load()) {
        running_.store(false);
        queue_cv_.notify_all();
        if (worker_.joinable()) {
            worker_.join();
        }
    }
}

void c_avatar_3d_api::initialize() {
    if (running_.load()) return;
    running_.store(true);
    worker_ = std::thread(&c_avatar_3d_api::worker_thread, this);

    c_texture_cache::get().initialize();

}

void c_avatar_3d_api::set_relay(const std::string& base_url, const std::string& token) {
    std::lock_guard<std::mutex> lock(relay_mutex_);
    relay_base_ = base_url;
    relay_token_ = token;
}

std::string c_avatar_3d_api::relay_url(const std::string& user_id) const {
    std::lock_guard<std::mutex> lock(relay_mutex_);
    if (relay_base_.empty() || relay_token_.empty())
        return {};
    std::string base = relay_base_;
    while (!base.empty() && base.back() == '/')
        base.pop_back();
    return base + "/avatar-3d?userId=" + user_id + "&t=" + relay_token_;
}

std::string c_avatar_3d_api::get_cdn_url(const std::string& hash) {
    if (hash.length() < 38) return "";

    int i = 31;
    for (int t = 0; t < 38 && t < static_cast<int>(hash.length()); t++) {
        i ^= static_cast<unsigned char>(hash[t]);
    }

    return "https://t" + std::to_string(i % 8) + ".rbxcdn.com/" + hash;
}

std::vector<unsigned char> c_avatar_3d_api::http_get(const std::string& url) {
    std::vector<unsigned char> out;
    std::wstring whost, wpath;
    if (!ParseHostPathx(url, whost, wpath))
        return out;

    HINTERNET net = WinHttpOpen(L"Module/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    if (!net)
        return out;
    WinHttpSetTimeouts(net, 3000, 3000, 5000, 8000);
    HINTERNET con = WinHttpConnect(net, whost.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!con) {
        WinHttpCloseHandle(net);
        return out;
    }
    HINTERNET req = WinHttpOpenRequest(con, L"GET", wpath.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
    if (!req) {
        WinHttpCloseHandle(con);
        WinHttpCloseHandle(net);
        return out;
    }

    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    if (WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
        WinHttpReceiveResponse(req, nullptr)) {
        for (;;) {
            DWORD av = 0;
            if (!WinHttpQueryDataAvailable(req, &av) || !av)
                break;
            if (out.size() + av > 8 * 1024 * 1024) {
                out.clear();
                break;
            }
            const size_t off = out.size();
            out.resize(off + av);
            DWORD rd = 0;
            if (!WinHttpReadData(req, out.data() + off, av, &rd)) {
                out.clear();
                break;
            }
            out.resize(off + rd);
        }
    }

    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(net);
    return out;
}

bool c_avatar_3d_api::fetch_model_json(const std::string& url, std::string& json_out) {
    std::vector<unsigned char> data = http_get(url);
    if (data.empty())
        return false;

    std::string content(data.begin(), data.end());

    if (content.size() >= 2 &&
        static_cast<unsigned char>(content[0]) == 0x1F &&
        static_cast<unsigned char>(content[1]) == 0x8B) {
        int outlen = 0;
        char* decompressed = stbi_zlib_decode_malloc(content.data(), static_cast<int>(content.size()), &outlen);
        if (decompressed && outlen > 0) {
            content = std::string(decompressed, outlen);
            free(decompressed);
        } else {
            if (decompressed) {
                free(decompressed);
            }
            return false;
        }
    }

    if (content.empty() || content[0] != '{')
        return false;

    json_out = std::move(content);
    return true;
}

bool c_avatar_3d_api::fetch_api_data(const std::string& user_id, c_avatar_3d_data& data) {
    const std::string api_url = relay_url(user_id);
    if (api_url.empty())
        return false;
    std::vector<unsigned char> response = http_get(api_url);
    if (response.empty())
        return false;

    std::string json_str(response.begin(), response.end());
    if (json_str.empty())
        return false;

    jval json;
    if (!parse_json(json_str, json))
        return false;

    if (const jval* v = json.get("targetId")) {
        double d = 0.0;
        std::string s;
        if (v->as_num(d))
            data.target_id = std::to_string((long long)d);
        else if (v->as_str(s))
            data.target_id = s;
    }

    if (const jval* v = json.get("state"))
        v->as_str(data.state);
    if (const jval* v = json.get("imageUrl"))
        v->as_str(data.image_url);

    if (data.state != "Completed" || data.image_url.empty())
        return false;

    std::string base_url = data.image_url;
    size_t obj_pos = base_url.find("-Obj");
    if (obj_pos != std::string::npos) {
        base_url = base_url.substr(0, obj_pos);
    }

    std::string model_json_str;
    if (!fetch_model_json(data.image_url, model_json_str)) {
        if (!fetch_model_json(base_url, model_json_str)) {
            return false;
        }
    }

    jval model_json;
    if (!parse_json(model_json_str, model_json))
        return false;

    if (const jval* cam = model_json.get("camera")) {
        if (const jval* pos = cam->get("position")) {
            if (const jval* a = pos->get("x")) a->as_num(data.camera.position[0]);
            if (const jval* a = pos->get("y")) a->as_num(data.camera.position[1]);
            if (const jval* a = pos->get("z")) a->as_num(data.camera.position[2]);
        }
        if (const jval* dir = cam->get("direction")) {
            if (const jval* a = dir->get("x")) a->as_num(data.camera.direction[0]);
            if (const jval* a = dir->get("y")) a->as_num(data.camera.direction[1]);
            if (const jval* a = dir->get("z")) a->as_num(data.camera.direction[2]);
        }
        if (const jval* f = cam->get("fov")) f->as_num(data.camera.fov);
    }

    if (const jval* aabb = model_json.get("aabb")) {
        if (const jval* mn = aabb->get("min")) {
            if (const jval* a = mn->get("x")) a->as_num(data.aabb.min[0]);
            if (const jval* a = mn->get("y")) a->as_num(data.aabb.min[1]);
            if (const jval* a = mn->get("z")) a->as_num(data.aabb.min[2]);
        }
        if (const jval* mx = aabb->get("max")) {
            if (const jval* a = mx->get("x")) a->as_num(data.aabb.max[0]);
            if (const jval* a = mx->get("y")) a->as_num(data.aabb.max[1]);
            if (const jval* a = mx->get("z")) a->as_num(data.aabb.max[2]);
        }
    }

    if (const jval* v = model_json.get("mtl"))
        v->as_str(data.mtl_hash);
    if (const jval* v = model_json.get("obj"))
        v->as_str(data.obj_hash);

    if (const jval* tx = model_json.get("textures")) {
        if (tx->type == jval::t::arr) {
            data.texture_hashes.clear();
            for (const auto& item : tx->arr) {
                std::string s;
                if (item.as_str(s))
                    data.texture_hashes.push_back(s);
            }
        }
    }

    if (const jval* v = model_json.get("face"))
        v->as_str(data.face_texture_hash);
    else if (const jval* v = model_json.get("faceTexture"))
        v->as_str(data.face_texture_hash);
    else if (const jval* v = model_json.get("faceId"))
        v->as_str(data.face_texture_hash);

    if (data.mtl_hash.empty() || data.obj_hash.empty())
        return false;

    return true;
}

void c_avatar_3d_api::load_files(c_avatar_3d_data& data) {
    if (data.mtl_hash.empty() || data.obj_hash.empty()) {
        return;
    }

    data.mtl_data = http_get(get_cdn_url(data.mtl_hash));
    data.obj_data = http_get(get_cdn_url(data.obj_hash));

    data.texture_data.clear();
    data.texture_data.reserve(data.texture_hashes.size());
    for (const auto& hash : data.texture_hashes) {
        data.texture_data.push_back(http_get(get_cdn_url(hash)));
    }

    if (!data.face_texture_hash.empty()) {
        data.face_texture_data = http_get(get_cdn_url(data.face_texture_hash));
    }

    data.ready = !data.mtl_data.empty() && !data.obj_data.empty();
}

void c_avatar_3d_api::process_user(const std::string& user_id) {
    std::unordered_map<std::string, int> retry_counts;
    std::unordered_map<std::string, std::chrono::steady_clock::time_point> retry_times;

    while (running_.load()) {
        c_avatar_3d_data data;

        if (!fetch_api_data(user_id, data)) {
            int retry_count = retry_counts[user_id];
            auto now = std::chrono::steady_clock::now();

            if (retry_count < max_retries) {
                if (retry_times.find(user_id) == retry_times.end() ||
                    std::chrono::duration_cast<std::chrono::milliseconds>(now - retry_times[user_id]).count() >= retry_delay_ms) {
                    retry_counts[user_id]++;
                    retry_times[user_id] = now;
                    continue;
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    continue;
                }
            }

            {
                std::lock_guard<std::mutex> lock(cache_mutex_);
                auto it = cache_.find(user_id);
                if (it != cache_.end()) {
                    it->second.state = e_avatar_3d_load_state::failed;
                    it->second.last_update = std::chrono::steady_clock::now();
                }
            }
            return;
        }

        load_files(data);

        {
            std::lock_guard<std::mutex> lock(cache_mutex_);
            auto it = cache_.find(user_id);
            if (it != cache_.end()) {
                it->second.data = std::move(data);
                it->second.state = it->second.data.ready ? e_avatar_3d_load_state::loaded : e_avatar_3d_load_state::failed;
                it->second.last_update = std::chrono::steady_clock::now();
            }
        }

        return;
    }
}

void c_avatar_3d_api::worker_thread() {

    while (running_.load()) {
        std::string user_id;

        {
            std::unique_lock<std::mutex> lock(queue_mutex_);
            queue_cv_.wait(lock, [this] {
                return !queue_.empty() || !running_.load();
            });

            if (!running_.load() && queue_.empty()) {
                break;
            }

            if (!queue_.empty()) {
                user_id = std::move(queue_.front());
                queue_.pop();
            }
        }

        if (!user_id.empty()) {
            process_user(user_id);
        }
    }

}

c_avatar_3d_data* c_avatar_3d_api::request_data(const std::string& user_id) {
    if (user_id.empty()) return nullptr;

    {
        std::lock_guard<std::mutex> lock(cache_mutex_);
        auto it = cache_.find(user_id);
        if (it != cache_.end()) {
            if (it->second.state == e_avatar_3d_load_state::loaded) {
                return &it->second.data;
            }
            if (it->second.state == e_avatar_3d_load_state::loading) {
                return nullptr;
            }
            if (it->second.state == e_avatar_3d_load_state::failed) {
                auto now = std::chrono::steady_clock::now();
                if (now - it->second.last_update < std::chrono::seconds(failed_retry_cooldown_s)) {
                    return nullptr;
                }
                it->second.state = e_avatar_3d_load_state::loading;
                it->second.last_update = now;
            }
        } else {
            c_avatar_3d_cache_entry entry;
            entry.state = e_avatar_3d_load_state::loading;
            entry.last_update = std::chrono::steady_clock::now();
            cache_[user_id] = entry;
        }
    }

    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        bool already_queued = false;
        std::queue<std::string> temp = queue_;
        while (!temp.empty()) {
            if (temp.front() == user_id) {
                already_queued = true;
                break;
            }
            temp.pop();
        }

        if (!already_queued) {
            queue_.push(user_id);
        }
    }

    queue_cv_.notify_one();

    if (!running_.load()) {
        initialize();
    }

    return nullptr;
}

e_avatar_3d_load_state c_avatar_3d_api::get_state(const std::string& user_id) {
    if (user_id.empty()) return e_avatar_3d_load_state::not_loaded;

    std::lock_guard<std::mutex> lock(cache_mutex_);
    auto it = cache_.find(user_id);
    return (it != cache_.end()) ? it->second.state : e_avatar_3d_load_state::not_loaded;
}

void c_avatar_3d_api::clear_cache() {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    cache_.clear();
}

void c_avatar_3d_api::clear_user(const std::string& user_id) {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    cache_.erase(user_id);
    c_texture_cache::get().clear_user(user_id);

}

bool c_avatar_3d_api::parse_obj_model(const std::vector<unsigned char>& obj_data, c_obj_model& model) {
    return parse_obj(obj_data, model);
}

bool c_avatar_3d_api::parse_mtl_data(const std::vector<unsigned char>& mtl_data, c_obj_model& model, const std::vector<std::string>& texture_hashes) {
    return parse_mtl(mtl_data, model, texture_hashes);
}

void c_avatar_3d_api::request_texture_decode(const std::string& user_id, int texture_index, const std::vector<unsigned char>& data, bool high_priority) {
    c_texture_cache::get().request_texture(user_id, texture_index, data, high_priority);
}

void c_avatar_3d_api::request_face_texture_decode(const std::string& user_id, const std::vector<unsigned char>& data) {
    c_texture_cache::get().request_face_texture(user_id, data);
}

c_decoded_texture* c_avatar_3d_api::get_decoded_texture(const std::string& user_id, int texture_index) {
    return c_texture_cache::get().get_texture(user_id, texture_index);
}

c_decoded_texture* c_avatar_3d_api::get_decoded_face_texture(const std::string& user_id) {
    return c_texture_cache::get().get_face_texture(user_id);
}
