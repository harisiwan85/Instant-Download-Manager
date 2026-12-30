#include "app.h"
#include "store.h"
#include "util.h"
#include "gdi.h"
#include "native_ui.h"

#include <dwmapi.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <ctime>

App* g_app = nullptr;

static const char* G_MIN = u8"\uE921";
static const char* G_MAX = u8"\uE922";
static const char* G_RESTORE = u8"\uE923";
static const char* G_CLOSE = u8"\uE8BB";
static const char* G_CHEV_DOWN = u8"\uE70D";
static const char* G_CHEV_RIGHT = u8"\uE76C";
static const char* G_CHEV_UP = u8"\uE70E";
static const char* G_FUNNEL = u8"\uE71C";
static const char* G_CHECK = u8"\uE73E";
static const char* G_SEARCH = u8"\uE721";

static double now_sec() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}


static void text_clipped(GdiCanvas* dl, GdiFont* font, GdiPoint pos, GdiColor col, const std::string& text, float max_w) {
    if (max_w <= 2) return;
    std::string s = Theme::Ellipsize(font, text, max_w);
    dl->AddText(font, font->FontSize, pos, col, s.c_str());
}

static void text_center(GdiCanvas* dl, GdiFont* font, GdiPoint center, GdiColor col, const std::string& text) {
    GdiPoint sz = Theme::MeasureText(font, text.c_str());
    dl->AddText(font, font->FontSize, GdiPoint(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f), col, text.c_str());
}

static void glyph_center(GdiCanvas* dl, GdiPoint center, GdiColor col, const char* glyph, float size = 0) {
    GdiFont* f = Theme::font_icons;
    float fs = size > 0 ? size : f->FontSize;
    GdiPoint sz = f->CalcTextSizeA(fs, FLT_MAX, 0, glyph);
    dl->AddText(f, fs, GdiPoint(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f), col, glyph);
}

App::App() {
    g_app = this;
}

void App::init(HWND h) {
    hwnd = h;
    Store::load_settings(settings);
    i18n::set_language(settings.language);
    sort_col = settings.sort_col;
    sort_asc = settings.sort_asc;
    if (settings.default_dir.empty()) settings.default_dir = Model::default_downloads_dir();
    if (settings.browsers.empty()) settings.browsers = Model::detect_browsers();
    engine.apply_settings(settings);
    engine.load_items(Store::load_downloads());
    items = engine.snapshot();
    update_dark_theme();
    start_time = now_sec();
    last_clipboard = util::clipboard_get();
    clipboard_primed = true;
    if (settings.sched_start_on_app) {
        engine.set_queue_running("Main download queue", true);
    }
    if (settings.tray_icon) cmd_tray_update();
}

void App::shutdown() {
    if (fi_thread.joinable()) fi_thread.join();
    if (grab_thread.joinable()) grab_thread.join();
    if (hwnd && IsWindow(hwnd) && !IsIconic(hwnd)) {
        WINDOWPLACEMENT wp{};
        wp.length = sizeof(wp);
        if (GetWindowPlacement(hwnd, &wp)) {
            if (wp.showCmd == SW_SHOWMAXIMIZED) {
                settings.win_maximized = 1;
            } else {
                settings.win_maximized = 0;
                RECT r = wp.rcNormalPosition;
                settings.win_x = r.left;
                settings.win_y = r.top;
                settings.win_w = r.right - r.left;
                settings.win_h = r.bottom - r.top;
            }
        }
    }
    settings.sort_col = sort_col;
    settings.sort_asc = sort_asc;
    Store::save_settings(settings);
    engine.shutdown();
}

void App::quit() {
    if (wants_quit) return;
    wants_quit = true;
    settings.sort_col = sort_col;
    settings.sort_asc = sort_asc;
    Store::save_settings(settings);
    engine.shutdown();
}

void App::on_close_requested() {
    if ((settings.close_to_tray || settings.tray_icon) && !force_quit) {
        if (settings.tray_icon && platform_tray_update(hwnd, true)) {
            ShowWindow(hwnd, SW_HIDE);
            return;
        }
    }
    quit();
}

static void force_foreground(HWND h) {
    if (!h) return;
    HWND fg = GetForegroundWindow();
    DWORD fg_tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD my_tid = GetCurrentThreadId();
    if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, TRUE);
    BringWindowToTop(h);
    SetForegroundWindow(h);
    SetActiveWindow(h);
    if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, FALSE);
}

void App::show_main_window() {
    ShowWindow(hwnd, SW_SHOW);
    ShowWindow(hwnd, SW_RESTORE);
    force_foreground(hwnd);
}

void App::toggle_main_window() {
    if (IsWindowVisible(hwnd) && !IsIconic(hwnd)) ShowWindow(hwnd, SW_HIDE);
    else show_main_window();
}

void App::cmd_save() {
    settings.sort_col = sort_col;
    settings.sort_asc = sort_asc;
    Store::save_settings(settings);
}

void App::update_dark_theme() {
    bool dark = settings.always_dark || (settings.dark_mode_support && util::system_prefers_dark());
    Theme::set_dark(dark);
    apply_theme_for_window();
    if (hwnd) platform_set_dark_titlebar(hwnd, dark);
}

void App::cmd_theme_changed() {
    update_dark_theme();
}

void App::apply_theme_for_window() {
    if (!hwnd) return;
    BOOL dark = Theme::C.dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    // rounded corners on Windows 11
    DWORD pref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33, &pref, sizeof(pref));
    COLORREF border = Theme::C.dark ? RGB(58, 60, 66) : RGB(208, 213, 221);
    DwmSetWindowAttribute(hwnd, 34, &border, sizeof(border));
}

void App::cmd_apply_settings() {
    if (settings.default_dir.empty()) settings.default_dir = Model::default_downloads_dir();
    if (!settings.allow_more_than_32) {
        if (settings.max_connections > 32) settings.max_connections = 32;
        if (settings.connections > 32) settings.connections = 32;
    }
    if (settings.max_connections < 1) settings.max_connections = 1;
    if (settings.connections < 1) settings.connections = 1;
    if (settings.max_concurrent < 1) settings.max_concurrent = 1;
    if (settings.retries < 0) settings.retries = 0;
    if (settings.speed_limit_kbps < 0) settings.speed_limit_kbps = 0;
    engine.apply_settings(settings);
    cmd_apply_startup();
    cmd_tray_update();
    update_dark_theme();
    cmd_save();
}

void App::cmd_apply_startup() {
    bool cur = util::get_startup();
    if (cur != settings.launch_on_startup) util::set_startup(settings.launch_on_startup);
}

void App::add_history(const std::string& url) {
    if (url.empty()) return;
    auto& h = settings.url_history;
    h.erase(std::remove(h.begin(), h.end(), url), h.end());
    h.insert(h.begin(), url);
    if (h.size() > 30) h.resize(30);
}

