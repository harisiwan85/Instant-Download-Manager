#include "native_ui.h"
#include "app.h"
#include "engine.h"
#include "model.h"
#include "i18n.h"
#include "theme.h"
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


// ---------------- shared helpers ----------------

static std::wstring NW(const char* s) { return util::wide(s ? s : ""); }
static std::wstring NW(const std::string& s) { return util::wide(s); }
static HINSTANCE NInst() { return GetModuleHandleW(nullptr); }

static HFONT NFont() {
    static HFONT f = nullptr;
    if (!f) {
        HDC dc = GetDC(nullptr);
        int h = -MulDiv(9, GetDeviceCaps(dc, LOGPIXELSY), 72);
        ReleaseDC(nullptr, dc);
        f = CreateFontW(h, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    }
    return f;
}

static HWND NC(HWND parent, const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id, NInst(), nullptr);
    if (c) SendMessageW(c, WM_SETFONT, (WPARAM)NFont(), TRUE);
    return c;
}
static HWND NStatic(HWND p, const std::string& t, int x, int y, int w, int h, int id = 0) { return NC(p, L"STATIC", NW(t), SS_LEFT, x, y, w, h, id); }
static HWND NButton(HWND p, const std::string& t, int x, int y, int w, int h, int id, bool def = false) { return NC(p, WC_BUTTONW, NW(t), def ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON, x, y, w, h, id); }
static HWND NCheck(HWND p, const std::string& t, int x, int y, int w, int id, bool v) { HWND h = NC(p, WC_BUTTONW, NW(t), BS_AUTOCHECKBOX, x, y, w, 24, id); SendMessageW(h, BM_SETCHECK, v ? BST_CHECKED : BST_UNCHECKED, 0); return h; }
static HWND NEdit(HWND p, const std::string& t, int x, int y, int w, int id, DWORD extra = 0, int h = 24) { return NC(p, L"EDIT", NW(t), WS_BORDER | ES_AUTOHSCROLL | extra, x, y, w, h, id); }
static HWND NCombo(HWND p, const std::vector<std::string>& items, int sel, int x, int y, int w, int id) {
    HWND c = NC(p, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_BORDER, x, y, w, 200, id);
    for (auto& it : items) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)NW(it).c_str());
    SendMessageW(c, CB_SETCURSEL, sel < 0 ? 0 : sel, 0);
    return c;
}
static std::string NText(HWND h) {
    if (!h) return "";
    int n = GetWindowTextLengthW(h);
    std::wstring w(n + 1, L'\0');
    GetWindowTextW(h, &w[0], n + 1);
    w.resize(n);
    return util::utf8(w);
}
static void NSetText(HWND h, const std::string& s) { if (h) SetWindowTextW(h, NW(s).c_str()); }
static bool NChecked(HWND h) { return h && SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED; }
static int NComboSel(HWND h) { return h ? (int)SendMessageW(h, CB_GETCURSEL, 0, 0) : -1; }

static void NCenter(HWND dlg, HWND owner, int w, int h) {
    RECT mr{};
    if (owner) GetWindowRect(owner, &mr);
    else { mr.right = GetSystemMetrics(SM_CXSCREEN); mr.bottom = GetSystemMetrics(SM_CYSCREEN); }
    int x = mr.left + ((mr.right - mr.left) - w) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    SetWindowPos(dlg, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static LRESULT CALLBACK NDlgBase(HWND, UINT, WPARAM, LPARAM);

static HWND CreateNDlg(const wchar_t* cls, const wchar_t* title, HWND owner, int cw, int ch, WNDPROC proc, void* param, DWORD extra_ex = 0) {
    static std::vector<std::wstring> regs;
    if (std::find(regs.begin(), regs.end(), std::wstring(cls)) == regs.end()) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = proc;
        wc.hInstance = NInst();
        wc.lpszClassName = cls;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        RegisterClassW(&wc);
        regs.push_back(cls);
    }
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    DWORD ex = WS_EX_DLGMODALFRAME | extra_ex;
    RECT rc{0, 0, cw, ch};
    AdjustWindowRectEx(&rc, style, FALSE, ex);
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    RECT mr{};
    if (owner) GetWindowRect(owner, &mr);
    else { mr.right = GetSystemMetrics(SM_CXSCREEN); mr.bottom = GetSystemMetrics(SM_CYSCREEN); }
    int x = mr.left + ((mr.right - mr.left) - w) / 2;
    int y = mr.top + ((mr.bottom - mr.top) - h) / 2;
    mark_owner_visibility(owner);
    HWND hwnd = CreateWindowExW(ex, cls, title, style, x, y, w, h, owner, nullptr, NInst(), param);
    if (!hwnd) return nullptr;
    HICON app_ic = LoadIconW(NInst(), MAKEINTRESOURCEW(101));
    if (app_ic) {
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)app_ic);
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)app_ic);
    }
    if (owner) EnableWindow(owner, FALSE);
    bring_to_front(hwnd);
    if (extra_ex & WS_EX_TOPMOST) SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (NFont()) {
        EnumChildWindows(hwnd, [](HWND c, LPARAM) -> BOOL { SendMessageW(c, WM_SETFONT, (WPARAM)NFont(), TRUE); return TRUE; }, 0);
    }
    restyle_borders(hwnd);
    return hwnd;
}

// ======================= Properties =======================

static void fi_set_icon(HWND icon, const std::string& name);

static HFONT NFontBold() {
    static HFONT f = nullptr;
    if (!f) {
        HDC dc = GetDC(nullptr);
        int h = -MulDiv(9, GetDeviceCaps(dc, LOGPIXELSY), 72);
        ReleaseDC(nullptr, dc);
        f = CreateFontW(h, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    }
    return f;
}

static std::string prop_type_name(const std::string& name) {
    std::string ext = util::path_ext(name);
    std::string probe = ext.empty() ? "file" : ("file." + ext);
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(NW(probe).c_str(), FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi), SHGFI_TYPENAME | SHGFI_USEFILEATTRIBUTES) && sfi.szTypeName[0]) {
        return util::utf8(sfi.szTypeName);
    }
    if (ext.empty()) return T("File");
    return util::upper(ext) + " " + T("File");
}

static std::string prop_taken(uint64_t ms) {
    uint64_t s = ms / 1000;
    char buf[64];
    if (s < 60) snprintf(buf, sizeof(buf), "%llu sec", (unsigned long long)s);
    else if (s < 3600) snprintf(buf, sizeof(buf), "%llu min %llu sec", (unsigned long long)(s / 60), (unsigned long long)(s % 60));
    else snprintf(buf, sizeof(buf), "%llu hr %llu min", (unsigned long long)(s / 3600), (unsigned long long)((s % 3600) / 60));
    return buf;
}

static void prop_set_server_icon(HWND icon, bool local) {
    if (!icon) return;
    SHSTOCKICONINFO sii{};
    sii.cbSize = sizeof(sii);
    if (SUCCEEDED(SHGetStockIconInfo(local ? SIID_DESKTOPPC : SIID_INTERNET, SHGSI_ICON | SHGSI_SMALLICON, &sii)) && sii.hIcon) {
        HICON old = (HICON)SendMessageW(icon, STM_GETICON, 0, 0);
        SendMessageW(icon, STM_SETICON, (WPARAM)sii.hIcon, 0);
        if (old) DestroyIcon(old);
    }
}

struct PropState {
    App* app = nullptr;
    HWND hwnd = nullptr;
    uint64_t id = 0;
    HWND icon = nullptr, name = nullptr, type = nullptr, status = nullptr, size = nullptr;
    HWND server_icon = nullptr, server = nullptr;
    HWND save_to = nullptr, move_btn = nullptr, address = nullptr, desc = nullptr, page = nullptr;
    HWND referer = nullptr, login = nullptr, password = nullptr;
    HWND taken = nullptr, avg = nullptr, open_btn = nullptr;
    std::string moved_dir;
    std::string last_status, last_size, last_server, last_taken, last_avg, last_page;
    bool syncing = false;
};
static PropState* g_prop = nullptr;

static bool prop_addr_editable(const Download& d) {
    return d.status != (int)DStatus::Complete && !d.is_active() && !d.is_torrent;
}
static bool prop_fields_editable(const Download& d) {
    return d.status != (int)DStatus::Complete && !d.is_active();
}

static void prop_refresh(PropState* st) {
    App* app = st->app;
    const Download* d = app->find_item(st->id);
    if (!d) return;
    std::string status = Model::status_text(*d);
    if (status != st->last_status) { st->last_status = status; NSetText(st->status, status); }
    std::string size = d->size > 0 ? util::fmt_bytes(d->size, 2) + " (" + std::to_string((unsigned long long)d->size) + " Bytes)" : T("Unknown");
    if (size != st->last_size) { st->last_size = size; NSetText(st->size, size); }
    std::string host = util::url_host(d->url);
    std::string lh = util::lower(host);
    bool local = lh == "localhost" || lh == "127.0.0.1" || lh == "::1";
    std::string server = local ? std::string("this computer \xE2\x80\xA2 about 1 ms (near)") : (host.empty() ? T("Unknown") : host);
    if (server != st->last_server) { st->last_server = server; NSetText(st->server, server); prop_set_server_icon(st->server_icon, local); }
    std::string page = d->referer.empty() ? T("Unknown") : d->referer;
    if (page != st->last_page) { st->last_page = page; NSetText(st->page, page); }
    bool complete = d->status == (int)DStatus::Complete;
    std::string taken = complete && d->active_ms > 0 ? std::string(T("Time taken")) + "  " + prop_taken(d->active_ms) : "";
    if (taken != st->last_taken) { st->last_taken = taken; NSetText(st->taken, taken); }
    double rate = d->avg_speed;
    if (complete && d->active_ms > 0 && d->size > 0) rate = (double)d->size / ((double)d->active_ms / 1000.0);
    std::string avg = complete && rate > 0.5 ? std::string(T("Average speed")) + "  " + util::fmt_speed(rate) : "";
    if (avg != st->last_avg) { st->last_avg = avg; NSetText(st->avg, avg); }
    EnableWindow(st->open_btn, complete);
}

