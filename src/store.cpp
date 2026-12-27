#include "store.h"
#include "util.h"
#include <sstream>
#include <cstdio>
#include <cstdlib>

namespace Store {

std::string settings_path() { return util::path_join(util::app_data_dir(), "settings.ini"); }
std::string downloads_path() { return util::path_join(util::app_data_dir(), "downloads.dat"); }
std::string state_dir() {
    std::string d = util::path_join(util::app_data_dir(), "state");
    util::ensure_dir(d);
    return d;
}

static bool bval(const std::map<std::string, std::string>& m, const std::string& k, bool def) {
    auto it = m.find(k);
    if (it == m.end()) return def;
    return it->second == "1" || it->second == "true";
}
static int ival(const std::map<std::string, std::string>& m, const std::string& k, int def) {
    auto it = m.find(k);
    if (it == m.end()) return def;
    return atoi(it->second.c_str());
}
static uint64_t u64val(const std::map<std::string, std::string>& m, const std::string& k, uint64_t def) {
    auto it = m.find(k);
    if (it == m.end()) return def;
    return strtoull(it->second.c_str(), nullptr, 10);
}
static double dval(const std::map<std::string, std::string>& m, const std::string& k, double def) {
    auto it = m.find(k);
    if (it == m.end()) return def;
    return atof(it->second.c_str());
}
static std::string sval(const std::map<std::string, std::string>& m, const std::string& k, const std::string& def = "") {
    auto it = m.find(k);
    return it == m.end() ? def : it->second;
}

void load_settings(Settings& s) {
    std::string data = util::read_text_file(settings_path());
    if (data.empty()) return;
    std::map<std::string, std::string> m;
    std::istringstream ss(data);
    std::string line;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == '[') continue;
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        m[line.substr(0, eq)] = line.substr(eq + 1);
    }
    s.launch_on_startup = bval(m, "general.launch_on_startup", s.launch_on_startup);
    s.clipboard_monitor = bval(m, "general.clipboard_monitor", s.clipboard_monitor);
    s.confirm_delete = bval(m, "general.confirm_delete", s.confirm_delete);
    s.delete_for_good = bval(m, "general.delete_for_good", s.delete_for_good);
    s.keep_stats = bval(m, "general.keep_stats", s.keep_stats);
    s.minimize_to_tray = bval(m, "general.minimize_to_tray", s.minimize_to_tray);
    s.close_to_tray = bval(m, "general.close_to_tray", s.close_to_tray);
    s.tray_icon = bval(m, "general.tray_icon", s.tray_icon);
    s.dark_mode_support = bval(m, "general.dark_mode_support", s.dark_mode_support);
    s.always_dark = bval(m, "general.always_dark", s.always_dark);
    s.show_categories = bval(m, "general.show_categories", s.show_categories);
    s.preview_pane = bval(m, "general.preview_pane", s.preview_pane);
    s.toolbar_small = bval(m, "general.toolbar_small", s.toolbar_small);
    s.mini_mode = bval(m, "general.mini_mode", s.mini_mode);
    s.drop_target = bval(m, "general.drop_target", s.drop_target);
    s.mv2_extensions = bval(m, "general.mv2_extensions", s.mv2_extensions);
    s.advanced_integration = bval(m, "general.advanced_integration", s.advanced_integration);
    s.keep_private_downloads = bval(m, "general.keep_private_downloads", s.keep_private_downloads);
    s.tray_panel = bval(m, "general.tray_panel", s.tray_panel);
    s.crash_send = bval(m, "general.crash_send", s.crash_send);
    s.show_hide_hotkey = sval(m, "general.show_hide_hotkey", s.show_hide_hotkey);
    s.capture_opened = bval(m, "general.capture_opened", s.capture_opened);
    s.capture_bypass_key = sval(m, "general.capture_bypass_key", s.capture_bypass_key);
    {
        std::string bl = sval(m, "general.browsers", "");
        if (!bl.empty()) {
            s.browsers.clear();
            for (auto& item : util::split(bl, ';')) {
                auto eq = item.rfind('=');
                if (eq == std::string::npos) continue;
                std::string name = item.substr(0, eq);
                if (name.empty()) continue;
                s.browsers.push_back({name, item.substr(eq + 1) == "1"});
            }
        }
    }
    s.language = sval(m, "general.language", s.language);

    s.default_dir = util::normalize_path(sval(m, "downloads.default_dir", s.default_dir));
    s.max_concurrent = ival(m, "downloads.max_concurrent", s.max_concurrent);
    s.connections = ival(m, "downloads.connections", s.connections);
    s.start_automatically = bval(m, "downloads.start_automatically", s.start_automatically);
    s.auto_start_on_add = bval(m, "downloads.auto_start_on_add", s.auto_start_on_add);
    s.show_progress_on_start = bval(m, "downloads.show_progress_on_start", s.show_progress_on_start);
    s.show_complete_dialog = bval(m, "downloads.show_complete_dialog", s.show_complete_dialog);
    s.complete_snooze_until = (long long)u64val(m, "downloads.complete_snooze_until", (uint64_t)s.complete_snooze_until);
    s.duplicate_action = ival(m, "downloads.duplicate_action", s.duplicate_action);
    if (s.duplicate_action < 0 || s.duplicate_action > 3) s.duplicate_action = 1;

    s.max_connections = ival(m, "connection.max_connections", s.max_connections);
    s.allow_more_than_32 = bval(m, "connection.allow_more_than_32", s.allow_more_than_32);
    s.retries = ival(m, "connection.retries", s.retries);
    s.limit_enabled = bval(m, "connection.limit_enabled", s.limit_enabled);
    s.limit_mb = ival(m, "connection.limit_mb", s.limit_mb);
    s.limit_hours = ival(m, "connection.limit_hours", s.limit_hours);

    s.speed_limit_on = bval(m, "speed.limit_on", s.speed_limit_on);
    s.speed_limit_kbps = ival(m, "speed.limit_kbps", s.speed_limit_kbps);
    s.torrent_listen = bval(m, "torrent.listen", s.torrent_listen);
    s.torrent_port = ival(m, "torrent.port", s.torrent_port);
    s.torrent_dht = bval(m, "torrent.dht", s.torrent_dht);
    s.torrent_lsd = bval(m, "torrent.lsd", s.torrent_lsd);
    s.torrent_seed = bval(m, "torrent.seed", s.torrent_seed);
    s.torrent_ratio = dval(m, "torrent.ratio", s.torrent_ratio);
    s.torrent_seed_minutes = ival(m, "torrent.seed_minutes", s.torrent_seed_minutes);
    s.torrent_upload_kbps = ival(m, "torrent.upload_kbps", s.torrent_upload_kbps);
    s.torrent_max_peers = ival(m, "torrent.max_peers", s.torrent_max_peers);
    s.torrent_in_order = bval(m, "torrent.in_order", s.torrent_in_order);
    s.torrent_create_folder = bval(m, "torrent.create_folder", s.torrent_create_folder);
    s.torrent_excluded = sval(m, "torrent.excluded", s.torrent_excluded);

    s.proxy_mode = ival(m, "proxy.mode", s.proxy_mode);
    s.proxy_host = sval(m, "proxy.host", s.proxy_host);
    s.proxy_port = sval(m, "proxy.port", s.proxy_port);
    s.proxy_user = sval(m, "proxy.user", s.proxy_user);
    s.proxy_pass = sval(m, "proxy.pass", s.proxy_pass);

    s.sounds_enabled = bval(m, "sounds.enabled", s.sounds_enabled);
    s.sound_complete = bval(m, "sounds.complete", s.sound_complete);
    s.sound_fail = bval(m, "sounds.fail", s.sound_fail);
    s.sound_queue = bval(m, "sounds.queue", s.sound_queue);

    for (auto& kv : m) {
        if (util::starts_with(kv.first, "category.") && util::ends_with(kv.first, ".dir")) {
            std::string cat = kv.first.substr(9, kv.first.size() - 9 - 4);
            s.category_dirs[cat] = util::normalize_path(kv.second);
        } else if (util::starts_with(kv.first, "filetypes.")) {
            std::string cat = kv.first.substr(10);
            std::vector<std::string> exts;
            for (auto& e : util::split(kv.second, ',')) {
                std::string t = util::trim(e);
                if (!t.empty()) exts.push_back(util::lower(t));
            }
            s.file_types[cat] = exts;
        } else if (util::starts_with(kv.first, "login.")) {
            auto parts = util::split(kv.second, '\x1f');
            if (parts.size() >= 3) s.logins.push_back({parts[0], parts[1], parts[2]});
        }
    }

    s.sched_enabled = bval(m, "sched.enabled", s.sched_enabled);
    s.sched_start_at = bval(m, "sched.start_at", s.sched_start_at);
    s.sched_start_hour = ival(m, "sched.start_hour", s.sched_start_hour);
    s.sched_start_min = ival(m, "sched.start_min", s.sched_start_min);
    s.sched_days_mask = ival(m, "sched.days_mask", s.sched_days_mask);
    s.sched_stop_at = bval(m, "sched.stop_at", s.sched_stop_at);
    s.sched_stop_hour = ival(m, "sched.stop_hour", s.sched_stop_hour);
    s.sched_stop_min = ival(m, "sched.stop_min", s.sched_stop_min);
    s.sched_retries = bval(m, "sched.retries", s.sched_retries);
    s.sched_retry_count = ival(m, "sched.retry_count", s.sched_retry_count);
    s.sched_open_file = bval(m, "sched.open_file", s.sched_open_file);
    s.sched_open_path = util::normalize_path(sval(m, "sched.open_path", s.sched_open_path));
    s.sched_exit_when_done = bval(m, "sched.exit_when_done", s.sched_exit_when_done);
    s.sched_shutdown = bval(m, "sched.shutdown", s.sched_shutdown);
    s.sched_start_on_app = bval(m, "sched.start_on_app", s.sched_start_on_app);

    std::string vis = sval(m, "columns.visible");
    if (!vis.empty()) {
        auto parts = util::split(vis, ',');
        for (int i = 0; i < 17 && i < (int)parts.size(); i++) s.col_visible[i] = parts[i] == "1";
    }
    std::string widths = sval(m, "columns.widths");
    if (!widths.empty()) {
        auto parts = util::split(widths, ',');
        for (int i = 0; i < 17 && i < (int)parts.size(); i++) {
            float w = (float)atof(parts[i].c_str());
            if (w >= 16.0f && w <= 4000.0f) s.col_width[i] = w;
        }
    }
    if (ival(m, "columns.version", 0) < 2) {
        s.col_visible[6] = true;
        s.col_visible[7] = true;
        s.col_width[0] = 130.0f;
        s.col_width[1] = 20.0f;
        s.col_width[2] = 68.0f;
        s.col_width[3] = 136.0f;
        s.col_width[4] = 74.0f;
        s.col_width[5] = 90.0f;
        s.col_width[6] = 150.0f;
        s.col_width[7] = 172.0f;
        s.col_width[9] = 72.0f;
    }
    s.sort_col = ival(m, "columns.sort_col", s.sort_col);
    s.sort_asc = bval(m, "columns.sort_asc", s.sort_asc);
    if (s.sort_col < 0 || s.sort_col >= 17) s.sort_col = 9;

    s.win_x = ival(m, "window.x", s.win_x);
    s.win_y = ival(m, "window.y", s.win_y);
    s.win_w = ival(m, "window.w", s.win_w);
    s.win_h = ival(m, "window.h", s.win_h);
    s.win_maximized = ival(m, "window.maximized", s.win_maximized);

    s.stat_total_bytes = u64val(m, "stats.total_bytes", s.stat_total_bytes);
    s.stat_files = u64val(m, "stats.files", s.stat_files);
    s.stat_sessions = u64val(m, "stats.sessions", s.stat_sessions);

    std::string hist = sval(m, "url_history");
    if (!hist.empty()) {
        for (auto& h : util::split(hist, '\x1f')) if (!h.empty()) s.url_history.push_back(h);
    }
}

