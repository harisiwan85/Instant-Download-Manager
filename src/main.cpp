#include "app.h"
#include "theme.h"
#include "util.h"
#include "store.h"
#include "torrent.h"
#include "gdi.h"
#include "native_ui.h"
#include <dwmapi.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <ole2.h>
#include <vector>
#include <string>
#include <cstdarg>
#include <csignal>
#include <exception>
#include <cstdio>
#include <cstdlib>

static const wchar_t* kWndClass = L"InstantDownloadManagerWnd";
static const UINT WM_TRAYICON = WM_APP + 1;
static const int IDI_APPICON = 101;
static UINT g_taskbar_created_msg = 0;

static HINSTANCE g_hInst = nullptr;
static gdi::GdiWindow* g_main_win = nullptr;
static float g_dpi_scale = 1.0f;
static bool g_tray_shown = false;
static HICON g_tray_icon = nullptr;
static bool g_start_minimized = false;
static App* g_the_app = nullptr;
static bool g_rendering_frame = false;
static void render_main_frame() {
    if (!g_main_win || !g_the_app || g_rendering_frame) return;
    g_rendering_frame = true;
    gdi::BeginWindowFrame(g_main_win);
    g_the_app->frame();
    gdi::EndWindowFrame(g_main_win);
    g_rendering_frame = false;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
static LRESULT CALLBACK ChildWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

static float get_dpi_scale(HWND hwnd) {
    typedef UINT(WINAPI* GetDpiForWindowFn)(HWND);
    static GetDpiForWindowFn fn = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        HMODULE u = GetModuleHandleW(L"user32.dll");
        if (u) fn = (GetDpiForWindowFn)GetProcAddress(u, "GetDpiForWindow");
    }
    if (fn && hwnd) {
        UINT dpi = fn(hwnd);
        if (dpi >= 96) return (float)dpi / 96.0f;
    }
    HDC dc = GetDC(nullptr);
    int dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(nullptr, dc);
    return dpi >= 96 ? (float)dpi / 96.0f : 1.0f;
}

void platform_set_dark_titlebar(HWND hwnd, bool dark) {
    if (!hwnd) return;
    BOOL v = dark ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20, &v, sizeof(v));
    DwmSetWindowAttribute(hwnd, 19, &v, sizeof(v));
}

static bool tray_icon_present(HWND hwnd) {
    NOTIFYICONIDENTIFIER nii{};
    nii.cbSize = sizeof(nii);
    nii.hWnd = hwnd;
    nii.uID = 1;
    RECT r{};
    return SUCCEEDED(Shell_NotifyIconGetRect(&nii, &r));
}

bool platform_tray_update(HWND hwnd, bool show) {
    if (!hwnd) return false;
    if (show) {
        if (g_tray_shown && tray_icon_present(hwnd)) return true;
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd;
        nid.uID = 1;
        nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid.uCallbackMessage = WM_TRAYICON;
        nid.hIcon = g_tray_icon ? g_tray_icon : LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APPICON));
        wcscpy(nid.szTip, L"Instant Download Manager");
        g_tray_shown = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
        return g_tray_shown;
    }
    if (g_tray_shown) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = hwnd;
        nid.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        g_tray_shown = false;
    }
    return false;
}

void platform_shutdown_pc() {
    HANDLE tok = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok)) {
        TOKEN_PRIVILEGES tp{};
        tp.PrivilegeCount = 1;
        LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid);
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(tok, FALSE, &tp, sizeof(tp), nullptr, nullptr);
        CloseHandle(tok);
    }
    ExitWindowsEx(EWX_SHUTDOWN | EWX_FORCEIFHUNG, 0);
}

// ---------------- OLE drop target ----------------

