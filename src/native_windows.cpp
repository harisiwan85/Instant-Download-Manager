#include "native_ui.h"
#include "app.h"
#include "engine.h"
#include "model.h"
#include "i18n.h"
#include "theme.h"
#include "torrent.h"
#include "util.h"
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdio>

namespace native_ui {

static std::wstring W2(const char* s) { return util::wide(s ? s : ""); }
static std::wstring W2(const std::string& s) { return util::wide(s); }
static HINSTANCE WI() { return GetModuleHandleW(nullptr); }

static HFONT WFont(bool bold = false) {
    static HFONT f = nullptr, fb = nullptr;
    HDC dc = GetDC(nullptr);
    int h = -MulDiv(9, GetDeviceCaps(dc, LOGPIXELSY), 72);
    ReleaseDC(nullptr, dc);
    if (bold) {
        if (!fb) fb = CreateFontW(h, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Semibold");
        return fb;
    }
    if (!f) f = CreateFontW(h, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    return f;
}

static LRESULT CALLBACK progpage_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COMMAND || msg == WM_NOTIFY) {
        HWND parent = GetParent(hwnd);
        if (parent) return SendMessageW(parent, msg, wp, lp);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static HWND WPage(HWND parent, int x, int y, int w, int h, int id) {
    return CreateWindowExW(0, L"IDMProgPage", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, x, y, w, h, parent, (HMENU)(INT_PTR)id, WI(), nullptr);
}

static HWND WCtl(HWND parent, const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id, WI(), nullptr);
    if (c) SendMessageW(c, WM_SETFONT, (WPARAM)WFont(false), TRUE);
    return c;
}
static void WText(HWND h, const std::string& s) { if (h) SetWindowTextW(h, W2(s).c_str()); }
static std::string WGetText(HWND h) {
    if (!h) return "";
    int n = GetWindowTextLengthW(h);
    std::wstring w(n + 1, L'\0');
    GetWindowTextW(h, &w[0], n + 1);
    w.resize(n);
    return util::utf8(w);
}

static std::vector<HWND> g_wins_hwnds;

// ---------------- Progress window ----------------

struct PWnd {
    App* app = nullptr;
    HWND hwnd = nullptr;
    uint64_t id = 0;
    HWND tabs = nullptr;
    HWND page_status = nullptr, page_lim = nullptr, page_comp = nullptr;
    HWND url = nullptr, status = nullptr, size = nullptr, downloaded = nullptr, rate = nullptr, timeleft = nullptr, resume = nullptr, server = nullptr;
    HWND rename = nullptr, confirm = nullptr, saved = nullptr;
    HWND prog = nullptr;
    HWND hide = nullptr, pause = nullptr, cancel = nullptr;
    HWND seglabel = nullptr, segbar = nullptr, segs = nullptr;
    HWND lim_rate = nullptr, lim_on = nullptr, lim_kbps = nullptr, lim_remember = nullptr, lim_conns = nullptr;
    HWND comp_path = nullptr, comp_show = nullptr, comp_hangup = nullptr, comp_exit = nullptr, comp_off = nullptr, comp_off_kind = nullptr, comp_force = nullptr;
    std::vector<std::string> seg_rows;
    std::vector<int> hidden_tabs;
    int cur_tab = 0;
    bool details = true;
    int full_h = 0;
    bool rename_edited = false;
};

void wtrace(const char* m) {
    FILE* f = fopen((util::app_data_dir() + "\\wtrace.log").c_str(), "a");
    if (f) { fprintf(f, "%s\n", m); fclose(f); }
}

static const int PWW = 548, PWH = 460, PWH_SMALL = 289;
static const int PAGE_OX = 18, PAGE_OY = 28;

static const unsigned char SEG_ROWS[13][3][3] = {
    {{0xfa,0xfa,0xfc},{0xbf,0xc6,0xf3},{0xf6,0x75,0x66}},
    {{0xf7,0xf8,0xfa},{0xa4,0xaa,0xe7},{0xf4,0x6a,0x5e}},
    {{0xf5,0xf6,0xfa},{0x89,0x8e,0xdd},{0xf2,0x5e,0x56}},
    {{0xf2,0xf4,0xf9},{0x71,0x76,0xd3},{0xef,0x51,0x4c}},
    {{0xec,0xf0,0xf6},{0x68,0x6b,0xcf},{0xea,0x42,0x40}},
    {{0xdb,0xe0,0xee},{0x1a,0x3c,0xb7},{0xbb,0x02,0x05}},
    {{0xdc,0xe1,0xf0},{0x0f,0x43,0xb8},{0xbe,0x02,0x05}},
    {{0xde,0xe3,0xf1},{0x11,0x55,0xbf},{0xc6,0x0b,0x09}},
    {{0xdf,0xe4,0xf1},{0x12,0x67,0xc7},{0xd2,0x19,0x13}},
    {{0xe1,0xe5,0xf1},{0x11,0x7a,0xcd},{0xde,0x28,0x1b}},
    {{0xe2,0xe7,0xf3},{0x12,0x8e,0xd6},{0xeb,0x37,0x24}},
    {{0xe4,0xe8,0xf4},{0x1a,0xaf,0xe3},{0xf1,0x46,0x2c}},
    {{0xe6,0xe9,0xf5},{0x2d,0xd3,0xf1},{0xf6,0x4f,0x30}},
};

static LRESULT CALLBACK segbar_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    PWnd* w = (PWnd*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            int W = rc.right - rc.left, H = rc.bottom - rc.top;
            if (W <= 2 || H <= 2) { EndPaint(hwnd, &ps); return 0; }
            int iw = W - 2, ih = H - 2;
            std::vector<int> part(iw, 0);
            Download d;
            bool torrent_pieces = false;
            if (w && w->app->engine.get(w->id, d) && d.is_torrent) {
                TorrentStats ts;
                if (TorrentManager::instance().stats(w->id, ts) && !ts.pieces.empty()) {
                    torrent_pieces = true;
                    size_t n = ts.pieces.size();
                    for (int c = 0; c < iw; c++) {
                        size_t a = (size_t)c * n / (size_t)iw;
                        size_t b = std::max(((size_t)(c + 1) * n / (size_t)iw), a + 1);
                        if (b > n) b = n;
                        bool have = true;
                        for (size_t k = a; k < b; k++) if (!ts.pieces[k]) { have = false; break; }
                        if (have) part[c] = 1;
                    }
                }
            }
            if (!torrent_pieces && w && w->app->engine.get(w->id, d) && d.size > 0 && !d.segments.empty()) {
                for (auto& s : d.segments) {
                    double x0 = (double)s.start / (double)d.size * iw;
                    double x1 = ((double)(s.end == UINT64_MAX ? d.size - 1 : s.end) + 1.0) / (double)d.size * iw;
                    double xp = (double)s.pos / (double)d.size * iw;
                    int a = std::max(0, std::min(iw - 1, (int)x0));
                    int b = std::max(0, std::min(iw - 1, (int)x1));
                    int p = std::max(0, std::min(iw - 1, (int)xp));
                    for (int x = a; x < p && x <= b; x++) part[x] = 1;
                    int m = std::max(1, (int)(GetDeviceCaps(dc, LOGPIXELSX) / 96));
                    for (int x = a; x < a + m && x <= b && x < iw; x++) part[x] = 3;
                }
            }
            for (int y = 0; y < ih; y++) {
                int row = std::min(12, (int)((double)y * 13.0 / (double)ih));
                for (int x = 0; x < iw; x++) {
                    int p = part[x];
                    const unsigned char* c = SEG_ROWS[row][p == 0 ? 0 : (p == 3 ? 2 : 1)];
                    SetPixelV(dc, x + 1, y + 1, RGB(c[0], c[1], c[2]));
                }
            }
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(0x65, 0x6b, 0x7b));
            HGDIOBJ old = SelectObject(dc, pen);
            HGDIOBJ oldb = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Rectangle(dc, 0, 0, W, H);
            SelectObject(dc, oldb);
            SelectObject(dc, old);
            DeleteObject(pen);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static const char* kTabNames[3] = {"Download status", "Speed Limiter", "Options on completion"};

static void pw_show_page(PWnd* w, int tab) {
    w->cur_tab = tab;
    ShowWindow(w->page_status, tab == 0 ? SW_SHOW : SW_HIDE);
    ShowWindow(w->page_lim, tab == 1 ? SW_SHOW : SW_HIDE);
    ShowWindow(w->page_comp, tab == 2 ? SW_SHOW : SW_HIDE);
}

static void pw_rebuild_tabs(PWnd* w) {
    TabCtrl_DeleteAllItems(w->tabs);
    int sel = 0, idx = 0;
    for (int t = 0; t < 3; t++) {
        if (std::find(w->hidden_tabs.begin(), w->hidden_tabs.end(), t) != w->hidden_tabs.end()) continue;
        TCITEMW ti{};
        ti.mask = TCIF_TEXT;
        std::wstring s = W2(T(kTabNames[t]));
        ti.pszText = (LPWSTR)s.c_str();
        TabCtrl_InsertItem(w->tabs, idx, &ti);
        if (t == w->cur_tab) sel = idx;
        idx++;
    }
    TabCtrl_SetCurSel(w->tabs, sel);
    pw_show_page(w, w->cur_tab);
}

static void pw_layout_details(PWnd* w, bool show) {
    w->details = show;
    int cmd = show ? SW_SHOW : SW_HIDE;
    ShowWindow(w->seglabel, cmd);
    ShowWindow(w->segbar, cmd);
    ShowWindow(w->segs, cmd);
    if (w->hwnd && IsWindow(w->hwnd)) {
        RECT wr{};
        GetWindowRect(w->hwnd, &wr);
        RECT cr{};
        GetClientRect(w->hwnd, &cr);
        int nonclient = (wr.bottom - wr.top) - (cr.bottom - cr.top);
        if (w->full_h <= 0) w->full_h = PWH;
        int new_client = show ? w->full_h : PWH_SMALL;
        int new_h = new_client + nonclient;
        SetWindowPos(w->hwnd, nullptr, 0, 0, wr.right - wr.left, new_h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

static std::string pw_status_text(const Download& d) {
    if (d.is_torrent) {
        if (d.status == (int)DStatus::Complete && d.torrent_phase == 2) return T("Seeding");
        if (d.status == (int)DStatus::Complete && d.torrent_phase == 3) return T("Complete");
        if (d.status == (int)DStatus::Downloading && d.torrent_phase == 0) return T("Checking...");
    }
    switch ((DStatus)d.status) {
        case DStatus::Complete: return T("Complete");
        case DStatus::Paused: return T("Paused");
        case DStatus::Queued: return T("Waiting");
        case DStatus::Connecting: return T("Connecting...");
        case DStatus::Error: return std::string(T("Error: ")) + (d.error.empty() ? T("unknown") : d.error);
        case DStatus::Downloading: {
            uint64_t done = d.is_torrent ? d.downloaded_snapshot : d.downloaded();
            if (d.size > 0 && done >= d.size) return T("Finishing...");
            if (done > 0 || d.speed > 0.5) return T("Receiving data...");
            return T("Connecting...");
        }
    }
    return "";
}

static void pw_update(PWnd* w) {
    App* app = w->app;
    Download d;
    if (!app->engine.get(w->id, d)) return;
    WText(w->url, d.url);
    WText(w->status, pw_status_text(d));
    WText(w->size, d.size > 0 ? util::fmt_bytes(d.size, 3) : "");
    std::string dl = util::fmt_bytes(d.downloaded_snapshot, 3);
    if (d.size > 0) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.2f", d.progress() * 100.0);
        dl += std::string(" ( ") + buf + " % )";
    }
    WText(w->downloaded, dl);
    WText(w->rate, d.status == (int)DStatus::Downloading && d.speed > 0.5 ? util::fmt_speed(d.speed) : "");
    std::string tl;
    if (d.status == (int)DStatus::Downloading && d.size > d.downloaded_snapshot && d.speed > 1)
        tl = util::fmt_time_left((double)(d.size - d.downloaded_snapshot) / d.speed);
    WText(w->timeleft, tl);
    WText(w->resume, d.resumable ? T("Yes") : T("No"));
    WText(w->server, util::url_host(d.url));
    int pct = (int)(d.progress() * 100.0);
    SendMessageW(w->prog, PBM_SETPOS, (WPARAM)(pct < 0 ? 0 : (pct > 100 ? 100 : pct)), 0);
    bool active = d.is_active() || d.status == (int)DStatus::Queued;
    WText(w->pause, active ? T("Pause") : T("Resume"));
    EnableWindow(w->pause, active || d.status == (int)DStatus::Paused || d.status == (int)DStatus::Error);
    EnableWindow(w->confirm, d.status != (int)DStatus::Complete);
    if (!w->rename_edited) {
        std::string rn = d.rename_on_complete;
        if (WGetText(w->rename) != rn) WText(w->rename, rn);
    }
    // Speed limiter page
    WText(w->lim_rate, d.status == (int)DStatus::Downloading && d.speed > 0.5 ? util::fmt_speed(d.speed) : "");
    bool own_limit = d.speed_limit_kbps > 0;
    bool lim_checked = SendMessageW(w->lim_on, BM_GETCHECK, 0, 0) == BST_CHECKED;
    bool rem_checked = SendMessageW(w->lim_remember, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (own_limit && !lim_checked) {
        SendMessageW(w->lim_on, BM_SETCHECK, BST_CHECKED, 0);
        lim_checked = true;
        if (GetFocus() != w->lim_kbps) WText(w->lim_kbps, std::to_string(d.speed_limit_kbps));
    } else if (!own_limit && lim_checked && !rem_checked) {
        SendMessageW(w->lim_on, BM_SETCHECK, BST_UNCHECKED, 0);
        lim_checked = false;
    }
    EnableWindow(w->lim_kbps, lim_checked);
    if (GetFocus() != w->lim_conns) {
        std::string cs = std::to_string(d.conn_wanted);
        if (WGetText(w->lim_conns) != cs) WText(w->lim_conns, cs);
    }
    // Completion page
    WText(w->comp_path, d.final_path());
    auto sync_check = [](HWND h, bool v) {
        bool cur = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
        if (cur != v) SendMessageW(h, BM_SETCHECK, v ? BST_CHECKED : BST_UNCHECKED, 0);
    };
    sync_check(w->comp_show, d.show_complete_dialog);
    sync_check(w->comp_hangup, d.hang_up);
    sync_check(w->comp_exit, d.exit_when_done);
    sync_check(w->comp_off, d.turn_off_on);
    sync_check(w->comp_force, d.force_close);
    if (GetFocus() != w->comp_off_kind) {
        int cur = (int)SendMessageW(w->comp_off_kind, CB_GETCURSEL, 0, 0);
        int want = d.turn_off < 0 ? 0 : (d.turn_off > 2 ? 0 : d.turn_off);
        if (cur != want) SendMessageW(w->comp_off_kind, CB_SETCURSEL, want, 0);
    }
    bool show = SendMessageW(w->comp_show, BM_GETCHECK, 0, 0) == BST_CHECKED;
    EnableWindow(w->comp_hangup, !show);
    EnableWindow(w->comp_exit, !show);
    EnableWindow(w->comp_off, !show);
    bool off = !show && SendMessageW(w->comp_off, BM_GETCHECK, 0, 0) == BST_CHECKED;
    EnableWindow(w->comp_off_kind, off);
    EnableWindow(w->comp_force, off);
    if (w->segs) {
        if (w->seg_rows.size() != d.segments.size()) { ListView_DeleteAllItems(w->segs); w->seg_rows.assign(d.segments.size(), ""); }
        for (size_t i = 0; i < d.segments.size(); i++) {
            auto& s = d.segments[i];
            std::string st = s.state == 2 ? T("Complete") : (s.state == 1 ? T("Receiving data...") : (s.state == 3 ? (s.info.empty() ? T("Error") : s.info) : T("Waiting")));
            std::string dlcol = util::fmt_bytes(s.pos > s.start ? s.pos - s.start : 0, 3);
            if (w->seg_rows[i] == st + "|" + dlcol) continue;
            w->seg_rows[i] = st + "|" + dlcol;
            if (i >= (size_t)ListView_GetItemCount(w->segs)) {
                LVITEMW it{};
                it.mask = LVIF_TEXT;
                it.iItem = (int)i;
                std::wstring num = W2(std::to_string(i + 1));
                it.pszText = (LPWSTR)num.c_str();
                ListView_InsertItem(w->segs, &it);
            }
            std::wstring dls = W2(dlcol);
            ListView_SetItemText(w->segs, (int)i, 1, (LPWSTR)dls.c_str());
            std::wstring ws = W2(st);
            ListView_SetItemText(w->segs, (int)i, 2, (LPWSTR)ws.c_str());
        }
    }
    if (w->segbar) InvalidateRect(w->segbar, nullptr, FALSE);
    SetWindowTextW(w->hwnd, W2(app->progress_window_title(d, w->id)).c_str());
}

static void pw_apply_limit(PWnd* w) {
    App* app = w->app;
    bool on = SendMessageW(w->lim_on, BM_GETCHECK, 0, 0) == BST_CHECKED;
    int kbps = std::max(0, _wtoi(W2(WGetText(w->lim_kbps)).c_str()));
    app->engine.set_item_limit(w->id, on ? kbps : 0);
    for (auto& p : app->progress_wins) if (p.id == w->id) { p.limiter_on = on; p.limiter_kbps = kbps; }
}

static LRESULT CALLBACK pw_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    PWnd* w = (PWnd*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            w = (PWnd*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)w);
            w->hwnd = hwnd;
            App* app = w->app;
            Download d;
            app->engine.get(w->id, d);
            w->tabs = WCtl(hwnd, WC_TABCONTROLW, L"", WS_CLIPSIBLINGS | WS_TABSTOP, 12, 6, 523, 222, 700);
            for (int t = 0; t < 3; t++) {
                TCITEMW ti{};
                ti.mask = TCIF_TEXT;
                std::wstring s = W2(T(kTabNames[t]));
                ti.pszText = (LPWSTR)s.c_str();
                TabCtrl_InsertItem(w->tabs, t, &ti);
            }
            RECT trc{0, 0, 523, 222};
            TabCtrl_AdjustRect(w->tabs, FALSE, &trc);
            int px = 12 + trc.left, py = 6 + trc.top, pw = trc.right - trc.left, ph = trc.bottom - trc.top;
            auto PX = [](int wx) { return wx - PAGE_OX; };
            auto PY = [](int wy) { return wy - PAGE_OY; };
            // ---- Download status page ----
            w->page_status = WPage(hwnd, px, py, pw, ph, 701);
            w->url = WCtl(w->page_status, L"STATIC", W2(d.url), SS_LEFT | SS_PATHELLIPSIS, PX(33), PY(32), 487, 16, 0);
            auto row = [&](const wchar_t* label, HWND& out, int vx, int vy) {
                WCtl(w->page_status, L"STATIC", label, SS_LEFT, PX(33), PY(vy), 100, 16, 0);
                out = WCtl(w->page_status, L"STATIC", L"", SS_LEFT | SS_PATHELLIPSIS, PX(vx), PY(vy), 502 - PX(vx), 16, 0);
            };
            row(W2(T("Status")).c_str(), w->status, 102, 52);
            row(W2(T("File size")).c_str(), w->size, 135, 72);
            row(W2(T("Downloaded")).c_str(), w->downloaded, 135, 92);
            row(W2(T("Transfer rate")).c_str(), w->rate, 135, 112);
            row(W2(T("Time left")).c_str(), w->timeleft, 135, 132);
            row(W2(T("Resume capability")).c_str(), w->resume, 135, 152);
            row(W2(T("Server")).c_str(), w->server, 135, 172);
            WCtl(w->page_status, L"STATIC", W2(T("Rename")).c_str(), SS_LEFT, PX(33), PY(192), 100, 16, 0);
            w->rename = WCtl(w->page_status, L"EDIT", W2(d.rename_on_complete), WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, PX(135), PY(191), 245, 21, 710);
            w->confirm = WCtl(w->page_status, WC_BUTTONW, W2(T("Confirm")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, PX(386), PY(191), 70, 21, 711);
            w->saved = WCtl(w->page_status, L"STATIC", L"", SS_LEFT, PX(464), PY(196), 40, 16, 712);
            // ---- Speed Limiter page ----
            w->page_lim = WPage(hwnd, px, py, pw, ph, 703);
            WCtl(w->page_lim, L"STATIC", W2(T("Transfer rate")).c_str(), SS_LEFT, PX(33), PY(39), 100, 16, 0);
            w->lim_rate = WCtl(w->page_lim, L"STATIC", L"", SS_LEFT, PX(136), PY(39), 200, 16, 0);
            w->lim_on = WCtl(w->page_lim, WC_BUTTONW, W2(T("Use Speed Limiter")).c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, PX(33), PY(64), 200, 18, 720);
            WCtl(w->page_lim, L"STATIC", W2(T("Maximum download speed:")).c_str(), SS_LEFT, PX(33), PY(80), 200, 16, 0);
            w->lim_kbps = WCtl(w->page_lim, L"EDIT", W2(std::to_string(d.speed_limit_kbps > 0 ? d.speed_limit_kbps : (app->settings.speed_limit_kbps > 0 ? app->settings.speed_limit_kbps : 500))).c_str(), WS_BORDER | ES_AUTOHSCROLL | ES_NUMBER | WS_TABSTOP, PX(33), PY(100), 77, 23, 721);
            WCtl(w->page_lim, L"STATIC", W2(T("KBytes/sec")).c_str(), SS_LEFT, PX(118), PY(102), 80, 16, 0);
            w->lim_remember = WCtl(w->page_lim, WC_BUTTONW, L"", BS_AUTOCHECKBOX | WS_TABSTOP, PX(33), PY(134), 18, 18, 723);
            WCtl(w->page_lim, L"STATIC", W2(T("Remember Speed Limiter settings for this file")).c_str(), SS_LEFT, PX(51), PY(135), 400, 16, 0);
            WCtl(w->page_lim, L"STATIC", W2(T("on download stop/resume")).c_str(), SS_LEFT, PX(51), PY(151), 400, 16, 0);
            WCtl(w->page_lim, L"STATIC", W2(T("Number of connections:")).c_str(), SS_LEFT, PX(290), PY(80), 200, 16, 0);
            w->lim_conns = WCtl(w->page_lim, L"EDIT", W2(std::to_string(d.conn_wanted)).c_str(), WS_BORDER | ES_AUTOHSCROLL | ES_NUMBER | WS_TABSTOP, PX(290), PY(100), 64, 23, 724);
            WCtl(w->page_lim, WC_BUTTONW, W2(T("Hide tab")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, PX(401), PY(183), 96, 21, 740);
            // ---- Options on completion page ----
            w->page_comp = WPage(hwnd, px, py, pw, ph, 704);
            WCtl(w->page_comp, L"STATIC", W2(T("Save To:")).c_str(), SS_LEFT, PX(33), PY(33), 60, 16, 0);
            w->comp_path = WCtl(w->page_comp, L"STATIC", W2(d.final_path()), SS_LEFT | SS_PATHELLIPSIS, PX(90), PY(33), 430, 16, 0);
            w->comp_show = WCtl(w->page_comp, WC_BUTTONW, W2(T("Show download complete dialog")).c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, PX(33), PY(55), 300, 18, 750);
            WCtl(w->page_comp, L"STATIC", L"", SS_ETCHEDHORZ, PX(33), PY(74), 474, 2, 0);
            WCtl(w->page_comp, L"STATIC", W2(T("These settings are unavailable when \"Show download complete dialog\" is turned on")).c_str(), SS_LEFT, PX(33), PY(77), 480, 16, 0);
            w->comp_hangup = WCtl(w->page_comp, WC_BUTTONW, W2(T("Hang up modem when done")).c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, PX(33), PY(96), 300, 18, 751);
            w->comp_exit = WCtl(w->page_comp, WC_BUTTONW, W2(T("Exit Instant Download Manager when done")).c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, PX(33), PY(114), 350, 18, 752);
            w->comp_off = WCtl(w->page_comp, WC_BUTTONW, W2(T("Turn off computer when done")).c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, PX(33), PY(132), 230, 18, 753);
            w->comp_off_kind = WCtl(w->page_comp, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_BORDER | WS_CLIPSIBLINGS | WS_TABSTOP, PX(267), PY(134), 119, 200, 754);
            for (const char* o : {T("Shut down"), T("Sleep"), T("Hibernate")}) SendMessageW(w->comp_off_kind, CB_ADDSTRING, 0, (LPARAM)W2(o).c_str());
            SendMessageW(w->comp_off_kind, CB_SETCURSEL, 0, 0);
            w->comp_force = WCtl(w->page_comp, WC_BUTTONW, W2(T("Force processes to terminate")).c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, PX(52), PY(148), 300, 18, 755);
            WCtl(w->page_comp, WC_BUTTONW, W2(T("Hide tab")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, PX(401), PY(183), 96, 21, 741);
            // ---- below the page ----
            w->prog = WCtl(hwnd, PROGRESS_CLASSW, L"", PBS_SMOOTH, 17, 228, 513, 16, 702);
            SendMessageW(w->prog, PBM_SETBARCOLOR, 0, RGB(15, 123, 15));
            SendMessageW(w->prog, PBM_SETBKCOLOR, 0, RGB(230, 230, 230));
            w->hide = WCtl(hwnd, WC_BUTTONW, W2(std::string("<< ") + T("Hide details")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, 30, 254, 138, 22, 733);
            w->pause = WCtl(hwnd, WC_BUTTONW, W2(T("Pause")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, 311, 254, 82, 22, 731);
            w->cancel = WCtl(hwnd, WC_BUTTONW, W2(T("Cancel")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, 422, 254, 73, 22, 732);
            w->seglabel = WCtl(hwnd, L"STATIC", W2(T("Start positions and download progress by connections")).c_str(), SS_LEFT, 137, 278, 380, 16, 0);
            w->segbar = CreateWindowExW(0, L"IDMSegBar", L"", WS_CHILD | WS_VISIBLE, 17, 297, 513, 14, hwnd, (HMENU)706, WI(), nullptr);
            SetWindowLongPtrW(w->segbar, GWLP_USERDATA, (LONG_PTR)w);
            w->segs = WCtl(hwnd, WC_LISTVIEWW, L"", LVS_REPORT | WS_BORDER | LVS_SHOWSELALWAYS | WS_TABSTOP, 17, 321, 513, 128, 705);
            ListView_SetExtendedListViewStyle(w->segs, LVS_EX_FULLROWSELECT);
            {
                const char* cols[] = {"N.", "Downloaded", "Info"};
                int ws[] = {30, 100, 360};
                for (int i = 0; i < 3; i++) {
                    LVCOLUMNW c{};
                    c.mask = LVCF_TEXT | LVCF_WIDTH;
                    c.cx = ws[i];
                    std::wstring t = W2(T(cols[i]));
                    c.pszText = (LPWSTR)t.c_str();
                    ListView_InsertColumn(w->segs, i, &c);
                }
            }
            EnumChildWindows(hwnd, [](HWND c, LPARAM) -> BOOL { SendMessageW(c, WM_SETFONT, (WPARAM)WFont(false), TRUE); return TRUE; }, 0);
            EnumChildWindows(w->page_status, [](HWND c, LPARAM) -> BOOL { SendMessageW(c, WM_SETFONT, (WPARAM)WFont(false), TRUE); return TRUE; }, 0);
            EnumChildWindows(w->page_lim, [](HWND c, LPARAM) -> BOOL { SendMessageW(c, WM_SETFONT, (WPARAM)WFont(false), TRUE); return TRUE; }, 0);
            EnumChildWindows(w->page_comp, [](HWND c, LPARAM) -> BOOL { SendMessageW(c, WM_SETFONT, (WPARAM)WFont(false), TRUE); return TRUE; }, 0);
            pw_rebuild_tabs(w);
            pw_update(w);
            {
                RECT cr{};
                GetClientRect(hwnd, &cr);
                w->full_h = cr.bottom;
            }
            SetTimer(hwnd, 1, 250, nullptr);
            return 0;
        }
        case WM_TIMER: pw_update(w); return 0;
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            HWND c = (HWND)lp;
            if (w && c == w->status) {
                SetTextColor(dc, RGB(0, 40, 190));
                SetBkMode(dc, TRANSPARENT);
                return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
            }
            if (w && c == w->saved) {
                SetTextColor(dc, RGB(15, 123, 15));
                SetBkMode(dc, TRANSPARENT);
                return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
            }
            break;
        }
        case WM_NOTIFY: {
            NMHDR* nh = (NMHDR*)lp;
            if (nh->hwndFrom == w->tabs) {
                if (nh->code == TCN_SELCHANGE) {
                    int sel = TabCtrl_GetCurSel(w->tabs);
                    int idx = 0;
                    for (int t = 0; t < 3; t++) {
                        if (std::find(w->hidden_tabs.begin(), w->hidden_tabs.end(), t) != w->hidden_tabs.end()) continue;
                        if (idx == sel) { pw_show_page(w, t); break; }
                        idx++;
                    }
                    return 0;
                }
                if (nh->code == NM_RCLICK) {
                    POINT pt;
                    GetCursorPos(&pt);
                    HMENU m = CreatePopupMenu();
                    AppendMenuW(m, MF_STRING | (w->hidden_tabs.empty() ? MF_GRAYED : 0), 1, W2(T("Show hidden tabs")).c_str());
                    SetForegroundWindow(hwnd);
                    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
                    PostMessageW(hwnd, WM_NULL, 0, 0);
                    DestroyMenu(m);
                    if (cmd == 1) {
                        w->hidden_tabs.clear();
                        pw_rebuild_tabs(w);
                    }
                    return 0;
                }
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            App* app = w->app;
            if (id == 732 || id == IDCANCEL) {
                for (auto& p : app->progress_wins) if (p.id == w->id) p.open_win = false;
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == 733) {
                pw_layout_details(w, !w->details);
                WText(w->hide, (w->details ? std::string("<< ") + T("Hide details") : std::string(">> ") + T("Show details")));
                return 0;
            }
            if (id == 731) {
                Download d;
                if (app->engine.get(w->id, d)) {
                    if (d.is_active() || d.status == (int)DStatus::Queued) app->engine.stop(d.id);
                    else if (d.status != (int)DStatus::Complete) app->engine.start(d.id);
                }
                return 0;
            }
            if (id == 710 && code == EN_CHANGE) {
                w->rename_edited = true;
                WText(w->saved, "");
                return 0;
            }
            if (id == 711) {
                Download d;
                if (!app->engine.get(w->id, d)) return 0;
                std::string new_name = util::sanitize_filename(util::trim(WGetText(w->rename)));
                if (new_name.empty()) return 0;
                if (d.status == (int)DStatus::Complete) {
                    if (new_name != d.file_name) {
                        std::string old_path = d.final_path();
                        std::string new_path = util::path_join(d.save_dir, new_name);
                        if (util::move_replace(old_path, new_path)) app->engine.update(d.id, [&](Download& x) { x.file_name = new_name; x.rename_on_complete.clear(); });
                    }
                } else {
                    app->engine.update(d.id, [&](Download& x) { x.rename_on_complete = (new_name == x.file_name) ? "" : new_name; });
                }
                w->rename_edited = false;
                WText(w->saved, T("Saved"));
                return 0;
            }
            if (id == 720 && code == BN_CLICKED) { pw_apply_limit(w); return 0; }
            if (id == 721 && code == EN_KILLFOCUS) { pw_apply_limit(w); return 0; }
            if (id == 723 && code == BN_CLICKED) { pw_apply_limit(w); return 0; }
            if (id == 724 && code == EN_KILLFOCUS) {
                int n = _wtoi(W2(WGetText(w->lim_conns)).c_str());
                if (n >= 1) app->engine.set_connections(w->id, n);
                return 0;
            }
            if (id == 750 && code == BN_CLICKED) {
                bool on = SendMessageW(w->comp_show, BM_GETCHECK, 0, 0) == BST_CHECKED;
                app->engine.update(w->id, [&](Download& x) { x.show_complete_dialog = on; });
                return 0;
            }
            if (id == 751 && code == BN_CLICKED) {
                bool on = SendMessageW(w->comp_hangup, BM_GETCHECK, 0, 0) == BST_CHECKED;
                app->engine.update(w->id, [&](Download& x) { x.hang_up = on; });
                return 0;
            }
            if (id == 752 && code == BN_CLICKED) {
                bool on = SendMessageW(w->comp_exit, BM_GETCHECK, 0, 0) == BST_CHECKED;
                app->engine.update(w->id, [&](Download& x) { x.exit_when_done = on; });
                return 0;
            }
            if (id == 753 && code == BN_CLICKED) {
                bool on = SendMessageW(w->comp_off, BM_GETCHECK, 0, 0) == BST_CHECKED;
                app->engine.update(w->id, [&](Download& x) { x.turn_off_on = on; });
                return 0;
            }
            if (id == 754 && code == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(w->comp_off_kind, CB_GETCURSEL, 0, 0);
                app->engine.update(w->id, [&](Download& x) { x.turn_off = sel; });
                return 0;
            }
            if (id == 755 && code == BN_CLICKED) {
                bool on = SendMessageW(w->comp_force, BM_GETCHECK, 0, 0) == BST_CHECKED;
                app->engine.update(w->id, [&](Download& x) { x.force_close = on; });
                return 0;
            }
            if ((id == 740 || id == 741) && code == BN_CLICKED) {
                if (w->cur_tab != 0 && std::find(w->hidden_tabs.begin(), w->hidden_tabs.end(), w->cur_tab) == w->hidden_tabs.end())
                    w->hidden_tabs.push_back(w->cur_tab);
                w->cur_tab = 0;
                pw_rebuild_tabs(w);
                return 0;
            }
            return 0;
        }
        case WM_CLOSE: {
            for (auto& p : w->app->progress_wins) if (p.id == w->id) p.open_win = false;
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_DESTROY: {
            KillTimer(hwnd, 1);
            g_wins_hwnds.erase(std::remove(g_wins_hwnds.begin(), g_wins_hwnds.end(), hwnd), g_wins_hwnds.end());
            delete w;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------- Complete notice ----------------

struct CWin { App* app = nullptr; HWND hwnd = nullptr; uint64_t id = 0; HWND dont = nullptr; HWND grip = nullptr; };

static std::wstring g_drag_path;

class DragData : public IDataObject {
    LONG ref_ = 1;
    std::wstring path_;
public:
    explicit DragData(const std::wstring& p) : path_(p) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IDataObject) { *ppv = this; AddRef(); return S_OK; }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = InterlockedDecrement(&ref_); if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE GetData(FORMATETC* fmt, STGMEDIUM* med) override {
        if (!fmt || !med) return E_INVALIDARG;
        if (fmt->cfFormat != CF_HDROP || !(fmt->tymed & TYMED_HGLOBAL)) return DV_E_FORMATETC;
        size_t bytes = sizeof(DROPFILES) + (path_.size() + 2) * sizeof(wchar_t);
        HGLOBAL h = GlobalAlloc(GHND, bytes);
        if (!h) return E_OUTOFMEMORY;
        DROPFILES* df = (DROPFILES*)GlobalLock(h);
        df->pFiles = sizeof(DROPFILES);
        df->fWide = TRUE;
        wchar_t* dst = (wchar_t*)((char*)df + sizeof(DROPFILES));
        memcpy(dst, path_.c_str(), (path_.size() + 1) * sizeof(wchar_t));
        dst[path_.size() + 1] = 0;
        GlobalUnlock(h);
        med->tymed = TYMED_HGLOBAL;
        med->hGlobal = h;
        med->pUnkForRelease = nullptr;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* fmt) override {
        if (fmt && fmt->cfFormat == CF_HDROP && (fmt->tymed & TYMED_HGLOBAL)) return S_OK;
        return DV_E_FORMATETC;
    }
    HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetData(FORMATETC*, STGMEDIUM*, BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD dir, IEnumFORMATETC** out) override {
        if (dir != DATADIR_GET) return E_NOTIMPL;
        FORMATETC f{};
        f.cfFormat = CF_HDROP;
        f.dwAspect = DVASPECT_CONTENT;
        f.lindex = -1;
        f.tymed = TYMED_HGLOBAL;
        return SHCreateStdEnumFmtEtc(1, &f, out);
    }
    HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override { return OLE_E_ADVISENOTSUPPORTED; }
    HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override { return OLE_E_ADVISENOTSUPPORTED; }
};

class DropSource : public IDropSource {
    LONG ref_ = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IDropSource) { *ppv = this; AddRef(); return S_OK; }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&ref_); }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = InterlockedDecrement(&ref_); if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL esc, DWORD keys) override {
        if (esc) return DRAGDROP_S_CANCEL;
        if (!(keys & MK_LBUTTON)) return DRAGDROP_S_DROP;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
};

static WNDPROC g_grip_old = nullptr;

static LRESULT CALLBACK grip_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    CWin* w = (CWin*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_LBUTTONDOWN: {
            if (!w) break;
            Download d;
            if (!w->app->engine.get(w->id, d)) break;
            std::wstring path = W2(d.final_path());
            if (!util::file_exists(d.final_path())) break;
            DragData* data = new DragData(path);
            DropSource* src = new DropSource();
            DWORD effect = 0;
            HRESULT hr = DoDragDrop(data, src, DROPEFFECT_COPY | DROPEFFECT_MOVE, &effect);
            src->Release();
            data->Release();
            (void)hr;
            if (effect == DROPEFFECT_MOVE && !util::file_exists(d.final_path())) {
                w->app->engine.update(w->id, [&](Download& x) { x.file_missing = true; });
            }
            return 0;
        }
        case WM_SETCURSOR: {
            SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            return TRUE;
        }
    }
    if (g_grip_old) return CallWindowProcW(g_grip_old, hwnd, msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK cw_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    CWin* w = (CWin*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            w = (CWin*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)w);
            w->hwnd = hwnd;
            App* app = w->app;
            Download d;
            app->engine.get(w->id, d);
            HWND icon = WCtl(hwnd, L"STATIC", L"", SS_ICON, 10, 11, 32, 32, 0);
            SHFILEINFOW sfi{};
            if (SHGetFileInfoW(W2(d.save_dir).c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON | SHGFI_OPENICON) && sfi.hIcon) {
                SendMessageW(icon, STM_SETICON, (WPARAM)sfi.hIcon, 0);
            }
            WCtl(hwnd, L"STATIC", W2(T("Download complete")), SS_LEFT, 51, 14, 390, 16, 0);
            std::string line = std::string(T("Downloaded ")) + util::fmt_bytes(d.size, 3) + " (" + util::fmt_count(d.size) + " Bytes)";
            WCtl(hwnd, L"STATIC", W2(line), SS_LEFT, 51, 30, 390, 16, 0);
            int y = 43;
            if (d.active_ms > 0) {
                std::string taken = std::string(T("Time taken: ")) + util::fmt_time_left((double)d.active_ms / 1000.0);
                if (d.avg_speed > 0.5) taken += std::string(", ") + T("average speed: ") + util::fmt_speed(d.avg_speed);
                WCtl(hwnd, L"STATIC", W2(taken), SS_LEFT | SS_PATHELLIPSIS, 51, y, 390, 16, 0);
            }
            WCtl(hwnd, L"STATIC", W2(T("Address")), SS_LEFT, 11, 66, 200, 16, 0);
            WCtl(hwnd, L"EDIT", W2(d.url), WS_BORDER | ES_READONLY | ES_AUTOHSCROLL, 11, 78, 434, 23, 910);
            WCtl(hwnd, L"STATIC", W2(T("The file saved as")), SS_LEFT, 11, 111, 200, 16, 0);
            WCtl(hwnd, L"EDIT", W2(d.final_path()), WS_BORDER | ES_READONLY | ES_AUTOHSCROLL, 11, 124, 434, 23, 911);
            WCtl(hwnd, WC_BUTTONW, W2(T("Open")).c_str(), BS_DEFPUSHBUTTON | WS_TABSTOP, 12, 157, 90, 23, 901);
            WCtl(hwnd, WC_BUTTONW, W2(T("Open with...")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, 115, 157, 90, 23, 902);
            WCtl(hwnd, WC_BUTTONW, W2(T("Open folder")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, 219, 157, 90, 23, 903);
            WCtl(hwnd, WC_BUTTONW, W2(T("Close")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, 354, 157, 90, 23, IDOK);
            w->dont = WCtl(hwnd, WC_BUTTONW, W2(T("Don't show this dialog again")).c_str(), BS_AUTOCHECKBOX | WS_TABSTOP, 24, 188, 180, 18, 900);
            WCtl(hwnd, WC_BUTTONW, W2(T("Snooze")).c_str(), BS_PUSHBUTTON | WS_TABSTOP, 210, 186, 80, 23, 904);
            w->grip = WCtl(hwnd, L"STATIC", L"", SS_OWNERDRAW | SS_NOTIFY, 414, 187, 27, 20, 909);
            SetWindowLongPtrW(w->grip, GWLP_USERDATA, (LONG_PTR)w);
            g_grip_old = (WNDPROC)SetWindowLongPtrW(w->grip, GWLP_WNDPROC, (LONG_PTR)grip_proc);
            EnumChildWindows(hwnd, [](HWND c, LPARAM) -> BOOL { SendMessageW(c, WM_SETFONT, (WPARAM)WFont(false), TRUE); return TRUE; }, 0);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            HWND c = (HWND)lp;
            wchar_t cls[32] = L"";
            GetClassNameW(c, cls, 32);
            if (_wcsicmp(cls, L"Edit") == 0) {
                SetBkColor(dc, GetSysColor(COLOR_BTNFACE));
                SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
                return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
            }
            break;
        }
        case WM_DRAWITEM: {
            DRAWITEMSTRUCT* di = (DRAWITEMSTRUCT*)lp;
            if (di->CtlID == 909) {
                HBRUSH bg = CreateSolidBrush(RGB(255, 255, 255));
                FillRect(di->hDC, &di->rcItem, bg);
                DeleteObject(bg);
                HPEN pen = CreatePen(PS_SOLID, 1, RGB(0x82, 0x87, 0x90));
                HGDIOBJ old = SelectObject(di->hDC, pen);
                HGDIOBJ oldb = SelectObject(di->hDC, GetStockObject(NULL_BRUSH));
                Rectangle(di->hDC, di->rcItem.left, di->rcItem.top, di->rcItem.right, di->rcItem.bottom);
                SelectObject(di->hDC, oldb);
                SelectObject(di->hDC, old);
                DeleteObject(pen);
                HBRUSH dot = CreateSolidBrush(RGB(0x40, 0x40, 0x40));
                int cx = (di->rcItem.left + di->rcItem.right) / 2, cy = (di->rcItem.top + di->rcItem.bottom) / 2;
                for (int i = -1; i <= 1; i++) {
                    RECT r{cx - 4 + i * 4, cy - 4, cx - 2 + i * 4, cy - 2};
                    FillRect(di->hDC, &r, dot);
                    RECT r2{cx - 4 + i * 4, cy + 2, cx - 2 + i * 4, cy + 4};
                    FillRect(di->hDC, &r2, dot);
                }
                DeleteObject(dot);
                return TRUE;
            }
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            App* app = w->app;
            Download d;
            bool ok = app->engine.get(w->id, d);
            auto finish = [&]() {
                if (SendMessageW(w->dont, BM_GETCHECK, 0, 0) == BST_CHECKED) { app->settings.show_complete_dialog = false; app->cmd_save(); }
                app->finish_complete_notice(w->id);
                DestroyWindow(hwnd);
            };
            if (id == 901 && ok) { util::open_file(d.final_path()); finish(); return 0; }
            if (id == 902 && ok) { util::open_with(d.final_path()); finish(); return 0; }
            if (id == 903 && ok) { util::open_folder(d.save_dir); finish(); return 0; }
            if (id == 904) {
                HMENU m = CreatePopupMenu();
                AppendMenuW(m, MF_STRING, 905, W2(T("For 30 minutes")).c_str());
                AppendMenuW(m, MF_STRING, 906, W2(T("For 1 hour")).c_str());
                AppendMenuW(m, MF_STRING, 907, W2(T("For 8 hours")).c_str());
                AppendMenuW(m, MF_STRING, 908, W2(T("Until Instant Download Manager restarts")).c_str());
                RECT br{};
                GetWindowRect(GetDlgItem(hwnd, 904), &br);
                SetForegroundWindow(hwnd);
                int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, br.left, br.bottom, 0, hwnd, nullptr);
                PostMessageW(hwnd, WM_NULL, 0, 0);
                DestroyMenu(m);
                if (cmd >= 905 && cmd <= 908) {
                    app->snooze_complete(cmd - 905);
                    finish();
                }
                return 0;
            }
            if (id == IDOK || id == IDCANCEL) { finish(); return 0; }
            return 0;
        }
        case WM_CLOSE: w->app->finish_complete_notice(w->id); DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            g_wins_hwnds.erase(std::remove(g_wins_hwnds.begin(), g_wins_hwnds.end(), hwnd), g_wins_hwnds.end());
            delete w;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------- registry ----------------

struct ChildEntry { HWND hwnd; int kind; uint64_t id; };
static std::vector<ChildEntry> g_entries;

static void reg_class(const wchar_t* cls, WNDPROC proc) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = proc;
    wc.hInstance = WI();
    wc.lpszClassName = cls;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassW(&wc);
}

static HWND make_win(const wchar_t* cls, const std::wstring& title, HWND owner, int cw, int ch, void* param, DWORD style, DWORD exstyle) {
    RECT rc{0, 0, cw, ch};
    AdjustWindowRectEx(&rc, style, FALSE, exstyle);
    int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
    int x, y;
    if (owner && IsWindowVisible(owner)) {
        RECT mr{};
        GetWindowRect(owner, &mr);
        x = mr.left + ((mr.right - mr.left) - ww) / 2;
        y = mr.top + ((mr.bottom - mr.top) - wh) / 2;
    } else {
        POINT pt{}; GetCursorPos(&pt);
        HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{}; mi.cbSize = sizeof(mi);
        RECT wa{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        if (mon && GetMonitorInfoW(mon, &mi)) wa = mi.rcWork;
        x = wa.left + ((wa.right - wa.left) - ww) / 2;
        y = wa.top + ((wa.bottom - wa.top) - wh) / 2;
    }
    HWND h = CreateWindowExW(exstyle, cls, title.c_str(), style | WS_VISIBLE, x, y, ww, wh, nullptr, nullptr, WI(), param);
    return h;
}

static bool classes_ready = false;

static void ensure_classes() {
    if (classes_ready) return;
    reg_class(L"IDMProgWnd", pw_proc);
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = progpage_proc;
        wc.hInstance = WI();
        wc.lpszClassName = L"IDMProgPage";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
    }
    {
        WNDCLASSW wc{};
        wc.lpfnWndProc = segbar_proc;
        wc.hInstance = WI();
        wc.lpszClassName = L"IDMSegBar";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassW(&wc);
    }
    reg_class(L"IDMCompleteWnd", cw_proc);
    classes_ready = true;
}

void render_child_windows(App& app) {
    ensure_classes();
    // prune closed / gone
    for (size_t i = 0; i < g_entries.size();) {
        ChildEntry& e = g_entries[i];
        bool found = false;
        if (e.kind == 0) {
            for (auto& p : app.progress_wins) if (p.id == e.id && p.open_win) found = true;
        } else {
            for (auto& n : app.complete_notices) if (n.id == e.id) found = true;
        }
        if (!found || !IsWindow(e.hwnd)) {
            if (IsWindow(e.hwnd)) DestroyWindow(e.hwnd);
            g_entries.erase(g_entries.begin() + i);
            continue;
        }
        i++;
    }
    // progress windows
    for (auto& pw : app.progress_wins) {
        if (!pw.open_win) continue;
        Download d;
        if (!app.engine.get(pw.id, d)) { pw.open_win = false; continue; }
        std::string title = app.progress_window_title(d, pw.id);
        bool exists = false;
        for (auto& e : g_entries) if (e.kind == 0 && e.id == pw.id) { exists = true; if (e.hwnd) SetWindowTextW(e.hwnd, W2(title).c_str()); }
        if (!exists) {
            PWnd* w = new PWnd();
            w->app = &app;
            w->id = pw.id;
            HWND h = make_win(L"IDMProgWnd", W2(title), app.hwnd, PWW, PWH, w,
                              WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, WS_EX_APPWINDOW);
            if (h) { restyle_borders(h); g_entries.push_back({h, 0, pw.id}); g_wins_hwnds.push_back(h); bring_to_front(h); }
            else delete w;
        }
    }
    for (auto& n : app.complete_notices) {
        bool exists = false;
        for (auto& e : g_entries) if (e.kind == 1 && e.id == n.id) exists = true;
        if (!exists) {
            Download d;
            if (!app.engine.get(n.id, d)) continue;
            CWin* w = new CWin();
            w->app = &app;
            w->id = n.id;
            HWND h = make_win(L"IDMCompleteWnd", W2(T("Download complete")), app.hwnd, 455, 215, w,
                              WS_POPUP | WS_CAPTION | WS_SYSMENU, WS_EX_DLGMODALFRAME);
            if (h) { restyle_borders(h); g_entries.push_back({h, 1, n.id}); g_wins_hwnds.push_back(h); bring_to_front(h); }
            else delete w;
        }
    }
    // erase progress_wins whose window was closed externally
    for (size_t i = 0; i < app.progress_wins.size();) {
        if (!app.progress_wins[i].open_win) { app.progress_wins.erase(app.progress_wins.begin() + i); continue; }
        i++;
    }
}

HWND find_child_hwnd(int kind, uint64_t id) {
    for (auto& e : g_entries) if (e.kind == kind && e.id == id) return e.hwnd;
    return nullptr;
}

void destroy_child_windows() {
    for (auto& e : g_entries) if (IsWindow(e.hwnd)) DestroyWindow(e.hwnd);
    g_entries.clear();
    g_wins_hwnds.clear();
}

} // namespace native_ui
