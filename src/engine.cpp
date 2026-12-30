#include "engine.h"
#include "store.h"
#include "util.h"
#include "torrent.h"
#include <winhttp.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

static double steady_now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void RateLimiter::set_limit(double bytes_per_sec) {
    std::lock_guard<std::mutex> lk(m_);
    limit_ = bytes_per_sec;
    if (limit_ <= 0) next_ = 0;
}

void RateLimiter::acquire(size_t bytes, const std::atomic<bool>& cancel) {
    double wait = 0;
    {
        std::lock_guard<std::mutex> lk(m_);
        if (limit_ <= 0) return;
        double now = steady_now();
        if (next_ < now) next_ = now;
        next_ += (double)bytes / limit_;
        wait = next_ - now;
    }
    double until = steady_now() + wait;
    while (!cancel.load()) {
        double left = until - steady_now();
        if (left <= 0.001) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(left > 0.05 ? 50 : (int)(left * 1000) + 1));
    }
}

namespace {

struct HttpHandles {
    HINTERNET session = nullptr;
    HINTERNET connect = nullptr;
    HINTERNET request = nullptr;
    ~HttpHandles() { close(); }
    void close() {
        if (request) { WinHttpCloseHandle(request); request = nullptr; }
        if (connect) { WinHttpCloseHandle(connect); connect = nullptr; }
        if (session) { WinHttpCloseHandle(session); session = nullptr; }
    }
};

HINTERNET open_session(const Settings& cfg) {
    HINTERNET h = WinHttpOpen(
        L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36 InstantDownloadManager/1.0",
        cfg.proxy_mode == 1 ? WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY : WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h) return nullptr;
    WinHttpSetTimeouts(h, 6000, 6000, 8000, 8000);
    if (cfg.proxy_mode >= 2 && !cfg.proxy_host.empty()) {
        std::string hp = cfg.proxy_host;
        if (!cfg.proxy_port.empty()) hp += ":" + cfg.proxy_port;
        std::wstring proxy = util::wide(hp);
        if (cfg.proxy_mode == 3 || cfg.proxy_mode == 4) proxy = L"socks=" + proxy;
        WINHTTP_PROXY_INFO info{};
        info.dwAccessType = WINHTTP_ACCESS_TYPE_NAMED_PROXY;
        info.lpszProxy = (LPWSTR)proxy.c_str();
        WinHttpSetOption(h, WINHTTP_OPTION_PROXY, &info, sizeof(info));
        if (!cfg.proxy_user.empty()) {
            std::wstring u = util::wide(cfg.proxy_user);
            std::wstring p = util::wide(cfg.proxy_pass);
            WinHttpSetOption(h, WINHTTP_OPTION_PROXY_USERNAME, (LPVOID)u.c_str(), (DWORD)(u.size() * sizeof(wchar_t)));
            WinHttpSetOption(h, WINHTTP_OPTION_PROXY_PASSWORD, (LPVOID)p.c_str(), (DWORD)(p.size() * sizeof(wchar_t)));
        }
    }
    return h;
}

bool query_status(HINTERNET request, DWORD& status) {
    DWORD len = sizeof(status);
    status = 0;
    return WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                               WINHTTP_HEADER_NAME_BY_INDEX, &status, &len, WINHTTP_NO_HEADER_INDEX) != 0;
}

std::string query_header(HINTERNET request, const wchar_t* name) {
    wchar_t buf[4096];
    DWORD len = sizeof(buf);
    if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CUSTOM, name, buf, &len, WINHTTP_NO_HEADER_INDEX)) {
        return util::utf8(std::wstring(buf));
    }
    return "";
}

std::string parse_content_disposition(const std::string& cd) {
    if (cd.empty()) return "";
    std::string l = util::lower(cd);
    auto p = l.find("filename*=");
    if (p != std::string::npos) {
        std::string v = cd.substr(p + 10);
        auto semi = v.find(';');
        if (semi != std::string::npos) v = v.substr(0, semi);
        v = util::trim(v);
        auto q1 = v.find('\''), q2 = q1 == std::string::npos ? std::string::npos : v.find('\'', q1 + 1);
        if (q2 != std::string::npos) v = v.substr(q2 + 1);
        v = util::url_decode(v);
        v = util::sanitize_filename(v);
        if (!v.empty()) return v;
    }
    p = l.find("filename=");
    if (p != std::string::npos) {
        std::string v = cd.substr(p + 9);
        auto semi = v.find(';');
        if (semi != std::string::npos) v = v.substr(0, semi);
        v = util::trim(v);
        if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
        v = util::url_decode(v);
        auto slash = v.find_last_of("\\/");
        if (slash != std::string::npos) v = v.substr(slash + 1);
        v = util::sanitize_filename(v);
        if (!v.empty()) return v;
    }
    return "";
}

std::string ext_for_content_type(const std::string& ct) {
    std::string l = util::lower(util::trim(ct));
    auto semi = l.find(';');
    if (semi != std::string::npos) l = util::trim(l.substr(0, semi));
    if (l == "video/mp4") return ".mp4";
    if (l == "video/webm") return ".webm";
    if (l == "video/x-matroska") return ".mkv";
    if (l == "video/quicktime") return ".mov";
    if (l == "video/x-msvideo") return ".avi";
    if (l == "video/mp2t") return ".ts";
    if (l == "video/3gpp") return ".3gp";
    if (l == "video/x-flv") return ".flv";
    if (l == "audio/mp4" || l == "audio/x-m4a") return ".m4a";
    if (l == "audio/mpeg") return ".mp3";
    if (l == "audio/webm") return ".webm";
    if (l == "audio/ogg") return ".ogg";
    if (l == "audio/wav" || l == "audio/x-wav") return ".wav";
    if (l == "audio/flac" || l == "audio/x-flac") return ".flac";
    if (l == "audio/aac") return ".aac";
    if (l == "image/jpeg") return ".jpg";
    if (l == "image/png") return ".png";
    if (l == "image/gif") return ".gif";
    if (l == "image/webp") return ".webp";
    if (l == "application/pdf") return ".pdf";
    if (l == "application/zip") return ".zip";
    if (l == "application/x-msdownload" || l == "application/vnd.microsoft.portable-executable") return ".exe";
    return "";
}