void save_settings(const Settings& s) {
    std::ostringstream o;
    auto B = [&](const char* k, bool v) { o << k << "=" << (v ? "1" : "0") << "\n"; };
    auto I = [&](const char* k, int v) { o << k << "=" << v << "\n"; };
    auto U = [&](const char* k, uint64_t v) { o << k << "=" << v << "\n"; };
    auto S = [&](const char* k, const std::string& v) { o << k << "=" << v << "\n"; };
    B("general.launch_on_startup", s.launch_on_startup);
    B("general.clipboard_monitor", s.clipboard_monitor);
    B("general.confirm_delete", s.confirm_delete);
    B("general.delete_for_good", s.delete_for_good);
    B("general.keep_stats", s.keep_stats);
    B("general.minimize_to_tray", s.minimize_to_tray);
    B("general.close_to_tray", s.close_to_tray);
    B("general.tray_icon", s.tray_icon);
    B("general.dark_mode_support", s.dark_mode_support);
    B("general.always_dark", s.always_dark);
    B("general.show_categories", s.show_categories);
    B("general.preview_pane", s.preview_pane);
    B("general.toolbar_small", s.toolbar_small);
    B("general.mini_mode", s.mini_mode);
    B("general.drop_target", s.drop_target);
    B("general.mv2_extensions", s.mv2_extensions);
    B("general.advanced_integration", s.advanced_integration);
    B("general.keep_private_downloads", s.keep_private_downloads);
    B("general.tray_panel", s.tray_panel);
    B("general.crash_send", s.crash_send);
    S("general.show_hide_hotkey", s.show_hide_hotkey);
    B("general.capture_opened", s.capture_opened);
    S("general.capture_bypass_key", s.capture_bypass_key);
    {
        std::string bl;
        for (auto& b : s.browsers) {
            if (!bl.empty()) bl += ";";
            bl += b.first + "=" + (b.second ? "1" : "0");
        }
        S("general.browsers", bl);
    }
    S("general.language", s.language);
    S("downloads.default_dir", s.default_dir);
    I("downloads.max_concurrent", s.max_concurrent);
    I("downloads.connections", s.connections);
    B("downloads.start_automatically", s.start_automatically);
    B("downloads.auto_start_on_add", s.auto_start_on_add);
    B("downloads.show_progress_on_start", s.show_progress_on_start);
    B("downloads.show_complete_dialog", s.show_complete_dialog);
    S("downloads.complete_snooze_until", std::to_string(s.complete_snooze_until));
    I("downloads.duplicate_action", s.duplicate_action);
    I("connection.max_connections", s.max_connections);
    B("connection.allow_more_than_32", s.allow_more_than_32);
    I("connection.retries", s.retries);
    B("connection.limit_enabled", s.limit_enabled);
    I("connection.limit_mb", s.limit_mb);
    I("connection.limit_hours", s.limit_hours);
    B("speed.limit_on", s.speed_limit_on);
    I("speed.limit_kbps", s.speed_limit_kbps);
    B("torrent.listen", s.torrent_listen);
    I("torrent.port", s.torrent_port);
    B("torrent.dht", s.torrent_dht);
    B("torrent.lsd", s.torrent_lsd);
    B("torrent.seed", s.torrent_seed);
    o << "torrent.ratio=" << s.torrent_ratio << "\n";
    I("torrent.seed_minutes", s.torrent_seed_minutes);
    I("torrent.upload_kbps", s.torrent_upload_kbps);
    I("torrent.max_peers", s.torrent_max_peers);
    B("torrent.in_order", s.torrent_in_order);
    B("torrent.create_folder", s.torrent_create_folder);
    S("torrent.excluded", s.torrent_excluded);
    I("proxy.mode", s.proxy_mode);
    S("proxy.host", s.proxy_host);
    S("proxy.port", s.proxy_port);
    S("proxy.user", s.proxy_user);
    S("proxy.pass", s.proxy_pass);
    B("sounds.enabled", s.sounds_enabled);
    B("sounds.complete", s.sound_complete);
    B("sounds.fail", s.sound_fail);
    B("sounds.queue", s.sound_queue);
    for (auto& kv : s.category_dirs) if (!kv.second.empty()) S(("category." + kv.first + ".dir").c_str(), kv.second);
    for (auto& kv : s.file_types) S(("filetypes." + kv.first).c_str(), util::join(kv.second, ","));
    for (size_t i = 0; i < s.logins.size(); i++) {
        std::string v = s.logins[i].host + "\x1f" + s.logins[i].user + "\x1f" + s.logins[i].pass;
        S(("login." + std::to_string(i)).c_str(), v);
    }
    B("sched.enabled", s.sched_enabled);
    B("sched.start_at", s.sched_start_at);
    I("sched.start_hour", s.sched_start_hour);
    I("sched.start_min", s.sched_start_min);
    I("sched.days_mask", s.sched_days_mask);
    B("sched.stop_at", s.sched_stop_at);
    I("sched.stop_hour", s.sched_stop_hour);
    I("sched.stop_min", s.sched_stop_min);
    B("sched.retries", s.sched_retries);
    I("sched.retry_count", s.sched_retry_count);
    B("sched.open_file", s.sched_open_file);
    S("sched.open_path", s.sched_open_path);
    B("sched.exit_when_done", s.sched_exit_when_done);
    B("sched.shutdown", s.sched_shutdown);
    B("sched.start_on_app", s.sched_start_on_app);
    std::string vis, widths;
    for (int i = 0; i < 17; i++) {
        if (i) { vis += ","; widths += ","; }
        vis += s.col_visible[i] ? "1" : "0";
        char buf[32]; snprintf(buf, sizeof(buf), "%.0f", s.col_width[i]);
        widths += buf;
    }
    S("columns.visible", vis);
    S("columns.widths", widths);
    I("columns.version", 2);
    I("columns.sort_col", s.sort_col);
    B("columns.sort_asc", s.sort_asc);
    I("window.x", s.win_x);
    I("window.y", s.win_y);
    I("window.w", s.win_w);
    I("window.h", s.win_h);
    I("window.maximized", s.win_maximized);
    U("stats.total_bytes", s.stat_total_bytes);
    U("stats.files", s.stat_files);
    U("stats.sessions", s.stat_sessions);
    S("url_history", util::join(s.url_history, "\x1f"));
    util::write_text_file(settings_path(), o.str());
}

