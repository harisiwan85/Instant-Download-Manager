#include "app.h"
#include "store.h"
#include "util.h"
#include "gdi.h"
#include "native_ui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <set>
#include <map>

static const char* G_CLOSE = u8"\uE8BB";
static const char* G_CHEV_DOWN = u8"\uE70D";
static const char* G_CHEV_RIGHT = u8"\uE76C";

static double dnow() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

static void glyph_center2(GdiCanvas* dl, GdiPoint center, GdiColor col, const char* glyph, float size = 0) {
    GdiFont* f = Theme::font_icons;
    float fs = size > 0 ? size : f->FontSize;
    GdiPoint sz = f->CalcTextSizeA(fs, FLT_MAX, 0, glyph);
    dl->AddText(f, fs, GdiPoint(center.x - sz.x * 0.5f, center.y - sz.y * 0.5f), col, glyph);
}

static bool InputIntStyled(const char* id, int* v, int w = 70, int minv = 0, int maxv = 1000000) {
    gdi::PushTheme(GdiVar_FrameRounding, 5.0f);
    gdi::PushTheme(GdiVar_FrameBorderSize, 1.0f);
    gdi::PushColor(GdiColor_FrameBg, gdi::ToColorF(Theme::C.field));
    gdi::PushColor(GdiColor_Border, gdi::ToColorF(Theme::C.field_border));
    gdi::SetItemWidth((float)w);
    bool ch = gdi::EditInt(id, v, 1, 10);
    gdi::PopColor(2);
    gdi::PopTheme(2);
    if (ch) { if (*v < minv) *v = minv; if (*v > maxv) *v = maxv; }
    return ch;
}

static bool InputDoubleStyled(const char* id, double* v, int w = 70, double minv = 0.0, double maxv = 1000000.0) {
    gdi::PushTheme(GdiVar_FrameRounding, 5.0f);
    gdi::PushTheme(GdiVar_FrameBorderSize, 1.0f);
    gdi::PushColor(GdiColor_FrameBg, gdi::ToColorF(Theme::C.field));
    gdi::PushColor(GdiColor_Border, gdi::ToColorF(Theme::C.field_border));
    gdi::SetItemWidth((float)w);
    bool ch = gdi::EditDouble(id, v, 0.1, 1.0, "%.2f");
    gdi::PopColor(2);
    gdi::PopTheme(2);
    if (ch) { if (*v < minv) *v = minv; if (*v > maxv) *v = maxv; }
    return ch;
}

static bool InputMultiline(const char* id, std::string& value, GdiPoint size) {
    gdi::PushTheme(GdiVar_FrameRounding, 5.0f);
    gdi::PushTheme(GdiVar_FrameBorderSize, 1.0f);
    gdi::PushColor(GdiColor_FrameBg, gdi::ToColorF(Theme::C.field));
    gdi::PushColor(GdiColor_Border, gdi::ToColorF(Theme::C.field_border));
    bool ch = gdi::EditMultiline(id, &value, size);
    gdi::PopColor(2);
    gdi::PopTheme(2);
    return ch;
}

static bool Radio(const char* label, bool active) {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint p = gdi::GetScreenPos();
    float fs = gdi::CurrentFontSize();
    float box = 17.0f * Theme::scale;
    float h = std::max(fs + 5.0f, box + 6.0f);
    float label_w = gdi::MeasureText(label).x;
    float hit_w = box + 9.0f * Theme::scale + label_w + 6.0f;
    gdi::PushId(label);
    gdi::HitArea("##rb", GdiPoint(hit_w, h));
    gdi::PopId();
    bool hov = gdi::IsHovered();
    bool clicked = gdi::IsClicked();
    GdiPoint c(p.x + box * 0.5f, p.y + h * 0.5f);
    float r = box * 0.5f;
    dl->AddCircleFilled(c, r, active ? Theme::C.accent_button : (hov ? Theme::C.button_hot : Theme::C.field), 20);
    dl->AddCircle(c, r, active ? Theme::C.accent_button : (hov ? Theme::C.field_focus : Theme::C.field_border), 20, 1.0f);
    if (active) dl->AddCircleFilled(c, r * 0.42f, Theme::C.accent_button_text, 16);
    dl->AddText(gdi::CurrentFont(), fs, GdiPoint(p.x + box + 9.0f * Theme::scale, p.y + (h - fs) * 0.5f), Theme::C.text, label);
    return clicked;
}

static void Label(const char* text) {
    gdi::PushColor(GdiColor_Text, gdi::ToColorF(Theme::C.text_muted));
    gdi::Label(T(text));
    gdi::PopColor();
}

// ---------------- modal helpers ----------------

static bool g_dlg_dragging = false;
static GdiPoint g_dlg_drag_off(0, 0);

bool App::begin_modal(const char* id, const char* title, GdiPoint size, bool* open) {
    GdiViewport* vp = gdi::MainViewport();
    gdi::SetPanelPos(GdiPoint(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), GdiCond_Appearing, GdiPoint(0.5f, 0.5f));
    gdi::SetPanelSize(size, GdiCond_Always);
    gdi::PushTheme(GdiVar_WindowPadding, GdiPoint(0, 0));
    gdi::PushTheme(GdiVar_WindowRounding, 10.0f);
    gdi::PushTheme(GdiVar_PopupBorderSize, 1.0f);
    gdi::PushColor(GdiColor_PopupBg, gdi::ToColorF(Theme::C.dialog_bg));
    gdi::PushColor(GdiColor_Border, gdi::ToColorF(Theme::C.dialog_border));
    bool ret = gdi::BeginDialog(id, nullptr, GdiWin_NoTitleBar | GdiWin_NoResize | GdiWin_NoSavedSettings);
    if (!ret) {
        gdi::PopColor(2);
        gdi::PopTheme(3);
        return false;
    }
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint wp = gdi::GetPanelPos();
    float ww = gdi::GetPanelWidth();
    dl->AddRectFilled(wp, GdiPoint(wp.x + ww, wp.y + 40), Theme::C.dialog_title, 10.0f, GdiDraw_RoundCornersTop);
    dl->AddLine(GdiPoint(wp.x, wp.y + 40), GdiPoint(wp.x + ww, wp.y + 40), Theme::C.dialog_border);
    dl->AddText(Theme::font_title, Theme::font_title->FontSize, GdiPoint(wp.x + 16, wp.y + 10), Theme::C.text, title);
    GdiPoint ca(wp.x + ww - 40, wp.y + 5), cb(wp.x + ww - 8, wp.y + 35);
    gdi::SetScreenPos(ca);
    gdi::HitArea("##dlg_close", GdiPoint(32, 30));
    bool hov = gdi::IsHovered();
    if (hov) dl->AddRectFilled(ca, cb, Theme::C.titlebar_close_hot, 6.0f);
    {
        GdiPoint cc((ca.x + cb.x) * 0.5f, (ca.y + cb.y) * 0.5f);
        GdiColor xc = hov ? GDI_RGBA_WHITE : Theme::C.text_muted;
        dl->AddLine(GdiPoint(cc.x - 4.5f, cc.y - 4.5f), GdiPoint(cc.x + 4.5f, cc.y + 4.5f), xc, 1.5f);
        dl->AddLine(GdiPoint(cc.x + 4.5f, cc.y - 4.5f), GdiPoint(cc.x - 4.5f, cc.y + 4.5f), xc, 1.5f);
    }
    if (gdi::IsClicked() && open) *open = false;
    // drag the dialog by its title bar
    {
        GdiInputState& io = gdi::Input();
        bool over_title = io.MousePos.x >= wp.x && io.MousePos.x < wp.x + ww && io.MousePos.y >= wp.y && io.MousePos.y < wp.y + 40;
        bool over_close = io.MousePos.x >= wp.x + ww - 40 && io.MousePos.y < wp.y + 40;
        if (!g_dlg_dragging && over_title && !over_close && gdi::MouseClicked(GdiMouse_Left)) {
            g_dlg_dragging = true;
            g_dlg_drag_off = GdiPoint(io.MousePos.x - wp.x, io.MousePos.y - wp.y);
        }
        if (g_dlg_dragging) {
            if (gdi::MouseDown(GdiMouse_Left)) {
                gdi::MovePanel(GdiPoint(io.MousePos.x - g_dlg_drag_off.x, io.MousePos.y - g_dlg_drag_off.y));
            } else {
                g_dlg_dragging = false;
            }
        }
    }
    gdi::SetPos(GdiPoint(16, 54));
    gdi::PushTheme(GdiVar_ItemSpacing, GdiPoint(8, 8));
    return true;
}

void App::end_modal() {
    gdi::PopTheme();
    gdi::EndPopup();
    gdi::PopColor(2);
    gdi::PopTheme(3);
}

void App::close_modal() {
    modal = Modal::None;
    g_dlg_dragging = false;
    gdi::ClosePopup();
}

// ---------------- commands ----------------

void App::cmd_add_url(const std::string& prefill) {
    add_url = prefill;
    if (add_url.empty()) {
        std::string clip = util::trim(util::clipboard_get());
        if (!clip.empty() && clip.size() < 2048 && (util::is_http_url(clip) || util::starts_with(util::lower(clip), "magnet:"))) add_url = clip;
    }
    add_error.clear();
    add_reading = false;
    add_history_open = false;
    add_focus = true;
    add_dir = settings.default_dir.empty() ? Model::default_downloads_dir() : settings.default_dir;
    native_ui::open_add_url(*this);
}

void App::cmd_add_url_ok() {
    std::string url = util::trim(add_url);
    if (url.empty()) { add_error = T("Enter an address to download"); return; }
    if (!util::is_http_url(url)) {
        if (util::starts_with(util::lower(url), "magnet:")) { cmd_torrent_reset(); torrent_source = url; cmd_torrent_lookup(); native_ui::open_add_torrent(*this); return; }
        add_error = T("Enter a valid HTTP or HTTPS address");
        return;
    }
    if (add_page_files) {
        add_history(url);
        std::string src = std::string(T("Page: ")) + url;
        modal = Modal::None;
        gdi::ClosePopup();
        cmd_grabber(url, src);
        return;
    }
    Download d;
    d.url = url;
    if (add_auth) {
        d.login = add_login;
        d.password = add_pass;
    } else {
        d.login = resolve_login_user(url);
        d.password = resolve_login_pass(url);
    }
    d.file_name = util::sanitize_filename(util::url_filename(url));
    bool name_suggested = false;
    if (!add_suggested_name.empty() && add_suggested_url == url) {
        std::string sn = util::sanitize_filename(add_suggested_name);
        if (!sn.empty()) { d.file_name = sn; name_suggested = true; }
    }
    add_suggested_name.clear();
    add_suggested_url.clear();
    if (d.file_name.empty()) d.file_name = T("download");
    d.category = Model::category_for_file(settings, d.file_name);
    d.save_dir = Model::category_dir(settings, d.category);
    d.conn_wanted = std::max(1, std::min(settings.connections, settings.allow_more_than_32 ? 64 : 32));
    d.status = (int)DStatus::Queued;
    d.added_at = time(nullptr);
    d.show_complete_dialog = settings.show_complete_dialog;
    add_history(url);
    modal = Modal::None;
    gdi::ClosePopup();
    cmd_probe_start(d, name_suggested);
}

void App::cmd_probe_start(const Download& d, bool name_suggested) {
    if (fi_thread.joinable()) fi_thread.join();
    fi = d;
    fi_error.clear();
    fi_probing = true;
    fi_probe_done = false;
    fi_probe = ProbeResult();
    fi_name_typed = false;
    fi_name_suggested = name_suggested;
    fi_cat_edited = false;
    fi_dir_edited = false;
    fi_remember = true;
    Settings cfg = settings;
    std::string url = d.url, login = d.login, pass = d.password;
    fi_thread = std::thread([this, url, login, pass, cfg]() {
        ProbeResult pr = Engine::probe_url(url, login, pass, cfg);
        {
            std::lock_guard<std::mutex> lk(fi_mutex);
            fi_probe = pr;
        }
        fi_probe_done = true;
    });
    native_ui::open_file_info(*this);
}

void App::cmd_fi_reprobe() {
    if (fi_thread.joinable()) fi_thread.join();
    fi_error.clear();
    fi_probing = true;
    fi_probe_done = false;
    fi_probe = ProbeResult();
    Settings cfg = settings;
    std::string url = fi.url, login = fi.login, pass = fi.password;
    fi_thread = std::thread([this, url, login, pass, cfg]() {
        ProbeResult pr = Engine::probe_url(url, login, pass, cfg);
        {
            std::lock_guard<std::mutex> lk(fi_mutex);
            fi_probe = pr;
        }
        fi_probe_done = true;
    });
}

void App::cmd_file_info_ok(bool start_now) {
    if (fi.file_name.empty()) { fi_error = T("Enter a file name"); return; }
    fi.file_name = util::sanitize_filename(fi.file_name);
    if (fi.save_dir.empty()) fi.save_dir = Model::category_dir(settings, fi.category);
    if (fi_remember) {
        if (settings.category_dirs[fi.category] != fi.save_dir) {
            settings.category_dirs[fi.category] = fi.save_dir;
            cmd_save();
        }
    }
    {
        auto it = std::find(recent_dirs.begin(), recent_dirs.end(), fi.save_dir);
        if (it != recent_dirs.end()) recent_dirs.erase(it);
        recent_dirs.insert(recent_dirs.begin(), fi.save_dir);
        if (recent_dirs.size() > 10) recent_dirs.resize(10);
    }
    util::ensure_dir(fi.save_dir);
    fi.conn_wanted = std::max(1, std::min(settings.connections, settings.allow_more_than_32 ? 64 : 32));
    fi.status = start_now ? (int)DStatus::Queued : (int)DStatus::Paused;
    fi.added_at = time(nullptr);
    fi.show_complete_dialog = settings.show_complete_dialog;
    fi.error.clear();
    fi.segments.clear();
    fi.task = nullptr;
    uint64_t id = engine.add(fi);
    if (start_now) engine.start(id);
    selection = {id};
    focused_id = id;
    if (settings.sounds_enabled && settings.sound_queue) util::play_sound("SystemAsterisk");
    close_modal();
}

void App::cmd_open_torrent() {
    std::string path = util::browse_open_file(hwnd, T("Open torrent file"), L"Torrent files (*.torrent)\0*.torrent\0All files (*.*)\0*.*\0");
    if (path.empty()) return;
    cmd_torrent_reset();
    torrent_source = path;
    cmd_torrent_lookup();
    native_ui::open_add_torrent(*this);
}

void App::cmd_add_magnet() {
    cmd_torrent_reset();
    native_ui::open_add_torrent(*this);
}

void App::cmd_batch() {
    batch_mode = 0;
    batch_error.clear();
    native_ui::open_batch(*this);
}

void App::cmd_batch_clipboard() {
    batch_list = util::clipboard_get();
    batch_mode = 1;
    batch_error.clear();
    native_ui::open_batch(*this);
}

void App::cmd_grabber(const std::string& url, const std::string& source) {
    grab_url = url;
    grab_source = source.empty() ? T("Links from the browser") : source;
    grab_error.clear();
    grab_links.clear();
    grab_fetching = false;
    grab_done = false;
    grab_tab = 0;
    grab_package.clear();
    grab_save_dir.clear();
    grab_queue = "Main download queue";
    if (!url.empty()) cmd_grabber_fetch();
    native_ui::open_grabber(*this);
}

static std::vector<GrabLink> parse_page_links(const std::string& html, const std::string& base, const Settings& cfg, int filter_idx) {
    std::vector<GrabLink> out;
    std::set<std::string> seen;
    std::string lower = util::lower(html);
    auto add = [&](const std::string& raw) {
        std::string v = util::trim(raw);
        if (v.empty() || v.size() > 2000) return;
        std::string lv = util::lower(v);
        if (util::starts_with(lv, "javascript:") || util::starts_with(lv, "mailto:") || util::starts_with(lv, "data:") || util::starts_with(lv, "#")) return;
        std::string full = util::resolve_url(base, v);
        if (!util::is_http_url(full)) return;
        if (!seen.insert(full).second) return;
        std::string name = util::url_filename(full);
        if (filter_idx > 0) {
            static const char* cats[7] = {"", "Compressed", "Documents", "Music", "Programs", "Video", "Images"};
            std::string cat = cats[filter_idx];
            std::string ext = util::path_ext(name);
            bool ok = false;
            if (cat == "Images") {
                static const char* imgs[] = {"png","jpg","jpeg","gif","bmp","webp","svg","ico","tif","tiff"};
                for (auto e : imgs) if (ext == e) ok = true;
            } else {
                auto it = cfg.file_types.find(cat);
                if (it != cfg.file_types.end()) for (auto& e : it->second) if (util::iequals(e, ext)) ok = true;
            }
            if (!ok) return;
        }
        GrabLink gl;
        gl.url = full;
        gl.name = name;
        gl.size_text = "";
        gl.status = "Online";
        gl.selected = true;
        out.push_back(gl);
    };
    // href / src attributes
    for (const char* attr : {"href=", "src="}) {
        size_t pos = 0;
        while ((pos = lower.find(attr, pos)) != std::string::npos && out.size() < 600) {
            size_t i = pos + strlen(attr);
            while (i < html.size() && (html[i] == ' ' || html[i] == '\t')) i++;
            if (i >= html.size()) break;
            char q = html[i];
            std::string val;
            if (q == '"' || q == '\'') {
                size_t e = html.find(q, i + 1);
                if (e == std::string::npos) break;
                val = html.substr(i + 1, e - i - 1);
                pos = e + 1;
            } else {
                size_t e = i;
                while (e < html.size() && html[e] != ' ' && html[e] != '>' && html[e] != '\r' && html[e] != '\n') e++;
                val = html.substr(i, e - i);
                pos = e;
            }
            add(val);
        }
    }
    // plain URLs in text
    size_t pos = 0;
    while ((pos = lower.find("http://", pos)) != std::string::npos && out.size() < 600) {
        size_t e = pos;
        while (e < html.size() && (unsigned char)html[e] > 32 && html[e] != '"' && html[e] != '\'' && html[e] != '<' && html[e] != '>') e++;
        add(html.substr(pos, e - pos));
        pos = e;
    }
    pos = 0;
    while ((pos = lower.find("https://", pos)) != std::string::npos && out.size() < 600) {
        size_t e = pos;
        while (e < html.size() && (unsigned char)html[e] > 32 && html[e] != '"' && html[e] != '\'' && html[e] != '<' && html[e] != '>') e++;
        add(html.substr(pos, e - pos));
        pos = e;
    }
    return out;
}

void App::cmd_grabber_fetch() {
    std::string url = util::trim(grab_url);
    if (url.empty()) { grab_error = T("Enter a page address"); return; }
    if (!util::is_http_url(url)) { grab_error = T("Enter a valid HTTP or HTTPS address"); return; }
    if (grab_thread.joinable()) grab_thread.join();
    grab_fetching = true;
    grab_done = false;
    grab_error.clear();
    grab_links.clear();
    Settings cfg = settings;
    int filter_idx = grab_filter_idx;
    grab_thread = std::thread([this, url, cfg, filter_idx]() {
        std::string body, err;
        bool ok = Engine::http_get(url, cfg, 3 * 1024 * 1024, body, err);
        std::vector<GrabLink> links;
        if (ok) links = parse_page_links(body, url, cfg, filter_idx);
        {
            std::lock_guard<std::mutex> lk(grab_mutex);
            grab_fetch_result = body;
            grab_fetch_error = ok ? "" : err;
            grab_links = links;
        }
        grab_done = true;
    });
}

void App::cmd_grabber_add(bool start_now) {
    int added = 0;
    std::string base_dir = grab_save_dir;
    if (base_dir.empty()) base_dir = settings.default_dir;
    for (auto& l : grab_links) {
        if (!l.selected) continue;
        Download d;
        d.url = l.url;
        d.file_name = l.name;
        d.category = Model::category_for_file(settings, l.name);
        d.save_dir = util::path_join(base_dir, d.category == "General" ? "" : d.category);
        if (d.save_dir.empty()) d.save_dir = Model::category_dir(settings, d.category);
        d.queue = grab_queue.empty() ? "Main download queue" : grab_queue;
        d.status = start_now ? (int)DStatus::Queued : (int)DStatus::Paused;
        d.conn_wanted = settings.connections;
        uint64_t id = engine.add(d);
        if (start_now) engine.start(id);
        added++;
    }
    if (added > 0) {
        toast(std::to_string(added) + T(" download(s) added"), 0);
        close_modal();
    } else {
        grab_error = T("Select at least one link");
    }
}