uint64_t parse_content_range_total(const std::string& cr) {
    auto slash = cr.rfind('/');
    if (slash == std::string::npos) return 0;
    std::string t = util::trim(cr.substr(slash + 1));
    if (t == "*" || t.empty()) return 0;
    return strtoull(t.c_str(), nullptr, 10);
}

bool make_request(const Settings& cfg, const std::string& url, const std::string& range,
                  const std::string& login, const std::string& password, const std::string& referer,
                  HttpHandles& h, std::string& err) {
    std::wstring wurl = util::wide(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[512] = {0}, path[8192] = {0}, extra[8192] = {0};
    uc.lpszHostName = host; uc.dwHostNameLength = 511;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 8191;
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 8191;
    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &uc)) {
        err = "Invalid address";
        return false;
    }
    h.session = open_session(cfg);
    if (!h.session) { err = "Could not start network session"; return false; }
    h.connect = WinHttpConnect(h.session, host, uc.nPort, 0);
    if (!h.connect) { err = "Could not connect"; return false; }
    std::wstring fullpath = std::wstring(path) + std::wstring(extra);
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    h.request = WinHttpOpenRequest(h.connect, L"GET", fullpath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!h.request) { err = "Could not open request"; return false; }
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(h.request, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
    DWORD max_redir = 10;
    WinHttpSetOption(h.request, WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS, &max_redir, sizeof(max_redir));

    std::wstring headers;
    if (!range.empty()) headers += L"Range: " + util::wide(range) + L"\r\n";
    headers += L"Accept: */*\r\n";
    headers += L"Accept-Encoding: identity\r\n";
    if (!referer.empty()) headers += L"Referer: " + util::wide(referer) + L"\r\n";
    if (!login.empty() || !password.empty()) {
        std::string token = util::base64_encode(login + ":" + password);
        headers += L"Authorization: Basic " + util::wide(token) + L"\r\n";
    }
    if (!headers.empty()) {
        WinHttpAddRequestHeaders(h.request, headers.c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }
    if (!WinHttpSendRequest(h.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        err = "Could not send request (" + std::to_string(GetLastError()) + ")";
        return false;
    }
    if (!WinHttpReceiveResponse(h.request, nullptr)) {
        err = "No response from server (" + std::to_string(GetLastError()) + ")";
        return false;
    }
    return true;
}

std::string http_error_text(DWORD status) {
    switch (status) {
        case 400: return "Bad request (HTTP 400)";
        case 401: return "Authorization required (HTTP 401)";
        case 403: return "Access denied (HTTP 403)";
        case 404: return "File not found (HTTP 404)";
        case 407: return "Proxy authorization required (HTTP 407)";
        case 408: return "Request timed out (HTTP 408)";
        case 429: return "Too many requests (HTTP 429)";
        case 500: return "Server error (HTTP 500)";
        case 502: return "Bad gateway (HTTP 502)";
        case 503: return "Service unavailable (HTTP 503)";
        case 504: return "Gateway timeout (HTTP 504)";
        default: return "HTTP error " + std::to_string(status);
    }
}

} // namespace

Engine::Engine() {
    queue_order_.push_back("Main download queue");
    queue_running_["Main download queue"] = true;
}

Engine::~Engine() {
    shutdown();
}

void Engine::apply_settings(const Settings& s) {
    std::lock_guard<std::mutex> lk(mu_);
    cfg_ = s;
    limiter_.set_limit(s.speed_limit_on && s.speed_limit_kbps > 0 ? (double)s.speed_limit_kbps * 1024.0 : 0.0);
    TorrentManager::instance().set_global_limits(s.speed_limit_on ? s.speed_limit_kbps : 0, s.torrent_upload_kbps);
    TorrentOptions to = TorrentManager::options_from_settings(s);
    for (auto& p : items_) if (p->is_torrent) TorrentManager::instance().update_options(p->id, to);
}

Settings Engine::settings_copy() {
    std::lock_guard<std::mutex> lk(mu_);
    return cfg_;
}

void Engine::load_items(std::vector<Download> items) {
    std::lock_guard<std::mutex> lk(mu_);
    items_.clear();
    uint64_t max_id = 0;
    for (auto& d : items) {
        auto p = std::make_shared<Download>(d);
        if (p->id > max_id) max_id = p->id;
        if (p->queue.empty()) p->queue = "Main download queue";
        if (!queue_running_.count(p->queue)) {
            queue_order_.push_back(p->queue);
            queue_running_[p->queue] = true;
        }
        items_.push_back(p);
    }
    next_id_ = max_id + 1;
    queue_running_["Main download queue"] = cfg_.start_automatically;
}

std::vector<Download> Engine::snapshot() {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<Download> out;
    out.reserve(items_.size());
    for (auto& p : items_) {
        Download d = *p;
        d.task = nullptr;
        if (d.status == (int)DStatus::Complete) d.downloaded_snapshot = d.size;
        else if (!d.segments.empty()) d.downloaded_snapshot = d.downloaded();
        out.push_back(std::move(d));
    }
    return out;
}

bool Engine::get(uint64_t id, Download& out) {
    std::lock_guard<std::mutex> lk(mu_);
    auto p = find_locked(id);
    if (!p) return false;
    out = *p;
    out.task = nullptr;
    if (out.status == (int)DStatus::Complete) out.downloaded_snapshot = out.size;
    else if (!out.segments.empty()) out.downloaded_snapshot = out.downloaded();
    return true;
}

std::shared_ptr<Download> Engine::find_locked(uint64_t id) {
    for (auto& p : items_) if (p->id == id) return p;
    return nullptr;
}

uint64_t Engine::next_id() {
    std::lock_guard<std::mutex> lk(mu_);
    return next_id_++;
}

uint64_t Engine::add(Download d) {
    uint64_t id;
    {
        std::lock_guard<std::mutex> lk(mu_);
        id = next_id_++;
        d.id = id;
        if (d.added_at == 0) d.added_at = time(nullptr);
        if (d.queue.empty()) d.queue = "Main download queue";
        if (d.save_dir.empty()) d.save_dir = Model::category_dir(cfg_, d.category);
        if (d.conn_wanted <= 0) d.conn_wanted = std::max(1, cfg_.connections);
        if (!queue_running_.count(d.queue)) {
            queue_order_.push_back(d.queue);
            queue_running_[d.queue] = true;
        }
        items_.push_back(std::make_shared<Download>(d));
        dirty_ = true;
    }
    save_now();
    return id;
}

void Engine::update(uint64_t id, const std::function<void(Download&)>& fn) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto p = find_locked(id);
        if (!p) return;
        fn(*p);
        dirty_ = true;
    }
    save_now();
}