std::vector<Download> load_downloads() {
    return parse_downloads(util::read_text_file(downloads_path()));
}

std::vector<Download> parse_downloads(const std::string& data) {
    std::vector<Download> out;
    if (data.empty()) return out;
    std::istringstream ss(data);
    std::string line;
    bool first = true;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (first) { first = false; if (line == "IDM-DOWNLOADS-1") continue; }
        auto f = util::split(line, '\t');
        if (f.size() < 20) continue;
        for (auto& x : f) x = util::unescape_field(x);
        Download d;
        d.id = strtoull(f[0].c_str(), nullptr, 10);
        d.url = f[1];
        d.final_url = f[2];
        d.file_name = f[3];
        d.save_dir = util::normalize_path(f[4]);
        d.category = f[5];
        d.queue = f[6];
        d.description = f[7];
        d.login = f[8];
        d.password = f[9];
        d.referer = f[10];
        d.size = strtoull(f[11].c_str(), nullptr, 10);
        d.status = atoi(f[12].c_str());
        d.error = f[13];
        d.resumable = f[14] == "1";
        d.conn_wanted = atoi(f[15].c_str());
        d.added_at = (time_t)strtoll(f[16].c_str(), nullptr, 10);
        d.completed_at = (time_t)strtoll(f[17].c_str(), nullptr, 10);
        d.active_ms = strtoull(f[18].c_str(), nullptr, 10);
        d.is_torrent = f[19] == "1";
        d.downloaded_snapshot = f.size() > 20 ? strtoull(f[20].c_str(), nullptr, 10) : 0;
        d.torrent_file = f.size() > 21 ? util::normalize_path(f[21]) : "";
        d.torrent_name = f.size() > 22 ? f[22] : "";
        d.torrent_uploaded = f.size() > 23 ? strtoull(f[23].c_str(), nullptr, 10) : 0;
        d.torrent_ratio = f.size() > 24 ? atof(f[24].c_str()) : 0;
        d.torrent_phase = f.size() > 25 ? atoi(f[25].c_str()) : 0;
        d.torrent_in_order = f.size() > 26 ? f[26] == "1" : false;
        d.torrent_subfolder = f.size() > 27 ? f[27] == "1" : true;
        d.rename_on_complete = f.size() > 28 ? f[28] : "";
        d.show_complete_dialog = f.size() > 29 ? f[29] == "1" : true;
        d.hang_up = f.size() > 30 ? f[30] == "1" : false;
        d.exit_when_done = f.size() > 31 ? f[31] == "1" : false;
        d.turn_off_on = f.size() > 32 ? f[32] == "1" : false;
        d.turn_off = f.size() > 33 ? atoi(f[33].c_str()) : 0;
        d.force_close = f.size() > 34 ? f[34] == "1" : false;
        d.speed_limit_kbps = f.size() > 35 ? atoi(f[35].c_str()) : 0;
        d.last_try_at = f.size() > 36 ? (time_t)strtoll(f[36].c_str(), nullptr, 10) : 0;
        if (d.status == (int)DStatus::Connecting || d.status == (int)DStatus::Downloading) d.status = (int)DStatus::Queued;
        if (d.status == (int)DStatus::Complete) d.downloaded_snapshot = d.size;
        if (d.file_name.empty()) d.file_name = util::url_filename(d.url);
        if (d.save_dir.empty()) d.save_dir = util::downloads_dir();
        if (d.queue.empty()) d.queue = "Main download queue";
        if (d.conn_wanted <= 0) d.conn_wanted = 8;
        out.push_back(d);
    }
    return out;
}