static void run_hidden(const std::wstring& cmd) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::wstring c = cmd;
    if (CreateProcessW(nullptr, &c[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

void App::snooze_complete(int choice) {
    if (choice == 3) {
        complete_snooze_restart = true;
        settings.complete_snooze_until = 0;
    } else {
        static const int secs[3] = {30 * 60, 60 * 60, 8 * 60 * 60};
        int s = (choice >= 0 && choice < 3) ? secs[choice] : 30 * 60;
        complete_snooze_restart = false;
        settings.complete_snooze_until = (long long)time(nullptr) + s;
    }
    cmd_save();
}

void App::run_when_done(const Download& d) {
    if (d.hang_up) run_hidden(L"rasdial /d");
    if (d.turn_off_on) {
        if (d.turn_off == 1) run_hidden(L"rundll32.exe powrprof.dll,SetSuspendState 0,1,0");
        else if (d.turn_off == 2) run_hidden(L"rundll32.exe powrprof.dll,SetSuspendState 1,1,0");
        else run_hidden(d.force_close ? L"shutdown /s /t 0 /f" : L"shutdown /s /t 0");
    }
    if (d.exit_when_done) quit();
}

void App::toast(const std::string& text, int kind, const std::string& url, uint64_t id) {
    Toast t;
    t.text = text;
    t.kind = kind;
    t.url = url;
    t.id = id;
    t.until = now_sec() + (kind == 3 ? 15.0 : 8.0);
    toasts.push_back(t);
    if (toasts.size() > 4) toasts.erase(toasts.begin());
}

std::vector<uint64_t> App::selected_ids() {
    return selection;
}

std::vector<uint64_t> App::target_ids() {
    if (!selection.empty()) return selection;
    if (focused_id) return {focused_id};
    return {};
}

Download* App::find_item(uint64_t id) {
    for (auto& d : items) if (d.id == id) return &d;
    return nullptr;
}
const Download* App::find_item(uint64_t id) const {
    for (auto& d : items) if (d.id == id) return &d;
    return nullptr;
}

bool App::in_view(const Download& d) {
    if (view == "All") return true;
    if (view == "Unfinished") return d.status != (int)DStatus::Complete;
    if (view == "Finished") return d.status == (int)DStatus::Complete;
    if (util::starts_with(view, "Queue:")) return d.queue == view.substr(6);
    if (util::starts_with(view, "Unfinished:")) return d.status != (int)DStatus::Complete && d.category == view.substr(11);
    if (util::starts_with(view, "Finished:")) return d.status == (int)DStatus::Complete && d.category == view.substr(9);
    return d.category == view;
}

std::string App::current_view_title() {
    if (view == "All") return T("All Downloads");
    if (view == "Unfinished") return T("Unfinished");
    if (view == "Finished") return T("Finished");
    if (util::starts_with(view, "Queue:")) return view.substr(6);
    if (util::starts_with(view, "Unfinished:")) return std::string(T("Unfinished / ")) + view.substr(11);
    if (util::starts_with(view, "Finished:")) return std::string(T("Finished / ")) + view.substr(9);
    return view;
}

static std::string cell_text(const Download& d, int col, int row_no) {
    switch (col) {
        case 0: return d.file_name;
        case 1: return Model::queue_letter(d.queue);
        case 2: return d.size > 0 ? util::fmt_bytes(d.size) : "";
        case 3: return Model::status_text(d);
        case 4: {
            if (d.is_active() && d.speed > 1 && d.size > 0) {
                uint64_t done = d.downloaded_snapshot;
                if (done < d.size) return util::fmt_time_left((double)(d.size - done) / d.speed);
            }
            return "";
        }
        case 5: return d.is_active() ? util::fmt_speed(d.speed) : "";
        case 6: return d.last_try_at > 0 ? util::fmt_date(d.last_try_at) : "";
        case 7: return d.description.empty() ? util::url_host(d.url) : d.description;
        case 8: return util::fmt_date(d.added_at);
        case 9: return d.is_torrent ? T("Torrent") : T("Web");
        case 10: return d.is_torrent ? std::to_string(d.torrent_peers) : "";
        case 11: {
            if (!d.is_torrent) return "";
            char buf[32];
            snprintf(buf, sizeof(buf), "%.2f", d.torrent_ratio);
            return buf;
        }
        case 12: return (d.is_torrent && d.torrent_up_speed > 0.5) ? util::fmt_speed(d.torrent_up_speed) : "";
        case 13: return d.save_dir;
        case 14: return d.active_ms > 0 ? util::fmt_duration(d.active_ms / 1000) : "";
        case 15: return d.avg_speed > 0.5 ? util::fmt_speed(d.avg_speed) : "";
        case 16: return std::to_string(row_no);
    }
    return "";
}

std::vector<const Download*> App::visible_items() {
    std::vector<const Download*> out;
    for (auto& d : items) {
        if (!in_view(d)) continue;
        if (!find_query.empty()) {
            auto match = [&](const std::string& s) -> bool {
                if (s.empty()) return false;
                if (find_case) {
                    if (find_whole) return s == find_query;
                    return s.find(find_query) != std::string::npos;
                }
                std::string ls = util::lower(s), lq = util::lower(find_query);
                if (find_whole) return ls == lq;
                return ls.find(lq) != std::string::npos;
            };
            bool hit = false;
            if (find_name && match(d.file_name)) hit = true;
            if (!hit && find_desc && match(d.description)) hit = true;
            if (!hit && find_site && (match(d.url) || match(d.referer) || match(util::url_host(d.url)))) hit = true;
            if (!hit) continue;
        }
        bool filtered = false;
        for (int c = 0; c < 17; c++) {
            if (col_filters[c].empty()) continue;
            if (!util::icontains(cell_text(d, c, 0), col_filters[c])) { filtered = true; break; }
        }
        if (filtered) continue;
        out.push_back(&d);
    }
    int sc = sort_col;
    bool asc = sort_asc;
    std::stable_sort(out.begin(), out.end(), [&](const Download* a, const Download* b) {
        auto key_num = [&](const Download* d) -> double {
            switch (sc) {
                case 2: return (double)d->size;
                case 3: return (double)d->status * 1e12 + (double)d->progress() * 1e9;
                case 4: return d->is_active() && d->speed > 1 && d->size > d->downloaded_snapshot ? (double)(d->size - d->downloaded_snapshot) / d->speed : 1e18;
                case 5: return d->speed;
                case 8: return (double)d->added_at;
                case 10: return (double)d->torrent_peers;
                case 11: return d->torrent_ratio;
                case 12: return d->torrent_up_speed;
                case 14: return (double)d->active_ms;
                case 15: return d->avg_speed;
                case 16: return (double)d->id;
                default: return 0;
            }
        };
        if (sc == 2 || sc == 3 || sc == 4 || sc == 5 || sc == 8 || sc == 10 || sc == 11 || sc == 12 || sc == 14 || sc == 15 || sc == 16) {
            double x = key_num(a), y = key_num(b);
            if (x != y) return asc ? x < y : x > y;
            return a->id < b->id;
        }
        std::string x = util::lower(cell_text(*a, sc, 0));
        std::string y = util::lower(cell_text(*b, sc, 0));
        if (x != y) return asc ? x < y : x > y;
        return a->id < b->id;
    });
    return out;
}

std::string App::resolve_login_user(const std::string& url) {
    std::string host = util::lower(util::url_host(url));
    for (auto& l : settings.logins) {
        if (util::lower(l.host) == host) return l.user;
    }
    return "";
}
std::string App::resolve_login_pass(const std::string& url) {
    std::string host = util::lower(util::url_host(url));
    for (auto& l : settings.logins) {
        if (util::lower(l.host) == host) return l.pass;
    }
    return "";
}

// ---------------- events / ticks ----------------

void App::tick_events() {
    if (engine.take_limit_hit()) {
        toast(T("Download limit reached: the main queue was stopped"), 0);
    }
    auto evs = engine.drain_events();
    for (auto& e : evs) {
        Download d;
        bool ok = engine.get(e.id, d);
        if (e.type == 0) {
            if (ok) {
                if (settings.keep_stats) {
                    settings.stat_total_bytes += d.size;
                    settings.stat_files += 1;
                    cmd_save();
                }
                if (settings.sounds_enabled && settings.sound_complete) util::play_sound("SystemAsterisk");
                toast(std::string(T("Download complete: ")) + d.file_name, 1, "", d.id);
                bool snoozed = complete_snooze_restart || (settings.complete_snooze_until > 0 && time(nullptr) < (time_t)settings.complete_snooze_until);
                if (d.show_complete_dialog && settings.show_complete_dialog && !snoozed) {
                    bool exists = false;
                    for (auto& n : complete_notices) if (n.id == e.id) { exists = true; break; }
                    if (!exists) {
                        CompleteNotice n;
                        n.id = e.id;
                        complete_notices.push_back(n);
                    }
                } else {
                    run_when_done(d);
                }
                if (settings.sched_open_file && !settings.sched_open_path.empty()) {
                    // handled by scheduler below
                }
                // progress window "on complete" option
                for (auto& pw : progress_wins) {
                    if (pw.id == e.id) {
                        if (pw.on_complete == 1) util::open_file(d.final_path());
                        else if (pw.on_complete == 2) reveal_download(d);
                        else if (pw.on_complete == 3) quit();
                    }
                }
                for (auto& pw : progress_wins) if (pw.id == e.id) pw.open_win = false;
            }
        } else if (e.type == 2) {
            dup_id = e.id;
            dup_name = e.text;
            native_ui::open_duplicate(*this, e.id, e.text);
        } else {
            if (settings.sounds_enabled && settings.sound_fail) util::play_sound("SystemHand");
            toast(std::string(T("Download failed: ")) + (ok ? d.file_name : "") + " - " + e.text, 2, "", e.id);
        }
    }
}

void App::tick_clipboard() {
    double now = now_sec();
    if (now - last_clip_check < 0.5) return;
    last_clip_check = now;
    if (!settings.clipboard_monitor) return;
    std::string cur = util::trim(util::clipboard_get());
    if (cur == last_clipboard) return;
    last_clipboard = cur;
    if (cur.empty() || cur.size() > 2048) return;
    if (!util::looks_like_url(cur)) return;
    // ignore if already in list
    for (auto& d : items) if (d.url == cur) return;
    toast(T("Link copied to clipboard"), 3, cur);
}

void App::tick_scheduler() {
    double now = now_sec();
    if (now - last_second < 1.0) return;
    last_second = now;
    if (!settings.sched_enabled) return;
    time_t t = time(nullptr);
    struct tm tmv;
    localtime_s(&tmv, &t);
    int minute_key = tmv.tm_hour * 60 + tmv.tm_min;
    if (minute_key != (int)last_sched_minute) {
        last_sched_minute = minute_key;
        sched_triggered_start = false;
        sched_triggered_stop = false;
    }
    int day_bit = 1 << tmv.tm_wday; // tm_wday: 0 Sunday
    if (settings.sched_start_at && !sched_triggered_start && tmv.tm_hour == settings.sched_start_hour && tmv.tm_min == settings.sched_start_min && (settings.sched_days_mask & day_bit)) {
        sched_triggered_start = true;
        sched_started_queue = true;
        engine.set_queue_running("Main download queue", true);
        if (settings.sounds_enabled && settings.sound_queue) util::play_sound("SystemAsterisk");
        toast(T("Scheduler started the main download queue"), 0);
    }
    if (settings.sched_stop_at && !sched_triggered_stop && tmv.tm_hour == settings.sched_stop_hour && tmv.tm_min == settings.sched_stop_min && (settings.sched_days_mask & day_bit)) {
        sched_triggered_stop = true;
        engine.set_queue_running("Main download queue", false);
        toast(T("Scheduler stopped the main download queue"), 0);
    }
    if (sched_started_queue && settings.sched_retries) {
        for (auto& d : items) {
            if (d.status == (int)DStatus::Error && d.queue == "Main download queue") {
                int& n = sched_retries_done[d.id];
                if (n < settings.sched_retry_count) {
                    n++;
                    engine.start(d.id);
                }
            }
        }
    }
    if (sched_started_queue && (settings.sched_exit_when_done || settings.sched_shutdown)) {
        bool any = false;
        for (auto& d : items) if (d.is_active() || d.status == (int)DStatus::Queued) { any = true; break; }
        if (!any && !items.empty()) {
            bool any_unfinished = false;
            for (auto& d : items) if (d.status != (int)DStatus::Complete) any_unfinished = true;
            if (!any_unfinished) {
                sched_started_queue = false;
                if (settings.sched_open_file && !settings.sched_open_path.empty()) util::open_file(settings.sched_open_path);
                if (settings.sched_shutdown && !shutdown_triggered) {
                    shutdown_triggered = true;
                    platform_shutdown_pc();
                }
                if (settings.sched_exit_when_done) quit();
            }
        }
    }
}

bool App::is_animating() {
    if (!toasts.empty()) return true;
    if (grab_fetching) return true;
    if (torrent_lookup_running) return true;
    return engine.busy();
}

void App::tick_toasts() {
    double now = now_sec();
    toasts.erase(std::remove_if(toasts.begin(), toasts.end(), [&](const Toast& t) { return t.until < now; }), toasts.end());
}

// ---------------- frame ----------------

void App::logic_tick() {
    double now = now_sec();
    double dt = last_frame_time > 0 ? now - last_frame_time : 0.016;
    if (dt > 0.2) dt = 0.2;
    last_frame_time = now;

    items = engine.snapshot();
    if (!startup_snapshot_done) {
        for (auto& d : items) prev_status[d.id] = d.status;
        startup_snapshot_done = true;
    } else {
        for (auto& d : items) {
            auto it = prev_status.find(d.id);
            int prev = it != prev_status.end() ? it->second : -1;
            bool was_active = prev == (int)DStatus::Connecting || prev == (int)DStatus::Downloading;
            if (settings.show_progress_on_start && d.is_active() && !was_active) {
                bool already = false;
                for (auto& pw : progress_wins) if (pw.id == d.id) { already = true; pw.open_win = true; break; }
                if (!already) cmd_open_progress(d.id);
            }
            prev_status[d.id] = d.status;
        }
        for (auto it = prev_status.begin(); it != prev_status.end();) {
            bool found = false;
            for (auto& d : items) if (d.id == it->first) { found = true; break; }
            if (!found) it = prev_status.erase(it); else ++it;
        }
    }
    engine.tick();
    tick_events();
    tick_clipboard();
    tick_scheduler();
    tick_toasts();

    // prune selection
    selection.erase(std::remove_if(selection.begin(), selection.end(), [&](uint64_t id) { return find_item(id) == nullptr; }), selection.end());
    if (focused_id && !find_item(focused_id)) focused_id = 0;

    handle_shortcuts();
    torrent_poll_lookup();
}

void App::frame() {
    GdiInputState& io = gdi::Input();
    logic_tick();

    GdiViewport* vp = gdi::MainViewport();
    gdi::SetPanelPos(vp->Pos);
    gdi::SetPanelSize(vp->Size);
    gdi::PushTheme(GdiVar_WindowPadding, GdiPoint(0, 0));
    gdi::PushTheme(GdiVar_ItemSpacing, GdiPoint(0, 0));
    gdi::PushColor(GdiColor_WindowBg, gdi::ToColorF(Theme::C.window));
    gdi::BeginPanel("##main", nullptr, GdiWin_NoDecoration | GdiWin_NoMove | GdiWin_NoSavedSettings | GdiWin_NoBringToFrontOnFocus | GdiWin_NoScrollbar | GdiWin_NoScrollWithMouse);
    float W = io.DisplaySize.x;
    float H = io.DisplaySize.y;
    float title_h = 0.0f;
    float menu_h = 0.0f;
    float tool_h = settings.toolbar_small ? 42.0f : 72.0f;
    float status_h = 30.0f;

    native_ui::menu_sync(*this);
    gdi::SetScreenPos(GdiPoint(0, title_h + menu_h));
    draw_toolbar(W);

    float content_y = title_h + menu_h + tool_h;
    float content_h = H - content_y - status_h;
    if (content_h < 40) content_h = 40;
    float cat_w = settings.show_categories ? 252.0f : 0.0f;
    float preview_w = (settings.preview_pane && W > 700) ? 270.0f : 0.0f;
    float list_x = cat_w;
    float list_w = W - cat_w - preview_w;
    if (settings.show_categories) draw_categories(0, content_y, cat_w, content_h);
    draw_list(list_x, content_y, list_w, content_h);
    if (preview_w > 0) draw_preview(W - preview_w, content_y, preview_w, content_h);
    gdi::SetScreenPos(GdiPoint(0, H - status_h));
    draw_statusbar(W, status_h);
    draw_toasts(W, H - status_h);
    draw_drop_overlay();
    draw_context_menu();
    draw_dialogs();

    gdi::EndPanel();
    gdi::PopColor();
    gdi::PopTheme(2);

    draw_mini_mode();

    if (first_frame) {
        first_frame = false;
        if (settings.tray_icon) cmd_tray_update();
    }
}

void App::handle_shortcuts() {
    GdiInputState& io = gdi::Input();
    if (io.WantTextInput) return;
    if (modal != Modal::None) return;
    if (gdi::KeyPressed(GdiKey_Delete, false)) cmd_remove_selected(false);
    if (io.KeyCtrl && gdi::KeyPressed(GdiKey_A, false)) cmd_select_all();
    if (io.KeyCtrl && gdi::KeyPressed(GdiKey_F, false)) cmd_find();
    if (gdi::KeyPressed(GdiKey_F3, false)) cmd_find_next();
    if (io.KeyCtrl && gdi::KeyPressed(GdiKey_N, false)) cmd_add_url();
    if (io.KeyCtrl && gdi::KeyPressed(GdiKey_O, false)) cmd_options();
    if (io.KeyCtrl && gdi::KeyPressed(GdiKey_V, false) && !selection.empty()) {
        // no-op: paste handled in inputs
    }
    if (gdi::KeyPressed(GdiKey_Enter, false) && focused_id && !selection.empty()) {
        Download* d = find_item(focused_id);
        if (d) {
            if (d->status == (int)DStatus::Complete) util::open_file(d->final_path());
            else cmd_open_progress(d->id);
        }
    }
    if (io.KeyAlt && gdi::KeyPressed(GdiKey_P, false)) {
        settings.preview_pane = !settings.preview_pane;
        cmd_save();
    }
}

// ---------------- title bar ----------------

// ---------------- menu bar ----------------

void App::draw_menubar(float w) {
    Theme::PushMenuStyle();
    gdi::PushTheme(GdiVar_FramePadding, GdiPoint(12, 8));
    gdi::PushTheme(GdiVar_ItemSpacing, GdiPoint(4, 4));
    gdi::PushTheme(GdiVar_WindowPadding, GdiPoint(8, 0));
    gdi::BeginGroup("##menubar", GdiPoint(w, 36), false, GdiWin_MenuBar | GdiWin_NoScrollbar | GdiWin_NoScrollWithMouse);
    gdi::PopTheme();
    if (gdi::BeginMenuBar()) {
        gdi::PushFont(Theme::font_ui);
        auto item = [&](const char* label, const char* shortcut, bool enabled, std::function<void()> fn) -> bool {
            if (gdi::MenuItem(label, shortcut, false, enabled)) { fn(); return true; }
            return false;
        };
        bool has_sel = !selection.empty();
        bool any_running = false, any_resumable = false, any_complete = false, any_missing = false, any_active_or_queued = false;
        for (auto& d : items) {
            if (d.status == (int)DStatus::Complete) { any_complete = true; if (d.file_missing) any_missing = true; }
            if (d.is_active() || d.status == (int)DStatus::Queued) any_active_or_queued = true;
        }
        for (auto id : target_ids()) {
            const Download* d = find_item(id);
            if (!d) continue;
            if (d->is_active() || d->status == (int)DStatus::Queued) any_running = true;
            if (d->status == (int)DStatus::Paused || d->status == (int)DStatus::Error) any_resumable = true;
        }
        bool main_running = engine.queue_running("Main download queue");
        auto queues = engine.queues();

        if (gdi::BeginMenu(T("Tasks"))) {
            item(T("Add new download"), "Ctrl+N", true, [&] { cmd_add_url(); });
            item(T("Open torrent file..."), nullptr, true, [&] { cmd_open_torrent(); });
            item(T("Add magnet link..."), nullptr, true, [&] { cmd_add_magnet(); });
            item(T("Add batch download"), nullptr, true, [&] { cmd_batch(); });
            item(T("Add batch download from clipboard"), nullptr, true, [&] { cmd_batch_clipboard(); });
            item(T("Download video from a page..."), nullptr, false, [] {});
            item(T("Link grabber..."), nullptr, true, [&] { cmd_grabber(); });
            item(T("RSS feeds..."), nullptr, false, [] {});
            gdi::Divider();
            if (gdi::MenuItem(T("Show drop target"), nullptr, &settings.drop_target)) cmd_save();
            gdi::Divider();
            if (gdi::BeginMenu(T("Export"))) {
                item(T("Download list backup..."), nullptr, true, [&] { cmd_export_backup(); });
                item(T("Unfinished download..."), nullptr, false, [] {});
                gdi::Divider();
                item(T("To IDM export file..."), nullptr, !items.empty(), [&] { cmd_export_text(); });
                item(T("To text file..."), nullptr, !items.empty(), [&] { cmd_export_text(); });
                item(T("To clipboard"), nullptr, !items.empty(), [&] { cmd_export_clipboard(); });
                gdi::EndMenu();
            }
            if (gdi::BeginMenu(T("Import"))) {
                item(T("Download list backup..."), nullptr, true, [&] { cmd_import_backup(); });
                item(T("Unfinished download..."), nullptr, false, [] {});
                gdi::Divider();
                item(T("From IDM export file..."), nullptr, true, [&] { cmd_import_text(); });
                item(T("From text file..."), nullptr, true, [&] { cmd_import_text(); });
                item(T("From clipboard"), nullptr, true, [&] { cmd_import_clipboard(); });
                gdi::EndMenu();
            }
            gdi::Divider();
            item(T("Exit"), "Alt+F4", true, [&] { force_quit = true; quit(); });
            gdi::EndMenu();
        }
        if (gdi::BeginMenu(T("File"))) {
            item(T("Stop Download"), nullptr, any_running, [&] { cmd_stop_selected(); });
            item(T("Remove"), "Del", has_sel, [&] { cmd_remove_selected(false); });
            item(T("Remove with files"), nullptr, has_sel, [&] { cmd_remove_selected(true); });
            item(T("Download Now"), nullptr, any_resumable, [&] { cmd_resume_selected(); });
            item(T("Redownload"), nullptr, has_sel, [&] { cmd_redownload_selected(); });
            gdi::EndMenu();
        }
        if (gdi::BeginMenu(T("Downloads"))) {
            item(T("Pause All"), nullptr, any_active_or_queued, [&] { cmd_stop_all(); });
            item(T("Stop All"), nullptr, any_active_or_queued, [&] { cmd_stop_all(); });
            gdi::Divider();
            item(T("Delete All Completed"), nullptr, any_complete, [&] { cmd_delete_completed(); });
            item(T("Delete Missing"), nullptr, any_missing, [&] { cmd_delete_missing(); });
            gdi::Divider();
            item(T("Find (Ctrl-F)"), nullptr, true, [&] { cmd_find(); });
            item(T("Find Next (F3)"), nullptr, true, [&] { cmd_find_next(); });
            item(T("Select all"), "Ctrl+A", !items.empty(), [&] { cmd_select_all(); });
            gdi::Divider();
            item(T("Scheduler"), nullptr, true, [&] { cmd_scheduler(); });
            if (gdi::BeginMenu(T("Start queue"))) {
                for (auto& q : queues) {
                    bool run = engine.queue_running(q);
                    if (gdi::MenuItem(q.c_str(), nullptr, false, !run)) cmd_start_queue(q);
                }
                gdi::EndMenu();
            }
            if (gdi::BeginMenu(T("Stop queue"))) {
                for (auto& q : queues) {
                    bool run = engine.queue_running(q);
                    if (gdi::MenuItem(q.c_str(), nullptr, false, run)) cmd_stop_queue(q);
                }
                gdi::EndMenu();
            }
            gdi::Divider();
            if (gdi::BeginMenu(T("Speed Limiter"))) {
                if (gdi::MenuItem(T("Turn on"), nullptr, settings.speed_limit_on)) {
                    settings.speed_limit_on = true;
                    if (settings.speed_limit_kbps <= 0) settings.speed_limit_kbps = 500;
                    cmd_apply_settings();
                }
                if (gdi::MenuItem(T("Turn off"), nullptr, !settings.speed_limit_on)) {
                    settings.speed_limit_on = false;
                    cmd_apply_settings();
                }
                gdi::Divider();
                item(T("Settings..."), nullptr, true, [&] { cmd_speed_limiter(); });
                gdi::EndMenu();
            }
            gdi::Divider();
            item(T("Statistics..."), nullptr, true, [&] { cmd_statistics(); });
            item(T("Options"), "Ctrl+O", true, [&] { cmd_options(); });
            gdi::EndMenu();
        }
        if (gdi::BeginMenu(T("View"))) {
            item(settings.show_categories ? T("Hide categories") : T("Show categories"), nullptr, true, [&] { settings.show_categories = !settings.show_categories; cmd_save(); });
            item(settings.preview_pane ? T("Hide preview pane") : T("Show preview pane"), "Alt+P", true, [&] { settings.preview_pane = !settings.preview_pane; cmd_save(); });
            if (gdi::MenuItem(T("Mini mode"), nullptr, &settings.mini_mode)) cmd_save();
            if (gdi::BeginMenu(T("Toolbar"))) {
                gdi::MenuItem(T("Show toolbar"), nullptr, true, false);
                gdi::EndMenu();
            }
            if (gdi::MenuItem(T("Tray icon"), nullptr, &settings.tray_icon)) { cmd_tray_update(); cmd_save(); }
            item(T("Customize URL List..."), nullptr, true, [&] { cmd_columns(); });
            if (gdi::MenuItem(T("Dark Mode support"), nullptr, &settings.dark_mode_support)) { cmd_theme_changed(); cmd_save(); }
            if (gdi::MenuItem(T("Always dark"), nullptr, &settings.always_dark)) { cmd_theme_changed(); cmd_save(); }
            gdi::Divider();
            item(T("Language..."), nullptr, true, [&] { cmd_language(); });
            gdi::EndMenu();
        }
        if (gdi::BeginMenu(T("Help"))) {
            item(T("Help contents"), nullptr, true, [&] { cmd_about(); });
            item(T("Keyboard shortcuts"), nullptr, true, [&] { cmd_shortcuts(); });
            gdi::Divider();
            item(T("About Instant Download Manager"), nullptr, true, [&] { cmd_about(); });
            gdi::EndMenu();
        }
        gdi::PopFont();
        gdi::EndMenuBar();
    }
    gdi::EndGroup();
    gdi::PopTheme(2);
    Theme::PopMenuStyle();
}

// ---------------- toolbar ----------------

struct TbBtn {
    const char* icon;
    const char* label;
    bool enabled;
    int action;
    bool dropdown;
    const char* tip;
};

void App::draw_toolbar(float w) {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint p = gdi::GetScreenPos();
    bool small = settings.toolbar_small;
    float h = small ? 42.0f : 72.0f;
    dl->AddRectFilled(p, GdiPoint(p.x + w, p.y + h), Theme::C.toolbar);
    dl->AddLine(GdiPoint(p.x, p.y + h - 0.5f), GdiPoint(p.x + w, p.y + h - 0.5f), Theme::C.toolbar_line);

    bool has_sel = !selection.empty();
    bool any_running = false, any_resumable = false, any_complete = false, any_missing = false, any_active_or_queued = false;
    for (auto& d : items) {
        if (d.status == (int)DStatus::Complete) { any_complete = true; if (d.file_missing) any_missing = true; }
        if (d.is_active() || d.status == (int)DStatus::Queued) any_active_or_queued = true;
    }
    for (auto id : target_ids()) {
        const Download* d = find_item(id);
        if (!d) continue;
        if (d->is_active() || d->status == (int)DStatus::Queued) any_running = true;
        if (d->status == (int)DStatus::Paused || d->status == (int)DStatus::Error) any_resumable = true;
    }
    bool main_running = engine.queue_running("Main download queue");

    TbBtn btns[12] = {
        {"tb-add-url", T("Add URL"), true, 0, false, T("Add a new download (Ctrl+N)")},
        {"tb-add-torrent", T("Add Torrent"), true, 1, true, T("Open a torrent file or magnet link")},
        {"tb-resume", T("Resume"), any_resumable, 2, false, T("Resume the selected downloads")},
        {"tb-stop", T("Stop"), any_running, 3, false, T("Stop the selected downloads")},
        {"tb-stop-all", T("Stop All"), any_active_or_queued, 4, false, T("Stop all downloads")},
        {"tb-delete", T("Delete"), has_sel, 5, false, T("Remove the selected downloads from the list")},
        {"tb-delete-completed", T("Delete Completed"), any_complete, 6, false, T("Remove completed downloads from the list")},
        {"tb-delete-missing", T("Delete Missing"), any_missing, 7, false, T("Remove completed downloads whose files are missing")},
        {"tb-options", T("Options"), true, 8, false, T("Options (Ctrl+O)")},
        {"tb-scheduler", T("Scheduler"), true, 9, false, T("Scheduler")},
        {"tb-start-queue", T("Start Queue"), !main_running, 10, true, T("Start the main download queue")},
        {"tb-stop-queue", T("Stop Queue"), main_running, 11, true, T("Stop the main download queue")},
    };
    float x = p.x + 6;
    float btn_w = small ? 40.0f : 72.0f;
    float arrow_w = small ? 13.0f : 15.0f;
    float y = p.y;
    float pad_y = small ? 3.0f : 4.0f;
    float isz = small ? 28.0f : 34.0f;
    float iy = small ? y + (h - isz) * 0.5f : y + 5.0f;
    for (int i = 0; i < 12; i++) {
        if (i == 2 || i == 5 || i == 8 || i == 10) {
            dl->AddLine(GdiPoint(x + 3, y + (small ? 8.0f : 10.0f)), GdiPoint(x + 3, y + h - (small ? 8.0f : 10.0f)), Theme::C.toolbar_line);
            x += small ? 7.0f : 9.0f;
        }
        TbBtn& b = btns[i];
        float total_w = btn_w + (b.dropdown ? arrow_w : 0);
        GdiPoint a(x, y + pad_y), c(x + total_w, y + h - pad_y);
        gdi::SetScreenPos(a);
        gdi::HitArea((std::string("##tb") + std::to_string(i)).c_str(), GdiPoint(btn_w, h - pad_y * 2));
        bool hov = gdi::IsHovered();
        bool act = gdi::IsActive();
        if (b.enabled && (hov || act)) {
            dl->AddRectFilled(a, GdiPoint(x + btn_w, c.y), act ? Theme::C.button_pressed : Theme::C.button_hot, 6.0f);
            if (hov) dl->AddRect(a, GdiPoint(x + btn_w, c.y), Theme::C.accent_soft, 6.0f, 0, 1.0f);
        }
        std::string icon_name = b.icon;
        if (!b.enabled) icon_name += "-off";
        IconTex* tex = Theme::icon(icon_name);
        if (tex) {
            dl->AddImage(tex->tex, GdiPoint(x + (btn_w - isz) * 0.5f, iy), GdiPoint(x + (btn_w + isz) * 0.5f, iy + isz), GdiPoint(0, 0), GdiPoint(1, 1), GDI_RGBA_WHITE);
        }
        if (!small) {
            GdiColor tcol = b.enabled ? Theme::C.text : Theme::C.text_disabled;
            std::string ell = Theme::Ellipsize(Theme::font_small, b.label, btn_w - 4);
            text_center(dl, Theme::font_small, GdiPoint(x + btn_w * 0.5f, y + 53.0f), tcol, ell);
        }
        if (hov) {
            gdi::PushTheme(GdiVar_WindowPadding, GdiPoint(8, 5));
            gdi::PushColor(GdiColor_PopupBg, gdi::ToColorF(Theme::C.dark ? GDI_RGBA(58, 60, 66, 255) : GDI_RGBA(38, 42, 50, 255)));
            gdi::PushColor(GdiColor_Text, GdiColorF(1, 1, 1, 1));
            gdi::BeginTooltip();
            gdi::Label(b.tip);
            gdi::EndTooltip();
            gdi::PopColor(2);
            gdi::PopTheme();
        }
        if (b.enabled && gdi::IsClicked()) {
            switch (b.action) {
                case 0: cmd_add_url(); break;
                case 1: cmd_open_torrent(); break;
                case 2: cmd_resume_selected(); break;
                case 3: cmd_stop_selected(); break;
                case 4: cmd_stop_all(); break;
                case 5: cmd_remove_selected(false); break;
                case 6: cmd_delete_completed(); break;
                case 7: cmd_delete_missing(); break;
                case 8: cmd_options(); break;
                case 9: cmd_scheduler(); break;
                case 10: cmd_start_queue("Main download queue"); break;
                case 11: cmd_stop_queue("Main download queue"); break;
            }
        }
        if (b.dropdown) {
            GdiPoint da(x + btn_w, y + pad_y), dc(x + total_w, y + h - pad_y);
            gdi::SetScreenPos(da);
            gdi::HitArea((std::string("##tbd") + std::to_string(i)).c_str(), GdiPoint(arrow_w, h - pad_y * 2));
            bool dhov = gdi::IsHovered();
            if (dhov) dl->AddRectFilled(da, dc, Theme::C.button_hot, 4.0f);
            glyph_center(dl, GdiPoint((da.x + dc.x) * 0.5f, y + h * 0.5f), b.enabled ? Theme::C.text_muted : Theme::C.text_disabled, G_CHEV_DOWN, 9.0f);
            if (gdi::IsClicked()) {
                if (b.action == 1) gdi::OpenPopup("##tb_torrent_menu");
                else if (b.action == 10) gdi::OpenPopup("##tb_startq_menu");
                else if (b.action == 11) gdi::OpenPopup("##tb_stopq_menu");
            }
        }
        x += total_w;
    }
    // dropdown popups
    Theme::PushMenuStyle();
    if (gdi::BeginPopup("##tb_torrent_menu")) {
        if (gdi::MenuItem(T("Open torrent file..."))) cmd_open_torrent();
        if (gdi::MenuItem(T("Add magnet link..."))) cmd_add_magnet();
        gdi::Divider();
        gdi::MenuItem(T("RSS feeds..."), nullptr, false, false);
        gdi::EndPopup();
    }
    if (gdi::BeginPopup("##tb_startq_menu")) {
        for (auto& q : engine.queues()) {
            if (gdi::MenuItem(q.c_str(), nullptr, false, !engine.queue_running(q))) cmd_start_queue(q);
        }
        gdi::EndPopup();
    }
    if (gdi::BeginPopup("##tb_stopq_menu")) {
        for (auto& q : engine.queues()) {
            if (gdi::MenuItem(q.c_str(), nullptr, false, engine.queue_running(q))) cmd_stop_queue(q);
        }
        gdi::EndPopup();
    }
    Theme::PopMenuStyle();

    // Preview toggle at the far right
    float pw = small ? 40.0f : 62.0f;
    float px = p.x + w - pw - 6.0f;
    if (px > x + 4) {
        GdiPoint a(px, y + pad_y), c(px + pw, y + h - pad_y);
        gdi::SetScreenPos(a);
        gdi::HitArea("##tb_preview", GdiPoint(pw, h - pad_y * 2));
        bool hov = gdi::IsHovered();
        if (hov || settings.preview_pane) {
            dl->AddRectFilled(a, c, settings.preview_pane ? Theme::C.accent_soft : Theme::C.button_hot, 6.0f);
        }
        IconTex* tex = Theme::icon("preview-pane");
        float pisz = small ? 28.0f : 32.0f;
        float pix = px + (pw - pisz) * 0.5f;
        float piy = small ? y + (h - pisz) * 0.5f : y + 6.0f;
        if (tex) dl->AddImage(tex->tex, GdiPoint(pix, piy), GdiPoint(pix + pisz, piy + pisz));
        if (!small) text_center(dl, Theme::font_small, GdiPoint(px + pw * 0.5f, y + 53.0f), Theme::C.text, T("Preview"));
        if (gdi::IsClicked()) { settings.preview_pane = !settings.preview_pane; cmd_save(); }
    }
}

// ---------------- categories ----------------

void App::draw_categories(float x, float y, float w, float h) {
    GdiCanvas* dl = gdi::Canvas();
    dl->AddRectFilled(GdiPoint(x, y), GdiPoint(x + w, y + h), Theme::C.sidebar);
    dl->AddLine(GdiPoint(x + w - 0.5f, y), GdiPoint(x + w - 0.5f, y + h), Theme::C.sidebar_line);
    // header
    dl->AddText(Theme::font_semibold, Theme::font_semibold->FontSize, GdiPoint(x + 10, y + 8), Theme::C.text, T("Categories"));
    GdiPoint ca(x + w - 28, y + 6), cb(x + w - 6, y + 28);
    gdi::SetScreenPos(ca);
    gdi::HitArea("##cat_close", GdiPoint(20, 20));
    if (gdi::IsHovered()) dl->AddRectFilled(ca, cb, Theme::C.sidebar_hot, 4.0f);
    glyph_center(dl, GdiPoint((ca.x + cb.x) * 0.5f, (ca.y + cb.y) * 0.5f), Theme::C.text_muted, G_CLOSE, 9.0f);
    if (gdi::IsClicked()) { settings.show_categories = false; cmd_save(); }
    dl->AddLine(GdiPoint(x, y + 35.5f), GdiPoint(x + w, y + 35.5f), Theme::C.sidebar_line);

    int n_all = (int)items.size();
    int n_unfinished = 0, n_finished = 0;
    std::map<std::string, int> cat_counts;
    for (auto& d : items) {
        if (d.status == (int)DStatus::Complete) n_finished++; else n_unfinished++;
        cat_counts[d.category]++;
    }
    float row_h = 30.0f;
    float ry = y + 40;
    float max_y = y + h - 4;
    auto row = [&](const std::string& label, const std::string& icon, const std::string& count, int depth, const std::string& view_key, bool has_expand, bool expanded, bool& expand_clicked, float reserve_right = 0.0f) -> bool {
        if (ry + row_h > max_y) return false;
        GdiPoint a(x + 4, ry), b(x + w - 4, ry + row_h);
        gdi::SetScreenPos(a);
        gdi::HitArea((std::string("##cat_") + view_key).c_str(), GdiPoint(w - 8, row_h));
        bool hov = gdi::IsHovered();
        bool sel = (view == view_key);
        if (sel) dl->AddRectFilled(a, b, Theme::C.sidebar_sel, 4.0f);
        else if (hov) dl->AddRectFilled(a, b, Theme::C.sidebar_hot, 4.0f);
        float tx = a.x + 6 + depth * 16.0f;
        expand_clicked = false;
        if (has_expand) {
            GdiPoint ea(tx - 2, ry + 6), eb(tx + 14, ry + row_h - 6);
            glyph_center(dl, GdiPoint((ea.x + eb.x) * 0.5f, (ea.y + eb.y) * 0.5f), sel ? Theme::C.sidebar_sel_text : Theme::C.text_muted, expanded ? G_CHEV_DOWN : G_CHEV_RIGHT, 8.0f);
            if (gdi::IsClicked() && gdi::Input().MousePos.x < tx + 14) expand_clicked = true;
            tx += 16;
        }
        IconTex* tex = Theme::icon(icon);
        if (tex) dl->AddImage(tex->tex, GdiPoint(tx, ry + 5), GdiPoint(tx + 20, ry + 25));
        tx += 25;
        GdiColor tcol = sel ? Theme::C.sidebar_sel_text : Theme::C.text;
        std::string full = label + (count.empty() ? "" : " (" + count + ")");
        text_clipped(dl, Theme::font_ui, GdiPoint(tx, ry + 4), tcol, full, b.x - tx - 4 - reserve_right);
        bool clicked = gdi::IsClicked() && !expand_clicked;
        if (gdi::IsClicked(GdiMouse_Right)) {
            ctx_cat = view_key;
            gdi::OpenPopup("##cat_ctx");
        }
        ry += row_h;
        return clicked;
    };

    bool exp = false;
    if (row(T("All Downloads"), "cat-all", std::to_string(n_all), 0, "All", true, cat_all_open, exp)) view = "All";
    if (exp) cat_all_open = !cat_all_open;
    auto all_cats = Model::all_categories(settings);
    if (cat_all_open) {
        for (auto& c : all_cats) {
            if (row(c, Model::category_icon(c), std::to_string(cat_counts[c]), 1, c, false, false, exp)) view = c;
        }
    }
    if (row(T("Unfinished"), "cat-unfinished", std::to_string(n_unfinished), 0, "Unfinished", true, cat_unfinished_open, exp)) view = "Unfinished";
    if (exp) cat_unfinished_open = !cat_unfinished_open;
    if (cat_unfinished_open) {
        for (auto& c : all_cats) {
            int cnt = 0;
            for (auto& d : items) if (d.category == c && d.status != (int)DStatus::Complete) cnt++;
            if (row(c, Model::category_icon(c), std::to_string(cnt), 1, "Unfinished:" + c, false, false, exp)) view = "Unfinished:" + c;
        }
    }
    if (row(T("Finished"), "cat-finished", std::to_string(n_finished), 0, "Finished", true, cat_finished_open, exp)) view = "Finished";
    if (exp) cat_finished_open = !cat_finished_open;
    if (cat_finished_open) {
        for (auto& c : all_cats) {
            int cnt = 0;
            for (auto& d : items) if (d.category == c && d.status == (int)DStatus::Complete) cnt++;
            if (row(c, Model::category_icon(c), std::to_string(cnt), 1, "Finished:" + c, false, false, exp)) view = "Finished:" + c;
        }
    }
    if (row(T("Queues"), "cat-queues", "", 0, "Queues", true, cat_queues_open, exp)) view = "Queues";
    if (exp) cat_queues_open = !cat_queues_open;
    if (cat_queues_open) {
        for (auto& q : engine.queues()) {
            int cnt = 0;
            for (auto& d : items) if (d.queue == q) cnt++;
            bool running = engine.queue_running(q);
            std::string label = q;
            if (row(label, "cat-folder", std::to_string(cnt), 1, "Queue:" + q, false, false, exp, 14.0f)) view = "Queue:" + q;
            // running indicator dot
            if (running) {
                // small green dot at right
                dl->AddCircleFilled(GdiPoint(x + w - 14, ry - row_h * 0.5f), 3.0f, Theme::C.success);
            }
        }
    }

    Theme::PushMenuStyle();
    if (gdi::BeginPopup("##cat_ctx")) {
        std::string target = ctx_cat;
        if (target == "Queues") {
            if (gdi::MenuItem(T("New queue..."))) cmd_new_queue();
        } else if (util::starts_with(target, "Queue:")) {
            std::string q = target.substr(6);
            if (gdi::MenuItem(T("Start queue"), nullptr, false, !engine.queue_running(q))) cmd_start_queue(q);
            if (gdi::MenuItem(T("Stop queue"), nullptr, false, engine.queue_running(q))) cmd_stop_queue(q);
            gdi::Divider();
            if (gdi::MenuItem(T("Delete queue"), nullptr, false, q != "Main download queue")) {
                engine.remove_queue(q);
                if (view == target) view = "All";
                cmd_save();
            }
        } else if (target == "All" || target == "Unfinished" || target == "Finished") {
            if (gdi::MenuItem(T("Add category..."))) cmd_new_category();
        } else {
            std::string cat = target;
            if (util::starts_with(cat, "Unfinished:")) cat = cat.substr(11);
            else if (util::starts_with(cat, "Finished:")) cat = cat.substr(9);
            if (gdi::MenuItem(T("Open folder"))) util::open_folder(Model::category_dir(settings, cat));
            if (gdi::MenuItem(T("Properties..."))) cmd_new_category(cat);
            bool builtin = false;
            for (const char* c : Model::kCategories) if (cat == c) builtin = true;
            if (!builtin && gdi::MenuItem(T("Delete category"))) {
                settings.file_types.erase(cat);
                settings.category_dirs.erase(cat);
                for (auto& d : items) if (d.category == cat) engine.update(d.id, [&](Download& x) { x.category = "General"; });
                if (view == cat) view = "All";
                cmd_save();
            }
        }
        gdi::EndPopup();
    }
    Theme::PopMenuStyle();
}

// ---------------- list ----------------

void App::draw_list(float x, float y, float w, float h) {
    GdiCanvas* dl = gdi::Canvas();
    GdiInputState& io = gdi::Input();
    dl->AddRectFilled(GdiPoint(x, y), GdiPoint(x + w, y + h), Theme::C.list);
    dl->AddLine(GdiPoint(x, y), GdiPoint(x, y + h), Theme::C.list_frame);
    dl->AddLine(GdiPoint(x + w - 0.5f, y), GdiPoint(x + w - 0.5f, y + h), Theme::C.list_frame);

    std::vector<int> cols;
    for (int k = 0; k < 17; k++) { int i = Model::kColumnOrder[k]; if (settings.col_visible[i]) cols.push_back(i); }
    if (cols.empty()) { cols.push_back(0); cols.push_back(9); }
    float total_w = 0;
    for (int c : cols) total_w += settings.col_width[c];
    float header_h = 28.0f;
    float sb_w = 12.0f;
    float hsb_h = 12.0f;
    float view_w = w - sb_w;
    float rows_y = y + header_h;
    float rows_h = h - header_h - hsb_h;
    if (rows_h < 10) rows_h = 10;

    // header
    dl->AddRectFilled(GdiPoint(x, y), GdiPoint(x + view_w, y + header_h), Theme::C.header);
    dl->AddLine(GdiPoint(x, y + header_h - 0.5f), GdiPoint(x + view_w, y + header_h - 0.5f), Theme::C.header_line);
    float max_scroll_x = std::max(0.0f, total_w - view_w);
    if (scroll_target_x > max_scroll_x) scroll_target_x = max_scroll_x;
    scroll_x += (scroll_target_x - scroll_x) * std::min(1.0, (double)io.DeltaTime * 18.0);
    float cx = x - (float)scroll_x;
    dl->PushClipRect(GdiPoint(x, y), GdiPoint(x + view_w, y + header_h), true);
    for (int c : cols) {
        float cw = settings.col_width[c];
        if (cx + cw > x && cx < x + view_w) {
            if (c == sort_col) dl->AddRectFilled(GdiPoint(std::max(cx, x), y), GdiPoint(std::min(cx + cw, x + view_w), y + header_h), Theme::C.header_sorted);
            std::string title = Model::column_title(c);
            float tw = Theme::MeasureText(Theme::font_small, title.c_str()).x;
            bool sorted = c == sort_col;
            bool show_funnel = cw >= 46.0f;
            float avail = cw - 12 - (show_funnel ? 14 : 0) - (sorted && cw >= 58.0f ? 11 : 0);
            std::string shown = Theme::Ellipsize(Theme::font_small, title, avail);
            dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(cx + 6, y + 5), Theme::C.text, shown.c_str());
            if (sorted && cw >= 58.0f) {
                float ax = cx + 6 + std::min(tw, avail) + 2;
                glyph_center(dl, GdiPoint(ax + 4, y + 14), Theme::C.text_muted, sort_asc ? G_CHEV_UP : G_CHEV_DOWN, 7.0f);
            }
            // funnel
            if (show_funnel) {
                bool active_filter = !col_filters[c].empty();
                glyph_center(dl, GdiPoint(cx + cw - 11, y + 14), active_filter ? Theme::C.accent : Theme::C.text_disabled, G_FUNNEL, 9.0f);
            }
            dl->AddLine(GdiPoint(cx + cw - 0.5f, y + 4), GdiPoint(cx + cw - 0.5f, y + header_h - 4), Theme::C.header_sep);
        }
        cx += cw;
    }
    dl->PopClipRect();

    // header interactions
    GdiPoint mp = io.MousePos;
    bool in_header = mp.x >= x && mp.x < x + view_w && mp.y >= y && mp.y < y + header_h;
    int hover_col = -1;
    bool hover_border = false;
    float hcx = x - (float)scroll_x;
    for (int c : cols) {
        float cw = settings.col_width[c];
        if (mp.x >= hcx && mp.x < hcx + cw) {
            hover_col = c;
            if (std::fabs(mp.x - (hcx + cw)) <= 4.0f) hover_border = true;
        }
        hcx += cw;
    }
    if (in_header && hover_border) gdi::SetCursorShape(GdiCursor_ResizeEW);
    if (in_header && hover_border && hover_col >= 0 && gdi::MouseDoubleClicked(GdiMouse_Left)) {
        float need = Theme::MeasureText(Theme::font_small, Model::column_title(hover_col).c_str()).x + 34.0f;
        for (auto& d : items) {
            if (!in_view(d)) continue;
            std::string txt = cell_text(d, hover_col, 1);
            if (hover_col == 0) txt = d.file_name;
            float w = Theme::MeasureText(Theme::font_ui, txt.c_str()).x + 34.0f;
            if (w > need) need = w;
        }
        settings.col_width[hover_col] = std::max(16.0f, std::min(600.0f, need));
        cmd_save();
    } else if (in_header && gdi::MouseClicked(GdiMouse_Left)) {
        if (hover_border && hover_col >= 0) {
            resize_col = hover_col;
            resize_active = true;
            resize_start_x = mp.x;
            resize_start_w = settings.col_width[hover_col];
        } else if (hover_col >= 0) {
            float col_left = x - (float)scroll_x;
            for (int c : cols) { if (c == hover_col) break; col_left += settings.col_width[c]; }
            float col_right = col_left + settings.col_width[hover_col];
            if (settings.col_width[hover_col] >= 46.0f && mp.x >= col_right - 20) {
                filter_col = hover_col;
                gdi::OpenPopup("##col_filter");
            } else if (sort_col == hover_col) {
                sort_asc = !sort_asc;
                settings.sort_col = sort_col; settings.sort_asc = sort_asc; cmd_save();
            } else {
                sort_col = hover_col;
                sort_asc = true;
                settings.sort_col = sort_col; settings.sort_asc = sort_asc; cmd_save();
            }
        }
    }
    if (resize_active && resize_col >= 0) {
        if (gdi::MouseDown(GdiMouse_Left)) {
            float nw = resize_start_w + (mp.x - resize_start_x);
            nw = std::max(16.0f, std::min(4000.0f, nw));
            settings.col_width[resize_col] = nw;
        } else {
            resize_active = false;
            resize_col = -1;
            cmd_save();
        }
    }
    Theme::PushMenuStyle();
    if (gdi::BeginPopup("##col_filter")) {
        gdi::Label(filter_col >= 0 ? Model::column_title(filter_col).c_str() : "");
        if (filter_col >= 0) {
            gdi::SetItemWidth(200);
            gdi::Edit("##filter_text", &col_filters[filter_col]);
            if (gdi::Button(T("Clear"))) col_filters[filter_col].clear();
        }
        gdi::EndPopup();
    }
    Theme::PopMenuStyle();

    // rows
    std::vector<const Download*> rows = visible_items();
    float row_h = 24.0f;
    float content_h = rows.size() * row_h;
    float max_scroll_y = std::max(0.0f, content_h - rows_h);
    if (scroll_target_y > max_scroll_y) scroll_target_y = max_scroll_y;
    if (scroll_target_y < 0) scroll_target_y = 0;
    bool in_rows = mp.x >= x && mp.x < x + view_w && mp.y >= rows_y && mp.y < rows_y + rows_h;
    if (in_rows && !gdi::IsPopupOpen("##row_ctx") && !gdi::IsPopupOpen("##col_filter")) {
        if (io.MouseWheel != 0) {
            if (io.KeyShift) scroll_target_x = std::max(0.0, std::min((double)max_scroll_x, scroll_target_x - io.MouseWheel * 60.0));
            else scroll_target_y = std::max(0.0, std::min((double)max_scroll_y, scroll_target_y - io.MouseWheel * row_h * 3.0));
        }
    }
    scroll_y += (scroll_target_y - scroll_y) * std::min(1.0, (double)io.DeltaTime * 18.0);
    if (std::fabs(scroll_target_y - scroll_y) < 0.5) scroll_y = scroll_target_y;

    dl->PushClipRect(GdiPoint(x + 1, rows_y), GdiPoint(x + view_w, rows_y + rows_h), true);
    int first_row = (int)std::max(0.0, std::floor(scroll_y / row_h));
    int last_row = std::min((int)rows.size() - 1, (int)std::ceil((scroll_y + rows_h) / row_h));
    hover_row = -1;
    for (int i = first_row; i <= last_row; i++) {
        const Download& d = *rows[i];
        float ry = rows_y + i * row_h - (float)scroll_y;
        GdiPoint ra(x, ry), rb(x + view_w, ry + row_h);
        bool selected = std::find(selection.begin(), selection.end(), d.id) != selection.end();
        bool hovered = in_rows && mp.y >= ry && mp.y < ry + row_h;
        if (hovered) hover_row = i;
        if (selected) dl->AddRectFilled(ra, rb, Theme::C.selection);
        else if (hovered) dl->AddRectFilled(ra, rb, Theme::C.row_hot);
        else if (i & 1) dl->AddRectFilled(ra, rb, Theme::C.row_alt);
        dl->AddLine(GdiPoint(x, ry + row_h - 0.5f), GdiPoint(x + view_w, ry + row_h - 0.5f), Theme::C.list_grid);

        GdiColor tcol = selected ? Theme::C.selection_text : (d.file_missing ? Theme::C.text_muted : Theme::C.text);
        GdiColor mcol = selected ? Theme::C.selection_text : Theme::C.text_muted;
        float ccx = x - (float)scroll_x;
        for (int c : cols) {
            float cw = settings.col_width[c];
            if (ccx + cw > x && ccx < x + view_w) {
                dl->AddLine(GdiPoint(ccx + cw - 0.5f, ry), GdiPoint(ccx + cw - 0.5f, ry + row_h), Theme::C.list_grid);
                float cell_x = std::max(ccx, x);
                float cell_r = std::min(ccx + cw, x + view_w);
                dl->PushClipRect(GdiPoint(cell_x, ry), GdiPoint(cell_r, ry + row_h), true);
                if (c == 9) {
                    // Source chip
                    std::string label = d.is_torrent ? "Torrent" : "Web";
                    GdiColor bg = d.is_torrent ? Theme::C.chip_torrent : Theme::C.chip_web;
                    GdiColor fg = d.is_torrent ? Theme::C.chip_torrent_text : Theme::C.chip_web_text;
                    float chip_w = d.is_torrent ? 52.0f : 40.0f;
                    GdiPoint ca(ccx + 7, ry + 2), cb(ccx + 7 + chip_w, ry + 22);
                    dl->AddRectFilled(ca, cb, bg, 4.0f);
                    text_center(dl, Theme::font_small, GdiPoint((ca.x + cb.x) * 0.5f, (ca.y + cb.y) * 0.5f), fg, label);
                } else if (c == 0) {
                    IconTex* tex = Theme::file_icon(d.file_name);
                    if (tex) dl->AddImage(tex->tex, GdiPoint(ccx + 6, ry + 2), GdiPoint(ccx + 26, ry + 22));
                    text_clipped(dl, Theme::font_semibold, GdiPoint(ccx + 30, ry + 2), tcol, d.file_name, cw - 36);
                } else if (c == 3) {
                    IconTex* tex = Theme::icon(Model::status_icon(d));
                    if (tex) dl->AddImage(tex->tex, GdiPoint(ccx + 6, ry + 2), GdiPoint(ccx + 26, ry + 22));
                    std::string st = Model::status_text(d);
                    GdiColor scol = tcol;
                    if (!selected) {
                        if (d.status == (int)DStatus::Complete) scol = Theme::C.success;
                        else if (d.status == (int)DStatus::Error) scol = Theme::C.error;
                    }
                    text_clipped(dl, Theme::font_semibold, GdiPoint(ccx + 30, ry + 2), scol, st, cw - 36);
                    if (d.status == (int)DStatus::Downloading && d.size > 0) {
                        float frac = (float)d.progress();
                        GdiPoint pa(ccx + 5, ry + row_h - 5), pb(ccx + cw - 5, ry + row_h - 2);
                        dl->AddRectFilled(pa, pb, selected ? GDI_RGBA(255, 255, 255, 70) : Theme::C.progress_track, 1.5f);
                        if (frac > 0) dl->AddRectFilled(pa, GdiPoint(pa.x + (pb.x - pa.x) * frac, pb.y), selected ? GDI_RGBA(255, 255, 255, 230) : Theme::C.progress_fill, 1.5f);
                    }
                } else {
                    std::string txt = cell_text(d, c, i + 1);
                    GdiColor col = (c == 4 || c == 5 || c == 1 || c == 10 || c == 11 || c == 12) ? mcol : tcol;
                    text_clipped(dl, Theme::font_semibold, GdiPoint(ccx + 7, ry + 2), col, txt, cw - 12);
                }
                dl->PopClipRect();
            }
            ccx += cw;
        }
    }
    dl->PopClipRect();

    // row clicks
    if (in_rows && !gdi::IsPopupOpen("##row_ctx") && !gdi::IsPopupOpen("##col_filter")) {
        int clicked_row = -1;
        if (mp.y >= rows_y) clicked_row = (int)std::floor((mp.y - rows_y + scroll_y) / row_h);
        if (clicked_row >= 0 && clicked_row < (int)rows.size()) {
            const Download& d = *rows[clicked_row];
            if (gdi::MouseClicked(GdiMouse_Left)) {
                double now = now_sec();
                bool dbl = (last_click_id == d.id && now - last_click_time < 0.35);
                if (io.KeyCtrl) {
                    auto it = std::find(selection.begin(), selection.end(), d.id);
                    if (it != selection.end()) selection.erase(it);
                    else selection.push_back(d.id);
                    focused_id = d.id;
                } else if (io.KeyShift && last_click_index < rows.size()) {
                    selection.clear();
                    size_t a = std::min(last_click_index, (size_t)clicked_row), b = std::max(last_click_index, (size_t)clicked_row);
                    for (size_t k = a; k <= b && k < rows.size(); k++) selection.push_back(rows[k]->id);
                    focused_id = d.id;
                } else {
                    selection = {d.id};
                    focused_id = d.id;
                    last_click_index = clicked_row;
                }
                last_click_id = d.id;
                last_click_time = now;
                if (dbl) cmd_properties(d.id);
            } else if (gdi::MouseClicked(GdiMouse_Right)) {
                if (std::find(selection.begin(), selection.end(), d.id) == selection.end()) {
                    selection = {d.id};
                    focused_id = d.id;
                }
                ctx_row_id = d.id;
                POINT pt{};
                GetCursorPos(&pt);
                native_ui::open_row_context_menu(*this, d.id, pt.x, pt.y);
            }
        } else if (gdi::MouseClicked(GdiMouse_Left) && !io.KeyCtrl && !io.KeyShift) {
            selection.clear();
            focused_id = 0;
        }
    }

    // empty state
    if (rows.empty()) {
        float cy = rows_y + rows_h * 0.5f - 40;
        IconTex* tex = Theme::icon("cat-folder-open");
        if (tex) dl->AddImage(tex->tex, GdiPoint(x + view_w * 0.5f - 24, cy - 40), GdiPoint(x + view_w * 0.5f + 24, cy + 8));
        std::string title = T("No downloads yet");
        if (!find_query.empty() || !col_filters[0].empty()) title = T("No downloads match the filter");
        else if (view == "Finished") title = T("Finished downloads show here.");
        else if (view == "Unfinished") title = T("Paused, waiting and failed downloads show here.");
        else if (view == "Queues" || util::starts_with(view, "Queue:")) title = T("Downloads in this queue show here.");
        text_center(dl, Theme::font_semibold, GdiPoint(x + view_w * 0.5f, cy + 24), Theme::C.text, title);
        if (view == "All" && items.empty()) {
            text_center(dl, Theme::font_ui, GdiPoint(x + view_w * 0.5f, cy + 48), Theme::C.text_muted, T("Add a new download with Add URL"));
            GdiPoint ba(x + view_w * 0.5f - 55, cy + 66), bb(x + view_w * 0.5f + 55, cy + 96);
            gdi::SetScreenPos(ba);
            if (Theme::AccentButton(T("Add URL"), GdiPoint(110, 30))) cmd_add_url();
        }
    }

    // vertical scrollbar
    if (max_scroll_y > 0) {
        float track_x = x + view_w;
        float track_h = rows_h;
        float thumb_h = std::max(24.0f, track_h * (rows_h / std::max(rows_h, content_h)));
        float thumb_y = rows_y + (float)(scroll_y / max_scroll_y) * (track_h - thumb_h);
        GdiPoint ta(track_x + 2, rows_y), tb(track_x + sb_w - 2, rows_y + track_h);
        dl->AddRectFilled(ta, tb, Theme::C.dark ? GDI_RGBA(0, 0, 0, 0) : GDI_RGBA(0, 0, 0, 0));
        GdiPoint ha(track_x + 2, thumb_y), hb(track_x + sb_w - 2, thumb_y + thumb_h);
        bool hov = mp.x >= track_x && mp.x < x + w && mp.y >= rows_y && mp.y < rows_y + rows_h;
        dl->AddRectFilled(ha, hb, hov ? Theme::C.scrollbar_hot : Theme::C.scrollbar, 4.0f);
        if (hov && gdi::MouseClicked(GdiMouse_Left) && !drag_vscroll) {
            drag_vscroll = true;
            drag_start_mouse = mp.y;
            drag_start_scroll = (float)scroll_y;
        }
        if (drag_vscroll) {
            if (gdi::MouseDown(GdiMouse_Left)) {
                float range = track_h - thumb_h;
                if (range > 1) {
                    double ny = drag_start_scroll + (mp.y - drag_start_mouse) / range * max_scroll_y;
                    scroll_target_y = std::max(0.0, std::min((double)max_scroll_y, ny));
                    scroll_y = scroll_target_y;
                }
            } else drag_vscroll = false;
        }
    }
    // horizontal scrollbar
    if (max_scroll_x > 0) {
        float track_y = y + h - hsb_h;
        float thumb_w = std::max(24.0f, view_w * (view_w / std::max(view_w, total_w)));
        float thumb_x = x + (float)(scroll_x / max_scroll_x) * (view_w - thumb_w);
        GdiPoint ha(thumb_x, track_y + 2), hb(thumb_x + thumb_w, track_y + hsb_h - 2);
        bool hov = mp.x >= x && mp.x < x + view_w && mp.y >= track_y && mp.y < y + h;
        dl->AddRectFilled(ha, hb, hov ? Theme::C.scrollbar_hot : Theme::C.scrollbar, 4.0f);
        if (hov && gdi::MouseClicked(GdiMouse_Left) && !drag_hscroll) {
            drag_hscroll = true;
            drag_start_mouse = mp.x;
            drag_start_scroll = (float)scroll_x;
        }
        if (drag_hscroll) {
            if (gdi::MouseDown(GdiMouse_Left)) {
                float range = view_w - thumb_w;
                if (range > 1) {
                    double nx = drag_start_scroll + (mp.x - drag_start_mouse) / range * max_scroll_x;
                    scroll_target_x = std::max(0.0, std::min((double)max_scroll_x, nx));
                    scroll_x = scroll_target_x;
                }
            } else drag_hscroll = false;
        }
    }
}

// ---------------- preview pane ----------------

void App::draw_preview(float x, float y, float w, float h) {
    GdiCanvas* dl = gdi::Canvas();
    dl->AddRectFilled(GdiPoint(x, y), GdiPoint(x + w, y + h), Theme::C.sidebar);
    dl->AddLine(GdiPoint(x + 0.5f, y), GdiPoint(x + 0.5f, y + h), Theme::C.sidebar_line);
    const Download* d = nullptr;
    if (focused_id) d = find_item(focused_id);
    if (!d && !selection.empty()) d = find_item(selection.back());
    float px = x + 14;
    float py = y + 12;
    float cw = w - 28;
    if (!d) {
        text_center(dl, Theme::font_ui, GdiPoint(x + w * 0.5f, y + h * 0.45f), Theme::C.text_muted, T("Select a download to preview"));
        return;
    }
    IconTex* tex = Theme::file_icon(d->file_name);
    if (tex) dl->AddImage(tex->tex, GdiPoint(px, py), GdiPoint(px + 48, py + 48));
    else {
        IconTex* big = Theme::icon("ft-generic");
        if (big) dl->AddImage(big->tex, GdiPoint(px, py), GdiPoint(px + 48, py + 48));
    }
    float tx = px + 58;
    float tw = cw - 58;
    // wrap file name
    std::string name = d->file_name;
    if (Theme::MeasureText(Theme::font_semibold, name.c_str()).x > tw) {
        std::string l1 = Theme::Ellipsize(Theme::font_semibold, name, tw);
        dl->AddText(Theme::font_semibold, Theme::font_semibold->FontSize, GdiPoint(tx, py), Theme::C.text, l1.c_str());
    } else {
        dl->AddText(Theme::font_semibold, Theme::font_semibold->FontSize, GdiPoint(tx, py), Theme::C.text, name.c_str());
    }
    dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(tx, py + 26), Theme::C.text_muted, Model::status_text(*d).c_str());
    py += 66;
    Theme::ProgressBar((float)d->progress(), GdiPoint(cw, 8));
    py += 18;
    auto row = [&](const char* label, const std::string& value) {
        dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(px, py), Theme::C.text_muted, label);
        std::string v = Theme::Ellipsize(Theme::font_ui, value, cw - 86);
        dl->AddText(Theme::font_ui, Theme::font_ui->FontSize, GdiPoint(px + 86, py - 2), Theme::C.text, v.c_str());
        py += 25;
    };
    row(T("Size"), d->size > 0 ? util::fmt_bytes(d->size) : T("Unknown"));
    row(T("Downloaded"), util::fmt_bytes(d->downloaded_snapshot) + (d->size > 0 ? " (" + std::to_string((int)(d->progress() * 100)) + "%)" : ""));
    row(T("Transfer rate"), d->is_active() ? util::fmt_speed(d->speed) : "-");
    row(T("Time left"), (d->is_active() && d->speed > 1 && d->size > d->downloaded_snapshot) ? util::fmt_time_left((double)(d->size - d->downloaded_snapshot) / d->speed) : "-");
    row(T("Category"), d->category);
    row(T("Queue"), d->queue);
    row(T("Added"), util::fmt_date(d->added_at));
    row(T("Save to"), d->save_dir);
    py += 4;
    dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(px, py), Theme::C.text_muted, T("Address"));
    py += 18;
    // wrap URL into up to 3 lines
    {
        std::string rest = d->url;
        for (int line = 0; line < 3 && !rest.empty(); line++) {
            std::string part = Theme::Ellipsize(Theme::font_small, rest, cw);
            dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(px, py), Theme::C.link, part.c_str());
            if (part == rest) break;
            size_t cut = part.size() > 3 ? part.size() - 3 : part.size();
            rest = rest.substr(cut);
            py += 17;
        }
    }
    py += 14;
    float by = y + h - 44;
    gdi::SetScreenPos(GdiPoint(px, by));
    if (Theme::Button(T("Open"), GdiPoint(78, 30), false, d->status != (int)DStatus::Complete)) util::open_file(d->final_path());
    gdi::SetScreenPos(GdiPoint(px + 86, by));
    if (Theme::Button(T("Folder"), GdiPoint(78, 30))) reveal_download(*d);
    gdi::SetScreenPos(GdiPoint(px + 172, by));
    if (Theme::Button(T("Details"), GdiPoint(84, 30))) cmd_properties(d->id);
}