void App::cmd_batch_add() {
    std::vector<std::string> urls;
    if (batch_mode == 0) {
        std::string tpl = util::trim(batch_template);
        if (tpl.empty() || tpl.find('*') == std::string::npos) { batch_error = T("Enter a URL template containing *"); return; }
        int from = atoi(batch_from.c_str()), to = atoi(batch_to.c_str());
        int pad = atoi(batch_pad.c_str());
        if (to < from) { batch_error = T("The last number must be greater than or equal to the first"); return; }
        if (to - from > 5000) { batch_error = T("Too many addresses (limit 5000)"); return; }
        for (int i = from; i <= to; i++) {
            char num[32];
            if (pad > 0) snprintf(num, sizeof(num), "%0*d", pad, i);
            else snprintf(num, sizeof(num), "%d", i);
            urls.push_back(util::replace_all(tpl, "*", num));
        }
    } else {
        for (auto& line : util::split(batch_list, '\n')) {
            std::string u = util::trim(line);
            if (u.empty()) continue;
            if (util::is_http_url(u)) urls.push_back(u);
        }
        if (urls.empty()) { batch_error = T("Enter at least one HTTP or HTTPS address"); return; }
    }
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
    close_modal();
}

void App::cmd_options() {
    opt_backup = settings;
    opt_tab = 0;
    opt_login_sel = -1;
    native_ui::open_options(*this);
}

void App::cmd_scheduler() {
    opt_backup = settings;
    sched_sel = 0;
    native_ui::open_scheduler(*this);
}

void App::cmd_columns() { native_ui::open_columns(*this); }
void App::cmd_statistics() { native_ui::open_statistics(*this); }
void App::cmd_language() {
    lang_choice = settings.language;
    lang_filter.clear();
    lang_selected = i18n::normalize_code(settings.language);
    lang_scroll_to_sel = true;
    lang_focus = true;
    native_ui::open_language(*this);
}
void App::cmd_about() {
    std::string t = "Instant Download Manager\n";
    t += T("Version 1.0.0"); t += "\n\n";
    t += T("A fast, lightweight download manager for Windows with multi-connection downloads, queues, a scheduler, a link grabber and batch downloads."); t += "\n\n";
    t += T("Built with C++ and GDI+, compiled with Zig 0.13.0."); t += "\n";
    t += T("Layout and feature icons follow Mister Download Manager (GPL-3.0): Lucide icons (ISC licence) and the Luna icon set."); t += "\n";
    t += T("Application icon provided by the user; interface design is original to Instant Download Manager."); t += "\n\n";
    t += T("Instant Download Manager is an independent program and is not affiliated with, or endorsed by, Internet Download Manager or its maker.");
    native_ui::message(*this, t, T("About Instant Download Manager"), MB_OK | MB_ICONINFORMATION);
}
void App::cmd_shortcuts() {
    static const char* keys[][2] = {
        {"Ctrl+N", T("Add new download")},
        {"Ctrl+O", T("Options")},
        {"Ctrl+F", T("Find in the download list")},
        {"F3", T("Find next")},
        {"Ctrl+A", T("Select all downloads")},
        {"Del", T("Remove the selected downloads")},
        {"Enter", T("Open the selected file or its progress window")},
        {"Alt+P", T("Show or hide the preview pane")},
        {"Alt+F4", T("Exit")},
        {"Double-click", T("Open File Properties")},
        {"Right-click", T("Context menu")},
    };
    std::string t;
    for (auto& k : keys) { t += k[0]; t += "\t"; t += k[1]; t += "\n"; }
    native_ui::message(*this, t, T("Keyboard shortcuts"), MB_OK | MB_ICONINFORMATION);
}

void App::cmd_speed_limiter() {
    limiter_on_tmp = settings.speed_limit_on;
    limiter_kbps_tmp = settings.speed_limit_kbps > 0 ? settings.speed_limit_kbps : 500;
    native_ui::open_speed_limiter(*this);
}

void App::cmd_find() {
    native_ui::open_find(*this);
}

void App::cmd_find_next() {
    if (find_query.empty()) { native_ui::open_find(*this); return; }
    auto rows = visible_items();
    if (rows.empty()) return;
    int cur = -1;
    for (int i = 0; i < (int)rows.size(); i++) {
        if (rows[i]->id == focused_id || std::find(selection.begin(), selection.end(), rows[i]->id) != selection.end()) { cur = i; break; }
    }
    int next = (cur + 1) % (int)rows.size();
    uint64_t id = rows[next]->id;
    selection.clear();
    selection.push_back(id);
    focused_id = id;
    scroll_target_y = std::max(0.0, next * 24.0 - 100.0);
}

void App::cmd_properties(uint64_t id) {
    prop_id = id;
    native_ui::open_properties(*this, id);
}

void App::cmd_confirm(const std::string& text, std::function<void()> action) {
    confirm_text = text;
    confirm_action = action;
    native_ui::open_confirm(*this, text, std::move(action));
}

void App::cmd_remove_selected(bool with_files) {
    auto ids = target_ids();
    if (ids.empty()) return;
    auto do_remove = [this, ids, with_files]() {
        for (auto id : ids) engine.remove(id, with_files, settings.delete_for_good);
        selection.clear();
        if (std::find(ids.begin(), ids.end(), focused_id) != ids.end()) focused_id = 0;
        for (auto& pw : progress_wins) {
            if (std::find(ids.begin(), ids.end(), pw.id) != ids.end()) pw.open_win = false;
        }
        toast(std::string(T("Removed ")) + std::to_string(ids.size()) + T(" download(s)"), 0);
    };
    if (with_files && settings.confirm_delete) {
        std::string msg = std::string(T("Remove ")) + std::to_string(ids.size()) + (ids.size() == 1 ? T(" download") : T(" downloads")) + T(" from the list and delete the downloaded file") + (ids.size() == 1 ? "?" : "s?");
        if (!settings.delete_for_good) msg += std::string("\n\n") + T("The files go to the Recycle Bin.");
        cmd_confirm(msg, do_remove);
    } else {
        do_remove();
    }
}

void App::cmd_delete_completed() {
    std::vector<uint64_t> ids;
    for (auto& d : items) if (d.status == (int)DStatus::Complete) ids.push_back(d.id);
    for (auto id : ids) engine.remove(id, false, false);
    if (!ids.empty()) toast(std::string(T("Removed ")) + std::to_string(ids.size()) + T(" download(s)"), 0);
}

void App::cmd_delete_missing() {
    std::vector<uint64_t> ids;
    for (auto& d : items) if (d.status == (int)DStatus::Complete && d.file_missing) ids.push_back(d.id);
    for (auto id : ids) engine.remove(id, false, false);
    if (!ids.empty()) toast(std::string(T("Removed ")) + std::to_string(ids.size()) + T(" download(s)"), 0);
}

void App::cmd_resume_selected() {
    for (auto id : target_ids()) engine.start(id);
}

void App::cmd_stop_selected() {
    for (auto id : target_ids()) engine.stop(id);
}

void App::cmd_stop_all() {
    engine.stop_all();
}

void App::cmd_redownload_selected() {
    for (auto id : target_ids()) {
        engine.redownload(id);
        engine.start(id);
    }
}

void App::cmd_select_all() {
    selection.clear();
    for (auto* d : visible_items()) selection.push_back(d->id);
}

void App::cmd_export_text() {
    std::string path = util::browse_save_file(hwnd, T("Export download addresses"), L"Text files (*.txt)\0*.txt\0All files (*.*)\0*.*\0", "downloads.txt");
    if (path.empty()) return;
    std::string out;
    for (auto& d : items) out += d.url + "\r\n";
    util::write_text_file(path, out);
    toast(std::string(T("Addresses exported to ")) + util::path_basename(path), 0);
}

void App::cmd_export_clipboard() {
    std::string out;
    for (auto& d : items) { if (!out.empty()) out += "\r\n"; out += d.url; }
    util::clipboard_set(out);
    toast(T("Addresses copied to the clipboard"), 0);
}

void App::cmd_export_backup() {
    std::string path = util::browse_save_file(hwnd, T("Export download list backup"), L"Instant Download Manager backup (*.idmbak)\0*.idmbak\0All files (*.*)\0*.*\0", "downloads.idmbak");
    if (path.empty()) return;
    std::string data = "IDM-BACKUP-1\n" + Store::serialize_downloads(items);
    util::write_text_file(path, data);
    toast(T("Download list backup saved"), 0);
}

void App::cmd_import_text() {
    std::string path = util::browse_open_file(hwnd, T("Import download addresses"), L"Text files (*.txt)\0*.txt\0All files (*.*)\0*.*\0");
    if (path.empty()) return;
    std::string data = util::read_text_file(path);
    int added = 0;
    for (auto& line : util::split(data, '\n')) {
        std::string u = util::trim(line);
        if (!util::is_http_url(u)) continue;
        Download d;
        d.url = u;
        d.file_name = util::url_filename(u);
        d.category = Model::category_for_file(settings, d.file_name);
        d.save_dir = Model::category_dir(settings, d.category);
        d.status = (int)DStatus::Queued;
        d.conn_wanted = settings.connections;
        engine.add(d);
        added++;
    }
    toast(std::to_string(added) + T(" address(es) imported"), 0);
}

void App::cmd_import_backup() {
    std::string path = util::browse_open_file(hwnd, T("Import download list backup"), L"Instant Download Manager backup (*.idmbak)\0*.idmbak\0All files (*.*)\0*.*\0");
    if (path.empty()) return;
    std::string data = util::read_text_file(path);
    auto pos = data.find("IDM-DOWNLOADS-1");
    if (pos == std::string::npos) { toast(T("Not a valid backup file"), 2); return; }
    auto list = Store::parse_downloads(data.substr(pos));
    int added = 0;
    for (auto& d : list) {
        d.id = 0;
        d.task = nullptr;
        d.segments.clear();
        if (d.status == (int)DStatus::Complete && !util::file_exists(d.final_path())) d.status = (int)DStatus::Queued;
        if (d.status != (int)DStatus::Complete) d.status = (int)DStatus::Queued;
        engine.add(d);
        added++;
    }
    toast(std::to_string(added) + T(" download(s) imported"), 0);
}

void App::cmd_import_clipboard() {
    std::string data = util::clipboard_get();
    int added = 0;
    for (auto& line : util::split(data, '\n')) {
        std::string u = util::trim(line);
        if (!util::is_http_url(u)) continue;
        Download d;
        d.url = u;
        d.file_name = util::url_filename(u);
        d.category = Model::category_for_file(settings, d.file_name);
        d.save_dir = Model::category_dir(settings, d.category);
        d.status = (int)DStatus::Queued;
        d.conn_wanted = settings.connections;
        engine.add(d);
        added++;
    }
    toast(std::to_string(added) + T(" address(es) imported from the clipboard"), 0);
}

void App::cmd_open_selected() {
    for (auto id : target_ids()) {
        const Download* d = find_item(id);
        if (!d) continue;
        if (d->is_torrent) {
            if (d->status != (int)DStatus::Complete) continue;
            std::string p = torrent_output_path(*d);
            if (util::file_exists(p)) util::open_file(p);
            else if (util::dir_exists(p)) util::open_folder(p);
            else util::open_folder(d->save_dir);
            return;
        }
        if (d->status == (int)DStatus::Complete) { util::open_file(d->final_path()); return; }
    }
}

void App::reveal_download(const Download& d) {
    if (d.is_torrent) {
        std::string p = torrent_output_path(d);
        if (util::file_exists(p) || util::dir_exists(p)) { util::reveal_in_explorer(p); return; }
        util::open_folder(d.save_dir);
        return;
    }
    std::string p = d.final_path();
    if (util::file_exists(p)) { util::reveal_in_explorer(p); return; }
    std::string part = d.part_path();
    if (util::file_exists(part)) { util::reveal_in_explorer(part); return; }
    util::open_folder(d.save_dir);
}

void App::cmd_open_folder_selected() {
    for (auto id : target_ids()) {
        const Download* d = find_item(id);
        if (!d) continue;
        reveal_download(*d);
        return;
    }
}

void App::cmd_copy_url_selected() {
    std::string out;
    for (auto id : target_ids()) {
        const Download* d = find_item(id);
        if (!d) continue;
        if (!out.empty()) out += "\r\n";
        out += d->url;
    }
    if (!out.empty()) util::clipboard_set(out);
}

void App::cmd_copy_path_selected() {
    std::string out;
    for (auto id : target_ids()) {
        const Download* d = find_item(id);
        if (!d) continue;
        if (!out.empty()) out += "\r\n";
        out += d->final_path();
    }
    if (!out.empty()) util::clipboard_set(out);
}

void App::cmd_move_to_queue(const std::string& q) {
    engine.move_to_queue(target_ids(), q);
}

void App::cmd_add_to_queue(const std::string& q) {
    engine.move_to_queue(target_ids(), q);
}

void App::cmd_start_queue(const std::string& q) {
    engine.set_queue_running(q, true);
    if (settings.sounds_enabled && settings.sound_queue) util::play_sound("SystemAsterisk");
}

void App::cmd_stop_queue(const std::string& q) {
    engine.set_queue_running(q, false);
}

void App::cmd_new_queue() {
    queue_name_input.clear();
    native_ui::open_queue_name(*this);
}

void App::cmd_new_category(const std::string& edit_name) {
    if (edit_name.empty()) {
        cat_edit_existing = false;
        cat_edit_original.clear();
        cat_name_input.clear();
        cat_ext_input.clear();
        cat_dir_input.clear();
    } else {
        cat_edit_existing = true;
        cat_edit_original = edit_name;
        cat_name_input = edit_name;
        auto it = settings.file_types.find(edit_name);
        cat_ext_input = it != settings.file_types.end() ? util::join(it->second, " ") : "";
        auto dit = settings.category_dirs.find(edit_name);
        cat_dir_input = dit != settings.category_dirs.end() ? dit->second : "";
    }
    native_ui::open_category_edit(*this);
}

void App::cmd_open_progress(uint64_t id) {
    for (auto& pw : progress_wins) if (pw.id == id) { pw.open_win = true; return; }
    ProgressWin pw;
    pw.id = id;
    pw.open_win = true;
    progress_wins.push_back(pw);
}

void App::open_progress_for(uint64_t id) { cmd_open_progress(id); }

void App::close_progress(uint64_t id) {
    progress_wins.erase(std::remove_if(progress_wins.begin(), progress_wins.end(), [&](const ProgressWin& p) { return p.id == id; }), progress_wins.end());
}

void App::cmd_tray_update() {
    platform_tray_update(hwnd, settings.tray_icon);
}

void App::cmd_toggle_tray() {
    settings.tray_icon = !settings.tray_icon;
    cmd_tray_update();
    cmd_save();
}

// ---------------- dialog dispatch ----------------

void App::draw_dialogs() {
    if (modal == Modal::None) return;
    const char* id = "##dlg";
    switch (modal) {
        case Modal::AddUrl: id = "##dlg_add_url"; break;
        case Modal::FileInfo: id = "##dlg_file_info"; break;
        case Modal::Options: id = "##dlg_options"; break;
        case Modal::Scheduler: id = "##dlg_scheduler"; break;
        case Modal::Grabber: id = "##dlg_grabber"; break;
        case Modal::Batch: id = "##dlg_batch"; break;
        case Modal::Properties: id = "##dlg_properties"; break;
        case Modal::Columns: id = "##dlg_columns"; break;
        case Modal::Statistics: id = "##dlg_statistics"; break;
        case Modal::Language: id = "##dlg_language"; break;
        case Modal::About: id = "##dlg_about"; break;
        case Modal::Shortcuts: id = "##dlg_shortcuts"; break;
        case Modal::SpeedLimiter: id = "##dlg_limiter"; break;
        case Modal::AddTorrent: id = "##dlg_torrent"; break;
        case Modal::QueueName: id = "##dlg_queue"; break;
        case Modal::CategoryEdit: id = "##dlg_category"; break;
        case Modal::Confirm: id = "##dlg_confirm"; break;
        case Modal::Duplicate: id = "##dlg_duplicate"; break;
        default: break;
    }
    if (!gdi::IsPopupOpen(id)) gdi::OpenPopup(id);
    switch (modal) {
        case Modal::AddUrl: draw_add_url(); break;
        case Modal::FileInfo: draw_file_info(); break;
        case Modal::Options: draw_options(); break;
        case Modal::Scheduler: draw_scheduler(); break;
        case Modal::Grabber: draw_grabber(); break;
        case Modal::Batch: draw_batch(); break;
        case Modal::Properties: draw_properties(); break;
        case Modal::Columns: draw_columns(); break;
        case Modal::Statistics: draw_statistics(); break;
        case Modal::Language: draw_language(); break;
        case Modal::About: draw_about(); break;
        case Modal::Shortcuts: draw_shortcuts(); break;
        case Modal::SpeedLimiter: draw_speed_limiter(); break;
        case Modal::AddTorrent: draw_add_torrent(); break;
        case Modal::QueueName: draw_queue_name(); break;
        case Modal::CategoryEdit: draw_category_edit(); break;
        case Modal::Confirm: draw_confirm(); break;
        case Modal::Duplicate: draw_duplicate(); break;
        default: break;
    }
}

// ---------------- Add URL ----------------

void App::draw_add_url() {
    bool open = true;
    const float dw = 600.0f, dh = 312.0f;
    if (!begin_modal("##dlg_add_url", T("Enter new address to download"), GdiPoint(dw, dh), &open)) return;
    float ww = gdi::GetPanelWidth();
    const float mx = 28.0f;
    const float input_x = 108.0f;
    const float hist_w = 32.0f;
    const float input_w = ww - mx - hist_w - 6.0f - input_x;
    gdi::SetPos(GdiPoint(mx, 64));
    gdi::AlignText();
    gdi::Label(T("Address"));
    gdi::SameRow(input_x);
    if (add_focus) { gdi::FocusNext(); add_focus = false; }
    if (Theme::Edit("##add_url", add_url, GdiPoint(input_w, 32), false, false, GdiEdit_EnterReturnsTrue)) {
        cmd_add_url_ok();
        if (modal != Modal::AddUrl) { end_modal(); return; }
    }
    if (gdi::IsEdited()) add_error.clear();
    if (modal == Modal::AddUrl && gdi::KeyPressed(GdiKey_Enter, false)) {
        cmd_add_url_ok();
        if (modal != Modal::AddUrl) { end_modal(); return; }
    }
    gdi::SameRow();
    {
        GdiPoint bp = gdi::GetScreenPos();
        gdi::HitArea("##add_hist_btn", GdiPoint(hist_w, 32));
        bool hov = gdi::IsHovered();
        GdiCanvas* hdl = gdi::Canvas();
        hdl->AddRectFilled(bp, GdiPoint(bp.x + hist_w, bp.y + 32), hov ? Theme::C.button_hot : Theme::C.button, 6.0f);
        hdl->AddRect(bp, GdiPoint(bp.x + hist_w, bp.y + 32), Theme::C.button_border, 6.0f);
        glyph_center2(hdl, GdiPoint(bp.x + hist_w * 0.5f, bp.y + 16), Theme::C.text_muted, G_CHEV_DOWN, 9.0f);
        if (gdi::IsClicked()) gdi::OpenPopup("##add_history");
    }

    if (gdi::BeginPopup("##add_history")) {
        if (settings.url_history.empty()) gdi::LabelDisabled(T("No addresses yet"));
        for (auto& h : settings.url_history) {
            if (gdi::ListItem(h.c_str())) { add_url = h; add_error.clear(); }
        }
        gdi::EndPopup();
    }

    // authorization group
    const float grp_w = ww - mx * 2.0f;
    gdi::SetPos(GdiPoint(mx, 108));
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint gp = gdi::GetScreenPos();
    dl->AddRect(gp, GdiPoint(gp.x + grp_w, gp.y + 86), Theme::C.group_border, 6.0f);
    gdi::SetPos(GdiPoint(mx + 16, 118));
    Theme::Checkbox(T("Use authorization"), &add_auth);
    gdi::SetPos(GdiPoint(mx + 16, 156));
    gdi::AlignText();
    if (!add_auth) gdi::BeginDisabled();
    gdi::Label(T("Login"));
    gdi::SameRow(mx + 16 + 62);
    Theme::Edit("##add_login", add_login, GdiPoint(176, 28), !add_auth);
    gdi::SameRow(mx + 16 + 62 + 176 + 20);
    gdi::Label(T("Password"));
    gdi::SameRow(mx + 16 + 62 + 176 + 20 + 88);
    Theme::Edit("##add_pass", add_pass, GdiPoint(166, 28), !add_auth, true);
    if (!add_auth) gdi::EndDisabled();

    gdi::SetPos(GdiPoint(mx, 210));
    Theme::Checkbox(T("Add the page's files instead of the page"), &add_page_files);

    if (!add_error.empty()) {
        gdi::SetPos(GdiPoint(mx, 240));
        Theme::TextColored(Theme::C.error, T("%s"), add_error.c_str());
    }
    gdi::SetPos(GdiPoint(ww - mx - 88 - 8 - 88, dh - 50));
    if (Theme::AccentButton(T("OK"), GdiPoint(88, 32))) {
        cmd_add_url_ok();
        if (modal != Modal::AddUrl) { end_modal(); return; }
    }
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(88, 32))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- File Info ----------------