void Engine::remove(uint64_t id, bool delete_files, bool permanent) {
    std::shared_ptr<Download> d;
    bool was_torrent = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto p = find_locked(id);
        if (!p) return;
        d = p;
        was_torrent = p->is_torrent;
        if (p->task && !p->task->finished.load()) {
            p->task->cancel = true;
            p->task->restart = false;
            p->task->delete_files_on_exit = delete_files;
            p->task->permanent_delete = permanent;
        }
        items_.erase(std::remove(items_.begin(), items_.end(), p), items_.end());
        item_limiters_.erase(id);
        dirty_ = true;
    }
    if (was_torrent) {
        TorrentManager::instance().remove(id, delete_files);
        if (delete_files && d) {
            std::string sd = Store::state_dir();
            util::delete_file(util::path_join(sd, std::to_string(id) + ".tmap"));
            util::delete_file(util::path_join(sd, std::to_string(id) + ".tsel"));
            util::delete_file(util::path_join(sd, std::to_string(id) + ".torrent"));
        }
        save_now();
        return;
    }
    if (d && (!d->task || d->task->finished.load())) {
        if (delete_files) {
            if (util::file_exists(d->final_path())) {
                if (permanent) util::delete_file(d->final_path());
                else util::delete_to_recycle_bin(d->final_path());
            }
            util::delete_file(d->part_path());
            Store::remove_segments(*d);
        }
    }
    save_now();
}

void Engine::start(uint64_t id) {
    std::shared_ptr<Download> d;
    std::shared_ptr<Task> task;
    bool spawn = false;
    bool torrent_start = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto p = find_locked(id);
        if (!p) return;
        if (p->is_torrent) {
            if (p->status == (int)DStatus::Complete && p->torrent_phase != 2) return;
            p->error.clear();
            p->status = (int)DStatus::Connecting;
            p->speed = 0;
            d = p;
            torrent_start = true;
            dirty_ = true;
        } else {
        if (p->status == (int)DStatus::Complete) return;
        if (p->task && !p->task->finished.load()) {
            if (p->is_active()) return;
            p->task->restart = true;
            p->task->cancel = false;
            p->status = (int)DStatus::Connecting;
            p->error.clear();
            p->last_try_at = time(nullptr);
            dirty_ = true;
            return;
        }
        p->error.clear();
        p->status = (int)DStatus::Connecting;
        p->speed = 0;
        p->last_try_at = time(nullptr);
        task = std::make_shared<Task>();
        p->task = task;
        d = p;
        tasks_.push_back(task);
        spawn = true;
        dirty_ = true;
        }
    }
    if (torrent_start && d) {
        Download copy = *d;
        TorrentManager::instance().start(id, copy, cfg_);
        return;
    }
    if (spawn) {
        std::thread([this, d, task]() { this->run_controller(d, task); }).detach();
    }
}

void Engine::stop(uint64_t id) {
    std::lock_guard<std::mutex> lk(mu_);
    auto p = find_locked(id);
    if (!p) return;
    if (p->is_torrent) {
        TorrentManager::instance().stop(id);
        p->status = (int)DStatus::Paused;
        p->speed = 0;
        dirty_ = true;
        return;
    }
    if (p->task && !p->task->finished.load()) {
        p->task->cancel = true;
        p->task->restart = false;
        p->status = (int)DStatus::Paused;
        p->speed = 0;
        dirty_ = true;
    } else if (p->status == (int)DStatus::Queued || p->status == (int)DStatus::Connecting) {
        p->status = (int)DStatus::Paused;
        dirty_ = true;
    }
}

void Engine::stop_all() {
    std::vector<uint64_t> ids;
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (auto& p : items_) if (p->is_active() || p->status == (int)DStatus::Queued) ids.push_back(p->id);
    }
    for (auto id : ids) stop(id);
}

void Engine::set_item_limit(uint64_t id, int kbps) {
    std::lock_guard<std::mutex> lk(mu_);
    auto p = find_locked(id);
    if (!p) return;
    p->speed_limit_kbps = kbps > 0 ? kbps : 0;
    if (p->speed_limit_kbps > 0) {
        auto& lim = item_limiters_[id];
        if (!lim) lim = std::make_shared<RateLimiter>();
        lim->set_limit((double)p->speed_limit_kbps * 1024.0);
    } else {
        item_limiters_.erase(id);
    }
    dirty_ = true;
}

void Engine::set_connections(uint64_t id, int n) {
    std::lock_guard<std::mutex> lk(mu_);
    auto p = find_locked(id);
    if (!p) return;
    n = std::max(1, std::min(n, cfg_.allow_more_than_32 ? 64 : 32));
    p->conn_wanted = n;
    dirty_ = true;
    if (p->task && !p->task->finished.load() && p->is_active()) {
        p->task->resplit = n;
        p->task->cancel = true;
        p->task->restart = true;
    }
}

void Engine::redownload(uint64_t id) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto p = find_locked(id);
        if (!p) return;
        if (p->is_torrent) {
            TorrentManager::instance().stop(id);
            util::delete_file(util::path_join(Store::state_dir(), std::to_string(id) + ".tmap"));
            p->downloaded_snapshot = 0;
            p->completed_at = 0;
            p->error.clear();
            p->active_ms = 0;
            p->avg_speed = 0;
            p->speed = 0;
            p->torrent_uploaded = 0;
            p->torrent_ratio = 0;
            p->torrent_phase = 0;
            p->status = (int)DStatus::Queued;
            dirty_ = true;
            save_now();
            return;
        }
        if (p->task && !p->task->finished.load()) {
            p->task->cancel = true;
            p->task->restart = false;
        }
        p->segments.clear();
        p->downloaded_snapshot = 0;
        p->completed_at = 0;
        p->error.clear();
        p->active_ms = 0;
        p->avg_speed = 0;
        p->speed = 0;
        p->status = (int)DStatus::Queued;
        p->size = 0;
        p->resumable = false;
        p->file_missing = false;
        util::delete_file(p->part_path());
        Store::remove_segments(*p);
        dirty_ = true;
    }
    save_now();
}