static LRESULT CALLBACK prop_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    PropState* st = (PropState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (PropState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            const Download* d = app->find_item(st->id);
            if (d) {
                const int W = 477;
                auto sep = [&](int y) { NC(hwnd, L"STATIC", L"", SS_ETCHEDHORZ, 11, y, W - 22, 2, 0); };
                auto label = [&](const char* text, int x, int y, int w, DWORD align = SS_LEFT) {
                    return NC(hwnd, L"STATIC", NW(T(text)), align, x, y, w, 16, 0);
                };
                st->icon = NC(hwnd, L"STATIC", L"", SS_ICON, 11, 11, 32, 32, 0);
                fi_set_icon(st->icon, d->file_name);
                st->name = NC(hwnd, L"STATIC", NW(d->file_name), SS_LEFT | SS_PATHELLIPSIS, 87, 19, W - 98, 20, 0);
                SendMessageW(st->name, WM_SETFONT, (WPARAM)NFontBold(), TRUE);
                sep(50);
                label("Type:", 11, 64, 70);
                NStatic(hwnd, prop_type_name(d->file_name), 87, 64, W - 98, 16, 0);
                label("Status:", 11, 84, 70);
                st->status = NStatic(hwnd, "", 87, 84, W - 98, 16, 0);
                label("Size:", 11, 104, 70);
                st->size = NStatic(hwnd, "", 87, 104, W - 98, 16, 0);
                label("Server:", 11, 124, 70);
                st->server_icon = NC(hwnd, L"STATIC", L"", SS_ICON, 87, 122, 16, 16, 0);
                st->server = NStatic(hwnd, "", 107, 124, W - 118, 16, 0);
                label("Save To:", 11, 150, 70);
                st->save_to = NEdit(hwnd, d->save_dir, 87, 144, W - 94 - 87, 0);
                st->move_btn = NButton(hwnd, T("Move"), W - 84, 145, 73, 22, 305);
                label("Address:", 11, 181, 70);
                st->address = NEdit(hwnd, d->url, 87, 175, W - 97, 0);
                label("Description:", 11, 212, 70);
                st->desc = NEdit(hwnd, d->description, 87, 206, W - 97, 0);
                sep(236);
                label("The web page from which this file was obtained:", 11, 246, W - 22);
                st->page = NStatic(hwnd, "", 11, 266, W - 22, 16, 0);
                sep(286);
                label("Referer:", 11, 300, 70);
                st->referer = NEdit(hwnd, d->referer, 87, 294, W - 97, 0);
                label("Login", 11, 330, 99, SS_RIGHT);
                st->login = NEdit(hwnd, d->login, 120, 324, 189, 0, 0, 22);
                label("Password", 11, 358, 99, SS_RIGHT);
                st->password = NEdit(hwnd, d->password, 120, 352, 189, 0, ES_PASSWORD, 22);
                sep(380);
                st->taken = NStatic(hwnd, "", 11, 388, W - 22, 16, 0);
                st->avg = NStatic(hwnd, "", 11, 406, W - 22, 16, 0);
                NButton(hwnd, T("Open folder"), 11, 428, 96, 26, 302);
                NButton(hwnd, T("Copy URL"), 113, 428, 84, 26, 303);
                st->open_btn = NButton(hwnd, T("Open"), W - 84 - 8 - 84, 428, 84, 26, 304);
                NButton(hwnd, T("OK"), W - 84, 428, 84, 26, IDOK, true);
                bool addr_ed = prop_addr_editable(*d);
                bool fld_ed = prop_fields_editable(*d);
                EnableWindow(st->address, addr_ed);
                EnableWindow(st->referer, fld_ed);
                EnableWindow(st->login, fld_ed);
                EnableWindow(st->password, fld_ed);
                EnableWindow(st->move_btn, !d->is_active());
                prop_refresh(st);
                SetTimer(hwnd, 1, 250, nullptr);
            }
            return 0;
        }
        case WM_TIMER: prop_refresh(st); return 0;
        case WM_COMMAND: {
            int id = LOWORD(wp);
            App* app = st->app;
            const Download* d = app->find_item(st->id);
            if (id == IDOK) {
                if (d) {
                    std::string desc = NText(st->desc);
                    std::string referer = util::trim(NText(st->referer));
                    std::string login = NText(st->login);
                    std::string password = NText(st->password);
                    std::string addr = util::trim(NText(st->address));
                    std::string moved = st->moved_dir;
                    bool addr_ed = prop_addr_editable(*d);
                    bool fld_ed = prop_fields_editable(*d);
                    std::string old_url = d->url;
                    std::string old_dir = d->save_dir;
                    std::string fname = d->file_name;
                    bool complete = d->status == (int)DStatus::Complete;
                    bool moved_ok = false;
                    if (!moved.empty() && moved != old_dir) {
                        if (complete) {
                            std::string from = util::path_join(old_dir, fname);
                            std::string to = util::path_join(moved, fname);
                            if (util::file_exists(from)) moved_ok = util::move_replace(from, to);
                            else moved_ok = true;
                        } else {
                            std::string from_part = util::path_join(old_dir, fname + ".idm");
                            std::string to_part = util::path_join(moved, fname + ".idm");
                            if (util::file_exists(from_part)) util::move_replace(from_part, to_part);
                            moved_ok = true;
                        }
                    }
                    app->engine.update(st->id, [&](Download& x) {
                        x.description = desc;
                        if (fld_ed) {
                            x.referer = referer;
                            x.login = login;
                            x.password = password;
                        }
                        if (addr_ed && !addr.empty() && addr != old_url) {
                            x.url = addr;
                            x.final_url = addr;
                            x.segments.clear();
                            x.size = 0;
                            x.downloaded_snapshot = 0;
                            if (x.status == (int)DStatus::Error) x.status = (int)DStatus::Queued;
                        }
                        if (moved_ok) x.save_dir = moved;
                    });
                    app->engine.save_now();
                }
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            if (id == 305 && d) {
                std::string start = st->moved_dir.empty() ? d->save_dir : st->moved_dir;
                std::string picked = util::browse_folder(hwnd, start);
                if (!picked.empty()) {
                    st->moved_dir = picked;
                    NSetText(st->save_to, util::path_join(picked, d->file_name));
                }
                return 0;
            }
            if (id == 301 && d) { DestroyWindow(hwnd); util::open_file(d->final_path()); return 0; }
            if (id == 302 && d) {
                if (st->moved_dir.empty()) app->reveal_download(*d);
                else {
                    std::string p = util::path_join(st->moved_dir, d->file_name);
                    if (util::file_exists(p)) util::reveal_in_explorer(p);
                    else util::open_folder(st->moved_dir);
                }
                return 0;
            }
            if (id == 303 && d) { util::clipboard_set(d->url); return 0; }
            if (id == 304 && d) { if (d->status == (int)DStatus::Complete) util::open_file(d->final_path()); return 0; }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            KillTimer(hwnd, 1);
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            if (g_prop == st) g_prop = nullptr;
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_properties(App& app, uint64_t id) {
    if (g_prop && IsWindow(g_prop->hwnd)) {
        if (g_prop->id == id) { SetForegroundWindow(g_prop->hwnd); return; }
        DestroyWindow(g_prop->hwnd);
    }
    PropState* st = new PropState();
    st->app = &app;
    st->id = id;
    g_prop = st;
    HWND h = CreateNDlg(L"IDMPropDlg", NW(T("File Properties")).c_str(), app.hwnd, 477, 466, prop_proc, st);
    if (!h) { g_prop = nullptr; delete st; }
}

// ======================= Find file =======================

struct FindState {
    App* app = nullptr;
    HWND hwnd = nullptr;
    HWND edit = nullptr, name = nullptr, desc = nullptr, site = nullptr, mcase = nullptr, whole = nullptr;
};
static FindState* g_find = nullptr;

static void find_apply(FindState* st) {
    App* app = st->app;
    app->find_query = util::trim(NText(st->edit));
    app->find_name = NChecked(st->name);
    app->find_desc = NChecked(st->desc);
    app->find_site = NChecked(st->site);
    app->find_case = NChecked(st->mcase);
    app->find_whole = NChecked(st->whole);
    if (!app->find_query.empty()) {
        auto rows = app->visible_items();
        if (!rows.empty()) {
            app->selection.clear();
            app->selection.push_back(rows[0]->id);
            app->focused_id = rows[0]->id;
            app->scroll_target_y = 0;
        }
    }
}

static LRESULT CALLBACK find_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    FindState* st = (FindState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (FindState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            NStatic(hwnd, T("Find:"), 14, 14, 200, 16, 0);
            st->edit = NEdit(hwnd, app->find_query, 14, 36, 392, 401);
            st->name = NCheck(hwnd, T("File name or part of the name"), 14, 72, 380, 402, app->find_name);
            st->desc = NCheck(hwnd, T("Description or part of the description"), 14, 100, 380, 403, app->find_desc);
            st->site = NCheck(hwnd, T("Site name/Download link/Parent web page/Referer"), 14, 128, 380, 404, app->find_site);
            NC(hwnd, L"STATIC", L"", SS_ETCHEDHORZ, 14, 160, 392, 2, 0);
            st->mcase = NCheck(hwnd, T("Match case"), 28, 180, 200, 405, app->find_case);
            st->whole = NCheck(hwnd, T("Match whole string only"), 28, 208, 260, 406, app->find_whole);
            NButton(hwnd, T("Find"), 90, 250, 88, 28, IDOK, true);
            NButton(hwnd, T("Cancel"), 240, 250, 88, 28, IDCANCEL);
            SetFocus(st->edit);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDOK) {
                find_apply(st);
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
            if (g_find == st) g_find = nullptr;
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_find(App& app) {
    if (g_find && IsWindow(g_find->hwnd)) { SetForegroundWindow(g_find->hwnd); SetFocus(g_find->edit); return; }
    FindState* st = new FindState();
    st->app = &app;
    g_find = st;
    HWND h = CreateNDlg(L"IDMFindDlg", NW(T("Find file")).c_str(), app.hwnd, 420, 292, find_proc, st);
    if (!h) { g_find = nullptr; delete st; }
}

// ======================= File Info =======================

struct FiState {
    App* app = nullptr;
    HWND hwnd = nullptr;
    HWND url = nullptr, cat = nullptr, cat_add = nullptr, dir = nullptr, browse = nullptr, name = nullptr;
    HWND remember = nullptr, folder = nullptr, desc = nullptr, server = nullptr;
    HWND icon = nullptr, size = nullptr, free = nullptr, preview = nullptr;
    HWND later = nullptr, start = nullptr, cancel = nullptr;
    int last_state = -1;
    std::string cat_sig;
    std::string probed_url;
    std::string icon_name;
    std::string last_url, last_name, last_dir, last_desc, last_cat;
    bool syncing = false;
};
static FiState* g_fi = nullptr;

static std::vector<std::string> fi_categories(const Settings& s) {
    std::vector<std::string> out = {"General", "Compressed", "Documents", "Music", "Programs", "Video"};
    for (auto& kv : s.file_types) {
        if (std::find(out.begin(), out.end(), kv.first) == out.end()) out.push_back(kv.first);
    }
    return out;
}

static uint64_t fi_free_space(const std::string& dir) {
    std::string d = dir;
    for (int i = 0; i < 32 && !d.empty(); i++) {
        if (util::dir_exists(d)) {
            ULARGE_INTEGER avail{}, total{}, freeb{};
            if (GetDiskFreeSpaceExW(NW(d).c_str(), &avail, &total, &freeb)) return (uint64_t)avail.QuadPart;
            return 0;
        }
        std::string up = util::path_dirname(d);
        if (up == d) break;
        d = up;
    }
    return 0;
}

static void fi_set_icon(HWND icon, const std::string& name) {
    if (!icon) return;
    std::string ext = util::path_ext(name);
    std::string probe = ext.empty() ? "file" : ("file." + ext);
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(NW(probe).c_str(), FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON | SHGFI_USEFILEATTRIBUTES) && sfi.hIcon) {
        HICON old = (HICON)SendMessageW(icon, STM_GETICON, 0, 0);
        SendMessageW(icon, STM_SETICON, (WPARAM)sfi.hIcon, 0);
        if (old) DestroyIcon(old);
    }
}

static void fi_fill_categories(FiState* st) {
    App* app = st->app;
    auto cats = fi_categories(app->settings);
    st->syncing = true;
    SendMessageW(st->cat, CB_RESETCONTENT, 0, 0);
    int sel = 0;
    for (int i = 0; i < (int)cats.size(); i++) {
        SendMessageW(st->cat, CB_ADDSTRING, 0, (LPARAM)NW(T(cats[i].c_str())).c_str());
        if (cats[i] == app->fi.category) sel = i;
    }
    SendMessageW(st->cat, CB_SETCURSEL, sel, 0);
    st->syncing = false;
    st->cat_sig.clear();
    for (auto& c : cats) st->cat_sig += c + "|";
}

static void fi_update_remember_caption(FiState* st) {
    App* app = st->app;
    std::string cap = T("Remember this path for \"{category}\" category");
    std::string cat = T(app->fi.category.c_str());
    size_t pos = cap.find("{category}");
    if (pos != std::string::npos) cap.replace(pos, 10, cat);
    NSetText(st->remember, cap);
    NSetText(st->folder, Model::category_dir(app->settings, app->fi.category));
}

static void fi_refresh(FiState* st) {
    App* app = st->app;
    if (app->fi_probing && app->fi_probe_done.load()) {
        std::lock_guard<std::mutex> lk(app->fi_mutex);
        app->fi_probing = false;
        if (!app->fi_probe.ok) {
            app->fi_error = app->fi_probe.error.empty() ? T("Could not connect to the server") : app->fi_probe.error;
        } else {
            if (!app->fi_name_typed && !app->fi_name_suggested && !app->fi_probe.file_name.empty()) app->fi.file_name = app->fi_probe.file_name;
            app->fi.size = app->fi_probe.size;
            app->fi.resumable = app->fi_probe.resumable;
            app->fi.final_url = app->fi_probe.final_url;
            if (!app->fi_cat_edited) app->fi.category = Model::category_for_file(app->settings, app->fi.file_name);
            if (!app->fi_dir_edited) app->fi.save_dir = Model::category_dir(app->settings, app->fi.category);
            app->fi_error.clear();
        }
    }
    std::string sig;
    for (auto& c : fi_categories(app->settings)) sig += c + "|";
    if (sig != st->cat_sig) fi_fill_categories(st);
    if (app->fi.category != st->last_cat) {
        st->last_cat = app->fi.category;
        auto cats = fi_categories(app->settings);
        int sel = 0;
        for (int i = 0; i < (int)cats.size(); i++) if (cats[i] == app->fi.category) sel = i;
        st->syncing = true;
        SendMessageW(st->cat, CB_SETCURSEL, sel, 0);
        st->syncing = false;
    }
    if (st->icon_name != app->fi.file_name) {
        st->icon_name = app->fi.file_name;
        fi_set_icon(st->icon, app->fi.file_name);
    }
    st->syncing = true;
    if (app->fi.url != st->last_url) { st->last_url = app->fi.url; NSetText(st->url, app->fi.url); }
    if (app->fi.file_name != st->last_name) { st->last_name = app->fi.file_name; NSetText(st->name, app->fi.file_name); }
    if (app->fi.save_dir != st->last_dir) { st->last_dir = app->fi.save_dir; NSetText(st->dir, app->fi.save_dir); }
    if (app->fi.description != st->last_desc) { st->last_desc = app->fi.description; NSetText(st->desc, app->fi.description); }
    st->syncing = false;
    fi_update_remember_caption(st);
    // Right column
    if (app->fi_probing) {
        NSetText(st->size, "...");
        NSetText(st->server, "...");
    } else if (!app->fi_error.empty()) {
        NSetText(st->size, T("Error"));
        NSetText(st->server, app->fi_error);
    } else {
        NSetText(st->size, app->fi.size > 0 ? util::fmt_bytes(app->fi.size, 2) : T("unknown"));
        NSetText(st->server, util::url_host(app->fi.url));
    }
    uint64_t freeb = fi_free_space(app->fi.save_dir);
    if (freeb > 0) {
        std::string line = T("Free: {size}");
        size_t pos = line.find("{size}");
        if (pos != std::string::npos) line.replace(pos, 6, util::fmt_bytes(freeb, 2));
        NSetText(st->free, line);
    } else {
        NSetText(st->free, "");
    }
    bool can_start = !app->fi_probing && app->fi_error.empty() && !util::trim(app->fi.file_name).empty() && util::is_http_url(app->fi.url);
    EnableWindow(st->start, can_start);
    EnableWindow(st->later, can_start);
}

static LRESULT CALLBACK fi_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    FiState* st = (FiState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (FiState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            st->syncing = true;
            App* app = st->app;
            auto label = [&](const char* text, int y) {
                HWND h = NC(hwnd, L"STATIC", NW(T(text)), SS_RIGHT, 8, y, 80, 16, 0);
                return h;
            };
            label("URL", 9);
            st->url = NEdit(hwnd, app->fi.url, 96, 5, 366, 210);
            label("Category", 40);
            st->cat = NCombo(hwnd, {}, 0, 96, 36, 174, 211);
            st->cat_add = NButton(hwnd, "+", 276, 35, 22, 23, 212);
            label("Save to", 67);
            st->dir = NC(hwnd, WC_COMBOBOXW, NW(app->fi.save_dir), CBS_DROPDOWN | WS_VSCROLL | WS_BORDER, 96, 63, 335, 200, 213);
            SendMessageW(st->dir, WM_SETFONT, (WPARAM)NFont(), TRUE);
            {
                std::vector<std::string> dirs;
                auto add = [&](const std::string& d) { if (!d.empty() && std::find(dirs.begin(), dirs.end(), d) == dirs.end()) dirs.push_back(d); };
                add(app->fi.save_dir);
                for (auto& d : app->recent_dirs) add(d);
                for (auto& kv : app->settings.category_dirs) add(kv.second);
                for (auto& d : dirs) SendMessageW(st->dir, CB_ADDSTRING, 0, (LPARAM)NW(d).c_str());
                SetWindowTextW(st->dir, NW(app->fi.save_dir).c_str());
            }
            st->browse = NButton(hwnd, "...", 439, 64, 22, 23, 214);
            label("File name", 94);
            st->name = NEdit(hwnd, app->fi.file_name, 96, 90, 366, 215);
            NC(hwnd, L"STATIC", L"", BS_GROUPBOX, 96, 124, 366, 45, 0);
            st->remember = NC(hwnd, WC_BUTTONW, L"", BS_AUTOCHECKBOX, 104, 117, 350, 18, 216);
            SendMessageW(st->remember, BM_SETCHECK, app->fi_remember ? BST_CHECKED : BST_UNCHECKED, 0);
            st->folder = NC(hwnd, L"EDIT", L"", WS_BORDER | ES_READONLY | ES_AUTOHSCROLL, 104, 139, 348, 23, 217);
            EnableWindow(st->folder, FALSE);
            label("Description", 179);
            st->desc = NEdit(hwnd, app->fi.description, 96, 175, 366, 218);
            label("Server", 214);
            st->server = NStatic(hwnd, "", 96, 214, 366, 16, 219);
            st->icon = NC(hwnd, L"STATIC", L"", SS_ICON, 500, 45, 32, 32, 220);
            st->size = NC(hwnd, L"STATIC", L"", SS_CENTER, 470, 95, 92, 16, 221);
            st->free = NC(hwnd, L"STATIC", L"", SS_CENTER, 470, 110, 92, 16, 222);
            st->preview = NButton(hwnd, T("Preview"), 480, 128, 73, 23, 223);
            EnableWindow(st->preview, FALSE);
            st->later = NButton(hwnd, T("Download Later"), 97, 233, 109, 23, 205);
            st->start = NButton(hwnd, T("Start Download"), 225, 233, 109, 23, IDOK, true);
            st->cancel = NButton(hwnd, T("Cancel"), 352, 233, 109, 23, IDCANCEL);
            st->probed_url = app->fi.url;
            st->icon_name = app->fi.file_name;
            st->last_url = app->fi.url;
            st->last_name = app->fi.file_name;
            st->last_dir = app->fi.save_dir;
            st->last_desc = app->fi.description;
            st->last_cat = app->fi.category;
            fi_set_icon(st->icon, app->fi.file_name);
            fi_fill_categories(st);
            st->syncing = false;
            fi_refresh(st);
            SetTimer(hwnd, 1, 120, nullptr);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            HWND c = (HWND)lp;
            if (st && c == st->server && !st->app->fi_error.empty() && !st->app->fi_probing) {
                SetTextColor(dc, RGB(200, 30, 30));
                SetBkMode(dc, TRANSPARENT);
                return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
            }
            if (st && c == st->free) {
                uint64_t freeb = fi_free_space(st->app->fi.save_dir);
                if (freeb > 0 && st->app->fi.size > freeb) {
                    SetTextColor(dc, RGB(200, 30, 30));
                    SetBkMode(dc, TRANSPARENT);
                    return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
                }
            }
            break;
        }
        case WM_TIMER: fi_refresh(st); return 0;
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            App* app = st->app;
            if (st->syncing) return 0;
            if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            if (id == 210 && code == EN_CHANGE) {
                app->fi.url = util::trim(NText(st->url));
                st->last_url = app->fi.url;
                return 0;
            }
            if (id == 210 && code == EN_KILLFOCUS) {
                std::string u = util::trim(NText(st->url));
                if (u != st->probed_url && util::is_http_url(u)) {
                    st->probed_url = u;
                    app->fi.url = u;
                    app->cmd_fi_reprobe();
                }
                return 0;
            }
            if (id == 212) { app->cmd_new_category(); return 0; }
            if (id == 211 && code == CBN_SELCHANGE) {
                auto cats = fi_categories(app->settings);
                int sel = NComboSel(st->cat);
                if (sel >= 0 && sel < (int)cats.size()) {
                    app->fi.category = cats[sel];
                    st->last_cat = app->fi.category;
                    app->fi_cat_edited = true;
                    if (!app->fi_dir_edited) {
                        app->fi.save_dir = Model::category_dir(app->settings, app->fi.category);
                        st->last_dir = app->fi.save_dir;
                        st->syncing = true;
                        NSetText(st->dir, app->fi.save_dir);
                        st->syncing = false;
                    }
                    fi_update_remember_caption(st);
                }
                return 0;
            }
            if (id == 213 && (code == CBN_EDITCHANGE || code == CBN_SELCHANGE)) {
                app->fi.save_dir = util::trim(NText(st->dir));
                st->last_dir = app->fi.save_dir;
                app->fi_dir_edited = true;
                return 0;
            }
            if (id == 214) {
                std::string full = util::path_join(app->fi.save_dir, app->fi.file_name);
                std::string picked = util::browse_save_file(hwnd, T("Save As"), L"All files (*.*)\0*.*\0", full);
                if (!picked.empty()) {
                    app->fi.save_dir = util::path_dirname(picked);
                    app->fi.file_name = util::path_basename(picked);
                    app->fi_dir_edited = true;
                    app->fi_name_typed = true;
                    st->last_dir = app->fi.save_dir;
                    st->last_name = app->fi.file_name;
                    st->syncing = true;
                    NSetText(st->dir, app->fi.save_dir);
                    NSetText(st->name, app->fi.file_name);
                    st->syncing = false;
                    st->icon_name = app->fi.file_name;
                    fi_set_icon(st->icon, app->fi.file_name);
                }
                return 0;
            }
            if (id == 215 && code == EN_CHANGE) {
                app->fi.file_name = NText(st->name);
                st->last_name = app->fi.file_name;
                app->fi_name_typed = true;
                return 0;
            }
            if (id == 216 && code == BN_CLICKED) {
                app->fi_remember = NChecked(st->remember);
                return 0;
            }
            if (id == 218 && code == EN_CHANGE) {
                app->fi.description = NText(st->desc);
                st->last_desc = app->fi.description;
                return 0;
            }
            if (id == IDOK || id == 205) {
                app->fi.url = util::trim(NText(st->url));
                app->fi.file_name = util::trim(NText(st->name));
                app->fi.save_dir = util::trim(NText(st->dir));
                app->fi.description = NText(st->desc);
                app->fi_remember = NChecked(st->remember);
                if (app->fi.file_name.empty()) return 0;
                DestroyWindow(hwnd);
                app->cmd_file_info_ok(id == IDOK);
                return 0;
            }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            KillTimer(hwnd, 1);
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            if (g_fi == st) g_fi = nullptr;
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_file_info(App& app) {
    if (g_fi && IsWindow(g_fi->hwnd)) { DestroyWindow(g_fi->hwnd); }
    FiState* st = new FiState();
    st->app = &app;
    g_fi = st;
    HWND h = CreateNDlg(L"IDMFiDlg", NW(T("Download File Info")).c_str(), app.hwnd, 570, 261, fi_proc, st, WS_EX_APPWINDOW | WS_EX_TOPMOST);
    if (!h) { g_fi = nullptr; delete st; }
}

// ======================= Columns =======================

struct ColState { App* app = nullptr; HWND hwnd = nullptr; };

static LRESULT CALLBACK col_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ColState* st = (ColState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (ColState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            int y = 16;
            for (int k = 0; k < 17; k++) {
                int i = Model::kColumnOrder[k];
                NCheck(hwnd, Model::column_title(i).c_str(), 20, y, 340, 200 + k, app->settings.col_visible[i]);
                y += 26;
            }
            NButton(hwnd, T("Reset to defaults"), 20, 470, 150, 28, 250);
            NButton(hwnd, T("Close"), 280, 470, 90, 28, IDOK, true);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDOK || id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            if (id >= 200 && id < 217) {
                int k = id - 200;
                int i = Model::kColumnOrder[k];
                st->app->settings.col_visible[i] = NChecked(GetDlgItem(hwnd, id));
                st->app->cmd_save();
                return 0;
            }
            if (id == 250) {
                for (int i = 0; i < 17; i++) {
                    st->app->settings.col_visible[i] = Model::kDefaultVisible[i] != 0;
                    st->app->settings.col_width[i] = Model::kDefaultWidths[i];
                }
                for (int k = 0; k < 17; k++) {
                    int i = Model::kColumnOrder[k];
                    SendMessageW(GetDlgItem(hwnd, 200 + k), BM_SETCHECK, st->app->settings.col_visible[i] ? BST_CHECKED : BST_UNCHECKED, 0);
                }
                st->app->cmd_save();
                return 0;
            }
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

void open_columns(App& app) {
    ColState* st = new ColState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMColsDlg", NW(T("Customize URL List")).c_str(), app.hwnd, 400, 506, col_proc, st);
    if (!h) delete st;
}

// ======================= Statistics =======================

struct StatState { App* app = nullptr; HWND hwnd = nullptr; HWND values[10]{}; };

static void stat_refresh(StatState* st) {
    App* app = st->app;
    int complete = 0, active = 0, paused = 0, queued = 0, failed = 0;
    uint64_t total_size = 0;
    for (auto& d : app->items) {
        if (d.status == (int)DStatus::Complete) complete++;
        else if (d.is_active()) active++;
        else if (d.status == (int)DStatus::Paused) paused++;
        else if (d.status == (int)DStatus::Queued) queued++;
        else if (d.status == (int)DStatus::Error) failed++;
        total_size += d.size;
    }
    std::string vals[10] = {
        util::fmt_bytes(app->settings.stat_total_bytes),
        util::fmt_count(app->settings.stat_files),
        std::to_string(app->items.size()),
        std::to_string(complete),
        std::to_string(active),
        std::to_string(paused),
        std::to_string(queued),
        std::to_string(failed),
        util::fmt_bytes(total_size),
        active > 0 ? util::fmt_speed(app->engine.total_speed()) : T("0 B/sec"),
    };
    for (int i = 0; i < 10; i++) NSetText(st->values[i], vals[i]);
}

static LRESULT CALLBACK stat_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    StatState* st = (StatState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (StatState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            static const char* labels[] = {"Total downloaded (all time)", "Files completed (all time)", "Downloads in the list", "Completed", "Downloading now", "Paused", "Queued", "Failed", "Total size in the list", "Current transfer rate"};
            for (int i = 0; i < 10; i++) {
                NStatic(hwnd, T(labels[i]), 24, 20 + i * 30, 240, 20, 0);
                st->values[i] = NStatic(hwnd, "", 270, 20 + i * 30, 180, 20, 0);
            }
            NButton(hwnd, T("Reset statistics"), 24, 344, 140, 28, 250);
            NButton(hwnd, T("Close"), 364, 344, 90, 28, IDOK, true);
            SetTimer(hwnd, 1, 500, nullptr);
            stat_refresh(st);
            return 0;
        }
        case WM_TIMER: stat_refresh(st); return 0;
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDOK || id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            if (id == 250) {
                st->app->settings.stat_total_bytes = 0;
                st->app->settings.stat_files = 0;
                st->app->settings.stat_sessions = 0;
                st->app->cmd_save();
                stat_refresh(st);
                return 0;
            }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            KillTimer(hwnd, 1);
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_statistics(App& app) {
    StatState* st = new StatState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMStatsDlg", NW(T("Download statistics")).c_str(), app.hwnd, 480, 384, stat_proc, st);
    if (!h) delete st;
}

// ======================= Speed limiter =======================

struct SlState { App* app = nullptr; HWND hwnd = nullptr; HWND on = nullptr, kbps = nullptr; };

static LRESULT CALLBACK sl_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SlState* st = (SlState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (SlState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            st->on = NCheck(hwnd, T("Turn on speed limiter"), 20, 20, 320, 200, app->settings.speed_limit_on);
            NStatic(hwnd, T("Speed limit (KBytes/sec)"), 20, 58, 200, 20, 0);
            st->kbps = NEdit(hwnd, std::to_string(app->settings.speed_limit_kbps > 0 ? app->settings.speed_limit_kbps : 500), 230, 54, 110, 201, ES_NUMBER);
            NButton(hwnd, T("OK"), 180, 100, 88, 28, IDOK, true);
            NButton(hwnd, T("Cancel"), 276, 100, 88, 28, IDCANCEL);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDOK) {
                App* app = st->app;
                app->settings.speed_limit_on = NChecked(st->on);
                app->settings.speed_limit_kbps = std::max(0, _wtoi(NW(NText(st->kbps)).c_str()));
                app->cmd_apply_settings();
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

void open_speed_limiter(App& app) {
    SlState* st = new SlState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMSlDlg", NW(T("Speed Limiter")).c_str(), app.hwnd, 384, 140, sl_proc, st);
    if (!h) delete st;
}

// ======================= Generic list picker (Language) =======================

struct LangState { App* app = nullptr; HWND hwnd = nullptr; HWND list = nullptr, search = nullptr; std::vector<std::string> codes; std::vector<std::string> names; };

static void lang_fill(LangState* st, const std::string& filter) {
    SendMessageW(st->list, LB_RESETCONTENT, 0, 0);
    st->codes.clear();
    std::string f = util::lower(util::trim(filter));
    auto add = [&](const std::string& code, const std::string& name) {
        if (!f.empty() && util::lower(name).find(f) == std::string::npos && util::lower(code).find(f) == std::string::npos) return;
        st->codes.push_back(code);
        SendMessageW(st->list, LB_ADDSTRING, 0, (LPARAM)NW(name).c_str());
    };
    add("", std::string(T("System default")) + " (" + i18n::system_code() + ")");
    for (int i = 0; i < i18n::kLanguageCount; i++) add(i18n::kLanguages[i].code, i18n::kLanguages[i].native);
    std::string cur = i18n::normalize_code(st->app->settings.language);
    for (int i = 0; i < (int)st->codes.size(); i++) {
        if (st->codes[i] == cur) { SendMessageW(st->list, LB_SETCURSEL, i, 0); break; }
    }
    if (SendMessageW(st->list, LB_GETCURSEL, 0, 0) == LB_ERR && !st->codes.empty()) SendMessageW(st->list, LB_SETCURSEL, 0, 0);
}

static LRESULT CALLBACK lang_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    LangState* st = (LangState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (LangState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            NStatic(hwnd, T("Search"), 20, 20, 60, 20, 0);
            st->search = NEdit(hwnd, "", 80, 16, 360, 200);
            st->list = NC(hwnd, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 20, 50, 420, 300, 201);
            NButton(hwnd, T("OK"), 250, 366, 88, 28, IDOK, true);
            NButton(hwnd, T("Cancel"), 346, 366, 88, 28, IDCANCEL);
            lang_fill(st, "");
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == 200 && HIWORD(wp) == EN_CHANGE) { lang_fill(st, NText(st->search)); return 0; }
            if (id == 201 && HIWORD(wp) == LBN_DBLCLK) { PostMessageW(hwnd, WM_COMMAND, IDOK, 0); return 0; }
            if (id == IDOK) {
                int sel = (int)SendMessageW(st->list, LB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < (int)st->codes.size()) {
                    App* app = st->app;
                    app->settings.language = st->codes[sel];
                    i18n::set_language(app->settings.language);
                    Theme::reload_fonts();
                    app->cmd_save();
                }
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

void open_language(App& app) {
    LangState* st = new LangState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMLangDlg", NW(T("Language")).c_str(), app.hwnd, 460, 408, lang_proc, st);
    if (!h) delete st;
}

// ======================= Queue name =======================

struct QnState { App* app = nullptr; HWND hwnd = nullptr; HWND edit = nullptr; };

static LRESULT CALLBACK qn_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    QnState* st = (QnState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (QnState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            NStatic(hwnd, T("Queue name"), 20, 20, 200, 20, 0);
            st->edit = NEdit(hwnd, st->app->queue_name_input, 20, 44, 360, 200);
            NButton(hwnd, T("OK"), 204, 86, 88, 28, IDOK, true);
            NButton(hwnd, T("Cancel"), 300, 86, 88, 28, IDCANCEL);
            SetFocus(st->edit);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == IDOK) {
                std::string n = util::trim(NText(st->edit));
                if (!n.empty()) {
                    st->app->engine.add_queue(n);
                    st->app->cmd_save();
                    DestroyWindow(hwnd);
                }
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

void open_queue_name(App& app) {
    QnState* st = new QnState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMQnDlg", NW(T("New queue")).c_str(), app.hwnd, 400, 140, qn_proc, st);
    if (!h) delete st;
}

// ======================= Category edit =======================

struct CatState { App* app = nullptr; HWND hwnd = nullptr; HWND name = nullptr, ext = nullptr, dir = nullptr; };

static LRESULT CALLBACK cat_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    CatState* st = (CatState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (CatState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            NStatic(hwnd, T("Name"), 20, 24, 90, 20, 0);
            bool builtin = false;
            for (const char* c : Model::kCategories) if (app->cat_edit_existing && app->cat_edit_original == c) builtin = true;
            st->name = NEdit(hwnd, app->cat_name_input, 110, 20, 320, 200);
            EnableWindow(st->name, !builtin);
            NStatic(hwnd, T("File types"), 20, 60, 90, 20, 0);
            st->ext = NEdit(hwnd, app->cat_ext_input, 110, 56, 320, 201);
            NStatic(hwnd, T("Separate extensions with spaces, for example: pdf doc docx"), 110, 84, 320, 20, 0);
            NStatic(hwnd, T("Folder"), 20, 120, 90, 20, 0);
            st->dir = NEdit(hwnd, app->cat_dir_input, 110, 116, 270, 202);
            NButton(hwnd, "...", 390, 116, 40, 24, 203);
            NButton(hwnd, T("OK"), 250, 168, 88, 28, IDOK, true);
            NButton(hwnd, T("Cancel"), 346, 168, 88, 28, IDCANCEL);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            App* app = st->app;
            if (id == 203) {
                std::string d = util::browse_folder(hwnd, NText(st->dir).empty() ? Model::category_dir(app->settings, NText(st->name)) : NText(st->dir));
                if (!d.empty()) NSetText(st->dir, d);
                return 0;
            }
            if (id == IDOK) {
                app->cat_name_input = NText(st->name);
                app->cat_ext_input = NText(st->ext);
                app->cat_dir_input = NText(st->dir);
                std::string name = util::trim(app->cat_name_input);
                if (!name.empty()) {
                    std::vector<std::string> exts;
                    for (auto& e : util::split(app->cat_ext_input, ' ')) {
                        std::string t = util::lower(util::trim(e));
                        if (t.empty()) continue;
                        if (t[0] == '.') t = t.substr(1);
                        if (!t.empty()) exts.push_back(t);
                    }
                    if (!app->cat_ext_input.empty()) app->settings.file_types[name] = exts;
                    if (!util::trim(app->cat_dir_input).empty()) app->settings.category_dirs[name] = util::trim(app->cat_dir_input);
                    if (app->cat_edit_existing && app->cat_edit_original != name) {
                        auto it = app->settings.file_types.find(app->cat_edit_original);
                        if (it != app->settings.file_types.end()) { app->settings.file_types[name] = it->second; app->settings.file_types.erase(it); }
                        auto dit = app->settings.category_dirs.find(app->cat_edit_original);
                        if (dit != app->settings.category_dirs.end()) { app->settings.category_dirs[name] = dit->second; app->settings.category_dirs.erase(dit); }
                        for (auto& d : app->items) if (d.category == app->cat_edit_original) d.category = name;
                    }
                    app->cmd_save();
                }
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

void open_category_edit(App& app) {
    CatState* st = new CatState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMCatDlg", NW(app.cat_edit_existing ? T("Category properties") : T("Add category")).c_str(), app.hwnd, 480, 224, cat_proc, st);
    if (!h) delete st;
}


// ======================= Scheduler =======================

struct SchedState { App* app = nullptr; HWND hwnd = nullptr; HWND list = nullptr; HWND right = nullptr; int sel = 0; std::vector<std::string> queues; };

static void sched_build_right(SchedState* st);

static LRESULT CALLBACK sched_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    SchedState* st = (SchedState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (SchedState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            st->queues = app->engine.queues();
            st->list = NC(hwnd, L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 16, 16, 190, 470, 100);
            for (auto& q : st->queues) SendMessageW(st->list, LB_ADDSTRING, 0, (LPARAM)NW(q).c_str());
            SendMessageW(st->list, LB_ADDSTRING, 0, (LPARAM)NW(T("Download limits")).c_str());
            st->sel = app->sched_sel;
            if (st->sel < 0 || st->sel >= (int)st->queues.size() + 1) st->sel = 0;
            SendMessageW(st->list, LB_SETCURSEL, st->sel, 0);
            NButton(hwnd, T("New queue"), 16, 496, 88, 28, 101);
            NButton(hwnd, T("Delete"), 110, 496, 70, 28, 102);
            st->right = NC(hwnd, L"STATIC", L"", 0, 216, 16, 560, 470, 103);
            NButton(hwnd, T("Start now"), 216, 508, 90, 28, 104);
            NButton(hwnd, T("Stop"), 312, 508, 70, 28, 105);
            NButton(hwnd, T("Apply"), 596, 508, 88, 28, 106, true);
            NButton(hwnd, T("Close"), 690, 508, 86, 28, IDCANCEL);
            sched_build_right(st);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            App* app = st->app;
            if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            if (id == 100 && HIWORD(wp) == LBN_SELCHANGE) {
                st->sel = (int)SendMessageW(st->list, LB_GETCURSEL, 0, 0);
                app->sched_sel = st->sel;
                sched_build_right(st);
                return 0;
            }
            if (id == 101) { app->queue_name_input.clear(); open_queue_name(*app); return 0; }
            if (id == 102) {
                if (st->sel >= 0 && st->sel < (int)st->queues.size() && st->queues[st->sel] != "Main download queue") {
                    app->engine.remove_queue(st->queues[st->sel]);
                    st->queues = app->engine.queues();
                    SendMessageW(st->list, LB_RESETCONTENT, 0, 0);
                    for (auto& q : st->queues) SendMessageW(st->list, LB_ADDSTRING, 0, (LPARAM)NW(q).c_str());
                    SendMessageW(st->list, LB_ADDSTRING, 0, (LPARAM)NW(T("Download limits")).c_str());
                    st->sel = 0; app->sched_sel = 0;
                    SendMessageW(st->list, LB_SETCURSEL, 0, 0);
                    sched_build_right(st);
                }
                return 0;
            }
            if (id == 104 || id == 105) {
                if (st->sel >= 0 && st->sel < (int)st->queues.size()) {
                    if (id == 104) app->cmd_start_queue(st->queues[st->sel]);
                    else app->cmd_stop_queue(st->queues[st->sel]);
                }
                return 0;
            }
            if (id == 106) {
                // read controls
                if (st->sel >= (int)st->queues.size()) {
                    auto& s = app->settings;
                    s.limit_enabled = NChecked(GetDlgItem(hwnd, 300));
                    s.limit_mb = std::max(1, _wtoi(NW(NText(GetDlgItem(hwnd, 301))).c_str()));
                    s.limit_hours = std::max(1, _wtoi(NW(NText(GetDlgItem(hwnd, 302))).c_str()));
                } else {
                    auto& s = app->settings;
                    s.sched_enabled = NChecked(GetDlgItem(hwnd, 310));
                    s.sched_start_on_app = NChecked(GetDlgItem(hwnd, 311));
                    s.sched_start_at = NChecked(GetDlgItem(hwnd, 312));
                    s.sched_start_hour = std::max(0, std::min(23, _wtoi(NW(NText(GetDlgItem(hwnd, 313))).c_str())));
                    s.sched_start_min = std::max(0, std::min(59, _wtoi(NW(NText(GetDlgItem(hwnd, 314))).c_str())));
                    int mask = 0;
                    for (int i = 0; i < 7; i++) if (NChecked(GetDlgItem(hwnd, 320 + i))) mask |= (1 << i);
                    s.sched_days_mask = mask;
                    s.sched_stop_at = NChecked(GetDlgItem(hwnd, 330));
                    s.sched_stop_hour = std::max(0, std::min(23, _wtoi(NW(NText(GetDlgItem(hwnd, 331))).c_str())));
                    s.sched_stop_min = std::max(0, std::min(59, _wtoi(NW(NText(GetDlgItem(hwnd, 332))).c_str())));
                    s.sched_retries = NChecked(GetDlgItem(hwnd, 340));
                    s.sched_retry_count = std::max(0, _wtoi(NW(NText(GetDlgItem(hwnd, 341))).c_str()));
                    s.sched_open_file = NChecked(GetDlgItem(hwnd, 350));
                    s.sched_open_path = NText(GetDlgItem(hwnd, 351));
                    s.sched_exit_when_done = NChecked(GetDlgItem(hwnd, 352));
                    s.sched_shutdown = NChecked(GetDlgItem(hwnd, 353));
                }
                app->cmd_apply_settings();
                return 0;
            }
            if (id == 360) {
                std::string f = util::browse_open_file(hwnd, T("Open when done"), L"All files (*.*)\0*.*\0");
                if (!f.empty()) NSetText(GetDlgItem(hwnd, 351), f);
                return 0;
            }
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

static void sched_build_right(SchedState* st) {
    HWND hwnd = st->hwnd;
    if (st->right) DestroyWindow(st->right);
    st->right = NC(hwnd, L"STATIC", L"", 0, 216, 16, 560, 470, 103);
    App* app = st->app;
    auto& s = app->settings;
    HWND r = st->right;
    if (st->sel >= (int)st->queues.size()) {
        NCheck(r, T("Download limits"), 8, 8, 400, 300, s.limit_enabled);
        NStatic(r, T("Download no more than"), 8, 44, 160, 20, 0);
        NEdit(r, std::to_string(s.limit_mb), 190, 40, 90, 301, ES_NUMBER);
        NStatic(r, T("MBytes every"), 292, 44, 90, 20, 0);
        NEdit(r, std::to_string(s.limit_hours), 392, 40, 80, 302, ES_NUMBER);
        NStatic(r, T("hours"), 480, 44, 60, 20, 0);
        NStatic(r, T("When the limit is reached, the main queue stops until the next period."), 8, 78, 520, 20, 0);
        return;
    }
    NCheck(r, T("Enable scheduler"), 8, 8, 400, 310, s.sched_enabled);
    NCheck(r, T("Start download on Instant Download Manager startup"), 8, 36, 460, 311, s.sched_start_on_app);
    NCheck(r, T("Start download at"), 8, 64, 200, 312, s.sched_start_at);
    NEdit(r, std::to_string(s.sched_start_hour), 220, 64, 60, 313, ES_NUMBER);
    NStatic(r, ":", 286, 68, 10, 20, 0);
    NEdit(r, std::to_string(s.sched_start_min), 300, 64, 60, 314, ES_NUMBER);
    static const char* days[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    for (int i = 0; i < 7; i++) {
        int x = 8 + (i % 4) * 130, y = 94 + (i / 4) * 26;
        NCheck(r, T(days[i]), x, y, 126, 320 + i, (s.sched_days_mask & (1 << i)) != 0);
    }
    NCheck(r, T("Stop download at"), 8, 156, 200, 330, s.sched_stop_at);
    NEdit(r, std::to_string(s.sched_stop_hour), 220, 156, 60, 331, ES_NUMBER);
    NStatic(r, ":", 286, 160, 10, 20, 0);
    NEdit(r, std::to_string(s.sched_stop_min), 300, 156, 60, 332, ES_NUMBER);
    NCheck(r, T("Number of retries for each file if downloading failed"), 8, 188, 420, 340, s.sched_retries);
    NEdit(r, std::to_string(s.sched_retry_count), 430, 186, 70, 341, ES_NUMBER);
    NCheck(r, T("Open the following file when done"), 8, 220, 400, 350, s.sched_open_file);
    NEdit(r, s.sched_open_path, 8, 246, 460, 351);
    NButton(r, "...", 474, 246, 36, 24, 360);
    NCheck(r, T("Exit Instant Download Manager when done"), 8, 282, 460, 352, s.sched_exit_when_done);
    NCheck(r, T("Turn off computer when done"), 8, 310, 460, 353, s.sched_shutdown);
    NStatic(r, T("The scheduler checks the time every second while the program runs."), 8, 344, 520, 20, 0);
}

void open_scheduler(App& app) {
    SchedState* st = new SchedState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMSchedDlg", NW(T("Scheduler")).c_str(), app.hwnd, 800, 548, sched_proc, st);
    if (!h) delete st;
}

// ======================= Grabber =======================

struct GrState { App* app = nullptr; HWND hwnd = nullptr; HWND url = nullptr, filter = nullptr, fetch = nullptr, list = nullptr, status = nullptr, pkg = nullptr, dir = nullptr, queue = nullptr, err = nullptr; };

static void gr_refresh(GrState* st) {
    App* app = st->app;
    if (app->grab_fetching && app->grab_done.load()) {
        std::lock_guard<std::mutex> lk(app->grab_mutex);
        app->grab_fetching = false;
        if (!app->grab_fetch_error.empty()) app->grab_error = app->grab_fetch_error;
        else if (app->grab_links.empty()) app->grab_error = T("No links found on the page");
    }
    static bool was_fetching = false;
    if (app->grab_fetching != was_fetching) {
        was_fetching = app->grab_fetching;
        NSetText(st->fetch, app->grab_fetching ? T("Fetching...") : T("Fetch"));
        EnableWindow(st->fetch, !app->grab_fetching);
    }
    NSetText(st->err, app->grab_error);
    HWND lv = st->list;
    int n = (int)app->grab_links.size();
    if (ListView_GetItemCount(lv) != n) {
        ListView_DeleteAllItems(lv);
        for (int i = 0; i < n; i++) {
            auto& l = app->grab_links[i];
            LVITEMW it{};
            it.mask = LVIF_TEXT;
            it.iItem = i;
            std::wstring wname = NW(l.name);
            it.pszText = (LPWSTR)wname.c_str();
            ListView_InsertItem(lv, &it);
            ListView_SetItemText(lv, i, 1, (LPWSTR)NW(l.size_text).c_str());
            ListView_SetItemText(lv, i, 2, (LPWSTR)NW(l.status).c_str());
            ListView_SetCheckState(lv, i, l.selected ? TRUE : FALSE);
        }
    }
    for (int i = 0; i < n && i < ListView_GetItemCount(lv); i++) app->grab_links[i].selected = ListView_GetCheckState(lv, i) != 0;
    int sel = 0;
    for (auto& l : app->grab_links) if (l.selected) sel++;
    NSetText(st->status, std::to_string(sel) + " / " + std::to_string(n));
}

static LRESULT CALLBACK gr_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    GrState* st = (GrState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (GrState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            NStatic(hwnd, app->grab_source, 16, 12, 640, 20, 0);
            NStatic(hwnd, T("Address"), 16, 46, 60, 20, 0);
            st->url = NEdit(hwnd, app->grab_url, 80, 42, 360, 200);
            static const char* filters[] = {"All files", "Archives", "Documents", "Music", "Programs", "Video", "Images"};
            std::vector<std::string> fv;
            for (int i = 0; i < 7; i++) fv.push_back(T(filters[i]));
            st->filter = NCombo(hwnd, fv, app->grab_filter_idx, 448, 42, 110, 201);
            st->fetch = NButton(hwnd, app->grab_fetching ? T("Fetching...") : T("Fetch"), 566, 42, 80, 24, 202, true);
            st->err = NStatic(hwnd, app->grab_error, 16, 72, 660, 20, 0);
            st->list = NC(hwnd, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SHOWSELALWAYS | WS_BORDER, 16, 94, 672, 260, 203);
            ListView_SetExtendedListViewStyle(st->list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            const char* cols[] = {T("File Name"), T("Size"), T("Status")};
            int ws[] = {440, 110, 110};
            for (int i = 0; i < 3; i++) {
                LVCOLUMNW c{};
                c.mask = LVCF_TEXT | LVCF_WIDTH;
                c.cx = ws[i];
                std::wstring wcol = NW(cols[i]);
                c.pszText = (LPWSTR)wcol.c_str();
                ListView_InsertColumn(st->list, i, &c);
            }
            st->status = NStatic(hwnd, "", 16, 362, 100, 20, 0);
            NButton(hwnd, T("Check all"), 430, 358, 90, 26, 204);
            NButton(hwnd, T("Uncheck all"), 528, 358, 90, 26, 205);
            NStatic(hwnd, T("Package name"), 16, 402, 90, 20, 0);
            st->pkg = NEdit(hwnd, app->grab_package, 110, 398, 220, 206);
            NStatic(hwnd, T("Save to"), 344, 402, 60, 20, 0);
            st->dir = NEdit(hwnd, app->grab_save_dir, 398, 398, 240, 207);
            NButton(hwnd, "...", 646, 398, 36, 24, 208);
            NStatic(hwnd, T("Queue"), 16, 434, 60, 20, 0);
            auto qs = app->engine.queues();
            int qi = 0;
            for (int i = 0; i < (int)qs.size(); i++) if (qs[i] == app->grab_queue) qi = i;
            st->queue = NCombo(hwnd, qs, qi, 80, 430, 220, 209);
            NButton(hwnd, T("Add to queue"), 424, 470, 110, 30, 210);
            NButton(hwnd, T("Start"), 542, 470, 70, 30, 211, true);
            NButton(hwnd, T("Cancel"), 620, 470, 70, 30, IDCANCEL);
            SetTimer(hwnd, 1, 200, nullptr);
            gr_refresh(st);
            return 0;
        }
        case WM_TIMER: gr_refresh(st); return 0;
        case WM_NOTIFY: {
            NMHDR* nh = (NMHDR*)lp;
            if (nh->hwndFrom == st->list && nh->code == LVN_ITEMCHANGED) {
                NMLISTVIEW* nv = (NMLISTVIEW*)lp;
                if ((nv->uChanged & LVIF_STATE) && nv->iItem >= 0 && nv->iItem < (int)st->app->grab_links.size()) {
                    st->app->grab_links[nv->iItem].selected = ListView_GetCheckState(st->list, nv->iItem) != 0;
                }
                return 0;
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            App* app = st->app;
            if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            if (id == 202) {
                app->grab_url = NText(st->url);
                app->grab_filter_idx = NComboSel(st->filter);
                app->grab_error.clear();
                app->grab_links.clear();
                ListView_DeleteAllItems(st->list);
                app->cmd_grabber_fetch();
                gr_refresh(st);
                return 0;
            }
            if (id == 204 || id == 205) {
                for (int i = 0; i < (int)app->grab_links.size(); i++) {
                    app->grab_links[i].selected = (id == 204);
                    ListView_SetCheckState(st->list, i, id == 204 ? TRUE : FALSE);
                }
                gr_refresh(st);
                return 0;
            }
            if (id == 208) {
                std::string d = util::browse_folder(hwnd, NText(st->dir).empty() ? app->settings.default_dir : NText(st->dir));
                if (!d.empty()) NSetText(st->dir, d);
                return 0;
            }
            if (id == 210 || id == 211) {
                app->grab_url = NText(st->url);
                app->grab_package = NText(st->pkg);
                app->grab_save_dir = NText(st->dir);
                int qi = NComboSel(st->queue);
                auto qs = app->engine.queues();
                if (qi >= 0 && qi < (int)qs.size()) app->grab_queue = qs[qi];
                app->cmd_grabber_add(id == 211);
                if (app->grab_links.empty()) { /* dialog stays open */ }
                else { DestroyWindow(hwnd); }
                return 0;
            }
            return 0;
        }
        case WM_CLOSE: DestroyWindow(hwnd); return 0;
        case WM_DESTROY: {
            KillTimer(hwnd, 1);
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_grabber(App& app) {
    GrState* st = new GrState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMGrabDlg", NW(T("Link grabber")).c_str(), app.hwnd, 704, 512, gr_proc, st);
    if (!h) delete st;
}

// ======================= Batch =======================

struct BtState { App* app = nullptr; HWND hwnd = nullptr; HWND r0 = nullptr, r1 = nullptr, tpl = nullptr, from = nullptr, to = nullptr, pad = nullptr, list = nullptr, err = nullptr; };

static LRESULT CALLBACK bt_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    BtState* st = (BtState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (BtState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            st->r0 = NC(hwnd, WC_BUTTONW, NW(T("URL template with wildcard (*)")).c_str(), BS_AUTORADIOBUTTON | WS_GROUP, 20, 16, 250, 24, 300);
            st->r1 = NC(hwnd, WC_BUTTONW, NW(T("List of URLs")).c_str(), BS_AUTORADIOBUTTON, 280, 16, 160, 24, 301);
            SendMessageW(app->batch_mode == 0 ? st->r0 : st->r1, BM_SETCHECK, BST_CHECKED, 0);
            NStatic(hwnd, T("URL template"), 20, 54, 100, 20, 0);
            st->tpl = NEdit(hwnd, app->batch_template, 130, 50, 420, 200);
            NStatic(hwnd, T("Use * where the number goes. Example: https://example.com/file[*].zip"), 130, 78, 430, 20, 0);
            NStatic(hwnd, T("From"), 20, 110, 60, 20, 0);
            st->from = NEdit(hwnd, app->batch_from, 130, 106, 90, 201);
            NStatic(hwnd, T("To"), 236, 110, 30, 20, 0);
            st->to = NEdit(hwnd, app->batch_to, 272, 106, 90, 202);
            NStatic(hwnd, T("Digits"), 380, 110, 50, 20, 0);
            st->pad = NEdit(hwnd, app->batch_pad, 436, 106, 60, 203);
            NStatic(hwnd, T("Addresses (one per line)"), 20, 152, 200, 20, 0);
            st->list = NC(hwnd, L"EDIT", NW(app->batch_list), WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | WS_TABSTOP, 20, 176, 540, 200, 204);
            st->err = NStatic(hwnd, app->batch_error, 20, 386, 540, 20, 0);
            NButton(hwnd, T("Add to queue"), 290, 414, 110, 30, 210);
            NButton(hwnd, T("Start"), 408, 414, 70, 30, 211, true);
            NButton(hwnd, T("Cancel"), 486, 414, 74, 30, IDCANCEL);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            App* app = st->app;
            if (id == IDCANCEL) { DestroyWindow(hwnd); return 0; }
            if (id == 210 || id == 211) {
                app->batch_mode = NChecked(st->r1) ? 1 : 0;
                app->batch_template = NText(st->tpl);
                app->batch_from = NText(st->from);
                app->batch_to = NText(st->to);
                app->batch_pad = NText(st->pad);
                app->batch_list = NText(st->list);
                app->batch_error.clear();
                app->cmd_batch_add();
                if (app->batch_error.empty()) { DestroyWindow(hwnd); return 0; }
                NSetText(st->err, app->batch_error);
                return 0;
            }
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

void open_batch(App& app) {
    BtState* st = new BtState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMBatchDlg", NW(T("Add batch download")).c_str(), app.hwnd, 580, 456, bt_proc, st);
    if (!h) delete st;
}

// ======================= Add Torrent =======================

struct AtState { App* app = nullptr; HWND hwnd = nullptr; std::vector<int> rows; bool populating = false; HWND src = nullptr, look = nullptr, status = nullptr, search = nullptr, list = nullptr, folder = nullptr, rename = nullptr, subfolder = nullptr, inorder = nullptr, selinfo = nullptr, goes = nullptr, now = nullptr, later = nullptr; int last_meta = -1; HWND prio = nullptr; };

static void at_populate(AtState* st) {
    App* app = st->app;
    if (st->populating) return;
    st->populating = true;
    HWND lv = st->list;
    std::string q = util::lower(util::trim(app->torrent_search));
    ListView_DeleteAllItems(lv);
    st->rows.clear();
    if (!app->torrent_has_meta) { st->populating = false; return; }
    int row = 0;
    for (size_t i = 0; i < app->torrent_meta.files.size(); i++) {
        auto& f = app->torrent_meta.files[i];
        if (f.padding) continue;
        std::string base = util::path_basename(f.path);
        if (!q.empty() && util::lower(base).find(q) == std::string::npos && util::lower(f.path).find(q) == std::string::npos) continue;
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = row;
        std::wstring wpath = NW(f.path);
        it.pszText = (LPWSTR)wpath.c_str();
        ListView_InsertItem(lv, &it);
        ListView_SetItemText(lv, row, 1, (LPWSTR)NW(util::fmt_bytes(f.size)).c_str());
        int pr = i < app->torrent_prio.size() ? app->torrent_prio[i] : 0;
        static const char* prio[] = {"Normal", "High", "Maximum", "Skip"};
        ListView_SetItemText(lv, row, 2, (LPWSTR)NW(T(prio[pr < 0 || pr > 3 ? 0 : pr])).c_str());
        ListView_SetCheckState(lv, row, (i < app->torrent_chosen.size() && app->torrent_chosen[i]) ? TRUE : FALSE);
        st->rows.push_back((int)i);
        row++;
    }
    int cnt = 0; uint64_t bytes = 0;
    for (size_t i = 0; i < app->torrent_meta.files.size(); i++) if (i < app->torrent_chosen.size() && app->torrent_chosen[i] && !app->torrent_meta.files[i].padding) { cnt++; bytes += app->torrent_meta.files[i].size; }
    NSetText(st->selinfo, std::to_string(cnt) + " " + T("files") + " - " + util::fmt_bytes(bytes));
    std::string name = util::sanitize_filename(util::trim(NText(st->rename)));
    if (name.empty()) name = app->torrent_meta.name;
    std::string dest = util::trim(NText(st->folder));
    if (!dest.empty() && NChecked(st->subfolder)) dest = util::path_join(dest, name);
    NSetText(st->goes, std::string(T("Files go to: ")) + dest);
    bool magnet_pending = !app->torrent_has_meta && app->torrent_from_magnet && !util::trim(app->torrent_source).empty();
    bool ready = ((app->torrent_has_meta && cnt > 0) || magnet_pending) && !util::trim(NText(st->folder)).empty();
    EnableWindow(st->now, ready);
    EnableWindow(st->later, ready);
    st->populating = false;
}

static void at_refresh(AtState* st) {
    App* app = st->app;
    if (app->torrent_lookup_running && !app->torrent_lookup_started) app->torrent_lookup_started = 0;
    static double last_tick = 0;
    bool busy = app->torrent_lookup_running;
    NSetText(st->look, busy ? T("Stop") : T("Look up"));
    EnableWindow(st->src, !busy);
    if (app->torrent_has_meta && !busy) {
        bool fresh = app->torrent_has_meta && st->last_meta == 0;
        if (fresh) {
            st->last_meta = 1;
            NSetText(st->rename, app->torrent_rename);
            NSetText(st->folder, app->torrent_folder);
            SendMessageW(st->subfolder, BM_SETCHECK, app->torrent_create_subfolder ? BST_CHECKED : BST_UNCHECKED, 0);
            SendMessageW(st->inorder, BM_SETCHECK, app->torrent_in_order ? BST_CHECKED : BST_UNCHECKED, 0);
            at_populate(st);
        }
    } else if (busy) {
        st->last_meta = 0;
        std::string msg = app->torrent_from_magnet ? T("Getting the file list from peers...") : T("Reading the torrent...");
        NSetText(st->status, msg);
    } else if (!app->torrent_error.empty()) {
        st->last_meta = 0;
        NSetText(st->status, app->torrent_error);
    } else {
        NSetText(st->status, app->torrent_has_meta ? app->torrent_meta.name : "");
    }
    int cnt = 0;
    for (size_t i = 0; i < app->torrent_meta.files.size(); i++)
        if (i < app->torrent_chosen.size() && app->torrent_chosen[i] && !app->torrent_meta.files[i].padding) cnt++;
    bool magnet_pending = !app->torrent_has_meta && app->torrent_from_magnet && !util::trim(app->torrent_source).empty();
    bool ready = ((app->torrent_has_meta && cnt > 0) || magnet_pending) && !util::trim(NText(st->folder)).empty();
    EnableWindow(st->now, ready);
    EnableWindow(st->later, ready);
    (void)last_tick;
}

static LRESULT CALLBACK at_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    AtState* st = (AtState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_CREATE: {
            st = (AtState*)((CREATESTRUCTW*)lp)->lpCreateParams;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
            st->hwnd = hwnd;
            App* app = st->app;
            NStatic(hwnd, T("Torrent"), 18, 56, 70, 20, 0);
            st->src = NEdit(hwnd, app->torrent_source, 88, 52, 468, 200);
            NButton(hwnd, "...", 562, 52, 34, 24, 201);
            st->look = NButton(hwnd, T("Look up"), 602, 52, 112, 28, 202, true);
            st->status = NStatic(hwnd, "", 18, 90, 700, 20, 0);
            NStatic(hwnd, T("Search"), 18, 122, 60, 20, 0);
            st->search = NEdit(hwnd, app->torrent_search, 80, 118, 220, 203);
            NButton(hwnd, T("Select all"), 310, 118, 90, 24, 204);
            NButton(hwnd, T("None"), 406, 118, 60, 24, 205);
            static const char* prios[] = {"Normal", "High", "Maximum", "Skip"};
            std::vector<std::string> pv;
            for (int i = 0; i < 4; i++) pv.push_back(T(prios[i]));
            st->prio = NCombo(hwnd, pv, 0, 476, 118, 100, 206);
            NButton(hwnd, T("Set priority"), 582, 118, 90, 24, 207);
            st->list = NC(hwnd, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SHOWSELALWAYS | WS_BORDER, 18, 150, 696, 250, 208);
            ListView_SetExtendedListViewStyle(st->list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            const char* cols[] = {T("File Name"), T("Size"), T("Priority")};
            int ws[] = {460, 100, 110};
            for (int i = 0; i < 3; i++) {
                LVCOLUMNW c{};
                c.mask = LVCF_TEXT | LVCF_WIDTH;
                c.cx = ws[i];
                std::wstring wcol = NW(cols[i]);
                c.pszText = (LPWSTR)wcol.c_str();
                ListView_InsertColumn(st->list, i, &c);
            }
            st->selinfo = NStatic(hwnd, "", 18, 408, 220, 20, 0);
            NStatic(hwnd, T("Save to"), 18, 440, 70, 20, 0);
            st->folder = NEdit(hwnd, app->torrent_folder, 88, 436, 590, 210);
            NButton(hwnd, "...", 684, 436, 34, 24, 211);
            st->subfolder = NCheck(hwnd, T("Create a folder for this torrent"), 88, 468, 360, 212, app->torrent_create_subfolder);
            NStatic(hwnd, T("Rename"), 18, 504, 70, 20, 0);
            st->rename = NEdit(hwnd, app->torrent_rename, 88, 500, 320, 213);
            st->goes = NStatic(hwnd, "", 88, 530, 620, 20, 0);
            st->inorder = NCheck(hwnd, T("Download in order"), 18, 566, 200, 214, app->torrent_in_order);
            st->now = NButton(hwnd, T("Download Now"), 440, 562, 124, 30, 215, true);
            st->later = NButton(hwnd, T("Later"), 572, 562, 84, 30, 216);
            NButton(hwnd, T("Cancel"), 664, 562, 84, 30, IDCANCEL);
            st->last_meta = app->torrent_has_meta ? 1 : 0;
            if (app->torrent_has_meta) {
                NSetText(st->rename, app->torrent_rename);
                NSetText(st->folder, app->torrent_folder);
                at_populate(st);
            }
            SetTimer(hwnd, 1, 200, nullptr);
            at_refresh(st);
            return 0;
        }
        case WM_APP + 1: st->populating = false; at_populate(st); return 0;
        case WM_TIMER: at_refresh(st); return 0;
        case WM_NOTIFY: {
            NMHDR* nh = (NMHDR*)lp;
            if (nh->hwndFrom == st->list && nh->code == LVN_ITEMCHANGED && !st->populating) {
                NMLISTVIEW* nv = (NMLISTVIEW*)lp;
                if ((nv->uChanged & LVIF_STATE) && nv->iItem >= 0) {
                    int fi = (nv->iItem < (int)st->rows.size()) ? st->rows[nv->iItem] : -1;
                    if (fi >= 0 && fi < (int)st->app->torrent_chosen.size() && !st->populating) {
                        bool chk = ListView_GetCheckState(st->list, nv->iItem) != 0;
                        if (chk != st->app->torrent_chosen[fi]) {
                            st->app->torrent_chosen[fi] = chk;
                            st->populating = true;
                            PostMessageW(hwnd, WM_APP + 1, 0, 0);
                        }
                    }
                }
                return 0;
            }
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            App* app = st->app;
            if (id == IDCANCEL) { app->cmd_torrent_stop_lookup(); DestroyWindow(hwnd); return 0; }
            if (id == 201) {
                std::string p = util::browse_open_file(hwnd, T("Open torrent file"), L"Torrent files (*.torrent)\0*.torrent\0All files (*.*)\0*.*\0");
                if (!p.empty()) { NSetText(st->src, p); app->torrent_source = p; app->torrent_error.clear(); app->cmd_torrent_lookup(); }
                return 0;
            }
            if (id == 202) {
                if (app->torrent_lookup_running) app->cmd_torrent_stop_lookup();
                else { app->torrent_source = NText(st->src); app->torrent_error.clear(); app->cmd_torrent_lookup(); }
                return 0;
            }
            if (id == 203 && HIWORD(wp) == EN_CHANGE) { app->torrent_search = NText(st->search); at_populate(st); return 0; }
            if (id == 204 || id == 205) {
                int n = ListView_GetItemCount(st->list);
                for (int r = 0; r < n; r++) {
                    int fi = (r < (int)st->rows.size()) ? st->rows[r] : -1;
                    if (fi >= 0 && fi < (int)app->torrent_chosen.size()) app->torrent_chosen[fi] = (id == 204);
                    ListView_SetCheckState(st->list, r, id == 204 ? TRUE : FALSE);
                }
                at_populate(st);
                return 0;
            }
            if (id == 207) {
                int pv = NComboSel(st->prio);
                if (pv < 0 || pv > 3) pv = 0;
                int n = ListView_GetItemCount(st->list);
                for (int r = 0; r < n; r++) {
                    if (ListView_GetItemState(st->list, r, LVIS_SELECTED)) {
                        int fi = (r < (int)st->rows.size()) ? st->rows[r] : -1;
                        if (fi >= 0 && fi < (int)app->torrent_prio.size()) app->torrent_prio[fi] = pv;
                    }
                }
                at_populate(st);
                return 0;
            }
            if (id == 211) {
                std::string d = util::browse_folder(hwnd, NText(st->folder));
                if (!d.empty()) { NSetText(st->folder, d); app->torrent_folder = d; app->torrent_folder_edited = true; }
                return 0;
            }
            if (id == 215 || id == 216) {
                app->torrent_folder = NText(st->folder);
                app->torrent_rename = NText(st->rename);
                app->torrent_create_subfolder = NChecked(st->subfolder);
                app->torrent_in_order = NChecked(st->inorder);
                app->cmd_torrent_add(id == 215);
                DestroyWindow(hwnd);
                return 0;
            }
            return 0;
        }
        case WM_CLOSE: { st->app->cmd_torrent_stop_lookup(); DestroyWindow(hwnd); return 0; }
        case WM_DESTROY: {
            KillTimer(hwnd, 1);
            HWND owner = GetWindow(hwnd, GW_OWNER);
            activate_owner(owner);
            delete st;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void open_add_torrent(App& app) {
    AtState* st = new AtState();
    st->app = &app;
    HWND h = CreateNDlg(L"IDMTorrentDlg", NW(T("Add Torrent")).c_str(), app.hwnd, 736, 606, at_proc, st);
    if (!h) delete st;
}

} // namespace native_ui