void App::draw_file_info() {
    bool open = true;
    if (!begin_modal("##dlg_file_info", T("Download File Info"), GdiPoint(600, 330), &open)) return;
    float ww = gdi::GetPanelWidth();
    if (fi_probing) {
        if (fi_probe_done.load()) {
            std::lock_guard<std::mutex> lk(fi_mutex);
            fi_probing = false;
            if (!fi_probe.ok) {
                fi_error = fi_probe.error.empty() ? T("Could not connect to the server") : fi_probe.error;
            } else {
                if (fi.file_name.empty() || (!fi_name_typed && !fi_name_suggested)) fi.file_name = fi_probe.file_name;
                fi.size = fi_probe.size;
                fi.resumable = fi_probe.resumable;
                fi.final_url = fi_probe.final_url;
                fi.category = Model::category_for_file(settings, fi.file_name);
                fi.save_dir = Model::category_dir(settings, fi.category);
                fi_error.clear();
            }
        }
    }
    if (fi_probing) {
        gdi::SetPos(GdiPoint(24, 80));
        gdi::PushFont(Theme::font_semibold);
        gdi::Label(T("Connecting to the server..."));
        gdi::PopFont();
        gdi::SetPos(GdiPoint(24, 112));
        Theme::TextMuted(T("%s"), fi.url.c_str());
        gdi::SetPos(GdiPoint(ww - 16 - 80, 280));
        if (Theme::Button(T("Cancel"), GdiPoint(80, 30))) open = false;
        if (!open) close_modal();
        end_modal();
        return;
    }
    if (!fi_error.empty() && fi.size == 0 && fi.file_name.empty()) {
        gdi::SetPos(GdiPoint(24, 76));
        Theme::TextColored(Theme::C.error, T("%s"), fi_error.c_str());
        gdi::SetPos(GdiPoint(24, 104));
        Theme::TextMuted(T("%s"), fi.url.c_str());
        gdi::SetPos(GdiPoint(ww - 16 - 180, 280));
        if (Theme::Button(T("Back"), GdiPoint(80, 30))) {
            add_url = fi.url;
            add_error = fi_error;
            modal = Modal::AddUrl;
            gdi::ClosePopup();
            end_modal();
            return;
        }
        gdi::SameRow();
        if (Theme::Button(T("Cancel"), GdiPoint(80, 30))) open = false;
        if (!open) close_modal();
        end_modal();
        return;
    }

    gdi::SetPos(GdiPoint(24, 62));
    Theme::TextMuted(T("%s"), fi.url.c_str());
    gdi::SetPos(GdiPoint(24, 92));
    Label("File name");
    gdi::SetPos(GdiPoint(110, 86));
    Theme::Edit("##fi_name", fi.file_name, GdiPoint(430, 30));
    gdi::SetPos(GdiPoint(24, 130));
    Label("Size");
    gdi::SetPos(GdiPoint(110, 130));
    gdi::Label(fi.size > 0 ? util::fmt_bytes(fi.size).c_str() : T("Unknown"));
    gdi::SameRow();
    if (fi.resumable) Theme::TextMuted(T("  (resume supported)")); else Theme::TextMuted(T("  (single connection)"));
    gdi::SetPos(GdiPoint(24, 164));
    Label("Save to");
    gdi::SetPos(GdiPoint(110, 158));
    Theme::Edit("##fi_dir", fi.save_dir, GdiPoint(380, 30));
    gdi::SameRow();
    if (Theme::Button(T("..."), GdiPoint(40, 30))) {
        std::string dir = util::browse_folder(hwnd, fi.save_dir);
        if (!dir.empty()) fi.save_dir = dir;
    }
    gdi::SetPos(GdiPoint(24, 200));
    Label("Category");
    gdi::SetPos(GdiPoint(110, 194));
    static const char* cats[] = {T("General"), T("Compressed"), T("Documents"), T("Music"), T("Programs"), T("Video")};
    int cat_idx = 0;
    for (int i = 0; i < 6; i++) if (fi.category == cats[i]) cat_idx = i;
    gdi::SetItemWidth(180);
    if (Theme::Combo("##fi_cat", &cat_idx, cats, 6)) {
        std::string old_dir = Model::category_dir(settings, fi.category);
        fi.category = cats[cat_idx];
        if (fi.save_dir.empty() || fi.save_dir == old_dir) fi.save_dir = Model::category_dir(settings, fi.category);
    }
    if (!fi_error.empty()) {
        gdi::SetPos(GdiPoint(24, 236));
        Theme::TextColored(Theme::C.error, T("%s"), fi_error.c_str());
    }
    gdi::SetPos(GdiPoint(ww - 16 - 330, 282));
    if (Theme::AccentButton(T("Start Download"), GdiPoint(126, 32))) {
        cmd_file_info_ok(true);
        if (modal != Modal::FileInfo) { end_modal(); return; }
    }
    gdi::SameRow();
    if (Theme::Button(T("Download Later"), GdiPoint(118, 32))) {
        cmd_file_info_ok(false);
        if (modal != Modal::FileInfo) { end_modal(); return; }
    }
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(76, 32))) open = false;
    if (gdi::KeyPressed(GdiKey_Enter, false)) {
        cmd_file_info_ok(true);
        if (modal != Modal::FileInfo) { end_modal(); return; }
    }
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Options ----------------

static bool TabButton(const char* label, bool active, float width) {
    return Theme::Tab(label, active, width, 36.0f);
}

void App::draw_options() {
    bool open = true;
    if (!begin_modal("##dlg_options", T("Instant Download Manager Configuration"), GdiPoint(900, 620), &open)) return;
    float ww = gdi::GetPanelWidth();
    static const char* tabs[] = {T("General"), T("File types"), T("Save to"), T("Downloads"), T("Connection"), T("Remote"), T("Proxy / Socks"), T("Sites Logins"), T("Sounds"), T("Regional"), T("Archives"), T("Torrent")};
    static const char* tab_icons[] = {"page-general", "page-file-types", "page-save-to", "page-downloads", "page-connection", "page-remote", "page-proxy", "page-logins", "page-sounds", "page-regional", "page-archives", "cat-torrents"};
    float side_w = 204.0f;
    float side_x = 16.0f, side_y = 54.0f;
    float side_h = 620.0f - side_y - 58.0f;
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint wp = gdi::GetPanelPos();
    dl->AddRectFilled(GdiPoint(wp.x + side_x, wp.y + side_y), GdiPoint(wp.x + side_x + side_w, wp.y + side_y + side_h), Theme::C.card, 8.0f);
    dl->AddRect(GdiPoint(wp.x + side_x, wp.y + side_y), GdiPoint(wp.x + side_x + side_w, wp.y + side_y + side_h), Theme::C.card_border, 8.0f);
    gdi::SetPos(GdiPoint(side_x + 8, side_y + 8));
    gdi::PushTheme(GdiVar_ItemSpacing, GdiPoint(4, 4));
    gdi::BeginGroup("##opt_side", GdiPoint(side_w - 16, side_h - 16), false);
    for (int t = 0; t < 12; t++) {
        if (Theme::SidebarItem(tab_icons[t], tabs[t], opt_tab == t, side_w - 16, 36)) opt_tab = t;
    }
    gdi::EndGroup();
    gdi::PopTheme();
    // content card
    GdiPoint card_pos(side_x + side_w + 12, side_y);
    GdiPoint card_size(ww - card_pos.x - 16, side_h);
    dl->AddRectFilled(GdiPoint(wp.x + card_pos.x, wp.y + card_pos.y), GdiPoint(wp.x + card_pos.x + card_size.x, wp.y + card_pos.y + card_size.y), Theme::C.card, 8.0f);
    dl->AddRect(GdiPoint(wp.x + card_pos.x, wp.y + card_pos.y), GdiPoint(wp.x + card_pos.x + card_size.x, wp.y + card_pos.y + card_size.y), Theme::C.card_border, 8.0f);
    gdi::SetPos(GdiPoint(card_pos.x + 18, card_pos.y + 16));
    gdi::BeginGroup("##opt_body", GdiPoint(card_size.x - 36, card_size.y - 32), false);
    gdi::PushTheme(GdiVar_ItemSpacing, GdiPoint(8, 9));

    if (opt_tab == 0) {
        Theme::Checkbox(T("Launch Instant Download Manager on startup"), &settings.launch_on_startup);
        Theme::Checkbox(T("Offer to download links copied to the clipboard"), &settings.clipboard_monitor);
        Theme::Checkbox(T("Confirm before deleting downloads"), &settings.confirm_delete);
        Theme::Checkbox(T("Delete files for good, without the Recycle Bin"), &settings.delete_for_good, settings.confirm_delete);
        Theme::Checkbox(T("Keep download statistics"), &settings.keep_stats);
        Theme::Checkbox(T("Minimize to the notification area"), &settings.minimize_to_tray, settings.tray_icon);
        Theme::Checkbox(T("Keep running when closing the window"), &settings.close_to_tray);
        Theme::Checkbox(T("Show the icon in the notification area"), &settings.tray_icon);
        Theme::Checkbox(T("Show the categories pane"), &settings.show_categories);
        Theme::Checkbox(T("Show the preview pane"), &settings.preview_pane);
        gdi::AddSpace();
        Theme::Checkbox(T("Dark Mode support (follow Windows)"), &settings.dark_mode_support);
        Theme::Checkbox(T("Always dark"), &settings.always_dark);
    } else if (opt_tab == 1) {
        Theme::TextMuted(T("Files with these extensions are saved to their category's folder."));
        gdi::AddSpace();
        for (auto& c : Model::all_categories(settings)) {
            gdi::PushId(c.c_str());
            gdi::AlignText();
            gdi::Label(c.c_str());
            gdi::SameRow(120);
            auto it = settings.file_types.find(c);
            std::string exts = it != settings.file_types.end() ? util::join(it->second, " ") : "";
            gdi::SetItemWidth(560);
            if (Theme::Edit("##exts", exts, GdiPoint(560, 28))) {
                std::vector<std::string> list;
                for (auto& e : util::split(exts, ' ')) {
                    std::string t = util::lower(util::trim(e));
                    if (t.empty()) continue;
                    if (t[0] == '.') t = t.substr(1);
                    if (!t.empty()) list.push_back(t);
                }
                settings.file_types[c] = list;
            }
            gdi::PopId();
        }
    } else if (opt_tab == 2) {
        gdi::AlignText();
        gdi::Label(T("Default download folder"));
        gdi::SetItemWidth(560);
        Theme::Edit("##def_dir", settings.default_dir, GdiPoint(560, 28));
        gdi::SameRow();
        if (Theme::Button(T("..."), GdiPoint(40, 28))) {
            std::string d = util::browse_folder(hwnd, settings.default_dir);
            if (!d.empty()) settings.default_dir = d;
        }
        gdi::AddSpace();
        Theme::TextMuted(T("Folder for each category (empty: the category's name under the default folder)"));
        for (auto& c : Model::all_categories(settings)) {
            gdi::PushId(c.c_str());
            gdi::AlignText();
            gdi::Label(c.c_str());
            gdi::SameRow(120);
            std::string dir = settings.category_dirs[c];
            gdi::SetItemWidth(430);
            if (Theme::Edit("##catdir", dir, GdiPoint(430, 28))) settings.category_dirs[c] = dir;
            gdi::SameRow();
            if (Theme::Button(T("..."), GdiPoint(40, 28))) {
                std::string d = util::browse_folder(hwnd, dir.empty() ? Model::category_dir(settings, c) : dir);
                if (!d.empty()) settings.category_dirs[c] = d;
            }
            gdi::PopId();
        }
        if (Theme::Button(T("Reset folders to defaults"), GdiPoint(200, 28))) settings.category_dirs.clear();
    } else if (opt_tab == 3) {
        gdi::AlignText();
        gdi::Label(T("Maximum number of simultaneous downloads"));
        gdi::SameRow(360);
        InputIntStyled("##max_conc", &settings.max_concurrent, 92, 1, 20);
        gdi::AlignText();
        gdi::Label(T("Default number of connections per download"));
        gdi::SameRow(360);
        InputIntStyled("##def_conn", &settings.connections, 92, 1, settings.allow_more_than_32 ? 64 : 32);
        Theme::Checkbox(T("Start the main queue automatically when the program starts"), &settings.start_automatically);
        gdi::AddSpace();
        Theme::Checkbox(T("Show the download progress window when a download starts"), &settings.show_progress_on_start);
        Theme::TextMuted(T("When it is off, double-click a download in the list to see its progress."));
        Theme::Checkbox(T("Show download complete dialog"), &settings.show_complete_dialog);
        gdi::AddSpace();
        gdi::AlignText();
        gdi::Label(T("If a file with the same name already exists:"));
        static const char* dup_opts[] = {T("Ask what to do"), T("Save with a numbered name"), T("Overwrite the existing file"), T("Skip the download")};
        int dup = settings.duplicate_action;
        if (dup < 0 || dup > 3) dup = 1;
        gdi::SetItemWidth(380);
        if (Theme::Combo("##dup_action", &dup, dup_opts, 4)) settings.duplicate_action = dup;
        Theme::TextMuted(T("Numbered names look like \"file (1).txt\"."));
        gdi::AddSpace();
        Theme::Checkbox(T("Turn on speed limiter"), &settings.speed_limit_on);
        gdi::AlignText();
        gdi::Label(T("Speed limit (KBytes/sec)"));
        gdi::SameRow(360);
        InputIntStyled("##speed_limit", &settings.speed_limit_kbps, 116, 0, 10000000);
        Theme::TextMuted(T("The speed limiter applies to all downloads together."));
    } else if (opt_tab == 4) {
        gdi::AlignText();
        gdi::Label(T("Default max. connections number"));
        gdi::SameRow(320);
        InputIntStyled("##max_conn", &settings.max_connections, 92, 1, settings.allow_more_than_32 ? 64 : 32);
        Theme::Checkbox(T("Allow more than 32 connections"), &settings.allow_more_than_32);
        gdi::AddSpace();
        gdi::AlignText();
        gdi::Label(T("Retries when a download fails"));
        gdi::SameRow(320);
        InputIntStyled("##retries", &settings.retries, 92, 0, 50);
        gdi::AddSpace();
        Theme::Checkbox(T("Download limits"), &settings.limit_enabled);
        gdi::BeginDisabled(!settings.limit_enabled);
        gdi::AlignText();
        gdi::Label(T("Download no more than"));
        gdi::SameRow();
        InputIntStyled("##lim_mb", &settings.limit_mb, 104, 1, 1000000);
        gdi::SameRow();
        gdi::Label(T("MBytes every"));
        gdi::SameRow();
        InputIntStyled("##lim_h", &settings.limit_hours, 84, 1, 1000);
        gdi::SameRow();
        gdi::Label(T("hours"));
        gdi::EndDisabled();
        Theme::TextMuted(T("When the limit is reached, the main queue stops until the next period."));
    } else if (opt_tab == 5) {
        Theme::SectionTitle(T("Remote control"));
        gdi::AddSpace();
        Theme::TextMuted(T("Remote control (pairing a phone over the local network) is not available in this build."));
        gdi::AddSpace();
        Theme::TextMuted(T("Downloads can still be added from the command line, drag and drop, or the clipboard."));
    } else if (opt_tab == 6) {
        static const char* modes[] = {T("No proxy / socks"), T("Use system proxy settings"), T("Manual proxy / socks configuration")};
        int mode = settings.proxy_mode == 0 ? 0 : (settings.proxy_mode == 1 ? 1 : 2);
        gdi::SetItemWidth(360);
        if (Theme::Combo("##proxy_mode", &mode, modes, 3)) {
            if (mode == 0) settings.proxy_mode = 0;
            else if (mode == 1) settings.proxy_mode = 1;
            else settings.proxy_mode = 2;
        }
        if (settings.proxy_mode >= 2) {
            static const char* types[] = {T("HTTP"), T("SOCKS4"), T("SOCKS5")};
            int type = settings.proxy_mode == 2 ? 0 : (settings.proxy_mode == 3 ? 1 : 2);
            gdi::AlignText();
            gdi::Label(T("Type"));
            gdi::SameRow(120);
            gdi::SetItemWidth(140);
            if (Theme::Combo("##proxy_type", &type, types, 3)) settings.proxy_mode = 2 + type;
            gdi::AlignText();
            gdi::Label(T("Host"));
            gdi::SameRow(120);
            Theme::Edit("##proxy_host", settings.proxy_host, GdiPoint(260, 28));
            gdi::SameRow();
            gdi::Label(T("Port"));
            gdi::SameRow();
            Theme::Edit("##proxy_port", settings.proxy_port, GdiPoint(80, 28));
            gdi::AlignText();
            gdi::Label(T("User"));
            gdi::SameRow(120);
            Theme::Edit("##proxy_user", settings.proxy_user, GdiPoint(200, 28));
            gdi::SameRow();
            gdi::Label(T("Password"));
            gdi::SameRow();
            Theme::Edit("##proxy_pass", settings.proxy_pass, GdiPoint(160, 28), false, true);
        }
        gdi::AddSpace();
        Theme::TextMuted(T("The proxy is used for new connections. SOCKS support depends on Windows' WinHTTP."));
    } else if (opt_tab == 7) {
        Theme::TextMuted(T("Logins are used automatically for downloads from the matching host."));
        gdi::AddSpace();
        GdiPoint tbl(0, 150);
        if (gdi::BeginTable("##logins", 3, GdiTable_Borders | GdiTable_RowBg | GdiTable_ScrollY, tbl)) {
            gdi::TableColumn(T("Server"));
            gdi::TableColumn(T("Login"));
            gdi::TableColumn(T("Password"));
            gdi::TableHeader();
            for (int i = 0; i < (int)settings.logins.size(); i++) {
                gdi::TableRow();
                gdi::TableCell(0);
                bool sel = opt_login_sel == i;
                if (gdi::ListItem(settings.logins[i].host.c_str(), sel, GdiSelect_SpanAllColumns)) {
                    opt_login_sel = i;
                    opt_login_host = settings.logins[i].host;
                    opt_login_user = settings.logins[i].user;
                    opt_login_pass = settings.logins[i].pass;
                }
                gdi::TableCell(1);
                gdi::Label(settings.logins[i].user.c_str());
                gdi::TableCell(2);
                gdi::Label(T("********"));
            }
            gdi::EndTable();
        }
        gdi::AlignText();
        gdi::Label(T("Server"));
        gdi::SameRow(90);
        Theme::Edit("##lg_host", opt_login_host, GdiPoint(150, 28));
        gdi::SameRow();
        gdi::Label(T("Login"));
        gdi::SameRow();
        Theme::Edit("##lg_user", opt_login_user, GdiPoint(110, 28));
        gdi::SameRow();
        gdi::Label(T("Password"));
        gdi::SameRow();
        Theme::Edit("##lg_pass", opt_login_pass, GdiPoint(100, 28), false, true);
        if (Theme::Button(T("Add / Update"), GdiPoint(110, 28))) {
            if (!opt_login_host.empty()) {
                bool found = false;
                for (auto& l : settings.logins) {
                    if (util::iequals(l.host, opt_login_host)) { l.user = opt_login_user; l.pass = opt_login_pass; found = true; break; }
                }
                if (!found) settings.logins.push_back({opt_login_host, opt_login_user, opt_login_pass});
            }
        }
        gdi::SameRow();
        if (Theme::Button(T("Delete"), GdiPoint(80, 28))) {
            if (opt_login_sel >= 0 && opt_login_sel < (int)settings.logins.size()) {
                settings.logins.erase(settings.logins.begin() + opt_login_sel);
                opt_login_sel = -1;
            }
        }
    } else if (opt_tab == 8) {
        Theme::Checkbox(T("Enable sounds"), &settings.sounds_enabled);
        gdi::BeginDisabled(!settings.sounds_enabled);
        Theme::Checkbox(T("Download complete"), &settings.sound_complete);
        Theme::Checkbox(T("Download failed"), &settings.sound_fail);
        Theme::Checkbox(T("Queue processing started / stopped"), &settings.sound_queue);
        gdi::EndDisabled();
        gdi::AddSpace();
        if (Theme::Button(T("Test sound"), GdiPoint(110, 30))) util::play_sound("SystemAsterisk");
    } else if (opt_tab == 9) {
        gdi::AlignText();
        gdi::Label(T("Interface language"));
        gdi::SameRow(180);
        static std::vector<std::string> lang_names;
        static std::vector<const char*> lang_ptrs;
        if (lang_names.empty()) {
            lang_names.push_back(T("System default"));
            for (int i = 0; i < i18n::kLanguageCount; i++) lang_names.push_back(i18n::kLanguages[i].native);
            for (auto& n : lang_names) lang_ptrs.push_back(n.c_str());
        }
        int li = 0;
        std::string cur = i18n::normalize_code(settings.language);
        for (int i = 0; i < i18n::kLanguageCount; i++) if (cur == i18n::kLanguages[i].code) li = i + 1;
        gdi::SetItemWidth(260);
        if (Theme::Combo("##lang", &li, lang_ptrs.data(), (int)lang_ptrs.size())) {
            settings.language = li == 0 ? "" : i18n::kLanguages[li - 1].code;
            i18n::set_language(settings.language);
            Theme::reload_fonts();
            cmd_save();
        }
        gdi::AddSpace();
        Theme::TextMuted(T("Dates are shown as YYYY-MM-DD HH:MM. Sizes use 1 KB = 1024 bytes."));
    } else if (opt_tab == 10) {
        Theme::SectionTitle(T("Archives"));
        gdi::AddSpace();
        Theme::TextMuted(T("Automatic archive extraction is not available in this build."));
        gdi::AddSpace();
        Theme::TextMuted(T("Downloaded archives are saved to the Compressed folder and can be opened with any archive tool."));
    } else if (opt_tab == 11) {
        Theme::SectionTitle(T("Torrent"));
        gdi::AddSpace();
        Theme::Checkbox(T("Accept incoming connections"), &settings.torrent_listen);
        gdi::AlignText();
        gdi::Label(T("Torrent port"));
        gdi::SameRow(360);
        InputIntStyled("##t_port", &settings.torrent_port, 100, 0, 65535);
        gdi::SameRow();
        Theme::TextMuted("%s", T("0 = any free port"));
        Theme::Checkbox(T("Find peers through the DHT"), &settings.torrent_dht);
        Theme::Checkbox(T("Find peers on the local network"), &settings.torrent_lsd);
        Theme::Checkbox(T("Keep sharing after the download finishes"), &settings.torrent_seed);
        gdi::BeginDisabled(!settings.torrent_seed);
        gdi::AlignText();
        gdi::Label(T("Stop at a share ratio"));
        gdi::SameRow(360);
        InputDoubleStyled("##t_ratio", &settings.torrent_ratio, 100, 0.0, 1000.0);
        gdi::SameRow();
        Theme::TextMuted("%s", T("0 = no limit"));
        gdi::AlignText();
        gdi::Label(T("Stop after a sharing time"));
        gdi::SameRow(360);
        InputIntStyled("##t_seed_min", &settings.torrent_seed_minutes, 100, 0, 1000000);
        gdi::SameRow();
        gdi::Label(T("minutes"));
        gdi::SameRow();
        Theme::TextMuted("%s", T("0 = no limit"));
        gdi::EndDisabled();
        gdi::AddSpace();
        gdi::AlignText();
        gdi::Label(T("Upload limit"));
        gdi::SameRow(360);
        InputIntStyled("##t_up", &settings.torrent_upload_kbps, 100, 0, 10000000);
        gdi::SameRow();
        gdi::Label(T("KBytes/sec"));
        gdi::SameRow();
        Theme::TextMuted("%s", T("0 = no limit"));
        gdi::AlignText();
        gdi::Label(T("Maximum number of peers for each torrent"));
        gdi::SameRow(360);
        InputIntStyled("##t_peers", &settings.torrent_max_peers, 100, 1, 500);
        Theme::Checkbox(T("Download in order"), &settings.torrent_in_order);
        Theme::Checkbox(T("Create a folder for each torrent"), &settings.torrent_create_folder);
        gdi::AlignText();
        gdi::Label(T("Excluded file names"));
        Theme::Edit("##t_excl", settings.torrent_excluded, GdiPoint(360, 28));
        Theme::TextMuted(T("Files matching these names start unticked, for example: *.exe *.lnk"));
    }
    gdi::PopTheme();
    gdi::EndGroup();

    gdi::SetPos(GdiPoint(ww - 16 - 180, 620 - 46));
    if (Theme::AccentButton(T("OK"), GdiPoint(84, 32))) {
        cmd_apply_settings();
        close_modal();
        end_modal();
        return;
    }
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(84, 32))) {
        settings = opt_backup;
        engine.apply_settings(settings);
        update_dark_theme();
        close_modal();
        end_modal();
        return;
    }
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) {
        settings = opt_backup;
        engine.apply_settings(settings);
        update_dark_theme();
        close_modal();
    }
    end_modal();
}