void Engine::set_queue_running(const std::string& q, bool run) {
    std::vector<uint64_t> to_stop;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (!queue_running_.count(q)) {
            queue_order_.push_back(q);
        }
        queue_running_[q] = run;
        if (run) {
            for (auto& p : items_) {
                if (p->queue == q && p->status == (int)DStatus::Paused && !(p->task && !p->task->finished.load())) {
                    p->status = (int)DStatus::Queued;
                    dirty_ = true;
                }
            }
        } else {
            for (auto& p : items_) {
                if (p->queue == q && (p->is_active() || p->status == (int)DStatus::Queued)) to_stop.push_back(p->id);
            }
        }
    }
    if (!run) for (auto id : to_stop) stop(id);
    save_now();
}

bool Engine::queue_running(const std::string& q) {
    std::lock_guard<std::mutex> lk(mu_);
    auto it = queue_running_.find(q);
    return it != queue_running_.end() && it->second;
}

void Engine::add_queue(const std::string& name) {
    if (name.empty()) return;
    std::lock_guard<std::mutex> lk(mu_);
    if (!queue_running_.count(name)) {
        queue_order_.push_back(name);
        queue_running_[name] = true;
    }
}

void Engine::remove_queue(const std::string& name) {
    if (name == "Main download queue") return;
    std::lock_guard<std::mutex> lk(mu_);
    queue_running_.erase(name);
    queue_order_.erase(std::remove(queue_order_.begin(), queue_order_.end(), name), queue_order_.end());
    for (auto& p : items_) if (p->queue == name) p->queue = "Main download queue";
    dirty_ = true;
}

void Engine::move_to_queue(const std::vector<uint64_t>& ids, const std::string& q) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!queue_running_.count(q)) {
        queue_order_.push_back(q);
        queue_running_[q] = true;
    }
    for (auto id : ids) {
        auto p = find_locked(id);
        if (p) { p->queue = q; dirty_ = true; }
    }
}

std::vector<std::string> Engine::queues() {
    std::lock_guard<std::mutex> lk(mu_);
    return queue_order_;
}

void Engine::push_event(int type, uint64_t id, const std::string& text) {
    std::lock_guard<std::mutex> lk(mu_);
    events_.push_back({type, id, text});
}

std::vector<EngineEvent> Engine::drain_events() {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<EngineEvent> out;
    out.swap(events_);
    return out;
}

int Engine::ask_duplicate(uint64_t id, const std::string& name, const std::shared_ptr<Task>& task) {
    {
        std::lock_guard<std::mutex> lk(dup_mu_);
        dup_answers_[id] = 0;
    }
    push_event(2, id, name);
    std::unique_lock<std::mutex> lk(dup_mu_);
    for (;;) {
        auto it = dup_answers_.find(id);
        if (it == dup_answers_.end()) return -1;
        if (it->second != 0) {
            int a = it->second;
            dup_answers_.erase(it);
            return a;
        }
        if (task->cancel.load()) {
            dup_answers_.erase(it);
            return -1;
        }
        dup_cv_.wait_for(lk, std::chrono::milliseconds(100));
    }
}

void Engine::resolve_duplicate(uint64_t id, int choice) {
    {
        std::lock_guard<std::mutex> lk(dup_mu_);
        dup_answers_[id] = choice;
    }
    dup_cv_.notify_all();
}

bool Engine::busy() {
    std::lock_guard<std::mutex> lk(mu_);
    if (!events_.empty()) return true;
    for (auto& p : items_) {
        if (p->is_active() || p->status == (int)DStatus::Queued) return true;
    }
    return false;
}

double Engine::total_speed() { return total_speed_.load(); }
int Engine::active_count() { return active_count_.load(); }
bool Engine::take_limit_hit() { return limit_hit_.exchange(false); }

void Engine::save_now() {
    std::lock_guard<std::mutex> slk(save_mu_);
    std::vector<Download> copies;
    {
        std::lock_guard<std::mutex> lk(mu_);
        copies.reserve(items_.size());
        for (auto& p : items_) {
            Download d = *p;
            d.task = nullptr;
            if (d.status == (int)DStatus::Complete) d.downloaded_snapshot = d.size;
            else if (!d.segments.empty()) d.downloaded_snapshot = d.downloaded();
            copies.push_back(std::move(d));
        }
        dirty_ = false;
        last_save_ = steady_now();
    }
    Store::save_downloads(copies);
}

void Engine::set_segment(uint64_t id, int idx, uint64_t pos, int state, const std::string& info) {
    std::lock_guard<std::mutex> lk(mu_);
    auto p = find_locked(id);
    if (!p) return;
    if (idx < 0 || idx >= (int)p->segments.size()) return;
    auto& s = p->segments[idx];
    s.pos = pos;
    s.state = state;
    if (!info.empty()) s.info = info;
}