void save_downloads(const std::vector<Download>& items) {
    util::write_text_file(downloads_path(), serialize_downloads(items));
}

std::string serialize_downloads(const std::vector<Download>& items) {
    std::ostringstream o;
    o << "IDM-DOWNLOADS-1\n";
    for (auto& d : items) {
        char ratio_buf[32];
        snprintf(ratio_buf, sizeof(ratio_buf), "%.4f", d.torrent_ratio);
        std::string fields[37] = {
            std::to_string(d.id), d.url, d.final_url, d.file_name, d.save_dir, d.category, d.queue,
            d.description, d.login, d.password, d.referer, std::to_string(d.size),
            std::to_string(d.status), d.error, d.resumable ? "1" : "0", std::to_string(d.conn_wanted),
            std::to_string((long long)d.added_at), std::to_string((long long)d.completed_at),
            std::to_string(d.active_ms), d.is_torrent ? "1" : "0", std::to_string(d.downloaded_snapshot),
            d.torrent_file, d.torrent_name, std::to_string(d.torrent_uploaded), ratio_buf,
            std::to_string(d.torrent_phase), d.torrent_in_order ? "1" : "0", d.torrent_subfolder ? "1" : "0",
            d.rename_on_complete, d.show_complete_dialog ? "1" : "0", d.hang_up ? "1" : "0",
            d.exit_when_done ? "1" : "0", d.turn_off_on ? "1" : "0", std::to_string(d.turn_off),
            d.force_close ? "1" : "0", std::to_string(d.speed_limit_kbps),
            std::to_string((long long)d.last_try_at)
        };
        for (int i = 0; i < 37; i++) {
            if (i) o << "\t";
            o << util::escape_field(fields[i]);
        }
        o << "\n";
    }
    return o.str();
}

