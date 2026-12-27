#include "native_ui.h"
#include "app.h"
#include "engine.h"
#include "model.h"
#include "i18n.h"
#include "theme.h"
#include "util.h"
#include "store.h"
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <string>
#include <vector>
#include <algorithm>

namespace native_ui {

static std::wstring W(const char* s) { return util::wide(s ? s : ""); }
static std::wstring W(const std::string& s) { return util::wide(s); }

static HINSTANCE inst() { return GetModuleHandleW(nullptr); }

static HFONT ui_font() {
    static HFONT f = nullptr;
    if (!f) {
        HDC dc = GetDC(nullptr);
        int h = -MulDiv(9, GetDeviceCaps(dc, LOGPIXELSY), 72);
        ReleaseDC(nullptr, dc);
        f = CreateFontW(h, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    }
    return f;
}

static HWND ctl(HWND parent, const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id, inst(), nullptr);
    if (c) SendMessageW(c, WM_SETFONT, (WPARAM)ui_font(), TRUE);
    return c;
}

static std::string get_text(HWND h) {
    if (!h) return "";
    int n = GetWindowTextLengthW(h);
    std::wstring w(n + 1, L'\0');
    GetWindowTextW(h, &w[0], n + 1);
    w.resize(n);
    return util::utf8(w);
}
static void set_text(HWND h, const std::string& s) { if (h) SetWindowTextW(h, W(s).c_str()); }
static int get_int(HWND h) { return _wtoi(W(get_text(h)).c_str()); }
static double get_double(HWND h) { return _wtof(W(get_text(h)).c_str()); }
static bool get_check(HWND h) { return h && SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED; }
static void set_check(HWND h, bool v) { if (h) SendMessageW(h, BM_SETCHECK, v ? BST_CHECKED : BST_UNCHECKED, 0); }

static void draw_field_border(HWND hwnd) {
    HDC dc = GetWindowDC(hwnd);
    if (!dc) return;
    RECT rc{};
    GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w > 1 && h > 1) {
        HBRUSH lb = CreateSolidBrush(RGB(0xC8, 0xC8, 0xC8));
        RECT rt{0, 0, w, 1}, rl{0, 0, 1, h}, rr{w - 1, 0, w, h};
        FillRect(dc, &rt, lb);
        FillRect(dc, &rl, lb);
        FillRect(dc, &rr, lb);
        DeleteObject(lb);
        HBRUSH db = CreateSolidBrush(RGB(0x20, 0x20, 0x20));
        RECT rb{0, h - 1, w, h};
        FillRect(dc, &rb, db);
        DeleteObject(db);
    }
    ReleaseDC(hwnd, dc);
}

static LRESULT CALLBACK border_sub_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC old = (WNDPROC)GetPropW(hwnd, L"idm_border_old");
    LRESULT r = old ? CallWindowProcW(old, hwnd, msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == WM_NCPAINT || msg == WM_PAINT) draw_field_border(hwnd);
    if (msg == WM_NCDESTROY) RemovePropW(hwnd, L"idm_border_old");
    return r;
}

void restyle_borders(HWND root) {
    if (!root) return;
    EnumChildWindows(root, [](HWND c, LPARAM) -> BOOL {
        if (GetPropW(c, L"idm_border_old")) return TRUE;
        wchar_t cls[64] = L"";
        GetClassNameW(c, cls, 64);
        bool is_edit = _wcsicmp(cls, L"Edit") == 0;
        bool is_combo = _wcsicmp(cls, L"ComboBox") == 0;
        bool is_lv = _wcsicmp(cls, WC_LISTVIEWW) == 0;
        if (!is_edit && !is_combo && !is_lv) return TRUE;
        WNDPROC old = (WNDPROC)SetWindowLongPtrW(c, GWLP_WNDPROC, (LONG_PTR)border_sub_proc);
        if (old) SetPropW(c, L"idm_border_old", (HANDLE)old);
        return TRUE;
    }, 0);
}

void mark_owner_visibility(HWND owner) {
    if (!owner) return;
    SetPropW(owner, L"idm_owner_was_visible", (HANDLE)(INT_PTR)(IsWindowVisible(owner) ? 1 : 0));
}

void activate_owner(HWND owner) {
    if (!owner) return;
    EnableWindow(owner, TRUE);
    if (!GetPropW(owner, L"idm_owner_was_visible")) return;
    if (IsIconic(owner)) ShowWindow(owner, SW_RESTORE);
    else ShowWindow(owner, SW_SHOW);
    HWND fg = GetForegroundWindow();
    DWORD fg_tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD my_tid = GetCurrentThreadId();
    if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, TRUE);
    BringWindowToTop(owner);
    SetForegroundWindow(owner);
    SetActiveWindow(owner);
    SetFocus(owner);
    if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, FALSE);
}

void bring_to_front(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    HWND fg = GetForegroundWindow();
    DWORD fg_tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD my_tid = GetCurrentThreadId();
    if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, TRUE);
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetActiveWindow(hwnd);
    if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, FALSE);
}

static void center_on(HWND dlg, HWND owner, int w, int h) {
    RECT mr{};
    if (owner) GetWindowRect(owner, &mr);
    else { mr.right = GetSystemMetrics(SM_CXSCREEN); mr.bottom = GetSystemMetrics(SM_CYSCREEN); }
    int x = mr.left + ((mr.right - mr.left) - w) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    SetWindowPos(dlg, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// ======================= native menu bar =======================

enum : UINT {
    CMD_BASE = 41000,
    CMD_ADD_URL, CMD_OPEN_TORRENT, CMD_ADD_MAGNET, CMD_BATCH, CMD_BATCH_CLIP, CMD_GRABBER,
    CMD_TOGGLE_DROP_TARGET,
    CMD_EXPORT_BACKUP, CMD_EXPORT_TEXT, CMD_EXPORT_CLIP, CMD_IMPORT_BACKUP, CMD_IMPORT_TEXT, CMD_IMPORT_CLIP,
    CMD_EXIT,
    CMD_STOP_SELECTED, CMD_REMOVE, CMD_REMOVE_FILES, CMD_RESUME_SELECTED, CMD_REDOWNLOAD,
    CMD_STOP_ALL, CMD_DELETE_COMPLETED, CMD_DELETE_MISSING, CMD_FIND, CMD_FIND_NEXT, CMD_SELECT_ALL,
    CMD_SCHEDULER, CMD_SPEED_ON, CMD_SPEED_OFF, CMD_SPEED_SETTINGS, CMD_STATISTICS, CMD_OPTIONS,
    CMD_TOGGLE_CATEGORIES, CMD_TOGGLE_PREVIEW, CMD_TOOLBAR_LARGE, CMD_TOOLBAR_SMALL, CMD_TOOLBAR_CUSTOMIZE, CMD_TOGGLE_MINI, CMD_TOGGLE_TRAY, CMD_COLUMNS,
    CMD_TOGGLE_DARK_SUPPORT, CMD_TOGGLE_ALWAYS_DARK, CMD_LANGUAGE,
    CMD_HELP, CMD_SHORTCUTS, CMD_ABOUT,
    CMD_START_QUEUE_BASE = 42000,
    CMD_STOP_QUEUE_BASE = 42100,
};

static HMENU g_menu = nullptr;
static std::string g_sig;
static std::vector<std::string> g_queues;

static void add_item(HMENU m, UINT id, const std::string& text, const char* accel = nullptr, bool checked = false, bool enabled = true) {
    std::wstring t = W(text);
    if (accel && *accel) { t += L"\t"; t += W(accel); }
    UINT flags = MF_STRING | (checked ? MF_CHECKED : MF_UNCHECKED) | (enabled ? 0 : MF_GRAYED);
    AppendMenuW(m, flags, id, t.c_str());
}

static void build_menu(App& app) {
    HMENU bar = CreateMenu();
    auto& s = app.settings;
    bool has_sel = !app.selection.empty();
    bool any_running = false, any_resumable = false, any_complete = false, any_missing = false, any_active_or_queued = false;
    for (auto& d : app.items) {
        if (d.status == (int)DStatus::Complete) { any_complete = true; if (d.file_missing) any_missing = true; }
        if (d.is_active() || d.status == (int)DStatus::Queued) any_active_or_queued = true;
    }
    for (auto id : app.target_ids()) {
        const Download* d = app.find_item(id);
        if (!d) continue;
        if (d->is_active() || d->status == (int)DStatus::Queued) any_running = true;
        if (d->status == (int)DStatus::Paused || d->status == (int)DStatus::Error) any_resumable = true;
    }
    bool main_running = app.engine.queue_running("Main download queue");
    auto queues = app.engine.queues();

    // Tasks
    HMENU tasks = CreatePopupMenu();
    add_item(tasks, CMD_ADD_URL, T("Add new download"), "Ctrl+N");
    add_item(tasks, CMD_OPEN_TORRENT, T("Open torrent file..."));
    add_item(tasks, CMD_ADD_MAGNET, T("Add magnet link..."));
    add_item(tasks, CMD_BATCH, T("Add batch download"));
    add_item(tasks, CMD_BATCH_CLIP, T("Add batch download from clipboard"));
    add_item(tasks, CMD_GRABBER, T("Link grabber..."));
    AppendMenuW(tasks, MF_SEPARATOR, 0, nullptr);
    add_item(tasks, CMD_TOGGLE_DROP_TARGET, T("Show drop target"), nullptr, s.drop_target);
    AppendMenuW(tasks, MF_SEPARATOR, 0, nullptr);
    HMENU exp = CreatePopupMenu();
    add_item(exp, CMD_EXPORT_BACKUP, T("Download list backup..."));
    AppendMenuW(exp, MF_SEPARATOR, 0, nullptr);
    add_item(exp, CMD_EXPORT_TEXT, T("To text file..."), nullptr, false, !app.items.empty());
    add_item(exp, CMD_EXPORT_CLIP, T("To clipboard"), nullptr, false, !app.items.empty());
    AppendMenuW(tasks, MF_POPUP, (UINT_PTR)exp, W(T("Export")).c_str());
    HMENU imp = CreatePopupMenu();
    add_item(imp, CMD_IMPORT_BACKUP, T("Download list backup..."));
    AppendMenuW(imp, MF_SEPARATOR, 0, nullptr);
    add_item(imp, CMD_IMPORT_TEXT, T("From text file..."));
    add_item(imp, CMD_IMPORT_CLIP, T("From clipboard"));
    AppendMenuW(tasks, MF_POPUP, (UINT_PTR)imp, W(T("Import")).c_str());
    AppendMenuW(tasks, MF_SEPARATOR, 0, nullptr);
    add_item(tasks, CMD_EXIT, T("Exit"), "Alt+F4");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)tasks, W(T("Tasks")).c_str());

    // File
    HMENU file = CreatePopupMenu();
    add_item(file, CMD_STOP_SELECTED, T("Stop Download"), nullptr, false, any_running);
    add_item(file, CMD_REMOVE, T("Remove"), "Del", false, has_sel);
    add_item(file, CMD_REMOVE_FILES, T("Remove with files"), nullptr, false, has_sel);
    add_item(file, CMD_RESUME_SELECTED, T("Download Now"), nullptr, false, any_resumable);
    add_item(file, CMD_REDOWNLOAD, T("Redownload"), nullptr, false, has_sel);
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, W(T("File")).c_str());

    // Downloads
    HMENU dl = CreatePopupMenu();
    add_item(dl, CMD_STOP_ALL, T("Pause All"), nullptr, false, any_active_or_queued);
    add_item(dl, CMD_STOP_ALL, T("Stop All"), nullptr, false, any_active_or_queued);
    AppendMenuW(dl, MF_SEPARATOR, 0, nullptr);
    add_item(dl, CMD_DELETE_COMPLETED, T("Delete All Completed"), nullptr, false, any_complete);
    add_item(dl, CMD_DELETE_MISSING, T("Delete Missing"), nullptr, false, any_missing);
    AppendMenuW(dl, MF_SEPARATOR, 0, nullptr);
    add_item(dl, CMD_FIND, T("Find (Ctrl-F)"));
    add_item(dl, CMD_FIND_NEXT, T("Find Next (F3)"));
    add_item(dl, CMD_SELECT_ALL, T("Select all"), "Ctrl+A", false, !app.items.empty());
    AppendMenuW(dl, MF_SEPARATOR, 0, nullptr);
    add_item(dl, CMD_SCHEDULER, T("Scheduler"));
    HMENU sq = CreatePopupMenu();
    for (size_t i = 0; i < queues.size() && i < 100; i++) add_item(sq, CMD_START_QUEUE_BASE + (UINT)i, queues[i], nullptr, false, !app.engine.queue_running(queues[i]));
    AppendMenuW(dl, MF_POPUP, (UINT_PTR)sq, W(T("Start queue")).c_str());
    HMENU tq = CreatePopupMenu();
    for (size_t i = 0; i < queues.size() && i < 100; i++) add_item(tq, CMD_STOP_QUEUE_BASE + (UINT)i, queues[i], nullptr, false, app.engine.queue_running(queues[i]));
    AppendMenuW(dl, MF_POPUP, (UINT_PTR)tq, W(T("Stop queue")).c_str());
    AppendMenuW(dl, MF_SEPARATOR, 0, nullptr);
    HMENU sl = CreatePopupMenu();
    add_item(sl, CMD_SPEED_ON, T("Turn on"), nullptr, s.speed_limit_on);
    add_item(sl, CMD_SPEED_OFF, T("Turn off"), nullptr, !s.speed_limit_on);
    AppendMenuW(sl, MF_SEPARATOR, 0, nullptr);
    add_item(sl, CMD_SPEED_SETTINGS, T("Settings..."));
    AppendMenuW(dl, MF_POPUP, (UINT_PTR)sl, W(T("Speed Limiter")).c_str());
    AppendMenuW(dl, MF_SEPARATOR, 0, nullptr);
    add_item(dl, CMD_STATISTICS, T("Statistics..."));
    add_item(dl, CMD_OPTIONS, T("Options"), "Ctrl+O");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)dl, W(T("Downloads")).c_str());

    // View
    HMENU view = CreatePopupMenu();
    add_item(view, CMD_TOGGLE_CATEGORIES, s.show_categories ? T("Hide categories") : T("Show categories"));
    add_item(view, CMD_TOGGLE_PREVIEW, s.preview_pane ? T("Hide preview pane") : T("Show preview pane"), "Alt+P");
    HMENU tb = CreatePopupMenu();
    add_item(tb, CMD_TOOLBAR_CUSTOMIZE, T("Customize..."));
    AppendMenuW(tb, MF_SEPARATOR, 0, nullptr);
    add_item(tb, CMD_TOOLBAR_LARGE, T("Large Buttons"), nullptr, !s.toolbar_small);
    add_item(tb, CMD_TOOLBAR_SMALL, T("Small Buttons"), nullptr, s.toolbar_small);
    AppendMenuW(view, MF_POPUP, (UINT_PTR)tb, W(T("Toolbar")).c_str());
    add_item(view, CMD_TOGGLE_MINI, T("Mini mode"), nullptr, s.mini_mode);
    add_item(view, CMD_TOGGLE_TRAY, T("Tray icon"), nullptr, s.tray_icon);
    add_item(view, CMD_COLUMNS, T("Customize URL List..."));
    add_item(view, CMD_TOGGLE_DARK_SUPPORT, T("Dark Mode support"), nullptr, s.dark_mode_support);
    add_item(view, CMD_TOGGLE_ALWAYS_DARK, T("Always dark"), nullptr, s.always_dark);
    AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
    add_item(view, CMD_LANGUAGE, T("Language..."));
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)view, W(T("View")).c_str());

    // Help
    HMENU help = CreatePopupMenu();
    add_item(help, CMD_HELP, T("Help contents"));
    add_item(help, CMD_SHORTCUTS, T("Keyboard shortcuts"));
    AppendMenuW(help, MF_SEPARATOR, 0, nullptr);
    add_item(help, CMD_ABOUT, T("About Instant Download Manager"));
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, W(T("Help")).c_str());

    SetMenu(app.hwnd, bar);
    if (g_menu) DestroyMenu(g_menu);
    g_menu = bar;
    g_queues = queues;
    DrawMenuBar(app.hwnd);
}