// ---------------- status bar ----------------

void App::draw_statusbar(float w, float h) {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint p = gdi::GetScreenPos();
    dl->AddRectFilled(p, GdiPoint(p.x + w, p.y + h), Theme::C.status_bg);
    dl->AddLine(GdiPoint(p.x, p.y + 0.5f), GdiPoint(p.x + w, p.y + 0.5f), Theme::C.status_line);
    int n = (int)items.size();
    std::string left = std::to_string(n) + (n == 1 ? T(" download") : T(" downloads"));
    if (!selection.empty()) left += " (" + std::to_string(selection.size()) + T(" selected)");
    dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(p.x + 10, p.y + 5), Theme::C.status_text, left.c_str());
    int active = 0;
    for (auto& d : items) if (d.is_active()) active++;
    std::string right;
    if (active > 0) {
        right = std::to_string(active) + T(" downloading") + ", " + util::fmt_speed(engine.total_speed());
    } else {
        right = T("Idle");
    }
    if (settings.speed_limit_on && settings.speed_limit_kbps > 0) {
        right += std::string("  |  ") + T("Limit: ") + std::to_string(settings.speed_limit_kbps) + " " + T("KB/sec");
    }
    float tw = Theme::MeasureText(Theme::font_small, right.c_str()).x;
    dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(p.x + w - tw - 10, p.y + 5), Theme::C.status_text, right.c_str());
}