// ---------------- Scheduler ----------------

void App::draw_scheduler() {
    bool open = true;
    if (!begin_modal("##dlg_scheduler", T("Scheduler"), GdiPoint(720, 620), &open)) return;
    float ww = gdi::GetPanelWidth();
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint wp = gdi::GetPanelPos();
    // left queue list
    GdiPoint la(16, 54), lb(200, 560 - 56);
    dl->AddRectFilled(GdiPoint(wp.x + la.x, wp.y + la.y), GdiPoint(wp.x + lb.x, wp.y + lb.y), Theme::C.card, 6.0f);
    dl->AddRect(GdiPoint(wp.x + la.x, wp.y + la.y), GdiPoint(wp.x + lb.x, wp.y + lb.y), Theme::C.card_border, 6.0f);
    auto queues = engine.queues();
    float qy = 62;
    for (size_t i = 0; i < queues.size(); i++) {
        gdi::SetPos(GdiPoint(22, qy));
        bool sel = (int)i == sched_sel;
        if (gdi::ListItem(queues[i].c_str(), sel, 0, GdiPoint(170, 24))) sched_sel = (int)i;
        qy += 26;
    }
    gdi::SetPos(GdiPoint(22, qy));
    if (gdi::ListItem(T("Download limits"), sched_sel == (int)queues.size(), 0, GdiPoint(170, 24))) sched_sel = (int)queues.size();
    gdi::SetPos(GdiPoint(22, 560 - 90));
    if (Theme::Button(T("New queue"), GdiPoint(82, 28))) { queue_name_input.clear(); confirm_return = Modal::Scheduler; modal = Modal::QueueName; end_modal(); return; }
    gdi::SameRow();
    bool can_del = sched_sel < (int)queues.size() && queues[sched_sel] != "Main download queue";
    if (Theme::Button(T("Delete"), GdiPoint(70, 28), false, !can_del)) {
        engine.remove_queue(queues[sched_sel]);
        sched_sel = 0;
    }

    // right panel
    float rx = 216;
    float rw = ww - rx - 16;
    gdi::SetPos(GdiPoint(rx, 54));
    gdi::PushFont(Theme::font_semibold);
    std::string qname = sched_sel < (int)queues.size() ? queues[sched_sel] : "Download limits";
    gdi::Label(qname.c_str());
    gdi::PopFont();
    gdi::SetPos(GdiPoint(rx, 82));
    gdi::BeginGroup("##sched_body", GdiPoint(rw, 560 - 82 - 56), false);
    gdi::PushTheme(GdiVar_ItemSpacing, GdiPoint(8, 8));
    if (sched_sel >= (int)queues.size()) {
        Theme::Checkbox(T("Download limits"), &settings.limit_enabled);
        gdi::BeginDisabled(!settings.limit_enabled);
        gdi::AlignText();
        gdi::Label(T("Download no more than"));
        gdi::SameRow();
        InputIntStyled("##s_lim_mb", &settings.limit_mb, 104, 1, 1000000);
        gdi::SameRow();
        gdi::Label(T("MBytes every"));
        gdi::SameRow();
        InputIntStyled("##s_lim_h", &settings.limit_hours, 84, 1, 1000);
        gdi::SameRow();
        gdi::Label(T("hours"));
        gdi::EndDisabled();
        Theme::TextMuted(T("When the limit is reached, the main queue stops until the next period."));
    } else {
        Theme::Checkbox(T("Enable scheduler"), &settings.sched_enabled);
        gdi::AddSpace();
        Theme::Checkbox(T("Start download on Instant Download Manager startup"), &settings.sched_start_on_app);
        gdi::AddSpace();
        Theme::Checkbox(T("Start download at"), &settings.sched_start_at);
        gdi::SameRow(220);
        gdi::BeginDisabled(!settings.sched_start_at);
        InputIntStyled("##s_sh", &settings.sched_start_hour, 84, 0, 23);
        gdi::SameRow();
        gdi::Label(T(":"));
        gdi::SameRow();
        InputIntStyled("##s_sm", &settings.sched_start_min, 84, 0, 59);
        gdi::EndDisabled();
        gdi::BeginDisabled(!settings.sched_start_at);
        static const char* days[] = {T("Sunday"), T("Monday"), T("Tuesday"), T("Wednesday"), T("Thursday"), T("Friday"), T("Saturday")};
        for (int i = 0; i < 7; i++) {
            bool on = (settings.sched_days_mask & (1 << i)) != 0;
            if (i % 4 != 0) gdi::SameRow();
            if (Theme::Checkbox(days[i], &on)) {
                if (on) settings.sched_days_mask |= (1 << i);
                else settings.sched_days_mask &= ~(1 << i);
            }
        }
        gdi::EndDisabled();
        gdi::AddSpace();
        Theme::Checkbox(T("Stop download at"), &settings.sched_stop_at);
        gdi::SameRow(220);
        gdi::BeginDisabled(!settings.sched_stop_at);
        InputIntStyled("##s_eh", &settings.sched_stop_hour, 84, 0, 23);
        gdi::SameRow();
        gdi::Label(T(":"));
        gdi::SameRow();
        InputIntStyled("##s_em", &settings.sched_stop_min, 84, 0, 59);
        gdi::EndDisabled();
        gdi::AddSpace();
        Theme::Checkbox(T("Number of retries for each file if downloading failed"), &settings.sched_retries);
        gdi::SameRow(360);
        gdi::BeginDisabled(!settings.sched_retries);
        InputIntStyled("##s_retries", &settings.sched_retry_count, 84, 0, 100);
        gdi::EndDisabled();
        gdi::AddSpace();
        Theme::Checkbox(T("Open the following file when done"), &settings.sched_open_file);
        gdi::SetItemWidth(rw - 60);
        Theme::Edit("##s_open", settings.sched_open_path, GdiPoint(rw - 60, 28), !settings.sched_open_file);
        gdi::SameRow();
        if (Theme::Button(T("..."), GdiPoint(40, 28), false, !settings.sched_open_file)) {
            std::string f = util::browse_open_file(hwnd, T("Open when done"), L"All files (*.*)\0*.*\0");
            if (!f.empty()) settings.sched_open_path = f;
        }
        gdi::AddSpace();
        Theme::Checkbox(T("Exit Instant Download Manager when done"), &settings.sched_exit_when_done);
        Theme::Checkbox(T("Turn off computer when done"), &settings.sched_shutdown);
        gdi::AddSpace();
        Theme::TextMuted(T("The scheduler checks the time every second while the program runs."));
    }
    gdi::PopTheme();
    gdi::EndGroup();

    gdi::SetPos(GdiPoint(rx, 560 - 44));
    if (Theme::Button(T("Start now"), GdiPoint(90, 30))) cmd_start_queue(qname);
    gdi::SameRow();
    if (Theme::Button(T("Stop"), GdiPoint(70, 30))) cmd_stop_queue(qname);
    gdi::SetPos(GdiPoint(ww - 16 - 170, 560 - 44));
    if (Theme::AccentButton(T("Apply"), GdiPoint(80, 30))) { cmd_apply_settings(); }
    gdi::SameRow();
    if (Theme::Button(T("Close"), GdiPoint(80, 30))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Grabber ----------------

void App::draw_grabber() {
    bool open = true;
    if (!begin_modal("##dlg_grabber", T("Link grabber"), GdiPoint(680, 600), &open)) return;
    float ww = gdi::GetPanelWidth();
    if (grab_fetching && grab_done.load()) {
        std::lock_guard<std::mutex> lk(grab_mutex);
        grab_fetching = false;
        if (!grab_fetch_error.empty()) grab_error = grab_fetch_error;
        else if (grab_links.empty()) grab_error = T("No links found on the page");
    }
    // tabs
    gdi::SetPos(GdiPoint(16, 48));
    if (TabButton(T("Links"), grab_tab == 0, 90)) grab_tab = 0;
    gdi::SetPos(GdiPoint(110, 48));
    if (TabButton(T("Batch download"), grab_tab == 1, 150)) grab_tab = 1;

    if (grab_tab == 0) {
        gdi::SetPos(GdiPoint(16, 90));
        Theme::TextMuted(T("%s"), grab_source.c_str());
        gdi::SetPos(GdiPoint(16, 112));
        gdi::AlignText();
        gdi::Label(T("Address"));
        gdi::SameRow(80);
        gdi::SetItemWidth(360);
        Theme::Edit("##grab_url", grab_url, GdiPoint(360, 28));
        gdi::SameRow();
        static const char* filters[] = {T("All files"), T("Archives"), T("Documents"), T("Music"), T("Programs"), T("Video"), T("Images")};
        gdi::SetItemWidth(110);
        Theme::Combo("##grab_filter", &grab_filter_idx, filters, 7);
        gdi::SameRow();
        if (Theme::AccentButton(grab_fetching ? T("Fetching...") : T("Fetch"), GdiPoint(80, 28), grab_fetching)) cmd_grabber_fetch();
        if (!grab_error.empty()) {
            gdi::SetPos(GdiPoint(16, 144));
            Theme::TextColored(Theme::C.error, T("%s"), grab_error.c_str());
        }
        // links table
        GdiPoint tp(16, 166);
        GdiPoint ts(ww - 32, 250);
        GdiCanvas* dl = gdi::Canvas();
        GdiPoint wp = gdi::GetPanelPos();
        dl->AddRectFilled(GdiPoint(wp.x + tp.x, wp.y + tp.y), GdiPoint(wp.x + tp.x + ts.x, wp.y + tp.y + ts.y), Theme::C.list, 6.0f);
        dl->AddRect(GdiPoint(wp.x + tp.x, wp.y + tp.y), GdiPoint(wp.x + tp.x + ts.x, wp.y + tp.y + ts.y), Theme::C.card_border, 6.0f);
        gdi::SetPos(GdiPoint(tp.x + 8, tp.y + 6));
        gdi::BeginGroup("##grab_list", GdiPoint(ts.x - 16, ts.y - 12), false);
        if (grab_fetching) {
            Theme::TextMuted(T("Reading the page..."));
        } else if (grab_links.empty()) {
            Theme::TextMuted(T("No links yet. Enter a page address and press Fetch."));
        }
        int selected_count = 0;
        for (size_t i = 0; i < grab_links.size(); i++) {
            auto& l = grab_links[i];
            gdi::PushId((int)i);
            Theme::Checkbox(T("##sel"), &l.selected);
            gdi::SameRow();
            IconTex* tex = Theme::icon(Model::file_type_icon(l.name));
            if (tex) { gdi::DrawImage(tex->tex, GdiPoint(16, 16)); gdi::SameRow(); }
            gdi::ListItem(l.name.c_str(), false, GdiSelect_AllowDoubleClick);
            if (gdi::IsHovered()) gdi::SetTooltip("%s", l.url.c_str());
            gdi::SameRow(ts.x - 190);
            Theme::TextMuted(T("%s"), l.size_text.c_str());
            gdi::SameRow(ts.x - 90);
            Theme::TextColored(Theme::C.success, T("%s"), l.status.c_str());
            gdi::PopId();
            if (l.selected) selected_count++;
        }
        gdi::EndGroup();
        gdi::SetPos(GdiPoint(16, 424));
        Theme::TextMuted(T("%d of %d selected"), selected_count, (int)grab_links.size());
        gdi::SameRow(ww - 16 - 190);
        if (Theme::Button(T("Check all"), GdiPoint(90, 26))) for (auto& l : grab_links) l.selected = true;
        gdi::SameRow();
        if (Theme::Button(T("Uncheck all"), GdiPoint(90, 26))) for (auto& l : grab_links) l.selected = false;
        // package
        gdi::SetPos(GdiPoint(16, 460));
        gdi::AlignText();
        gdi::Label(T("Package name"));
        gdi::SameRow(110);
        Theme::Edit("##grab_pkg", grab_package, GdiPoint(200, 28));
        gdi::SameRow();
        gdi::Label(T("Save to"));
        gdi::SameRow();
        Theme::Edit("##grab_dir", grab_save_dir, GdiPoint(230, 28));
        gdi::SameRow();
        if (Theme::Button(T("..."), GdiPoint(40, 28))) {
            std::string d = util::browse_folder(hwnd, grab_save_dir.empty() ? settings.default_dir : grab_save_dir);
            if (!d.empty()) grab_save_dir = d;
        }
        gdi::SetPos(GdiPoint(16, 498));
        gdi::AlignText();
        gdi::Label(T("Queue"));
        gdi::SameRow(110);
        auto qs = engine.queues();
        std::vector<const char*> qptrs;
        int qidx = 0;
        for (size_t i = 0; i < qs.size(); i++) { qptrs.push_back(qs[i].c_str()); if (qs[i] == grab_queue) qidx = (int)i; }
        gdi::SetItemWidth(220);
        if (Theme::Combo("##grab_queue", &qidx, qptrs.data(), (int)qptrs.size())) grab_queue = qs[qidx];
        gdi::SetPos(GdiPoint(ww - 16 - 260, 600 - 44));
        if (Theme::Button(T("Add to queue"), GdiPoint(110, 32))) { cmd_grabber_add(false); if (modal != Modal::Grabber) { end_modal(); return; } }
        gdi::SameRow();
        if (Theme::AccentButton(T("Start"), GdiPoint(70, 32))) { cmd_grabber_add(true); if (modal != Modal::Grabber) { end_modal(); return; } }
        gdi::SameRow();
        if (Theme::Button(T("Cancel"), GdiPoint(70, 32))) open = false;
    } else {
        // batch download tab
        gdi::SetPos(GdiPoint(16, 100));
        if (Radio(T("URL template with wildcard (*)"), batch_mode == 0)) batch_mode = 0;
        gdi::SameRow(260);
        if (Radio(T("List of URLs"), batch_mode == 1)) batch_mode = 1;
        gdi::SetPos(GdiPoint(16, 140));
        if (batch_mode == 0) {
            gdi::AlignText();
            gdi::Label(T("URL template"));
            gdi::SameRow(110);
            Theme::Edit("##gb_tpl", batch_template, GdiPoint(520, 28));
            Theme::TextMuted(T("Example: https://example.com/files/photo[*].jpg"));
            gdi::AddSpace();
            gdi::AlignText();
            gdi::Label(T("From"));
            gdi::SameRow(110);
            Theme::Edit("##gb_from", batch_from, GdiPoint(80, 28));
            gdi::SameRow();
            gdi::Label(T("To"));
            gdi::SameRow();
            Theme::Edit("##gb_to", batch_to, GdiPoint(80, 28));
            gdi::SameRow();
            gdi::Label(T("Digits"));
            gdi::SameRow();
            Theme::Edit("##gb_pad", batch_pad, GdiPoint(60, 28));
        } else {
            gdi::Label(T("Addresses (one per line)"));
            InputMultiline("##gb_list", batch_list, GdiPoint(ww - 32, 280));
        }
        if (!batch_error.empty()) { gdi::AddSpace(); Theme::TextColored(Theme::C.error, T("%s"), batch_error.c_str()); }
        gdi::SetPos(GdiPoint(ww - 16 - 260, 600 - 44));
        if (Theme::Button(T("Add to queue"), GdiPoint(110, 32))) { cmd_batch_add(); if (modal != Modal::Grabber) { end_modal(); return; } }
        gdi::SameRow();
        if (Theme::AccentButton(T("Start"), GdiPoint(70, 32))) { cmd_batch_add(); if (modal != Modal::Grabber) { end_modal(); return; } }
        gdi::SameRow();
        if (Theme::Button(T("Cancel"), GdiPoint(70, 32))) open = false;
    }
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Batch ----------------

void App::draw_batch() {
    bool open = true;
    if (!begin_modal("##dlg_batch", T("Add batch download"), GdiPoint(580, 440), &open)) return;
    float ww = gdi::GetPanelWidth();
    gdi::SetPos(GdiPoint(20, 60));
    if (Radio(T("URL template with wildcard (*)"), batch_mode == 0)) batch_mode = 0;
    gdi::SameRow(280);
    if (Radio(T("List of URLs"), batch_mode == 1)) batch_mode = 1;
    gdi::SetPos(GdiPoint(20, 96));
    if (batch_mode == 0) {
        gdi::AlignText();
        gdi::Label(T("URL template"));
        gdi::SameRow(120);
        Theme::Edit("##b_tpl", batch_template, GdiPoint(420, 30));
        gdi::SetPosX(120);
        Theme::TextMuted(T("Use * where the number goes. Example: https://example.com/file[*].zip"));
        gdi::AddSpace();
        gdi::SetPosX(20);
        gdi::AlignText();
        gdi::Label(T("From"));
        gdi::SameRow(120);
        Theme::Edit("##b_from", batch_from, GdiPoint(90, 30));
        gdi::SameRow();
        gdi::Label(T("To"));
        gdi::SameRow();
        Theme::Edit("##b_to", batch_to, GdiPoint(90, 30));
        gdi::SameRow();
        gdi::Label(T("Digits"));
        gdi::SameRow();
        Theme::Edit("##b_pad", batch_pad, GdiPoint(60, 30));
        // preview
        if (!batch_template.empty() && batch_template.find('*') != std::string::npos) {
            gdi::AddSpace();
            std::string first = util::replace_all(batch_template, "*", batch_from.empty() ? "1" : batch_from);
            std::string last = util::replace_all(batch_template, "*", batch_to.empty() ? "1" : batch_to);
            Theme::TextMuted(T("First: %s"), first.c_str());
            Theme::TextMuted(T("Last:  %s"), last.c_str());
        }
    } else {
        gdi::SetPosX(20);
        gdi::Label(T("Addresses (one per line)"));
        gdi::SetPosX(20);
        InputMultiline("##b_list", batch_list, GdiPoint(ww - 40, 240));
    }
    if (!batch_error.empty()) {
        gdi::SetPos(GdiPoint(20, 440 - 86));
        Theme::TextColored(Theme::C.error, T("%s"), batch_error.c_str());
    }
    gdi::SetPos(GdiPoint(ww - 20 - 270, 440 - 46));
    if (Theme::AccentButton(T("Start"), GdiPoint(84, 32))) { cmd_batch_add(); if (modal != Modal::Batch) { end_modal(); return; } }
    gdi::SameRow();
    if (Theme::Button(T("Add to queue"), GdiPoint(110, 32))) { cmd_batch_add(); if (modal != Modal::Batch) { end_modal(); return; } }
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(76, 32))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Properties ----------------

void App::draw_properties() {
    bool open = true;
    const Download* d = find_item(prop_id);
    if (!d) { modal = Modal::None; return; }
    if (!begin_modal("##dlg_properties", T("Download properties"), GdiPoint(580, 600), &open)) return;
    float ww = gdi::GetPanelWidth();
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint wp = gdi::GetPanelPos();
    IconTex* tex = Theme::icon(Model::file_type_icon(d->file_name));
    if (tex) dl->AddImage(tex->tex, GdiPoint(wp.x + 20, wp.y + 54), GdiPoint(wp.x + 52, wp.y + 86));
    dl->AddText(Theme::font_semibold, Theme::font_semibold->FontSize, GdiPoint(wp.x + 62, wp.y + 58), Theme::C.text, Theme::Ellipsize(Theme::font_semibold, d->file_name, ww - 90).c_str());
    dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(wp.x + 62, wp.y + 80), Theme::C.text_muted, Model::status_text(*d).c_str());
    gdi::SetPos(GdiPoint(20, 100));
    gdi::BeginGroup("##prop_body", GdiPoint(ww - 40, 600 - 100 - 54), false);
    auto row = [&](const char* label, const std::string& value) {
        gdi::PushColor(GdiColor_Text, gdi::ToColorF(Theme::C.text_muted));
        gdi::Label(label);
        gdi::PopColor();
        gdi::SameRow(130);
        gdi::PushColor(GdiColor_Text, gdi::ToColorF(Theme::C.text));
        gdi::LabelWrapped("%s", value.c_str());
        gdi::PopColor();
    };
    row(T("Address"), d->url);
    row(T("Save to"), d->save_dir);
    row(T("File name"), d->file_name);
    row(T("Size"), d->size > 0 ? util::fmt_bytes(d->size) : T("Unknown"));
    row(T("Downloaded"), util::fmt_bytes(d->downloaded_snapshot) + (d->size > 0 ? " (" + std::to_string((int)(d->progress() * 100)) + "%)" : ""));
    row(T("Status"), Model::status_text(*d));
    row(T("Category"), d->category);
    row(T("Queue"), d->queue);
    row(T("Added"), util::fmt_date(d->added_at));
    row(T("Completed"), d->completed_at ? util::fmt_date(d->completed_at) : "-");
    row(T("Resume support"), d->resumable ? T("Yes") : T("No"));
    row(T("Connections"), std::to_string(d->segments.empty() ? d->conn_wanted : (int)d->segments.size()));
    row(T("Average speed"), d->avg_speed > 0.5 ? util::fmt_speed(d->avg_speed) : "-");
    row(T("Active time"), d->active_ms > 0 ? util::fmt_duration(d->active_ms / 1000) : "-");
    if (!d->segments.empty()) {
        gdi::AddSpace();
        Theme::SectionTitle(T("Connections"));
        if (gdi::BeginTable("##segs", 4, GdiTable_Borders | GdiTable_RowBg, GdiPoint(ww - 40, 0))) {
            gdi::TableColumn(T("N."));
            gdi::TableColumn(T("Start"));
            gdi::TableColumn(T("Downloaded"));
            gdi::TableColumn(T("Info"));
            gdi::TableHeader();
            for (size_t i = 0; i < d->segments.size(); i++) {
                auto& s = d->segments[i];
                gdi::TableRow();
                gdi::TableCell(0); gdi::LabelFmt("%d", (int)i + 1);
                gdi::TableCell(1); gdi::Label(util::fmt_bytes(s.start).c_str());
                gdi::TableCell(2); gdi::Label(util::fmt_bytes(s.pos > s.start ? s.pos - s.start : 0).c_str());
                gdi::TableCell(3);
                const char* st = s.state == 2 ? T("Complete") : (s.state == 1 ? T("Receiving data...") : (s.state == 3 ? (s.info.empty() ? T("Error") : s.info.c_str()) : T("Queued")));
                gdi::Label(st);
            }
            gdi::EndTable();
        }
    }
    gdi::EndGroup();
    gdi::SetPos(GdiPoint(20, 600 - 44));
    if (Theme::Button(T("Open file"), GdiPoint(90, 30), false, d->status != (int)DStatus::Complete)) util::open_file(d->final_path());
    gdi::SameRow();
    if (Theme::Button(T("Open folder"), GdiPoint(100, 30))) reveal_download(*d);
    gdi::SameRow();
    if (Theme::Button(T("Copy URL"), GdiPoint(90, 30))) util::clipboard_set(d->url);
    gdi::SetPos(GdiPoint(ww - 20 - 80, 600 - 44));
    if (Theme::AccentButton(T("Close"), GdiPoint(80, 30))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Columns ----------------

void App::draw_columns() {
    bool open = true;
    if (!begin_modal("##dlg_columns", T("Customize URL List"), GdiPoint(380, 520), &open)) return;
    float ww = gdi::GetPanelWidth();
    gdi::SetPos(GdiPoint(20, 58));
    gdi::BeginGroup("##cols_body", GdiPoint(ww - 40, 520 - 58 - 56), false);
    for (int k = 0; k < 17; k++) {
        int i = Model::kColumnOrder[k];
        bool v = settings.col_visible[i];
        if (Theme::Checkbox(Model::column_title(i).c_str(), &v)) {
            settings.col_visible[i] = v;
            cmd_save();
        }
    }
    gdi::EndGroup();
    gdi::SetPos(GdiPoint(20, 520 - 44));
    if (Theme::Button(T("Reset to defaults"), GdiPoint(150, 30))) {
        for (int i = 0; i < 17; i++) {
            settings.col_visible[i] = Model::kDefaultVisible[i] != 0;
            settings.col_width[i] = Model::kDefaultWidths[i];
        }
        cmd_save();
    }
    gdi::SetPos(GdiPoint(ww - 20 - 80, 520 - 44));
    if (Theme::AccentButton(T("Close"), GdiPoint(80, 30))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Statistics ----------------

void App::draw_statistics() {
    bool open = true;
    if (!begin_modal("##dlg_statistics", T("Download statistics"), GdiPoint(480, 400), &open)) return;
    float ww = gdi::GetPanelWidth();
    int complete = 0, active = 0, paused = 0, queued = 0, failed = 0;
    uint64_t total_size = 0;
    for (auto& d : items) {
        if (d.status == (int)DStatus::Complete) complete++;
        else if (d.is_active()) active++;
        else if (d.status == (int)DStatus::Paused) paused++;
        else if (d.status == (int)DStatus::Queued) queued++;
        else if (d.status == (int)DStatus::Error) failed++;
        total_size += d.size;
    }
    gdi::SetPos(GdiPoint(24, 62));
    gdi::BeginGroup("##stats_body", GdiPoint(ww - 48, 400 - 62 - 56), false);
    gdi::PushTheme(GdiVar_ItemSpacing, GdiPoint(8, 10));
    auto row = [&](const char* label, const std::string& value) {
        gdi::PushColor(GdiColor_Text, gdi::ToColorF(Theme::C.text_muted));
        gdi::Label(label);
        gdi::PopColor();
        gdi::SameRow(260);
        gdi::PushFont(Theme::font_semibold);
        gdi::Label(value.c_str());
        gdi::PopFont();
    };
    row(T("Total downloaded (all time)"), util::fmt_bytes(settings.stat_total_bytes));
    row(T("Files completed (all time)"), util::fmt_count(settings.stat_files));
    row(T("Downloads in the list"), std::to_string(items.size()));
    row(T("Completed"), std::to_string(complete));
    row(T("Downloading now"), std::to_string(active));
    row(T("Paused"), std::to_string(paused));
    row(T("Queued"), std::to_string(queued));
    row(T("Failed"), std::to_string(failed));
    row(T("Total size in the list"), util::fmt_bytes(total_size));
    row(T("Current transfer rate"), active > 0 ? util::fmt_speed(engine.total_speed()) : T("0 B/sec"));
    gdi::AddSpace();
    Theme::TextMuted(T("Statistics are kept on this computer only."));
    gdi::PopTheme();
    gdi::EndGroup();
    gdi::SetPos(GdiPoint(24, 400 - 44));
    if (Theme::Button(T("Reset statistics"), GdiPoint(140, 30))) {
        settings.stat_total_bytes = 0;
        settings.stat_files = 0;
        settings.stat_sessions = 0;
        cmd_save();
    }
    gdi::SetPos(GdiPoint(ww - 24 - 80, 400 - 44));
    if (Theme::AccentButton(T("Close"), GdiPoint(80, 30))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Language ----------------

void App::draw_language() {
    bool open = true;
    if (!begin_modal("##dlg_language", T("Language"), GdiPoint(440, 520), &open)) return;
    float ww = gdi::GetPanelWidth();
    gdi::SetPos(GdiPoint(16, 54));
    if (lang_focus) { gdi::FocusNext(); lang_focus = false; }
    Theme::Edit("##lang_search", lang_filter, GdiPoint(ww - 32, 32));
    gdi::SetPos(GdiPoint(16, 94));
    gdi::BeginGroup("##lang_list", GdiPoint(ww - 32, 520 - 94 - 58), true);
    std::string filter = util::lower(util::trim(lang_filter));
    struct Row { std::string code; std::string native; std::string english; };
    std::vector<Row> rows;
    rows.push_back({"", T("System default"), i18n::system_code()});
    for (int i = 0; i < i18n::kLanguageCount; i++) {
        const LanguageInfo& l = i18n::kLanguages[i];
        if (!filter.empty()) {
            std::string hay = util::lower(std::string(l.code) + " " + l.english + " " + l.native);
            if (hay.find(filter) == std::string::npos) continue;
        }
        rows.push_back({l.code, l.native, l.english});
    }
    int sel_idx = -1;
    for (size_t i = 0; i < rows.size(); i++) if (rows[i].code == lang_selected) sel_idx = (int)i;
    if (sel_idx < 0 && !rows.empty()) sel_idx = 0;
    bool apply = false;
    float row_h = 34.0f;
    for (size_t i = 0; i < rows.size(); i++) {
        gdi::PushId((int)i);
        bool sel = (int)i == sel_idx;
        GdiPoint p = gdi::GetScreenPos();
        float w = gdi::GetAvail().x;
        if (gdi::ListItem("##langrow", sel, 0, GdiPoint(w, row_h))) {
            lang_selected = rows[i].code;
            sel_idx = (int)i;
        }
        if (gdi::IsHovered() && gdi::MouseDoubleClicked(GdiMouse_Left)) {
            lang_selected = rows[i].code;
            apply = true;
        }
        GdiCanvas* dl = gdi::Canvas();
        if (sel) dl->AddRectFilled(p, GdiPoint(p.x + w, p.y + row_h), Theme::C.accent_soft, 5.0f);
        GdiColor tc = sel ? Theme::C.accent : Theme::C.text;
        dl->AddText(Theme::font_ui, Theme::font_ui->FontSize, GdiPoint(p.x + 10, p.y + (row_h - Theme::font_ui->FontSize) * 0.5f), tc, rows[i].native.c_str());
        if (rows[i].code.empty()) {
            std::string sys = std::string(T("System default")) + " (" + rows[i].english + ")";
            float sw = Theme::MeasureText(Theme::font_small, sys.c_str()).x;
            dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(p.x + w - sw - 10, p.y + (row_h - Theme::font_small->FontSize) * 0.5f), Theme::C.text_muted, sys.c_str());
        } else if (rows[i].english != rows[i].native) {
            float sw = Theme::MeasureText(Theme::font_small, rows[i].english.c_str()).x;
            dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(p.x + w - sw - 10, p.y + (row_h - Theme::font_small->FontSize) * 0.5f), Theme::C.text_muted, rows[i].english.c_str());
        }
        gdi::PopId();
    }
    if (lang_scroll_to_sel && sel_idx >= 0) {
        gdi::SetScroll(std::max(0.0f, sel_idx * (row_h + gdi::Theme().ItemSpacing.y) - 40.0f));
        lang_scroll_to_sel = false;
    }
    gdi::EndGroup();
    if (gdi::KeyPressed(GdiKey_DownArrow, true) && !rows.empty()) {
        sel_idx = std::min((int)rows.size() - 1, sel_idx + 1);
        lang_selected = rows[sel_idx].code;
        lang_scroll_to_sel = true;
    }
    if (gdi::KeyPressed(GdiKey_UpArrow, true) && !rows.empty()) {
        sel_idx = std::max(0, sel_idx - 1);
        lang_selected = rows[sel_idx].code;
        lang_scroll_to_sel = true;
    }
    if (gdi::KeyPressed(GdiKey_Enter, false)) apply = true;
    gdi::SetPos(GdiPoint(ww - 16 - 180, 520 - 46));
    if (Theme::AccentButton(T("OK"), GdiPoint(84, 32))) apply = true;
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(84, 32))) open = false;
    if (apply) {
        settings.language = lang_selected;
        i18n::set_language(settings.language);
        Theme::reload_fonts();
        cmd_save();
        close_modal();
        end_modal();
        return;
    }
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- About / Shortcuts ----------------

void App::draw_about() {
    bool open = true;
    if (!begin_modal("##dlg_about", T("About Instant Download Manager"), GdiPoint(540, 460), &open)) return;
    float ww = gdi::GetPanelWidth();
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint wp = gdi::GetPanelPos();
    GdiImage ic = Theme::app_icon_tex();
    if (ic) dl->AddImage(ic, GdiPoint(wp.x + 24, wp.y + 58), GdiPoint(wp.x + 88, wp.y + 122));
    dl->AddText(Theme::font_h1, Theme::font_h1->FontSize, GdiPoint(wp.x + 104, wp.y + 64), Theme::C.text, "Instant Download Manager");
    dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(wp.x + 104, wp.y + 94), Theme::C.text_muted, T("Version 1.0.0"));
    gdi::SetPos(GdiPoint(24, 140));
    gdi::BeginGroup("##about_body", GdiPoint(ww - 48, 460 - 140 - 56), false);
    gdi::PushTheme(GdiVar_ItemSpacing, GdiPoint(8, 8));
    gdi::LabelWrapped(T("A fast, lightweight download manager for Windows with multi-connection downloads, queues, a scheduler, a link grabber and batch downloads."));
    gdi::AddSpace();
    gdi::PushColor(GdiColor_Text, gdi::ToColorF(Theme::C.text_muted));
    gdi::LabelWrapped(T("Built with C++ and GDI+, compiled with Zig 0.13.0."));
    gdi::LabelWrapped(T("Layout and feature icons follow Mister Download Manager (GPL-3.0): Lucide icons (ISC licence) and the Luna icon set."));
    gdi::LabelWrapped(T("Application icon provided by the user; interface design is original to Instant Download Manager."));
    gdi::AddSpace();
    gdi::LabelWrapped(T("Instant Download Manager is an independent program and is not affiliated with, or endorsed by, Internet Download Manager or its maker."));
    gdi::PopColor();
    gdi::PopTheme();
    gdi::EndGroup();
    gdi::SetPos(GdiPoint(ww - 24 - 80, 460 - 44));
    if (Theme::AccentButton(T("Close"), GdiPoint(80, 30))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

void App::draw_shortcuts() {
    bool open = true;
    if (!begin_modal("##dlg_shortcuts", T("Keyboard shortcuts"), GdiPoint(460, 440), &open)) return;
    float ww = gdi::GetPanelWidth();
    gdi::SetPos(GdiPoint(24, 60));
    gdi::BeginGroup("##sc_body", GdiPoint(ww - 48, 440 - 60 - 56), false);
    static const char* keys[][2] = {
        {"Ctrl+N", T("Add new download")},
        {"Ctrl+O", T("Options")},
        {"Ctrl+F", T("Find in the download list")},
        {"F3", T("Find next")},
        {"Ctrl+A", T("Select all downloads")},
        {"Del", T("Remove the selected downloads")},
        {"Enter", T("Open the selected file or its progress window")},
        {"Alt+P", T("Show or hide the preview pane")},
        {"Alt+F4", T("Exit")},
        {"Double-click", T("Open File Properties")},
        {"Right-click", T("Context menu")},
    };
    if (gdi::BeginTable("##sc", 2, GdiTable_RowBg | GdiTable_BordersInnerH, GdiPoint(ww - 48, 0))) {
        for (auto& k : keys) {
            gdi::TableRow();
            gdi::TableCell(0);
            gdi::PushFont(Theme::font_semibold);
            gdi::Label(k[0]);
            gdi::PopFont();
            gdi::TableCell(1);
            gdi::Label(k[1]);
        }
        gdi::EndTable();
    }
    gdi::EndGroup();
    gdi::SetPos(GdiPoint(ww - 24 - 80, 440 - 44));
    if (Theme::AccentButton(T("Close"), GdiPoint(80, 30))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Speed limiter ----------------

void App::draw_speed_limiter() {
    bool open = true;
    if (!begin_modal("##dlg_limiter", T("Speed Limiter"), GdiPoint(400, 230), &open)) return;
    float ww = gdi::GetPanelWidth();
    gdi::SetPos(GdiPoint(24, 64));
    Theme::Checkbox(T("Turn on speed limiter"), &limiter_on_tmp);
    gdi::SetPos(GdiPoint(24, 104));
    gdi::AlignText();
    gdi::Label(T("Limit (KBytes/sec)"));
    gdi::SameRow(180);
    InputIntStyled("##lim_kbps", &limiter_kbps_tmp, 100, 1, 10000000);
    gdi::SetPos(GdiPoint(24, 144));
    Theme::TextMuted(T("Applies to all downloads together."));
    gdi::SetPos(GdiPoint(ww - 24 - 170, 230 - 44));
    if (Theme::AccentButton(T("OK"), GdiPoint(80, 30))) {
        settings.speed_limit_on = limiter_on_tmp;
        settings.speed_limit_kbps = limiter_kbps_tmp;
        cmd_apply_settings();
        close_modal();
        end_modal();
        return;
    }
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(80, 30))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Add Torrent (bencode metadata + web seeds) ----------------

struct BVal {
    enum Type { Int, Str, List, Dict } type = Int;
    long long i = 0;
    std::string s;
    std::vector<BVal> list;
    std::map<std::string, BVal> dict;
};

static bool bdecode(const std::string& data, size_t& pos, BVal& out, int depth = 0) {
    if (pos >= data.size() || depth > 32) return false;
    char c = data[pos];
    if (c == 'i') {
        pos++;
        size_t e = data.find('e', pos);
        if (e == std::string::npos) return false;
        out.type = BVal::Int;
        out.i = strtoll(data.substr(pos, e - pos).c_str(), nullptr, 10);
        pos = e + 1;
        return true;
    }
    if (c == 'l') {
        pos++;
        out.type = BVal::List;
        while (pos < data.size() && data[pos] != 'e') {
            BVal v;
            if (!bdecode(data, pos, v, depth + 1)) return false;
            out.list.push_back(std::move(v));
        }
        if (pos >= data.size()) return false;
        pos++;
        return true;
    }
    if (c == 'd') {
        pos++;
        out.type = BVal::Dict;
        while (pos < data.size() && data[pos] != 'e') {
            BVal k;
            if (!bdecode(data, pos, k, depth + 1) || k.type != BVal::Str) return false;
            BVal v;
            if (!bdecode(data, pos, v, depth + 1)) return false;
            out.dict[k.s] = std::move(v);
        }
        if (pos >= data.size()) return false;
        pos++;
        return true;
    }
    if (c >= '0' && c <= '9') {
        size_t colon = data.find(':', pos);
        if (colon == std::string::npos) return false;
        size_t len = (size_t)strtoull(data.substr(pos, colon - pos).c_str(), nullptr, 10);
        if (colon + 1 + len > data.size()) return false;
        out.type = BVal::Str;
        out.s = data.substr(colon + 1, len);
        pos = colon + 1 + len;
        return true;
    }
    return false;
}

// ---------------- Add Torrent ----------------

static std::string tfmt(const char* tmpl, const std::vector<std::pair<std::string, std::string>>& vals) {
    std::string s = tmpl ? tmpl : "";
    for (auto& kv : vals) {
        std::string key = "{" + kv.first + "}";
        size_t pos = 0;
        while ((pos = s.find(key, pos)) != std::string::npos) { s.replace(pos, key.size(), kv.second); pos += kv.second.size(); }
    }
    return s;
}

static void draw_spinner(GdiCanvas* dl, GdiPoint c, float r, GdiColor col) {
    float t = (float)gdi::Now();
    float a0 = t * 5.0f;
    dl->PathArcTo(c, r, a0, a0 + 4.4f, 20);
    dl->PathStroke(col, 0, 2.2f);
}

static bool tri_checkbox(const char* id, int state, float box = 17.0f) {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint p = gdi::GetScreenPos();
    gdi::PushId(id);
    gdi::HitArea("##cb", GdiPoint(box, box));
    gdi::PopId();
    bool hov = gdi::IsHovered();
    bool clicked = gdi::IsClicked();
    GdiPoint a = p, b = GdiPoint(p.x + box, p.y + box);
    GdiColor bg = state == 2 ? Theme::C.accent_button : (state == 1 ? Theme::C.accent_soft : (hov ? Theme::C.button_hot : Theme::C.field));
    GdiColor border = state > 0 ? Theme::C.accent_button : (hov ? Theme::C.field_focus : Theme::C.field_border);
    dl->AddRectFilled(a, b, bg, 4.0f);
    dl->AddRect(a, b, border, 4.0f, 0, 1.0f);
    if (state == 2) {
        GdiColor ck = Theme::C.accent_button_text;
        dl->AddLine(GdiPoint(a.x + box * 0.22f, a.y + box * 0.52f), GdiPoint(a.x + box * 0.43f, a.y + box * 0.72f), ck, 2.0f);
        dl->AddLine(GdiPoint(a.x + box * 0.43f, a.y + box * 0.72f), GdiPoint(a.x + box * 0.78f, a.y + box * 0.30f), ck, 2.0f);
    } else if (state == 1) {
        dl->AddLine(GdiPoint(a.x + box * 0.25f, a.y + box * 0.5f), GdiPoint(a.x + box * 0.75f, a.y + box * 0.5f), Theme::C.accent_button, 2.0f);
    }
    return clicked;
}

static bool wildcard_match(const std::string& pat, const std::string& str) {
    size_t p = 0, s = 0, star = std::string::npos, mark = 0;
    while (s < str.size()) {
        if (p < pat.size() && (pat[p] == '?' || std::tolower((unsigned char)pat[p]) == std::tolower((unsigned char)str[s]))) { p++; s++; }
        else if (p < pat.size() && pat[p] == '*') { star = p++; mark = s; }
        else if (star != std::string::npos) { p = star + 1; s = ++mark; }
        else return false;
    }
    while (p < pat.size() && pat[p] == '*') p++;
    return p == pat.size();
}

void App::torrent_apply_excluded() {
    if (!torrent_has_meta) return;
    std::string ex = util::trim(settings.torrent_excluded);
    if (ex.empty()) return;
    std::vector<std::string> pats;
    for (char sep : {' ', ',', ';'}) {
        for (auto& tok : util::split(ex, sep)) {
            std::string t = util::lower(util::trim(tok));
            if (!t.empty()) pats.push_back(t);
        }
    }
    for (size_t i = 0; i < torrent_meta.files.size() && i < torrent_chosen.size(); i++) {
        if (torrent_meta.files[i].padding) { torrent_chosen[i] = false; continue; }
        std::string base = util::lower(util::path_basename(torrent_meta.files[i].path));
        for (auto& pat : pats) if (wildcard_match(pat, base)) { torrent_chosen[i] = false; break; }
    }
}

void App::torrent_build_tree() {
    torrent_nodes.clear();
    torrent_roots.clear();
    if (!torrent_has_meta) return;
    TorrentNode root;
    root.name = torrent_meta.name;
    root.path = "";
    root.is_dir = !torrent_meta.single_file;
    root.file_idx = torrent_meta.single_file ? 0 : -1;
    root.size = torrent_meta.total_size;
    torrent_nodes.push_back(root);
    torrent_roots.push_back(0);
    if (torrent_meta.single_file) return;
    for (int i = 0; i < (int)torrent_meta.files.size(); i++) {
        auto& f = torrent_meta.files[i];
        if (f.padding) continue;
        std::vector<std::string> parts = util::split(f.path, '/');
        int cur = 0;
        std::string acc;
        for (size_t pi = 0; pi < parts.size(); pi++) {
            std::string part = parts[pi];
            if (part.empty()) continue;
            acc += (acc.empty() ? "" : "/") + part;
            bool last = (pi + 1 == parts.size());
            int found = -1;
            for (int c : torrent_nodes[cur].children) {
                if (torrent_nodes[c].name == part && torrent_nodes[c].is_dir == !last) { found = c; break; }
            }
            if (found < 0) {
                TorrentNode n;
                n.name = part;
                n.path = acc;
                n.is_dir = !last;
                n.file_idx = last ? i : -1;
                n.size = last ? f.size : 0;
                torrent_nodes.push_back(n);
                found = (int)torrent_nodes.size() - 1;
                torrent_nodes[cur].children.push_back(found);
            }
            cur = found;
        }
    }
    for (int i = (int)torrent_nodes.size() - 1; i >= 0; i--) {
        if (torrent_nodes[i].is_dir) {
            uint64_t s = 0;
            for (int c : torrent_nodes[i].children) s += torrent_nodes[c].size;
            torrent_nodes[i].size = s;
        }
    }
}

int App::torrent_node_state(int node) {
    if (node < 0 || node >= (int)torrent_nodes.size()) return 0;
    auto& n = torrent_nodes[node];
    if (!n.is_dir) return (n.file_idx >= 0 && n.file_idx < (int)torrent_chosen.size() && torrent_chosen[n.file_idx]) ? 2 : 0;
    int all = 0, any = 0, total = 0;
    for (int c : n.children) {
        int s = torrent_node_state(c);
        total++;
        if (s == 2) all++;
        if (s > 0) any++;
    }
    if (total == 0) return 0;
    if (all == total) return 2;
    if (any > 0) return 1;
    return 0;
}

void App::torrent_toggle_node(int node, bool value) {
    if (node < 0 || node >= (int)torrent_nodes.size()) return;
    auto& n = torrent_nodes[node];
    if (!n.is_dir) {
        if (n.file_idx >= 0 && n.file_idx < (int)torrent_chosen.size()) torrent_chosen[n.file_idx] = value;
        return;
    }
    for (int c : n.children) torrent_toggle_node(c, value);
}

void App::torrent_set_priority_node(int node, int prio) {
    if (node < 0 || node >= (int)torrent_nodes.size()) return;
    auto& n = torrent_nodes[node];
    if (!n.is_dir) {
        if (n.file_idx >= 0 && n.file_idx < (int)torrent_prio.size()) torrent_prio[n.file_idx] = prio;
        return;
    }
    for (int c : n.children) torrent_set_priority_node(c, prio);
}

void App::cmd_torrent_reset() {
    if (torrent_lookup) torrent_lookup->cancel = true;
    torrent_lookup_running = false;
    torrent_lookup.reset();
    torrent_source.clear();
    torrent_folder = Model::category_dir(settings, "Torrents");
    torrent_folder_edited = false;
    torrent_rename.clear();
    torrent_search.clear();
    torrent_error.clear();
    torrent_meta = TorrentMeta();
    torrent_has_meta = false;
    torrent_from_magnet = false;
    torrent_chosen.clear();
    torrent_prio.clear();
    torrent_nodes.clear();
    torrent_roots.clear();
    torrent_create_subfolder = settings.torrent_create_folder;
    torrent_in_order = settings.torrent_in_order;
    torrent_focus = true;
    torrent_excluded_open = false;
    torrent_excluded_edit = settings.torrent_excluded;
}

void App::cmd_torrent_stop_lookup() {
    if (torrent_lookup) torrent_lookup->cancel = true;
    torrent_lookup_running = false;
}

void App::cmd_torrent_lookup() {
    std::string src = util::trim(torrent_source);
    if (src.empty()) { torrent_error = T("Paste a magnet link or choose a .torrent file"); return; }
    cmd_torrent_stop_lookup();
    torrent_lookup.reset();
    torrent_error.clear();
    torrent_has_meta = false;
    torrent_meta = TorrentMeta();
    torrent_chosen.clear();
    torrent_prio.clear();
    torrent_nodes.clear();
    torrent_roots.clear();
    torrent_rename.clear();
    torrent_search.clear();
    torrent_from_magnet = util::starts_with(util::lower(src), "magnet:");
    if (!torrent_folder_edited) torrent_folder = Model::category_dir(settings, "Torrents");
    if (!torrent_from_magnet) {
        std::string path = src;
        if (path.size() >= 2 && path.front() == '"' && path.back() == '"') path = path.substr(1, path.size() - 2);
        TorrentMeta m;
        std::string err;
        if (!torrent::load_torrent_file(path, m, err)) {
            torrent_error = err.empty() ? T("The torrent file is not valid") : err;
            return;
        }
        torrent_meta = m;
        torrent_has_meta = true;
        torrent_rename = m.name;
        torrent_chosen.assign(m.files.size(), true);
        torrent_prio.assign(m.files.size(), 0);
        for (size_t i = 0; i < m.files.size(); i++) if (m.files[i].padding) torrent_chosen[i] = false;
        torrent_apply_excluded();
        torrent_build_tree();
        return;
    }
    auto st = std::make_shared<TorrentLookupState>();
    torrent_lookup = st;
    torrent_lookup_running = true;
    torrent_lookup_started = gdi::Now();
    Settings cfg = settings;
    std::string magnet = src;
    std::thread([st, magnet, cfg]() {
        TorrentMeta m;
        std::string err;
        bool ok = TorrentManager::lookup_magnet(magnet, cfg, m, err, &st->cancel, &st->progress);
        std::lock_guard<std::mutex> lk(st->mu);
        st->ok = ok;
        st->meta = m;
        st->error = err;
        st->done = true;
    }).detach();
}

void App::cmd_torrent_add(bool start_now) {
    std::string src = util::trim(torrent_source);
    if (!torrent_has_meta) {
        if (!torrent_from_magnet || src.empty()) return;
        cmd_torrent_stop_lookup();
        TorrentMeta m;
        std::string err;
        if (!torrent::parse_magnet(src, m, err)) { torrent_error = err.empty() ? T("The torrent file is not valid") : err; return; }
        torrent_meta = m;
        torrent_has_meta = true;
        torrent_rename = m.name;
        torrent_chosen.assign(m.files.size(), true);
        torrent_prio.assign(m.files.size(), 0);
    }
    std::string folder = util::trim(torrent_folder);
    if (folder.empty()) { torrent_error = T("Choose a folder to save the files in"); return; }
    std::string new_name = util::sanitize_filename(util::trim(torrent_rename));
    if (!new_name.empty() && new_name != torrent_meta.name) {
        if (torrent_meta.single_file && !torrent_meta.files.empty()) torrent_meta.files[0].path = new_name;
        torrent_meta.name = new_name;
    }
    std::vector<TorrentFileInfo> sel = torrent_meta.files;
    int chosen_count = 0;
    for (size_t i = 0; i < sel.size(); i++) {
        sel[i].selected = i < torrent_chosen.size() ? torrent_chosen[i] : true;
        sel[i].priority = i < torrent_prio.size() ? torrent_prio[i] : 0;
        if (sel[i].selected && !sel[i].padding) chosen_count++;
    }
    if (!torrent_meta.files.empty() && chosen_count == 0) { torrent_error = T("Choose at least one file to download"); return; }
    util::ensure_dir(folder);
    Download d;
    d.is_torrent = true;
    d.url = src;
    d.torrent_file = torrent_from_magnet ? "" : src;
    d.file_name = torrent_meta.name;
    d.torrent_name = torrent_meta.name;
    d.category = "Torrents";
    d.save_dir = folder;
    d.size = torrent_meta.total_size;
    d.torrent_subfolder = torrent_create_subfolder;
    d.torrent_in_order = torrent_in_order;
    d.torrent_phase = 0;
    d.status = start_now ? (int)DStatus::Queued : (int)DStatus::Paused;
    d.added_at = time(nullptr);
    d.conn_wanted = settings.connections;
    uint64_t id = engine.add(d);
    std::string tsel;
    for (size_t i = 0; i < sel.size(); i++) tsel += std::to_string(i) + "\t" + (sel[i].selected ? "1" : "0") + "\t" + std::to_string(sel[i].priority) + "\n";
    util::write_text_file(util::path_join(Store::state_dir(), std::to_string(id) + ".tsel"), tsel);
    if (start_now) engine.start(id);
    TorrentManager::instance().set_selection(id, sel);
    selection = {id};
    focused_id = id;
    if (settings.sounds_enabled && settings.sound_queue) util::play_sound("SystemAsterisk");
    close_modal();
}

std::string App::torrent_output_path(const Download& d) const {
    std::string name = d.torrent_name.empty() ? d.file_name : d.torrent_name;
    if (name.empty()) return d.save_dir;
    std::string p = util::path_join(d.save_dir, name);
    if (util::file_exists(p) || util::dir_exists(p)) return p;
    std::string alt = util::path_join(d.save_dir, d.file_name);
    if (util::file_exists(alt) || util::dir_exists(alt)) return alt;
    return p;
}

void App::torrent_poll_lookup() {
    if (torrent_lookup_running && torrent_lookup) {
        std::lock_guard<std::mutex> lk(torrent_lookup->mu);
        if (torrent_lookup->done) {
            torrent_lookup_running = false;
            if (torrent_lookup->ok) {
                torrent_meta = torrent_lookup->meta;
                torrent_has_meta = true;
                torrent_error.clear();
                torrent_rename = torrent_meta.name;
                torrent_chosen.assign(torrent_meta.files.size(), true);
                torrent_prio.assign(torrent_meta.files.size(), 0);
                for (size_t i = 0; i < torrent_meta.files.size(); i++) if (torrent_meta.files[i].padding) torrent_chosen[i] = false;
                torrent_apply_excluded();
                torrent_build_tree();
                if (!torrent_folder_edited) torrent_folder = Model::category_dir(settings, "Torrents");
            } else {
                torrent_error = torrent_lookup->error.empty() ? T("Could not get the file list from peers") : torrent_lookup->error;
            }
        }
    }
}

void App::draw_add_torrent() {
    bool open = true;
    if (!begin_modal("##dlg_torrent", T("Add Torrent"), GdiPoint(640, 620), &open)) return;
    float ww = gdi::GetPanelWidth();
    float wh = gdi::GetPanelHeight();
    torrent_poll_lookup();
    bool busy = torrent_lookup_running;
    float right = ww - 18.0f;
    float label_x = 18.0f, field_x = 88.0f;

    // Source row
    gdi::SetPos(GdiPoint(label_x, 58));
    gdi::AlignText();
    gdi::Label(T("Torrent"));
    float look_w = 112.0f, browse_w = 34.0f;
    float look_x = right - look_w;
    float browse_x = look_x - 6.0f - browse_w;
    float src_w = browse_x - 6.0f - field_x;
    gdi::SetPos(GdiPoint(field_x, 54));
    if (torrent_focus) { gdi::FocusNext(); torrent_focus = false; }
    bool src_enter = Theme::Edit("##t_source", torrent_source, GdiPoint(src_w, 30), busy, false, GdiEdit_EnterReturnsTrue);
    if (gdi::IsEdited()) torrent_error.clear();
    gdi::SetPos(GdiPoint(browse_x, 54));
    if (Theme::Button(T("..."), GdiPoint(browse_w, 30), false, busy)) {
        std::string p = util::browse_open_file(hwnd, T("Open torrent file"), L"Torrent files (*.torrent)\0*.torrent\0All files (*.*)\0*.*\0");
        if (!p.empty()) {
            torrent_source = p;
            torrent_error.clear();
            cmd_torrent_lookup();
        }
    }
    gdi::SetPos(GdiPoint(look_x, 54));
    if (Theme::AccentButton(busy ? T("Stop") : T("Look up"), GdiPoint(look_w, 30), busy ? false : util::trim(torrent_source).empty())) {
        if (busy) cmd_torrent_stop_lookup();
        else cmd_torrent_lookup();
    }
    if (src_enter && !busy && !util::trim(torrent_source).empty()) cmd_torrent_lookup();

    // Status line
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint wp = gdi::GetPanelPos();
    float status_y = 96.0f;
    if (busy) {
        draw_spinner(dl, GdiPoint(wp.x + 28, wp.y + status_y + 8), 7.0f, Theme::C.accent);
        int secs = (int)(gdi::Now() - torrent_lookup_started);
        std::string msg;
        if (torrent_from_magnet) msg = tfmt(T("Getting the file list from peers...  {n} s"), {{"n", std::to_string(secs)}});
        else msg = T("Reading the torrent...");
        gdi::SetPos(GdiPoint(44, status_y));
        gdi::Label(msg.c_str());
    } else if (!torrent_error.empty()) {
        Theme::DrawIcon("st-error", GdiPoint(wp.x + 20, wp.y + status_y + 1), 16.0f);
        gdi::SetPos(GdiPoint(44, status_y));
        Theme::TextColored(Theme::C.error, "%s", torrent_error.c_str());
    } else if (torrent_has_meta) {
        std::string icon = torrent_meta.single_file ? Model::file_type_icon(torrent_meta.name) : "cat-folder";
        Theme::DrawIcon(icon.c_str(), GdiPoint(wp.x + 20, wp.y + status_y + 1), 16.0f);
        int shown = 0;
        for (auto& f : torrent_meta.files) if (!f.padding) shown++;
        std::string files_txt = std::to_string(shown) + " " + (shown == 1 ? T("file") : T("files"));
        std::string summary = tfmt(T("{name}  ({files}, {size})"), {{"name", torrent_meta.name}, {"files", files_txt}, {"size", util::fmt_bytes(torrent_meta.total_size)}});
        gdi::SetPos(GdiPoint(44, status_y));
        gdi::PushColor(GdiColor_Text, gdi::ToColorF(Theme::C.text));
        gdi::Label(Theme::Ellipsize(gdi::CurrentFont(), summary, right - 44).c_str());
        gdi::PopColor();
    } else {
        gdi::SetPos(GdiPoint(44, status_y));
        Theme::TextMuted("%s", T("Paste a magnet link or choose a .torrent file, then Look up."));
    }

    // Search box
    float search_y = 122.0f;
    gdi::SetPos(GdiPoint(label_x, search_y));
    bool search_changed = Theme::Edit("##t_search", torrent_search, GdiPoint(240, 26), !torrent_has_meta || busy);
    if (torrent_search.empty() && !gdi::IsActive()) {
        GdiPoint sp = gdi::ItemMin();
        dl->AddText(GdiPoint(sp.x + 9, sp.y + 4), Theme::C.text_disabled, T("Search files"));
    }
    if (search_changed) { /* filter applied while drawing */ }

    // File list
    float list_x = label_x, list_y = 154.0f, list_w = right - label_x, list_h = 248.0f;
    GdiPoint lp = gdi::GetScreenPos();
    gdi::SetPos(GdiPoint(list_x, list_y));
    dl->AddRectFilled(GdiPoint(wp.x + list_x, wp.y + list_y), GdiPoint(wp.x + list_x + list_w, wp.y + list_y + list_h), Theme::C.field, 6.0f);
    dl->AddRect(GdiPoint(wp.x + list_x, wp.y + list_y), GdiPoint(wp.x + list_x + list_w, wp.y + list_y + list_h), Theme::C.field_border, 6.0f);
    gdi::SetPos(GdiPoint(list_x + 1, list_y + 1));
    gdi::PushColor(GdiColor_ChildBg, GdiColorF(0, 0, 0, 0));
    gdi::BeginGroup("##t_files", GdiPoint(list_w - 2, list_h - 2), false);
    {
        float row_w = gdi::GetAvail().x;
        float fs = gdi::CurrentFontSize();
        // header
        GdiPoint hp = gdi::GetScreenPos();
        GdiCanvas* cdl = gdi::Canvas();
        cdl->AddText(GdiPoint(hp.x + 10, hp.y + 4), Theme::C.text_muted, T("Name"));
        {
            std::string h = T("Size");
            GdiPoint ts = gdi::MeasureText(h.c_str());
            cdl->AddText(GdiPoint(hp.x + row_w - 134 - ts.x, hp.y + 4), Theme::C.text_muted, h.c_str());
        }
        cdl->AddText(GdiPoint(hp.x + row_w - 118, hp.y + 4), Theme::C.text_muted, T("Priority"));
        cdl->AddLine(GdiPoint(hp.x + 6, hp.y + 25), GdiPoint(hp.x + row_w - 6, hp.y + 25), Theme::C.separator, 1.0f);
        gdi::SetPos(GdiPoint(0, 26));
        if (busy) {
            GdiPoint cp = gdi::GetScreenPos();
            draw_spinner(cdl, GdiPoint(cp.x + row_w * 0.5f, cp.y + 90), 12.0f, Theme::C.accent);
            const char* msg = torrent_from_magnet ? T("Getting the file list from peers...") : T("Reading the file list...");
            GdiPoint ts = gdi::MeasureText(msg);
            cdl->AddText(GdiPoint(cp.x + row_w * 0.5f - ts.x * 0.5f, cp.y + 114), Theme::C.text_muted, msg);
        } else if (!torrent_has_meta) {
            GdiPoint cp = gdi::GetScreenPos();
            const char* t1 = T("No torrent yet");
            const char* t2 = T("Paste a magnet link or choose a .torrent file, then Look up.");
            GdiPoint s1 = gdi::MeasureText(t1), s2 = gdi::MeasureText(t2);
            cdl->AddText(GdiPoint(cp.x + row_w * 0.5f - s1.x * 0.5f, cp.y + 80), Theme::C.text_muted, t1);
            cdl->AddText(GdiPoint(cp.x + row_w * 0.5f - s2.x * 0.5f, cp.y + 104), Theme::C.text_disabled, t2);
        } else if (!torrent_nodes.empty()) {
            std::string q = util::lower(util::trim(torrent_search));
            std::vector<bool> vis(torrent_nodes.size(), false);
            if (q.empty()) {
                for (size_t i = 0; i < vis.size(); i++) vis[i] = true;
            } else {
                for (size_t i = 0; i < torrent_nodes.size(); i++) {
                    if (!torrent_nodes[i].is_dir && util::icontains(torrent_nodes[i].name, q)) vis[i] = true;
                }
                for (int i = (int)torrent_nodes.size() - 1; i >= 0; i--) {
                    if (torrent_nodes[i].is_dir) {
                        for (int c : torrent_nodes[i].children) if (vis[c]) vis[i] = true;
                    }
                }
                for (size_t i = 0; i < torrent_nodes.size(); i++) {
                    if (torrent_nodes[i].is_dir && util::icontains(torrent_nodes[i].name, q)) {
                        std::function<void(int)> mark = [&](int n) {
                            vis[n] = true;
                            for (int c : torrent_nodes[n].children) mark(c);
                        };
                        mark((int)i);
                    }
                }
            }
            const char* prio_items[] = {T("Normal"), T("High"), T("Maximum"), T("Skip")};
            float y = 26.0f;
            std::function<void(int, int)> draw_node = [&](int idx, int depth) {
                if (idx < 0 || idx >= (int)torrent_nodes.size() || !vis[idx]) return;
                TorrentNode& n = torrent_nodes[idx];
                gdi::SetPos(GdiPoint(0, y));
                GdiPoint rp = gdi::GetScreenPos();
                gdi::PushId(idx);
                gdi::HitArea("##row", GdiPoint(row_w, 26));
                bool hov = gdi::IsHovered();
                if (hov) cdl->AddRectFilled(GdiPoint(rp.x + 2, rp.y), GdiPoint(rp.x + row_w - 2, rp.y + 26), Theme::C.row_hot, 4.0f);
                gdi::PopId();
                float base_x = rp.x + 8 + depth * 14;
                gdi::SetScreenPos(GdiPoint(base_x, rp.y + 4.5f));
                int st = torrent_node_state(idx);
                if (tri_checkbox("cb", st)) torrent_toggle_node(idx, st != 2);
                float icon_x = base_x + 24;
                if (n.is_dir) {
                    gdi::SetScreenPos(GdiPoint(base_x + 22, rp.y + 5));
                    gdi::PushId(idx);
                    gdi::HitArea("##arrow", GdiPoint(16, 16));
                    gdi::PopId();
                    bool clicked = gdi::IsClicked();
                    bool opened = n.open || !q.empty();
                    if (clicked) n.open = !n.open;
                    GdiPoint ac = GdiPoint(base_x + 30, rp.y + 13);
                    if (opened) {
                        cdl->AddLine(GdiPoint(ac.x - 4, ac.y - 2), GdiPoint(ac.x, ac.y + 2), Theme::C.text_muted, 1.6f);
                        cdl->AddLine(GdiPoint(ac.x, ac.y + 2), GdiPoint(ac.x + 4, ac.y - 2), Theme::C.text_muted, 1.6f);
                    } else {
                        cdl->AddLine(GdiPoint(ac.x - 2, ac.y - 4), GdiPoint(ac.x + 2, ac.y), Theme::C.text_muted, 1.6f);
                        cdl->AddLine(GdiPoint(ac.x + 2, ac.y), GdiPoint(ac.x - 2, ac.y + 4), Theme::C.text_muted, 1.6f);
                    }
                    icon_x = base_x + 42;
                    Theme::DrawIcon(opened ? "cat-folder-open" : "cat-folder", GdiPoint(icon_x, rp.y + 5), 16.0f);
                } else {
                    std::string ic = Model::file_type_icon(n.name);
                    Theme::DrawIcon(ic.c_str(), GdiPoint(icon_x, rp.y + 5), 16.0f);
                }
                float name_x = icon_x + 22;
                float name_max = (rp.x + row_w - 138) - name_x;
                if (name_max < 20) name_max = 20;
                std::string nm = Theme::Ellipsize(gdi::CurrentFont(), n.name, name_max);
                cdl->AddText(GdiPoint(name_x, rp.y + (26 - fs) * 0.5f), n.is_dir ? Theme::C.text : Theme::C.text, nm.c_str());
                // size
                std::string sz = n.size > 0 ? util::fmt_bytes(n.size) : "";
                GdiPoint szs = gdi::MeasureText(sz.c_str());
                cdl->AddText(GdiPoint(rp.x + row_w - 134 - szs.x, rp.y + (26 - fs) * 0.5f), Theme::C.text_muted, sz.c_str());
                // priority combo
                int cur = 0;
                if (!n.is_dir) {
                    if (n.file_idx >= 0 && n.file_idx < (int)torrent_prio.size()) cur = torrent_prio[n.file_idx];
                    if (n.file_idx >= 0 && n.file_idx < (int)torrent_chosen.size() && !torrent_chosen[n.file_idx]) cur = 3;
                } else {
                    int first = -1;
                    std::function<void(int)> find_first = [&](int x) {
                        if (first >= 0) return;
                        if (!torrent_nodes[x].is_dir) { first = torrent_nodes[x].file_idx; return; }
                        for (int c : torrent_nodes[x].children) find_first(c);
                    };
                    find_first(idx);
                    if (first >= 0 && first < (int)torrent_prio.size()) cur = torrent_prio[first];
                }
                gdi::SetScreenPos(GdiPoint(rp.x + row_w - 118, rp.y + 1));
                gdi::PushId(idx + 100000);
                if (Theme::Combo("##prio", &cur, prio_items, 4, GdiPoint(110, 24))) {
                    if (cur == 3) torrent_toggle_node(idx, false);
                    else { torrent_set_priority_node(idx, cur); torrent_toggle_node(idx, true); }
                }
                gdi::PopId();
                y += 26.0f;
                if (n.is_dir && (n.open || !q.empty())) {
                    for (int c : n.children) draw_node(c, depth + 1);
                }
            };
            for (int r : torrent_roots) draw_node(r, 0);
            gdi::SetPos(GdiPoint(0, y));
            gdi::Reserve(GdiPoint(1, 1));
        }
    }
    gdi::EndGroup();
    gdi::PopColor();

    // Select buttons + selected summary
    float btn_y = 410.0f;
    float sa_w = gdi::MeasureText(T("Select all")).x + 30.0f;
    float sn_w = gdi::MeasureText(T("Select none")).x + 30.0f;
    float ex_w = gdi::MeasureText(T("Excluded names...")).x + 30.0f;
    gdi::SetPos(GdiPoint(label_x, btn_y));
    if (Theme::Button(T("Select all"), GdiPoint(sa_w, 28), false, !torrent_has_meta || busy)) {
        for (size_t i = 0; i < torrent_chosen.size(); i++) torrent_chosen[i] = !(i < torrent_meta.files.size() && torrent_meta.files[i].padding);
    }
    gdi::SameRow();
    if (Theme::Button(T("Select none"), GdiPoint(sn_w, 28), false, !torrent_has_meta || busy)) {
        for (size_t i = 0; i < torrent_chosen.size(); i++) torrent_chosen[i] = false;
    }
    gdi::SameRow();
    if (Theme::Button(T("Excluded names..."), GdiPoint(ex_w, 28), false, busy)) {
        torrent_excluded_edit = settings.torrent_excluded;
        gdi::OpenPopup("##excluded_pop");
    }
    if (gdi::BeginPopup("##excluded_pop")) {
        Theme::PushMenuStyle();
        gdi::Label(T("Excluded file names"));
        Theme::TextMuted("%s", T("Files matching these names start unticked, for example: *.exe *.lnk"));
        Theme::Edit("##excl_edit", torrent_excluded_edit, GdiPoint(300, 28));
        gdi::AddSpace();
        if (Theme::AccentButton(T("OK"), GdiPoint(76, 28))) {
            settings.torrent_excluded = util::trim(torrent_excluded_edit);
            cmd_save();
            for (size_t i = 0; i < torrent_chosen.size(); i++) torrent_chosen[i] = !(i < torrent_meta.files.size() && torrent_meta.files[i].padding);
            torrent_apply_excluded();
            gdi::ClosePopup();
        }
        gdi::SameRow();
        if (Theme::Button(T("Cancel"), GdiPoint(76, 28))) gdi::ClosePopup();
        Theme::PopMenuStyle();
        gdi::EndPopup();
    }
    if (torrent_has_meta) {
        int cnt = 0;
        uint64_t bytes = 0;
        for (size_t i = 0; i < torrent_meta.files.size(); i++) {
            if (i < torrent_chosen.size() && torrent_chosen[i] && !torrent_meta.files[i].padding) { cnt++; bytes += torrent_meta.files[i].size; }
        }
        std::string files_txt = std::to_string(cnt) + " " + (cnt == 1 ? T("file") : T("files"));
        std::string sel_txt = tfmt(T("Selected: {files}, {size}"), {{"files", files_txt}, {"size", util::fmt_bytes(bytes)}});
        GdiPoint ts = gdi::MeasureText(sel_txt.c_str());
        gdi::SetPos(GdiPoint(right - ts.x, btn_y + 5));
        Theme::TextMuted("%s", sel_txt.c_str());
    }

    // Save to
    float folder_y = 450.0f;
    gdi::SetPos(GdiPoint(label_x, folder_y + 4));
    gdi::AlignText();
    gdi::Label(T("Save to"));
    float fb_x = right - browse_w;
    float folder_w = fb_x - 6.0f - field_x;
    gdi::SetPos(GdiPoint(field_x, folder_y));
    if (Theme::Edit("##t_folder", torrent_folder, GdiPoint(folder_w, 28))) torrent_folder_edited = true;
    gdi::SetPos(GdiPoint(fb_x, folder_y));
    if (Theme::Button(T("..."), GdiPoint(browse_w, 28))) {
        std::string d = util::browse_folder(hwnd, torrent_folder);
        if (!d.empty()) { torrent_folder = d; torrent_folder_edited = true; }
    }

    // Create folder checkbox
    gdi::SetPos(GdiPoint(field_x, folder_y + 34));
    bool can_sub = torrent_has_meta && !torrent_meta.single_file;
    if (!can_sub) gdi::BeginDisabled();
    Theme::Checkbox(T("Create a folder for this torrent"), &torrent_create_subfolder, can_sub && !busy);
    if (!can_sub) gdi::EndDisabled();

    // Rename
    float rename_y = folder_y + 66;
    gdi::SetPos(GdiPoint(label_x, rename_y + 4));
    gdi::AlignText();
    gdi::Label(T("Rename"));
    gdi::SetPos(GdiPoint(field_x, rename_y));
    Theme::Edit("##t_rename", torrent_rename, GdiPoint(320, 28), !torrent_has_meta || busy);

    // Files go to
    float goes_y = rename_y + 34;
    if (torrent_has_meta) {
        std::string name = util::sanitize_filename(util::trim(torrent_rename));
        if (name.empty()) name = torrent_meta.name;
        std::string dest = util::trim(torrent_folder);
        if (!dest.empty() && (torrent_meta.single_file || torrent_create_subfolder)) dest = util::path_join(dest, name);
        std::string goes = tfmt(T("Files go to: {folder}"), {{"folder", dest}});
        gdi::SetPos(GdiPoint(field_x, goes_y));
        Theme::TextMuted("%s", Theme::Ellipsize(gdi::CurrentFont(), goes, right - field_x).c_str());
    }

    // Bottom row
    float bottom_y = wh - 40.0f;
    gdi::SetPos(GdiPoint(label_x, bottom_y + 4));
    Theme::Checkbox(T("Download in order"), &torrent_in_order, torrent_has_meta && !busy);
    float cancel_w = 84.0f, later_w = 84.0f, now_w = 124.0f;
    float cancel_x = right - cancel_w;
    float later_x = cancel_x - 6.0f - later_w;
    float now_x = later_x - 6.0f - now_w;
    int cnt = 0;
    for (size_t i = 0; i < torrent_chosen.size(); i++) if (torrent_chosen[i]) cnt++;
    bool ready = torrent_has_meta && cnt > 0 && !busy && !util::trim(torrent_folder).empty();
    gdi::SetPos(GdiPoint(now_x, bottom_y));
    if (Theme::AccentButton(T("Download Now"), GdiPoint(now_w, 30), !ready)) cmd_torrent_add(true);
    gdi::SetPos(GdiPoint(later_x, bottom_y));
    if (Theme::Button(T("Later"), GdiPoint(later_w, 30), false, !ready)) cmd_torrent_add(false);
    gdi::SetPos(GdiPoint(cancel_x, bottom_y));
    if (Theme::Button(T("Cancel"), GdiPoint(cancel_w, 30))) open = false;
    if (gdi::KeyPressed(GdiKey_Enter, false) && ready && !gdi::IsPopupOpen("##excluded_pop")) cmd_torrent_add(true);
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) {
        cmd_torrent_stop_lookup();
        close_modal();
    }
    end_modal();
}

// ---------------- Queue name ----------------

void App::draw_queue_name() {
    bool open = true;
    if (!begin_modal("##dlg_queue", T("New queue"), GdiPoint(400, 180), &open)) return;
    float ww = gdi::GetPanelWidth();
    gdi::SetPos(GdiPoint(20, 62));
    gdi::Label(T("Queue name"));
    gdi::SetPos(GdiPoint(20, 90));
    gdi::SetItemWidth(ww - 40);
    Theme::Edit("##q_name", queue_name_input, GdiPoint(ww - 40, 30));
    gdi::SetPos(GdiPoint(ww - 20 - 170, 180 - 44));
    if (Theme::AccentButton(T("OK"), GdiPoint(80, 30))) {
        std::string n = util::trim(queue_name_input);
        if (!n.empty()) {
            engine.add_queue(n);
            cmd_save();
            modal = confirm_return;
            gdi::ClosePopup();
            end_modal();
            return;
        }
    }
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(80, 30))) { modal = confirm_return; open = false; }
    if (gdi::KeyPressed(GdiKey_Enter, false)) {
        std::string n = util::trim(queue_name_input);
        if (!n.empty()) { engine.add_queue(n); cmd_save(); modal = confirm_return; gdi::ClosePopup(); end_modal(); return; }
    }
    if (gdi::KeyPressed(GdiKey_Escape, false)) { modal = confirm_return; open = false; }
    if (!open) { if (modal == Modal::QueueName) close_modal(); else gdi::ClosePopup(); }
    end_modal();
}

// ---------------- Category edit ----------------

void App::draw_category_edit() {
    bool open = true;
    if (!begin_modal("##dlg_category", cat_edit_existing ? T("Category properties") : T("Add category"), GdiPoint(480, 290), &open)) return;
    float ww = gdi::GetPanelWidth();
    gdi::SetPos(GdiPoint(20, 62));
    gdi::AlignText();
    gdi::Label(T("Name"));
    gdi::SameRow(120);
    bool builtin = false;
    for (const char* c : Model::kCategories) if (cat_edit_existing && cat_edit_original == c) builtin = true;
    Theme::Edit("##c_name", cat_name_input, GdiPoint(320, 30), builtin);
    gdi::SetPos(GdiPoint(20, 104));
    gdi::AlignText();
    gdi::Label(T("File types"));
    gdi::SameRow(120);
    Theme::Edit("##c_ext", cat_ext_input, GdiPoint(320, 30));
    gdi::SetPos(GdiPoint(20, 132));
    Theme::TextMuted(T("Separate extensions with spaces, for example: pdf doc docx"));
    gdi::SetPos(GdiPoint(20, 166));
    gdi::AlignText();
    gdi::Label(T("Folder"));
    gdi::SameRow(120);
    Theme::Edit("##c_dir", cat_dir_input, GdiPoint(250, 30));
    gdi::SameRow();
    if (Theme::Button(T("..."), GdiPoint(40, 30))) {
        std::string d = util::browse_folder(hwnd, cat_dir_input.empty() ? Model::category_dir(settings, cat_name_input) : cat_dir_input);
        if (!d.empty()) cat_dir_input = d;
    }
    gdi::SetPos(GdiPoint(ww - 20 - 170, 290 - 44));
    if (Theme::AccentButton(T("OK"), GdiPoint(80, 30))) {
        std::string name = util::trim(cat_name_input);
        if (!name.empty()) {
            std::string old = cat_edit_original;
            std::vector<std::string> exts;
            for (auto& e : util::split(cat_ext_input, ' ')) {
                std::string t = util::lower(util::trim(e));
                if (t.empty()) continue;
                if (t[0] == '.') t = t.substr(1);
                if (!t.empty()) exts.push_back(t);
            }
            if (cat_edit_existing && old != name && !builtin) {
                settings.file_types.erase(old);
                settings.category_dirs.erase(old);
                for (auto& d : items) if (d.category == old) engine.update(d.id, [&](Download& x) { x.category = name; });
                if (view == old) view = name;
            }
            settings.file_types[name] = exts;
            if (!cat_dir_input.empty()) settings.category_dirs[name] = cat_dir_input;
            else settings.category_dirs.erase(name);
            cmd_save();
            close_modal();
            end_modal();
            return;
        }
    }
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(80, 30))) open = false;
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) close_modal();
    end_modal();
}

// ---------------- Confirm ----------------

void App::draw_confirm() {
    bool open = true;
    if (!begin_modal("##dlg_confirm", T("Instant Download Manager"), GdiPoint(440, 200), &open)) return;
    float ww = gdi::GetPanelWidth();
    gdi::SetPos(GdiPoint(24, 64));
    gdi::PushWrap(ww - 24);
    gdi::Label(confirm_text.c_str());
    gdi::PopWrap();
    gdi::SetPos(GdiPoint(ww - 24 - 170, 200 - 44));
    if (Theme::AccentButton(T("OK"), GdiPoint(80, 30))) {
        auto action = confirm_action;
        modal = confirm_return;
        gdi::ClosePopup();
        end_modal();
        if (action) action();
        return;
    }
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(80, 30))) { modal = confirm_return; open = false; }
    if (gdi::KeyPressed(GdiKey_Escape, false)) { modal = confirm_return; open = false; }
    if (!open) { if (modal == Modal::Confirm) close_modal(); else gdi::ClosePopup(); }
    end_modal();
}