class DropTarget : public IDropTarget {
public:
    LONG ref = 1;
    bool has_data = false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IDropTarget) { *ppv = this; AddRef(); return S_OK; }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref); }
    ULONG STDMETHODCALLTYPE Release() override { return InterlockedDecrement(&ref); }
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* data, DWORD, POINTL, DWORD*) override {
        FORMATETC fmt{CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        FORMATETC fmt2{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        has_data = data->QueryGetData(&fmt) == S_OK || data->QueryGetData(&fmt2) == S_OK;
        if (g_the_app) g_the_app->drag_hover = has_data;
        return has_data ? S_OK : E_UNEXPECTED;
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL, DWORD*) override { return has_data ? S_OK : E_UNEXPECTED; }
    HRESULT STDMETHODCALLTYPE DragLeave() override {
        if (g_the_app) g_the_app->drag_hover = false;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject* data, DWORD, POINTL, DWORD*) override {
        if (g_the_app) g_the_app->drag_hover = false;
        if (!g_the_app) return S_OK;
        FORMATETC fmt{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM stg{};
        if (SUCCEEDED(data->GetData(&fmt, &stg))) {
            HDROP drop = (HDROP)GlobalLock(stg.hGlobal);
            if (drop) {
                UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                std::vector<std::string> files;
                for (UINT i = 0; i < n; i++) {
                    wchar_t buf[MAX_PATH * 2];
                    if (DragQueryFileW(drop, i, buf, MAX_PATH * 2)) files.push_back(util::utf8(buf));
                }
                GlobalUnlock(stg.hGlobal);
                ReleaseStgMedium(&stg);
                g_the_app->handle_dropped_files(files);
                return S_OK;
            }
            ReleaseStgMedium(&stg);
        }
        FORMATETC fmt2{CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        if (SUCCEEDED(data->GetData(&fmt2, &stg))) {
            wchar_t* p = (wchar_t*)GlobalLock(stg.hGlobal);
            if (p) {
                std::string text = util::utf8(p);
                GlobalUnlock(stg.hGlobal);
                ReleaseStgMedium(&stg);
                g_the_app->handle_dropped_text(text);
                return S_OK;
            }
            ReleaseStgMedium(&stg);
        }
        return S_OK;
    }
};

static DropTarget* g_drop_target = nullptr;

// ---------------- window proc ----------------

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    gdi::GdiWindow* uw = gdi::WindowFromHwnd(hwnd);
    if (g_taskbar_created_msg && msg == g_taskbar_created_msg) {
        g_tray_shown = false;
        if (g_the_app && g_the_app->settings.tray_icon) platform_tray_update(hwnd, true);
        return 0;
    }
    if (msg == WM_SIZE) {
        if (uw) gdi::HandleMessage(uw, hwnd, msg, wParam, lParam);
        if (wParam == SIZE_MINIMIZED && g_the_app && g_the_app->settings.minimize_to_tray && g_the_app->settings.tray_icon) {
            if (platform_tray_update(hwnd, true)) ShowWindow(hwnd, SW_HIDE);
        }
        return 0;
    }
    if (uw && gdi::HandleMessage(uw, hwnd, msg, wParam, lParam)) return 0;
    switch (msg) {
        case WM_GETMINMAXINFO: {
            MINMAXINFO* mmi = (MINMAXINFO*)lParam;
            mmi->ptMinTrackSize.x = (LONG)(820 * g_dpi_scale);
            mmi->ptMinTrackSize.y = (LONG)(520 * g_dpi_scale);
            HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(mon, &mi)) {
                mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
                mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
                mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
            }
            return 0;
        }
        case WM_COMMAND:
            if (g_the_app && native_ui::menu_command(*g_the_app, LOWORD(wParam))) return 0;
            break;
        case WM_SYSCOMMAND:
            if ((wParam & 0xFFF0) == SC_KEYMENU) return 0;
            break;
        case WM_CLOSE:
            if (g_the_app) { g_the_app->on_close_requested(); return 0; }
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_TRAYICON: {
            if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
                if (g_the_app) g_the_app->toggle_main_window();
            } else if (lParam == WM_RBUTTONUP) {
                POINT pt;
                GetCursorPos(&pt);
                HMENU menu = CreatePopupMenu();
                AppendMenuW(menu, MF_STRING, 1, L"Show Instant Download Manager");
                AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(menu, MF_STRING, 2, L"Exit");
                SetForegroundWindow(hwnd);
                int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
                DestroyMenu(menu);
                if (cmd == 1 && g_the_app) g_the_app->show_main_window();
                else if (cmd == 2 && g_the_app) { g_the_app->force_quit = true; g_the_app->quit(); }
            }
            return 0;
        }
        case WM_COPYDATA: {
            COPYDATASTRUCT* cds = (COPYDATASTRUCT*)lParam;
            if (cds && cds->lpData && cds->cbData > 0 && g_the_app) {
                std::string text((const char*)cds->lpData, cds->cbData);
                auto lines = util::split(text, '\n');
                std::string first = lines.empty() ? "" : util::trim(lines[0]);
                if (util::is_http_url(first)) {
                    std::string name = lines.size() > 1 ? util::trim(lines[1]) : "";
                    g_the_app->handle_incoming_url(first, name);
                } else {
                    std::vector<std::string> parts;
                    for (auto& line : lines) {
                        for (auto& tok : util::split(line, ' ')) if (!tok.empty()) parts.push_back(tok);
                    }
                    g_the_app->handle_command_line(parts);
                }
            }
            return TRUE;
        }
        case WM_DROPFILES: {
            HDROP drop = (HDROP)wParam;
            UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            std::vector<std::string> files;
            for (UINT i = 0; i < n; i++) {
                wchar_t buf[MAX_PATH * 2];
                if (DragQueryFileW(drop, i, buf, MAX_PATH * 2)) files.push_back(util::utf8(buf));
            }
            DragFinish(drop);
            if (g_the_app) g_the_app->handle_dropped_files(files);
            return 0;
        }
        case WM_DPICHANGED: {
            float ns = (float)HIWORD(wParam) / 96.0f;
            if (ns >= 1.0f) {
                g_dpi_scale = ns;
                RECT* rc = (RECT*)lParam;
                if (rc) SetWindowPos(hwnd, nullptr, rc->left, rc->top, rc->right - rc->left, rc->bottom - rc->top, SWP_NOZORDER | SWP_NOACTIVATE);
                Theme::rebuild_fonts(ns);
                Theme::apply_style();
            }
            return 0;
        }
        case WM_SETTINGCHANGE:
            if (lParam && wcscmp((const wchar_t*)lParam, L"ImmersiveColorSet") == 0 && g_the_app) {
                g_the_app->update_dark_theme();
            }
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ---------------- separate OS windows for progress / complete dialogs ----------------

static const wchar_t* kChildWndClass = L"InstantDownloadManagerChildWnd";

struct ChildWin {
    gdi::GdiWindow* uw = nullptr;
    HWND hwnd = nullptr;
    uint64_t id = 0;
    int kind = 0;
    bool closing = false;
    int fonts_version = -1;
};
static std::vector<ChildWin*> g_child_wins;

static LRESULT CALLBACK ChildWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    gdi::GdiWindow* uw = gdi::WindowFromHwnd(hwnd);
    if (uw && gdi::HandleMessage(uw, hwnd, msg, wParam, lParam)) return 0;
    switch (msg) {
        case WM_CLOSE: {
            ChildWin* cw = uw ? (ChildWin*)gdi::GetUserData(uw) : nullptr;
            if (cw) cw->closing = true;
            return 0;
        }
        case WM_GETMINMAXINFO: {
            MINMAXINFO* mmi = (MINMAXINFO*)lParam;
            mmi->ptMinTrackSize.x = 440;
            mmi->ptMinTrackSize.y = 300;
            return 0;
        }
        case WM_DESTROY:
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static ChildWin* find_child_win(int kind, uint64_t id) {
    for (auto* cw : g_child_wins) if (cw->kind == kind && cw->id == id) return cw;
    return nullptr;
}

static void sync_fonts(gdi::GdiWindow* uw) {
    gdi::SetWindowFonts(uw, Theme::font_ui, Theme::font_small, Theme::font_semibold, Theme::font_bold, Theme::font_title, Theme::font_h1, Theme::font_mono, Theme::font_icons);
}

static ChildWin* create_child_win(App& app, int kind, uint64_t id, const std::string& title, int client_w, int client_h) {
    ChildWin* cw = new ChildWin();
    cw->kind = kind;
    cw->id = id;
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    DWORD exstyle = WS_EX_APPWINDOW;
    RECT rc{0, 0, client_w, client_h};
    AdjustWindowRectEx(&rc, style, FALSE, exstyle);
    int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
    RECT mr{0, 0, 0, 0};
    if (app.hwnd) GetWindowRect(app.hwnd, &mr);
    int x = mr.left + ((mr.right - mr.left) - ww) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - wh) / 2;
    cw->uw = gdi::CreateGdiWindow(g_hInst, kChildWndClass, util::wide(title).c_str(), style, exstyle, nullptr, x, y, ww, wh, ChildWndProc);
    cw->hwnd = gdi::Hwnd(cw->uw);
    if (cw->uw) {
        gdi::SetUserData(cw->uw, cw);
        sync_fonts(cw->uw);
        cw->fonts_version = Theme::fonts_version;
    }
    if (g_tray_icon) SendMessageW(cw->hwnd, WM_SETICON, ICON_SMALL, (LPARAM)g_tray_icon);
    HICON big = (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    if (big) SendMessageW(cw->hwnd, WM_SETICON, ICON_BIG, (LPARAM)big);
    g_child_wins.push_back(cw);
    ShowWindow(cw->hwnd, SW_SHOW);
    UpdateWindow(cw->hwnd);
    return cw;
}

static void destroy_child_win(ChildWin* cw) {
    if (cw->uw) { gdi::DestroyGdiWindow(cw->uw); cw->uw = nullptr; cw->hwnd = nullptr; }
    g_child_wins.erase(std::remove(g_child_wins.begin(), g_child_wins.end(), cw), g_child_wins.end());
    delete cw;
}

static void destroy_all_child_wins() {
    while (!g_child_wins.empty()) destroy_child_win(g_child_wins.back());
}

static bool capture_backbuffer(const std::string& path) {
    return g_main_win && gdi::CaptureWindow(g_main_win, path);
}

static bool capture_child_backbuffer(int kind, uint64_t id, const std::string& path) {
    ChildWin* cw = find_child_win(kind, id);
    if (!cw || !cw->uw) return false;
    return gdi::CaptureWindow(cw->uw, path);
}

static void render_child_wins(App& app) {
    for (size_t i = 0; i < app.progress_wins.size();) {
        if (!app.progress_wins[i].open_win) { app.progress_wins.erase(app.progress_wins.begin() + i); continue; }
        i++;
    }
    for (auto& pw : app.progress_wins) {
        if (!pw.open_win) continue;
        Download d;
        if (!app.engine.get(pw.id, d)) { pw.open_win = false; continue; }
        ChildWin* cw = find_child_win(0, pw.id);
        std::string title = app.progress_window_title(d, pw.id);
        if (!cw) cw = create_child_win(app, 0, pw.id, title, 620, d.is_torrent ? 620 : 560);
        else if (cw->hwnd) SetWindowTextW(cw->hwnd, util::wide(title).c_str());
    }
    for (auto& n : app.complete_notices) {
        if (!find_child_win(1, n.id)) {
            Download d;
            if (app.engine.get(n.id, d)) create_child_win(app, 1, n.id, T("Download complete"), 600, 330);
        }
    }
    for (size_t i = 0; i < g_child_wins.size();) {
        ChildWin* cw = g_child_wins[i];
        bool alive = true;
        if (cw->closing) {
            alive = false;
            if (cw->kind == 0) {
                for (auto& pw : app.progress_wins) if (pw.id == cw->id) pw.open_win = false;
            } else {
                app.finish_complete_notice(cw->id);
            }
        }
        if (alive && cw->kind == 0) {
            bool found = false;
            for (auto& pw : app.progress_wins) if (pw.id == cw->id && pw.open_win) { found = true; break; }
            if (!found) alive = false;
        }
        if (alive && cw->kind == 1) {
            bool found = false;
            for (auto& n : app.complete_notices) if (n.id == cw->id) { found = true; break; }
            if (!found) alive = false;
        }
        if (!alive) {
            if (cw->kind == 0) {
                uint64_t cid = cw->id;
                app.progress_wins.erase(std::remove_if(app.progress_wins.begin(), app.progress_wins.end(), [&](const ProgressWin& p) { return p.id == cid; }), app.progress_wins.end());
            }
            destroy_child_win(cw);
            continue;
        }
        if (!IsWindowVisible(cw->hwnd) || IsIconic(cw->hwnd)) { i++; continue; }
        ProgressWin* pw = nullptr;
        CompleteNotice* notice = nullptr;
        Download d;
        if (cw->kind == 0) {
            for (auto& p : app.progress_wins) if (p.id == cw->id) pw = &p;
            if (!pw || !app.engine.get(cw->id, d)) { i++; continue; }
        } else {
            for (auto& n : app.complete_notices) if (n.id == cw->id) notice = &n;
            if (!notice || !app.engine.get(cw->id, d)) { i++; continue; }
        }
        if (cw->fonts_version != Theme::fonts_version) { sync_fonts(cw->uw); cw->fonts_version = Theme::fonts_version; }
        gdi::BeginWindowFrame(cw->uw);
        gdi::PushTheme(gdi::Var_WindowPadding, GdiPoint(12, 10));
        gdi::PushColor(gdi::Col_WindowBg, gdi::ToColorF(Theme::C.dialog_bg));
        gdi::SetPanelPos(GdiPoint(0, 0));
        gdi::SetPanelSize(gdi::Input().DisplaySize);
        gdi::BeginPanel("##childwin", nullptr, gdi::Win_NoDecoration | gdi::Win_NoMove | gdi::Win_NoSavedSettings | gdi::Win_NoBringToFrontOnFocus | gdi::Win_NoScrollbar | gdi::Win_NoScrollWithMouse);
        if (cw->kind == 0 && pw) app.draw_progress_window_content(*pw, d);
        else if (cw->kind == 1 && notice) app.draw_complete_notice(*notice, d);
        gdi::EndPanel();
        gdi::PopColor();
        gdi::PopTheme();
        gdi::EndWindowFrame(cw->uw);
        i++;
    }
}

static uint64_t fnv1a_file(const std::string& path);

struct TorrentTest {
    bool active = false;
    std::string dir;
    std::string source;
    uint64_t id = 0;
    int frames = 0;
    double started = 0;
    double last_log = 0;
    double hold = 0;
    FILE* log = nullptr;
    static double tnow() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }
    void logf(const char* fmt, ...) {
        if (!log) return;
        va_list ap; va_start(ap, fmt); vfprintf(log, fmt, ap); va_end(ap);
        fputc('\n', log); fflush(log);
    }
    void tick(App& app) {
        if (!active) return;
        frames++;
        double now = tnow();
        if (frames == 1) {
            app.settings.default_dir = dir + "\\downloads";
            app.settings.tray_icon = false;
            app.settings.clipboard_monitor = false;
            app.settings.dark_mode_support = false;
            app.settings.always_dark = false;
            app.settings.torrent_listen = true;
            app.settings.torrent_port = 0;
            app.settings.torrent_dht = false;
            app.settings.torrent_lsd = false;
            app.settings.torrent_seed = true;
            app.settings.torrent_ratio = 0;
            app.settings.torrent_seed_minutes = 0;
            app.settings.torrent_max_peers = 20;
            app.engine.apply_settings(app.settings);
            Download d;
            bool is_magnet = util::starts_with(util::lower(source), "magnet:");
            d.is_torrent = true;
            d.url = source;
            d.torrent_file = is_magnet ? "" : source;
            d.file_name = is_magnet ? "magnet_download" : util::path_basename(source);
            d.category = "Torrents";
            d.save_dir = dir + "\\downloads";
            d.status = (int)DStatus::Queued;
            d.torrent_subfolder = true;
            id = app.engine.add(d);
            app.engine.start(id);
            logf("TORRENTTEST start id=%llu source=%s", (unsigned long long)id, source.c_str());
        }
        if (now - last_log > 1.0) {
            last_log = now;
            Download d;
            bool got = app.engine.get(id, d);
            if (got) {
                logf("T %.1f status=%d phase=%d done=%llu size=%llu peers=%d seeds=%d up=%llu ratio=%.2f speed=%.0f err=%s",
                     now - started, d.status, d.torrent_phase, (unsigned long long)d.downloaded_snapshot, (unsigned long long)d.size,
                     d.torrent_peers, d.torrent_seeds, (unsigned long long)d.torrent_uploaded, d.torrent_ratio, d.speed, d.error.c_str());
                bool finished = d.status == (int)DStatus::Complete || d.status == (int)DStatus::Error || now - started > 90.0;
                if (finished && hold > 0 && now - started < hold && d.status == (int)DStatus::Complete) finished = false;
                if (finished) {
                    std::string out = util::path_join(d.save_dir, d.torrent_name.empty() ? d.file_name : d.torrent_name);
                    if (!util::file_exists(out)) {
                        std::string alt = util::path_join(d.save_dir, d.file_name);
                        if (util::file_exists(alt)) out = alt;
                    }
                    uint64_t h = fnv1a_file(out);
                    logf("TORRENTTEST result status=%d phase=%d done=%llu size=%llu exists=%d hash=%016llx path=%s",
                         d.status, d.torrent_phase, (unsigned long long)d.downloaded_snapshot, (unsigned long long)d.size,
                         util::file_exists(out) ? 1 : 0, (unsigned long long)h, out.c_str());
                    logf("TORRENTTEST DONE");
                    active = false;
                    app.quit();
                }
            }
        }
    }
};

static TorrentTest g_torrenttest;

struct CloseTest {
    bool active = false;
    std::string dir;
    int step = 0;
    int frames = 0;
    double started = 0;
    FILE* log = nullptr;
    static double cnow() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }
    void logf(const char* fmt, ...) {
        if (!log) return;
        va_list ap; va_start(ap, fmt); vfprintf(log, fmt, ap); va_end(ap);
        fputc('\n', log); fflush(log);
    }
    void tick(App& app, HWND hwnd) {
        if (!active) return;
        frames++;
        double now = cnow();
        if (now - started > 30.0) { logf("TIMEOUT step=%d", step); app.quit(); active = false; return; }
        switch (step) {
            case 0:
                if (frames == 1) {
                    app.settings.close_to_tray = true;
                    app.settings.tray_icon = true;
                    app.cmd_tray_update();
                }
                if (frames == 6) SendMessageW(hwnd, WM_CLOSE, 0, 0);
                if (frames == 16) {
                    bool vis = IsWindowVisible(hwnd) != 0;
                    logf("CLOSE_TRAY visible=%d wants_quit=%d", vis ? 1 : 0, app.wants_quit ? 1 : 0);
                    app.show_main_window();
                    step = 1; frames = 0;
                }
                break;
            case 1:
                if (frames == 8) {
                    bool vis = IsWindowVisible(hwnd) != 0;
                    logf("RESTORED visible=%d", vis ? 1 : 0);
                    app.settings.tray_icon = false;
                    app.settings.close_to_tray = true;
                    app.cmd_tray_update();
                    step = 2; frames = 0;
                }
                break;
            case 2:
                if (frames == 6) SendMessageW(hwnd, WM_CLOSE, 0, 0);
                if (frames == 16) {
                    bool vis = IsWindowVisible(hwnd) != 0;
                    logf("CLOSE_NO_TRAY visible=%d wants_quit=%d", vis ? 1 : 0, app.wants_quit ? 1 : 0);
                    app.show_main_window();
                    app.settings.close_to_tray = false;
                    step = 3; frames = 0;
                }
                break;
            case 3:
                if (frames == 6) SendMessageW(hwnd, WM_CLOSE, 0, 0);
                if (frames == 16) {
                    logf("CLOSE_QUIT wants_quit=%d", app.wants_quit ? 1 : 0);
                    logf("CLOSETEST DONE");
                    active = false;
                    app.quit();
                }
                break;
        }
    }
};

static CloseTest g_closetest;

static bool capture_hwnd(HWND hwnd, const std::string& path) {
    if (!hwnd) return false;
    RECT r{};
    GetWindowRect(hwnd, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return false;
    HDC hdc = GetWindowDC(hwnd);
    HDC mdc = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old = SelectObject(mdc, bmp);
    BOOL ok = PrintWindow(hwnd, mdc, 2);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    std::vector<unsigned char> px((size_t)w * h * 4);
    GetDIBits(mdc, bmp, 0, h, px.data(), &bi, DIB_RGB_COLORS);
    SelectObject(mdc, old);
    DeleteObject(bmp);
    DeleteDC(mdc);
    ReleaseDC(hwnd, hdc);
    BITMAPFILEHEADER bfh{};
    BITMAPINFOHEADER bih{};
    int row = w * 4;
    bfh.bfType = 0x4D42;
    bfh.bfOffBits = sizeof(bfh) + sizeof(bih);
    bfh.bfSize = bfh.bfOffBits + row * h;
    bih.biSize = sizeof(bih);
    bih.biWidth = w;
    bih.biHeight = h;
    bih.biPlanes = 1;
    bih.biBitCount = 32;
    bih.biCompression = BI_RGB;
    bih.biSizeImage = row * h;
    HANDLE f = CreateFileW(util::wide(path).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    WriteFile(f, &bfh, sizeof(bfh), &wr, nullptr);
    WriteFile(f, &bih, sizeof(bih), &wr, nullptr);
    for (int y = h - 1; y >= 0; y--) WriteFile(f, px.data() + (size_t)y * row, row, &wr, nullptr);
    CloseHandle(f);
    return ok != 0;
}

struct UiTest {
    bool active = false;
    std::string dir;
    int step = 0;
    int frames = 0;
    double step_start = 0;
    FILE* log = nullptr;
    uint64_t dl_id = 0;
    uint64_t torrent_id = 0;
    uint64_t dup_id = 0;
    int dup_stage = 0;
    gdi::Key key = gdi::Key_None;
    bool key_down = false, key_up = false;
    float mouse_x = -1, mouse_y = -1;
    bool mouse_valid = false;
    int key_hold = 0;
    double started = 0;
    float drag_x = 0, drag_y = 0;
    float click_x = 0, click_y = 0;

    void logf(const char* fmt, ...) {
        if (!log) return;
        va_list ap;
        va_start(ap, fmt);
        vfprintf(log, fmt, ap);
        va_end(ap);
        fputc('\n', log);
        fflush(log);
    }
    void press(gdi::Key k) { key = k; key_down = true; key_up = false; key_hold = 2; }
    void force_foreground(HWND h) {
        HWND fg = GetForegroundWindow();
        DWORD fg_tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
        DWORD my_tid = GetCurrentThreadId();
        if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, TRUE);
        BringWindowToTop(h);
        SetForegroundWindow(h);
        SetActiveWindow(h);
        if (fg_tid && fg_tid != my_tid) AttachThreadInput(my_tid, fg_tid, FALSE);
    }
    void mouse_move(HWND h, int x, int y) {
        mouse_x = (float)x; mouse_y = (float)y; mouse_valid = true;
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        force_foreground(h);
        POINT pt{x, y}; ClientToScreen(h, &pt); SetCursorPos(pt.x, pt.y);
        SendMessageW(h, WM_MOUSEMOVE, 0, MAKELPARAM(x, y));
    }
    void mouse_down(HWND h, int x, int y) {
        mouse_x = (float)x; mouse_y = (float)y; mouse_valid = true;
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        force_foreground(h);
        POINT pt{x, y}; ClientToScreen(h, &pt); SetCursorPos(pt.x, pt.y);
        SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y));
        SendMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    }
    void mouse_up(HWND h, int x, int y) {
        mouse_x = (float)x; mouse_y = (float)y; mouse_valid = true;
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        force_foreground(h);
        POINT pt{x, y}; ClientToScreen(h, &pt); SetCursorPos(pt.x, pt.y);
        SendMessageW(h, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
    }
    void next() { step++; frames = 0; step_start = dnow(); }
    static double dnow() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }
    void shot(const char* name) {
        std::string p = dir + "\\" + name;
        bool ok = capture_backbuffer(p);
        logf("SHOT %s %s", name, ok ? "ok" : "FAILED");
    }
    void shot_dialog(const wchar_t* cls, const char* name) {
        std::string p = dir + "\\" + name;
        HWND h = native_ui::find_dialog(cls);
        bool ok = capture_hwnd(h, p);
        logf("SHOT %s %s", name, ok ? "ok" : "FAILED");
    }
    void shot_child(int kind, uint64_t id, const char* name) {
        std::string p = dir + "\\" + name;
        HWND h = native_ui::find_child_hwnd(kind, id);
        bool ok = capture_hwnd(h, p);
        logf("SHOT %s %s", name, ok ? "ok" : "FAILED");
    }
    void pump_key(gdi::GdiInputState& io) {
        if (key_down) { io.AddKeyEvent(key, true); key_down = false; key_up = true; }
        else if (key_up) { io.AddKeyEvent(key, false); key_up = false; }
    }
    void tick(App& app) {
        if (!active) return;
        frames++;
        double now = dnow();
        if (now - started > 180.0) {
            logf("TIMEOUT at step %d", step);
            app.quit();
            active = false;
            return;
        }
        switch (step) {
            case 0:
                if (frames == 1) util::clipboard_set("");
                if (frames >= 10) { shot("01_main_light.bmp"); next(); }
                break;
            case 1:
                if (frames == 1) { app.settings.always_dark = true; app.update_dark_theme(); }
                if (frames >= 6) { shot("02_main_dark.bmp"); next(); }
                break;
            case 2:
                if (frames == 1) { app.settings.always_dark = false; app.update_dark_theme(); }
                if (frames == 4) app.cmd_add_url("https://example.com/file.zip");
                if (frames >= 9) { shot_dialog(L"IDMAddUrlDlg", "03_add_url.bmp"); next(); }
                break;
            case 3:
                if (frames == 1) native_ui::close_add_url();
                if (frames == 5) app.cmd_options();
                if (frames >= 10) { shot_dialog(L"IDMOptionsDlg", "04_options_general.bmp"); next(); }
                break;
            case 4:
                if (frames == 1) native_ui::options_set_tab(4);
                if (frames >= 5) { shot_dialog(L"IDMOptionsDlg", "05_options_connection.bmp"); next(); }
                break;
            case 5:
                if (frames == 1) native_ui::options_set_tab(1);
                if (frames >= 5) { shot_dialog(L"IDMOptionsDlg", "06_options_filetypes.bmp"); next(); }
                break;
            case 6:
                if (frames == 1) native_ui::options_close();
                if (frames == 5) app.cmd_scheduler();
                if (frames >= 10) { shot_dialog(L"IDMSchedDlg", "07_scheduler.bmp"); next(); }
                break;
            case 7:
                if (frames == 1) { HWND d = native_ui::find_dialog(L"IDMSchedDlg"); if (d) PostMessageW(d, WM_CLOSE, 0, 0); }
                if (frames == 5) app.cmd_batch();
                if (frames >= 10) { shot_dialog(L"IDMBatchDlg", "08_batch.bmp"); next(); }
                break;
            case 8:
                if (frames == 1) { HWND d = native_ui::find_dialog(L"IDMBatchDlg"); if (d) PostMessageW(d, WM_CLOSE, 0, 0); }
                if (frames == 5) app.cmd_columns();
                if (frames >= 10) { shot_dialog(L"IDMColsDlg", "09_columns.bmp"); next(); }
                break;
            case 9:
                if (frames == 1) { HWND d = native_ui::find_dialog(L"IDMColsDlg"); if (d) PostMessageW(d, WM_CLOSE, 0, 0); }
                if (frames == 5) app.cmd_statistics();
                if (frames >= 10) { shot_dialog(L"IDMStatsDlg", "10_statistics.bmp"); next(); }
                break;
            case 10:
                if (frames == 1) { HWND d = native_ui::find_dialog(L"IDMStatsDlg"); if (d) PostMessageW(d, WM_CLOSE, 0, 0); }
                if (frames >= 10) { shot("11_about.bmp"); next(); }
                break;
            case 11:
                if (frames == 5) app.cmd_grabber("http://127.0.0.1:8791/page.html", "Page: http://127.0.0.1:8791/page.html");
                if (frames > 8 && !app.grab_fetching) {
                    if (frames < 14) break;
                    logf("GRABBER links=%d", (int)app.grab_links.size());
                    shot_dialog(L"IDMGrabDlg", "12_grabber.bmp");
                    next();
                }
                break;
            case 12:
                if (frames == 1) { HWND d = native_ui::find_dialog(L"IDMGrabDlg"); if (d) PostMessageW(d, WM_CLOSE, 0, 0); }
                if (frames == 5) app.handle_command_line({"http://127.0.0.1:8791/bigfile.bin"});
                if (frames == 9) {
                    HWND d = native_ui::find_dialog(L"IDMAddUrlDlg");
                    if (d) {
                        HWND e = GetDlgItem(d, 200);
                        if (e) SetWindowTextW(e, L"http://127.0.0.1:8791/bigfile.bin");
                        shot_dialog(L"IDMAddUrlDlg", "12_add_url.bmp");
                        PostMessageW(d, WM_COMMAND, 1, 0);
                    }
                }
                if (frames > 12 && !app.items.empty() && native_ui::find_dialog(L"IDMAddUrlDlg") == nullptr) {
                    logf("ADDURL_DIRECT items=%d", (int)app.items.size());
                    next();
                }
                break;
            case 13:
                if (frames >= 12) {
                    for (auto& d : app.items) {
                        logf("DOWNLOADING id=%llu status=%d downloaded=%llu size=%llu speed=%.0f", (unsigned long long)d.id, d.status, (unsigned long long)d.downloaded_snapshot, (unsigned long long)d.size, d.speed);
                        if (d.is_active() && !dl_id) dl_id = d.id;
                    }
                    shot("14_downloading.bmp");
                    next();
                }
                break;
            case 14:
                if (frames == 1) {
                    if (!dl_id) for (auto& d : app.items) if (d.is_active()) dl_id = d.id;
                    if (dl_id) app.cmd_open_progress(dl_id);
                }
                if (frames >= 8) { shot_child(0, dl_id, "15_progress.bmp"); next(); }
                break;
            case 15: {
                bool complete = false;
                for (auto& d : app.items) if (d.id == dl_id && d.status == (int)DStatus::Complete) complete = true;
                if (complete || now - step_start > 60.0) {
                    if (frames < 6) break;
                    for (auto& d : app.items) {
                        logf("RESULT id=%llu status=%d size=%llu downloaded=%llu file=%s exists=%d", (unsigned long long)d.id, d.status, (unsigned long long)d.size, (unsigned long long)d.downloaded_snapshot, d.final_path().c_str(), util::file_exists(d.final_path()) ? 1 : 0);
                    }
                    shot("16_complete.bmp");
                    next();
                }
                break;
            }
            case 16:
                if (frames == 1) {
                    shot_child(1, dl_id, "16b_complete_dialog.bmp");
                    logf("COMPLETE_NOTICES n=%d", (int)app.complete_notices.size());
                    app.finish_complete_notice(dl_id);
                    for (auto& pw : app.progress_wins) pw.open_win = false;
                }
                if (frames >= 8) { shot("17_main_complete.bmp"); next(); }
                break;
            case 17:
                if (frames == 1) app.settings.preview_pane = true;
                if (frames >= 6) { shot("18_preview.bmp"); next(); }
                break;
            case 18:
                if (frames == 1) { app.settings.preview_pane = false; app.cmd_properties(dl_id); }
                if (frames >= 6) { shot_dialog(L"IDMPropDlg", "19_properties.bmp"); next(); }
                break;
            case 19:
                if (frames == 1) { HWND d = native_ui::find_dialog(L"IDMPropDlg"); if (d) PostMessageW(d, WM_CLOSE, 0, 0); }
                if (frames == 9) {
                    logf("PROP_CLOSE modal=%d", native_ui::find_dialog(L"IDMPropDlg") == nullptr ? 1 : 0);
                    app.cmd_options();
                }
                if (frames == 13) native_ui::options_set_tab(2);
                if (frames >= 18) { shot_dialog(L"IDMOptionsDlg", "20_options_saveto.bmp"); next(); }
                break;
            case 20:
                if (frames == 1) {
                    RECT r{}; HWND d = native_ui::options_hwnd();
                    if (d) GetWindowRect(d, &r);
                    logf("DRAG before x=%ld y=%ld", r.left, r.top);
                    native_ui::options_set_tab(7);
                }
                if (frames >= 14) {
                    RECT r{}; HWND d = native_ui::options_hwnd();
                    if (d) GetWindowRect(d, &r);
                    logf("DRAG after x=%ld y=%ld", r.left, r.top);
                    shot_dialog(L"IDMOptionsDlg", "21_options_logins.bmp");
                    next();
                }
                break;
            case 21:
                if (frames == 1) native_ui::options_set_tab(6);
                if (frames >= 6) { shot_dialog(L"IDMOptionsDlg", "22_options_proxy.bmp"); next(); }
                break;
            case 22:
                if (frames == 1) native_ui::options_close();
                if (frames == 5) { app.settings.always_dark = true; app.update_dark_theme(); app.cmd_options(); native_ui::options_set_tab(3); }
                if (frames >= 11) { shot_dialog(L"IDMOptionsDlg", "23_options_dark.bmp"); next(); }
                break;
            case 23:
                if (frames == 1) { native_ui::options_close(); app.settings.clipboard_monitor = true; }
                if (frames == 5) { app.settings.always_dark = false; app.update_dark_theme(); util::clipboard_set("http://127.0.0.1:8791/small.txt?clip=1"); }
                if (frames >= 55) { shot("24_clipboard.bmp"); app.settings.clipboard_monitor = false; next(); }
                break;
            case 24:
                if (frames == 1) app.settings.mini_mode = true;
                if (frames >= 6) { shot("25_minimode.bmp"); next(); }
                break;
            case 25:
                if (frames == 1) {
                    app.settings.mini_mode = false;
                    util::clipboard_set("");
                    app.settings.torrent_dht = false;
                    app.settings.torrent_lsd = false;
                    app.settings.torrent_listen = true;
                    app.settings.torrent_port = 0;
                    app.settings.torrent_seed = true;
                    app.settings.torrent_ratio = 0;
                    app.settings.torrent_seed_minutes = 0;
                    app.engine.apply_settings(app.settings);
                    app.cmd_torrent_reset();
                    app.torrent_source = "E:/www/IDM/.scratch/torrent_test/test.torrent";
                    app.cmd_torrent_lookup();
                    logf("STEP25 lookup done meta=%d", app.torrent_has_meta ? 1 : 0);
                    native_ui::open_add_torrent(app);
                    logf("STEP25 dialog opened");
                }
                if (frames >= 10) { shot_dialog(L"IDMTorrentDlg", "26_add_torrent.bmp"); next(); }
                break;
            case 26:
                if (frames == 1) { HWND d = native_ui::find_dialog(L"IDMTorrentDlg"); if (d) PostMessageW(d, WM_CLOSE, 0, 0); }
                if (frames == 3) {
                    std::string mag = util::trim(util::read_text_file("E:/www/IDM/.scratch/torrent_test/magnet.txt"));
                    app.cmd_torrent_reset();
                    app.torrent_source = mag;
                    app.cmd_torrent_lookup();
                    native_ui::open_add_torrent(app);
                }
                if (frames == 6) shot_dialog(L"IDMTorrentDlg", "27a_add_torrent_lookup.bmp");
                if (frames > 8 && app.torrent_has_meta && !app.torrent_lookup_running) { shot_dialog(L"IDMTorrentDlg", "27_add_torrent_magnet.bmp"); next(); }
                if (frames > 400) { logf("MAGNET LOOKUP TIMEOUT"); next(); }
                break;
            case 27:
                if (frames == 1) { HWND d = native_ui::find_dialog(L"IDMTorrentDlg"); if (d) PostMessageW(d, WM_CLOSE, 0, 0); }
                if (frames == 4) {
                    app.cmd_torrent_reset();
                    app.torrent_source = "E:/www/IDM/.scratch/torrent_test/test.torrent";
                    app.cmd_torrent_lookup();
                }
                if (frames == 8) app.cmd_torrent_add(true);
                if (frames > 10) {
                    for (auto& d : app.items) if (d.is_torrent) { torrent_id = d.id; }
                    bool done = false;
                    for (auto& d : app.items) if (d.is_torrent && d.status == (int)DStatus::Complete) done = true;
                    if (done && frames > 20) {
                        logf("TORRENT item id=%llu", (unsigned long long)torrent_id);
                        app.cmd_open_progress(torrent_id);
                        next();
                    }
                    if (frames > 900) { logf("TORRENT TIMEOUT"); next(); }
                }
                break;
            case 28:
                if (frames >= 8) { shot_child(0, torrent_id, "28_torrent_progress.bmp"); next(); }
                break;
            case 29:
                if (frames == 1) for (auto& pw : app.progress_wins) pw.ttab = 1;
                if (frames >= 6) { shot_child(0, torrent_id, "29_torrent_peers.bmp"); next(); }
                break;
            case 30:
                if (frames == 1) for (auto& pw : app.progress_wins) pw.ttab = 2;
                if (frames >= 6) { shot_child(0, torrent_id, "30_torrent_trackers.bmp"); next(); }
                break;
            case 31:
                if (frames == 1) for (auto& pw : app.progress_wins) pw.ttab = 3;
                if (frames >= 6) { shot_child(0, torrent_id, "31_torrent_pieces.bmp"); next(); }
                break;
            case 32:
                if (frames == 1) for (auto& pw : app.progress_wins) pw.ttab = 4;
                if (frames >= 6) { shot_child(0, torrent_id, "32_torrent_general.bmp"); next(); }
                break;
            case 33:
                if (frames == 1) {
                    RECT crc; GetClientRect(app.hwnd, &crc);
                    logf("STEP33 iconic=%d visible=%d client=%ldx%ld", IsIconic(app.hwnd) ? 1 : 0, IsWindowVisible(app.hwnd) ? 1 : 0, crc.right - crc.left, crc.bottom - crc.top);
                    for (auto& pw : app.progress_wins) pw.open_win = false;
                    while (!app.complete_notices.empty()) app.remove_complete_notice(app.complete_notices.back().id);
                    press(gdi::Key_Escape);
                }
                if (frames == 5) { app.cmd_options(); native_ui::options_set_tab(11); }
                if (frames >= 12) { shot_dialog(L"IDMOptionsDlg", "33_options_torrent.bmp"); next(); }
                break;
            case 34:
                if (frames == 1) { native_ui::options_close(); press(gdi::Key_Escape); for (auto& pw : app.progress_wins) pw.open_win = false; }
                if (frames >= 8) { shot("34_main_torrent.bmp"); next(); }
                break;
            case 35:
                if (frames == 1) {
                    app.settings.language = "id";
                    i18n::set_language("id");
                    Theme::reload_fonts();
                    app.cmd_torrent_reset();
                    app.torrent_source = "E:/www/IDM/.scratch/torrent_test/test.torrent";
                    app.cmd_torrent_lookup();
                    native_ui::open_add_torrent(app);
                }
                if (frames >= 12) { shot_dialog(L"IDMTorrentDlg", "35_indonesian_torrent.bmp"); next(); }
                break;
            case 36:
                if (frames == 1) { HWND d = native_ui::find_dialog(L"IDMTorrentDlg"); if (d) PostMessageW(d, WM_CLOSE, 0, 0); }
                if (frames >= 8) { shot("36_indonesian_main.bmp"); next(); }
                break;
            case 37:
                if (frames == 1) { app.settings.language = ""; i18n::set_language(""); Theme::reload_fonts(); }
                if (frames >= 8) { shot("38_view_menu.bmp"); next(); }
                break;
            case 38:
                if (frames == 1) press(gdi::Key_Escape);
                if (frames == 4) {
                    std::string mag = util::trim(util::read_text_file("E:/www/IDM/.scratch/torrent_test/magnet.txt"));
                    app.cmd_torrent_reset();
                    app.torrent_source = mag;
                    app.cmd_torrent_lookup();
                    native_ui::open_add_torrent(app);
                }
                if (frames == 8) {
                    HWND d = native_ui::find_dialog(L"IDMTorrentDlg");
                    if (d) PostMessageW(d, WM_COMMAND, 2, 0);
                }
                if (frames >= 18) {
                    logf("CANCEL modal=%d mouse=%.0f,%.0f", native_ui::find_dialog(L"IDMTorrentDlg") == nullptr ? 1 : 0, gdi::Input().MousePos.x, gdi::Input().MousePos.y);
                    shot("39_after_cancel.bmp");
                    next();
                }
                break;
            case 39:
                if (frames == 1) app.cmd_options();
                if (frames == 6) {
                    HWND d = native_ui::options_hwnd();
                    if (d) PostMessageW(d, WM_CLOSE, 0, 0);
                }
                if (frames >= 16) {
                    logf("OPTIONS_X modal=%d", native_ui::options_hwnd() == nullptr ? 1 : 0);
                    next();
                }
                break;
            case 40:
                if (frames == 1) app.cmd_options();
                if (frames == 6) native_ui::options_click(206);
                if (frames == 14) native_ui::options_ok();
                if (frames == 24) {
                    logf("OPT_CLOSE_TO_TRAY=%d modal=%d", app.settings.close_to_tray ? 1 : 0, native_ui::options_hwnd() == nullptr ? 1 : 0);
                    SendMessageW(app.hwnd, WM_CLOSE, 0, 0);
                }
                if (frames == 34) {
                    logf("CLOSE_VISIBLE=%d wants_quit=%d", IsWindowVisible(app.hwnd) ? 1 : 0, app.wants_quit ? 1 : 0);
                    app.show_main_window();
                    app.settings.close_to_tray = false;
                    app.cmd_save();
                    next();
                }
                break;
            case 41: {
                if (frames == 1) {
                    for (auto& pw : app.progress_wins) pw.open_win = false;
                    app.settings.show_progress_on_start = false;
                    app.settings.show_complete_dialog = false;
                    app.settings.duplicate_action = 1;
                    app.engine.apply_settings(app.settings);
                    util::ensure_dir(app.settings.default_dir);
                    util::write_text_file(app.settings.default_dir + "\\small.txt", "OLD");
                    Download d;
                    d.url = "http://127.0.0.1:8791/small.txt";
                    d.file_name = "small.txt";
                    d.save_dir = app.settings.default_dir;
                    d.category = "General";
                    d.status = (int)DStatus::Queued;
                    d.conn_wanted = 2;
                    dup_id = app.engine.add(d);
                    app.engine.start(dup_id);
                }
                {
                    bool done = false;
                    for (auto& d : app.items) if (d.id == dup_id && d.status == (int)DStatus::Complete) done = true;
                    if (done && frames > 10) {
                        std::string oldc = util::read_text_file(app.settings.default_dir + "\\small.txt");
                        std::string newc = util::read_text_file(app.settings.default_dir + "\\small (1).txt");
                        logf("DUP_NUMBERED old=%d new=%d", oldc == "OLD" ? 1 : 0, (!newc.empty() && newc != "OLD") ? 1 : 0);
                        next();
                    }
                    if (frames > 600) { logf("DUP_NUMBERED TIMEOUT"); next(); }
                }
                break;
            }
            case 42: {
                if (frames == 1) {
                    app.settings.duplicate_action = 2;
                    app.engine.apply_settings(app.settings);
                    util::write_text_file(app.settings.default_dir + "\\small.txt", "OLD2");
                    Download d;
                    d.url = "http://127.0.0.1:8791/small.txt";
                    d.file_name = "small.txt";
                    d.save_dir = app.settings.default_dir;
                    d.category = "General";
                    d.status = (int)DStatus::Queued;
                    d.conn_wanted = 2;
                    dup_id = app.engine.add(d);
                    app.engine.start(dup_id);
                }
                {
                    bool done = false;
                    for (auto& d : app.items) if (d.id == dup_id && d.status == (int)DStatus::Complete) done = true;
                    if (done && frames > 10) {
                        std::string cur = util::read_text_file(app.settings.default_dir + "\\small.txt");
                        bool numbered = util::file_exists(app.settings.default_dir + "\\small (2).txt");
                        logf("DUP_OVERWRITE overwritten=%d numbered=%d", (!cur.empty() && cur != "OLD2") ? 1 : 0, numbered ? 1 : 0);
                        next();
                    }
                    if (frames > 600) { logf("DUP_OVERWRITE TIMEOUT"); next(); }
                }
                break;
            }
            case 43: {
                if (frames == 1) {
                    app.settings.duplicate_action = 0;
                    app.engine.apply_settings(app.settings);
                    util::write_text_file(app.settings.default_dir + "\\small.txt", "OLD3");
                    Download d;
                    d.url = "http://127.0.0.1:8791/small.txt";
                    d.file_name = "small.txt";
                    d.save_dir = app.settings.default_dir;
                    d.category = "General";
                    d.status = (int)DStatus::Queued;
                    d.conn_wanted = 2;
                    dup_id = app.engine.add(d);
                    app.engine.start(dup_id);
                }
                if (frames == 20) {
                    logf("DUP_ASK modal=%d name=%s", native_ui::find_dialog(L"IDMDupDlg") != nullptr ? 1 : 0, app.dup_name.c_str());
                    shot_dialog(L"IDMDupDlg", "40_duplicate_ask.bmp");
                }
                if (frames == 24) {
                    HWND d = native_ui::find_dialog(L"IDMDupDlg");
                    if (d) PostMessageW(d, WM_COMMAND, 302, 0);
                }
                if (frames > 30) {
                    bool done = false;
                    for (auto& d : app.items) if (d.id == dup_id && d.status == (int)DStatus::Complete) done = true;
                    if (done && frames > 36) {
                        std::string cur = util::read_text_file(app.settings.default_dir + "\\small.txt");
                        logf("DUP_ASK_RESULT modal_closed=%d overwritten=%d", native_ui::find_dialog(L"IDMDupDlg") == nullptr ? 1 : 0, (!cur.empty() && cur != "OLD3") ? 1 : 0);
                        next();
                    }
                    if (frames > 600) { logf("DUP_ASK TIMEOUT"); next(); }
                }
                break;
            }
            case 44: {
                if (frames == 1) {
                    app.settings.duplicate_action = 3;
                    app.engine.apply_settings(app.settings);
                    util::write_text_file(app.settings.default_dir + "\\small.txt", "OLD4");
                    Download d;
                    d.url = "http://127.0.0.1:8791/small.txt";
                    d.file_name = "small.txt";
                    d.save_dir = app.settings.default_dir;
                    d.category = "General";
                    d.status = (int)DStatus::Queued;
                    d.conn_wanted = 2;
                    dup_id = app.engine.add(d);
                    app.engine.start(dup_id);
                }
                if (frames > 10) {
                    bool done = false;
                    for (auto& d : app.items) if (d.id == dup_id && d.status == (int)DStatus::Complete) done = true;
                    if (done) {
                        std::string cur = util::read_text_file(app.settings.default_dir + "\\small.txt");
                        logf("DUP_SKIP kept=%d", cur == "OLD4" ? 1 : 0);
                        next();
                    }
                    if (frames > 600) { logf("DUP_SKIP TIMEOUT"); next(); }
                }
                break;
            }
            case 45: {
                if (frames == 1) {
                    app.settings.duplicate_action = 1;
                    app.settings.show_progress_on_start = false;
                    app.engine.apply_settings(app.settings);
                    for (auto& pw : app.progress_wins) pw.open_win = false;
                    Download d;
                    d.url = "http://127.0.0.1:8791/small.txt";
                    d.file_name = "pw_off.txt";
                    d.save_dir = app.settings.default_dir;
                    d.category = "General";
                    d.status = (int)DStatus::Queued;
                    d.conn_wanted = 2;
                    dup_id = app.engine.add(d);
                    app.engine.start(dup_id);
                }
                if (frames == 25) {
                    logf("PW_OFF windows=%d", (int)app.progress_wins.size());
                    next();
                }
                break;
            }
            case 46: {
                if (frames == 1) {
                    app.settings.show_progress_on_start = true;
                    app.engine.apply_settings(app.settings);
                    for (auto& pw : app.progress_wins) pw.open_win = false;
                    Download d;
                    d.url = "http://127.0.0.1:8791/bigfile.bin";
                    d.file_name = "pw_on.bin";
                    d.save_dir = app.settings.default_dir;
                    d.category = "General";
                    d.status = (int)DStatus::Queued;
                    d.conn_wanted = 2;
                    dup_id = app.engine.add(d);
                    app.engine.start(dup_id);
                }
                if (frames == 30) {
                    logf("PW_ON windows=%d", (int)app.progress_wins.size());
                    shot_child(0, dup_id, "41_progress_auto.bmp");
                    for (auto& pw : app.progress_wins) pw.open_win = false;
                    for (auto& d : app.items) if (d.id == dup_id) app.engine.stop(d.id);
                    next();
                }
                break;
            }
            case 47:
                logf("DONE");
                active = false;
                app.quit();
                break;
            default:
                break;
        }
    }
};