// ---------------- toasts ----------------

void App::draw_toasts(float w, float bottom) {
    if (toasts.empty()) return;
    GdiCanvas* dl = gdi::Canvas();
    float tw = 420.0f;
    float th = 74.0f;
    float x = w - tw - 14 - ((settings.preview_pane && w > 700) ? 270.0f : 0.0f);
    float y = bottom - 10 - (float)toasts.size() * (th + 8);
    for (size_t i = 0; i < toasts.size(); i++) {
        Toast& t = toasts[i];
        GdiPoint a(x, y + i * (th + 8)), b(x + tw, y + i * (th + 8) + th);
        dl->AddRectFilled(GdiPoint(a.x + 2, a.y + 3), GdiPoint(b.x + 2, b.y + 3), GDI_RGBA(0, 0, 0, 40), 8.0f);
        dl->AddRectFilled(a, b, Theme::C.toast_bg, 8.0f);
        dl->AddRect(a, b, Theme::C.toast_border, 8.0f);
        GdiColor accent = t.kind == 1 ? Theme::C.success : (t.kind == 2 ? Theme::C.error : Theme::C.accent);
        dl->AddRectFilled(GdiPoint(a.x, a.y + 8), GdiPoint(a.x + 4, b.y - 8), accent, 2.0f);
        std::string title = t.kind == 3 ? T("Link copied to clipboard") : (t.kind == 1 ? T("Download complete") : (t.kind == 2 ? T("Download failed") : T("Instant Download Manager")));
        dl->AddText(Theme::font_semibold, Theme::font_semibold->FontSize, GdiPoint(a.x + 14, a.y + 10), Theme::C.text, title.c_str());
        std::string sub = t.kind == 3 ? t.url : t.text;
        float btn_y = b.y - 36.0f;
        float btn_h = 26.0f;
        float btn_right = b.x - 12.0f;
        float sub_max = tw - 28.0f;
        if (t.kind == 3) sub_max = (btn_right - 80.0f - 8.0f - 96.0f) - (a.x + 14.0f) - 8.0f;
        else if (t.kind == 1 && t.id) sub_max = (btn_right - 80.0f - 8.0f - 72.0f) - (a.x + 14.0f) - 8.0f;
        text_clipped(dl, Theme::font_small, GdiPoint(a.x + 14, a.y + 38), Theme::C.text_muted, sub, sub_max);
        if (t.kind == 3) {
            gdi::SetScreenPos(GdiPoint(btn_right - 80.0f, btn_y));
            if (Theme::Button(T("Dismiss"), GdiPoint(80, btn_h))) {
                toasts.erase(toasts.begin() + i);
                return;
            }
            gdi::SetScreenPos(GdiPoint(btn_right - 80.0f - 8.0f - 96.0f, btn_y));
            if (Theme::AccentButton(T("Download"), GdiPoint(96, btn_h))) {
                std::string url = t.url;
                toasts.erase(toasts.begin() + i);
                cmd_add_url(url);
                return;
            }
        } else if (t.kind == 1 && t.id) {
            gdi::SetScreenPos(GdiPoint(btn_right - 80.0f, btn_y));
            if (Theme::Button(T("Folder"), GdiPoint(80, btn_h))) {
                Download d;
                if (engine.get(t.id, d)) reveal_download(d);
            }
            gdi::SetScreenPos(GdiPoint(btn_right - 80.0f - 8.0f - 72.0f, btn_y));
            if (Theme::Button(T("Open"), GdiPoint(72, btn_h))) {
                Download d;
                if (engine.get(t.id, d)) util::open_file(d.final_path());
            }
        }
    }
}