void App::draw_duplicate() {
    bool open = true;
    const float dw = 540.0f, dh = 236.0f;
    if (!begin_modal("##dlg_duplicate", T("File already exists"), GdiPoint(dw, dh), &open)) return;
    float ww = gdi::GetPanelWidth();
    gdi::SetPos(GdiPoint(28, 64));
    gdi::PushWrap(ww - 28);
    gdi::Label(T("A file with the same name already exists in the save folder:"));
    gdi::PopWrap();
    gdi::SetPos(GdiPoint(28, 96));
    gdi::PushFont(Theme::font_semibold);
    gdi::Label(dup_name.c_str());
    gdi::PopFont();
    gdi::SetPos(GdiPoint(28, 132));
    Theme::TextMuted(T("Choose what to do with the new download."));
    float bw1 = 96.0f, bw2 = 96.0f, bw3 = 80.0f;
    float bx = ww - 28.0f - bw1 - 8.0f - bw2 - 8.0f - bw3;
    gdi::SetPos(GdiPoint(bx, dh - 50));
    if (Theme::AccentButton(T("Rename"), GdiPoint(bw1, 32))) {
        engine.resolve_duplicate(dup_id, 1);
        close_modal();
        end_modal();
        return;
    }
    gdi::SameRow();
    if (Theme::Button(T("Overwrite"), GdiPoint(bw2, 32))) {
        engine.resolve_duplicate(dup_id, 2);
        close_modal();
        end_modal();
        return;
    }
    gdi::SameRow();
    if (Theme::Button(T("Skip"), GdiPoint(bw3, 32))) {
        engine.resolve_duplicate(dup_id, 3);
        close_modal();
        end_modal();
        return;
    }
    if (gdi::KeyPressed(GdiKey_Escape, false)) open = false;
    if (!open) {
        engine.resolve_duplicate(dup_id, -1);
        close_modal();
    }
    end_modal();
}