void menu_sync(App& app) {
    if (!app.hwnd) return;
    auto& s = app.settings;
    auto queues = app.engine.queues();
    std::string sig = i18n::current_code();
    for (auto& q : queues) { sig += "|"; sig += q; }
    sig += "|" + std::to_string(app.items.size()) + "|" + std::to_string(app.selection.size());
    sig += s.show_categories ? "1" : "0";
    sig += s.preview_pane ? "1" : "0";
    sig += s.toolbar_small ? "1" : "0";
    sig += s.mini_mode ? "1" : "0";
    sig += s.tray_icon ? "1" : "0";
    sig += s.dark_mode_support ? "1" : "0";
    sig += s.always_dark ? "1" : "0";
    sig += s.drop_target ? "1" : "0";
    sig += s.speed_limit_on ? "1" : "0";
    sig += s.language;
    if (sig != g_sig || !g_menu) {
        build_menu(app);
        g_sig = sig;
    }
}

bool menu_command(App& app, UINT id) {
    if (id < CMD_BASE) return false;
    if (id >= CMD_START_QUEUE_BASE && id < CMD_START_QUEUE_BASE + 100) {
        int i = (int)(id - CMD_START_QUEUE_BASE);
        if (i < (int)g_queues.size()) app.cmd_start_queue(g_queues[i]);
        return true;
    }
    if (id >= CMD_STOP_QUEUE_BASE && id < CMD_STOP_QUEUE_BASE + 100) {
        int i = (int)(id - CMD_STOP_QUEUE_BASE);
        if (i < (int)g_queues.size()) app.cmd_stop_queue(g_queues[i]);
        return true;
    }
    switch (id) {
        case CMD_ADD_URL: app.cmd_add_url(); return true;
        case CMD_OPEN_TORRENT: app.cmd_open_torrent(); return true;
        case CMD_ADD_MAGNET: app.cmd_add_magnet(); return true;
        case CMD_BATCH: app.cmd_batch(); return true;
        case CMD_BATCH_CLIP: app.cmd_batch_clipboard(); return true;
        case CMD_GRABBER: app.cmd_grabber(); return true;
        case CMD_TOGGLE_DROP_TARGET: app.settings.drop_target = !app.settings.drop_target; app.cmd_save(); return true;
        case CMD_EXPORT_BACKUP: app.cmd_export_backup(); return true;
        case CMD_EXPORT_TEXT: app.cmd_export_text(); return true;
        case CMD_EXPORT_CLIP: app.cmd_export_clipboard(); return true;
        case CMD_IMPORT_BACKUP: app.cmd_import_backup(); return true;
        case CMD_IMPORT_TEXT: app.cmd_import_text(); return true;
        case CMD_IMPORT_CLIP: app.cmd_import_clipboard(); return true;
        case CMD_EXIT: app.force_quit = true; app.quit(); return true;
        case CMD_STOP_SELECTED: app.cmd_stop_selected(); return true;
        case CMD_REMOVE: app.cmd_remove_selected(false); return true;
        case CMD_REMOVE_FILES: app.cmd_remove_selected(true); return true;
        case CMD_RESUME_SELECTED: app.cmd_resume_selected(); return true;
        case CMD_REDOWNLOAD: app.cmd_redownload_selected(); return true;
        case CMD_STOP_ALL: app.cmd_stop_all(); return true;
        case CMD_DELETE_COMPLETED: app.cmd_delete_completed(); return true;
        case CMD_DELETE_MISSING: app.cmd_delete_missing(); return true;
        case CMD_FIND: app.cmd_find(); return true;
        case CMD_FIND_NEXT: app.cmd_find_next(); return true;
        case CMD_SELECT_ALL: app.cmd_select_all(); return true;
        case CMD_SCHEDULER: app.cmd_scheduler(); return true;
        case CMD_SPEED_ON: app.settings.speed_limit_on = true; if (app.settings.speed_limit_kbps <= 0) app.settings.speed_limit_kbps = 500; app.cmd_apply_settings(); return true;
        case CMD_SPEED_OFF: app.settings.speed_limit_on = false; app.cmd_apply_settings(); return true;
        case CMD_SPEED_SETTINGS: app.cmd_speed_limiter(); return true;
        case CMD_STATISTICS: app.cmd_statistics(); return true;
        case CMD_OPTIONS: app.cmd_options(); return true;
        case CMD_TOGGLE_CATEGORIES: app.settings.show_categories = !app.settings.show_categories; app.cmd_save(); return true;
        case CMD_TOGGLE_PREVIEW: app.settings.preview_pane = !app.settings.preview_pane; app.cmd_save(); return true;
        case CMD_TOOLBAR_LARGE: app.settings.toolbar_small = false; app.cmd_save(); return true;
        case CMD_TOOLBAR_SMALL: app.settings.toolbar_small = true; app.cmd_save(); return true;
        case CMD_TOOLBAR_CUSTOMIZE: app.cmd_options(); return true;
        case CMD_TOGGLE_MINI: app.settings.mini_mode = !app.settings.mini_mode; app.cmd_save(); return true;
        case CMD_TOGGLE_TRAY: app.settings.tray_icon = !app.settings.tray_icon; app.cmd_tray_update(); app.cmd_save(); return true;
        case CMD_COLUMNS: app.cmd_columns(); return true;
        case CMD_TOGGLE_DARK_SUPPORT: app.settings.dark_mode_support = !app.settings.dark_mode_support; app.cmd_theme_changed(); app.cmd_save(); return true;
        case CMD_TOGGLE_ALWAYS_DARK: app.settings.always_dark = !app.settings.always_dark; app.cmd_theme_changed(); app.cmd_save(); return true;
        case CMD_LANGUAGE: app.cmd_language(); return true;
        case CMD_HELP: app.cmd_about(); return true;
        case CMD_SHORTCUTS: app.cmd_shortcuts(); return true;
        case CMD_ABOUT: app.cmd_about(); return true;
    }
    return false;
}