void App::draw_drop_overlay() {
    if (!drag_hover) return;
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint sz = gdi::Input().DisplaySize;
    dl->AddRectFilled(GdiPoint(0, 0), sz, GDI_RGBA(0, 120, 212, 40));
    dl->AddRect(GdiPoint(8, 8), GdiPoint(sz.x - 8, sz.y - 8), Theme::C.accent, 10.0f, 0, 3.0f);
    text_center(dl, Theme::font_h1, GdiPoint(sz.x * 0.5f, sz.y * 0.5f), Theme::C.accent, T("Drop links or files to download"));
}

// ---------------- context menu ----------------

void App::draw_context_menu() {
    return; // native TrackPopupMenu is used instead (native_ui::open_row_context_menu)
    Theme::PushMenuStyle();
    if (gdi::BeginPopup("##row_ctx")) {
        const Download* d = find_item(ctx_row_id);
        if (d) {
            bool active = d->is_active() || d->status == (int)DStatus::Queued;
            bool resumable = d->status == (int)DStatus::Paused || d->status == (int)DStatus::Error;
            if (Theme::MenuItem("tb-resume", T("Resume"), nullptr, false, resumable)) cmd_resume_selected();
            if (Theme::MenuItem("tb-stop", T("Stop"), nullptr, false, active)) cmd_stop_selected();
            gdi::Divider();
            if (Theme::MenuItem("tb-delete", T("Remove"), "Del")) cmd_remove_selected(false);
            if (Theme::MenuItem("tb-delete", T("Remove with files"))) cmd_remove_selected(true);
            gdi::Divider();
            if (Theme::MenuItem("ft-generic", T("Open file"), nullptr, false, d->status == (int)DStatus::Complete)) cmd_open_selected();
            if (Theme::MenuItem("cat-folder", T("Open folder"))) cmd_open_folder_selected();
            if (Theme::MenuItem("tb-add-url", T("Copy URL"))) cmd_copy_url_selected();
            if (Theme::MenuItem("ft-text", T("Copy file path"))) cmd_copy_path_selected();
            gdi::Divider();
            if (Theme::MenuItem("tb-resume", T("Redownload"))) cmd_redownload_selected();
            if (Theme::MenuItem("tb-options", T("Properties..."))) cmd_properties(ctx_row_id);
            gdi::Divider();
            if (gdi::BeginMenu(T("Add to queue"))) {
                for (auto& q : engine.queues()) {
                    if (gdi::MenuItem(q.c_str())) cmd_add_to_queue(q);
                }
                gdi::EndMenu();
            }
            if (gdi::BeginMenu(T("Move to queue"))) {
                for (auto& q : engine.queues()) {
                    if (gdi::MenuItem(q.c_str())) cmd_move_to_queue(q);
                }
                gdi::EndMenu();
            }
        }
        gdi::EndPopup();
    }
    Theme::PopMenuStyle();
}