// ---------------- Progress windows ----------------

static void draw_torrent_progress_tabs(App& app, const Download& d, ProgressWin& pw, float ww) {
    TorrentStats ts;
    bool have = TorrentManager::instance().stats(d.id, ts);
    gdi::Divider();
    gdi::AddSpace();
    static const char* tnames[5] = {T("Files"), T("Peers"), T("Trackers"), T("Pieces"), T("General")};
    for (int i = 0; i < 5; i++) {
        if (i) gdi::SameRow(0, 2);
        if (Theme::Tab(tnames[i], pw.ttab == i, 0, 32)) pw.ttab = i;
    }
    gdi::AddSpace();
    if (!have) {
        Theme::TextMuted("%s", T("Shown while the torrent is downloading."));
        return;
    }
    if (pw.ttab == 0) {
        if (ts.files.empty()) { Theme::TextMuted("%s", T("No files")); return; }
        std::vector<TorrentFileInfo> files = ts.files;
        bool changed = false;
        if (gdi::BeginTable("##t_files_tbl", 4, GdiTable_Borders | GdiTable_RowBg | GdiTable_ScrollY, GdiPoint(ww - 48, 176))) {
            gdi::TableColumn(T("Name"), GdiColFlag_WidthStretch);
            gdi::TableColumn(T("Size"), GdiColFlag_WidthFixed, 86);
            gdi::TableColumn(T("Done"), GdiColFlag_WidthFixed, 86);
            gdi::TableColumn(T("Priority"), GdiColFlag_WidthFixed, 132);
            gdi::TableHeader();
            const char* prio_items[] = {T("Normal"), T("High"), T("Maximum"), T("Skip")};
            for (size_t i = 0; i < files.size(); i++) {
                if (files[i].padding) continue;
                gdi::PushId((int)i);
                gdi::TableRow();
                gdi::TableCell(0);
                bool sel = files[i].selected;
                if (Theme::Checkbox(files[i].path.c_str(), &sel)) { files[i].selected = sel; changed = true; }
                gdi::TableCell(1);
                gdi::Label(util::fmt_bytes(files[i].size).c_str());
                gdi::TableCell(2);
                gdi::Label(util::fmt_bytes(files[i].done).c_str());
                gdi::TableCell(3);
                int cur = files[i].selected ? files[i].priority : 3;
                if (Theme::Combo("##prio", &cur, prio_items, 4, GdiPoint(118, 24))) {
                    if (cur == 3) files[i].selected = false;
                    else { files[i].priority = cur; files[i].selected = true; }
                    changed = true;
                }
                gdi::PopId();
            }
            gdi::EndTable();
        }
        if (changed) TorrentManager::instance().set_selection(d.id, files);
    } else if (pw.ttab == 1) {
        if (ts.peers.empty()) { Theme::TextMuted("%s", T("No peers connected")); return; }
        if (gdi::BeginTable("##t_peers_tbl", 4, GdiTable_Borders | GdiTable_RowBg | GdiTable_ScrollY, GdiPoint(ww - 48, 176))) {
            gdi::TableColumn(T("Address"), GdiColFlag_WidthStretch);
            gdi::TableColumn(T("Client"), GdiColFlag_WidthFixed, 150);
            gdi::TableColumn(T("Received"), GdiColFlag_WidthFixed, 90);
            gdi::TableColumn(T("Sent"), GdiColFlag_WidthFixed, 90);
            gdi::TableHeader();
            for (auto& p : ts.peers) {
                gdi::TableRow();
                gdi::TableCell(0); gdi::Label(p.addr.c_str());
                gdi::TableCell(1); gdi::Label(p.client.c_str());
                gdi::TableCell(2); gdi::Label(util::fmt_bytes(p.down).c_str());
                gdi::TableCell(3); gdi::Label(util::fmt_bytes(p.up).c_str());
            }
            gdi::EndTable();
        }
    } else if (pw.ttab == 2) {
        if (ts.trackers.empty()) { Theme::TextMuted("%s", T("None: peers come from the DHT and other peers")); return; }
        if (gdi::BeginTable("##t_trk_tbl", 1, GdiTable_Borders | GdiTable_RowBg | GdiTable_ScrollY, GdiPoint(ww - 48, 176))) {
            gdi::TableColumn(T("Tracker"), GdiColFlag_WidthStretch);
            gdi::TableHeader();
            for (auto& t : ts.trackers) {
                gdi::TableRow();
                gdi::TableCell(0); gdi::Label(t.c_str());
            }
            gdi::EndTable();
        }
    } else if (pw.ttab == 3) {
        int total = (int)ts.pieces.size();
        int havep = 0;
        for (bool b : ts.pieces) if (b) havep++;
        std::string head = tfmt(T("{have} of {total} pieces ({size} each)"), {{"have", std::to_string(havep)}, {"total", std::to_string(total)}, {"size", util::fmt_bytes(ts.piece_length)}});
        Theme::TextMuted("%s", head.c_str());
        gdi::AddSpace();
        GdiCanvas* dl = gdi::Canvas();
        GdiPoint bp = gdi::GetScreenPos();
        float bw = ww - 48;
        int cols = std::max(1, (int)(bw / 12.0f));
        float cell = std::min(11.0f, (bw - (cols - 1) * 1.0f) / cols);
        int rows = (total + cols - 1) / cols;
        float bh = rows * (cell + 1.0f) + 8.0f;
        if (bh > 176.0f) bh = 176.0f;
        dl->AddRectFilled(bp, GdiPoint(bp.x + bw, bp.y + bh), Theme::C.progress_track, 4.0f);
        for (int i = 0; i < total; i++) {
            int r = i / cols, c = i % cols;
            float x = bp.x + 4 + c * (cell + 1.0f), y = bp.y + 4 + r * (cell + 1.0f);
            if (y + cell > bp.y + bh - 2) break;
            GdiColor col = ts.pieces[i] ? Theme::C.progress_fill : (Theme::C.dark ? GDI_RGBA(70, 74, 82, 255) : GDI_RGBA(225, 230, 238, 255));
            dl->AddRectFilled(GdiPoint(x, y), GdiPoint(x + cell, y + cell), col, 1.5f);
        }
        gdi::Reserve(GdiPoint(bw, bh + 4));
    } else {
        int total = (int)ts.pieces.size();
        int havep = 0;
        for (bool b : ts.pieces) if (b) havep++;
        auto row = [&](const char* label, const std::string& value) {
            gdi::PushColor(GdiColor_Text, gdi::ToColorF(Theme::C.text_muted));
            gdi::Label(label);
            gdi::PopColor();
            gdi::SameRow(150);
            gdi::Label(value.c_str());
        };
        row(T("Info hash"), ts.info_hash_hex);
        row(T("Pieces"), tfmt(T("{have} of {total} ({size} each)"), {{"have", std::to_string(havep)}, {"total", std::to_string(total)}, {"size", util::fmt_bytes(ts.piece_length)}}));
        row(T("Peers"), tfmt(T("{live} connected, {known} known"), {{"live", std::to_string(ts.peers_live)}, {"known", std::to_string(ts.peers_seen)}}));
        row(T("Seeds"), std::to_string(ts.seeds));
        char rb[32];
        snprintf(rb, sizeof(rb), "%.2f", ts.ratio);
        row(T("Share ratio"), rb);
        row(T("Uploaded"), util::fmt_bytes(ts.uploaded));
        row(T("Downloaded"), util::fmt_bytes(ts.done));
        row(T("Save to"), ts.save_path);
        row(T("Listen port"), std::to_string(ts.listen_port));
    }
}