// ======================= message box =======================

void message(App& app, const std::string& text, const std::string& title, UINT flags) {
    MessageBoxW(app.hwnd, W(text).c_str(), W(title).c_str(), flags);
}

// ======================= confirm dialog =======================

struct ConfirmState {
    App* app = nullptr;
    HWND hwnd = nullptr;
    std::function<void()> action;
};
static ConfirmState* g_confirm = nullptr;

static LRESULT CALLBACK confirm_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ConfirmState* st = (ConfirmState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
            st = (ConfirmState*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            std::string text = st->app->confirm_text;
            ctl(hwnd, L"STATIC", W(text).c_str(), SS_LEFT, 20, 20, 400, 90, 0);
            ctl(hwnd, WC_BUTTONW, W(T("OK")).c_str(), BS_DEFPUSHBUTTON, 250, 126, 86, 28, IDOK);
            ctl(hwnd, WC_BUTTONW, W(T("Cancel")).c_str(), BS_PUSHBUTTON, 344, 126, 86, 28, IDCANCEL);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDOK) {
                auto action = st->action;
                DestroyWindow(hwnd);
                if (action) action();
                return 0;
            }
            if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            if (g_confirm == st) g_confirm = nullptr;
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_confirm(App& app, const std::string& text, std::function<void()> action) {
    if (g_confirm) { DestroyWindow(g_confirm->hwnd); }
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = confirm_proc;
        wc.hInstance = inst();
        wc.lpszClassName = L"IDMConfirmDlg";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        reg = true;
    }
    app.confirm_text = text;
    ConfirmState* st = new ConfirmState();
    st->app = &app;
    st->action = std::move(action);
    RECT rc{0, 0, 450, 170};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT mr{}; GetWindowRect(app.hwnd, &mr);
    int x = mr.left + ((mr.right - mr.left) - w) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    g_confirm = st;
    mark_owner_visibility(app.hwnd);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"IDMConfirmDlg", W(T("Instant Download Manager")).c_str(), style, x, y, w, h, app.hwnd, nullptr, inst(), st);
    restyle_borders(hwnd);
    if (!hwnd) { g_confirm = nullptr; delete st; return; }
    EnableWindow(app.hwnd, FALSE);
    SetForegroundWindow(hwnd);
}

// ======================= duplicate dialog =======================

struct DupState {
    App* app = nullptr;
    HWND hwnd = nullptr;
    uint64_t id = 0;
    bool resolved = false;
};
static DupState* g_dup = nullptr;

static void dup_resolve(DupState* st, int action) {
    if (!st || st->resolved) return;
    st->resolved = true;
    st->app->engine.resolve_duplicate(st->id, action);
}

static LRESULT CALLBACK dup_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    DupState* st = (DupState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
            st = (DupState*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            ctl(hwnd, L"STATIC", W(T("A file with the same name already exists in the save folder:")).c_str(), SS_LEFT, 20, 18, 470, 20, 0);
            ctl(hwnd, L"STATIC", W(st->app->dup_name).c_str(), SS_LEFT, 20, 44, 470, 22, 0);
            ctl(hwnd, L"STATIC", W(T("Choose what to do with the new download.")).c_str(), SS_LEFT, 20, 74, 470, 20, 0);
            ctl(hwnd, WC_BUTTONW, W(T("Rename")).c_str(), BS_DEFPUSHBUTTON, 150, 116, 96, 28, 301);
            ctl(hwnd, WC_BUTTONW, W(T("Overwrite")).c_str(), BS_PUSHBUTTON, 254, 116, 96, 28, 302);
            ctl(hwnd, WC_BUTTONW, W(T("Skip")).c_str(), BS_PUSHBUTTON, 358, 116, 86, 28, 303);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == 301) { dup_resolve(st, 1); DestroyWindow(hwnd); return 0; }
            if (id == 302) { dup_resolve(st, 2); DestroyWindow(hwnd); return 0; }
            if (id == 303) { dup_resolve(st, 3); DestroyWindow(hwnd); return 0; }
            return 0;
        }
        case WM_CLOSE: dup_resolve(st, -1); DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            if (g_dup == st) g_dup = nullptr;
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_duplicate(App& app, uint64_t id, const std::string& name) {
    if (g_dup) { dup_resolve(g_dup, -1); DestroyWindow(g_dup->hwnd); }
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = dup_proc;
        wc.hInstance = inst();
        wc.lpszClassName = L"IDMDupDlg";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        reg = true;
    }
    app.dup_id = id;
    app.dup_name = name;
    DupState* st = new DupState();
    st->app = &app;
    st->id = id;
    RECT rc{0, 0, 510, 160};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT mr{}; GetWindowRect(app.hwnd, &mr);
    int x = mr.left + ((mr.right - mr.left) - w) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    g_dup = st;
    mark_owner_visibility(app.hwnd);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"IDMDupDlg", W(T("File already exists")).c_str(), style, x, y, w, h, app.hwnd, nullptr, inst(), st);
    restyle_borders(hwnd);
    if (!hwnd) { g_dup = nullptr; delete st; return; }
    EnableWindow(app.hwnd, FALSE);
    SetForegroundWindow(hwnd);
}

// ======================= Add URL dialog =======================

struct AddUrlState {
    App* app = nullptr;
    HWND hwnd = nullptr;
    HWND url = nullptr, auth = nullptr, login = nullptr, pass = nullptr, pagefiles = nullptr, dir = nullptr, err = nullptr;
};
static AddUrlState* g_addurl = nullptr;
static std::vector<std::string> g_addurl_history;
static int g_addurl_hist_pos = -1;

static void addurl_set_error(AddUrlState* st, const std::string& msg) {
    if (st->err) SetWindowTextW(st->err, W(msg).c_str());
}