void App::handle_incoming_url(const std::string& url, const std::string& name) {
    std::string u = util::trim(url);
    if (!util::is_http_url(u)) return;
    std::string clean_name = name.substr(0, name.find_first_of("?#"));
    std::string ext = util::path_ext(clean_name);
    bool ext_from_url = false;
    if (ext.empty()) { ext = util::path_ext(util::url_filename(u)); ext_from_url = !ext.empty(); }
    if (ext_from_url && util::looks_like_domain_url(u)) return;
    if (!ext.empty() && !Model::file_type_allowed(settings, ext)) return;
    Download d;
    d.url = u;
    d.login = resolve_login_user(u);
    d.password = resolve_login_pass(u);
    d.file_name = util::sanitize_filename(util::url_filename(u));
    bool name_suggested = false;
    if (!name.empty()) {
        std::string sn = util::sanitize_filename(name);
        if (!sn.empty() && !util::path_ext(sn).empty()) { d.file_name = sn; name_suggested = true; }
    }
    if (d.file_name.empty()) d.file_name = T("download");
    d.category = Model::category_for_file(settings, d.file_name);
    d.save_dir = Model::category_dir(settings, d.category);
    d.conn_wanted = std::max(1, std::min(settings.connections, settings.allow_more_than_32 ? 64 : 32));
    d.status = (int)DStatus::Queued;
    d.added_at = time(nullptr);
    d.show_complete_dialog = settings.show_complete_dialog;
    add_history(u);
    cmd_probe_start(d, name_suggested);
}