std::string App::progress_window_title(const Download& d, uint64_t id) {
    char title[512];
    int pct = (int)(d.progress() * 100.0);
    if (d.is_torrent && d.status == (int)DStatus::Complete && d.torrent_phase == 2) snprintf(title, sizeof(title), "%s - %s", T("Seeding"), d.file_name.c_str());
    else if (d.is_torrent && d.status == (int)DStatus::Downloading && d.torrent_phase == 0) snprintf(title, sizeof(title), "%s - %s", T("Checking..."), d.file_name.c_str());
    else snprintf(title, sizeof(title), "%d%% %s", pct, d.file_name.c_str());
    return title;
}

void App::draw_progress_window_content(ProgressWin& pw, const Download& d) {
    float ww = gdi::GetPanelWidth();
    float win_h = gdi::GetPanelHeight();
    float base_y = gdi::GetPosY();
    // tabs
    gdi::SetPos(GdiPoint(12, base_y + 4));
    if (TabButton(T("Download status"), pw.tab == 0, 140)) pw.tab = 0;
    gdi::SetPos(GdiPoint(156, base_y + 4));
    if (TabButton(T("Speed Limiter"), pw.tab == 1, 130)) pw.tab = 1;
    gdi::SetPos(GdiPoint(290, base_y + 4));
    if (TabButton(T("Options on completion"), pw.tab == 2, 190)) pw.tab = 2;
    gdi::SetPos(GdiPoint(12, base_y + 44));
    gdi::BeginGroup("##pw_body", GdiPoint(ww - 24, win_h - base_y - 44 - 54), false);
    if (pw.tab == 0) {
        gdi::PushColor(GdiColor_Text, gdi::ToColorF(Theme::C.link));
        gdi::LabelWrapped("%s", d.url.c_str());
        gdi::PopColor();
        gdi::AddSpace();
        auto row = [&](const char* label, const std::string& value, GdiColor col = 0) {
            gdi::PushColor(GdiColor_Text, gdi::ToColorF(Theme::C.text_muted));
            gdi::Label(label);
            gdi::PopColor();
            gdi::SameRow(140);
            if (col) gdi::PushColor(GdiColor_Text, gdi::ToColorF(col));
            gdi::Label(value.c_str());
            if (col) gdi::PopColor();
        };
        if (d.is_torrent) {
            std::string st = Model::status_text(d);
            GdiColor stcol = d.status == (int)DStatus::Error ? Theme::C.error : (d.status == (int)DStatus::Complete ? Theme::C.success : Theme::C.link);
            row(T("Status"), st, stcol);
            row(T("File size"), d.size > 0 ? util::fmt_bytes(d.size) : T("Unknown"));
            row(T("Downloaded"), util::fmt_bytes(d.downloaded_snapshot) + (d.size > 0 ? " ( " + std::to_string((int)(d.progress() * 100)) + "% )" : ""));
            row(T("Transfer rate"), d.is_active() ? util::fmt_speed(d.speed) : "-");
            char rb[32];
            snprintf(rb, sizeof(rb), "%.2f", d.torrent_ratio);
            row(T("Uploaded"), util::fmt_bytes(d.torrent_uploaded) + "  (" + T("Share ratio") + " " + rb + ")");
            row(T("Peers"), std::to_string(d.torrent_peers) + " (" + std::to_string(d.torrent_seeds) + " " + T("seeds") + ")");
            row(T("Time left"), (d.is_active() && d.speed > 1 && d.size > d.downloaded_snapshot) ? util::fmt_time_left((double)(d.size - d.downloaded_snapshot) / d.speed) : "-");
            row(T("Save to"), d.save_dir);
        } else {
            std::string st = d.status == (int)DStatus::Downloading ? T("Receiving data...") : Model::status_text(d);
            GdiColor stcol = d.status == (int)DStatus::Error ? Theme::C.error : (d.status == (int)DStatus::Complete ? Theme::C.success : Theme::C.link);
            row(T("Status"), st, stcol);
            row(T("File size"), d.size > 0 ? util::fmt_bytes(d.size) : T("Unknown"));
            row(T("Downloaded"), util::fmt_bytes(d.downloaded_snapshot) + (d.size > 0 ? " ( " + std::to_string((int)(d.progress() * 100)) + "% )" : ""));
            row(T("Transfer rate"), d.is_active() ? util::fmt_speed(d.speed) : "-");
            row(T("Time left"), (d.is_active() && d.speed > 1 && d.size > d.downloaded_snapshot) ? util::fmt_time_left((double)(d.size - d.downloaded_snapshot) / d.speed) : "-");
            row(T("Resume capability"), d.resumable ? T("Yes") : T("No"));
            row(T("Server"), util::url_host(d.url));
            gdi::AddSpace();
            gdi::AlignText();
            gdi::Label(T("Rename"));
            gdi::SameRow(140);
            static std::string rename_buf;
            static uint64_t rename_id = 0;
            if (rename_id != d.id) { rename_id = d.id; rename_buf = d.file_name; }
            Theme::Edit("##pw_rename", rename_buf, GdiPoint(300, 28), d.is_active());
            gdi::SameRow();
            if (Theme::Button(T("Confirm"), GdiPoint(80, 28), false, d.is_active() || rename_buf.empty() || rename_buf == d.file_name)) {
                std::string new_name = util::sanitize_filename(rename_buf);
                if (d.status == (int)DStatus::Complete) {
                    std::string old_path = d.final_path();
                    std::string new_path = util::path_join(d.save_dir, new_name);
                    if (util::move_replace(old_path, new_path)) {
                        engine.update(d.id, [&](Download& x) { x.file_name = new_name; });
                    }
                } else {
                    engine.update(d.id, [&](Download& x) { x.file_name = new_name; });
                }
                rename_buf = new_name;
            }
        }
        gdi::AddSpace();
        Theme::ProgressBar((float)d.progress(), GdiPoint(ww - 48, 14));
        gdi::AddSpace();
        if (d.is_torrent) {
            draw_torrent_progress_tabs(*this, d, pw, ww);
        } else if (pw.details) {
            Theme::TextMuted(T("Start positions and download progress by connections"));
            // segment bar
            GdiCanvas* dl = gdi::Canvas();
            GdiPoint bp = gdi::GetScreenPos();
            float bw = ww - 48, bh = 16;
            dl->AddRectFilled(bp, GdiPoint(bp.x + bw, bp.y + bh), Theme::C.progress_track, 3.0f);
            if (d.size > 0 && !d.segments.empty()) {
                for (auto& s : d.segments) {
                    float x0 = bp.x + (float)((double)s.start / (double)d.size) * bw;
                    float x1 = bp.x + (float)((double)(s.end == UINT64_MAX ? d.size - 1 : s.end) + 1.0) / (double)d.size * bw;
                    float xp = bp.x + (float)((double)s.pos / (double)d.size) * bw;
                    dl->AddRectFilled(GdiPoint(x0, bp.y), GdiPoint(x1, bp.y + bh), Theme::C.dark ? GDI_RGBA(70, 74, 82, 255) : GDI_RGBA(225, 230, 238, 255), 2.0f);
                    if (xp > x0) dl->AddRectFilled(GdiPoint(x0, bp.y), GdiPoint(std::min(xp, x1), bp.y + bh), Theme::C.progress_fill, 2.0f);
                    dl->AddLine(GdiPoint(x0, bp.y), GdiPoint(x0, bp.y + bh), GDI_RGBA(230, 80, 70, 255), 1.5f);
                }
            }
            gdi::Reserve(GdiPoint(bw, bh + 6));
            if (gdi::BeginTable("##pw_conns", 3, GdiTable_Borders | GdiTable_RowBg | GdiTable_ScrollY, GdiPoint(ww - 48, 150))) {
                gdi::TableColumn(T("N."), GdiColFlag_WidthFixed, 34);
                gdi::TableColumn(T("Downloaded"), GdiColFlag_WidthFixed, 110);
                gdi::TableColumn(T("Info"));
                gdi::TableHeader();
                for (size_t i = 0; i < d.segments.size(); i++) {
                    auto& s = d.segments[i];
                    gdi::TableRow();
                    gdi::TableCell(0); gdi::LabelFmt("%d", (int)i + 1);
                    gdi::TableCell(1); gdi::Label(util::fmt_bytes(s.pos > s.start ? s.pos - s.start : 0, 3).c_str());
                    gdi::TableCell(2);
                    const char* st2 = s.state == 2 ? T("Complete") : (s.state == 1 ? T("Receiving data...") : (s.state == 3 ? (s.info.empty() ? T("Error") : s.info.c_str()) : T("Queued")));
                    gdi::Label(st2);
                }
                gdi::EndTable();
            }
        }
    } else if (pw.tab == 1) {
        Theme::Checkbox(T("Turn on speed limiter"), &pw.limiter_on);
        gdi::AlignText();
        gdi::Label(T("Limit (KBytes/sec)"));
        gdi::SameRow(180);
        InputIntStyled("##pw_kbps", &pw.limiter_kbps, 116, 1, 10000000);
        gdi::AddSpace();
        Theme::TextMuted(T("The speed limiter applies to all downloads together."));
        if (Theme::Button(T("Apply to all downloads"), GdiPoint(190, 30))) {
            settings.speed_limit_on = pw.limiter_on;
            settings.speed_limit_kbps = pw.limiter_kbps;
            cmd_apply_settings();
        }
    } else {
        Theme::TextMuted(T("When this download completes:"));
        gdi::AddSpace();
        if (Radio(T("Do nothing"), pw.on_complete == 0)) pw.on_complete = 0;
        if (Radio(T("Open the file"), pw.on_complete == 1)) pw.on_complete = 1;
        if (Radio(T("Open the folder"), pw.on_complete == 2)) pw.on_complete = 2;
        if (Radio(T("Exit Instant Download Manager"), pw.on_complete == 3)) pw.on_complete = 3;
    }
    gdi::EndGroup();
    // bottom buttons
    gdi::SetPos(GdiPoint(12, win_h - 44));
    if (Theme::Button(pw.details ? T("<< Hide details") : T("Show details >>"), GdiPoint(130, 30))) pw.details = !pw.details;
    gdi::SameRow(ww - 12 - 180);
    if (d.is_active() || d.status == (int)DStatus::Queued) {
        if (Theme::Button(T("Pause"), GdiPoint(84, 30))) engine.stop(d.id);
    } else if (d.status != (int)DStatus::Complete) {
        if (Theme::AccentButton(T("Resume"), GdiPoint(84, 30))) engine.start(d.id);
    }
    gdi::SameRow();
    if (Theme::Button(T("Cancel"), GdiPoint(84, 30))) {
        if (d.is_active() || d.status == (int)DStatus::Queued) engine.stop(d.id);
        pw.open_win = false;
    }
}

