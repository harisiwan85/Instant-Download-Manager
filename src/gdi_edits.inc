// ---------------- text editing ----------------

namespace gdi {

static int utf8_prev(const std::string& s, int i) {
    if (i <= 0) return 0;
    i--;
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
    return i;
}
static int utf8_next(const std::string& s, int i) {
    if (i >= (int)s.size()) return (int)s.size();
    i++;
    while (i < (int)s.size() && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
    return i;
}
static std::string clip_get() {
    std::string out;
    if (OpenClipboard(nullptr)) {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        if (h) {
            wchar_t* p = (wchar_t*)GlobalLock(h);
            if (p) { out = wide_to_utf8(p); GlobalUnlock(h); }
        }
        CloseClipboard();
    }
    return out;
}
static void clip_set(const std::string& s) {
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    std::wstring w = utf8_to_wide(s);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
    if (mem) {
        wchar_t* p = (wchar_t*)GlobalLock(mem);
        memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(mem);
        SetClipboardData(CF_UNICODETEXT, mem);
    }
    CloseClipboard();
}
static void edit_insert(EditState& ed, const std::string& s) {
    int x = std::min(ed.sel_start, ed.sel_end), y = std::max(ed.sel_start, ed.sel_end);
    ed.text.erase(x, y - x);
    ed.text.insert(x, s);
    ed.cursor = x + (int)s.size();
    ed.sel_start = ed.sel_end = ed.cursor;
}
static std::string password_display(const std::string& s) {
    std::string out;
    for (int i = 0; i < (int)s.size(); i = utf8_next(s, i)) out += "*";
    return out;
}

static bool InputTextEx(const char* label, const char* hint, std::string* str, GdiPoint size, int flags, bool multiline, bool is_int, bool is_double, int* iv, double* dv, const char* fmt) {
    Ctx* c = C();
    WinState* w = W();
    if (!w) return false;
    uint32_t id = widget_id(label);
    GdiFont* f = CurrentFont();
    float fs = f->px;
    float pad_x = c->style.FramePadding.x;
    float pad_y = c->style.FramePadding.y;
    GdiPoint a = cursor_screen(w);
    float width = c->next_item_width > 0 ? c->next_item_width : std::max(80.0f, w->size.x - w->padding.x * 2);
    float height = multiline ? (size.y > 0 ? size.y : 100.0f) : (size.y > 0 ? size.y : fs + pad_y * 2);
    c->next_item_width = 0;
    GdiPoint b(a.x + width, a.y + height);
    bool disabled = c->disabled_depth > 0;
    bool readonly = (flags & Input_ReadOnly) != 0 || disabled;
    bool password = (flags & Input_Password) != 0;
    EditState& ed = c->edits[id];
    if (ed.id != id) { ed = EditState(); ed.id = id; }
    ed.multiline = multiline; ed.password = password; ed.readonly = readonly;
    ed.is_int = is_int; ed.is_double = is_double; ed.int_ptr = iv; ed.double_ptr = dv;
    if (fmt) ed.fmt = fmt;
    std::string cur;
    if (is_int && iv) { char buf[64]; snprintf(buf, sizeof(buf), "%d", *iv); cur = buf; }
    else if (is_double && dv) { char buf[64]; snprintf(buf, sizeof(buf), ed.fmt.empty() ? "%.2f" : ed.fmt.c_str(), *dv); cur = buf; }
    else if (str) cur = *str;
    bool hov = item_hover(w, a, b) && !disabled;
    bool clicked = hov && c->io.MouseClicked[0];
    bool changed = false;
    bool enter_pressed = false;
    bool deactivated = false;
    auto parse_num = [&](const std::string& t) {
        if (is_int && iv) { *iv = atoi(t.c_str()); }
        else if (is_double && dv) { *dv = atof(t.c_str()); }
    };
    auto deactivate = [&](bool revert) {
        if (!ed.active) return;
        if (revert) {
            ed.text = ed.orig;
            parse_num(ed.text);
            if (str) *str = ed.text;
        } else {
            if ((is_int || is_double) && ed.text.empty()) ed.text = ed.orig;
            parse_num(ed.text);
            if (str) *str = ed.text;
        }
        ed.active = false;
        ed.deactivated = true;
        deactivated = true;
        if (c->edit_active_id == id) c->edit_active_id = 0;
    };
    auto activate = [&]() {
        if (c->edit_active_id && c->edit_active_id != id) {
            auto it = c->edits.find(c->edit_active_id);
            if (it != c->edits.end()) { it->second.active = false; it->second.deactivated = true; }
        }
        ed.active = true;
        ed.orig = cur;
        ed.text = cur;
        ed.cursor = (int)ed.text.size();
        ed.sel_start = 0; ed.sel_end = ed.cursor;
        ed.blink = c->time;
        ed.scroll_x = 0; ed.scroll_y = 0;
        c->edit_active_id = id;
    };
    if (c->focus_next && !disabled) {
        c->focus_next = false;
        activate();
    }
    if (clicked && !ed.active && !readonly) {
        activate();
        if (!multiline) {
            float tx = a.x + pad_x;
            int best = 0; float bestd = 1e9f;
            for (int i = 0; i <= (int)ed.text.size();) {
                float x = tx + measure_text(f, fs, ed.text.substr(0, i)).x;
                float d = fabsf(c->io.MousePos.x - x);
                if (d < bestd) { bestd = d; best = i; }
                if (i == (int)ed.text.size()) break;
                i = utf8_next(ed.text, i);
            }
            ed.cursor = best;
            ed.sel_start = ed.sel_end = best;
        } else {
            float line_h = fs + 2;
            int line = (int)((c->io.MousePos.y - (a.y + pad_y) + ed.scroll_y) / line_h);
            if (line < 0) line = 0;
            int li = 0, pos = 0;
            while (pos < (int)ed.text.size() && li < line) {
                if (ed.text[pos] == '\n') li++;
                pos++;
            }
            int line_end = (int)ed.text.find('\n', pos);
            if (line_end < 0) line_end = (int)ed.text.size();
            int best = pos; float bestd = 1e9f;
            for (int i = pos; i <= line_end;) {
                float x = a.x + pad_x + measure_text(f, fs, ed.text.substr(pos, i - pos)).x;
                float d = fabsf(c->io.MousePos.x - x);
                if (d < bestd) { bestd = d; best = i; }
                if (i == line_end) break;
                i = utf8_next(ed.text, i);
            }
            ed.cursor = best;
            ed.sel_start = ed.sel_end = best;
        }
    }
    if (ed.active && !disabled) {
        if (!c->chars.empty()) {
            std::string ins;
            for (wchar_t ch : c->chars) {
                if (ch < 32) continue;
                if (is_int || is_double) {
                    if (ch >= '0' && ch <= '9') ins.push_back((char)ch);
                    else if ((ch == '-' || ch == '+') && ed.cursor == 0) ins.push_back((char)ch);
                    else if (ch == '.' && is_double && ed.text.find('.') == std::string::npos) ins.push_back('.');
                } else ins += wide_to_utf8(std::wstring(1, ch));
            }
            c->chars.clear();
            if (!ins.empty() && !readonly) { edit_insert(ed, ins); changed = true; }
        }
        if (KeyPressed(Key_Backspace)) {
            if (ed.sel_start != ed.sel_end) { int x = std::min(ed.sel_start, ed.sel_end), y = std::max(ed.sel_start, ed.sel_end); ed.text.erase(x, y - x); ed.cursor = x; ed.sel_start = ed.sel_end = x; changed = true; }
            else if (ed.cursor > 0) { int p = utf8_prev(ed.text, ed.cursor); ed.text.erase(p, ed.cursor - p); ed.cursor = p; ed.sel_start = ed.sel_end = p; changed = true; }
            ed.blink = c->time;
        }
        if (KeyPressed(Key_Delete)) {
            if (ed.sel_start != ed.sel_end) { int x = std::min(ed.sel_start, ed.sel_end), y = std::max(ed.sel_start, ed.sel_end); ed.text.erase(x, y - x); ed.cursor = x; ed.sel_start = ed.sel_end = x; changed = true; }
            else if (ed.cursor < (int)ed.text.size()) { int n = utf8_next(ed.text, ed.cursor); ed.text.erase(ed.cursor, n - ed.cursor); ed.sel_start = ed.sel_end = ed.cursor; changed = true; }
            ed.blink = c->time;
        }
        if (KeyPressed(Key_LeftArrow)) {
            if (ed.sel_start != ed.sel_end && !c->io.KeyShift) ed.cursor = std::min(ed.sel_start, ed.sel_end);
            else ed.cursor = utf8_prev(ed.text, ed.cursor);
            if (c->io.KeyShift) ed.sel_end = ed.cursor; else ed.sel_start = ed.sel_end = ed.cursor;
            ed.blink = c->time;
        }
        if (KeyPressed(Key_RightArrow)) {
            if (ed.sel_start != ed.sel_end && !c->io.KeyShift) ed.cursor = std::max(ed.sel_start, ed.sel_end);
            else ed.cursor = utf8_next(ed.text, ed.cursor);
            if (c->io.KeyShift) ed.sel_end = ed.cursor; else ed.sel_start = ed.sel_end = ed.cursor;
            ed.blink = c->time;
        }
        if (KeyPressed(Key_Home)) {
            if (multiline) { int p = ed.text.rfind('\n', ed.cursor > 0 ? ed.cursor - 1 : 0); ed.cursor = p == std::string::npos ? 0 : p + 1; }
            else ed.cursor = 0;
            if (c->io.KeyShift) ed.sel_end = ed.cursor; else ed.sel_start = ed.sel_end = ed.cursor;
            ed.blink = c->time;
        }
        if (KeyPressed(Key_End)) {
            if (multiline) { int p = ed.text.find('\n', ed.cursor); ed.cursor = p == std::string::npos ? (int)ed.text.size() : p; }
            else ed.cursor = (int)ed.text.size();
            if (c->io.KeyShift) ed.sel_end = ed.cursor; else ed.sel_start = ed.sel_end = ed.cursor;
            ed.blink = c->time;
        }
        if (KeyPressed(Key_UpArrow) || KeyPressed(Key_DownArrow)) {
            int dir = KeyPressed(Key_UpArrow) ? -1 : 1;
            if (multiline) {
                int line_start = ed.cursor;
                while (line_start > 0 && ed.text[line_start - 1] != '\n') line_start--;
                int col = ed.cursor - line_start;
                int target_start = line_start;
                if (dir < 0) {
                    if (line_start > 0) { target_start = line_start - 1; while (target_start > 0 && ed.text[target_start - 1] != '\n') target_start--; }
                } else {
                    int line_end = ed.text.find('\n', ed.cursor);
                    if (line_end != std::string::npos) target_start = line_end + 1;
                }
                int target_end = ed.text.find('\n', target_start);
                if (target_end == std::string::npos) target_end = (int)ed.text.size();
                int nc = target_start + std::min(col, target_end - target_start);
                ed.cursor = nc;
                ed.sel_start = ed.sel_end = nc;
            } else if (is_int || is_double) {
                if (is_int && iv) *iv += dir;
                else if (is_double && dv) *dv += dir * 1.0;
                char buf[64];
                if (is_int) snprintf(buf, sizeof(buf), "%d", *iv);
                else snprintf(buf, sizeof(buf), ed.fmt.empty() ? "%.2f" : ed.fmt.c_str(), *dv);
                ed.text = buf;
                ed.cursor = (int)ed.text.size();
                ed.sel_start = ed.sel_end = ed.cursor;
                changed = true;
            }
            ed.blink = c->time;
        }
        if (c->io.KeyCtrl && KeyPressed(Key_A)) { ed.sel_start = 0; ed.sel_end = (int)ed.text.size(); ed.cursor = ed.sel_end; }
        if (c->io.KeyCtrl && KeyPressed(Key_C)) { if (ed.sel_start != ed.sel_end) clip_set(ed.text.substr(std::min(ed.sel_start, ed.sel_end), abs(ed.sel_end - ed.sel_start))); }
        if (c->io.KeyCtrl && KeyPressed(Key_X)) {
            if (ed.sel_start != ed.sel_end && !readonly) {
                int x = std::min(ed.sel_start, ed.sel_end), y = std::max(ed.sel_start, ed.sel_end);
                clip_set(ed.text.substr(x, y - x));
                ed.text.erase(x, y - x); ed.cursor = x; ed.sel_start = ed.sel_end = x; changed = true;
            }
        }
        if (c->io.KeyCtrl && KeyPressed(Key_V)) {
            std::string cl = clip_get();
            if (!cl.empty() && !readonly) {
                if (!multiline) { cl.erase(std::remove(cl.begin(), cl.end(), '\n'), cl.end()); cl.erase(std::remove(cl.begin(), cl.end(), '\r'), cl.end()); }
                if (is_int || is_double) {
                    std::string f2;
                    for (char ch : cl) if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '.' || ch == '+') f2.push_back(ch);
                    cl = f2;
                }
                if (!cl.empty()) { edit_insert(ed, cl); changed = true; }
            }
        }
        if (KeyPressed(Key_Enter)) {
            if (multiline) { edit_insert(ed, "\n"); changed = true; }
            else { enter_pressed = true; deactivate(false); }
        }
        if (KeyPressed(Key_Escape)) deactivate(true);
        if (KeyPressed(Key_Tab)) deactivate(false);
        if (c->io.MouseClicked[0] && !mouse_in_rect(c->io.MousePos, a, b)) deactivate(false);
        if (changed) {
            if (is_int || is_double) parse_num(ed.text);
            else if (str) *str = ed.text;
        }
    }
    // draw
    GdiColor bg = disabled ? style_col(Col_FrameBg) : style_col(Col_FrameBg);
    if (c->disabled_depth > 0) bg = with_alpha(bg, c->style.DisabledAlpha);
    c->dl.AddRectFilled(a, b, bg, c->style.FrameRounding);
    GdiColor bd = ed.active ? style_col(Col_SliderGrab) : style_col(Col_Border);
    if (c->disabled_depth > 0) bd = with_alpha(bd, c->style.DisabledAlpha);
    if (c->style.FrameBorderSize > 0) c->dl.AddRect(a, b, bd, c->style.FrameRounding, 0, c->style.FrameBorderSize);
    std::string disp = ed.active ? ed.text : cur;
    if (password) disp = password_display(disp);
    GdiColor tcol = apply_disabled(style_col(Col_Text));
    if (!multiline) {
        float inner_x0 = a.x + pad_x;
        float inner_w = width - pad_x * 2;
        float text_y = a.y + (height - fs) * 0.5f;
        float cursor_px = 0;
        if (ed.active) {
            std::string before = ed.text.substr(0, ed.cursor);
            if (password) before = password_display(before);
            cursor_px = measure_text(f, fs, before).x;
            if (cursor_px - ed.scroll_x > inner_w) ed.scroll_x = (int)(cursor_px - inner_w);
            if (cursor_px - ed.scroll_x < 0) ed.scroll_x = (int)cursor_px;
            if (ed.scroll_x < 0) ed.scroll_x = 0;
        }
        GdiColorF clip(inner_x0, a.y, inner_x0 + inner_w, b.y);
        if (ed.active && ed.sel_start != ed.sel_end) {
            int x = std::min(ed.sel_start, ed.sel_end), y = std::max(ed.sel_start, ed.sel_end);
            std::string s1 = ed.text.substr(0, x), s2 = ed.text.substr(0, y);
            if (password) { s1 = password_display(s1); s2 = password_display(s2); }
            float sx0 = inner_x0 - ed.scroll_x + measure_text(f, fs, s1).x;
            float sx1 = inner_x0 - ed.scroll_x + measure_text(f, fs, s2).x;
            c->dl.AddRectFilled(GdiPoint(sx0, text_y), GdiPoint(sx1, text_y + fs), style_col(Col_TextSelectedBg));
        }
        if (!disp.empty()) c->dl.AddText(f, fs, GdiPoint(inner_x0 - ed.scroll_x, text_y), tcol, disp.c_str(), nullptr, 0.0f, &clip);
        else if (hint && *hint) c->dl.AddText(f, fs, GdiPoint(inner_x0, text_y), style_col(Col_TextDisabled), hint);
        if (ed.active && fmodf((float)(c->time - ed.blink), 1.0f) < 0.6f) {
            float cx = inner_x0 - ed.scroll_x + cursor_px;
            c->dl.AddLine(GdiPoint(cx, text_y), GdiPoint(cx, text_y + fs), style_col(Col_Text), 1.0f);
        }
    } else {
        float inner_x0 = a.x + pad_x;
        float inner_y0 = a.y + pad_y;
        float inner_w = width - pad_x * 2;
        float inner_h = height - pad_y * 2;
        float line_h = fs + 2;
        std::vector<std::string> lines;
        {
            size_t start = 0;
            while (true) {
                size_t p = ed.text.find('\n', start);
                if (p == std::string::npos) { lines.push_back(ed.text.substr(start)); break; }
                lines.push_back(ed.text.substr(start, p - start));
                start = p + 1;
            }
        }
        int cur_line = 0, cur_col = 0;
        if (ed.active) {
            int pos = 0;
            for (int i = 0; i < (int)lines.size(); i++) {
                int len = (int)lines[i].size();
                if (ed.cursor <= pos + len) { cur_line = i; cur_col = ed.cursor - pos; break; }
                pos += len + 1;
                cur_line = i;
            }
            float cy = cur_line * line_h;
            if (cy - ed.scroll_y > inner_h - line_h) ed.scroll_y = (int)(cy - inner_h + line_h);
            if (cy - ed.scroll_y < 0) ed.scroll_y = (int)cy;
            if (ed.scroll_y < 0) ed.scroll_y = 0;
        }
        GdiColorF clip(inner_x0, inner_y0, inner_x0 + inner_w, inner_y0 + inner_h);
        for (int i = 0; i < (int)lines.size(); i++) {
            float ly = inner_y0 + i * line_h - ed.scroll_y;
            if (ly + line_h < inner_y0 || ly > inner_y0 + inner_h) continue;
            if (!lines[i].empty()) c->dl.AddText(f, fs, GdiPoint(inner_x0, ly), tcol, lines[i].c_str(), nullptr, 0.0f, &clip);
        }
        if (ed.active) {
            float ly = inner_y0 + cur_line * line_h - ed.scroll_y;
            float cx = inner_x0 + measure_text(f, fs, lines[cur_line].substr(0, cur_col)).x;
            if (fmodf((float)(c->time - ed.blink), 1.0f) < 0.6f) c->dl.AddLine(GdiPoint(cx, ly), GdiPoint(cx, ly + fs), style_col(Col_Text), 1.0f);
        }
        if (disp.empty() && hint && *hint) c->dl.AddText(f, fs, GdiPoint(inner_x0, inner_y0), style_col(Col_TextDisabled), hint);
    }
    register_item(w, id, a, b, hov, clicked, ed.active, changed, deactivated);
    if (w->same_line) { w->cursor.x += width + C()->style.ItemSpacing.x; w->same_line = false; w->line_ended = true; }
    else { w->cursor.x = w->padding.x; w->line_ended = false; }
    w->cursor.y += height + C()->style.ItemSpacing.y;
    if (c->edit_active_id) c->io.WantTextInput = true;
    return changed || (enter_pressed && (flags & Input_EnterReturnsTrue));
}

bool Edit(const char* label, std::string* str, int flags) {
    return InputTextEx(label, nullptr, str, GdiPoint(0, 0), flags, false, false, false, nullptr, nullptr, nullptr);
}
bool EditHint(const char* label, const char* hint, std::string* str, int flags) {
    return InputTextEx(label, hint, str, GdiPoint(0, 0), flags, false, false, false, nullptr, nullptr, nullptr);
}
bool EditMultiline(const char* label, std::string* str, GdiPoint size, int flags) {
    return InputTextEx(label, nullptr, str, size, flags, true, false, false, nullptr, nullptr, nullptr);
}
bool EditInt(const char* label, int* v, int step, int step_fast) {
    return InputTextEx(label, nullptr, nullptr, GdiPoint(0, 0), 0, false, true, false, v, nullptr, "%d");
}
bool EditDouble(const char* label, double* v, double step, double step_fast, const char* format) {
    return InputTextEx(label, nullptr, nullptr, GdiPoint(0, 0), 0, false, false, true, nullptr, v, format);
}

// ---------------- tables ----------------

static void table_finalize_row(WinState* w) {
    Ctx* c = C();
    if (!w->table_active) return;
    if (w->t_row_bg_cmd >= 0 && c->dl.out && w->t_row_bg_cmd < (int)c->dl.out->size()) {
        GdiCanvas::Cmd& bg = (*c->dl.out)[w->t_row_bg_cmd];
        float ry = w->t_row_y - w->t_scroll_y;
        float rh = w->t_row_h > 0 ? w->t_row_h : (w->font ? w->font->px + 8 : 26);
        bg.type = 0;
        bg.a = GdiPoint(w->t_pos.x, ry);
        bg.b = GdiPoint(w->t_pos.x + w->t_size.x, ry + rh);
        bg.col = (w->t_row_index & 1) ? style_col(Col_TableRowBgAlt) : style_col(Col_TableRowBg);
        bg.rounding = 0;
        bg.clip_min = w->clip_min; bg.clip_max = w->clip_max;
        if ((w->t_flags & Table_RowBg) && ((bg.col >> 24) & 0xFF) > 0) {
            // keep
        } else {
            bg.type = -1;
        }
        if ((w->t_flags & (Table_Borders | Table_BordersInnerH)) && w->t_row_index > 0) {
            c->dl.AddLine(GdiPoint(w->t_pos.x, ry), GdiPoint(w->t_pos.x + w->t_size.x, ry), style_col(Col_TableBorderLight), 1.0f);
        }
        if (w->t_flags & Table_Borders) {
            for (int i = 1; i < w->t_cols; i++) {
                float x = w->t_col_x[i];
                c->dl.AddLine(GdiPoint(x, ry), GdiPoint(x, ry + rh), style_col(Col_TableBorderLight), 1.0f);
            }
        }
    }
    w->t_row_bg_cmd = -1;
}

bool BeginTable(const char* id, int columns, int flags, GdiPoint outer_size) {
    Ctx* c = C();
    WinState* w = W();
    if (!w || w->table_active) return false;
    w->table_active = true;
    w->t_cols = std::min(columns, 16);
    w->t_flags = flags;
    GdiPoint pos = cursor_screen(w);
    float width = outer_size.x > 0 ? outer_size.x : std::max(50.0f, w->size.x - w->padding.x * 2);
    w->t_pos = pos;
    w->t_size = GdiPoint(width, outer_size.y);
    w->t_header_h = 0;
    w->t_row_y = pos.y;
    w->t_row_h = 0;
    w->t_row_index = 0;
    w->t_cur_col = -1;
    w->t_scroll_y = 0;
    w->t_scroll_max = 0;
    w->t_start_y = pos.y;
    w->t_in_header = false;
    w->t_row_bg_cmd = -1;
    for (int i = 0; i < 16; i++) { w->t_col_w[i] = 0; w->t_col_flags[i] = 0; w->t_col_label[i].clear(); w->t_col_x[i] = pos.x; }
    auto it = c->named.find(std::string("##tscroll_") + (id ? id : ""));
    if (it != c->named.end()) w->t_scroll_y = it->second.Pos.x;
    return true;
}

void TableColumn(const char* label, int flags, float init_width_or_weight) {
    WinState* w = W();
    if (!w || !w->table_active) return;
    static int idx = 0;
    // find next unset column
    int col = 0;
    for (int i = 0; i < w->t_cols; i++) { if (w->t_col_flags[i] == 0 && w->t_col_label[i].empty() && w->t_col_w[i] == 0) { col = i; break; } col = i + 1; }
    if (col >= w->t_cols) col = w->t_cols - 1;
    w->t_col_label[col] = label ? label : "";
    w->t_col_flags[col] = flags ? flags : ColFlag_WidthStretch;
    w->t_col_w[col] = init_width_or_weight;
    (void)idx;
}

static void table_layout_columns(WinState* w) {
    float fixed_sum = 0; int stretch_count = 0;
    for (int i = 0; i < w->t_cols; i++) {
        if (w->t_col_flags[i] & ColFlag_WidthFixed) fixed_sum += w->t_col_w[i];
        else stretch_count++;
    }
    float remain = std::max(0.0f, w->t_size.x - fixed_sum);
    float stretch_w = stretch_count > 0 ? remain / stretch_count : 0;
    float x = w->t_pos.x;
    for (int i = 0; i < w->t_cols; i++) {
        w->t_col_x[i] = x;
        float cw = (w->t_col_flags[i] & ColFlag_WidthFixed) ? w->t_col_w[i] : stretch_w;
        if (cw <= 0) cw = 80;
        w->t_col_w[i] = cw;
        x += cw;
    }
}

void TableHeader() {
    Ctx* c = C();
    WinState* w = W();
    if (!w || !w->table_active) return;
    table_layout_columns(w);
    GdiFont* f = w->font ? w->font : CurrentFont();
    float hh = f->px + c->style.CellPadding.y * 2;
    w->t_header_h = hh;
    c->dl.AddRectFilled(w->t_pos, GdiPoint(w->t_pos.x + w->t_size.x, w->t_pos.y + hh), style_col(Col_TableHeaderBg));
    for (int i = 0; i < w->t_cols; i++) {
        if (!w->t_col_label[i].empty()) {
            c->dl.AddText(f, f->px, GdiPoint(w->t_col_x[i] + c->style.CellPadding.x, w->t_pos.y + c->style.CellPadding.y), style_col(Col_Text), w->t_col_label[i].c_str());
        }
    }
    c->dl.AddLine(GdiPoint(w->t_pos.x, w->t_pos.y + hh - 0.5f), GdiPoint(w->t_pos.x + w->t_size.x, w->t_pos.y + hh - 0.5f), style_col(Col_TableBorderStrong), 1.0f);
    w->t_row_y = w->t_pos.y + hh;
    w->t_row_index = 0;
    w->t_row_bg_cmd = -1;
    if ((w->t_flags & Table_ScrollY) && w->t_size.y > 0) {
        c->dl.PushClipRect(GdiPoint(w->t_pos.x, w->t_pos.y + hh), GdiPoint(w->t_pos.x + w->t_size.x, w->t_pos.y + w->t_size.y), true);
        w->t_in_header = true;
    }
}

void TableRow() {
    Ctx* c = C();
    WinState* w = W();
    if (!w || !w->table_active) return;
    if (w->t_row_index > 0 || w->t_row_bg_cmd >= 0) {
        table_finalize_row(w);
        float rh = w->t_row_h > 0 ? w->t_row_h : (w->font ? w->font->px + 8 : 26);
        w->t_row_y += rh;
    }
    w->t_row_h = 0;
    w->t_row_index++;
    w->t_cur_col = -1;
    if (c->dl.out) {
        c->dl.out->push_back(GdiCanvas::Cmd());
        w->t_row_bg_cmd = (int)c->dl.out->size() - 1;
        (*c->dl.out)[w->t_row_bg_cmd].type = -1;
    }
    w->cursor.x = w->t_pos.x - w->pos.x;
    w->cursor.y = w->t_row_y - w->t_scroll_y - w->pos.y + w->scroll_y;
}

bool TableCell(int col) {
    WinState* w = W();
    if (!w || !w->table_active || col < 0 || col >= w->t_cols) return false;
    w->t_cur_col = col;
    w->cursor.x = w->t_col_x[col] - w->pos.x + C()->style.CellPadding.x;
    w->cursor.y = w->t_row_y - w->t_scroll_y - w->pos.y + w->scroll_y + C()->style.CellPadding.y;
    w->same_line = false;
    return true;
}

void EndTable() {
    Ctx* c = C();
    WinState* w = W();
    if (!w || !w->table_active) return;
    if (w->t_row_bg_cmd >= 0) {
        table_finalize_row(w);
        float rh = w->t_row_h > 0 ? w->t_row_h : (w->font ? w->font->px + 8 : 26);
        w->t_row_y += rh;
    }
    float content_h = w->t_row_y - (w->t_pos.y + w->t_header_h);
    float total_h = (w->t_flags & Table_ScrollY) && w->t_size.y > 0 ? w->t_size.y : (w->t_header_h + content_h);
    if ((w->t_flags & Table_ScrollY) && w->t_size.y > 0) {
        float body_h = w->t_size.y - w->t_header_h;
        w->t_scroll_max = std::max(0.0f, content_h - body_h);
        if (w->t_scroll_max > 0) {
            float sb_w = c->style.ScrollbarSize;
            float track_x = w->t_pos.x + w->t_size.x - sb_w;
            float track_y = w->t_pos.y + w->t_header_h;
            float thumb_h = std::max(20.0f, body_h * (body_h / std::max(body_h, content_h)));
            float thumb_y = track_y + (w->t_scroll_y / w->t_scroll_max) * (body_h - thumb_h);
            c->dl.AddRectFilled(GdiPoint(track_x + 2, thumb_y), GdiPoint(track_x + sb_w - 2, thumb_y + thumb_h), style_col(Col_ScrollbarGrab), 4.0f);
        }
        if (c->io.MouseWheel != 0 && c->mouse_inside && window_interactive(w) &&
            mouse_in_rect(c->io.MousePos, w->t_pos, GdiPoint(w->t_pos.x + w->t_size.x, w->t_pos.y + w->t_size.y))) {
            w->t_scroll_y = std::max(0.0f, std::min(w->t_scroll_max, w->t_scroll_y - c->io.MouseWheel * 60.0f));
        }
        c->named[std::string("##tscroll_") + w->name] = {GdiPoint(w->t_scroll_y, 0), GdiPoint(0, 0)};
    }
    if (w->t_in_header) { c->dl.PopClipRect(); w->t_in_header = false; }
    if (w->t_flags & Table_Borders) {
        c->dl.AddRect(w->t_pos, GdiPoint(w->t_pos.x + w->t_size.x, w->t_pos.y + total_h), style_col(Col_TableBorderStrong), 0.0f, 0, 1.0f);
    }
    w->table_active = false;
    w->t_cur_col = -1;
    w->cursor.x = w->padding.x;
    w->cursor.y = (w->t_pos.y - w->pos.y) + total_h + C()->style.ItemSpacing.y;
    w->same_line = false;
    w->line_ended = false;
    note_content(w, w->t_pos, GdiPoint(w->t_pos.x + w->t_size.x, w->t_pos.y + total_h));
}

} // namespace gdi