void Engine::run_worker(std::shared_ptr<Download> d, std::shared_ptr<Task> task, int idx, Settings cfg) {
    int retries_left = std::max(0, cfg.retries);
    uint64_t id = d->id;
    for (;;) {
        if (task->cancel.load()) return;
        uint64_t pos = 0, end = 0;
        std::string url, login, password, referer;
        {
            std::lock_guard<std::mutex> lk(mu_);
            auto p = find_locked(id);
            if (!p) return;
            if (idx >= (int)p->segments.size()) return;
            auto& s = p->segments[idx];
            if (s.state == 2) return;
            s.state = 1;
            s.info = "Receiving data...";
            pos = s.pos;
            end = s.end;
            url = p->final_url.empty() ? p->url : p->final_url;
            login = p->login;
            password = p->password;
            referer = p->referer;
        }
        std::string part = d->part_path();
        HANDLE hf = CreateFileW(util::wide(part).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hf == INVALID_HANDLE_VALUE) {
            set_segment(id, idx, pos, 3, "Could not open the file for writing");
            return;
        }
        bool done = false;
        std::string last_err = "Connection lost";
        while (!task->cancel.load() && !done) {
            HttpHandles h;
            std::string err;
            std::string range;
            if (end == UINT64_MAX) range = "bytes=" + std::to_string(pos) + "-";
            else range = "bytes=" + std::to_string(pos) + "-" + std::to_string(end);
            if (!make_request(cfg, url, range, login, password, referer, h, err)) {
                last_err = err;
                break;
            }
            DWORD status = 0;
            query_status(h.request, status);
            if (status == 416) {
                // Range not satisfiable: if we already have everything, treat as done
                if (end != UINT64_MAX && pos > end) { done = true; break; }
                last_err = "Range not satisfiable (HTTP 416)";
                break;
            }
            if (status == 200 && pos > 0) {
                // Server ignored the Range header
                if (idx == 0 && end == UINT64_MAX) {
                    pos = 0;
                } else {
                    last_err = "Server does not support resuming";
                    break;
                }
            }
            if (status != 200 && status != 206) {
                last_err = http_error_text(status);
                break;
            }
            std::vector<char> buf(64 * 1024);
            bool conn_ok = true;
            while (!task->cancel.load()) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(h.request, &avail)) { conn_ok = false; last_err = "Connection lost"; break; }
                if (avail == 0) { break; }
                DWORD want = std::min<DWORD>(avail, (DWORD)buf.size());
                DWORD got = 0;
                if (!WinHttpReadData(h.request, buf.data(), want, &got)) { conn_ok = false; last_err = "Connection lost"; break; }
                if (got == 0) break;
                uint64_t n = got;
                if (end != UINT64_MAX) {
                    if (pos > end) { done = true; break; }
                    uint64_t remain = end - pos + 1;
                    if (n > remain) n = remain;
                }
                {
                    std::shared_ptr<RateLimiter> own;
                    {
                        std::lock_guard<std::mutex> lk(mu_);
                        auto it = item_limiters_.find(id);
                        if (it != item_limiters_.end()) own = it->second;
                    }
                    if (own) own->acquire((size_t)n, task->cancel);
                    else limiter_.acquire((size_t)n, task->cancel);
                }
                if (task->cancel.load()) break;
                LARGE_INTEGER off; off.QuadPart = (LONGLONG)pos;
                if (!SetFilePointerEx(hf, off, nullptr, FILE_BEGIN)) { conn_ok = false; last_err = "Disk write failed"; break; }
                DWORD written = 0;
                if (!WriteFile(hf, buf.data(), (DWORD)n, &written, nullptr) || written != n) { conn_ok = false; last_err = "Disk write failed (is the disk full?)"; break; }
                pos += n;
                set_segment(id, idx, pos, 1, "Receiving data...");
                if (end != UINT64_MAX && pos > end) { done = true; break; }
                if (end == UINT64_MAX) {
                    std::lock_guard<std::mutex> lk(mu_);
                    auto p = find_locked(id);
                    if (p) { p->size = pos; p->downloaded_snapshot = pos; }
                }
            }
            if (done || task->cancel.load()) break;
            if (conn_ok) {
                // Server closed the connection: if we got everything, done; else retry from pos
                if (end != UINT64_MAX && pos > end) { done = true; break; }
                if (end == UINT64_MAX) { done = true; break; }
                last_err = "Connection closed early";
            }
            break; // retry outer
        }
        CloseHandle(hf);
        if (task->cancel.load()) return;
        if (done) {
            set_segment(id, idx, pos, 2, "Complete");
            return;
        }
        if (retries_left-- <= 0) {
            set_segment(id, idx, pos, 3, last_err);
            return;
        }
        // wait 1s before retrying, interruptible
        for (int i = 0; i < 10 && !task->cancel.load(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

void Engine::run_controller(std::shared_ptr<Download> d, std::shared_ptr<Task> task) {
    uint64_t id = d->id;
    for (;;) {
        task->cancel = false;
        Settings cfg = settings_copy();
        std::string url, login, password, referer, file_name, save_dir, category;
        uint64_t known_size = 0;
        bool have_segments = false;
        bool had_name = false;
        int conn_wanted = 8;
        Download base;
        {
            std::lock_guard<std::mutex> lk(mu_);
            auto p = find_locked(id);
            if (!p) { task->finished = true; return; }
            base = *p;
            url = p->url;
            login = p->login;
            password = p->password;
            referer = p->referer;
            file_name = p->file_name;
            had_name = !file_name.empty();
            save_dir = p->save_dir;
            category = p->category;
            known_size = p->size;
            conn_wanted = p->conn_wanted > 0 ? p->conn_wanted : cfg.connections;
            if (!p->segments.empty()) have_segments = true;
        }
        if (save_dir.empty()) save_dir = Model::category_dir(cfg, category);
        if (file_name.empty()) file_name = util::url_filename(url);

        {
            std::lock_guard<std::mutex> lk(mu_);
            auto p = find_locked(id);
            if (p) {
                if (p->speed_limit_kbps > 0) {
                    auto& lim = item_limiters_[id];
                    if (!lim) lim = std::make_shared<RateLimiter>();
                    lim->set_limit((double)p->speed_limit_kbps * 1024.0);
                } else {
                    item_limiters_.erase(id);
                }
            }
        }
        int rs = task->resplit.exchange(0);
        if (rs > 0) {
            std::lock_guard<std::mutex> lk(mu_);
            auto p = find_locked(id);
            if (p && p->size > 0) {
                std::vector<std::pair<uint64_t, uint64_t>> rem;
                std::vector<Segment> done;
                for (auto& s : p->segments) {
                    if (s.state == 2) done.push_back(s);
                    else if (s.pos <= s.end) rem.push_back({s.pos, s.end});
                }
                uint64_t total = 0;
                for (auto& r : rem) total += r.second - r.first + 1;
                if (total > 0) {
                    int n = std::max(1, std::min(rs, (int)std::min<uint64_t>(total, cfg.allow_more_than_32 ? 64 : 32)));
                    uint64_t chunk = total / (uint64_t)n;
                    std::vector<Segment> out = done;
                    size_t ri = 0;
                    uint64_t rpos = rem.empty() ? 0 : rem[0].first;
                    for (int i = 0; i < n; i++) {
                        uint64_t want = (i == n - 1) ? (total - chunk * (uint64_t)(n - 1)) : chunk;
                        if (want == 0) continue;
                        Segment s;
                        s.start = rpos;
                        s.pos = rpos;
                        s.state = 0;
                        uint64_t left = want;
                        while (left > 0 && ri < rem.size()) {
                            uint64_t avail = rem[ri].second - rpos + 1;
                            uint64_t take = std::min(avail, left);
                            rpos += take;
                            left -= take;
                            if (rpos > rem[ri].second) {
                                ri++;
                                if (ri < rem.size()) rpos = rem[ri].first;
                            }
                        }
                        s.end = rpos - 1;
                        out.push_back(s);
                    }
                    p->segments = out;
                    p->conn_wanted = n;
                    dirty_ = true;
                }
            }
        }

        // Try resuming from a saved state file
        if (!have_segments) {
            Download tmp = base;
            tmp.save_dir = save_dir;
            tmp.file_name = file_name;
            if (util::file_exists(tmp.part_path()) && Store::load_segments(tmp)) {
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (p) {
                    p->segments = tmp.segments;
                    p->size = tmp.size;
                    p->resumable = tmp.resumable;
                    p->save_dir = save_dir;
                    p->file_name = file_name;
                    have_segments = true;
                    known_size = p->size;
                }
            }
        }

        // Probe when we don't know the size yet
        if (!have_segments) {
            ProbeResult pr = probe_url(url, login, password, cfg);
            if (task->cancel.load()) {
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (p) { p->status = (int)DStatus::Paused; p->speed = 0; }
                if (task->restart.load()) { task->restart = false; continue; }
                task->finished = true;
                return;
            }
            if (!pr.ok) {
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    auto p = find_locked(id);
                    if (p) {
                        p->status = (int)DStatus::Error;
                        p->error = pr.error.empty() ? "Download failed" : pr.error;
                        p->speed = 0;
                        p->last_try_at = time(nullptr);
                    }
                    dirty_ = true;
                }
                push_event(1, id, pr.error);
                save_now();
                if (task->restart.load()) { task->restart = false; continue; }
                task->finished = true;
                return;
            }
            if (!had_name && !pr.file_name.empty()) file_name = pr.file_name;
            if (file_name.empty()) file_name = util::url_filename(url);
            known_size = pr.size;
            {
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (!p) { task->finished = true; return; }
                p->final_url = pr.final_url.empty() ? url : pr.final_url;
                p->size = pr.size;
                p->resumable = pr.resumable;
                p->file_name = file_name;
                p->save_dir = save_dir;
                int n = std::max(1, std::min(conn_wanted, cfg.allow_more_than_32 ? 64 : 32));
                p->conn_wanted = n;
                p->segments.clear();
                if (pr.size > 0 && pr.resumable && n > 1 && pr.size >= 256 * 1024) {
                    uint64_t chunk = pr.size / (uint64_t)n;
                    for (int i = 0; i < n; i++) {
                        Segment s;
                        s.start = (uint64_t)i * chunk;
                        s.end = (i == n - 1) ? pr.size - 1 : (uint64_t)(i + 1) * chunk - 1;
                        s.pos = s.start;
                        s.state = 0;
                        p->segments.push_back(s);
                    }
                } else {
                    Segment s;
                    s.start = 0;
                    s.end = pr.size > 0 ? pr.size - 1 : UINT64_MAX;
                    s.pos = 0;
                    s.state = 0;
                    p->segments.push_back(s);
                }
                have_segments = true;
            }
        }

        // Handle an existing file with the same name (fresh downloads only)
        std::string part = util::path_join(save_dir, file_name + ".part");
        std::string final_path = util::path_join(save_dir, file_name);
        if (!util::file_exists(part) && util::file_exists(final_path)) {
            int action = cfg.duplicate_action;
            if (action == 0) {
                action = ask_duplicate(id, file_name, task);
                if (action < 0) {
                    std::lock_guard<std::mutex> lk(mu_);
                    auto p = find_locked(id);
                    if (p) { p->status = (int)DStatus::Paused; p->speed = 0; }
                    task->finished = true;
                    return;
                }
            }
            if (action == 1) {
                std::string np = util::unique_path(save_dir, file_name);
                file_name = util::path_basename(np);
                final_path = np;
                part = util::path_join(save_dir, file_name + ".part");
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (p) { p->file_name = file_name; dirty_ = true; }
            } else if (action == 2) {
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (p) { p->overwrite_existing = true; dirty_ = true; }
            } else if (action == 3) {
                uint64_t fsz = util::file_size(final_path);
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    auto p = find_locked(id);
                    if (p) {
                        p->status = (int)DStatus::Complete;
                        p->completed_at = time(nullptr);
                        p->speed = 0;
                        p->error.clear();
                        p->file_missing = false;
                        if (p->size == 0) p->size = fsz;
                        p->downloaded_snapshot = p->size;
                        dirty_ = true;
                    }
                }
                save_now();
                task->finished = true;
                return;
            }
        }

        // Prepare the .part file
        util::ensure_dir(save_dir);
        {
            uint64_t total = 0;
            {
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (!p) { task->finished = true; return; }
                total = p->size;
                p->status = (int)DStatus::Downloading;
                p->error.clear();
                dirty_ = true;
            }
            if (!util::file_exists(part)) {
                HANDLE hf = CreateFileW(util::wide(part).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (hf == INVALID_HANDLE_VALUE) {
                    std::lock_guard<std::mutex> lk(mu_);
                    auto p = find_locked(id);
                    if (p) { p->status = (int)DStatus::Error; p->error = "Could not create the file"; }
                    push_event(1, id, "Could not create the file");
                    task->finished = true;
                    return;
                }
                if (total > 0) {
                    LARGE_INTEGER off; off.QuadPart = (LONGLONG)total;
                    SetFilePointerEx(hf, off, nullptr, FILE_BEGIN);
                    SetEndOfFile(hf);
                }
                CloseHandle(hf);
            }
        }

        // Spawn workers
        int nseg = 0;
        {
            std::lock_guard<std::mutex> lk(mu_);
            auto p = find_locked(id);
            if (!p) { task->finished = true; return; }
            nseg = (int)p->segments.size();
        }
        auto remaining = std::make_shared<std::atomic<int>>(0);
        for (int i = 0; i < nseg; i++) {
            bool need = false;
            {
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (p && i < (int)p->segments.size() && p->segments[i].state != 2) need = true;
            }
            if (!need) continue;
            (*remaining)++;
            std::thread([this, d, task, i, cfg, remaining]() {
                this->run_worker(d, task, i, cfg);
                (*remaining)--;
            }).detach();
        }

        double last_state_save = steady_now();
        while (remaining->load() > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            double now = steady_now();
            if (now - last_state_save > 2.0) {
                last_state_save = now;
                Download copy;
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    auto p = find_locked(id);
                    if (p) { copy = *p; copy.task = nullptr; }
                }
                if (!copy.file_name.empty()) Store::save_segments(copy);
            }
        }

        // Finalize
        if (task->cancel.load()) {
            bool del = task->delete_files_on_exit.load();
            bool perm = task->permanent_delete.load();
            Download copy;
            bool found = false;
            {
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (p) {
                    copy = *p; copy.task = nullptr; found = true;
                    if (!del) { p->status = (int)DStatus::Paused; p->speed = 0; }
                    dirty_ = true;
                }
            }
            if (del) {
                if (util::file_exists(copy.final_path())) {
                    if (perm) util::delete_file(copy.final_path());
                    else util::delete_to_recycle_bin(copy.final_path());
                }
                util::delete_file(copy.part_path());
                Store::remove_segments(copy);
            } else if (found) {
                Store::save_segments(copy);
            }
            save_now();
            if (task->restart.load()) { task->restart = false; continue; }
            task->finished = true;
            return;
        }

        bool any_error = false;
        std::string err_text;
        bool all_done = true;
        Download copy;
        {
            std::lock_guard<std::mutex> lk(mu_);
            auto p = find_locked(id);
            if (!p) { task->finished = true; return; }
            for (auto& s : p->segments) {
                if (s.state == 3) { any_error = true; if (err_text.empty()) err_text = s.info; }
                if (s.state != 2) all_done = false;
            }
            copy = *p; copy.task = nullptr;
        }
        if (any_error || !all_done) {
            {
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (p) {
                    p->status = (int)DStatus::Error;
                    p->error = err_text.empty() ? "Download failed" : err_text;
                    p->speed = 0;
                    p->last_try_at = time(nullptr);
                    dirty_ = true;
                }
            }
            Store::save_segments(copy);
            push_event(1, id, err_text.empty() ? "Download failed" : err_text);
            save_now();
            if (task->restart.load()) { task->restart = false; continue; }
            task->finished = true;
            return;
        }

        // Complete: rename .part to the final name
        std::string done_name = copy.file_name;
        if (!copy.rename_on_complete.empty()) {
            std::string rn = util::sanitize_filename(copy.rename_on_complete);
            if (!rn.empty()) done_name = rn;
        }
        std::string done_path = util::path_join(copy.save_dir, done_name);
        if (util::file_exists(done_path) && !copy.overwrite_existing) {
            done_path = util::unique_path(copy.save_dir, done_name);
        }
        bool moved = util::move_replace(copy.part_path(), done_path);
        if (!moved) {
            {
                std::lock_guard<std::mutex> lk(mu_);
                auto p = find_locked(id);
                if (p) { p->status = (int)DStatus::Error; p->error = "Could not save the finished file"; p->speed = 0; }
                dirty_ = true;
            }
            push_event(1, id, "Could not save the finished file");
            save_now();
            task->finished = true;
            return;
        }
        {
            std::lock_guard<std::mutex> lk(mu_);
            auto p = find_locked(id);
            if (p) {
                p->file_name = util::path_basename(done_path);
                p->rename_on_complete.clear();
                if (p->size == 0) p->size = p->downloaded();
                p->downloaded_snapshot = p->size;
                p->status = (int)DStatus::Complete;
                p->completed_at = time(nullptr);
                p->speed = 0;
                p->error.clear();
                p->file_missing = false;
                if (p->active_ms > 0) p->avg_speed = (double)p->size / ((double)p->active_ms / 1000.0);
                dirty_ = true;
            }
        }
        Store::remove_segments(copy);
        push_event(0, id, done_path);
        save_now();
        task->finished = true;
        return;
    }
}

