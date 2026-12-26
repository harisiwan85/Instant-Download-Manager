// ---------------- context ----------------

namespace gdi {

struct WinState {
    std::string name;
    uint32_t id = 0;
    GdiPoint pos, size;
    GdiPoint cursor;
    GdiPoint padding;
    GdiPoint item_spacing;
    int flags = 0;
    bool is_root = false, is_child = false, is_popup = false, is_modal = false, is_tooltip = false, in_popup = false;
    int popup_kind = 0;
    uint32_t popup_id = 0;
    float scroll_y = 0, scroll_target_y = 0, scroll_max = 0;
    bool scroll_drag = false;
    float scroll_drag_off = 0;
    GdiPoint clip_min, clip_max;
    float rounding = 0;
    bool has_bg = false;
    GdiColor bg = 0, border = 0;
    float border_size = 0;
    bool disabled = false;
    GdiFont* font = nullptr;
    float wrap_width = 0;
    bool wrap_set = false;
    bool same_line = false;
    bool line_ended = false;
    GdiPoint last_item_min, last_item_max;
    bool last_item_valid = false;
    uint32_t last_item_id = 0;
    bool last_item_hovered = false, last_item_clicked = false, last_item_active = false;
    bool last_item_edited = false, last_item_deactivated = false;
    double last_item_hover_start = 0;
    std::vector<uint32_t> id_stack;
    bool in_menubar = false;
    float content_max_x = 0, content_max_y = 0;
    int bg_cmd = -1;
    bool open = true;
    bool appearing = false;
    double open_time = 0;
    bool auto_size = false;
    bool scrollbar = true;
    bool child_border = false;
    // table
    bool table_active = false;
    int t_cols = 0, t_flags = 0;
    GdiPoint t_pos, t_size;
    float t_col_x[16]{}, t_col_w[16]{};
    int t_col_flags[16]{};
    std::string t_col_label[16];
    int t_cur_col = -1;
    float t_row_y = 0, t_row_h = 0, t_header_h = 0;
    float t_scroll_y = 0, t_scroll_max = 0;
    int t_row_index = 0;
    int t_row_bg_cmd = -1;
    float t_start_y = 0;
    bool t_scroll_drag = false;
    float t_scroll_drag_off = 0;
    bool t_in_header = false;
    float t_total_h = 0;
    // menu
    bool menu_pushed = false;
    // popup auto-size
    GdiPoint popup_anchor;
    // info
    GdiPoint info_pos, info_size;
};

struct EditState {
    uint32_t id = 0;
    std::string text;
    std::string orig;
    int cursor = 0, sel_start = 0, sel_end = 0;
    bool active = false;
    double blink = 0;
    bool select_all = false;
    bool multiline = false;
    bool password = false;
    bool readonly = false;
    bool is_int = false, is_double = false;
    int* int_ptr = nullptr;
    double* double_ptr = nullptr;
    std::string fmt;
    int scroll_x = 0, scroll_y = 0;
    bool changed = false, deactivated = false, enter = false;
    double last_click = 0;
    int click_count = 0;
};

struct Ctx {
    GdiInputState io;
    GdiTheme style;
    std::vector<GdiTheme> style_stack;
    std::vector<std::pair<int, GdiColorF>> color_stack;
    std::vector<std::pair<int, float>> var_stack_f;
    std::vector<std::pair<int, GdiPoint>> var_stack_v;
    std::vector<GdiFont*> font_stack;
    GdiFont* fonts[8]{};
    std::vector<WinState> wins;
    std::vector<GdiCanvas::Cmd> cmds, deferred;
    GdiCanvas dl;
    double start = 0, last_frame = 0, time = 0;
    bool frame_active = false;
    int frame = 0;
    struct Ev { int type; float x, y; int a; int mods = 0; };
    std::vector<Ev> events;
    std::vector<wchar_t> chars;
    bool mouse_inside = false;
    std::unordered_map<uint32_t, bool> popup_open;
    std::unordered_map<uint32_t, GdiPoint> popup_pos;
    std::unordered_map<uint32_t, GdiPoint> popup_size;
    std::unordered_map<uint32_t, GdiPoint> popup_anchor;
    std::unordered_map<uint32_t, int> popup_frame;
    std::unordered_map<uint32_t, int> popup_kind;
    std::unordered_map<uint32_t, float> popup_fixed_w;
    std::vector<uint32_t> popup_stack;
    GdiPoint next_pos, next_size, next_pivot;
    int next_pos_cond = 0, next_size_cond = 0;
    bool has_next_pos = false, has_next_size = false;
    float next_item_width = 0;
    bool focus_next = false;
    uint32_t active_id = 0;
    uint32_t hot_id = 0;
    std::unordered_map<uint32_t, EditState> edits;
    uint32_t edit_active_id = 0;
    bool mouse_dragging = false;
    GdiPoint drag_start;
    int drag_button = 0;
    double last_click_time = 0;
    GdiPoint last_click_pos;
    int click_count = 0;
    bool modal_open = false;
    uint32_t modal_id = 0;
    std::unordered_map<std::string, GdiWindowRect> named;
    int mouse_cursor = 0;
    int disabled_depth = 0;
    uint32_t hover_menu_id = 0;
    int hover_menu_frame = -10;
    uint32_t open_menu_id = 0;
    bool close_menus = false;
    GdiWindow* host = nullptr;
    std::unordered_map<uint32_t, double> hover_start;
    std::vector<int> popup_wins;
    std::vector<bool> menu_pushed_stack;
    std::vector<int> table_wins;
    bool in_frame = false;
    GdiTheme base_style;
    GdiColor last_bg = GDI_RGBA(240, 242, 245, 255);
};

static Ctx* g_ctx = nullptr;

static inline Ctx* C() { return g_ctx; }
GdiFont* dl_current_font() { return (g_ctx && !g_ctx->wins.empty()) ? g_ctx->wins.back().font : (g_ctx && !g_ctx->font_stack.empty() ? g_ctx->font_stack.back() : (g_ctx ? g_ctx->fonts[0] : nullptr)); }
static inline WinState* W() { return g_ctx && !g_ctx->wins.empty() ? &g_ctx->wins.back() : nullptr; }

static uint32_t hash_str(const char* s, uint32_t seed = 2166136261u) {
    uint32_t h = seed;
    for (; s && *s; s++) { h ^= (unsigned char)*s; h *= 16777619u; }
    return h;
}
static uint32_t hash_id(uint32_t a, uint32_t b) {
    uint32_t h = a ^ (b + 0x9e3779b9u + (a << 6) + (a >> 2));
    return h ? h : 1;
}
static uint32_t widget_id(const char* label) {
    WinState* w = W();
    uint32_t h = w ? w->id : 1;
    if (w) for (uint32_t id : w->id_stack) h = hash_id(h, id);
    return hash_id(h, hash_str(label));
}

static bool popup_is_open(uint32_t id) {
    auto it = C()->popup_open.find(id);
    return it != C()->popup_open.end() && it->second;
}
static bool any_popup_open() {
    for (auto& kv : C()->popup_open) if (kv.second) return true;
    return false;
}
static bool any_modal_open() {
    for (auto& kv : C()->popup_open) if (kv.second) {
        auto k = C()->popup_kind.find(kv.first);
        if (k != C()->popup_kind.end() && k->second == 3) return true;
    }
    return false;
}
static void close_popup(uint32_t id) {
    Ctx* c = C();
    c->popup_open[id] = false;
    c->popup_pos.erase(id);
    c->popup_size.erase(id);
    c->popup_fixed_w.erase(id);
    auto& st = c->popup_stack;
    st.erase(std::remove(st.begin(), st.end(), id), st.end());
    if (c->modal_id == id) { c->modal_open = false; c->modal_id = 0; }
}
static void close_all_menus() {
    Ctx* c = C();
    std::vector<uint32_t> to_close;
    for (auto& kv : c->popup_open) if (kv.second) {
        auto k = c->popup_kind.find(kv.first);
        if (k != c->popup_kind.end() && (k->second == 2 || k->second == 4)) to_close.push_back(kv.first);
    }
    for (uint32_t id : to_close) close_popup(id);
    c->open_menu_id = 0;
}

static GdiColor style_col(int idx) {
    return ToColor(C()->style.Colors[idx]);
}
static GdiColor apply_disabled(GdiColor col) {
    Ctx* c = C();
    if (c->disabled_depth > 0) return with_alpha(col, c->style.DisabledAlpha);
    return col;
}

static GdiPoint cursor_screen(WinState* w) {
    if (w->line_ended && !w->same_line) { w->cursor.x = w->padding.x; w->line_ended = false; }
    return GdiPoint(w->pos.x + w->cursor.x, w->pos.y + w->cursor.y - w->scroll_y);
}
static void note_content(WinState* w, GdiPoint item_min, GdiPoint item_max) {
    float rx = item_max.x - w->pos.x;
    float ry = item_max.y - w->pos.y + w->scroll_y;
    if (rx > w->content_max_x) w->content_max_x = rx;
    if (ry > w->content_max_y) w->content_max_y = ry;
}

static bool mouse_in_rect(GdiPoint mp, GdiPoint a, GdiPoint b) {
    return mp.x >= a.x && mp.x < b.x && mp.y >= a.y && mp.y < b.y;
}
static bool mouse_in_clip(WinState* w, GdiPoint mp) {
    return mp.x >= w->clip_min.x && mp.x < w->clip_max.x && mp.y >= w->clip_min.y && mp.y < w->clip_max.y;
}
static bool window_interactive(WinState* w) {
    Ctx* c = C();
    if (c->disabled_depth > 0) return false;
    if (w->is_popup || w->in_popup) return true;
    if (any_popup_open()) return false;
    return true;
}

static void register_item(WinState* w, uint32_t id, GdiPoint a, GdiPoint b, bool hovered, bool clicked, bool active, bool edited, bool deactivated) {
    w->last_item_min = a;
    w->last_item_max = b;
    w->last_item_valid = true;
    w->last_item_id = id;
    w->last_item_hovered = hovered;
    w->last_item_clicked = clicked;
    w->last_item_active = active;
    w->last_item_edited = edited;
    w->last_item_deactivated = deactivated;
    note_content(w, a, b);
    if (w->table_active && w->t_cur_col >= 0) {
        float rh = (b.y - w->t_row_y) + C()->style.CellPadding.y;
        if (rh > w->t_row_h) w->t_row_h = rh;
    }
}

static bool item_hover(WinState* w, GdiPoint a, GdiPoint b) {
    Ctx* c = C();
    if (!window_interactive(w)) return false;
    if (!c->mouse_inside) return false;
    if (!mouse_in_rect(c->io.MousePos, a, b)) return false;
    if (!mouse_in_clip(w, c->io.MousePos)) return false;
    return true;
}

static void push_window_state(const WinState& ws) {
    C()->wins.push_back(ws);
}
static void pop_window_state() {
    C()->wins.pop_back();
}

// ---------------- style stack ----------------

void PushColor(int idx, GdiColorF col) {
    Ctx* c = C();
    c->color_stack.push_back({idx, c->style.Colors[idx]});
    c->style.Colors[idx] = col;
}
void PushColor(int idx, GdiColor col) { PushColor(idx, ToColorF(col)); }
void PopColor(int count) {
    Ctx* c = C();
    for (int i = 0; i < count && !c->color_stack.empty(); i++) {
        auto p = c->color_stack.back(); c->color_stack.pop_back();
        c->style.Colors[p.first] = p.second;
    }
}
void PushTheme(int idx, float val) {
    Ctx* c = C();
    GdiTheme& s = c->style;
    c->var_stack_f.push_back({idx, 0});
    switch (idx) {
        case Var_WindowRounding: c->var_stack_f.back().second = s.WindowRounding; s.WindowRounding = val; break;
        case Var_WindowBorderSize: c->var_stack_f.back().second = s.WindowBorderSize; s.WindowBorderSize = val; break;
        case Var_ChildRounding: c->var_stack_f.back().second = s.ChildRounding; s.ChildRounding = val; break;
        case Var_ChildBorderSize: c->var_stack_f.back().second = s.ChildBorderSize; s.ChildBorderSize = val; break;
        case Var_PopupRounding: c->var_stack_f.back().second = s.PopupRounding; s.PopupRounding = val; break;
        case Var_PopupBorderSize: c->var_stack_f.back().second = s.PopupBorderSize; s.PopupBorderSize = val; break;
        case Var_FrameRounding: c->var_stack_f.back().second = s.FrameRounding; s.FrameRounding = val; break;
        case Var_FrameBorderSize: c->var_stack_f.back().second = s.FrameBorderSize; s.FrameBorderSize = val; break;
        case Var_ScrollbarSize: c->var_stack_f.back().second = s.ScrollbarSize; s.ScrollbarSize = val; break;
        case Var_ScrollbarRounding: c->var_stack_f.back().second = s.ScrollbarRounding; s.ScrollbarRounding = val; break;
        case Var_GrabMinSize: c->var_stack_f.back().second = s.GrabMinSize; s.GrabMinSize = val; break;
        case Var_GrabRounding: c->var_stack_f.back().second = s.GrabRounding; s.GrabRounding = val; break;
        case Var_TabRounding: c->var_stack_f.back().second = s.TabRounding; s.TabRounding = val; break;
        case Var_DisabledAlpha: c->var_stack_f.back().second = s.DisabledAlpha; s.DisabledAlpha = val; break;
        default: break;
    }
}
void PushTheme(int idx, GdiPoint val) {
    Ctx* c = C();
    GdiTheme& s = c->style;
    c->var_stack_v.push_back({idx, GdiPoint(0, 0)});
    switch (idx) {
        case Var_WindowPadding: c->var_stack_v.back().second = s.WindowPadding; s.WindowPadding = val; break;
        case Var_FramePadding: c->var_stack_v.back().second = s.FramePadding; s.FramePadding = val; break;
        case Var_ItemSpacing: c->var_stack_v.back().second = s.ItemSpacing; s.ItemSpacing = val; break;
        case Var_ItemInnerSpacing: c->var_stack_v.back().second = s.ItemInnerSpacing; s.ItemInnerSpacing = val; break;
        case Var_CellPadding: c->var_stack_v.back().second = s.CellPadding; s.CellPadding = val; break;
        default: break;
    }
}
void PopTheme(int count) {
    Ctx* c = C();
    for (int i = 0; i < count; i++) {
        if (!c->var_stack_v.empty()) {
            auto p = c->var_stack_v.back(); c->var_stack_v.pop_back();
            GdiTheme& s = c->style;
            switch (p.first) {
                case Var_WindowPadding: s.WindowPadding = p.second; break;
                case Var_FramePadding: s.FramePadding = p.second; break;
                case Var_ItemSpacing: s.ItemSpacing = p.second; break;
                case Var_ItemInnerSpacing: s.ItemInnerSpacing = p.second; break;
                case Var_CellPadding: s.CellPadding = p.second; break;
                default: break;
            }
        } else if (!c->var_stack_f.empty()) {
            auto p = c->var_stack_f.back(); c->var_stack_f.pop_back();
            GdiTheme& s = c->style;
            switch (p.first) {
                case Var_WindowRounding: s.WindowRounding = p.second; break;
                case Var_WindowBorderSize: s.WindowBorderSize = p.second; break;
                case Var_ChildRounding: s.ChildRounding = p.second; break;
                case Var_ChildBorderSize: s.ChildBorderSize = p.second; break;
                case Var_PopupRounding: s.PopupRounding = p.second; break;
                case Var_PopupBorderSize: s.PopupBorderSize = p.second; break;
                case Var_FrameRounding: s.FrameRounding = p.second; break;
                case Var_FrameBorderSize: s.FrameBorderSize = p.second; break;
                case Var_ScrollbarSize: s.ScrollbarSize = p.second; break;
                case Var_ScrollbarRounding: s.ScrollbarRounding = p.second; break;
                case Var_GrabMinSize: s.GrabMinSize = p.second; break;
                case Var_GrabRounding: s.GrabRounding = p.second; break;
                case Var_TabRounding: s.TabRounding = p.second; break;
                case Var_DisabledAlpha: s.DisabledAlpha = p.second; break;
                default: break;
            }
        }
    }
}

GdiColorF ToColorF(GdiColor col) {
    return GdiColorF((float)(col & 0xFF) / 255.0f, (float)((col >> 8) & 0xFF) / 255.0f, (float)((col >> 16) & 0xFF) / 255.0f, (float)((col >> 24) & 0xFF) / 255.0f);
}
GdiColor ToColor(GdiColorF c) {
    auto cl = [](float v) { int i = (int)(v * 255.0f + 0.5f); return i < 0 ? 0 : (i > 255 ? 255 : i); };
    return GDI_RGBA(cl(c.x), cl(c.y), cl(c.z), cl(c.w));
}

// ---------------- context / frame ----------------

void* CreateContext() {
    ensure_gdiplus();
    Ctx* c = new Ctx();
    c->start = (double)GetTickCount64() / 1000.0;
    c->last_frame = c->start;
    c->dl.ctx = c;
    c->dl.out = &c->cmds;
    c->dl.clip_min = GdiPoint(0, 0);
    c->dl.clip_max = GdiPoint(100000, 100000);
    return c;
}
void DestroyContext(void* ctx) {
    Ctx* c = (Ctx*)ctx;
    if (!c) return;
    if (g_ctx == c) g_ctx = nullptr;
    delete c;
}
void SetContext(void* ctx) { g_ctx = (Ctx*)ctx; }
void* CurrentContext() { return g_ctx; }
GdiInputState& Input() { return C()->io; }
GdiTheme& Theme() { return C()->style; }
double Now() { return C()->time; }
static GdiViewport g_viewport;
GdiViewport* MainViewport() { g_viewport.Pos = GdiPoint(0, 0); g_viewport.Size = C()->io.DisplaySize; return &g_viewport; }

void SetFonts(GdiFont* ui_font, GdiFont* small_font, GdiFont* semibold_font, GdiFont* bold_font, GdiFont* title_font, GdiFont* h1_font, GdiFont* mono_font, GdiFont* icons_font) {
    Ctx* c = C();
    c->fonts[0] = ui_font; c->fonts[1] = small_font; c->fonts[2] = semibold_font; c->fonts[3] = bold_font;
    c->fonts[4] = title_font; c->fonts[5] = h1_font; c->fonts[6] = mono_font; c->fonts[7] = icons_font;
}

void GdiInputState::AddMousePosEvent(float x, float y) {
    Ctx* c = C();
    c->events.push_back({0, x, y, 0});
}
void GdiInputState::AddKeyEvent(int key, bool down) {
    Ctx* c = C();
    c->events.push_back({down ? 3 : 4, 0, 0, key});
}

void BeginFrame() {
    Ctx* c = C();
    c->frame++;
    double now = (double)GetTickCount64() / 1000.0;
    c->time = now - c->start;
    float dt = (float)(now - c->last_frame);
    if (dt < 0.001f) dt = 0.001f;
    if (dt > 0.2f) dt = 0.2f;
    c->last_frame = now;
    c->io.DeltaTime = dt;
    c->io.MouseClicked[0] = c->io.MouseClicked[1] = c->io.MouseClicked[2] = false;
    c->io.MouseReleased[0] = c->io.MouseReleased[1] = c->io.MouseReleased[2] = false;
    c->io.MouseDoubleClicked[0] = c->io.MouseDoubleClicked[1] = c->io.MouseDoubleClicked[2] = false;
    c->io.MouseWheel = 0.0f;
    for (int i = 0; i < Key_COUNT; i++) c->io.KeysPressed[i] = false;
    c->io.WantTextInput = false;
    c->next_item_width = 0;
    c->focus_next = false;
    c->mouse_cursor = 0;
    c->close_menus = false;
    c->cmds.clear();
    c->deferred.clear();
    c->wins.clear();
    c->popup_wins.clear();
    c->menu_pushed_stack.clear();
    c->table_wins.clear();
    c->dl.out = &c->cmds;
    c->dl.clip_min = GdiPoint(0, 0);
    c->dl.clip_max = c->io.DisplaySize;
    c->dl.clip_stack.clear();
    c->dl.path.clear();
    c->named.clear();
    c->style = c->base_style;
    c->style_stack.clear();
    c->color_stack.clear();
    c->var_stack_f.clear();
    c->var_stack_v.clear();
    c->font_stack.clear();
    c->disabled_depth = 0;
    c->has_next_pos = c->has_next_size = false;
    c->next_pos_cond = c->next_size_cond = 0;
    c->next_pivot = GdiPoint(0, 0);
    bool ev_ctrl = false, ev_shift = false, ev_alt = false;
    for (auto& ev : c->events) {
        if (ev.type == 0) {
            c->io.MousePos = GdiPoint(ev.x, ev.y);
            c->mouse_inside = true;
        } else if (ev.type == 1) {
            int b = ev.a;
            if (b >= 0 && b < 3) {
                c->io.MouseDown[b] = true;
                c->io.MouseClicked[b] = true;
                if (b == 0) {
                    double now2 = c->time;
                    if (now2 - c->last_click_time < 0.35 && fabsf(ev.x - c->last_click_pos.x) < 5 && fabsf(ev.y - c->last_click_pos.y) < 5) {
                        c->io.MouseDoubleClicked[0] = true;
                        c->click_count++;
                    } else c->click_count = 1;
                    c->last_click_time = now2;
                    c->last_click_pos = GdiPoint(ev.x, ev.y);
                    c->drag_start = GdiPoint(ev.x, ev.y);
                    c->mouse_dragging = false;
                    c->drag_button = 0;
                }
            }
        } else if (ev.type == 2) {
            int b = ev.a;
            if (b >= 0 && b < 3) {
                c->io.MouseDown[b] = false;
                c->io.MouseReleased[b] = true;
            }
        } else if (ev.type == 3) {
            int k = ev.a;
            if (ev.mods & 1) ev_ctrl = true;
            if (ev.mods & 2) ev_shift = true;
            if (ev.mods & 4) ev_alt = true;
            if (k >= 0 && k < Key_COUNT) {
                if (!c->io.KeysDown[k]) c->io.KeysPressed[k] = true;
                c->io.KeysDown[k] = true;
            }
        } else if (ev.type == 4) {
            int k = ev.a;
            if (k >= 0 && k < Key_COUNT) c->io.KeysDown[k] = false;
        } else if (ev.type == 5) {
            c->io.MouseWheel += ev.y;
        } else if (ev.type == 6) {
            c->mouse_inside = false;
        } else if (ev.type == 7) {
            c->chars.push_back((wchar_t)ev.a);
        }
    }
    c->events.clear();
    c->io.KeyCtrl = ev_ctrl || (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    c->io.KeyShift = ev_shift || (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    c->io.KeyAlt = ev_alt || (GetKeyState(VK_MENU) & 0x8000) != 0;
    if (c->io.MouseDown[0] && !c->mouse_dragging) {
        float dx = c->io.MousePos.x - c->drag_start.x, dy = c->io.MousePos.y - c->drag_start.y;
        if (dx * dx + dy * dy > 36.0f) c->mouse_dragging = true;
    }
    if (!c->io.MouseDown[0]) c->mouse_dragging = false;
    c->in_frame = true;
}

void CommitTheme() {
    Ctx* c = C();
    if (c && c->color_stack.empty() && c->var_stack_f.empty() && c->var_stack_v.empty()) c->base_style = c->style;
}

void EndFrame() {
    Ctx* c = C();
    c->in_frame = false;
    c->chars.clear();
}

// ---------------- input queries ----------------

bool KeyPressed(int key, bool repeat) {
    Ctx* c = C();
    if (key < 0 || key >= Key_COUNT) return false;
    return c->io.KeysPressed[key];
}
bool MouseClicked(int button) {
    if (button < 0 || button > 2) return false;
    return C()->io.MouseClicked[button];
}
bool MouseDown(int button) {
    if (button < 0 || button > 2) return false;
    return C()->io.MouseDown[button];
}
bool MouseDragging(int button, float lock_threshold) {
    Ctx* c = C();
    if (button != 0 || !c->io.MouseDown[0]) return false;
    return c->mouse_dragging;
}
bool MouseDoubleClicked(int button) {
    if (button < 0 || button > 2) return false;
    return C()->io.MouseDoubleClicked[button];
}
void SetCursorShape(int cursor) { C()->mouse_cursor = cursor; }

// ---------------- window stack ----------------

void SetPanelPos(GdiPoint pos, int cond, GdiPoint pivot) {
    Ctx* c = C();
    c->next_pos = pos; c->next_pos_cond = cond; c->next_pivot = pivot; c->has_next_pos = true;
}
void SetPanelSize(GdiPoint size, int cond) {
    Ctx* c = C();
    c->next_size = size; c->next_size_cond = cond; c->has_next_size = true;
}
void SetItemWidth(float w) { C()->next_item_width = w; }

bool BeginPanel(const char* name, bool* open, int flags) {
    Ctx* c = C();
    WinState w;
    w.name = name ? name : "";
    w.id = hash_str(w.name.c_str());
    w.flags = flags;
    w.font = c->font_stack.empty() ? c->fonts[0] : c->font_stack.back();
    w.padding = c->style.WindowPadding;
    w.item_spacing = c->style.ItemSpacing;
    w.rounding = c->style.WindowRounding;
    w.bg = style_col(Col_WindowBg);
    w.has_bg = true;
    if (c->wins.empty()) {
        w.is_root = true;
        w.pos = c->has_next_pos ? c->next_pos : GdiPoint(0, 0);
        w.size = c->has_next_size ? c->next_size : c->io.DisplaySize;
        w.cursor = w.padding;
        w.clip_min = w.pos;
        w.clip_max = GdiPoint(w.pos.x + w.size.x, w.pos.y + w.size.y);
        w.scrollbar = false;
        c->dl.out = &c->cmds;
        c->dl.clip_min = w.clip_min;
        c->dl.clip_max = w.clip_max;
        c->dl.clip_stack.clear();
        push_window_state(w);
        WinState* wp = W();
        c->last_bg = wp->bg;
        c->dl.AddRectFilled(wp->pos, GdiPoint(wp->pos.x + wp->size.x, wp->pos.y + wp->size.y), wp->bg);
        return true;
    }
    w.is_popup = false;
    w.auto_size = (flags & Win_AlwaysAutoResize) != 0 || (c->has_next_size && c->next_size.y <= 0);
    GdiPoint pos = c->has_next_pos ? c->next_pos : GdiPoint(60, 60);
    GdiPoint size = c->has_next_size ? c->next_size : GdiPoint(360, 0);
    auto it = c->named.find(w.name);
    if (it != c->named.end() && !c->has_next_pos) pos = it->second.Pos;
    w.pos = pos;
    w.size = size;
    w.rounding = c->style.WindowRounding;
    w.bg = style_col(Col_WindowBg);
    w.border = style_col(Col_Border);
    w.border_size = c->style.WindowBorderSize;
    w.cursor = GdiPoint(w.padding.x, 32.0f + w.padding.y);
    w.clip_min = w.pos;
    w.clip_max = GdiPoint(w.pos.x + w.size.x, w.pos.y + (w.size.y > 0 ? w.size.y : 100000));
    c->dl.out = &c->cmds;
    push_window_state(w);
    WinState* wp = W();
    float title_h = 32.0f;
    c->dl.AddRectFilled(wp->pos, GdiPoint(wp->pos.x + wp->size.x, wp->pos.y + title_h), style_col(Col_TitleBgActive), wp->rounding, Draw_RoundCornersTop);
    c->dl.AddText(wp->font, wp->font->px, GdiPoint(wp->pos.x + 10, wp->pos.y + (title_h - wp->font->px) * 0.5f), style_col(Col_Text), wp->name.c_str());
    GdiPoint a = wp->pos, b = GdiPoint(wp->pos.x + wp->size.x, wp->pos.y + title_h);
    if (item_hover(wp, a, b) && c->io.MouseClicked[0]) {
        c->active_id = hash_str("##winmove");
        c->drag_start = c->io.MousePos - wp->pos;
    }
    if (c->active_id == hash_str("##winmove")) {
        if (c->io.MouseDown[0]) {
            wp->pos = c->io.MousePos - c->drag_start;
            wp->clip_min = wp->pos;
            wp->clip_max = GdiPoint(wp->pos.x + wp->size.x, wp->pos.y + (wp->size.y > 0 ? wp->size.y : 100000));
            c->named[wp->name] = {wp->pos, wp->size};
        } else c->active_id = 0;
    }
    wp->info_pos = wp->pos; wp->info_size = wp->size;
    return true;
}

void EndPanel() {
    Ctx* c = C();
    WinState* w = W();
    if (!w) return;
    if (!w->is_root && w->auto_size) {
        float h = w->content_max_y + w->padding.y;
        if (h < 60) h = 60;
        w->size.y = h;
        w->clip_max.y = w->pos.y + h;
        c->named[w->name] = {w->pos, w->size};
    }
    pop_window_state();
    if (!c->wins.empty()) {
        WinState* p = W();
        c->dl.out = p->is_popup ? &c->deferred : &c->cmds;
        c->dl.clip_min = p->clip_min;
        c->dl.clip_max = p->clip_max;
    }
}

void MovePanel(GdiPoint pos) {
    WinState* w = W();
    if (!w) return;
    w->pos = pos;
    w->clip_min = pos;
    w->clip_max = GdiPoint(pos.x + w->size.x, pos.y + w->size.y);
    if (w->is_popup) C()->popup_pos[w->popup_id] = pos;
    C()->named[w->name] = {pos, w->size};
}

GdiWindowRect* FindPanel(const char* name) {
    Ctx* c = C();
    auto it = c->named.find(name ? name : "");
    if (it == c->named.end()) return nullptr;
    return &it->second;
}

bool BeginGroup(const char* id, GdiPoint size, bool border, int flags) {
    Ctx* c = C();
    WinState* p = W();
    if (!p) return false;
    GdiPoint pos = cursor_screen(p);
    if (size.x <= 0) size.x = std::max(10.0f, (p->size.x - p->padding.x * 2) - p->cursor.x + p->padding.x);
    if (size.y <= 0) size.y = std::max(10.0f, (p->size.y - p->padding.y) - p->cursor.y);
    WinState w;
    w.name = id ? id : "";
    w.id = hash_id(p->id, hash_str(w.name.c_str()));
    w.is_child = true;
    w.in_popup = p->is_popup || p->in_popup;
    w.pos = pos;
    w.size = size;
    w.padding = c->style.WindowPadding;
    w.item_spacing = c->style.ItemSpacing;
    w.rounding = c->style.ChildRounding;
    w.font = p->font;
    w.flags = flags;
    w.scrollbar = !(flags & Win_NoScrollbar);
    w.child_border = border;
    w.cursor = w.padding;
    w.clip_min = GdiPoint(std::max(p->clip_min.x, pos.x), std::max(p->clip_min.y, pos.y));
    w.clip_max = GdiPoint(std::min(p->clip_max.x, pos.x + size.x), std::min(p->clip_max.y, pos.y + size.y));
    w.bg = style_col(Col_ChildBg);
    w.has_bg = false;
    w.border = style_col(Col_Border);
    w.border_size = border ? c->style.ChildBorderSize : 0.0f;
    auto it = c->named.find(std::string("##scroll_") + w.name);
    if (it != c->named.end()) { w.scroll_y = it->second.Pos.x; w.scroll_target_y = it->second.Pos.x; }
    c->dl.out = (p->is_popup || p->in_popup) ? &c->deferred : &c->cmds;
    c->dl.clip_min = w.clip_min;
    c->dl.clip_max = w.clip_max;
    c->dl.clip_stack.clear();
    push_window_state(w);
    WinState* wp = W();
    if (border) c->dl.AddRect(wp->pos, GdiPoint(wp->pos.x + wp->size.x, wp->pos.y + wp->size.y), wp->border, wp->rounding, 0, wp->border_size);
    return true;
}

void EndGroup() {
    Ctx* c = C();
    WinState* w = W();
    if (!w || !w->is_child) return;
    float content_h = w->content_max_y + w->padding.y;
    w->scroll_max = std::max(0.0f, content_h - w->size.y);
    if (w->scroll_max > 0 && w->scrollbar) {
        float sb_w = c->style.ScrollbarSize;
        float track_x = w->pos.x + w->size.x - sb_w;
        float track_y = w->pos.y;
        float track_h = w->size.y;
        float thumb_h = std::max(24.0f, track_h * (w->size.y / std::max(w->size.y, content_h)));
        float thumb_y = track_y + (w->scroll_y / w->scroll_max) * (track_h - thumb_h);
        GdiPoint ta(track_x + 2, track_y + 2), tb(track_x + sb_w - 2, track_y + track_h - 2);
        bool hov = c->mouse_inside && mouse_in_rect(c->io.MousePos, GdiPoint(track_x, track_y), GdiPoint(w->pos.x + w->size.x, track_y + track_h)) && window_interactive(w);
        GdiColor col = hov ? style_col(Col_ScrollbarGrabHovered) : style_col(Col_ScrollbarGrab);
        c->dl.AddRectFilled(GdiPoint(ta.x, thumb_y), GdiPoint(tb.x, thumb_y + thumb_h), col, 4.0f);
        if (hov && c->io.MouseClicked[0]) {
            w->scroll_drag = true;
            w->scroll_drag_off = c->io.MousePos.y - thumb_y;
        }
        if (w->scroll_drag) {
            if (c->io.MouseDown[0]) {
                float range = track_h - thumb_h;
                if (range > 1) {
                    float ny = (c->io.MousePos.y - w->scroll_drag_off - track_y) / range * w->scroll_max;
                    w->scroll_target_y = std::max(0.0f, std::min(w->scroll_max, ny));
                    w->scroll_y = w->scroll_target_y;
                }
            } else w->scroll_drag = false;
        }
    }
    if (w->scroll_max > 0 && c->io.MouseWheel != 0 && c->mouse_inside && window_interactive(w) &&
        mouse_in_rect(c->io.MousePos, w->pos, GdiPoint(w->pos.x + w->size.x, w->pos.y + w->size.y))) {
        w->scroll_target_y = std::max(0.0f, std::min(w->scroll_max, w->scroll_target_y - c->io.MouseWheel * 60.0f));
    }
    if (w->scroll_target_y > w->scroll_max) w->scroll_target_y = w->scroll_max;
    if (w->scroll_target_y < 0) w->scroll_target_y = 0;
    w->scroll_y += (w->scroll_target_y - w->scroll_y) * std::min(1.0f, c->io.DeltaTime * 20.0f);
    if (fabsf(w->scroll_target_y - w->scroll_y) < 0.5f) w->scroll_y = w->scroll_target_y;
    c->named[std::string("##scroll_") + w->name] = {GdiPoint(w->scroll_y, 0), GdiPoint(0, 0)};
    GdiPoint pos = w->pos, size = w->size;
    pop_window_state();
    WinState* p = W();
    if (p) {
        c->dl.out = (p->is_popup || p->in_popup) ? &c->deferred : &c->cmds;
        c->dl.clip_min = p->clip_min;
        c->dl.clip_max = p->clip_max;
        p->cursor.x = pos.x - p->pos.x;
        p->cursor.y = pos.y - p->pos.y + size.y + C()->style.ItemSpacing.y;
        p->same_line = false;
        p->line_ended = false;
        note_content(p, pos, GdiPoint(pos.x + size.x, pos.y + size.y));
    }
}

// ---------------- layout ----------------

void SameRow(float offset_from_start_x, float spacing) {
    WinState* w = W();
    if (!w) return;
    if (offset_from_start_x != 0.0f) {
        w->cursor.x = offset_from_start_x;
    } else if (w->last_item_valid) {
        w->cursor.x = (w->last_item_max.x - w->pos.x) + (spacing >= 0 ? spacing : C()->style.ItemSpacing.x);
    }
    if (w->last_item_valid) w->cursor.y = w->last_item_min.y - w->pos.y + w->scroll_y;
    w->same_line = true;
}
void AddSpace() {
    WinState* w = W();
    if (!w) return;
    w->cursor.y += C()->style.ItemSpacing.y;
}
void Reserve(GdiPoint size) {
    WinState* w = W();
    if (!w) return;
    GdiPoint p = cursor_screen(w);
    register_item(w, 0, p, GdiPoint(p.x + size.x, p.y + size.y), false, false, false, false, false);
    if (w->same_line) { w->cursor.x += size.x + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += size.y + C()->style.ItemSpacing.y;
}
void Divider() {
    WinState* w = W();
    if (!w) return;
    GdiPoint p = cursor_screen(w);
    float width = w->size.x - w->padding.x * 2;
    float y = p.y + C()->style.ItemSpacing.y * 0.5f;
    C()->dl.AddLine(GdiPoint(p.x, y), GdiPoint(p.x + width, y), style_col(Col_Separator), 1.0f);
    w->cursor.x = w->padding.x;
    w->cursor.y += 1.0f + C()->style.ItemSpacing.y * 1.5f;
    w->same_line = false;
    w->line_ended = false;
}
void AlignText() {
    WinState* w = W();
    if (!w) return;
    w->cursor.y += C()->style.FramePadding.y;
}
void SetPos(GdiPoint pos) {
    WinState* w = W();
    if (!w) return;
    w->cursor = GdiPoint(pos.x, pos.y + w->scroll_y);
    w->same_line = false;
    w->line_ended = false;
}
void SetPosX(float x) {
    WinState* w = W();
    if (!w) return;
    w->cursor.x = x;
    w->line_ended = false;
}
void SetScreenPos(GdiPoint pos) {
    WinState* w = W();
    if (!w) return;
    w->cursor = GdiPoint(pos.x - w->pos.x, pos.y - w->pos.y + w->scroll_y);
    w->same_line = false;
    w->line_ended = false;
}
GdiPoint GetScreenPos() {
    WinState* w = W();
    if (!w) return GdiPoint(0, 0);
    return cursor_screen(w);
}
GdiPoint GetPos() {
    WinState* w = W();
    if (!w) return GdiPoint(0, 0);
    return w->cursor;
}
float GetPosY() {
    WinState* w = W();
    return w ? w->cursor.y : 0.0f;
}
GdiPoint GetPanelPos() {
    WinState* w = W();
    return w ? w->pos : GdiPoint(0, 0);
}
float GetPanelWidth() {
    WinState* w = W();
    return w ? w->size.x : 0.0f;
}
float GetPanelHeight() {
    WinState* w = W();
    return w ? w->size.y : 0.0f;
}
GdiPoint GetAvail() {
    WinState* w = W();
    if (!w) return GdiPoint(0, 0);
    float avail_w = w->size.x - w->padding.x * 2;
    if (w->scroll_max > 0 && w->scrollbar) avail_w -= C()->style.ScrollbarSize;
    float avail_h = w->size.y - w->cursor.y;
    return GdiPoint(std::max(0.0f, avail_w), std::max(0.0f, avail_h));
}
void SetScroll(float y) {
    WinState* w = W();
    if (!w) return;
    w->scroll_y = y;
    w->scroll_target_y = y;
}
void PushWrap(float wrap_local_pos_x) {
    WinState* w = W();
    if (!w) return;
    w->wrap_width = wrap_local_pos_x - w->cursor.x;
    w->wrap_set = true;
}
void PopWrap() {
    WinState* w = W();
    if (!w) return;
    w->wrap_set = false;
    w->wrap_width = 0;
}

// ---------------- text ----------------

void PushFont(GdiFont* font) {
    Ctx* c = C();
    c->font_stack.push_back(font ? font : c->fonts[0]);
    if (!c->wins.empty()) W()->font = font ? font : c->fonts[0];
}
void PopFont() {
    Ctx* c = C();
    if (!c->font_stack.empty()) c->font_stack.pop_back();
    if (!c->wins.empty()) W()->font = c->font_stack.empty() ? c->fonts[0] : c->font_stack.back();
}
GdiFont* CurrentFont() {
    WinState* w = W();
    if (w && w->font) return w->font;
    Ctx* c = C();
    return c->font_stack.empty() ? c->fonts[0] : c->font_stack.back();
}
float CurrentFontSize() {
    GdiFont* f = CurrentFont();
    return f ? f->px : 18.0f;
}

GdiPoint MeasureText(const char* text, const char* text_end, bool hide_text_after_double_hash, float wrap_width) {
    GdiFont* f = CurrentFont();
    if (!f || !text) return GdiPoint(0, f ? f->px : 0);
    std::string s = text_end ? std::string(text, text_end) : std::string(text);
    if (hide_text_after_double_hash) {
        size_t p = s.find("##");
        if (p != std::string::npos) s = s.substr(0, p);
    }
    if (wrap_width > 0) return f->CalcTextSizeA(f->px, FLT_MAX, wrap_width, s.c_str());
    return measure_text(f, f->px, s);
}

void Label(const char* text, const char* text_end) {
    WinState* w = W();
    if (!w || !text) return;
    GdiFont* f = CurrentFont();
    std::string s = text_end ? std::string(text, text_end) : std::string(text);
    GdiPoint p = cursor_screen(w);
    float wrap = w->wrap_set ? w->wrap_width : 0.0f;
    GdiPoint sz = wrap > 0 ? f->CalcTextSizeA(f->px, FLT_MAX, wrap, s.c_str()) : measure_text(f, f->px, s);
    GdiColor col = apply_disabled(style_col(Col_Text));
    if (wrap > 0) C()->dl.AddText(f, f->px, p, col, s.c_str(), nullptr, wrap);
    else C()->dl.AddText(f, f->px, p, col, s.c_str());
    register_item(w, 0, p, GdiPoint(p.x + sz.x, p.y + sz.y), false, false, false, false, false);
    if (w->same_line) { w->cursor.x += sz.x + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += sz.y + C()->style.ItemSpacing.y;
}

void LabelFmt(const char* fmt, ...) {
    char buf[4096];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    Label(buf);
}
void LabelWrapped(const char* fmt, ...) {
    char buf[4096];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    WinState* w = W();
    if (!w) return;
    GdiFont* f = CurrentFont();
    float wrap = w->wrap_set ? w->wrap_width : std::max(10.0f, w->size.x - w->padding.x * 2);
    GdiPoint p = cursor_screen(w);
    GdiPoint sz = f->CalcTextSizeA(f->px, FLT_MAX, wrap, buf);
    C()->dl.AddText(f, f->px, p, apply_disabled(style_col(Col_Text)), buf, nullptr, wrap);
    register_item(w, 0, p, GdiPoint(p.x + sz.x, p.y + sz.y), false, false, false, false, false);
    w->cursor.x = w->padding.x;
    w->cursor.y += sz.y + C()->style.ItemSpacing.y;
    w->same_line = false;
    w->line_ended = false;
}
void LabelDisabled(const char* fmt, ...) {
    char buf[4096];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    PushColor(Col_Text, ToColorF(style_col(Col_TextDisabled)));
    Label(buf);
    PopColor();
}

GdiCanvas* Canvas() { return &C()->dl; }

// ---------------- ids / disabled ----------------

void PushId(const char* id) {
    WinState* w = W();
    if (w) w->id_stack.push_back(hash_str(id ? id : ""));
}
void PushId(int id) {
    WinState* w = W();
    if (w) w->id_stack.push_back((uint32_t)id + 0x9e3779b9u);
}
void PopId() {
    WinState* w = W();
    if (w && !w->id_stack.empty()) w->id_stack.pop_back();
}
void BeginDisabled(bool disabled) {
    Ctx* c = C();
    if (disabled) c->disabled_depth++;
}
void EndDisabled() {
    Ctx* c = C();
    if (c->disabled_depth > 0) c->disabled_depth--;
}

// ---------------- item queries ----------------

bool IsHovered(int flags) {
    WinState* w = W();
    if (!w || !w->last_item_valid) return false;
    if (!w->last_item_hovered) return false;
    if (flags & Hover_DelayShort) {
        auto it = C()->hover_start.find(w->last_item_id);
        if (it == C()->hover_start.end()) return false;
        return C()->time - it->second >= 0.4;
    }
    return true;
}
bool IsClicked(int button) {
    WinState* w = W();
    if (!w || !w->last_item_valid) return false;
    if (button == 0) return w->last_item_clicked;
    return false;
}
bool IsActive() {
    WinState* w = W();
    return w && w->last_item_valid && w->last_item_active;
}
bool IsEdited() {
    WinState* w = W();
    return w && w->last_item_valid && w->last_item_edited;
}
bool IsDeactivated() {
    WinState* w = W();
    return w && w->last_item_valid && w->last_item_deactivated;
}
GdiPoint ItemMin() {
    WinState* w = W();
    return w ? w->last_item_min : GdiPoint(0, 0);
}
GdiPoint ItemMax() {
    WinState* w = W();
    return w ? w->last_item_max : GdiPoint(0, 0);
}
void SetDefaultFocus() {}
void FocusNext(int offset) { C()->focus_next = true; }

} // namespace gdi