static LRESULT CALLBACK addurl_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    AddUrlState* st = (AddUrlState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
            st = (AddUrlState*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            ctl(hwnd, L"STATIC", W(T("Address")).c_str(), SS_LEFT, 12, 14, 50, 16, 0);
            st->url = ctl(hwnd, WC_COMBOBOXW, W(app->add_url).c_str(), CBS_DROPDOWN | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 68, 11, 396, 200, 200);
            for (auto& h : app->settings.url_history) SendMessageW(st->url, CB_ADDSTRING, 0, (LPARAM)W(h).c_str());
            if (!app->add_url.empty()) SetWindowTextW(st->url, W(app->add_url).c_str());
            ctl(hwnd, L"STATIC", L"", BS_GROUPBOX, 11, 45, 453, 40, 0);
            st->auth = ctl(hwnd, WC_BUTTONW, W(T("Use authorization")).c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, 20, 39, 160, 18, 201);
            set_check(st->auth, app->add_auth);
            ctl(hwnd, L"STATIC", W(T("Login")).c_str(), SS_LEFT, 84, 60, 50, 16, 0);
            st->login = ctl(hwnd, L"EDIT", W(app->add_login).c_str(), WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, 116, 55, 117, 23, 202);
            ctl(hwnd, L"STATIC", W(T("Password")).c_str(), SS_LEFT, 289, 60, 60, 16, 0);
            st->pass = ctl(hwnd, L"EDIT", W(app->add_pass).c_str(), WS_BORDER | ES_AUTOHSCROLL | ES_PASSWORD | WS_TABSTOP, 342, 55, 113, 23, 203);
            st->pagefiles = ctl(hwnd, WC_BUTTONW, W(T("Add the page's files instead of the page")).c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, 20, 94, 400, 18, 204);
            set_check(st->pagefiles, app->add_page_files);
            st->err = ctl(hwnd, L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, 140, 42, 325, 16, 205);
            ctl(hwnd, WC_BUTTONW, W(T("OK")).c_str(), BS_DEFPUSHBUTTON | WS_TABSTOP, 475, 11, 79, 23, IDOK);
            ctl(hwnd, WC_BUTTONW, W(T("Cancel")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, 475, 40, 79, 23, IDCANCEL);
            EnableWindow(st->login, get_check(st->auth));
            EnableWindow(st->pass, get_check(st->auth));
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            HWND c = (HWND)lp;
            if (st && c == st->err) {
                SetTextColor(dc, RGB(200, 30, 30));
                SetBkMode(dc, TRANSPARENT);
                return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
            }
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (id == 200 && code == EN_CHANGE) {
                if (st->err) SetWindowTextW(st->err, L"");
                return 0;
            }
            if (id == 201 && code == BN_CLICKED) {
                bool on = get_check(st->auth);
                EnableWindow(st->login, on);
                EnableWindow(st->pass, on);
                return 0;
            }
            if (id == IDOK) {
                App* app = st->app;
                std::string url = util::trim(get_text(st->url));
                if (url.empty() || (!util::is_http_url(url) && !util::starts_with(util::lower(url), "magnet:"))) {
                    addurl_set_error(st, T("Invalid address"));
                    SetFocus(st->url);
                    return 0;
                }
                app->add_url = url;
                app->add_auth = get_check(st->auth);
                app->add_login = get_text(st->login);
                app->add_pass = get_text(st->pass);
                app->add_page_files = get_check(st->pagefiles);
                DestroyWindow(hwnd);
                app->cmd_add_url_ok();
                return 0;
            }
            if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            if (g_addurl == st) g_addurl = nullptr;
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_add_url(App& app) {
    if (g_addurl) { bring_to_front(g_addurl->hwnd); return; }
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = addurl_proc;
        wc.hInstance = inst();
        wc.lpszClassName = L"IDMAddUrlDlg";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        reg = true;
    }
    g_addurl_history = app.settings.url_history;
    g_addurl_hist_pos = -1;
    AddUrlState* st = new AddUrlState();
    st->app = &app;
    bool owner_visible = IsWindowVisible(app.hwnd) != 0;
    RECT rc{0, 0, 560, 115};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    int x, y;
    if (owner_visible) {
        RECT mr{}; GetWindowRect(app.hwnd, &mr);
        x = mr.left + ((mr.right - mr.left) - w) / 2;
        y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    } else {
        POINT pt{}; GetCursorPos(&pt);
        HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{}; mi.cbSize = sizeof(mi);
        RECT wa{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        if (mon && GetMonitorInfoW(mon, &mi)) wa = mi.rcWork;
        x = wa.left + ((wa.right - wa.left) - w) / 2;
        y = wa.top + ((wa.bottom - wa.top) - h) / 2;
    }
    g_addurl = st;
    mark_owner_visibility(app.hwnd);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"IDMAddUrlDlg", W(T("Enter new address to download")).c_str(), style, x, y, w, h, owner_visible ? app.hwnd : nullptr, nullptr, inst(), st);
    restyle_borders(hwnd);
    if (!hwnd) { g_addurl = nullptr; delete st; return; }
    if (owner_visible) EnableWindow(app.hwnd, FALSE);
    bring_to_front(hwnd);
    SetFocus(st->url);
    SendMessageW(st->url, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
}

bool dialog_key(HWND top, WPARAM vk) {
    if (!top || !IsWindow(top)) return false;
    wchar_t cls[64] = L"";
    GetClassNameW(top, cls, 64);
    HWND focus = GetFocus();
    bool on_button = focus && GetParent(focus) == top && [&] {
        wchar_t fc[64] = L"";
        GetClassNameW(focus, fc, 64);
        return _wcsicmp(fc, L"Button") == 0;
    }();
    if (wcscmp(cls, L"IDMAddUrlDlg") == 0) {
        if (g_addurl && focus) {
            HWND combo = g_addurl->url;
            bool in_combo = focus == combo || GetParent(focus) == combo;
            if (in_combo && (vk == VK_UP || vk == VK_DOWN)) {
                if (SendMessageW(combo, CB_GETDROPPEDSTATE, 0, 0)) return false;
                if (!g_addurl_history.empty()) {
                    int n = (int)g_addurl_history.size();
                    if (vk == VK_DOWN) g_addurl_hist_pos = g_addurl_hist_pos < 0 ? 0 : std::min(g_addurl_hist_pos + 1, n - 1);
                    else g_addurl_hist_pos = g_addurl_hist_pos < 0 ? 0 : std::max(g_addurl_hist_pos - 1, 0);
                    SetWindowTextW(combo, W(g_addurl_history[g_addurl_hist_pos]).c_str());
                    SendMessageW(combo, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
                }
                return true;
            }
            if (in_combo && SendMessageW(combo, CB_GETDROPPEDSTATE, 0, 0)) return false;
        }
        if (vk == VK_RETURN && !on_button) { SendMessageW(top, WM_COMMAND, IDOK, 0); return true; }
        if (vk == VK_ESCAPE) { SendMessageW(top, WM_COMMAND, IDCANCEL, 0); return true; }
        return false;
    }
    if (wcscmp(cls, L"IDMCompleteWnd") == 0) {
        if (vk == VK_RETURN && !on_button) { SendMessageW(top, WM_COMMAND, 901, 0); return true; }
        if (vk == VK_ESCAPE) { SendMessageW(top, WM_COMMAND, IDCANCEL, 0); return true; }
        return false;
    }
    if (wcscmp(cls, L"IDMProgWnd") == 0) {
        if (vk == VK_ESCAPE) { SendMessageW(top, WM_CLOSE, 0, 0); return true; }
        return false;
    }
    if (wcscmp(cls, L"IDMOptionsDlg") == 0 || wcscmp(cls, L"IDMConfirmDlg") == 0 || wcscmp(cls, L"IDMDupDlg") == 0 ||
        wcscmp(cls, L"IDMTestIntDlg") == 0 || wcscmp(cls, L"IDMKeysDlg") == 0 || wcscmp(cls, L"IDMExpImpDlg") == 0 ||
        wcscmp(cls, L"IDMFiDlg") == 0 || wcscmp(cls, L"IDMPropDlg") == 0 || wcscmp(cls, L"IDMColsDlg") == 0 ||
        wcscmp(cls, L"IDMStatsDlg") == 0 || wcscmp(cls, L"IDMSlDlg") == 0 || wcscmp(cls, L"IDMLangDlg") == 0 ||
        wcscmp(cls, L"IDMQnDlg") == 0 || wcscmp(cls, L"IDMCatDlg") == 0 || wcscmp(cls, L"IDMSchedDlg") == 0 ||
        wcscmp(cls, L"IDMGrabDlg") == 0 || wcscmp(cls, L"IDMBatchDlg") == 0 || wcscmp(cls, L"IDMTorrentDlg") == 0) {
        if (vk == VK_RETURN && !on_button) { SendMessageW(top, WM_COMMAND, IDOK, 0); return true; }
        if (vk == VK_ESCAPE) { SendMessageW(top, WM_COMMAND, IDCANCEL, 0); return true; }
        return false;
    }
    return false;
}

// ======================= Row context menu =======================

enum {
    CTX_RESUME = 43001, CTX_STOP, CTX_REMOVE, CTX_REMOVE_FILES,
    CTX_OPEN_FILE, CTX_OPEN_FOLDER, CTX_COPY_URL, CTX_COPY_PATH,
    CTX_REDOWNLOAD, CTX_PROPERTIES,
    CTX_ADD_QUEUE_BASE = 43100, CTX_MOVE_QUEUE_BASE = 43200
};

void open_row_context_menu(App& app, uint64_t row_id, int screen_x, int screen_y) {
    const Download* d = app.find_item(row_id);
    if (!d) return;
    bool active = d->is_active() || d->status == (int)DStatus::Queued;
    bool resumable = d->status == (int)DStatus::Paused || d->status == (int)DStatus::Error;
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING | (resumable ? 0 : MF_GRAYED), CTX_RESUME, W(T("Resume")).c_str());
    AppendMenuW(menu, MF_STRING | (active ? 0 : MF_GRAYED), CTX_STOP, W(T("Stop")).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CTX_REMOVE, W(T("Remove\tDel")).c_str());
    AppendMenuW(menu, MF_STRING, CTX_REMOVE_FILES, W(T("Remove with files")).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (d->status == (int)DStatus::Complete ? 0 : MF_GRAYED), CTX_OPEN_FILE, W(T("Open file")).c_str());
    AppendMenuW(menu, MF_STRING, CTX_OPEN_FOLDER, W(T("Open folder")).c_str());
    AppendMenuW(menu, MF_STRING, CTX_COPY_URL, W(T("Copy URL")).c_str());
    AppendMenuW(menu, MF_STRING, CTX_COPY_PATH, W(T("Copy file path")).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, CTX_REDOWNLOAD, W(T("Redownload")).c_str());
    AppendMenuW(menu, MF_STRING, CTX_PROPERTIES, W(T("Properties...")).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    auto queues = app.engine.queues();
    HMENU addq = CreatePopupMenu();
    HMENU moveq = CreatePopupMenu();
    for (size_t i = 0; i < queues.size() && i < 90; i++) {
        AppendMenuW(addq, MF_STRING, CTX_ADD_QUEUE_BASE + (UINT)i, W(queues[i]).c_str());
        AppendMenuW(moveq, MF_STRING, CTX_MOVE_QUEUE_BASE + (UINT)i, W(queues[i]).c_str());
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)addq, W(T("Add to queue")).c_str());
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)moveq, W(T("Move to queue")).c_str());
    int cmd = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screen_x, screen_y, 0, app.hwnd, nullptr);
    DestroyMenu(menu);
    if (cmd <= 0) return;
    if (cmd >= CTX_ADD_QUEUE_BASE && cmd < CTX_ADD_QUEUE_BASE + 100) {
        size_t i = (size_t)(cmd - CTX_ADD_QUEUE_BASE);
        if (i < queues.size()) app.cmd_add_to_queue(queues[i]);
        return;
    }
    if (cmd >= CTX_MOVE_QUEUE_BASE && cmd < CTX_MOVE_QUEUE_BASE + 100) {
        size_t i = (size_t)(cmd - CTX_MOVE_QUEUE_BASE);
        if (i < queues.size()) app.cmd_move_to_queue(queues[i]);
        return;
    }
    switch (cmd) {
        case CTX_RESUME: app.cmd_resume_selected(); break;
        case CTX_STOP: app.cmd_stop_selected(); break;
        case CTX_REMOVE: app.cmd_remove_selected(false); break;
        case CTX_REMOVE_FILES: app.cmd_remove_selected(true); break;
        case CTX_OPEN_FILE: app.cmd_open_selected(); break;
        case CTX_OPEN_FOLDER: app.cmd_open_folder_selected(); break;
        case CTX_COPY_URL: app.cmd_copy_url_selected(); break;
        case CTX_COPY_PATH: app.cmd_copy_path_selected(); break;
        case CTX_REDOWNLOAD: app.cmd_redownload_selected(); break;
        case CTX_PROPERTIES: app.cmd_properties(row_id); break;
    }
}

// ======================= Options dialog =======================

enum {
    ID_TABCTRL = 100,
    ID_OK = 101,
    ID_CANCEL = 102,
    ID_LV = 400,
};

struct OptState {
    App* app = nullptr;
    HWND hwnd = nullptr;
    HWND tabs = nullptr;
    HWND page = nullptr;
    Settings s;
    int tab = 0;
    std::vector<HWND> ctrls;
    std::vector<std::string> cats;
    std::vector<std::string> lang_codes;
    bool filling = false;
};
static OptState* g_opt = nullptr;

static HFONT opt_head_font() {
    static HFONT f = nullptr;
    if (!f) {
        HDC dc = GetDC(nullptr);
        int h = -MulDiv(12, GetDeviceCaps(dc, LOGPIXELSY), 72);
        ReleaseDC(nullptr, dc);
        f = CreateFontW(h, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Semibold");
    }
    return f;
}

static int g_opt_off = 0;

static void opt_clear(OptState* st) {
    for (HWND h : st->ctrls) if (IsWindow(h)) DestroyWindow(h);
    st->ctrls.clear();
}

static HWND opt_cb(OptState* st, int id, const char* label, int x, int y, int w, bool val) {
    HWND h = ctl(st->page, WC_BUTTONW, W(label).c_str(), BS_AUTOCHECKBOX, x, y + g_opt_off, w, 24, id);
    set_check(h, val);
    st->ctrls.push_back(h);
    return h;
}
static HWND opt_edit(OptState* st, int id, const std::string& val, int x, int y, int w, DWORD extra = 0) {
    HWND h = ctl(st->page, L"EDIT", W(val).c_str(), WS_BORDER | ES_AUTOHSCROLL | extra, x, y + g_opt_off, w, 24, id);
    st->ctrls.push_back(h);
    return h;
}
static HWND opt_static(OptState* st, const char* text, int x, int y, int w, int h = 20) {
    HWND c = ctl(st->page, L"STATIC", W(text).c_str(), SS_LEFT, x, y + g_opt_off, w, h, 0);
    st->ctrls.push_back(c);
    return c;
}
static HWND opt_btn(OptState* st, int id, const char* text, int x, int y, int w, int h = 26) {
    HWND c = ctl(st->page, WC_BUTTONW, W(text).c_str(), BS_PUSHBUTTON, x, y + g_opt_off, w, h, id);
    st->ctrls.push_back(c);
    return c;
}
static HWND opt_group(OptState* st, const char* text, int x, int y, int w, int h) {
    HWND c = ctl(st->page, L"STATIC", L"", BS_GROUPBOX, x, y + g_opt_off, w, h, 0);
    st->ctrls.push_back(c);
    HWND cap = ctl(st->page, L"STATIC", W(text).c_str(), SS_LEFT, x + 10, y + g_opt_off - 8, w - 20, 18, 0);
    st->ctrls.push_back(cap);
    return c;
}
static HWND opt_cb_ex(OptState* st, int id, const char* label, int x, int y, int w, bool val, bool enabled) {
    HWND h = ctl(st->page, WC_BUTTONW, W(label).c_str(), BS_AUTOCHECKBOX, x, y + g_opt_off, w, 20, id);
    set_check(h, val);
    if (!enabled) EnableWindow(h, FALSE);
    st->ctrls.push_back(h);
    return h;
}
static HWND opt_btn_ex(OptState* st, int id, const char* text, int x, int y, int w, int h, bool enabled) {
    HWND c = opt_btn(st, id, text, x, y, w, h);
    if (!enabled) EnableWindow(c, FALSE);
    return c;
}
static HWND opt_combo(OptState* st, int id, const std::vector<std::string>& items, int sel, int x, int y, int w) {
    HWND c = ctl(st->page, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_BORDER, x, y + g_opt_off, w, 200, id);
    for (auto& it : items) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)W(it).c_str());
    SendMessageW(c, CB_SETCURSEL, sel < 0 ? 0 : sel, 0);
    st->ctrls.push_back(c);
    return c;
}