static UiTest g_uitest;
static uint64_t fnv1a_file(const std::string& path) {
    HANDLE h = CreateFileW(util::wide(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    uint64_t hash = 1469598103934665603ULL;
    std::vector<unsigned char> buf(1 << 20);
    DWORD rd = 0;
    while (ReadFile(h, buf.data(), (DWORD)buf.size(), &rd, nullptr) && rd > 0) {
        for (DWORD i = 0; i < rd; i++) { hash ^= buf[i]; hash *= 1099511628211ULL; }
    }
    CloseHandle(h);
    return hash;
}

struct FuncTest {
    int mode = 0; // 1 full, 2 pause, 3 resume
    bool active = false;
    std::string dir;
    int step = 0;
    int frames = 0;
    double step_start = 0;
    double started = 0;
    FILE* log = nullptr;
    uint64_t id_a = 0, id_b = 0, id_resume = 0;
    uint64_t hash_a = 0;
    bool saw_queue_wait = false;
    bool paused_ok = false;
    static double dnow() {
        using namespace std::chrono;
        return duration<double>(steady_clock::now().time_since_epoch()).count();
    }
    void logf(const char* fmt, ...) {
        if (!log) return;
        va_list ap; va_start(ap, fmt); vfprintf(log, fmt, ap); va_end(ap);
        fputc('\n', log); fflush(log);
    }
    void next() { step++; frames = 0; step_start = dnow(); }
    void setup(App& app) {
        app.settings.default_dir = dir + "\\downloads";
        app.settings.max_concurrent = 1;
        app.settings.connections = 4;
        app.settings.start_automatically = true;
        app.settings.tray_icon = false;
        app.settings.dark_mode_support = false;
        app.settings.always_dark = false;
        app.settings.clipboard_monitor = false;
        app.engine.apply_settings(app.settings);
        app.engine.set_queue_running("Main download queue", true);
        app.update_dark_theme();
    }
    Download make_dl(const std::string& url, const std::string& name) {
        Download d;
        d.url = url;
        d.file_name = name;
        d.category = "General";
        d.save_dir = dir + "\\downloads";
        d.status = (int)DStatus::Queued;
        d.conn_wanted = 4;
        return d;
    }
    void tick(App& app) {
        if (!active) return;
        frames++;
        double now = dnow();
        if (now - started > 240.0) { logf("TIMEOUT step=%d", step); app.quit(); active = false; return; }
        if (mode == 1) {
            switch (step) {
                case 0:
                    if (frames == 1) {
                        id_a = app.engine.add(make_dl("http://127.0.0.1:8791/bigfile.bin?q=a", "queue_a.bin"));
                        id_b = app.engine.add(make_dl("http://127.0.0.1:8791/small.txt?q=b", "queue_b.txt"));
                    }
                    if (frames > 30) {
                        Download a, b;
                        app.engine.get(id_a, a); app.engine.get(id_b, b);
                        if (a.is_active() && b.status == (int)DStatus::Queued) saw_queue_wait = true;
                        if (a.status == (int)DStatus::Complete && b.status == (int)DStatus::Complete) {
                            logf("QUEUE saw_wait=%d a_status=%d a_size=%llu b_status=%d b_size=%llu", saw_queue_wait ? 1 : 0, a.status, (unsigned long long)a.size, b.status, (unsigned long long)b.size);
                            hash_a = fnv1a_file(a.final_path());
                            logf("QUEUE hash_a=%016llx exists_a=%d exists_b=%d", (unsigned long long)hash_a, util::file_exists(a.final_path()) ? 1 : 0, util::file_exists(b.final_path()) ? 1 : 0);
                            next();
                        }
                    }
                    break;
                case 1:
                    if (frames == 1) {
                        id_resume = app.engine.add(make_dl("http://127.0.0.1:8791/bigfile.bin?q=resume", "resume_test.bin"));
                    }
                    if (frames > 10) {
                        Download d;
                        app.engine.get(id_resume, d);
                        if (d.downloaded_snapshot >= 6ULL * 1024 * 1024) {
                            app.engine.stop(id_resume);
                            logf("PAUSE requested at %llu bytes", (unsigned long long)d.downloaded_snapshot);
                            next();
                        }
                    }
                    break;
                case 2:
                    if (frames == 20) {
                        Download d;
                        app.engine.get(id_resume, d);
                        bool part = util::file_exists(d.part_path());
                        bool state = util::file_exists(util::path_join(Store::state_dir(), std::to_string(d.id) + ".state"));
                        logf("PAUSED status=%d downloaded=%llu part=%d state=%d", d.status, (unsigned long long)d.downloaded_snapshot, part ? 1 : 0, state ? 1 : 0);
                        paused_ok = d.status == (int)DStatus::Paused && part && state && d.downloaded_snapshot > 0;
                        app.engine.start(id_resume);
                        next();
                    }
                    break;
                case 3: {
                    Download d;
                    app.engine.get(id_resume, d);
                    if (d.status == (int)DStatus::Complete || now - step_start > 90.0) {
                        uint64_t h = fnv1a_file(d.final_path());
                        logf("RESUMED status=%d size=%llu hash_match=%d paused_ok=%d", d.status, (unsigned long long)d.size, h == hash_a ? 1 : 0, paused_ok ? 1 : 0);
                        next();
                    }
                    break;
                }
                case 4:
                    if (frames == 1) {
                        app.batch_mode = 1;
                        app.batch_list = "http://127.0.0.1:8791/small.txt?b=1\nhttp://127.0.0.1:8791/small.txt?b=2\nhttp://127.0.0.1:8791/small.txt?b=3\n";
                        app.cmd_batch_add();
                    }
                    if (frames > 20) {
                        int complete = 0, total = 0;
                        for (auto& d : app.items) if (d.url.find("?b=") != std::string::npos) { total++; if (d.status == (int)DStatus::Complete) complete++; }
                        if (total == 3 && complete == 3) {
                            logf("BATCH total=%d complete=%d", total, complete);
                            next();
                        }
                    }
                    break;
                case 5:
                    if (frames == 1) app.cmd_grabber("http://127.0.0.1:8791/page.html", "Page: test");
                    if (frames > 10 && !app.grab_fetching) {
                        logf("GRABBER links=%d", (int)app.grab_links.size());
                        app.cmd_grabber_add(true);
                        next();
                    }
                    break;
                case 6: {
                    int complete = 0, total = 0;
                    for (auto& d : app.items) {
                        if (d.url.find("/files/") != std::string::npos || d.url.find("/images/") != std::string::npos) {
                            total++;
                            if (d.status == (int)DStatus::Complete) complete++;
                        }
                    }
                    if ((total >= 5 && complete == total) || now - step_start > 60.0) {
                        logf("GRABBER_ADD total=%d complete=%d", total, complete);
                        next();
                    }
                    break;
                }
                case 7:
                    if (frames == 1) {
                        auto snap = app.engine.snapshot();
                        std::string data = Store::serialize_downloads(snap);
                        auto parsed = Store::parse_downloads(data);
                        logf("BACKUP items=%d parsed=%d", (int)snap.size(), (int)parsed.size());
                        logf("FUNCTEST DONE");
                        active = false;
                        app.quit();
                    }
                    break;
            }
        } else if (mode == 2) {
            if (step == 0) {
                if (frames == 1) id_resume = app.engine.add(make_dl("http://127.0.0.1:8791/bigfile.bin?q=restart", "restart_test.bin"));
                if (frames > 10) {
                    Download d;
                    app.engine.get(id_resume, d);
                    if (d.downloaded_snapshot >= 8ULL * 1024 * 1024) {
                        app.engine.stop(id_resume);
                        logf("PAUSE_RESTART requested at %llu", (unsigned long long)d.downloaded_snapshot);
                        next();
                    }
                }
            } else if (step == 1) {
                if (frames == 25) {
                    Download d;
                    app.engine.get(id_resume, d);
                    logf("PAUSE_RESTART status=%d downloaded=%llu part=%d", d.status, (unsigned long long)d.downloaded_snapshot, util::file_exists(d.part_path()) ? 1 : 0);
                    logf("PAUSE_RESTART DONE");
                    active = false;
                    app.quit();
                }
            }
        } else if (mode == 4) {
            if (step == 0) {
                if (frames == 1) {
                    app.settings.speed_limit_on = true;
                    app.settings.speed_limit_kbps = 256;
                    app.engine.apply_settings(app.settings);
                    id_a = app.engine.add(make_dl("http://127.0.0.1:8791/medium.bin", "limited.bin"));
                    step_start = now;
                }
                Download d;
                app.engine.get(id_a, d);
                if (d.status == (int)DStatus::Complete || now - step_start > 30.0) {
                    double elapsed = now - step_start;
                    logf("LIMITER status=%d size=%llu elapsed=%.2f avg_kbps=%.1f", d.status, (unsigned long long)d.size, elapsed, elapsed > 0 ? (double)d.size / 1024.0 / elapsed : 0.0);
                    app.settings.speed_limit_on = false;
                    app.engine.apply_settings(app.settings);
                    id_b = app.engine.add(make_dl("http://127.0.0.1:8791/norange.bin", "norange.bin"));
                    next();
                }
            } else if (step == 1) {
                Download d;
                app.engine.get(id_b, d);
                if (d.status == (int)DStatus::Complete || d.status == (int)DStatus::Error || now - step_start > 30.0) {
                    logf("NORANGE status=%d size=%llu resumable=%d segments=%d", d.status, (unsigned long long)d.size, d.resumable ? 1 : 0, (int)d.segments.size());
                    logf("MODE4 DONE");
                    active = false;
                    app.quit();
                }
            }
        } else if (mode == 3) {
            if (step == 0) {
                if (frames == 15) {
                    auto snap = app.engine.snapshot();
                    logf("RELOAD items=%d", (int)snap.size());
                    for (auto& d : snap) {
                        logf("RELOAD item id=%llu name=%s status=%d downloaded=%llu size=%llu", (unsigned long long)d.id, d.file_name.c_str(), d.status, (unsigned long long)d.downloaded_snapshot, (unsigned long long)d.size);
                        if (d.file_name == "restart_test.bin") id_resume = d.id;
                    }
                    if (id_resume) app.engine.start(id_resume);
                    next();
                }
            } else if (step == 1) {
                Download d;
                app.engine.get(id_resume, d);
                if (d.status == (int)DStatus::Complete || now - step_start > 90.0) {
                    uint64_t h = fnv1a_file(d.final_path());
                    uint64_t h2 = fnv1a_file(dir + "\\downloads\\queue_a.bin");
                    logf("RESUME_RESTART status=%d size=%llu hash=%016llx ref=%016llx match=%d", d.status, (unsigned long long)d.size, (unsigned long long)h, (unsigned long long)h2, (h2 && h == h2) ? 1 : 0);
                    logf("RESUME_RESTART DONE");
                    active = false;
                    app.quit();
                }
            }
        }
    }
};

static FuncTest g_functest;

static void enable_dpi_awareness() {
    typedef BOOL(WINAPI* SetProcessDpiAwarenessContextFn)(HANDLE);
    HMODULE u = GetModuleHandleW(L"user32.dll");
    if (u) {
        auto fn = (SetProcessDpiAwarenessContextFn)GetProcAddress(u, "SetProcessDpiAwarenessContext");
        if (fn) { fn((HANDLE)-4); return; }
    }
    SetProcessDPIAware();
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR lpCmdLine, int nCmdShow) {
    enable_dpi_awareness();
    g_taskbar_created_msg = RegisterWindowMessageW(L"TaskbarCreated");
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    OleInitialize(nullptr);

    bool is_test_mode = lpCmdLine && (wcsstr(lpCmdLine, L"--uitest") || wcsstr(lpCmdLine, L"--functest") || wcsstr(lpCmdLine, L"--closetest") || wcsstr(lpCmdLine, L"--torrenttest"));
    std::wstring mutex_name = L"InstantDownloadManager_SingleInstance";
    {
        wchar_t envbuf[MAX_PATH * 2];
        DWORD en = GetEnvironmentVariableW(L"IDM_DATA_DIR", envbuf, MAX_PATH * 2);
        if (en > 0 && en < MAX_PATH * 2) mutex_name += std::wstring(L"_") + envbuf;
    }
    HANDLE mutex = is_test_mode ? nullptr : CreateMutexW(nullptr, TRUE, mutex_name.c_str());
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(kWndClass, nullptr);
        if (existing) {
            std::string args = util::utf8(lpCmdLine ? lpCmdLine : L"");
            if (!args.empty()) {
                COPYDATASTRUCT cds{};
                cds.dwData = 1;
                cds.cbData = (DWORD)args.size();
                cds.lpData = (void*)args.data();
                SendMessageW(existing, WM_COPYDATA, 0, (LPARAM)&cds);
            }
            ShowWindow(existing, SW_SHOW);
            SetForegroundWindow(existing);
        }
        return 0;
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
    wc.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
    wc.lpszClassName = kWndClass;
    RegisterClassExW(&wc);

    g_hInst = hInst;
    WNDCLASSEXW wc2{};
    wc2.cbSize = sizeof(wc2);
    wc2.style = CS_DBLCLKS;
    wc2.lpfnWndProc = ChildWndProc;
    wc2.hInstance = hInst;
    wc2.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc2.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
    wc2.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APPICON));
    wc2.lpszClassName = kChildWndClass;
    RegisterClassExW(&wc2);

    g_tray_icon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);

    Settings pre;
    Store::load_settings(pre);
    i18n::set_language(pre.language);
    g_dpi_scale = get_dpi_scale(nullptr);
    DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    DWORD exstyle = WS_EX_APPWINDOW | WS_EX_ACCEPTFILES;
    int ww, wh;
    if (pre.win_w > 400 && pre.win_h > 300) {
        ww = pre.win_w;
        wh = pre.win_h;
    } else {
        RECT rc{0, 0, 1040, 660};
        AdjustWindowRectEx(&rc, style, FALSE, exstyle);
        ww = rc.right - rc.left;
        wh = rc.bottom - rc.top;
    }
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    int wx = pre.win_x, wy = pre.win_y;
    bool on_screen = wx >= vx && wy >= vy && wx + 120 <= vx + vw && wy + 60 <= vy + vh;
    if (wx < 0 || wy < 0 || !on_screen) {
        wx = vx + (vw - ww) / 2;
        wy = vy + (vh - wh) / 2;
    }
    g_main_win = gdi::CreateGdiWindow(hInst, kWndClass, L"Instant Download Manager", style, exstyle, nullptr, wx, wy, ww, wh, WndProc);
    if (!g_main_win) return 1;
    HWND hwnd = gdi::Hwnd(g_main_win);
    g_dpi_scale = get_dpi_scale(hwnd);

    Theme::init(g_dpi_scale);
    Theme::load_app_icon();
    sync_fonts(g_main_win);
    platform_set_dark_titlebar(hwnd, Theme::C.dark);

    App app;
    g_the_app = &app;
    gdi::SetFrameCallback(render_main_frame);
    app.hwnd = hwnd;
    app.init(hwnd);
    g_dpi_scale = get_dpi_scale(hwnd);

    g_drop_target = new DropTarget();
    RegisterDragDrop(hwnd, g_drop_target);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> args;
    std::vector<std::string> incoming;
    std::string incoming_name;
    bool minimized = false;
    std::string uitest_dir;
    std::string functest_dir;
    int functest_mode = 0;
    for (int i = 1; i < argc; i++) {
        std::string a = util::utf8(argv[i]);
        if (a == "--minimized") minimized = true;
        else if (a == "--incoming" && i + 1 < argc) incoming.push_back(util::utf8(argv[++i]));
        else if (a == "--incoming-name" && i + 1 < argc) incoming_name = util::utf8(argv[++i]);
        else if (a == "--uitest" && i + 1 < argc) uitest_dir = util::utf8(argv[++i]);
        else if (a == "--functest" && i + 1 < argc) { functest_dir = util::utf8(argv[++i]); functest_mode = 1; }
        else if (a == "--functest-pause" && i + 1 < argc) { functest_dir = util::utf8(argv[++i]); functest_mode = 2; }
        else if (a == "--functest-resume" && i + 1 < argc) { functest_dir = util::utf8(argv[++i]); functest_mode = 3; }
        else if (a == "--functest-limits" && i + 1 < argc) { functest_dir = util::utf8(argv[++i]); functest_mode = 4; }
        else if (a == "--closetest" && i + 1 < argc) { g_closetest.active = true; g_closetest.dir = util::utf8(argv[++i]); }
        else if (a == "--torrenttest" && i + 2 < argc) { g_torrenttest.active = true; g_torrenttest.dir = util::utf8(argv[++i]); g_torrenttest.source = util::utf8(argv[++i]); if (i + 1 < argc) g_torrenttest.hold = wcstod(argv[++i], nullptr); }
        else args.push_back(a);
    }
    if (argv) LocalFree(argv);
    if (functest_mode) {
        util::ensure_dir(functest_dir);
        g_functest.active = true;
        g_functest.mode = functest_mode;
        g_functest.dir = functest_dir;
        g_functest.log = fopen((functest_dir + "\\functest.log").c_str(), "a");
        g_functest.started = FuncTest::dnow();
        g_functest.step_start = g_functest.started;
        g_functest.setup(app);
        g_functest.logf("FUNCTEST mode=%d start", functest_mode);
    }
    if (g_torrenttest.active) {
        util::ensure_dir(g_torrenttest.dir);
        g_torrenttest.log = fopen((g_torrenttest.dir + "\\torrenttest.log").c_str(), "w");
        g_torrenttest.started = TorrentTest::tnow();
        g_torrenttest.last_log = g_torrenttest.started;
        g_torrenttest.logf("TORRENTTEST init");
    }
    if (g_closetest.active) {
        util::ensure_dir(g_closetest.dir);
        g_closetest.log = fopen((g_closetest.dir + "\\closetest.log").c_str(), "w");
        g_closetest.started = FuncTest::dnow();
        app.settings.close_to_tray = true;
        app.settings.tray_icon = true;
        app.settings.minimize_to_tray = false;
        app.settings.clipboard_monitor = false;
        app.settings.dark_mode_support = false;
        app.settings.always_dark = false;
        app.update_dark_theme();
        g_closetest.logf("CLOSETEST start");
    }
    if (!uitest_dir.empty()) {
        util::ensure_dir(uitest_dir);
        g_uitest.active = true;
        g_uitest.dir = uitest_dir;
        g_uitest.log = fopen((uitest_dir + "\\uitest.log").c_str(), "w");
        g_uitest.started = UiTest::dnow();
        g_uitest.step_start = g_uitest.started;
        app.settings.default_dir = uitest_dir + "\\downloads";
        app.settings.clipboard_monitor = false;
        app.settings.always_dark = false;
        app.settings.dark_mode_support = false;
        app.settings.tray_icon = false;
        app.update_dark_theme();
        g_uitest.logf("UITEST start dir=%s", uitest_dir.c_str());
    }

    bool url_start = (!args.empty() || !incoming.empty()) && pre.tray_icon && uitest_dir.empty();
    if (url_start) ShowWindow(hwnd, SW_HIDE);
    else if (pre.win_maximized) ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    else ShowWindow(hwnd, nCmdShow == SW_HIDE ? SW_SHOW : nCmdShow);
    if (minimized && pre.tray_icon) ShowWindow(hwnd, SW_HIDE);
    UpdateWindow(hwnd);
    if (!uitest_dir.empty()) {
    } else if (!incoming.empty()) {
        for (size_t i = 0; i < incoming.size(); i++) app.handle_incoming_url(incoming[i], i == 0 ? incoming_name : "");
    } else if (!args.empty()) {
        app.handle_command_line(args);
    }

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_KEYDOWN && (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE)) {
                HWND f = GetFocus();
                HWND top = f ? GetAncestor(f, GA_ROOT) : nullptr;
                if (top && native_ui::dialog_key(top, msg.wParam)) continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) { done = true; break; }
        }
        if (done || app.wants_quit) break;
        if (g_uitest.active) {
            g_uitest.pump_key(gdi::Input());
            if (g_uitest.mouse_valid) gdi::Input().AddMousePosEvent(g_uitest.mouse_x, g_uitest.mouse_y);
        }
        bool visible = IsWindowVisible(hwnd) != 0;
        bool active = app.is_animating();
        bool input = gdi::NeedsPresent(g_main_win);
        double now = (double)GetTickCount64() / 1000.0;
        static double last_present = 0;
        if (visible && (active || input)) last_present = now;
        bool present = visible && (active || input || (now - last_present) < 0.5);
        gdi::SetPresent(g_main_win, present);
        if (present) render_main_frame();
        else app.logic_tick();
        native_ui::render_child_windows(app);
        if (g_uitest.active) g_uitest.tick(app);
        if (g_closetest.active) g_closetest.tick(app, hwnd);
        if (g_torrenttest.active) g_torrenttest.tick(app);
        if (g_functest.active) g_functest.tick(app);
        Sleep(present ? 16 : 50);
    }

    if (g_uitest.log) { fclose(g_uitest.log); g_uitest.log = nullptr; }
    if (g_closetest.log) { fclose(g_closetest.log); g_closetest.log = nullptr; }
    if (g_torrenttest.log) { fclose(g_torrenttest.log); g_torrenttest.log = nullptr; }
    if (g_functest.log) { fclose(g_functest.log); g_functest.log = nullptr; }
    RevokeDragDrop(hwnd);
    if (g_drop_target) { g_drop_target->Release(); g_drop_target = nullptr; }
    native_ui::destroy_child_windows();
    app.shutdown();
    platform_tray_update(hwnd, false);
    g_the_app = nullptr;
    Theme::shutdown();
    gdi::DestroyGdiWindow(g_main_win);
    g_main_win = nullptr;
    UnregisterClassW(kChildWndClass, hInst);
    UnregisterClassW(kWndClass, hInst);
    if (mutex) CloseHandle(mutex);
    OleUninitialize();
    CoUninitialize();
    return 0;
}