static std::string fmt_thousands(uint64_t v) {
    std::string s = std::to_string(v);
    std::string out;
    int n = (int)s.size();
    for (int i = 0; i < n; i++) {
        if (i > 0 && (n - i) % 3 == 0) out += ',';
        out += s[i];
    }
    return out;
}

void App::draw_complete_notice(CompleteNotice& n, const Download& d) {
    float ww = gdi::GetPanelWidth();
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint wp = gdi::GetPanelPos();
    IconTex* ic = Theme::icon("cat-folder-open");
    if (ic && ic->tex) dl->AddImage(ic->tex, GdiPoint(wp.x + 28, wp.y + 24), GdiPoint(wp.x + 72, wp.y + 68));
    dl->AddText(Theme::font_semibold, Theme::font_semibold->FontSize, GdiPoint(wp.x + 86, wp.y + 26), Theme::C.text, T("Download complete"));
    std::string line = std::string(T("Downloaded")) + " " + util::fmt_bytes(d.size) + " (" + fmt_thousands(d.size) + " " + T("Bytes") + ")";
    dl->AddText(Theme::font_small, Theme::font_small->FontSize, GdiPoint(wp.x + 86, wp.y + 52), Theme::C.text_muted, line.c_str());
    gdi::SetPos(GdiPoint(28, 92));
    gdi::Label(T("Address"));
    gdi::SetPos(GdiPoint(28, 116));
    std::string url = d.url;
    Theme::Edit("##cmp_url", url, GdiPoint(ww - 56, 30), false, false, GdiEdit_ReadOnly);
    gdi::SetPos(GdiPoint(28, 158));
    gdi::Label(T("The file saved as"));
    gdi::SetPos(GdiPoint(28, 182));
    std::string path = d.final_path();
    Theme::Edit("##cmp_path", path, GdiPoint(ww - 56, 30), false, false, GdiEdit_ReadOnly);
    float by = 238;
    gdi::SetPos(GdiPoint(28, by));
    if (Theme::AccentButton(T("Open"), GdiPoint(96, 32))) {
        util::open_file(d.final_path());
        finish_complete_notice(n.id);
        return;
    }
    gdi::SameRow();
    if (Theme::Button(T("Open with..."), GdiPoint(120, 32))) {
        util::open_with(d.final_path());
        finish_complete_notice(n.id);
        return;
    }
    gdi::SameRow();
    if (Theme::Button(T("Open folder"), GdiPoint(120, 32))) {
        reveal_download(d);
        finish_complete_notice(n.id);
        return;
    }
    gdi::SetPos(GdiPoint(ww - 28 - 96, by));
    if (Theme::Button(T("Close"), GdiPoint(96, 32))) {
        finish_complete_notice(n.id);
        return;
    }
    gdi::SetPos(GdiPoint(28, 288));
    Theme::Checkbox(T("Don't show this dialog again"), &n.dont_show);
}

void App::finish_complete_notice(uint64_t id) {
    for (auto& n : complete_notices) {
        if (n.id == id) {
            if (n.dont_show) {
                settings.show_complete_dialog = false;
                cmd_save();
            }
            break;
        }
    }
    remove_complete_notice(id);
}

void App::remove_complete_notice(uint64_t id) {
    complete_notices.erase(std::remove_if(complete_notices.begin(), complete_notices.end(), [&](const CompleteNotice& n) { return n.id == id; }), complete_notices.end());
}