static void opt_fill_logins(OptState* st) {
    HWND lv = GetDlgItem(st->page, ID_LV);
    if (!lv) return;
    ListView_DeleteAllItems(lv);
    for (size_t i = 0; i < st->s.logins.size(); i++) {
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = (int)i;
        std::wstring host = W(st->s.logins[i].host);
        it.pszText = &host[0];
        ListView_InsertItem(lv, &it);
        std::wstring user = W(st->s.logins[i].user);
        ListView_SetItemText(lv, (int)i, 1, &user[0]);
        std::wstring pass = W("********");
        ListView_SetItemText(lv, (int)i, 2, &pass[0]);
    }
}

static const char* opt_section_title(int tab);

static void opt_build(OptState* st, int tab) {
    opt_clear(st);
    st->tab = tab;
    g_opt_off = 46;
    {
        HWND hd = ctl(st->page, L"STATIC", W(opt_section_title(tab)).c_str(), SS_LEFT, 12, 4, 440, 26, 0);
        SendMessageW(hd, WM_SETFONT, (WPARAM)opt_head_font(), TRUE);
        st->ctrls.push_back(hd);
        HWND ln = ctl(st->page, L"STATIC", L"", SS_ETCHEDHORZ, 0, 32, 478, 2, 0);
        st->ctrls.push_back(ln);
    }
    st->cats.clear();
    st->lang_codes.clear();
    Settings& s = st->s;
    switch (tab) {
        case 0: {
            struct GenRow { const char* label; bool val; bool enabled; };
            GenRow rows[] = {
                {T("Launch Instant Download Manager on startup"), s.launch_on_startup, true},
                {T("Offer to download links copied to the clipboard"), s.clipboard_monitor, true},
                {T("Extend the availability of Manifest 2 Chrome extensions"), s.mv2_extensions, false},
                {T("Use advanced browser integration"), s.advanced_integration, true},
                {T("Confirm before deleting downloads"), s.confirm_delete, true},
                {T("Delete files for good, without the Recycle Bin"), s.delete_for_good, true},
                {T("Keep private-window downloads in the list"), s.keep_private_downloads, true},
                {T("Keep download statistics"), s.keep_stats, true},
                {T("Minimize to the notification area"), s.minimize_to_tray, true},
                {T("Keep running when closing the window"), s.close_to_tray, true},
                {T("Show the icon in the notification area"), s.tray_icon, true},
                {T("Show downloads when the notification area icon is clicked"), s.tray_panel, true},
                {T("Send crash reports automatically"), s.crash_send, true},
            };
            int y = 0;
            for (int i = 0; i < 13; i++) {
                opt_cb_ex(st, 200 + i, rows[i].label, 20, y, 438, rows[i].val, rows[i].enabled);
                y += 19;
            }
            y += 8;
            opt_static(st, T("Shortcut to show or hide window:"), 20, y + 4, 230);
            {
                HWND hk = ctl(st->page, L"EDIT", W(s.show_hide_hotkey.empty() ? T("None") : s.show_hide_hotkey).c_str(), WS_BORDER | ES_READONLY | ES_CENTER, 250, y + g_opt_off, 130, 24, 220);
                st->ctrls.push_back(hk);
            }
            opt_btn(st, 221, T("Clear"), 388, y, 70, 24);
            y += 34;
            opt_group(st, T("Capture downloads from the following browsers:"), 20, y, 438, 132);
            {
                HWND lv = ctl(st->page, WC_LISTVIEWW, L"", LVS_REPORT | LVS_NOCOLUMNHEADER | LVS_SINGLESEL | WS_BORDER, 36, y + 16 + g_opt_off, 406, 104, 230);
                ListView_SetExtendedListViewStyle(lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
                LVCOLUMNW lc{};
                lc.mask = LVCF_TEXT | LVCF_WIDTH;
                lc.cx = 380;
                lc.pszText = (LPWSTR)L"";
                ListView_InsertColumn(lv, 0, &lc);
                st->filling = true;
                for (size_t i = 0; i < s.browsers.size(); i++) {
                    LVITEMW it{};
                    it.mask = LVIF_TEXT;
                    it.iItem = (int)i;
                    std::wstring nm = W(s.browsers[i].first);
                    it.pszText = &nm[0];
                    ListView_InsertItem(lv, &it);
                    ListView_SetCheckState(lv, (int)i, s.browsers[i].second ? TRUE : FALSE);
                }
                st->filling = false;
                st->ctrls.push_back(lv);
            }
            y += 140;
            opt_btn(st, 240, T("Test browser integration..."), 20, y, 180, 26);
            opt_btn_ex(st, 241, T("Add browser..."), 348, y, 110, 26, false);
            y += 34;
            opt_static(st, T("Customize keys to prevent or force downloading with IDM"), 20, y + 4, 350);
            opt_btn(st, 242, T("Keys..."), 378, y, 80, 26);
            y += 32;
            opt_static(st, T("Customize IDM menu items in context menu of browsers"), 20, y + 4, 350);
            opt_btn_ex(st, 243, T("Edit..."), 378, y, 80, 26, false);
            y += 32;
            opt_static(st, T("Customize IDM Download panels in browsers"), 20, y + 4, 350);
            opt_btn(st, 244, T("Edit..."), 378, y, 80, 26);
            break;
        }
        case 1: {
            opt_static(st, T("Files with these extensions are saved to their category's folder."), 20, 16, 438);
            st->cats = Model::all_categories(s);
            int y = 44;
            for (size_t i = 0; i < st->cats.size() && y < 460; i++) {
                opt_static(st, st->cats[i].c_str(), 20, y + 4, 110);
                auto it = s.file_types.find(st->cats[i]);
                std::string exts = it != s.file_types.end() ? util::join(it->second, " ") : "";
                opt_edit(st, 200 + (int)i, exts, 140, y, 318);
                y += 32;
            }
            break;
        }
        case 2: {
            opt_static(st, T("Default download folder"), 20, 16, 300);
            opt_edit(st, 200, s.default_dir, 20, 40, 398);
            opt_btn(st, 300, "...", 422, 40, 36, 24);
            opt_static(st, T("Folder for each category (empty: the category's name under the default folder)"), 20, 72, 438);
            st->cats = Model::all_categories(s);
            int y = 96;
            for (size_t i = 0; i < st->cats.size() && y < 420; i++) {
                opt_static(st, st->cats[i].c_str(), 20, y + 4, 110);
                auto it = s.category_dirs.find(st->cats[i]);
                std::string dir = it != s.category_dirs.end() ? it->second : "";
                opt_edit(st, 201 + (int)i, dir, 140, y, 278);
                opt_btn(st, 301 + (int)i, "...", 422, y, 36, 24);
                y += 32;
            }
            opt_btn(st, 399, T("Reset folders to defaults"), 20, y + 8, 180, 26);
            break;
        }
        case 3: {
            opt_static(st, T("Maximum number of simultaneous downloads"), 20, 20, 320);
            opt_edit(st, 200, std::to_string(s.max_concurrent), 350, 16, 90, ES_NUMBER);
            opt_static(st, T("Default number of connections per download"), 20, 52, 320);
            opt_edit(st, 201, std::to_string(s.connections), 350, 48, 90, ES_NUMBER);
            opt_cb(st, 202, T("Start the main queue automatically when the program starts"), 20, 84, 438, s.start_automatically);
            opt_cb(st, 203, T("Show the download progress window when a download starts"), 20, 112, 438, s.show_progress_on_start);
            opt_static(st, T("When it is off, double-click a download in the list to see its progress."), 40, 138, 418);
            opt_cb(st, 204, T("Show download complete dialog"), 20, 166, 438, s.show_complete_dialog);
            opt_static(st, T("If a file with the same name already exists:"), 20, 200, 400);
            std::vector<std::string> dup = {T("Ask what to do"), T("Save with a numbered name"), T("Overwrite the existing file"), T("Skip the download")};
            int dsel = s.duplicate_action; if (dsel < 0 || dsel > 3) dsel = 1;
            opt_combo(st, 205, dup, dsel, 20, 224, 320);
            opt_static(st, T("Numbered names look like \"file (1).txt\"."), 40, 254, 418);
            opt_cb(st, 206, T("Turn on speed limiter"), 20, 286, 438, s.speed_limit_on);
            opt_static(st, T("Speed limit (KBytes/sec)"), 20, 320, 320);
            opt_edit(st, 207, std::to_string(s.speed_limit_kbps), 350, 316, 90, ES_NUMBER);
            opt_static(st, T("The speed limiter applies to all downloads together."), 40, 346, 418);
            break;
        }
        case 4: {
            opt_static(st, T("Default max. connections number"), 20, 20, 300);
            opt_edit(st, 200, std::to_string(s.max_connections), 320, 16, 90, ES_NUMBER);
            opt_cb(st, 201, T("Allow more than 32 connections"), 20, 48, 438, s.allow_more_than_32);
            opt_static(st, T("Retries when a download fails"), 20, 84, 300);
            opt_edit(st, 202, std::to_string(s.retries), 320, 80, 90, ES_NUMBER);
            opt_cb(st, 203, T("Download limits"), 20, 116, 438, s.limit_enabled);
            opt_static(st, T("Download no more than"), 20, 150, 150);
            opt_edit(st, 204, std::to_string(s.limit_mb), 175, 146, 70, ES_NUMBER);
            opt_static(st, T("MBytes every"), 255, 150, 90);
            opt_edit(st, 205, std::to_string(s.limit_hours), 340, 146, 70, ES_NUMBER);
            opt_static(st, T("hours"), 418, 150, 40);
            opt_static(st, T("When the limit is reached, the main queue stops until the next period."), 40, 180, 418);
            break;
        }
        case 5: {
            opt_static(st, T("Remote control"), 20, 20, 400);
            opt_static(st, T("Remote control (pairing a phone over the local network) is not available in this build."), 20, 52, 438);
            opt_static(st, T("Downloads can still be added from the command line, drag and drop, or the clipboard."), 20, 80, 438);
            break;
        }
        case 6: {
            std::vector<std::string> modes = {T("No proxy / socks"), T("Use system proxy settings"), T("Manual proxy / socks configuration")};
            int mode = s.proxy_mode == 0 ? 0 : (s.proxy_mode == 1 ? 1 : 2);
            opt_combo(st, 200, modes, mode, 20, 20, 360);
            std::vector<std::string> types = {T("HTTP"), T("SOCKS4"), T("SOCKS5")};
            int type = s.proxy_mode == 2 ? 0 : (s.proxy_mode == 3 ? 1 : 2);
            opt_static(st, T("Type"), 20, 66, 80);
            opt_combo(st, 201, types, type, 120, 62, 140);
            opt_static(st, T("Host"), 20, 102, 80);
            opt_edit(st, 202, s.proxy_host, 120, 98, 200);
            opt_static(st, T("Port"), 330, 102, 40);
            opt_edit(st, 203, s.proxy_port, 375, 98, 80, ES_NUMBER);
            opt_static(st, T("User"), 20, 138, 80);
            opt_edit(st, 204, s.proxy_user, 120, 134, 170);
            opt_static(st, T("Password"), 300, 138, 70);
            opt_edit(st, 205, s.proxy_pass, 375, 134, 80, ES_PASSWORD);
            opt_static(st, T("The proxy is used for new connections. SOCKS support depends on Windows' WinHTTP."), 20, 176, 438);
            bool manual = mode == 2;
            for (int id = 201; id <= 205; id++) EnableWindow(GetDlgItem(st->page, id), manual);
            break;
        }
        case 7: {
            opt_static(st, T("Logins are used automatically for downloads from the matching host."), 20, 16, 438);
            HWND lv = ctl(st->page, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER, 20, 44 + g_opt_off, 438, 190, ID_LV);
            SendMessageW(lv, WM_SETFONT, (WPARAM)ui_font(), TRUE);
            ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            const char* cols[] = {T("Server"), T("Login"), T("Password")};
            int widths[] = {170, 140, 120};
            for (int i = 0; i < 3; i++) {
                LVCOLUMNW col{};
                col.mask = LVCF_TEXT | LVCF_WIDTH;
                col.cx = widths[i];
                std::wstring t = W(cols[i]);
                col.pszText = &t[0];
                ListView_InsertColumn(lv, i, &col);
            }
            st->ctrls.push_back(lv);
            opt_fill_logins(st);
            opt_static(st, T("Server"), 20, 250, 55);
            opt_edit(st, 200, "", 78, 246, 150);
            opt_static(st, T("Login"), 236, 250, 45);
            opt_edit(st, 201, "", 284, 246, 150);
            opt_static(st, T("Password"), 20, 282, 65);
            opt_edit(st, 202, "", 88, 278, 150, ES_PASSWORD);
            opt_btn(st, 300, T("Add / Update"), 20, 316, 110, 28);
            opt_btn(st, 301, T("Delete"), 140, 316, 80, 28);
            break;
        }
        case 8: {
            opt_cb(st, 200, T("Enable sounds"), 20, 20, 438, s.sounds_enabled);
            opt_cb(st, 201, T("Download complete"), 40, 52, 418, s.sound_complete);
            opt_cb(st, 202, T("Download failed"), 40, 80, 418, s.sound_fail);
            opt_cb(st, 203, T("Queue processing started / stopped"), 40, 108, 418, s.sound_queue);
            opt_btn(st, 300, T("Test sound"), 20, 148, 110, 28);
            break;
        }
        case 9: {
            opt_static(st, T("Interface language"), 20, 20, 160);
            std::vector<std::string> names;
            names.push_back(T("System default"));
            st->lang_codes.push_back("");
            for (int i = 0; i < i18n::kLanguageCount; i++) {
                names.push_back(i18n::kLanguages[i].native);
                st->lang_codes.push_back(i18n::kLanguages[i].code);
            }
            int sel = 0;
            std::string cur = i18n::normalize_code(s.language);
            for (size_t i = 1; i < st->lang_codes.size(); i++) if (cur == st->lang_codes[i]) { sel = (int)i; break; }
            opt_combo(st, 200, names, sel, 180, 16, 270);
            opt_static(st, T("Dates are shown as YYYY-MM-DD HH:MM. Sizes use 1 KB = 1024 bytes."), 20, 56, 438);
            break;
        }
        case 10: {
            opt_static(st, T("Archives"), 20, 20, 400);
            opt_static(st, T("Automatic archive extraction is not available in this build."), 20, 52, 438);
            opt_static(st, T("Downloaded archives are saved to the Compressed folder and can be opened with any archive tool."), 20, 80, 438);
            break;
        }
        case 11: {
            opt_static(st, T("Torrent"), 20, 16, 400);
            opt_cb(st, 200, T("Accept incoming connections"), 20, 44, 438, s.torrent_listen);
            opt_static(st, T("Torrent port"), 20, 80, 150);
            opt_edit(st, 201, std::to_string(s.torrent_port), 175, 76, 80, ES_NUMBER);
            opt_static(st, T("0 = any free port"), 265, 80, 150);
            opt_cb(st, 202, T("Find peers through the DHT"), 20, 112, 438, s.torrent_dht);
            opt_cb(st, 203, T("Find peers on the local network"), 20, 140, 438, s.torrent_lsd);
            opt_cb(st, 204, T("Keep sharing after the download finishes"), 20, 168, 438, s.torrent_seed);
            opt_static(st, T("Stop at a share ratio"), 20, 204, 150);
            { char buf[64]; snprintf(buf, sizeof(buf), "%.2f", s.torrent_ratio); opt_edit(st, 205, buf, 175, 200, 80); }
            opt_static(st, T("0 = no limit"), 265, 204, 120);
            opt_static(st, T("Stop after a sharing time"), 20, 236, 150);
            opt_edit(st, 206, std::to_string(s.torrent_seed_minutes), 175, 232, 80, ES_NUMBER);
            opt_static(st, T("minutes"), 265, 236, 60);
            opt_static(st, T("0 = no limit"), 330, 236, 120);
            opt_static(st, T("Upload limit"), 20, 268, 150);
            opt_edit(st, 207, std::to_string(s.torrent_upload_kbps), 175, 264, 80, ES_NUMBER);
            opt_static(st, T("KBytes/sec"), 265, 268, 80);
            opt_static(st, T("0 = no limit"), 350, 268, 100);
            opt_static(st, T("Maximum number of peers for each torrent"), 20, 300, 300);
            opt_edit(st, 208, std::to_string(s.torrent_max_peers), 330, 296, 80, ES_NUMBER);
            opt_cb(st, 209, T("Download in order"), 20, 332, 438, s.torrent_in_order);
            opt_cb(st, 210, T("Create a folder for each torrent"), 20, 360, 438, s.torrent_create_folder);
            opt_static(st, T("Excluded file names"), 20, 388, 200);
            opt_edit(st, 211, s.torrent_excluded, 20, 410, 438);
            opt_static(st, T("Files matching these names start unticked, for example: *.exe *.lnk"), 20, 438, 438);
            break;
        }
    }
}

static const char* opt_section_title(int tab) {
    switch (tab) {
        case 0: return T("Browser/System Integration");
        case 1: return T("File types");
        case 2: return T("Save to");
        case 3: return T("Downloads");
        case 4: return T("Connection");
        case 5: return T("Remote");
        case 6: return T("Proxy / Socks");
        case 7: return T("Accounts");
        case 8: return T("Sounds");
        case 9: return T("Regional");
        case 10: return T("Archives");
        default: return T("Torrent");
    }
}

static void opt_read(OptState* st) {
    Settings& s = st->s;
    HWND h = nullptr;
    switch (st->tab) {
        case 0:
            s.launch_on_startup = get_check(GetDlgItem(st->page, 200));
            s.clipboard_monitor = get_check(GetDlgItem(st->page, 201));
            s.mv2_extensions = get_check(GetDlgItem(st->page, 202));
            s.advanced_integration = get_check(GetDlgItem(st->page, 203));
            s.confirm_delete = get_check(GetDlgItem(st->page, 204));
            s.delete_for_good = get_check(GetDlgItem(st->page, 205));
            s.keep_private_downloads = get_check(GetDlgItem(st->page, 206));
            s.keep_stats = get_check(GetDlgItem(st->page, 207));
            s.minimize_to_tray = get_check(GetDlgItem(st->page, 208));
            s.close_to_tray = get_check(GetDlgItem(st->page, 209));
            s.tray_icon = get_check(GetDlgItem(st->page, 210));
            if (s.tray_icon) s.close_to_tray = true;
            else s.close_to_tray = false;
            s.tray_panel = get_check(GetDlgItem(st->page, 211));
            s.crash_send = get_check(GetDlgItem(st->page, 212));
            {
                HWND lv = GetDlgItem(st->page, 230);
                if (lv) {
                    for (size_t i = 0; i < s.browsers.size(); i++) s.browsers[i].second = ListView_GetCheckState(lv, (int)i) != 0;
                }
            }
            break;
        case 1:
            for (size_t i = 0; i < st->cats.size(); i++) {
                h = GetDlgItem(st->page, 200 + (int)i);
                if (!h) continue;
                std::vector<std::string> list;
                for (auto& e : util::split(get_text(h), ' ')) {
                    std::string t = util::lower(util::trim(e));
                    if (t.empty()) continue;
                    if (t[0] == '.') t = t.substr(1);
                    if (!t.empty()) list.push_back(t);
                }
                s.file_types[st->cats[i]] = list;
            }
            break;
        case 2:
            s.default_dir = util::normalize_path(get_text(GetDlgItem(st->page, 200)));
            for (size_t i = 0; i < st->cats.size(); i++) {
                h = GetDlgItem(st->page, 201 + (int)i);
                if (!h) continue;
                std::string d = util::normalize_path(get_text(h));
                if (d.empty()) s.category_dirs.erase(st->cats[i]);
                else s.category_dirs[st->cats[i]] = d;
            }
            break;
        case 3:
            s.max_concurrent = std::max(1, get_int(GetDlgItem(st->page, 200)));
            s.connections = std::max(1, get_int(GetDlgItem(st->page, 201)));
            s.start_automatically = get_check(GetDlgItem(st->page, 202));
            s.show_progress_on_start = get_check(GetDlgItem(st->page, 203));
            s.show_complete_dialog = get_check(GetDlgItem(st->page, 204));
            { int sel = (int)SendMessageW(GetDlgItem(st->page, 205), CB_GETCURSEL, 0, 0); if (sel >= 0 && sel <= 3) s.duplicate_action = sel; }
            s.speed_limit_on = get_check(GetDlgItem(st->page, 206));
            s.speed_limit_kbps = std::max(0, get_int(GetDlgItem(st->page, 207)));
            break;
        case 4:
            s.max_connections = std::max(1, get_int(GetDlgItem(st->page, 200)));
            s.allow_more_than_32 = get_check(GetDlgItem(st->page, 201));
            s.retries = std::max(0, get_int(GetDlgItem(st->page, 202)));
            s.limit_enabled = get_check(GetDlgItem(st->page, 203));
            s.limit_mb = std::max(1, get_int(GetDlgItem(st->page, 204)));
            s.limit_hours = std::max(1, get_int(GetDlgItem(st->page, 205)));
            break;
        case 6: {
            int mode = (int)SendMessageW(GetDlgItem(st->page, 200), CB_GETCURSEL, 0, 0);
            if (mode == 0) s.proxy_mode = 0;
            else if (mode == 1) s.proxy_mode = 1;
            else {
                int type = (int)SendMessageW(GetDlgItem(st->page, 201), CB_GETCURSEL, 0, 0);
                if (type < 0) type = 0;
                s.proxy_mode = 2 + type;
            }
            s.proxy_host = get_text(GetDlgItem(st->page, 202));
            s.proxy_port = get_text(GetDlgItem(st->page, 203));
            s.proxy_user = get_text(GetDlgItem(st->page, 204));
            s.proxy_pass = get_text(GetDlgItem(st->page, 205));
            break;
        }
        case 8:
            s.sounds_enabled = get_check(GetDlgItem(st->page, 200));
            s.sound_complete = get_check(GetDlgItem(st->page, 201));
            s.sound_fail = get_check(GetDlgItem(st->page, 202));
            s.sound_queue = get_check(GetDlgItem(st->page, 203));
            break;
        case 9: {
            int sel = (int)SendMessageW(GetDlgItem(st->page, 200), CB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < (int)st->lang_codes.size()) s.language = st->lang_codes[sel];
            break;
        }
        case 11:
            s.torrent_listen = get_check(GetDlgItem(st->page, 200));
            s.torrent_port = std::max(0, std::min(65535, get_int(GetDlgItem(st->page, 201))));
            s.torrent_dht = get_check(GetDlgItem(st->page, 202));
            s.torrent_lsd = get_check(GetDlgItem(st->page, 203));
            s.torrent_seed = get_check(GetDlgItem(st->page, 204));
            s.torrent_ratio = std::max(0.0, get_double(GetDlgItem(st->page, 205)));
            s.torrent_seed_minutes = std::max(0, get_int(GetDlgItem(st->page, 206)));
            s.torrent_upload_kbps = std::max(0, get_int(GetDlgItem(st->page, 207)));
            s.torrent_max_peers = std::max(1, get_int(GetDlgItem(st->page, 208)));
            s.torrent_in_order = get_check(GetDlgItem(st->page, 209));
            s.torrent_create_folder = get_check(GetDlgItem(st->page, 210));
            s.torrent_excluded = get_text(GetDlgItem(st->page, 211));
            break;
    }
}

static void opt_apply(OptState* st) {
    App* app = st->app;
    std::string old_lang = app->settings.language;
    app->settings = st->s;
    if (app->settings.language != old_lang) {
        i18n::set_language(app->settings.language);
        Theme::reload_fonts();
    }
    app->cmd_apply_settings();
}

// ---------------- Test browser integration / Keys / Export-Import dialogs ----------------

static bool nm_host_registered(std::string* manifest_path) {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = sizeof(buf) - 2;
    HKEY h = nullptr;
    const wchar_t* key = L"Software\\Google\\Chrome\\NativeMessagingHosts\\com.instantdownloadmanager.host";
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &h) == ERROR_SUCCESS) {
        DWORD type = 0;
        LONG r = RegQueryValueExW(h, nullptr, nullptr, &type, (LPBYTE)buf, &n);
        RegCloseKey(h);
        if (r == ERROR_SUCCESS && type == REG_SZ) {
            buf[n / sizeof(wchar_t)] = 0;
            if (manifest_path) *manifest_path = util::utf8(buf);
            return true;
        }
        return true;
    }
    return false;
}