bool save_segments(const Download& d) {
    std::ostringstream o;
    o << "IDMSTATE-1\n";
    o << d.size << "\n";
    o << d.resumable << "\n";
    o << d.segments.size() << "\n";
    for (auto& s : d.segments) {
        o << s.start << " " << s.end << " " << s.pos << " " << s.state << "\n";
    }
    std::string path = util::path_join(state_dir(), std::to_string(d.id) + ".state");
    return util::write_text_file(path, o.str());
}

bool load_segments(Download& d) {
    std::string path = util::path_join(state_dir(), std::to_string(d.id) + ".state");
    std::string data = util::read_text_file(path);
    if (data.empty()) return false;
    std::istringstream ss(data);
    std::string line;
    if (!std::getline(ss, line) || line != "IDMSTATE-1") return false;
    uint64_t size = 0; int resumable = 0; size_t n = 0;
    if (!std::getline(ss, line)) return false;
    size = strtoull(line.c_str(), nullptr, 10);
    if (!std::getline(ss, line)) return false;
    resumable = atoi(line.c_str());
    if (!std::getline(ss, line)) return false;
    n = (size_t)strtoull(line.c_str(), nullptr, 10);
    if (n == 0 || n > 4096) return false;
    std::vector<Segment> segs;
    for (size_t i = 0; i < n; i++) {
        if (!std::getline(ss, line)) return false;
        unsigned long long a = 0, b = 0, c = 0; int st = 0;
        if (sscanf(line.c_str(), "%llu %llu %llu %d", &a, &b, &c, &st) < 4) return false;
        Segment s; s.start = a; s.end = b; s.pos = c; s.state = st;
        segs.push_back(s);
    }
    d.size = size;
    d.resumable = resumable != 0;
    d.segments = segs;
    return true;
}

void remove_segments(const Download& d) {
    std::string path = util::path_join(state_dir(), std::to_string(d.id) + ".state");
    util::delete_file(path);
}

} // namespace Store