void App::handle_command_line(const std::vector<std::string>& args) {
    std::vector<std::string> urls;
    for (auto& a : args) {
        std::string t = util::trim(a);
        if (util::is_http_url(t)) urls.push_back(t);
    }
    if (urls.empty()) return;
    if (urls.size() == 1) { cmd_add_url(urls[0]); return; }
    for (auto& u : urls) {
        Download d;
        d.url = u;
        d.file_name = util::url_filename(u);
        d.category = Model::category_for_file(settings, d.file_name);
        d.save_dir = Model::category_dir(settings, d.category);
        d.status = (int)DStatus::Queued;
        d.conn_wanted = settings.connections;
        engine.add(d);
    }
    toast(std::to_string(urls.size()) + T(" download(s) added"), 0);
}

void App::handle_dropped_files(const std::vector<std::string>& paths) {
    std::vector<std::string> urls;
    for (auto& p : paths) {
        std::string ext = util::path_ext(p);
        if (ext == "torrent") {
            cmd_torrent_reset();
            torrent_source = p;
            cmd_torrent_lookup();
            native_ui::open_add_torrent(*this);
            return;
        }
        if (ext == "txt" || ext == "lst" || ext == "csv") {
            std::string data = util::read_text_file(p);
            for (auto& line : util::split(data, '\n')) {
                std::string u = util::trim(line);
                if (util::is_http_url(u)) urls.push_back(u);
            }
        }
    }
    if (!urls.empty()) handle_command_line(urls);
}

