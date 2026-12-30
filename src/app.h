#pragma once
#include <windows.h>
#include "gdi.h"
#include "model.h"
#include "engine.h"
#include "torrent.h"
#include "theme.h"
#include "i18n.h"
#include <string>
#include <vector>
#include <atomic>
#include <mutex>
#include <thread>
#include <functional>

enum class Modal {
    None, AddUrl, FileInfo, Options, Scheduler, Grabber, Batch, Properties, Columns,
    Statistics, Language, About, Shortcuts, SpeedLimiter, AddTorrent, QueueName,
    CategoryEdit, Confirm, Find, Duplicate
};

struct Toast {
    std::string text;
    std::string url;
    double until = 0;
    int kind = 0; // 0 info, 1 complete, 2 error, 3 clipboard
    uint64_t id = 0;
};

struct GrabLink {
    std::string url;
    std::string name;
    std::string size_text;
    std::string status;
    bool selected = true;
    bool is_page = false;
};

struct TorrentNode {
    std::string name;
    std::string path;
    bool is_dir = false;
    int file_idx = -1;
    uint64_t size = 0;
    std::vector<int> children;
    bool open = true;
};

struct TorrentLookupState {
    std::mutex mu;
    bool done = false;
    bool ok = false;
    TorrentMeta meta;
    std::string error;
    std::atomic<bool> cancel{false};
    std::atomic<int> progress{0};
};

struct ProgressWin {
    uint64_t id = 0;
    int tab = 0;
    bool details = true;
    int limiter_kbps = 0;
    bool limiter_on = false;
    int on_complete = 0; // 0 do nothing, 1 open file, 2 open folder, 3 exit
    int ttab = 0; // torrent details tab: 0 files, 1 peers, 2 trackers, 3 pieces, 4 general
    bool open_win = true;
};

struct CompleteNotice {
    uint64_t id = 0;
    bool dont_show = false;
};

struct App {
    HWND hwnd = nullptr;
    Engine engine;
    Settings settings;
    std::vector<Download> items;
    std::vector<uint64_t> selection;
    uint64_t focused_id = 0;
    uint64_t last_click_id = 0;
    size_t last_click_index = 0;
    double last_click_time = 0;

    // view / tree
    std::string view = "All";
    bool cat_all_open = true;
    bool cat_unfinished_open = false;
    bool cat_finished_open = false;
    bool cat_queues_open = true;
    std::vector<std::string> custom_cats_open;
    double scroll_y = 0;
    double scroll_x = 0;
    double scroll_target_y = 0;
    double scroll_target_x = 0;
    int resize_col = -1;
    float resize_start_x = 0;
    float resize_start_w = 0;
    bool resize_active = false;
    int filter_col = -1;
    std::string col_filters[17];
    std::string find_query;
    bool find_name = true;
    bool find_desc = false;
    bool find_site = false;
    bool find_case = false;
    bool find_whole = false;
    int sort_col = 9;
    bool sort_asc = true;
    double last_frame_time = 0;
    double last_second = 0;
    double last_clip_check = 0;
    std::string last_clipboard;
    bool clipboard_primed = false;
    double last_sched_minute = -1;
    bool sched_started_queue = false;
    bool sched_triggered_start = false;
    bool sched_triggered_stop = false;
    bool window_focused = true;
    bool minimized = false;
    bool tray_added = false;
    bool force_quit = false;
    int hover_row = -1;

    // modal state
    Modal modal = Modal::None;
    Modal confirm_return = Modal::None;
    std::string confirm_text;
    std::function<void()> confirm_action;

    // Add URL
    std::string add_url, add_login, add_pass, add_error, add_dir;
    std::string add_suggested_name, add_suggested_url;
    bool add_auth = false;
    bool add_page_files = false;
    bool add_reading = false;
    bool add_history_open = false;
    bool add_focus = false;

    // File Info
    Download fi;
    std::string fi_error;
    bool fi_probing = false;
    std::atomic<bool> fi_probe_done{false};
    ProbeResult fi_probe;
    std::thread fi_thread;
    bool fi_has_login = false;
    bool fi_name_typed = false;
    bool fi_name_suggested = false;
    bool fi_cat_edited = false;
    bool fi_dir_edited = false;
    bool fi_remember = true;
    std::vector<std::string> recent_dirs;
    void cmd_fi_reprobe();

