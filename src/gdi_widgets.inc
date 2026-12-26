// ---------------- popups / menus / tooltips ----------------

namespace gdi {

static bool begin_popup_window(uint32_t pid, int kind, bool auto_size, GdiPoint fixed_size, GdiPoint pos_override, bool has_pos_override, const char* name = "##popup") {
    Ctx* c = C();
    WinState w;
    w.name = name ? name : "##popup";
    w.id = pid;
    w.is_popup = true;
    w.popup_id = pid;
    w.popup_kind = kind;
    w.is_modal = (kind == 3);
    w.is_tooltip = (kind == 5);
    w.font = c->font_stack.empty() ? c->fonts[0] : c->font_stack.back();
    w.padding = c->style.WindowPadding;
    w.item_spacing = c->style.ItemSpacing;
    w.rounding = c->style.PopupRounding;
    w.bg = style_col(Col_PopupBg);
    w.border = style_col(Col_Border);
    w.border_size = c->style.PopupBorderSize;
    w.auto_size = auto_size;
    GdiPoint pos;
    if (has_pos_override) pos = pos_override;
    else if (c->popup_pos.count(pid)) pos = c->popup_pos[pid];
    else if (c->popup_anchor.count(pid)) pos = c->popup_anchor[pid];
    else pos = c->io.MousePos;
    GdiPoint size = fixed_size;
    if (auto_size) {
        if (c->popup_fixed_w.count(pid)) size.x = c->popup_fixed_w[pid];
        else if (c->popup_size.count(pid)) size.x = c->popup_size[pid].x;
        if (c->popup_size.count(pid)) size.y = c->popup_size[pid].y;
        if (size.x > 0) {
            if (pos.x + size.x > c->io.DisplaySize.x - 4) pos.x = std::max(0.0f, c->io.DisplaySize.x - size.x - 4);
            if (pos.x < 0) pos.x = 0;
        }
        if (size.y > 0) {
            if (pos.y + size.y > c->io.DisplaySize.y - 4) pos.y = std::max(0.0f, c->io.DisplaySize.y - size.y - 4);
            if (pos.y < 0) pos.y = 0;
        }
    }
    w.pos = pos;
    w.size = size;
    w.cursor = w.padding;
    w.clip_min = pos;
    w.clip_max = GdiPoint(pos.x + (size.x > 0 ? size.x : 100000), pos.y + (size.y > 0 ? size.y : 100000));
    c->dl.out = &c->deferred;
    c->dl.clip_min = w.clip_min;
    c->dl.clip_max = w.clip_max;
    c->dl.clip_stack.clear();
    if (kind == 3) {
        c->deferred.push_back(GdiCanvas::Cmd());
        GdiCanvas::Cmd& dim = c->deferred.back();
        dim.type = 0; dim.a = GdiPoint(0, 0); dim.b = c->io.DisplaySize; dim.col = style_col(Col_ModalWindowDimBg);
        dim.clip_min = GdiPoint(0, 0); dim.clip_max = c->io.DisplaySize;
    }
    c->deferred.push_back(GdiCanvas::Cmd());
    int bg_idx = (int)c->deferred.size() - 1;
    c->deferred.push_back(GdiCanvas::Cmd());
    int border_idx = (int)c->deferred.size() - 1;
    c->deferred[bg_idx].type = -1;
    c->deferred[border_idx].type = -1;
    push_window_state(w);
    WinState* wp = W();
    wp->bg_cmd = bg_idx;
    wp->info_pos = pos; wp->info_size = size;
    // store border idx in t_row_bg_cmd temporarily (unused for popups)
    wp->t_row_bg_cmd = border_idx;
    c->named[wp->name] = {pos, size};
    return true;
}

static void end_popup_window() {
    Ctx* c = C();
    WinState* w = W();
    if (!w || !w->is_popup) return;
    uint32_t pid = w->popup_id;
    int kind = w->popup_kind;
    GdiPoint pos = w->pos;
    GdiPoint size = w->size;
    if (w->auto_size) {
        float nw = w->content_max_x + w->padding.x;
        float nh = w->content_max_y + w->padding.y;
        if (c->popup_fixed_w.count(pid)) nw = c->popup_fixed_w[pid];
        else if (w->size.x > 0) nw = std::max(nw, w->size.x);
        if (nw < 40) nw = 40;
        if (nh < 20) nh = 20;
        size = GdiPoint(nw, nh);
        if (pos.x + size.x > c->io.DisplaySize.x - 4) pos.x = std::max(0.0f, c->io.DisplaySize.x - size.x - 4);
        if (pos.y + size.y > c->io.DisplaySize.y - 4) pos.y = std::max(0.0f, c->io.DisplaySize.y - size.y - 4);
        if (pos.x < 0) pos.x = 0;
        if (pos.y < 0) pos.y = 0;
    }
    int bg_idx = w->bg_cmd;
    int border_idx = w->t_row_bg_cmd;
    if (bg_idx >= 0 && bg_idx < (int)c->deferred.size()) {
        GdiCanvas::Cmd& bg = c->deferred[bg_idx];
        bg.type = 0; bg.a = pos; bg.b = GdiPoint(pos.x + size.x, pos.y + size.y);
        bg.col = w->bg; bg.rounding = w->rounding; bg.flags = 0;
        bg.clip_min = GdiPoint(0, 0); bg.clip_max = c->io.DisplaySize;
    }
    if (border_idx >= 0 && border_idx < (int)c->deferred.size()) {
        GdiCanvas::Cmd& bd = c->deferred[border_idx];
        bd.type = 1; bd.a = pos; bd.b = GdiPoint(pos.x + size.x, pos.y + size.y);
        bd.col = w->border; bd.rounding = w->rounding; bd.thickness = w->border_size; bd.flags = 0;
        bd.clip_min = GdiPoint(0, 0); bd.clip_max = c->io.DisplaySize;
    }
    if (kind != 5 && pid) {
        c->popup_pos[pid] = pos;
        c->popup_size[pid] = size;
    }
    if (!w->name.empty() && w->name != "##popup") c->named[w->name] = {pos, size};
    bool closed = false;
    if (kind != 3 && kind != 5) {
        bool outside_click = c->io.MouseClicked[0] && !mouse_in_rect(c->io.MousePos, pos, GdiPoint(pos.x + size.x, pos.y + size.y));
        int open_frame = c->popup_frame.count(pid) ? c->popup_frame[pid] : -10;
        if (c->io.KeysPressed[Key_Escape]) closed = true;
        if (outside_click && c->frame > open_frame) closed = true;
        if (c->close_menus && kind == 2) closed = true;
    }
    pop_window_state();
    WinState* p = W();
    if (p) {
        c->dl.out = p->is_popup ? &c->deferred : &c->cmds;
        c->dl.clip_min = p->clip_min;
        c->dl.clip_max = p->clip_max;
    } else {
        c->dl.out = &c->cmds;
    }
    if (closed && pid) {
        if (kind == 2) close_all_menus();
        else close_popup(pid);
    }
}

void OpenPopup(const char* id) {
    Ctx* c = C();
    WinState* w = W();
    uint32_t pid = widget_id(id);
    c->popup_open[pid] = true;
    c->popup_frame[pid] = c->frame;
    c->popup_pos.erase(pid);
    c->popup_size.erase(pid);
    c->popup_fixed_w.erase(pid);
    GdiPoint anchor = c->io.MousePos;
    if (w && w->last_item_valid && mouse_in_rect(c->io.MousePos, GdiPoint(w->last_item_min.x - 2, w->last_item_min.y - 2), GdiPoint(w->last_item_max.x + 2, w->last_item_max.y + 2))) {
        anchor = GdiPoint(w->last_item_min.x, w->last_item_max.y + 2);
    }
    c->popup_anchor[pid] = anchor;
    if (std::find(c->popup_stack.begin(), c->popup_stack.end(), pid) == c->popup_stack.end()) c->popup_stack.push_back(pid);
    if (c->popup_kind.find(pid) == c->popup_kind.end()) c->popup_kind[pid] = 4;
}

bool BeginPopup(const char* id) {
    Ctx* c = C();
    uint32_t pid = widget_id(id);
    if (!popup_is_open(pid)) return false;
    int kind = c->popup_kind.count(pid) ? c->popup_kind[pid] : 4;
    return begin_popup_window(pid, kind, true, GdiPoint(0, 0), GdiPoint(0, 0), false, id);
}

bool BeginDialog(const char* id, bool* open, int flags) {
    Ctx* c = C();
    uint32_t pid = widget_id(id);
    if (!popup_is_open(pid)) return false;
    GdiPoint size = c->has_next_size ? c->next_size : GdiPoint(400, 300);
    GdiPoint pos;
    if (c->popup_pos.count(pid)) pos = c->popup_pos[pid];
    else {
        GdiPoint vp = c->io.DisplaySize;
        pos = GdiPoint((vp.x - size.x) * 0.5f, (vp.y - size.y) * 0.5f);
        c->popup_pos[pid] = pos;
    }
    c->modal_open = true;
    c->modal_id = pid;
    c->popup_kind[pid] = 3;
    return begin_popup_window(pid, 3, false, size, pos, true, id);
}

void EndPopup() { end_popup_window(); }

void ClosePopup() {
    Ctx* c = C();
    if (!c->popup_stack.empty()) {
        uint32_t pid = c->popup_stack.back();
        close_popup(pid);
    } else if (!c->wins.empty() && W()->is_popup) {
        close_popup(W()->popup_id);
    }
}

bool IsPopupOpen(const char* id) {
    return popup_is_open(widget_id(id));
}

bool BeginTooltip() {
    Ctx* c = C();
    GdiPoint pos(c->io.MousePos.x + 14, c->io.MousePos.y + 20);
    if (pos.x > c->io.DisplaySize.x - 60) pos.x = c->io.MousePos.x - 200;
    if (pos.y > c->io.DisplaySize.y - 40) pos.y = c->io.MousePos.y - 40;
    if (pos.x < 0) pos.x = 0;
    if (pos.y < 0) pos.y = 0;
    return begin_popup_window(0, 5, true, GdiPoint(0, 0), pos, true);
}
void EndTooltip() { end_popup_window(); }
void SetTooltip(const char* fmt, ...) {
    char buf[2048];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    if (BeginTooltip()) { Label(buf); EndTooltip(); }
}

bool BeginMenuBar() {
    WinState* w = W();
    if (!w) return false;
    w->in_menubar = true;
    w->cursor = GdiPoint(w->padding.x, w->padding.y);
    w->same_line = false;
    return true;
}
void EndMenuBar() {
    WinState* w = W();
    if (w) { w->in_menubar = false; w->same_line = false; w->line_ended = false; w->cursor.x = w->padding.x; }
}

static void close_submenus_after(uint32_t parent_pid) {
    Ctx* c = C();
    auto& st = c->popup_stack;
    std::vector<uint32_t> to_close;
    bool found = false;
    for (auto it = st.rbegin(); it != st.rend(); ++it) {
        if (*it == parent_pid) { found = true; break; }
        to_close.push_back(*it);
    }
    if (!found) return;
    for (uint32_t id : to_close) {
        auto k = c->popup_kind.find(id);
        if (k != c->popup_kind.end() && k->second == 2) close_popup(id);
    }
}

bool BeginMenu(const char* label, bool enabled) {
    Ctx* c = C();
    WinState* w = W();
    if (!w) return false;
    GdiFont* f = CurrentFont();
    uint32_t mid = hash_id(w->id, hash_str(label));
    if (w->in_menubar) {
        float tw = measure_text(f, f->px, label).x;
        float h = f->px + c->style.FramePadding.y * 2;
        GdiPoint a = cursor_screen(w);
        GdiPoint b(a.x + tw + c->style.FramePadding.x * 2, a.y + h);
        bool hov = c->mouse_inside && mouse_in_rect(c->io.MousePos, a, b) && mouse_in_clip(w, c->io.MousePos) && enabled && c->disabled_depth == 0;
        bool is_open = popup_is_open(mid);
        if (hov || is_open) c->dl.AddRectFilled(a, b, style_col(Col_HeaderHovered), 4.0f);
        c->dl.AddText(f, f->px, GdiPoint(a.x + c->style.FramePadding.x, a.y + (h - f->px) * 0.5f), apply_disabled(style_col(Col_Text)), label);
        register_item(w, mid, a, b, hov, hov && c->io.MouseClicked[0], false, false, false);
        w->cursor.x += (b.x - a.x) + C()->style.ItemSpacing.x;
        w->same_line = true;
        if (enabled && hov) {
            bool any_menu = false;
            for (auto& kv : c->popup_open) if (kv.second) { auto k = c->popup_kind.find(kv.first); if (k != c->popup_kind.end() && k->second == 2) any_menu = true; }
            if (c->io.MouseClicked[0] || (any_menu && !is_open)) {
                close_all_menus();
                c->popup_open[mid] = true;
                c->popup_frame[mid] = c->frame;
                c->popup_kind[mid] = 2;
                c->popup_anchor[mid] = GdiPoint(a.x, b.y);
                c->popup_pos.erase(mid);
                c->popup_size.erase(mid);
                c->popup_fixed_w.erase(mid);
                c->open_menu_id = mid;
                is_open = true;
            }
        }
        bool pushed = is_open && begin_popup_window(mid, 2, true, GdiPoint(0, 0), GdiPoint(0, 0), false, label);
        c->menu_pushed_stack.push_back(pushed);
        return pushed;
    }
    float width = w->size.x > 0 ? w->size.x - w->padding.x * 2 : 190.0f;
    float h = 30.0f;
    GdiPoint a = cursor_screen(w);
    GdiPoint b(a.x + width, a.y + h);
    bool hov = item_hover(w, a, b) && enabled;
    bool is_open = popup_is_open(mid);
    if (hov || is_open) c->dl.AddRectFilled(a, b, style_col(Col_HeaderHovered), 4.0f);
    c->dl.AddText(f, f->px, GdiPoint(a.x + 10, a.y + (h - f->px) * 0.5f), apply_disabled(style_col(Col_Text)), label);
    float ax = b.x - 14, ay = a.y + h * 0.5f;
    GdiColor acol = apply_disabled(style_col(Col_Text));
    c->dl.AddLine(GdiPoint(ax - 2, ay - 4), GdiPoint(ax + 2, ay), acol, 1.5f);
    c->dl.AddLine(GdiPoint(ax + 2, ay), GdiPoint(ax - 2, ay + 4), acol, 1.5f);
    register_item(w, mid, a, b, hov, hov && c->io.MouseClicked[0], false, false, false);
    w->cursor.x = w->padding.x;
    w->cursor.y += h + C()->style.ItemSpacing.y;
    w->same_line = false;
    if (enabled && hov) {
        auto it = c->hover_start.find(mid);
        if (it == c->hover_start.end()) c->hover_start[mid] = c->time;
        bool hover_open = c->time - c->hover_start[mid] > 0.15;
        if (c->io.MouseClicked[0] || (hover_open && !is_open)) {
            close_submenus_after(w->popup_id);
            c->popup_open[mid] = true;
            c->popup_frame[mid] = c->frame;
            c->popup_kind[mid] = 2;
            c->popup_anchor[mid] = GdiPoint(b.x + 2, a.y - w->padding.y);
            c->popup_pos.erase(mid);
            c->popup_size.erase(mid);
            c->popup_fixed_w.erase(mid);
            is_open = true;
        }
    } else {
        c->hover_start.erase(mid);
    }
    bool pushed = is_open && begin_popup_window(mid, 2, true, GdiPoint(0, 0), GdiPoint(0, 0), false, label);
    c->menu_pushed_stack.push_back(pushed);
    return pushed;
}

void EndMenu() {
    Ctx* c = C();
    bool pushed = false;
    if (!c->menu_pushed_stack.empty()) { pushed = c->menu_pushed_stack.back(); c->menu_pushed_stack.pop_back(); }
    if (pushed) end_popup_window();
}

bool MenuItem(const char* label, const char* shortcut, bool* selected, bool enabled) {
    Ctx* c = C();
    WinState* w = W();
    if (!w) return false;
    GdiFont* f = CurrentFont();
    uint32_t id = widget_id(label);
    if (w->in_menubar) {
        float tw = measure_text(f, f->px, label).x;
        float h = f->px + c->style.FramePadding.y * 2;
        GdiPoint a = cursor_screen(w);
        GdiPoint b(a.x + tw + c->style.FramePadding.x * 2, a.y + h);
        bool hov = c->mouse_inside && mouse_in_rect(c->io.MousePos, a, b) && mouse_in_clip(w, c->io.MousePos) && enabled && c->disabled_depth == 0;
        if (hov) c->dl.AddRectFilled(a, b, style_col(Col_HeaderHovered), 4.0f);
        c->dl.AddText(f, f->px, GdiPoint(a.x + c->style.FramePadding.x, a.y + (h - f->px) * 0.5f), apply_disabled(style_col(Col_Text)), label);
        register_item(w, id, a, b, hov, hov && c->io.MouseClicked[0], false, false, false);
        w->cursor.x += (b.x - a.x) + C()->style.ItemSpacing.x;
        w->same_line = true;
        if (hov && c->io.MouseClicked[0] && enabled) { if (selected) *selected = !*selected; return true; }
        return false;
    }
    float width = w->size.x > 0 ? w->size.x - w->padding.x * 2 : 190.0f;
    float h = 30.0f;
    GdiPoint a = cursor_screen(w);
    GdiPoint b(a.x + width, a.y + h);
    bool hov = item_hover(w, a, b) && enabled;
    if (hov) c->dl.AddRectFilled(a, b, style_col(Col_HeaderHovered), 4.0f);
    GdiColor tcol = enabled ? style_col(Col_Text) : style_col(Col_TextDisabled);
    float tx = a.x + 10;
    if (selected) {
        // check mark
        GdiColor ck = style_col(Col_Text);
        c->dl.AddLine(GdiPoint(a.x + 8, a.y + h * 0.5f), GdiPoint(a.x + 11, a.y + h * 0.5f + 3), ck, 1.8f);
        c->dl.AddLine(GdiPoint(a.x + 11, a.y + h * 0.5f + 3), GdiPoint(a.x + 17, a.y + h * 0.5f - 4), ck, 1.8f);
        tx = a.x + 26;
    }
    c->dl.AddText(f, f->px, GdiPoint(tx, a.y + (h - f->px) * 0.5f), tcol, label);
    if (shortcut && *shortcut) {
        float sw = measure_text(f, f->px, shortcut).x;
        c->dl.AddText(f, f->px, GdiPoint(b.x - sw - 10, a.y + (h - f->px) * 0.5f), style_col(Col_TextDisabled), shortcut);
    }
    register_item(w, id, a, b, hov, hov && c->io.MouseClicked[0], false, false, false);
    w->cursor.x = w->padding.x;
    w->cursor.y += h + C()->style.ItemSpacing.y;
    w->same_line = false;
    w->line_ended = false;
    if (hov && c->io.MouseClicked[0] && enabled) {
        if (selected) *selected = !*selected;
        c->close_menus = true;
        close_all_menus();
        return true;
    }
    return false;
}

bool MenuItem(const char* label, const char* shortcut, bool selected, bool enabled) {
    bool sel = selected;
    bool r = MenuItem(label, shortcut, &sel, enabled);
    return r;
}

// ---------------- basic widgets ----------------

static std::string strip_label(const char* label) {
    if (!label) return "";
    const char* p = strstr(label, "##");
    return p ? std::string(label, p) : std::string(label);
}

bool Button(const char* label, GdiPoint size) {
    Ctx* c = C();
    WinState* w = W();
    if (!w) return false;
    uint32_t id = widget_id(label);
    GdiFont* f = CurrentFont();
    std::string text = strip_label(label);
    float tw = text.empty() ? 0 : measure_text(f, f->px, text).x;
    GdiPoint sz = size;
    if (sz.x <= 0) sz.x = tw + c->style.FramePadding.x * 2;
    if (sz.y <= 0) sz.y = f->px + c->style.FramePadding.y * 2;
    GdiPoint a = cursor_screen(w);
    GdiPoint b(a.x + sz.x, a.y + sz.y);
    bool hov = item_hover(w, a, b);
    bool clicked = hov && c->io.MouseClicked[0];
    bool active = hov && c->io.MouseDown[0];
    GdiColor bg = active ? style_col(Col_ButtonActive) : (hov ? style_col(Col_ButtonHovered) : style_col(Col_Button));
    GdiColor bd = style_col(Col_Border);
    GdiColor tc = style_col(Col_Text);
    if (c->disabled_depth > 0) { bg = with_alpha(bg, c->style.DisabledAlpha); bd = with_alpha(bd, c->style.DisabledAlpha); tc = with_alpha(tc, c->style.DisabledAlpha); }
    c->dl.AddRectFilled(a, b, bg, c->style.FrameRounding);
    if (c->style.FrameBorderSize > 0) c->dl.AddRect(a, b, bd, c->style.FrameRounding, 0, c->style.FrameBorderSize);
    if (!text.empty()) {
        c->dl.AddText(f, f->px, GdiPoint(a.x + (sz.x - tw) * 0.5f, a.y + (sz.y - f->px) * 0.5f), tc, text.c_str());
    }
    register_item(w, id, a, b, hov, clicked, active, false, false);
    if (w->same_line) { w->cursor.x += sz.x + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += sz.y + C()->style.ItemSpacing.y;
    return clicked && c->disabled_depth == 0;
}

bool HitArea(const char* id, GdiPoint size) {
    Ctx* c = C();
    WinState* w = W();
    if (!w) return false;
    uint32_t wid = widget_id(id);
    GdiPoint a = cursor_screen(w);
    GdiPoint b(a.x + size.x, a.y + size.y);
    bool hov = item_hover(w, a, b);
    bool clicked = hov && c->io.MouseClicked[0];
    bool active = hov && c->io.MouseDown[0];
    register_item(w, wid, a, b, hov, clicked, active, false, false);
    if (w->same_line) { w->cursor.x += size.x + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += size.y + C()->style.ItemSpacing.y;
    return clicked;
}

bool ListItem(const char* label, bool selected, int flags, GdiPoint size) {
    Ctx* c = C();
    WinState* w = W();
    if (!w) return false;
    uint32_t id = widget_id(label);
    GdiFont* f = CurrentFont();
    float width = size.x;
    if (width <= 0) {
        if ((flags & Select_SpanAllColumns) && w->table_active) width = w->t_size.x;
        else if (w->size.x > 0) width = w->size.x - w->padding.x * 2;
        else width = 190.0f;
    }
    float height = size.y > 0 ? size.y : f->px + c->style.FramePadding.y * 2;
    GdiPoint a = cursor_screen(w);
    GdiPoint b(a.x + width, a.y + height);
    bool hov = item_hover(w, a, b);
    bool clicked = hov && c->io.MouseClicked[0];
    bool dbl = hov && c->io.MouseDoubleClicked[0];
    if (selected) c->dl.AddRectFilled(a, b, style_col(Col_Header), 4.0f);
    else if (hov) c->dl.AddRectFilled(a, b, style_col(Col_HeaderHovered), 4.0f);
    std::string text = strip_label(label);
    if (!text.empty()) c->dl.AddText(f, f->px, GdiPoint(a.x + 8, a.y + (height - f->px) * 0.5f), apply_disabled(style_col(Col_Text)), text.c_str());
    register_item(w, id, a, b, hov, clicked, false, false, false);
    if (w->same_line) { w->cursor.x += width + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += height + C()->style.ItemSpacing.y;
    bool ret = clicked || ((flags & Select_AllowDoubleClick) && dbl);
    if (ret && c->disabled_depth == 0) {
        if (w->is_popup && w->popup_kind == 1) close_popup(w->popup_id);
        else if (w->is_popup && w->popup_kind == 2) { c->close_menus = true; close_all_menus(); }
        return true;
    }
    return false;
}

bool Checkbox(const char* label, bool* v) {
    Ctx* c = C();
    WinState* w = W();
    if (!w || !v) return false;
    uint32_t id = widget_id(label);
    GdiFont* f = CurrentFont();
    float box = 17.0f;
    float h = std::max(f->px + 5.0f, box + 6.0f);
    float tw = measure_text(f, f->px, label).x;
    GdiPoint a = cursor_screen(w);
    GdiPoint b(a.x + box + 9 + tw + 6, a.y + h);
    bool hov = item_hover(w, a, b);
    bool clicked = hov && c->io.MouseClicked[0];
    if (clicked && c->disabled_depth == 0) *v = !*v;
    GdiPoint ba(a.x, a.y + (h - box) * 0.5f), bb(ba.x + box, ba.y + box);
    GdiColor bg = *v ? style_col(Col_CheckMark) : (hov ? style_col(Col_ButtonHovered) : style_col(Col_FrameBg));
    GdiColor bd = *v ? style_col(Col_CheckMark) : style_col(Col_Border);
    if (c->disabled_depth > 0) { bg = with_alpha(bg, c->style.DisabledAlpha); bd = with_alpha(bd, c->style.DisabledAlpha); }
    c->dl.AddRectFilled(ba, bb, bg, 4.0f);
    c->dl.AddRect(ba, bb, bd, 4.0f, 0, 1.0f);
    if (*v) {
        GdiColor ck = style_col(Col_Text);
        c->dl.AddLine(GdiPoint(ba.x + box * 0.22f, ba.y + box * 0.52f), GdiPoint(ba.x + box * 0.43f, ba.y + box * 0.72f), ck, 2.0f);
        c->dl.AddLine(GdiPoint(ba.x + box * 0.43f, ba.y + box * 0.72f), GdiPoint(ba.x + box * 0.78f, ba.y + box * 0.30f), ck, 2.0f);
    }
    c->dl.AddText(f, f->px, GdiPoint(bb.x + 9, a.y + (h - f->px) * 0.5f), apply_disabled(style_col(Col_Text)), label);
    register_item(w, id, a, b, hov, clicked, false, false, false);
    if (w->same_line) { w->cursor.x += (b.x - a.x) + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += h + C()->style.ItemSpacing.y;
    return clicked && c->disabled_depth == 0;
}

bool Radio(const char* label, bool active) {
    Ctx* c = C();
    WinState* w = W();
    if (!w) return false;
    uint32_t id = widget_id(label);
    GdiFont* f = CurrentFont();
    float box = 17.0f;
    float h = std::max(f->px + 5.0f, box + 6.0f);
    float tw = measure_text(f, f->px, label).x;
    GdiPoint a = cursor_screen(w);
    GdiPoint b(a.x + box + 9 + tw + 6, a.y + h);
    bool hov = item_hover(w, a, b);
    bool clicked = hov && c->io.MouseClicked[0];
    GdiPoint cc(a.x + box * 0.5f, a.y + h * 0.5f);
    float r = box * 0.5f;
    c->dl.AddCircleFilled(cc, r, active ? style_col(Col_CheckMark) : (hov ? style_col(Col_ButtonHovered) : style_col(Col_FrameBg)), 20);
    c->dl.AddCircle(cc, r, active ? style_col(Col_CheckMark) : style_col(Col_Border), 20, 1.0f);
    if (active) c->dl.AddCircleFilled(cc, r * 0.42f, style_col(Col_Text), 16);
    c->dl.AddText(f, f->px, GdiPoint(a.x + box + 9, a.y + (h - f->px) * 0.5f), apply_disabled(style_col(Col_Text)), label);
    register_item(w, id, a, b, hov, clicked, false, false, false);
    if (w->same_line) { w->cursor.x += (b.x - a.x) + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += h + C()->style.ItemSpacing.y;
    return clicked && c->disabled_depth == 0;
}

void DrawImage(GdiImage tex, GdiPoint size, GdiPoint uv0, GdiPoint uv1) {
    WinState* w = W();
    if (!w) return;
    GdiPoint a = cursor_screen(w);
    if (tex) C()->dl.AddImage(tex, a, GdiPoint(a.x + size.x, a.y + size.y), uv0, uv1);
    register_item(w, 0, a, GdiPoint(a.x + size.x, a.y + size.y), false, false, false, false, false);
    if (w->same_line) { w->cursor.x += size.x + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += size.y + C()->style.ItemSpacing.y;
}

// ---------------- combo ----------------

bool BeginCombo(const char* label, const char* preview_value, int flags) {
    Ctx* c = C();
    WinState* w = W();
    if (!w) return false;
    uint32_t id = widget_id(label);
    uint32_t pid = hash_id(id, 0xC0AB0u);
    GdiFont* f = CurrentFont();
    float width = c->next_item_width > 0 ? c->next_item_width : 200.0f;
    c->next_item_width = 0;
    float height = f->px + c->style.FramePadding.y * 2;
    GdiPoint a = cursor_screen(w);
    GdiPoint b(a.x + width, a.y + height);
    bool hov = item_hover(w, a, b);
    bool clicked = hov && c->io.MouseClicked[0];
    bool is_open = popup_is_open(pid);
    GdiColor bg = (hov || is_open) ? style_col(Col_FrameBgHovered) : style_col(Col_FrameBg);
    if (c->disabled_depth > 0) bg = with_alpha(bg, c->style.DisabledAlpha);
    c->dl.AddRectFilled(a, b, bg, c->style.FrameRounding);
    if (c->style.FrameBorderSize > 0) c->dl.AddRect(a, b, style_col(Col_Border), c->style.FrameRounding, 0, c->style.FrameBorderSize);
    std::string prev = preview_value ? preview_value : "";
    float max_tw = width - 34;
    if (measure_text(f, f->px, prev).x > max_tw) {
        // simple ellipsize
        while (prev.size() > 1 && measure_text(f, f->px, prev + "...").x > max_tw) prev.pop_back();
        prev += "...";
    }
    c->dl.AddText(f, f->px, GdiPoint(a.x + 8, a.y + (height - f->px) * 0.5f), apply_disabled(style_col(Col_Text)), prev.c_str());
    // chevron
    float cx = b.x - 14, cy = a.y + height * 0.5f;
    GdiColor acol = apply_disabled(style_col(Col_Text));
    c->dl.AddLine(GdiPoint(cx - 4, cy - 2), GdiPoint(cx, cy + 2), acol, 1.5f);
    c->dl.AddLine(GdiPoint(cx, cy + 2), GdiPoint(cx + 4, cy - 2), acol, 1.5f);
    register_item(w, id, a, b, hov, clicked, false, false, false);
    if (w->same_line) { w->cursor.x += width + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += height + C()->style.ItemSpacing.y;
    if (clicked && c->disabled_depth == 0) {
        if (is_open) close_popup(pid);
        else {
            c->popup_open[pid] = true;
            c->popup_frame[pid] = c->frame;
            c->popup_kind[pid] = 1;
            c->popup_anchor[pid] = GdiPoint(a.x, b.y + 2);
            c->popup_pos.erase(pid);
            c->popup_size.erase(pid);
            c->popup_fixed_w[pid] = width;
            if (std::find(c->popup_stack.begin(), c->popup_stack.end(), pid) == c->popup_stack.end()) c->popup_stack.push_back(pid);
            is_open = true;
        }
    }
    if (is_open) {
        GdiPoint saved_pad = c->style.WindowPadding;
        GdiPoint saved_sp = c->style.ItemSpacing;
        c->style.WindowPadding = GdiPoint(4, 4);
        c->style.ItemSpacing = GdiPoint(0, 2);
        bool ok = begin_popup_window(pid, 1, true, GdiPoint(0, 0), GdiPoint(0, 0), false, label);
        c->style.WindowPadding = saved_pad;
        c->style.ItemSpacing = saved_sp;
        return ok;
    }
    return false;
}
void EndCombo() { end_popup_window(); }

} // namespace gdi