struct TestIntState { App* app = nullptr; HWND hwnd = nullptr; };

static LRESULT CALLBACK testint_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    TestIntState* st = (TestIntState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (TestIntState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            std::string manifest;
            bool reg = nm_host_registered(&manifest);
            bool manifest_ok = reg && !manifest.empty() && util::file_exists(manifest);
            bool seen = util::file_exists(util::path_join(util::app_data_dir(), "extension_seen.txt"));
            bool adv = app->settings.advanced_integration;
            int y = 18;
            auto line = [&](bool ok, const std::string& text) {
                std::string mark = ok ? "\xE2\x9C\x93 " : "\xE2\x9C\x97 ";
                ctl(hwnd, L"STATIC", W(mark + text).c_str(), SS_LEFT, 20, y, 520, 22, 0);
                y += 26;
            };
            line(reg, std::string(T("Native messaging host registered")) + (reg ? "" : std::string(": ") + T("not found")));
            if (reg) {
                ctl(hwnd, L"STATIC", W(manifest).c_str(), SS_LEFT | SS_PATHELLIPSIS, 40, y, 500, 20, 0);
                y += 24;
            }
            line(manifest_ok, T("Host manifest file exists"));
            line(seen, T("Browser extension connected"));
            line(adv, T("Advanced browser integration is on"));
            ctl(hwnd, WC_BUTTONW, W(T("Close")).c_str(), BS_DEFPUSHBUTTON, 440, y + 16, 90, 28, IDOK);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDOK || id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void open_test_integration(App& app) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = testint_proc;
        wc.hInstance = inst();
        wc.lpszClassName = L"IDMTestIntDlg";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        reg = true;
    }
    TestIntState* st = new TestIntState();
    st->app = &app;
    RECT rc{0, 0, 560, 260};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT mr{}; GetWindowRect(app.hwnd, &mr);
    int x = mr.left + ((mr.right - mr.left) - w) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    mark_owner_visibility(app.hwnd);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"IDMTestIntDlg", W(T("Test browser integration")).c_str(), style, x, y, w, h, app.hwnd, nullptr, inst(), st);
    restyle_borders(hwnd);
    if (!hwnd) { delete st; return; }
    EnableWindow(app.hwnd, FALSE);
    SetForegroundWindow(hwnd);
}