    // Options
    int opt_tab = 0;
    Settings opt_backup;
    int opt_login_sel = -1;
    std::string opt_login_host, opt_login_user, opt_login_pass;

    // Scheduler
    int sched_sel = 0;
    std::string sched_new_queue;
    bool sched_new_queue_open = false;

    // Grabber
    std::string grab_url, grab_filter, grab_error, grab_source, grab_package, grab_save_dir, grab_queue;
    std::vector<GrabLink> grab_links;
    bool grab_fetching = false;
    std::atomic<bool> grab_done{false};
    std::thread grab_thread;
    std::string grab_fetch_result;
    std::string grab_fetch_error;
    int grab_tab = 0;
    bool grab_extract = false, grab_delete_after = false;
    int grab_filter_idx = 0;

    // Batch
    int batch_mode = 0;
    std::string batch_template, batch_from, batch_to, batch_pad, batch_list, batch_error;

    // Properties
    uint64_t prop_id = 0;

    // Statistics
    // (uses settings stats + live engine)

    // Language
    std::string lang_choice;
    std::string lang_filter;
    std::string lang_selected;
    bool lang_scroll_to_sel = true;
    bool lang_focus = true;

    // Speed limiter
    bool limiter_on_tmp = false;
    int limiter_kbps_tmp = 0;

    // Add torrent
    std::string torrent_source, torrent_folder, torrent_rename, torrent_search;
    std::string torrent_error;
    TorrentMeta torrent_meta;
    bool torrent_has_meta = false;
    bool torrent_from_magnet = false;
    bool torrent_lookup_running = false;
    double torrent_lookup_started = 0;
    std::shared_ptr<TorrentLookupState> torrent_lookup;
    std::vector<bool> torrent_chosen;
    std::vector<int> torrent_prio;
    std::vector<TorrentNode> torrent_nodes;
    std::vector<int> torrent_roots;
    bool torrent_create_subfolder = true;
    bool torrent_in_order = false;
    bool torrent_folder_edited = false;
    bool torrent_focus = false;
    bool torrent_excluded_open = false;
    std::string torrent_excluded_edit;

    // Queue name / category edit
    std::string queue_name_input;
    std::string cat_name_input, cat_ext_input, cat_dir_input;
    bool cat_edit_existing = false;
    std::string cat_edit_original;

    // Progress windows
    std::vector<ProgressWin> progress_wins;
    std::vector<CompleteNotice> complete_notices;
    bool complete_snooze_restart = false;
    void snooze_complete(int choice);
    void run_when_done(const Download& d);
    std::map<uint64_t, int> prev_status;
    bool startup_snapshot_done = false;

    // Duplicate file prompt
    uint64_t dup_id = 0;
    std::string dup_name;

    // toasts
    std::vector<Toast> toasts;

    // drag & drop overlay
    bool drag_hover = false;
    bool wants_quit = false;
    std::string ctx_cat, ctx_queue;
    uint64_t ctx_row_id = 0;
    bool drag_vscroll = false, drag_hscroll = false;
    float drag_start_mouse = 0, drag_start_scroll = 0;
    bool tray_hint_shown = false;
    bool first_frame = true;
    double start_time = 0;
    std::map<uint64_t, int> sched_retries_done;
    bool shutdown_triggered = false;

    // methods
    App();
    void init(HWND h);
    void frame();
    void shutdown();
    void on_close_requested();
    void handle_dropped_files(const std::vector<std::string>& paths);
    void handle_dropped_text(const std::string& text);
    void handle_command_line(const std::vector<std::string>& args);
    void handle_incoming_url(const std::string& url, const std::string& name);
    void show_main_window();
    void toggle_main_window();
    void quit();