void App::handle_dropped_text(const std::string& text) {
    std::vector<std::string> urls;
    for (auto& line : util::split(text, '\n')) {
        std::string u = util::trim(line);
        if (util::is_http_url(u)) urls.push_back(u);
    }
    if (!urls.empty()) handle_command_line(urls);
}


void App::draw_mini_mode() {
    if (!settings.mini_mode) return;
    GdiInputState& io = gdi::Input();
    gdi::SetPanelPos(GdiPoint(io.DisplaySize.x - 380, 116), GdiCond_FirstUseEver);
    gdi::SetPanelSize(GdiPoint(360, 0), GdiCond_Always);
    gdi::PushTheme(GdiVar_WindowRounding, 8.0f);
    gdi::PushColor(GdiColor_WindowBg, gdi::ToColorF(Theme::C.dialog_bg));
    gdi::PushColor(GdiColor_TitleBg, gdi::ToColorF(Theme::C.dialog_title));
    gdi::PushColor(GdiColor_TitleBgActive, gdi::ToColorF(Theme::C.dialog_title));
    gdi::PushColor(GdiColor_Border, gdi::ToColorF(Theme::C.dialog_border));
    if (gdi::BeginPanel(T("Mini mode"), nullptr, GdiWin_NoCollapse | GdiWin_AlwaysAutoResize)) {
        int shown = 0;
        for (auto& d : items) {
            if (!(d.is_active() || d.status == (int)DStatus::Queued)) continue;
            shown++;
            gdi::PushId((int)d.id);
            IconTex* tex = Theme::file_icon(d.file_name);
            if (tex) { gdi::DrawImage(tex->tex, GdiPoint(16, 16)); gdi::SameRow(); }
            gdi::Label(Theme::Ellipsize(Theme::font_ui, d.file_name, 200).c_str());
            gdi::SameRow();
            if (Theme::Button(T("Pause"), GdiPoint(56, 22))) engine.stop(d.id);
            Theme::ProgressBar((float)d.progress(), GdiPoint(320, 6));
            Theme::TextMuted(T("%s  %s  %s"), Model::status_text(d).c_str(), util::fmt_speed(d.speed).c_str(), d.size > 0 ? util::fmt_bytes(d.size).c_str() : "");
            gdi::PopId();
        }
        if (shown == 0) Theme::TextMuted(T("No active downloads"));
        gdi::AddSpace();
        if (Theme::Button(T("Show main window"), GdiPoint(140, 26))) show_main_window();
        gdi::SameRow();
        if (Theme::Button(T("Turn off mini mode"), GdiPoint(140, 26))) { settings.mini_mode = false; cmd_save(); }
    }
    gdi::EndPanel();
    gdi::PopColor(4);
    gdi::PopTheme();
}
