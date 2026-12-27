#pragma once
#include <string>
#include <vector>
#include <map>
#include <cstdint>
#include <ctime>
#include <memory>
#include <atomic>
#include <functional>
#include <utility>

enum class DStatus : int {
    Queued = 0,
    Connecting = 1,
    Downloading = 2,
    Paused = 3,
    Complete = 4,
    Error = 5,
};

struct Segment {
    uint64_t start = 0;
    uint64_t end = 0;   // inclusive; UINT64_MAX for unknown length
    uint64_t pos = 0;   // next byte to fetch
    int state = 0;      // 0 pending, 1 active, 2 done, 3 error
    std::string info;
};

struct Task;

struct Download {
    uint64_t id = 0;
    std::string url;
    std::string final_url;
    std::string file_name;
    std::string save_dir;
    std::string category = "General";
    std::string queue = "Main download queue";
    std::string description;
    std::string login;
    std::string password;
    std::string referer;
    uint64_t size = 0;
    int status = (int)DStatus::Queued;
    std::string error;
    bool resumable = false;
    int conn_wanted = 8;
    time_t added_at = 0;
    time_t completed_at = 0;
    time_t last_try_at = 0;
    uint64_t active_ms = 0;
    double speed = 0;
    double avg_speed = 0;
    bool is_torrent = false;
    bool file_missing = false;
    std::string torrent_file;
    std::string torrent_name;
    uint64_t torrent_uploaded = 0;
    double torrent_ratio = 0;
    int torrent_phase = 0;
    int torrent_peers = 0;
    int torrent_seeds = 0;
    double torrent_up_speed = 0;
    bool torrent_in_order = false;
    bool torrent_create_folder = true;
    std::string torrent_excluded;
    bool torrent_subfolder = true;
    uint64_t downloaded_snapshot = 0;
    std::vector<Segment> segments;
    std::string rename_on_complete;
    bool show_complete_dialog = true;
    bool hang_up = false;
    bool exit_when_done = false;
    bool turn_off_on = false;
    int turn_off = 0;
    bool force_close = false;
    int speed_limit_kbps = 0;

    // runtime only
    std::shared_ptr<Task> task;
    uint64_t last_tick_bytes = 0;
    double last_tick_time = 0;
    bool scheduler_started = false;
    bool overwrite_existing = false;

    uint64_t downloaded() const {
        uint64_t sum = 0;
        for (auto& s : segments) sum += (s.pos > s.start ? s.pos - s.start : 0);
        return sum;
    }
    double progress() const {
        if (status == (int)DStatus::Complete) return 1.0;
        if (size > 0) {
            uint64_t done = is_torrent ? downloaded_snapshot : downloaded();
            double p = (double)done / (double)size;
            return p < 0 ? 0 : (p > 1 ? 1 : p);
        }
        return 0.0;
    }
    std::string final_path() const;
    std::string part_path() const;
    std::string state_path() const;
    bool is_active() const { return status == (int)DStatus::Connecting || status == (int)DStatus::Downloading; }
    bool is_finished() const { return status == (int)DStatus::Complete; }
};

struct SiteLogin {
    std::string host;
    std::string user;
    std::string pass;
};

struct Settings {
    // General
    bool launch_on_startup = false;
    bool clipboard_monitor = true;
    bool confirm_delete = true;
    bool delete_for_good = false;
    bool keep_stats = true;
    bool minimize_to_tray = false;
    bool close_to_tray = true;
    bool tray_icon = true;
    bool dark_mode_support = true;
    bool always_dark = false;
    bool show_categories = true;
    bool preview_pane = false;
    bool toolbar_small = false;
    bool mini_mode = false;
    bool drop_target = true;
    std::string language = "en";