    // commands
    void cmd_add_url(const std::string& prefill = "");
    void cmd_add_url_ok();
    void cmd_file_info_ok(bool start_now);
    void cmd_open_torrent();
    void cmd_add_magnet();
    void cmd_torrent_reset();
    void cmd_torrent_lookup();
    void cmd_torrent_stop_lookup();
    void torrent_poll_lookup();
    void cmd_torrent_add(bool start_now);
    void torrent_build_tree();
    void torrent_apply_excluded();
    void torrent_toggle_node(int node, bool value);
    void torrent_set_priority_node(int node, int prio);
    int torrent_node_state(int node); // 0 none, 1 some, 2 all
    std::string torrent_output_path(const Download& d) const;
    void reveal_download(const Download& d);
    void cmd_batch();
    void cmd_batch_clipboard();
    void cmd_grabber(const std::string& url = "", const std::string& source = "");
    void cmd_options();
    void cmd_scheduler();
    void cmd_columns();
    void cmd_statistics();
    void cmd_language();
    void cmd_about();
    void cmd_shortcuts();
    void cmd_speed_limiter();
    void cmd_find();
    void cmd_find_next();
    void cmd_properties(uint64_t id);
    void cmd_remove_selected(bool with_files);
    void cmd_delete_completed();
    void cmd_delete_missing();
    void cmd_resume_selected();
    void cmd_stop_selected();
    void cmd_stop_all();
    void cmd_redownload_selected();
    void cmd_select_all();
    void cmd_export_text();
    void cmd_export_clipboard();
    void cmd_export_backup();
    void cmd_import_text();
    void cmd_import_backup();
    void cmd_import_clipboard();
    void cmd_open_selected();
    void cmd_open_folder_selected();
    void cmd_copy_url_selected();
    void cmd_copy_path_selected();
    void cmd_move_to_queue(const std::string& q);
    void cmd_add_to_queue(const std::string& q);
    void cmd_start_queue(const std::string& q);
    void cmd_stop_queue(const std::string& q);
    void cmd_new_queue();
    void cmd_new_category(const std::string& edit_name = "");
    void cmd_confirm(const std::string& text, std::function<void()> action);
    void cmd_apply_settings();
    void cmd_theme_changed();
    void cmd_save();
    void cmd_probe_start(const Download& d, bool name_suggested = false);
    void cmd_grabber_fetch();
    void cmd_grabber_add(bool start_now);
    void cmd_batch_add();
    void cmd_add_download(Download d, bool start_now);
    void cmd_open_progress(uint64_t id);
    void cmd_toggle_tray();
    void cmd_tray_update();
    void cmd_apply_startup();

    // helpers
    std::vector<uint64_t> selected_ids();
    std::vector<uint64_t> target_ids();
    Download* find_item(uint64_t id);
    const Download* find_item(uint64_t id) const;
    bool in_view(const Download& d);
    std::vector<const Download*> visible_items();
    std::string current_view_title();
    std::string resolve_login_user(const std::string& url);
    std::string resolve_login_pass(const std::string& url);
    void add_history(const std::string& url);
    void toast(const std::string& text, int kind = 0, const std::string& url = "", uint64_t id = 0);
    void tick_scheduler();
    void tick_clipboard();
    void tick_events();
    void tick_toasts();
    bool is_animating();
    void logic_tick();
    void update_dark_theme();
    void open_progress_for(uint64_t id);
    void close_progress(uint64_t id);
    void apply_theme_for_window();
    void draw_menubar(float w);
    void draw_toolbar(float w);
    void draw_categories(float x, float y, float w, float h);
    void draw_list(float x, float y, float w, float h);
    void draw_preview(float x, float y, float w, float h);
    void draw_statusbar(float w, float h);
    void draw_toasts(float w, float h);
    void draw_dialogs();
    void draw_progress_windows();
    std::string progress_window_title(const Download& d, uint64_t id);
    void draw_progress_window_content(ProgressWin& pw, const Download& d);
    void draw_complete_notice(CompleteNotice& n, const Download& d);
    void finish_complete_notice(uint64_t id);
    void remove_complete_notice(uint64_t id);
    void draw_add_url();
    void draw_file_info();
    void draw_options();
    void draw_scheduler();
    void draw_grabber();
    void draw_batch();
    void draw_properties();
    void draw_columns();
    void draw_statistics();
    void draw_language();
    void draw_about();
    void draw_shortcuts();
    void draw_speed_limiter();
    void draw_add_torrent();
    void draw_queue_name();
    void draw_category_edit();
    void draw_confirm();
    void draw_duplicate();
    void draw_find();
    void draw_context_menu();
    bool begin_modal(const char* id, const char* title, GdiPoint size, bool* open);
    void end_modal();
    void close_modal();
    std::mutex fi_mutex;
    std::mutex grab_mutex;
    bool opt_dirty = false;
    void handle_shortcuts();
    void draw_drop_overlay();
    void draw_mini_mode();
};

extern App* g_app;
bool platform_tray_update(HWND hwnd, bool show);
void platform_set_dark_titlebar(HWND hwnd, bool dark);
void platform_shutdown_pc();
