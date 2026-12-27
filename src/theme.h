#pragma once
#include "gdi.h"
#include <string>
#include <unordered_map>
#include <cstdint>

struct Palette {
    bool dark = false;
    GdiColor window, toolbar, toolbar_line, list, list_grid, list_frame, header, header_line, header_sep, header_sorted;
    GdiColor text, text_muted, text_disabled, accent, accent_hot, accent_soft;
    GdiColor selection, selection_text, selection_inactive;
    GdiColor field, field_border, field_focus, field_disabled;
    GdiColor button, button_hot, button_pressed, button_border, button_bottom, button_text, button_disabled, button_disabled_text;
    GdiColor accent_button, accent_button_hot, accent_button_pressed, accent_button_text;
    GdiColor menu_bg, menu_hot, menu_border, menu_text, menu_disabled;
    GdiColor status_bg, status_text, status_line;
    GdiColor sidebar, sidebar_line, sidebar_hot, sidebar_sel, sidebar_sel_text;
    GdiColor progress_track, progress_fill, progress_fill2;
    GdiColor success, error, warning, link;
    GdiColor chip_web, chip_web_text, chip_torrent, chip_torrent_text;
    GdiColor dialog_bg, dialog_title, dialog_border, overlay;
    GdiColor scrollbar, scrollbar_hot, tab, tab_hot, tab_active, tab_text, tab_active_text;
    GdiColor card, card_border, toast_bg, toast_border;
    GdiColor row_hot, row_alt;
    GdiColor titlebar, titlebar_text, titlebar_muted, titlebar_button_hot, titlebar_close_hot;
    GdiColor group_border, separator;
};

struct IconTex {
    GdiImage tex = nullptr;
    int w = 0, h = 0;
};

namespace Theme {

extern Palette C;
extern float scale;

void init(float dpi_scale);
void set_dark(bool dark);
void apply_style();
void rebuild_fonts(float dpi_scale);
void reload_fonts();
void shutdown();

extern GdiFont* font_ui;
extern GdiFont* font_small;
extern GdiFont* font_semibold;
extern GdiFont* font_bold;
extern GdiFont* font_title;
extern GdiFont* font_h1;
extern GdiFont* font_mono;
extern GdiFont* font_icons;
extern int fonts_version;
extern int main_fonts_version;

struct FontSet {
    GdiFont* ui = nullptr;
    GdiFont* small = nullptr;
    GdiFont* semibold = nullptr;
    GdiFont* bold = nullptr;
    GdiFont* title = nullptr;
    GdiFont* h1 = nullptr;
    GdiFont* mono = nullptr;
    GdiFont* icons = nullptr;
};
FontSet save_fonts();
void restore_fonts(const FontSet& f);

IconTex* icon(const std::string& name);
IconTex* file_icon(const std::string& filename);
GdiImage app_icon_tex();
void load_app_icon();
void set_device(void* dev);

bool Button(const char* label, GdiPoint size = GdiPoint(0, 0), bool default_btn = false, bool disabled = false);
bool AccentButton(const char* label, GdiPoint size = GdiPoint(0, 0), bool disabled = false);
bool Checkbox(const char* label, bool* v, bool enabled = true);
bool Tab(const char* label, bool active, float width = 0, float height = 36);
bool SidebarItem(const char* icon, const char* label, bool active, float width, float height = 38);
bool MenuItem(const char* icon, const char* label, const char* shortcut = nullptr, bool selected = false, bool enabled = true);
void PushMenuStyle();
void PopMenuStyle();
bool Edit(const char* id, std::string& value, GdiPoint size = GdiPoint(0, 0), bool disabled = false, bool password = false, int flags = 0);
bool Combo(const char* id, int* current, const char* const* items, int count, GdiPoint size = GdiPoint(0, 0), bool disabled = false);
void TextMuted(const char* fmt, ...);
void LabelDisabled(const char* fmt, ...);
void TextColored(GdiColor col, const char* fmt, ...);
void ProgressBar(float frac, GdiPoint size, bool indeterminate = false);
void Divider();
void SectionTitle(const char* text);
void Tooltip(const char* text);
void DrawIcon(GdiImage tex, GdiPoint pos, float size, GdiColor tint = GDI_RGBA_WHITE);
void DrawIcon(const char* name, GdiPoint pos, float size, GdiColor tint = GDI_RGBA_WHITE);
void DrawFileIcon(const std::string& filename, GdiPoint pos, float size, GdiColor tint = GDI_RGBA_WHITE);
GdiPoint MeasureText(GdiFont* font, const char* text);
std::string Ellipsize(GdiFont* font, const std::string& text, float max_w);
void PushInputStyle(bool focused = false);
void PopInputStyle();

} // namespace Theme