void Engine::tick() {
    double now = steady_now();
    if (last_tick_ <= 0) last_tick_ = now - 0.5;
    double dt = now - last_tick_;
    if (dt >= 0.5) {
        last_tick_ = now;
        std::vector<uint64_t> to_start;
        bool hit_limit = false;
        std::vector<EngineEvent> pending_events;
        {
            std::lock_guard<std::mutex> lk(mu_);
            double total = 0;
            int active = 0;
            uint64_t total_bytes = 0;
            for (auto& p : items_) total_bytes += p->downloaded();
            uint64_t delta_bytes = total_bytes > last_total_bytes_ ? total_bytes - last_total_bytes_ : 0;
            last_total_bytes_ = total_bytes;
            if (cfg_.limit_enabled && cfg_.limit_mb > 0 && cfg_.limit_hours > 0) {
                if (limit_window_start_ <= 0) limit_window_start_ = now;
                if (now - limit_window_start_ >= (double)cfg_.limit_hours * 3600.0) {
                    limit_window_start_ = now;
                    limit_bytes_ = 0;
                }
                limit_bytes_ += delta_bytes;
                if (limit_bytes_ >= (uint64_t)cfg_.limit_mb * 1024ULL * 1024ULL && queue_running_["Main download queue"]) {
                    hit_limit = true;
                }
            }
            for (auto& p : items_) {
                if (p->is_torrent) {
                    TorrentStats ts;
                    bool got = TorrentManager::instance().stats(p->id, ts);
                    if (got) {
                        p->downloaded_snapshot = ts.done;
                        if (ts.total > 0) p->size = ts.total;
                        p->torrent_uploaded = ts.uploaded;
                        p->torrent_ratio = ts.ratio;
                        p->torrent_peers = ts.peers_live;
                        p->torrent_seeds = ts.seeds;
                        p->torrent_up_speed = ts.up_speed;
                        p->torrent_phase = ts.phase;
                        if (!ts.name.empty()) {
                            p->torrent_name = ts.name;
                            if (p->file_name.empty() || p->file_name == "magnet_download") p->file_name = ts.name;
                        }
                        p->resumable = true;
                        if (p->torrent_file.empty()) {
                            std::string tf = util::path_join(Store::state_dir(), std::to_string(p->id) + ".torrent");
                            if (util::file_exists(tf)) p->torrent_file = tf;
                        }
                        if (ts.phase == 4 && !ts.error.empty()) {
                            if (p->status != (int)DStatus::Error) { p->status = (int)DStatus::Error; p->error = ts.error; pending_events.push_back({1, p->id, ts.error}); }
                        } else if (p->status == (int)DStatus::Connecting || p->status == (int)DStatus::Downloading || p->status == (int)DStatus::Queued) {
                            if (ts.phase == 2 || ts.phase == 3) {
                                p->status = (int)DStatus::Complete;
                                if (!p->completed_at) p->completed_at = time(nullptr);
                                pending_events.push_back({0, p->id, ""});
                            } else {
                                p->status = (int)DStatus::Downloading;
                            }
                        }
                        if (p->is_active()) {
                            p->speed = ts.down_speed;
                            p->active_ms += (uint64_t)(dt * 1000.0);
                            if (p->active_ms > 0) p->avg_speed = (double)ts.done / ((double)p->active_ms / 1000.0);
                            total += p->speed;
                            active++;
                        } else {
                            p->speed = 0;
                        }
                    }
                    continue;
                }
                if (p->is_active()) {
                    uint64_t cur = p->downloaded();
                    uint64_t delta = cur > p->last_tick_bytes ? cur - p->last_tick_bytes : 0;
                    double inst = dt > 0 ? (double)delta / dt : 0;
                    p->speed = p->speed <= 0 ? inst : p->speed * 0.6 + inst * 0.4;
                    p->last_tick_bytes = cur;
                    p->active_ms += (uint64_t)(dt * 1000.0);
                    p->downloaded_snapshot = cur;
                    if (p->active_ms > 0) p->avg_speed = (double)cur / ((double)p->active_ms / 1000.0);
                    total += p->speed;
                    active++;
                } else {
                    p->speed = 0;
                    p->last_tick_bytes = p->downloaded();
                }
            }
            total_speed_ = total;
            active_count_ = active;

            // Queue processing
            int max_conc = std::max(1, cfg_.max_concurrent);
            for (auto& q : queue_order_) {
                if (!queue_running_[q]) continue;
                int running = 0;
                for (auto& p : items_) if (p->queue == q && p->is_active()) running++;
                for (auto& p : items_) {
                    if (running >= max_conc) break;
                    if (p->queue == q && p->status == (int)DStatus::Queued && !(p->task && !p->task->finished.load())) {
                        to_start.push_back(p->id);
                        running++;
                    }
                }
            }
        }
        for (auto& ev : pending_events) push_event(ev.type, ev.id, ev.text);
        if (hit_limit) {
            limit_hit_ = true;
            set_queue_running("Main download queue", false);
        }
        for (auto id : to_start) start(id);

        if (now - last_missing_check_ > 2.0) {
            last_missing_check_ = now;
            std::lock_guard<std::mutex> lk(mu_);
            for (auto& p : items_) {
                if (p->status == (int)DStatus::Complete) p->file_missing = !util::file_exists(p->final_path());
            }
        }
    }
    if (dirty_ && now - last_save_ > 3.0) save_now();
}