    // Browser / system integration
    bool mv2_extensions = false;
    bool advanced_integration = true;
    bool keep_private_downloads = true;
    bool tray_panel = true;
    bool crash_send = false;
    std::string show_hide_hotkey;
    std::vector<std::pair<std::string, bool>> browsers;
    bool capture_opened = false;
    std::string capture_bypass_key = "Alt";

    // Downloads
    std::string default_dir;
    int max_concurrent = 3;
    int connections = 8;
    bool start_automatically = true;
    bool auto_start_on_add = true;
    bool show_progress_on_start = true;
    bool show_complete_dialog = true;
    long long complete_snooze_until = 0;
    int duplicate_action = 1; // 0 ask, 1 numbered name, 2 overwrite, 3 skip

    // Connection
    int max_connections = 8;
    bool allow_more_than_32 = false;
    int retries = 2;
    bool limit_enabled = false;
    int limit_mb = 200;
    int limit_hours = 5;

    // Speed limiter
    bool speed_limit_on = false;
    int speed_limit_kbps = 0;

    // Torrent
    bool torrent_listen = true;
    int torrent_port = 0;
    bool torrent_dht = true;
    bool torrent_lsd = true;
    bool torrent_seed = true;
    double torrent_ratio = 1.0;
    int torrent_seed_minutes = 0;
    int torrent_upload_kbps = 0;
    int torrent_max_peers = 50;
    bool torrent_in_order = false;
    bool torrent_create_folder = true;
    std::string torrent_excluded;

    // Proxy
    int proxy_mode = 0; // 0 none, 1 system, 2 http, 3 socks4, 4 socks5
    std::string proxy_host;
    std::string proxy_port;
    std::string proxy_user;
    std::string proxy_pass;

    // Sounds
    bool sounds_enabled = true;
    bool sound_complete = true;
    bool sound_fail = true;
    bool sound_queue = true;

    // Categories & file types
    std::map<std::string, std::string> category_dirs;
    std::map<std::string, std::vector<std::string>> file_types;

    // Sites logins
    std::vector<SiteLogin> logins;

    // Scheduler
    bool sched_enabled = false;
    bool sched_start_at = false;
    int sched_start_hour = 23;
    int sched_start_min = 0;
    int sched_days_mask = 0x7F; // bit0 Sunday .. bit6 Saturday
    bool sched_stop_at = false;
    int sched_stop_hour = 7;
    int sched_stop_min = 30;
    bool sched_retries = false;
    int sched_retry_count = 10;
    bool sched_open_file = false;
    std::string sched_open_path;
    bool sched_exit_when_done = false;
    bool sched_shutdown = false;
    bool sched_start_on_app = false;

    // Columns
    bool col_visible[17];
    float col_width[17];
    int sort_col = 9; // Source
    bool sort_asc = true;

    // Window
    int win_x = -1, win_y = -1, win_w = 1040, win_h = 660;
    int win_maximized = 0;

    // Stats
    uint64_t stat_total_bytes = 0;
    uint64_t stat_files = 0;
    uint64_t stat_sessions = 0;

    // UI state
    std::vector<std::string> url_history;

    Settings();
};

namespace Model {

extern const char* kCategories[6];
extern const char* kAllCategories[7];
extern const char* kColumnTitles[17];
extern const int kDefaultVisible[17];
extern const float kDefaultWidths[17];
extern const int kColumnOrder[17];

std::string default_downloads_dir();
std::vector<std::pair<std::string, bool>> detect_browsers();
std::vector<std::string> all_categories(const Settings& s);
std::string category_dir(const Settings& s, const std::string& category);
std::string category_for_ext(const Settings& s, const std::string& ext);
std::string category_for_file(const Settings& s, const std::string& filename);
bool file_type_allowed(const Settings& s, const std::string& ext);
std::string file_type_icon(const std::string& filename);
std::string category_icon(const std::string& category);
std::string status_text(const Download& d);
std::string status_icon(const Download& d);
std::string queue_letter(const std::string& queue);
std::string column_title(int i);

} // namespace Model
