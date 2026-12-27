#include "theme.h"
#include "util.h"
#include "i18n.h"
#include <cstdarg>
#include <cstdio>
#include <vector>
#include <algorithm>
#include <cmath>
#include <shellapi.h>
#include <shlobj.h>
#include <commoncontrols.h>

namespace Theme {

Palette C;
float scale = 1.0f;

GdiFont* font_ui = nullptr;
GdiFont* font_small = nullptr;
GdiFont* font_semibold = nullptr;
GdiFont* font_bold = nullptr;
GdiFont* font_title = nullptr;
GdiFont* font_h1 = nullptr;
GdiFont* font_mono = nullptr;
GdiFont* font_icons = nullptr;
int fonts_version = 0;
int main_fonts_version = 0;

FontSet save_fonts() {
    FontSet f;
    f.ui = font_ui; f.small = font_small; f.semibold = font_semibold; f.bold = font_bold;
    f.title = font_title; f.h1 = font_h1; f.mono = font_mono; f.icons = font_icons;
    return f;
}

void restore_fonts(const FontSet& f) {
    font_ui = f.ui; font_small = f.small; font_semibold = f.semibold; font_bold = f.bold;
    font_title = f.title; font_h1 = f.h1; font_mono = f.mono; font_icons = f.icons;
    gdi::SetFonts(font_ui, font_small, font_semibold, font_bold, font_title, font_h1, font_mono, font_icons);
}

static std::unordered_map<std::string, IconTex> g_icons;
static std::unordered_map<std::string, IconTex> g_file_icons;
static IconTex g_app_icon;

static GdiColor rgb(int r, int g, int b, int a = 255) { return GDI_RGBA(r, g, b, a); }

static void build_palette(bool dark) {
    C.dark = dark;
    if (!dark) {
        C.window = rgb(240, 242, 245);
        C.toolbar = rgb(247, 248, 250);
        C.toolbar_line = rgb(222, 226, 232);
        C.list = rgb(255, 255, 255);
        C.list_grid = rgb(238, 240, 243);
        C.list_frame = rgb(208, 213, 221);
        C.header = rgb(250, 251, 252);
        C.header_line = rgb(222, 226, 232);
        C.header_sep = rgb(226, 230, 235);
        C.header_sorted = rgb(240, 244, 249);
        C.text = rgb(17, 24, 39);
        C.text_muted = rgb(107, 114, 128);
        C.text_disabled = rgb(156, 163, 175);
        C.accent = rgb(0, 120, 212);
        C.accent_hot = rgb(26, 134, 217);
        C.accent_soft = rgb(222, 238, 252);
        C.selection = rgb(0, 120, 212);
        C.selection_text = rgb(255, 255, 255);
        C.selection_inactive = rgb(214, 219, 226);
        C.field = rgb(255, 255, 255);
        C.field_border = rgb(203, 209, 218);
        C.field_focus = rgb(0, 120, 212);
        C.field_disabled = rgb(243, 244, 246);
        C.button = rgb(255, 255, 255);
        C.button_hot = rgb(243, 246, 250);
        C.button_pressed = rgb(232, 238, 245);
        C.button_border = rgb(203, 209, 218);
        C.button_bottom = rgb(178, 186, 197);
        C.button_text = rgb(17, 24, 39);
        C.button_disabled = rgb(246, 247, 249);
        C.button_disabled_text = rgb(160, 166, 176);
        C.accent_button = rgb(0, 120, 212);
        C.accent_button_hot = rgb(16, 132, 224);
        C.accent_button_pressed = rgb(0, 102, 184);
        C.accent_button_text = rgb(255, 255, 255);
        C.menu_bg = rgb(255, 255, 255);
        C.menu_hot = rgb(229, 241, 251);
        C.menu_border = rgb(208, 213, 221);
        C.menu_text = rgb(17, 24, 39);
        C.menu_disabled = rgb(160, 166, 176);
        C.status_bg = rgb(240, 242, 245);
        C.status_text = rgb(55, 65, 81);
        C.status_line = rgb(222, 226, 232);
        C.sidebar = rgb(255, 255, 255);
        C.sidebar_line = rgb(222, 226, 232);
        C.sidebar_hot = rgb(238, 243, 249);
        C.sidebar_sel = rgb(204, 228, 247);
        C.sidebar_sel_text = rgb(10, 40, 70);
        C.progress_track = rgb(229, 233, 239);
        C.progress_fill = rgb(0, 120, 212);
        C.progress_fill2 = rgb(56, 160, 232);
        C.success = rgb(15, 123, 15);
        C.error = rgb(196, 43, 28);
        C.warning = rgb(157, 93, 0);
        C.link = rgb(0, 102, 204);
        C.chip_web = rgb(46, 158, 68);
        C.chip_web_text = rgb(255, 255, 255);
        C.chip_torrent = rgb(125, 95, 208);
        C.chip_torrent_text = rgb(255, 255, 255);
        C.dialog_bg = rgb(247, 248, 250);
        C.dialog_title = rgb(255, 255, 255);
        C.dialog_border = rgb(208, 213, 221);
        C.overlay = GDI_RGBA(15, 23, 42, 90);
        C.scrollbar = rgb(203, 209, 218);
        C.scrollbar_hot = rgb(156, 163, 175);
        C.tab = rgb(236, 239, 243);
        C.tab_hot = rgb(244, 246, 249);
        C.tab_active = rgb(255, 255, 255);
        C.tab_text = rgb(55, 65, 81);
        C.tab_active_text = rgb(0, 120, 212);
        C.card = rgb(255, 255, 255);
        C.card_border = rgb(222, 226, 232);
        C.toast_bg = rgb(255, 255, 255);
        C.toast_border = rgb(203, 209, 218);
        C.row_hot = rgb(240, 246, 252);
        C.row_alt = rgb(250, 251, 252);
        C.titlebar = rgb(243, 245, 248);
        C.titlebar_text = rgb(17, 24, 39);
        C.titlebar_muted = rgb(107, 114, 128);
        C.titlebar_button_hot = rgb(226, 230, 236);
        C.titlebar_close_hot = rgb(232, 17, 35);
        C.group_border = rgb(214, 219, 226);
        C.separator = rgb(222, 226, 232);
    } else {
        C.window = rgb(37, 38, 41);
        C.toolbar = rgb(43, 44, 48);
        C.toolbar_line = rgb(58, 60, 66);
        C.list = rgb(45, 46, 50);
        C.list_grid = rgb(54, 56, 61);
        C.list_frame = rgb(70, 73, 80);
        C.header = rgb(36, 37, 40);
        C.header_line = rgb(58, 60, 66);
        C.header_sep = rgb(58, 60, 66);
        C.header_sorted = rgb(48, 50, 56);
        C.text = rgb(238, 240, 244);
        C.text_muted = rgb(160, 166, 176);
        C.text_disabled = rgb(112, 118, 128);
        C.accent = rgb(96, 205, 255);
        C.accent_hot = rgb(126, 216, 255);
        C.accent_soft = rgb(30, 58, 82);
        C.selection = rgb(0, 120, 212);
        C.selection_text = rgb(255, 255, 255);
        C.selection_inactive = rgb(70, 74, 82);
        C.field = rgb(30, 31, 34);
        C.field_border = rgb(64, 67, 74);
        C.field_focus = rgb(96, 205, 255);
        C.field_disabled = rgb(38, 39, 43);
        C.button = rgb(58, 60, 66);
        C.button_hot = rgb(69, 72, 79);
        C.button_pressed = rgb(50, 52, 58);
        C.button_border = rgb(78, 82, 90);
        C.button_bottom = rgb(90, 94, 102);
        C.button_text = rgb(238, 240, 244);
        C.button_disabled = rgb(48, 50, 54);
        C.button_disabled_text = rgb(112, 118, 128);
        C.accent_button = rgb(0, 120, 212);
        C.accent_button_hot = rgb(24, 136, 226);
        C.accent_button_pressed = rgb(0, 102, 184);
        C.accent_button_text = rgb(255, 255, 255);
        C.menu_bg = rgb(43, 44, 48);
        C.menu_hot = rgb(62, 65, 72);
        C.menu_border = rgb(70, 73, 80);
        C.menu_text = rgb(238, 240, 244);
        C.menu_disabled = rgb(112, 118, 128);
        C.status_bg = rgb(37, 38, 41);
        C.status_text = rgb(190, 196, 206);
        C.status_line = rgb(58, 60, 66);
        C.sidebar = rgb(43, 44, 48);
        C.sidebar_line = rgb(58, 60, 66);
        C.sidebar_hot = rgb(54, 56, 62);
        C.sidebar_sel = rgb(0, 90, 158);
        C.sidebar_sel_text = rgb(255, 255, 255);
        C.progress_track = rgb(58, 60, 66);
        C.progress_fill = rgb(0, 120, 212);
        C.progress_fill2 = rgb(96, 205, 255);
        C.success = rgb(108, 203, 95);
        C.error = rgb(255, 123, 114);
        C.warning = rgb(247, 195, 92);
        C.link = rgb(153, 200, 255);
        C.chip_web = rgb(46, 158, 68);
        C.chip_web_text = rgb(255, 255, 255);
        C.chip_torrent = rgb(125, 95, 208);
        C.chip_torrent_text = rgb(255, 255, 255);
        C.dialog_bg = rgb(43, 44, 48);
        C.dialog_title = rgb(36, 37, 40);
        C.dialog_border = rgb(70, 73, 80);
        C.overlay = GDI_RGBA(0, 0, 0, 130);
        C.scrollbar = rgb(78, 82, 90);
        C.scrollbar_hot = rgb(108, 114, 124);
        C.tab = rgb(50, 52, 57);
        C.tab_hot = rgb(60, 63, 69);
        C.tab_active = rgb(45, 46, 50);
        C.tab_text = rgb(190, 196, 206);
        C.tab_active_text = rgb(96, 205, 255);
        C.card = rgb(50, 52, 57);
        C.card_border = rgb(64, 67, 74);
        C.toast_bg = rgb(50, 52, 57);
        C.toast_border = rgb(78, 82, 90);
        C.row_hot = rgb(54, 58, 66);
        C.row_alt = rgb(48, 49, 54);
        C.titlebar = rgb(30, 31, 34);
        C.titlebar_text = rgb(238, 240, 244);
        C.titlebar_muted = rgb(150, 156, 166);
        C.titlebar_button_hot = rgb(54, 56, 62);
        C.titlebar_close_hot = rgb(196, 43, 28);
        C.group_border = rgb(64, 67, 74);
        C.separator = rgb(58, 60, 66);
    }
}


static void destroy_fonts() {
    GdiFont* all[] = {font_ui, font_small, font_semibold, font_bold, font_title, font_h1, font_mono, font_icons};
    for (auto*& f : all) { if (f) { gdi::DestroyFont(f); f = nullptr; } }
}

void rebuild_fonts(float dpi_scale) {
    scale = dpi_scale;
    destroy_fonts();
    font_ui = gdi::CreateFont(L"Segoe UI", 18.0f * scale, 400);
    font_small = gdi::CreateFont(L"Segoe UI", 15.0f * scale, 400);
    font_semibold = gdi::CreateFont(L"Segoe UI Semibold", 18.0f * scale, 600);
    font_bold = gdi::CreateFont(L"Segoe UI", 18.0f * scale, 700);
    font_title = gdi::CreateFont(L"Segoe UI Semibold", 19.0f * scale, 600);
    font_h1 = gdi::CreateFont(L"Segoe UI Semibold", 24.0f * scale, 600);
    font_mono = gdi::CreateFont(L"Consolas", 15.0f * scale, 400);
    font_icons = gdi::CreateFont(L"Segoe MDL2 Assets", 16.0f * scale, 400);
    gdi::SetFonts(font_ui, font_small, font_semibold, font_bold, font_title, font_h1, font_mono, font_icons);
    fonts_version++;
}

void reload_fonts() {
    rebuild_fonts(scale);
    apply_style();
    main_fonts_version++;
}

void init(float dpi_scale) {
    scale = dpi_scale;
    build_palette(false);
    rebuild_fonts(dpi_scale);
    apply_style();
    main_fonts_version++;
}

void set_dark(bool dark) {
    if (C.dark == dark) return;
    build_palette(dark);
    apply_style();
}

void apply_style() {
    gdi::GdiTheme& s = gdi::Theme();
    s.WindowRounding = 0.0f;
    s.ChildRounding = 6.0f;
    s.FrameRounding = 5.0f;
    s.PopupRounding = 8.0f;
    s.ScrollbarRounding = 6.0f;
    s.GrabRounding = 5.0f;
    s.TabRounding = 5.0f;
    s.WindowBorderSize = 0.0f;
    s.ChildBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;
    s.PopupBorderSize = 1.0f;
    s.WindowPadding = GdiPoint(10, 10);
    s.FramePadding = GdiPoint(10, 6);
    s.ItemSpacing = GdiPoint(8, 7);
    s.ItemInnerSpacing = GdiPoint(6, 5);
    s.CellPadding = GdiPoint(6, 4);
    s.ScrollbarSize = 12.0f;
    s.GrabMinSize = 10.0f;
    s.DisabledAlpha = 0.55f;

    GdiColorF* c = s.Colors;
    auto col = [](GdiColor u) { return gdi::ToColorF(u); };
    c[gdi::Col_Text] = col(C.text);
    c[gdi::Col_TextDisabled] = col(C.text_disabled);
    c[gdi::Col_WindowBg] = col(C.window);
    c[gdi::Col_ChildBg] = GdiColorF(0, 0, 0, 0);
    c[gdi::Col_PopupBg] = col(C.menu_bg);
    c[gdi::Col_Border] = col(C.dialog_border);
    c[gdi::Col_BorderShadow] = GdiColorF(0, 0, 0, 0);
    c[gdi::Col_FrameBg] = col(C.field);
    c[gdi::Col_FrameBgHovered] = col(C.field);
    c[gdi::Col_FrameBgActive] = col(C.field);
    c[gdi::Col_TitleBg] = col(C.dialog_title);
    c[gdi::Col_TitleBgActive] = col(C.dialog_title);
    c[gdi::Col_TitleBgCollapsed] = col(C.dialog_title);
    c[gdi::Col_MenuBarBg] = col(C.window);
    c[gdi::Col_ScrollbarBg] = GdiColorF(0, 0, 0, 0);
    c[gdi::Col_ScrollbarGrab] = col(C.scrollbar);
    c[gdi::Col_ScrollbarGrabHovered] = col(C.scrollbar_hot);
    c[gdi::Col_ScrollbarGrabActive] = col(C.scrollbar_hot);
    c[gdi::Col_CheckMark] = col(C.accent_button_text);
    c[gdi::Col_SliderGrab] = col(C.accent);
    c[gdi::Col_SliderGrabActive] = col(C.accent_hot);
    c[gdi::Col_Button] = col(C.button);
    c[gdi::Col_ButtonHovered] = col(C.button_hot);
    c[gdi::Col_ButtonActive] = col(C.button_pressed);
    c[gdi::Col_Header] = col(C.menu_hot);
    c[gdi::Col_HeaderHovered] = col(C.menu_hot);
    c[gdi::Col_HeaderActive] = col(C.accent_soft);
    c[gdi::Col_Separator] = col(C.separator);
    c[gdi::Col_SeparatorHovered] = col(C.accent);
    c[gdi::Col_SeparatorActive] = col(C.accent);
    c[gdi::Col_ResizeGrip] = GdiColorF(0, 0, 0, 0);
    c[gdi::Col_ResizeGripHovered] = col(C.accent);
    c[gdi::Col_ResizeGripActive] = col(C.accent);
    c[gdi::Col_Tab] = col(C.tab);
    c[gdi::Col_TabHovered] = col(C.tab_hot);
    c[gdi::Col_TabSelected] = col(C.tab_active);
    c[gdi::Col_TabSelectedOverline] = col(C.accent);
    c[gdi::Col_TabDimmed] = col(C.tab);
    c[gdi::Col_TabDimmedSelected] = col(C.tab_active);
    c[gdi::Col_PlotLines] = col(C.accent);
    c[gdi::Col_PlotLinesHovered] = col(C.accent_hot);
    c[gdi::Col_PlotHistogram] = col(C.accent);
    c[gdi::Col_PlotHistogramHovered] = col(C.accent_hot);
    c[gdi::Col_TableHeaderBg] = col(C.header);
    c[gdi::Col_TableBorderStrong] = col(C.header_line);
    c[gdi::Col_TableBorderLight] = col(C.list_grid);
    c[gdi::Col_TableRowBg] = GdiColorF(0, 0, 0, 0);
    c[gdi::Col_TableRowBgAlt] = GdiColorF(0, 0, 0, 0);
    c[gdi::Col_TextSelectedBg] = col(C.accent_soft);
    c[gdi::Col_DragDropTarget] = col(C.accent);
    c[gdi::Col_NavCursor] = col(C.accent);
    c[gdi::Col_ModalWindowDimBg] = col(C.overlay);
    gdi::CommitTheme();
}

void shutdown() {
    for (auto& kv : g_icons) { if (kv.second.tex) gdi::FreeImage(kv.second.tex); kv.second.tex = nullptr; }
    g_icons.clear();
    for (auto& kv : g_file_icons) { if (kv.second.tex) gdi::FreeImage(kv.second.tex); kv.second.tex = nullptr; }
    g_file_icons.clear();
    if (g_app_icon.tex) { gdi::FreeImage(g_app_icon.tex); g_app_icon.tex = nullptr; }
    destroy_fonts();
}

void set_device(void* dev) { (void)dev; }

static IconTex load_icon_named(const std::string& name) {
    IconTex out;
    std::wstring resname = L"ICON_" + util::wide(name);
    for (auto& ch : resname) if (ch == L'-') ch = L'_';
    out.tex = gdi::LoadImageResource(resname.c_str());
    if (out.tex) { out.w = gdi::ImageWidth(out.tex); out.h = gdi::ImageHeight(out.tex); }
    return out;
}

IconTex* icon(const std::string& name) {
    auto it = g_icons.find(name);
    if (it != g_icons.end()) return it->second.tex ? &it->second : nullptr;
    IconTex t = load_icon_named(name);
    if (!t.tex) t = load_icon_named(name + "-16");
    if (!t.tex) t = load_icon_named(name + "-24");
    if (!t.tex) t = load_icon_named(name + "-32");
    auto res = g_icons.emplace(name, t);
    return res.first->second.tex ? &res.first->second : nullptr;
}

static HICON shell_icon_for(const std::string& probe) {
    static const GUID kIID_IImageList = {0x46eb5926, 0x582e, 0x4017, {0x9f, 0xdf, 0xe8, 0x99, 0x8d, 0xaa, 0x09, 0x50}};
    SHFILEINFOW sfi{};
    if (!SHGetFileInfoW(util::wide(probe).c_str(), FILE_ATTRIBUTE_NORMAL, &sfi, sizeof(sfi), SHGFI_SYSICONINDEX | SHGFI_USEFILEATTRIBUTES)) return nullptr;
    IImageList* iml = nullptr;
    if (SUCCEEDED(SHGetImageList(SHIL_EXTRALARGE, kIID_IImageList, (void**)&iml)) && iml) {
        HICON h = nullptr;
        iml->GetIcon(sfi.iIcon, ILD_TRANSPARENT, &h);
        iml->Release();
        if (h) return h;
    }
    SHFILEINFOW sfi2{};
    if (SHGetFileInfoW(util::wide(probe).c_str(), FILE_ATTRIBUTE_NORMAL, &sfi2, sizeof(sfi2), SHGFI_ICON | SHGFI_LARGEICON | SHGFI_USEFILEATTRIBUTES) && sfi2.hIcon) return sfi2.hIcon;
    return nullptr;
}

IconTex* file_icon(const std::string& filename) {
    std::string ext = util::lower(util::path_ext(filename));
    auto it = g_file_icons.find(ext);
    if (it != g_file_icons.end()) return it->second.tex ? &it->second : nullptr;
    IconTex out;
    std::string probe = ext.empty() ? "file" : ("file." + ext);
    HICON h = shell_icon_for(probe);
    if (h) {
        out.tex = Gdiplus::Bitmap::FromHICON(h);
        DestroyIcon(h);
        if (out.tex) { out.w = (int)out.tex->GetWidth(); out.h = (int)out.tex->GetHeight(); }
    }
    auto res = g_file_icons.emplace(ext, out);
    return res.first->second.tex ? &res.first->second : nullptr;
}

void load_app_icon() {
    if (g_app_icon.tex) return;
    g_app_icon.tex = gdi::LoadImageResource(L"APPICON_PNG");
    if (g_app_icon.tex) { g_app_icon.w = gdi::ImageWidth(g_app_icon.tex); g_app_icon.h = gdi::ImageHeight(g_app_icon.tex); }
}

GdiImage app_icon_tex() { return g_app_icon.tex; }

// ---------------- modern widgets ----------------

bool Button(const char* label, GdiPoint size, bool default_btn, bool disabled) {
    gdi::GdiTheme& st = gdi::Theme();
    GdiFont* font = gdi::CurrentFont();
    float fs = gdi::CurrentFontSize();
    GdiPoint ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
    GdiPoint sz = size;
    if (sz.x <= 0.0f) sz.x = ts.x + st.FramePadding.x * 2.0f;
    if (sz.y <= 0.0f) sz.y = ts.y + st.FramePadding.y * 2.0f;
    GdiPoint p = gdi::GetScreenPos();
    if (disabled) gdi::BeginDisabled();
    gdi::PushId(label);
    gdi::HitArea("##b", sz);
    gdi::PopId();
    bool hov = gdi::IsHovered();
    bool act = gdi::IsActive();
    bool clicked = gdi::IsClicked();
    if (disabled) gdi::EndDisabled();
    GdiPoint a = p, b(p.x + sz.x, p.y + sz.y);
    GdiColor bg = default_btn ? C.accent_button : C.button;
    GdiColor hot = default_btn ? C.accent_button_hot : C.button_hot;
    GdiColor actc = default_btn ? C.accent_button_pressed : C.button_pressed;
    GdiColor txt = default_btn ? C.accent_button_text : C.button_text;
    GdiColor border = default_btn ? C.accent_button : C.button_border;
    if (disabled) { bg = hot = actc = C.button_disabled; txt = C.button_disabled_text; }
    GdiColor fill = disabled ? bg : (act ? actc : (hov ? hot : bg));
    GdiCanvas* dl = gdi::Canvas();
    dl->AddRectFilled(a, b, fill, 6.0f);
    dl->AddRect(a, b, border, 6.0f, 0, 1.0f);
    float cap_top = font->cap_top;
    float cap_bot = font->cap_bot;
    float ty = a.y + (sz.y - (cap_top + cap_bot)) * 0.5f;
    float tx = a.x + (sz.x - ts.x) * 0.5f;
    GdiColorF clip(a.x + 2.0f, a.y, b.x - 2.0f, b.y);
    dl->AddText(font, fs, GdiPoint(tx, ty), txt, label, nullptr, 0.0f, &clip);
    return clicked && !disabled;
}

bool AccentButton(const char* label, GdiPoint size, bool disabled) {
    return Button(label, size, true, disabled);
}

bool Checkbox(const char* label, bool* v, bool enabled) {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint p = gdi::GetScreenPos();
    float fs = gdi::CurrentFontSize();
    float box = 17.0f * scale;
    float h = std::max(fs + 5.0f, box + 6.0f);
    float label_w = gdi::MeasureText(label).x;
    float hit_w = box + 9.0f * scale + label_w + 6.0f;
    if (!enabled) gdi::BeginDisabled();
    gdi::PushId(label);
    gdi::HitArea("##cb", GdiPoint(hit_w, h));
    gdi::PopId();
    bool hov = gdi::IsHovered();
    bool clicked = gdi::IsClicked();
    if (!enabled) gdi::EndDisabled();
    if (clicked && enabled) *v = !*v;
    GdiPoint a(p.x, p.y + (h - box) * 0.5f);
    GdiPoint b(a.x + box, a.y + box);
    GdiColor bg = *v ? C.accent_button : (enabled && hov ? C.button_hot : C.field);
    GdiColor border = *v ? C.accent_button : (enabled && hov ? C.field_focus : C.field_border);
    if (!enabled) { bg = C.field_disabled; border = C.field_border; }
    dl->AddRectFilled(a, b, bg, 4.0f);
    dl->AddRect(a, b, border, 4.0f, 0, 1.0f);
    if (*v) {
        GdiColor ck = enabled ? C.accent_button_text : C.text_disabled;
        float x0 = a.x + box * 0.22f, y0 = a.y + box * 0.52f;
        float x1 = a.x + box * 0.43f, y1 = a.y + box * 0.72f;
        float x2 = a.x + box * 0.78f, y2 = a.y + box * 0.30f;
        dl->AddLine(GdiPoint(x0, y0), GdiPoint(x1, y1), ck, 2.0f);
        dl->AddLine(GdiPoint(x1, y1), GdiPoint(x2, y2), ck, 2.0f);
    }
    GdiColor tc = enabled ? C.text : C.text_disabled;
    dl->AddText(gdi::CurrentFont(), fs, GdiPoint(b.x + 9.0f * scale, p.y + (h - fs) * 0.5f), tc, label);
    return clicked && enabled;
}

bool Tab(const char* label, bool active, float width, float height) {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint p = gdi::GetScreenPos();
    GdiPoint ts = MeasureText(font_semibold, label);
    if (width <= 0) width = ts.x + 30.0f;
    GdiPoint a = p, b = GdiPoint(p.x + width, p.y + height);
    gdi::PushId(label);
    gdi::HitArea("##tab", GdiPoint(width, height));
    gdi::PopId();
    bool hov = gdi::IsHovered();
    if (active) {
        dl->AddRectFilled(GdiPoint(a.x + 8, b.y - 2.5f), GdiPoint(b.x - 8, b.y), C.accent, 1.25f);
    } else if (hov) {
        dl->AddRectFilled(GdiPoint(a.x + 2, a.y + 3), GdiPoint(b.x - 2, b.y - 3), C.tab_hot, 6.0f);
    }
    dl->AddText(font_semibold, font_semibold->FontSize, GdiPoint((a.x + b.x - ts.x) * 0.5f, a.y + (height - font_semibold->FontSize) * 0.5f - 1.0f), active ? C.tab_active_text : C.tab_text, label);
    return gdi::IsClicked();
}

bool SidebarItem(const char* icon, const char* label, bool active, float width, float height) {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint p = gdi::GetScreenPos();
    GdiPoint a = p, b = GdiPoint(p.x + width, p.y + height);
    gdi::PushId(label);
    gdi::HitArea("##sbi", GdiPoint(width, height));
    gdi::PopId();
    bool hov = gdi::IsHovered();
    if (active) {
        dl->AddRectFilled(a, b, C.accent_soft, 6.0f);
        dl->AddRectFilled(GdiPoint(a.x, a.y + 7), GdiPoint(a.x + 3, b.y - 7), C.accent, 1.5f);
    } else if (hov) {
        dl->AddRectFilled(a, b, C.sidebar_hot, 6.0f);
    }
    float ix = a.x + 12;
    if (icon && *icon) {
        IconTex* t = Theme::icon(icon);
        if (t) {
            dl->AddImage(t->tex, GdiPoint(ix, a.y + (height - 18) * 0.5f), GdiPoint(ix + 18, a.y + (height + 18) * 0.5f));
            ix += 27;
        }
    }
    dl->AddText(font_ui, font_ui->FontSize, GdiPoint(ix, a.y + (height - font_ui->FontSize) * 0.5f), active ? C.accent : C.text, label);
    return gdi::IsClicked();
}

bool MenuItem(const char* icon, const char* label, const char* shortcut, bool selected, bool enabled) {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint ts = MeasureText(font_ui, label);
    float sw = shortcut ? MeasureText(font_small, shortcut).x + 26.0f : 0.0f;
    float w = 36.0f + ts.x + sw + 14.0f;
    if (w < 190.0f) w = 190.0f;
    float h = 32.0f;
    if (!enabled) gdi::BeginDisabled();
    GdiPoint p = gdi::GetScreenPos();
    gdi::PushId(label);
    bool clicked = gdi::ListItem("##mi", selected, 0, GdiPoint(w, h));
    gdi::PopId();
    if (!enabled) gdi::EndDisabled();
    GdiColor tc = enabled ? C.menu_text : C.menu_disabled;
    if (icon && *icon) {
        IconTex* t = Theme::icon(icon);
        if (t) dl->AddImage(t->tex, GdiPoint(p.x + 8, p.y + (h - 16) * 0.5f), GdiPoint(p.x + 24, p.y + (h + 16) * 0.5f), GdiPoint(0, 0), GdiPoint(1, 1), enabled ? GDI_RGBA(255, 255, 255, 255) : GDI_RGBA(255, 255, 255, 110));
    }
    dl->AddText(font_ui, font_ui->FontSize, GdiPoint(p.x + 32, p.y + (h - font_ui->FontSize) * 0.5f), tc, label);
    if (shortcut) {
        float sw2 = MeasureText(font_small, shortcut).x;
        dl->AddText(font_small, font_small->FontSize, GdiPoint(p.x + w - sw2 - 10, p.y + (h - font_small->FontSize) * 0.5f), C.menu_disabled, shortcut);
    }
    return clicked && enabled;
}

void PushMenuStyle() {
    gdi::PushTheme(gdi::Var_WindowPadding, GdiPoint(8, 8));
    gdi::PushTheme(gdi::Var_ItemSpacing, GdiPoint(4, 3));
    gdi::PushTheme(gdi::Var_FramePadding, GdiPoint(10, 6));
    gdi::PushTheme(gdi::Var_PopupRounding, 8.0f);
    gdi::PushTheme(gdi::Var_PopupBorderSize, 1.0f);
    gdi::PushColor(gdi::Col_MenuBarBg, gdi::ToColorF(C.window));
    gdi::PushColor(gdi::Col_PopupBg, gdi::ToColorF(C.menu_bg));
    gdi::PushColor(gdi::Col_Border, gdi::ToColorF(C.menu_border));
    gdi::PushColor(gdi::Col_Header, gdi::ToColorF(C.menu_hot));
    gdi::PushColor(gdi::Col_HeaderHovered, gdi::ToColorF(C.menu_hot));
    gdi::PushColor(gdi::Col_HeaderActive, gdi::ToColorF(C.accent_soft));
    gdi::PushColor(gdi::Col_Text, gdi::ToColorF(C.menu_text));
    gdi::PushColor(gdi::Col_TextDisabled, gdi::ToColorF(C.menu_disabled));
    gdi::PushColor(gdi::Col_Separator, gdi::ToColorF(C.separator));
}

void PopMenuStyle() {
    gdi::PopColor(9);
    gdi::PopTheme(5);
}

bool Edit(const char* id, std::string& value, GdiPoint size, bool disabled, bool password, int flags) {
    if (disabled) gdi::BeginDisabled();
    if (size.x > 0) gdi::SetItemWidth(size.x);
    float pad_y = size.y > 0 ? std::max(2.0f, (size.y - gdi::CurrentFontSize()) * 0.5f) : 5.0f;
    gdi::PushTheme(gdi::Var_FrameRounding, 5.0f);
    gdi::PushTheme(gdi::Var_FrameBorderSize, 1.0f);
    gdi::PushTheme(gdi::Var_FramePadding, GdiPoint(8, pad_y));
    gdi::PushColor(gdi::Col_FrameBg, gdi::ToColorF(disabled ? C.field_disabled : C.field));
    gdi::PushColor(gdi::Col_FrameBgHovered, gdi::ToColorF(disabled ? C.field_disabled : C.field));
    gdi::PushColor(gdi::Col_FrameBgActive, gdi::ToColorF(disabled ? C.field_disabled : C.field));
    gdi::PushColor(gdi::Col_Border, gdi::ToColorF(C.field_border));
    if (password) flags |= gdi::Input_Password;
    bool changed = gdi::Edit(id, &value, flags);
    gdi::PopColor(4);
    gdi::PopTheme(3);
    if (disabled) gdi::EndDisabled();
    return changed;
}

bool Combo(const char* id, int* current, const char* const* items, int count, GdiPoint size, bool disabled) {
    if (disabled) gdi::BeginDisabled();
    gdi::PushTheme(gdi::Var_FrameRounding, 5.0f);
    gdi::PushTheme(gdi::Var_FrameBorderSize, 1.0f);
    gdi::PushColor(gdi::Col_FrameBg, gdi::ToColorF(C.field));
    gdi::PushColor(gdi::Col_FrameBgHovered, gdi::ToColorF(C.button_hot));
    gdi::PushColor(gdi::Col_FrameBgActive, gdi::ToColorF(C.button_hot));
    gdi::PushColor(gdi::Col_Border, gdi::ToColorF(C.field_border));
    gdi::PushColor(gdi::Col_PopupBg, gdi::ToColorF(C.menu_bg));
    gdi::PushColor(gdi::Col_Header, gdi::ToColorF(C.menu_hot));
    gdi::PushColor(gdi::Col_HeaderHovered, gdi::ToColorF(C.menu_hot));
    gdi::PushColor(gdi::Col_HeaderActive, gdi::ToColorF(C.accent_soft));
    if (size.x > 0) gdi::SetItemWidth(size.x);
    bool changed = false;
    if (gdi::BeginCombo(id, (*current >= 0 && *current < count) ? items[*current] : "", gdi::Combo_HeightLarge)) {
        for (int i = 0; i < count; i++) {
            bool sel = i == *current;
            if (gdi::ListItem(items[i], sel)) { *current = i; changed = true; }
            if (sel) gdi::SetDefaultFocus();
        }
        gdi::EndCombo();
    }
    gdi::PopColor(8);
    gdi::PopTheme(2);
    if (disabled) gdi::EndDisabled();
    return changed;
}

void TextMuted(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char buf[1024]; vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    gdi::PushColor(gdi::Col_Text, gdi::ToColorF(C.text_muted));
    gdi::Label(buf);
    gdi::PopColor();
}
void LabelDisabled(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char buf[1024]; vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    gdi::PushColor(gdi::Col_Text, gdi::ToColorF(C.text_disabled));
    gdi::Label(buf);
    gdi::PopColor();
}
void TextColored(GdiColor col, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char buf[1024]; vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    gdi::PushColor(gdi::Col_Text, gdi::ToColorF(col));
    gdi::Label(buf);
    gdi::PopColor();
}

void ProgressBar(float frac, GdiPoint size, bool indeterminate) {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint p = gdi::GetScreenPos();
    if (size.x <= 0) size.x = gdi::GetAvail().x;
    if (size.y <= 0) size.y = 8.0f;
    frac = frac < 0 ? 0 : (frac > 1 ? 1 : frac);
    dl->AddRectFilled(p, GdiPoint(p.x + size.x, p.y + size.y), C.progress_track, size.y * 0.5f);
    float w = indeterminate ? size.x * 0.3f : size.x * frac;
    if (w > 0.5f) {
        dl->AddRectFilled(p, GdiPoint(p.x + w, p.y + size.y), C.progress_fill, size.y * 0.5f);
    }
    gdi::Reserve(size);
}

void Divider() {
    GdiCanvas* dl = gdi::Canvas();
    GdiPoint p = gdi::GetScreenPos();
    float w = gdi::GetAvail().x;
    dl->AddLine(GdiPoint(p.x, p.y + 3), GdiPoint(p.x + w, p.y + 3), C.separator, 1.0f);
    gdi::Reserve(GdiPoint(w, 7));
}

void SectionTitle(const char* text) {
    gdi::PushFont(font_semibold);
    gdi::Label(text);
    gdi::PopFont();
}

void Tooltip(const char* text) {
    if (gdi::IsHovered(gdi::Hover_DelayShort) && text && *text) {
        gdi::PushTheme(gdi::Var_WindowPadding, GdiPoint(8, 5));
        gdi::PushColor(gdi::Col_PopupBg, gdi::ToColorF(C.dark ? GDI_RGBA(58, 60, 66, 255) : GDI_RGBA(38, 42, 50, 255)));
        gdi::PushColor(gdi::Col_Text, GdiColorF(1, 1, 1, 1));
        gdi::BeginTooltip();
        gdi::Label(text);
        gdi::EndTooltip();
        gdi::PopColor(2);
        gdi::PopTheme();
    }
}

void DrawIcon(GdiImage tex, GdiPoint pos, float size, GdiColor tint) {
    if (!tex) return;
    gdi::Canvas()->AddImage(tex, pos, GdiPoint(pos.x + size, pos.y + size), GdiPoint(0, 0), GdiPoint(1, 1), tint);
}
void DrawIcon(const char* name, GdiPoint pos, float size, GdiColor tint) {
    IconTex* t = icon(name);
    if (t) DrawIcon(t->tex, pos, size, tint);
}
void DrawFileIcon(const std::string& filename, GdiPoint pos, float size, GdiColor tint) {
    IconTex* t = file_icon(filename);
    if (t) DrawIcon(t->tex, pos, size, tint);
}

GdiPoint MeasureText(GdiFont* font, const char* text) {
    if (!font) font = font_ui;
    return font->CalcTextSizeA(font->FontSize, FLT_MAX, 0.0f, text);
}

std::string Ellipsize(GdiFont* font, const std::string& text, float max_w) {
    if (!font) font = font_ui;
    if (MeasureText(font, text.c_str()).x <= max_w) return text;
    std::string ell = "...";
    float ew = MeasureText(font, ell.c_str()).x;
    if (max_w <= ew) return "";
    size_t lo = 0, hi = text.size();
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2;
        while (mid < text.size() && ((unsigned char)text[mid] & 0xC0) == 0x80) mid++;
        if (mid > hi) mid = hi;
        if (mid <= lo) { hi = lo; break; }
        std::string sub = text.substr(0, mid);
        if (MeasureText(font, sub.c_str()).x + ew <= max_w) lo = mid;
        else hi = mid - 1;
    }
    while (lo > 0 && lo < text.size() && ((unsigned char)text[lo] & 0xC0) == 0x80) lo--;
    return text.substr(0, lo) + ell;
}

void PushInputStyle(bool focused) {
    gdi::PushTheme(gdi::Var_FrameRounding, 5.0f);
    gdi::PushTheme(gdi::Var_FrameBorderSize, 1.0f);
    gdi::PushColor(gdi::Col_FrameBg, gdi::ToColorF(C.field));
    gdi::PushColor(gdi::Col_Border, gdi::ToColorF(focused ? C.field_focus : C.field_border));
}
void PopInputStyle() {
    gdi::PopColor(2);
    gdi::PopTheme(2);
}

} // namespace Theme