struct KeysState { App* app = nullptr; HWND hwnd = nullptr; HWND combo = nullptr, opened = nullptr; };

static LRESULT CALLBACK keys_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    KeysState* st = (KeysState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (KeysState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            std::string key = app->settings.capture_bypass_key.empty() ? "Alt" : app->settings.capture_bypass_key;
            std::string text = std::string(T("Hold ")) + key + T(" while clicking a link to let the browser download it instead of Instant Download Manager.") + "\n\n" + T("Ctrl+click and Shift+click still open a new tab or window; with Ctrl or Shift chosen here, a download that starts stays with the browser.");
            ctl(hwnd, L"STATIC", W(text).c_str(), SS_LEFT, 14, 14, 372, 84, 0);
            ctl(hwnd, L"STATIC", W(T("Key to hold:")).c_str(), SS_LEFT, 14, 108, 100, 20, 0);
            st->combo = ctl(hwnd, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_BORDER, 120, 104, 120, 200, 200);
            const char* keys[] = {"Alt", "Ctrl", "Shift", "Delete"};
            int sel = 0;
            for (int i = 0; i < 4; i++) {
                SendMessageW(st->combo, CB_ADDSTRING, 0, (LPARAM)W(keys[i]).c_str());
                if (key == keys[i]) sel = i;
            }
            SendMessageW(st->combo, CB_SETCURSEL, sel, 0);
            st->opened = ctl(hwnd, WC_BUTTONW, W(T("Also take files the browser would open (PDF, music, video)")).c_str(), BS_AUTOCHECKBOX, 14, 140, 372, 24, 201);
            set_check(st->opened, app->settings.capture_opened);
            ctl(hwnd, WC_BUTTONW, W(T("OK")).c_str(), BS_DEFPUSHBUTTON, 220, 182, 82, 28, IDOK);
            ctl(hwnd, WC_BUTTONW, W(T("Cancel")).c_str(), BS_PUSHBUTTON, 310, 182, 82, 28, IDCANCEL);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDOK) {
                const char* keys[] = {"Alt", "Ctrl", "Shift", "Delete"};
                int sel = (int)SendMessageW(st->combo, CB_GETCURSEL, 0, 0);
                if (sel < 0 || sel > 3) sel = 0;
                st->app->settings.capture_bypass_key = keys[sel];
                st->app->settings.capture_opened = get_check(st->opened);
                st->app->cmd_save();
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void open_keys_dialog(App& app) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = keys_proc;
        wc.hInstance = inst();
        wc.lpszClassName = L"IDMKeysDlg";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        reg = true;
    }
    KeysState* st = new KeysState();
    st->app = &app;
    RECT rc{0, 0, 400, 222};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT mr{}; GetWindowRect(app.hwnd, &mr);
    int x = mr.left + ((mr.right - mr.left) - w) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    mark_owner_visibility(app.hwnd);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"IDMKeysDlg", W(T("Keys")).c_str(), style, x, y, w, h, app.hwnd, nullptr, inst(), st);
    restyle_borders(hwnd);
    if (!hwnd) { delete st; return; }
    EnableWindow(app.hwnd, FALSE);
    SetForegroundWindow(hwnd);
}

struct ExpImpState { App* app = nullptr; HWND hwnd = nullptr; };

static void export_settings_file(App& app, HWND owner) {
    wchar_t path[MAX_PATH * 2] = L"idm-settings.ini";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Settings files (*.ini)\0*.ini\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.lpstrDefExt = L"ini";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;
    std::string data = util::read_text_file(Store::settings_path());
    util::write_text_file(util::utf8(path), data);
    MessageBoxW(owner, W(T("Settings exported.")).c_str(), W(T("Export / Import")).c_str(), MB_OK | MB_ICONINFORMATION);
}

static void import_settings_file(App& app, HWND owner) {
    wchar_t path[MAX_PATH * 2] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"Settings files (*.ini)\0*.ini\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&ofn)) return;
    std::string data = util::read_text_file(util::utf8(path));
    if (data.empty()) {
        MessageBoxW(owner, W(T("Could not read the settings file.")).c_str(), W(T("Export / Import")).c_str(), MB_OK | MB_ICONWARNING);
        return;
    }
    util::write_text_file(Store::settings_path(), data);
    Store::load_settings(app.settings);
    app.cmd_apply_settings();
    MessageBoxW(owner, W(T("Settings imported.")).c_str(), W(T("Export / Import")).c_str(), MB_OK | MB_ICONINFORMATION);
}

static LRESULT CALLBACK expimp_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ExpImpState* st = (ExpImpState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (ExpImpState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            ctl(hwnd, L"STATIC", W(T("Save the settings to a file, or bring them back from one.")).c_str(), SS_LEFT, 16, 16, 360, 40, 0);
            ctl(hwnd, WC_BUTTONW, W(T("Export to a file...")).c_str(), BS_PUSHBUTTON, 16, 64, 170, 28, 200);
            ctl(hwnd, WC_BUTTONW, W(T("Import from a file...")).c_str(), BS_PUSHBUTTON, 200, 64, 170, 28, 201);
            ctl(hwnd, WC_BUTTONW, W(T("Close")).c_str(), BS_DEFPUSHBUTTON, 290, 108, 80, 28, IDOK);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == 200) { export_settings_file(*st->app, hwnd); return 0; }
            if (id == 201) { import_settings_file(*st->app, hwnd); return 0; }
            if (id == IDOK || id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void open_export_import(App& app) {
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = expimp_proc;
        wc.hInstance = inst();
        wc.lpszClassName = L"IDMExpImpDlg";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        reg = true;
    }
    ExpImpState* st = new ExpImpState();
    st->app = &app;
    RECT rc{0, 0, 400, 150};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT mr{}; GetWindowRect(app.hwnd, &mr);
    int x = mr.left + ((mr.right - mr.left) - w) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    mark_owner_visibility(app.hwnd);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"IDMExpImpDlg", W(T("Export / Import settings")).c_str(), style, x, y, w, h, app.hwnd, nullptr, inst(), st);
    restyle_borders(hwnd);
    if (!hwnd) { delete st; return; }
    EnableWindow(app.hwnd, FALSE);
    SetForegroundWindow(hwnd);
}