void Engine::shutdown() {
    TorrentManager::instance().shutdown();
    std::vector<std::shared_ptr<Task>> tasks;
    std::vector<std::shared_ptr<Download>> items;
    {
        std::lock_guard<std::mutex> lk(mu_);
        tasks = tasks_;
        items = items_;
        for (auto& t : tasks) { t->cancel = true; t->restart = false; }
    }
    double until = steady_now() + 10.0;
    for (auto& t : tasks) {
        while (!t->finished.load() && steady_now() < until) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    // Save resume state for anything still unfinished
    for (auto& p : items) {
        if (p->is_active() || p->status == (int)DStatus::Paused) {
            if (!p->segments.empty() && p->status != (int)DStatus::Complete) {
                Download copy = *p; copy.task = nullptr;
                Store::save_segments(copy);
            }
        }
    }
    save_now();
}

ProbeResult Engine::probe_url(const std::string& url, const std::string& login, const std::string& password, const Settings& cfg) {
    ProbeResult r;
    if (!util::is_http_url(url)) {
        r.error = "Only HTTP and HTTPS addresses are supported";
        return r;
    }
    HttpHandles h;
    std::string err;
    if (!make_request(cfg, url, "bytes=0-0", login, password, "", h, err)) {
        r.error = err;
        return r;
    }
    DWORD status = 0;
    query_status(h.request, status);
    if (status == 401 || status == 403 || status == 404 || status == 407 || status >= 400) {
        r.error = http_error_text(status);
        return r;
    }
    std::string cd = query_header(h.request, L"Content-Disposition");
    std::string cl = query_header(h.request, L"Content-Length");
    std::string cr = query_header(h.request, L"Content-Range");
    std::string ct = query_header(h.request, L"Content-Type");
    std::string ar = query_header(h.request, L"Accept-Ranges");
    r.content_type = ct;
    r.file_name = parse_content_disposition(cd);
    if (r.file_name.empty()) r.file_name = util::url_filename(url);
    if (r.file_name.find('.') == std::string::npos) {
        std::string ext = ext_for_content_type(ct);
        if (!ext.empty()) r.file_name += ext;
    }
    if (status == 206) {
        r.resumable = true;
        r.size = parse_content_range_total(cr);
        if (r.size == 0) {
            auto slash = cr.find('/');
            if (slash == std::string::npos) r.size = 0;
        }
    } else if (status == 200) {
        r.size = cl.empty() ? 0 : strtoull(cl.c_str(), nullptr, 10);
        r.resumable = util::icontains(ar, "bytes") && r.size > 0;
    } else {
        r.error = "Unexpected response (HTTP " + std::to_string(status) + ")";
        return r;
    }
    r.final_url = url;
    r.ok = true;
    return r;
}

bool Engine::http_get(const std::string& url, const Settings& cfg, size_t max_bytes, std::string& out, std::string& err) {
    out.clear();
    if (!util::is_http_url(url)) { err = "Invalid address"; return false; }
    HttpHandles h;
    if (!make_request(cfg, url, "", "", "", "", h, err)) return false;
    DWORD status = 0;
    query_status(h.request, status);
    if (status >= 400) { err = http_error_text(status); return false; }
    std::vector<char> buf(32 * 1024);
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(h.request, &avail)) { err = "Connection lost"; return false; }
        if (avail == 0) break;
        DWORD want = std::min<DWORD>(avail, (DWORD)buf.size());
        DWORD got = 0;
        if (!WinHttpReadData(h.request, buf.data(), want, &got)) { err = "Connection lost"; return false; }
        if (got == 0) break;
        out.append(buf.data(), got);
        if (out.size() >= max_bytes) break;
    }
    return true;
}