static LRESULT CALLBACK opt_page_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND || msg == WM_NOTIFY) return SendMessageW(GetParent(hwnd), msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK opt_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    OptState* st = (OptState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            CREATESTRUCTW* cs = (CREATESTRUCTW*)lp;
            st = (OptState*)cs->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            RECT trc{0, 0, 486, 680};
            st->tabs = ctl(hwnd, WC_TABCONTROLW, L"", WS_CLIPSIBLINGS | TCS_MULTILINE, 12, 10, 486, 680, ID_TABCTRL);
            static const char* tabs[] = {T("General"), T("File types"), T("Save to"), T("Downloads"), T("Connection"), T("Remote"), T("Proxy / Socks"), T("Sites Logins"), T("Sounds"), T("Regional"), T("Archives"), T("Torrent")};
            for (int i = 0; i < 12; i++) {
                TCITEMW ti{};
                ti.mask = TCIF_TEXT;
                std::wstring t = W(tabs[i]);
                ti.pszText = &t[0];
                TabCtrl_InsertItem(st->tabs, i, &ti);
            }
            TabCtrl_AdjustRect(st->tabs, FALSE, &trc);
            st->page = ctl(hwnd, L"IDMOptPage", L"", WS_CLIPCHILDREN, 12 + trc.left, 10 + trc.top, 486 - trc.left - 4, 680 - trc.top - 4, 0);
            RECT prc{};
            GetClientRect(hwnd, &prc);
            int by = prc.bottom - 38;
            ctl(hwnd, WC_BUTTONW, W(T("OK")).c_str(), BS_DEFPUSHBUTTON, prc.right - 200, by, 90, 28, ID_OK);
            ctl(hwnd, WC_BUTTONW, W(T("Cancel")).c_str(), BS_PUSHBUTTON, prc.right - 100, by, 90, 28, ID_CANCEL);
            ctl(hwnd, WC_BUTTONW, W(T("Export / Import...")).c_str(), BS_PUSHBUTTON, 12, by, 150, 28, 245);
            ctl(hwnd, WC_BUTTONW, W(T("Help")).c_str(), BS_PUSHBUTTON, prc.right - 300, by, 90, 28, 246);
            int tab = st->tab;
            if (tab < 0 || tab > 11) tab = 0;
            TabCtrl_SetCurSel(st->tabs, tab);
            opt_build(st, tab);
            restyle_borders(st->page);
            return 0;
        }
        case WM_NOTIFY: {
            NMHDR* nh = (NMHDR*)lp;
            if (nh->hwndFrom == st->tabs && nh->code == TCN_SELCHANGE) {
                opt_read(st);
                int tab = TabCtrl_GetCurSel(st->tabs);
                opt_build(st, tab);
                restyle_borders(st->page);
                return 0;
            }
            if (nh->hwndFrom == GetDlgItem(st->page, 230) && nh->code == LVN_ITEMCHANGED) {
                if (st->filling) return 0;
                NMLISTVIEW* nv = (NMLISTVIEW*)lp;
                if ((nv->uChanged & LVIF_STATE) && nv->iItem >= 0 && nv->iItem < (int)st->s.browsers.size()) {
                    bool chk = ListView_GetCheckState(nh->hwndFrom, nv->iItem) != 0;
                    if (chk != st->s.browsers[nv->iItem].second) st->s.browsers[nv->iItem].second = chk;
                }
                return 0;
            }
            if (nh->hwndFrom == GetDlgItem(st->page, ID_LV) && nh->code == LVN_ITEMCHANGED) {
                NMLISTVIEW* nv = (NMLISTVIEW*)lp;
                if ((nv->uChanged & LVIF_STATE) && (nv->uNewState & LVIS_SELECTED) && nv->iItem >= 0 && nv->iItem < (int)st->s.logins.size()) {
                    auto& l = st->s.logins[nv->iItem];
                    set_text(GetDlgItem(st->page, 200), l.host);
                    set_text(GetDlgItem(st->page, 201), l.user);
                    set_text(GetDlgItem(st->page, 202), l.pass);
                }
                return 0;
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (id == ID_OK) { opt_read(st); opt_apply(st); DestroyWindow(hwnd); return 0; }
            if (id == ID_CANCEL) { DestroyWindow(hwnd); return 0; }
            if (id == 245) { open_export_import(*st->app); return 0; }
            if (id == 246) {
                message(*st->app, T("Instant Download Manager - browser integration\n\n1. Run InstantDownloadManagerHost.exe --register (in the build folder) to register the native messaging host.\n2. Open the extension folder in Chrome (chrome://extensions -> Developer mode -> Load unpacked).\n3. Downloads started in the browser are then handed to Instant Download Manager."), T("Help"), MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            if (st->tab == 0) {
                if (id == 210 && code == BN_CLICKED) {
                    if (get_check(GetDlgItem(st->page, 210))) {
                        SendMessageW(GetDlgItem(st->page, 209), BM_SETCHECK, BST_CHECKED, 0);
                        st->s.close_to_tray = true;
                    } else {
                        SendMessageW(GetDlgItem(st->page, 209), BM_SETCHECK, BST_UNCHECKED, 0);
                        st->s.close_to_tray = false;
                    }
                    return 0;
                }
                if (id == 221) { set_text(GetDlgItem(st->page, 220), T("None")); st->s.show_hide_hotkey.clear(); return 0; }
                if (id == 240) { open_test_integration(*st->app); return 0; }
                if (id == 242) { open_keys_dialog(*st->app); return 0; }
                if (id == 244) { message(*st->app, T("The download panel over videos is part of the browser extension. Open the extension's options page to change where it shows."), T("Download panels"), MB_OK | MB_ICONINFORMATION); return 0; }
            }
            if (st->tab == 2) {
                if (id == 300) {
                    std::string d = util::browse_folder(hwnd, get_text(GetDlgItem(st->page, 200)));
                    if (!d.empty()) set_text(GetDlgItem(st->page, 200), d);
                    return 0;
                }
                if (id == 399) {
                    for (size_t i = 0; i < st->cats.size(); i++) set_text(GetDlgItem(st->page, 201 + (int)i), "");
                    return 0;
                }
                if (id >= 301 && id < 301 + (int)st->cats.size()) {
                    int i = id - 301;
                    std::string cur = get_text(GetDlgItem(st->page, 201 + i));
                    if (cur.empty()) cur = Model::category_dir(st->s, st->cats[i]);
                    std::string d = util::browse_folder(hwnd, cur);
                    if (!d.empty()) set_text(GetDlgItem(st->page, 201 + i), d);
                    return 0;
                }
            }
            if (st->tab == 6 && id == 200 && code == CBN_SELCHANGE) {
                int mode = (int)SendMessageW(GetDlgItem(st->page, 200), CB_GETCURSEL, 0, 0);
                for (int c = 201; c <= 205; c++) EnableWindow(GetDlgItem(st->page, c), mode == 2);
                return 0;
            }
            if (st->tab == 7) {
                if (id == 300) {
                    std::string host = util::trim(get_text(GetDlgItem(st->page, 200)));
                    std::string user = get_text(GetDlgItem(st->page, 201));
                    std::string pass = get_text(GetDlgItem(st->page, 202));
                    if (!host.empty()) {
                        bool found = false;
                        for (auto& l : st->s.logins) if (util::iequals(l.host, host)) { l.user = user; l.pass = pass; found = true; break; }
                        if (!found) st->s.logins.push_back({host, user, pass});
                        opt_fill_logins(st);
                    }
                    return 0;
                }
                if (id == 301) {
                    HWND lv = GetDlgItem(st->page, ID_LV);
                    int sel = lv ? ListView_GetNextItem(lv, -1, LVNI_SELECTED) : -1;
                    if (sel >= 0 && sel < (int)st->s.logins.size()) {
                        st->s.logins.erase(st->s.logins.begin() + sel);
                        opt_fill_logins(st);
                        set_text(GetDlgItem(st->page, 200), "");
                        set_text(GetDlgItem(st->page, 201), "");
                        set_text(GetDlgItem(st->page, 202), "");
                    }
                    return 0;
                }
            }
            if (st->tab == 8 && id == 300) { util::play_sound("SystemAsterisk"); return 0; }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            opt_clear(st);
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            if (g_opt == st) g_opt = nullptr;
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_options(App& app) {
    if (g_opt) { SetForegroundWindow(g_opt->hwnd); return; }
    static bool reg = false;
    if (!reg) {
        INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES};
        InitCommonControlsEx(&icc);
        WNDCLASSW wc{};
        wc.lpfnWndProc = opt_proc;
        wc.hInstance = inst();
        wc.lpszClassName = L"IDMOptionsDlg";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        WNDCLASSW pc{};
        pc.lpfnWndProc = opt_page_proc;
        pc.hInstance = inst();
        pc.lpszClassName = L"IDMOptPage";
        pc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        pc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&pc);
        reg = true;
    }
    OptState* st = new OptState();
    st->app = &app;
    st->s = app.settings;
    st->tab = app.opt_tab;
    RECT rc{0, 0, 510, 736};
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT mr{}; GetWindowRect(app.hwnd, &mr);
    int x = mr.left + ((mr.right - mr.left) - w) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    g_opt = st;
    mark_owner_visibility(app.hwnd);
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"IDMOptionsDlg", W(T("Instant Download Manager Configuration")).c_str(), style, x, y, w, h, app.hwnd, nullptr, inst(), st);
    restyle_borders(hwnd);
    if (!hwnd) { g_opt = nullptr; delete st; return; }
    EnableWindow(app.hwnd, FALSE);
    SetForegroundWindow(hwnd);
}

HWND options_hwnd() { return g_opt ? g_opt->hwnd : nullptr; }

void options_set_tab(int tab) {
    if (!g_opt) return;
    if (tab < 0 || tab > 11) return;
    opt_read(g_opt);
    TabCtrl_SetCurSel(g_opt->tabs, tab);
    opt_build(g_opt, tab);
}

void options_close() {
    if (g_opt) DestroyWindow(g_opt->hwnd);
}

void options_click(int id) {
    if (!g_opt) return;
    HWND c = GetDlgItem(g_opt->page, id);
    if (c) SendMessageW(c, BM_CLICK, 0, 0);
}

void options_ok() {
    if (g_opt) SendMessageW(g_opt->hwnd, WM_COMMAND, ID_OK, 0);
}

void close_add_url() {
    if (g_addurl) DestroyWindow(g_addurl->hwnd);
}

HWND find_dialog(const wchar_t* cls) {
    return FindWindowW(cls, nullptr);
}

} // namespace native_ui
