// ---------------- GDI+ command replay ----------------

namespace gdi {

static void add_round_rect(GraphicsPath& path, float x, float y, float w, float h, float r, int flags) {
    if (w <= 0 || h <= 0) return;
    if (r <= 0.01f) { path.AddRectangle(RectF(x, y, w, h)); return; }
    r = std::min(r, std::min(w, h) * 0.5f);
    if (flags & Draw_RoundCornersTop) {
        float d = r * 2;
        path.AddArc(x, y, d, d, 180, 90);
        path.AddLine(x + r, y, x + w - r, y);
        path.AddArc(x + w - d, y, d, d, 270, 90);
        path.AddLine(x + w, y + r, x + w, y + h);
        path.AddLine(x + w, y + h, x, y + h);
        path.AddLine(x, y + h, x, y + r);
        path.CloseFigure();
    } else {
        float d = r * 2;
        path.AddArc(x, y, d, d, 180, 90);
        path.AddArc(x + w - d, y, d, d, 270, 90);
        path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        path.AddArc(x, y + h - d, d, d, 90, 90);
        path.CloseFigure();
    }
}

static void replay_cmds(Ctx* c, Graphics& g, const std::vector<GdiCanvas::Cmd>& cmds) {
    for (const auto& cmd : cmds) {
        if (cmd.type < 0) continue;
        bool has_clip = cmd.clip_max.x > cmd.clip_min.x && cmd.clip_max.y > cmd.clip_min.y;
        GraphicsState st = 0;
        if (has_clip) {
            st = g.Save();
            g.SetClip(RectF(cmd.clip_min.x, cmd.clip_min.y, cmd.clip_max.x - cmd.clip_min.x, cmd.clip_max.y - cmd.clip_min.y), CombineModeIntersect);
        }
        switch (cmd.type) {
            case 0: {
                float x = cmd.a.x, y = cmd.a.y, w = cmd.b.x - cmd.a.x, h = cmd.b.y - cmd.a.y;
                if (w <= 0 || h <= 0) break;
                SolidBrush br(to_gdip(cmd.col));
                if (cmd.rounding <= 0.01f) g.FillRectangle(&br, x, y, w, h);
                else {
                    GraphicsPath path;
                    add_round_rect(path, x, y, w, h, cmd.rounding, cmd.flags);
                    g.FillPath(&br, &path);
                }
                break;
            }
            case 1: {
                float th = cmd.thickness > 0 ? cmd.thickness : 1.0f;
                float x = cmd.a.x + th * 0.5f, y = cmd.a.y + th * 0.5f;
                float w = cmd.b.x - cmd.a.x - th, h = cmd.b.y - cmd.a.y - th;
                if (w <= 0 || h <= 0) break;
                Pen pen(to_gdip(cmd.col), th);
                if (cmd.rounding <= 0.01f) g.DrawRectangle(&pen, x, y, w, h);
                else {
                    GraphicsPath path;
                    add_round_rect(path, x, y, w, h, std::max(0.0f, cmd.rounding - th * 0.5f), cmd.flags);
                    g.DrawPath(&pen, &path);
                }
                break;
            }
            case 2: {
                float th = cmd.thickness > 0 ? cmd.thickness : 1.0f;
                bool axis = fabsf(cmd.a.x - cmd.b.x) < 0.01f || fabsf(cmd.a.y - cmd.b.y) < 0.01f;
                if (th <= 1.0f && axis) {
                    SmoothingMode old = g.GetSmoothingMode();
                    g.SetSmoothingMode(SmoothingModeNone);
                    Pen pen(to_gdip(cmd.col), 1.0f);
                    float x1 = floorf(cmd.a.x) + 0.5f, y1 = floorf(cmd.a.y) + 0.5f, x2 = floorf(cmd.b.x) + 0.5f, y2 = floorf(cmd.b.y) + 0.5f;
                    g.DrawLine(&pen, x1, y1, x2, y2);
                    g.SetSmoothingMode(old);
                } else {
                    Pen pen(to_gdip(cmd.col), th);
                    pen.SetLineJoin(LineJoinRound);
                    pen.SetStartCap(LineCapRound);
                    pen.SetEndCap(LineCapRound);
                    g.DrawLine(&pen, cmd.a.x, cmd.a.y, cmd.b.x, cmd.b.y);
                }
                break;
            }
            case 3: {
                if (!cmd.font || cmd.text.empty()) break;
                ScaledFont* sf = get_scaled_font(cmd.font, cmd.size);
                if (!sf || !sf->gdip) break;
                std::wstring w = utf8_to_wide(cmd.text);
                float scale = sf->scale;
                float ascent = cmd.font->ascent * scale;
                float baseline_off = cmd.font->baseline_off * scale;
                float y = cmd.a.y + ascent - baseline_off;
                StringFormat* fmt = cmd.wrap > 0 ? g_sf_wrap : g_sf_nowrap;
                RectF layout(cmd.a.x, y, cmd.wrap > 0 ? cmd.wrap : 100000.0f, 100000.0f);
                SolidBrush br(to_gdip(cmd.col));
                g.DrawString(w.c_str(), (INT)w.size(), sf->gdip, layout, fmt, &br);
                break;
            }
            case 4: {
                if (!cmd.tex) break;
                float w = cmd.b.x - cmd.a.x, h = cmd.b.y - cmd.a.y;
                if (w <= 0 || h <= 0) break;
                float tw = (float)cmd.tex->GetWidth(), th = (float)cmd.tex->GetHeight();
                RectF dest(cmd.a.x, cmd.a.y, w, h);
                RectF src(cmd.uv0.x * tw, cmd.uv0.y * th, (cmd.uv1.x - cmd.uv0.x) * tw, (cmd.uv1.y - cmd.uv0.y) * th);
                BYTE a = (BYTE)((cmd.col >> 24) & 0xFF);
                if (a == 255) g.DrawImage(cmd.tex, dest, src.X, src.Y, src.Width, src.Height, UnitPixel);
                else {
                    ImageAttributes attr;
                    ColorMatrix cm{};
                    cm.m[0][0] = 1; cm.m[1][1] = 1; cm.m[2][2] = 1; cm.m[3][3] = a / 255.0f;
                    attr.SetColorMatrix(&cm);
                    g.DrawImage(cmd.tex, dest, src.X, src.Y, src.Width, src.Height, UnitPixel, &attr);
                }
                break;
            }
            case 5: {
                SolidBrush br(to_gdip(cmd.col));
                float r = cmd.rounding;
                g.FillEllipse(&br, cmd.a.x - r, cmd.a.y - r, r * 2, r * 2);
                break;
            }
            case 6: {
                Pen pen(to_gdip(cmd.col), cmd.thickness > 0 ? cmd.thickness : 1.0f);
                float r = cmd.rounding;
                g.DrawEllipse(&pen, cmd.a.x - r, cmd.a.y - r, r * 2, r * 2);
                break;
            }
            case 7: {
                if (cmd.pts.size() < 2) break;
                Pen pen(to_gdip(cmd.col), cmd.thickness > 0 ? cmd.thickness : 1.0f);
                pen.SetLineJoin(LineJoinRound);
                pen.SetStartCap(LineCapRound);
                pen.SetEndCap(LineCapRound);
                std::vector<PointF> pts;
                pts.reserve(cmd.pts.size());
                for (auto& p : cmd.pts) pts.push_back(PointF(p.x, p.y));
                g.DrawLines(&pen, pts.data(), (INT)pts.size());
                break;
            }
            default: break;
        }
        if (has_clip) g.Restore(st);
    }
}

// ---------------- window host ----------------

struct GdiWindow {
    HWND hwnd = nullptr;
    Ctx* ctx = nullptr;
    Bitmap* bmp = nullptr;
    Graphics* g = nullptr;
    int bw = 0, bh = 0;
    std::function<void()> render_cb;
    std::function<void()> close_cb;
    void* user = nullptr;
    bool tracking_mouse = false;
    bool present = true;
    float dpi = 1.0f;
};

static std::unordered_map<HWND, GdiWindow*> g_windows;

static int vk_to_key(WPARAM vk) {
    if (vk >= 'A' && vk <= 'Z') return Key_A + (int)(vk - 'A');
    if (vk >= '0' && vk <= '9') return Key_0 + (int)(vk - '0');
    switch (vk) {
        case VK_RETURN: return Key_Enter;
        case VK_ESCAPE: return Key_Escape;
        case VK_BACK: return Key_Backspace;
        case VK_DELETE: return Key_Delete;
        case VK_TAB: return Key_Tab;
        case VK_SPACE: return Key_Space;
        case VK_LEFT: return Key_LeftArrow;
        case VK_RIGHT: return Key_RightArrow;
        case VK_UP: return Key_UpArrow;
        case VK_DOWN: return Key_DownArrow;
        case VK_HOME: return Key_Home;
        case VK_END: return Key_End;
        case VK_PRIOR: return Key_PageUp;
        case VK_NEXT: return Key_PageDown;
        case VK_INSERT: return Key_Insert;
        case VK_F1: return Key_F1; case VK_F2: return Key_F2; case VK_F3: return Key_F3; case VK_F4: return Key_F4;
        case VK_F5: return Key_F5; case VK_F6: return Key_F6; case VK_F7: return Key_F7; case VK_F8: return Key_F8;
        case VK_F9: return Key_F9; case VK_F10: return Key_F10; case VK_F11: return Key_F11; case VK_F12: return Key_F12;
        case VK_OEM_COMMA: return Key_Comma;
        case VK_OEM_PERIOD: return Key_Period;
        case VK_OEM_MINUS: return Key_Minus;
        case VK_OEM_PLUS: return Key_Equal;
        case VK_OEM_2: return Key_Slash;
        case VK_OEM_5: return Key_Backslash;
        case VK_OEM_1: return Key_Semicolon;
        case VK_OEM_7: return Key_Apostrophe;
        case VK_OEM_4: return Key_LeftBracket;
        case VK_OEM_6: return Key_RightBracket;
        case VK_OEM_3: return Key_Grave;
        default: return Key_None;
    }
}

GdiWindow* CreateGdiWindow(HINSTANCE hInst, const wchar_t* cls, const wchar_t* title, DWORD style, DWORD exstyle, HWND parent, int x, int y, int w, int h, WNDPROC wndproc) {
    ensure_gdiplus();
    HWND hwnd = CreateWindowExW(exstyle, cls, title, style, x, y, w, h, parent, nullptr, hInst, nullptr);
    if (!hwnd) return nullptr;
    GdiWindow* uw = new GdiWindow();
    uw->hwnd = hwnd;
    uw->ctx = (Ctx*)CreateContext();
    SetContext(uw->ctx);
    uw->ctx->host = uw;
    uw->ctx->last_bg = GDI_RGBA(240, 242, 245, 255);
    g_windows[hwnd] = uw;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)uw);
    RECT rc; GetClientRect(hwnd, &rc);
    Resize(uw, rc.right - rc.left, rc.bottom - rc.top);
    return uw;
}

void DestroyGdiWindow(GdiWindow* w) {
    if (!w) return;
    g_windows.erase(w->hwnd);
    if (w->g) { delete w->g; w->g = nullptr; }
    if (w->bmp) { delete w->bmp; w->bmp = nullptr; }
    if (w->ctx) { DestroyContext(w->ctx); w->ctx = nullptr; }
    if (w->hwnd) { SetWindowLongPtrW(w->hwnd, GWLP_USERDATA, 0); DestroyWindow(w->hwnd); w->hwnd = nullptr; }
    delete w;
}

GdiWindow* WindowFromHwnd(HWND hwnd) {
    auto it = g_windows.find(hwnd);
    return it == g_windows.end() ? nullptr : it->second;
}

void Resize(GdiWindow* w, int cw, int ch) {
    if (!w || !w->ctx) return;
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    if (cw == w->bw && ch == w->bh && w->bmp) { w->ctx->io.DisplaySize = GdiPoint((float)cw, (float)ch); return; }
    if (w->g) { delete w->g; w->g = nullptr; }
    if (w->bmp) { delete w->bmp; w->bmp = nullptr; }
    w->bw = cw; w->bh = ch;
    w->bmp = new Bitmap(cw, ch, PixelFormat32bppPARGB);
    w->g = new Graphics(w->bmp);
    w->g->SetSmoothingMode(SmoothingModeAntiAlias);
    w->g->SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    w->g->SetPixelOffsetMode(PixelOffsetModeHalf);
    w->g->SetInterpolationMode(InterpolationModeHighQualityBicubic);
    w->ctx->io.DisplaySize = GdiPoint((float)cw, (float)ch);
}

static void (*g_frame_cb)() = nullptr;
static bool g_in_frame_cb = false;

void SetFrameCallback(void (*fn)()) { g_frame_cb = fn; }
void SetPresent(GdiWindow* w, bool on) { if (w) w->present = on; }
bool NeedsPresent(GdiWindow* w) { return w && w->ctx && !w->ctx->events.empty(); }

static bool g_force_present = false;

static void render_now() {
    if (!g_frame_cb || g_in_frame_cb) return;
    g_in_frame_cb = true;
    g_force_present = true;
    g_frame_cb();
    g_in_frame_cb = false;
}

bool HandleMessage(GdiWindow* w, HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (!w || !w->ctx) return false;
    Ctx* c = w->ctx;
    switch (msg) {
        case WM_MOUSEMOVE: {
            int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
            c->events.push_back({0, (float)x, (float)y, 0});
            if (!w->tracking_mouse) {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                w->tracking_mouse = true;
            }
            return true;
        }
        case WM_MOUSELEAVE:
            w->tracking_mouse = false;
            c->events.push_back({6, 0, 0, 0});
            return true;
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_RBUTTONDBLCLK: case WM_MBUTTONDBLCLK: {
            int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
            int btn = (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) ? 0 : ((msg == WM_RBUTTONDOWN || msg == WM_RBUTTONDBLCLK) ? 1 : 2);
            c->events.push_back({0, (float)x, (float)y, 0});
            c->events.push_back({1, (float)x, (float)y, btn});
            SetCapture(hwnd);
            SetFocus(hwnd);
            return true;
        }
        case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: {
            int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
            int btn = msg == WM_LBUTTONUP ? 0 : (msg == WM_RBUTTONUP ? 1 : 2);
            c->events.push_back({0, (float)x, (float)y, 0});
            c->events.push_back({2, (float)x, (float)y, btn});
            ReleaseCapture();
            return true;
        }
        case WM_MOUSEWHEEL: {
            float delta = (float)GET_WHEEL_DELTA_WPARAM(wParam) / 120.0f;
            c->events.push_back({5, 0, delta, 0});
            return true;
        }
        case WM_KEYDOWN: {
            int k = vk_to_key(wParam);
            if (k != Key_None) {
                int mods = ((GetKeyState(VK_CONTROL) & 0x8000) ? 1 : 0) | ((GetKeyState(VK_SHIFT) & 0x8000) ? 2 : 0) | ((GetKeyState(VK_MENU) & 0x8000) ? 4 : 0);
                c->events.push_back({3, 0, 0, k, mods});
            }
            return true;
        }
        case WM_SYSKEYDOWN: {
            int k = vk_to_key(wParam);
            if (k != Key_None) {
                int mods = ((GetKeyState(VK_CONTROL) & 0x8000) ? 1 : 0) | ((GetKeyState(VK_SHIFT) & 0x8000) ? 2 : 0) | ((GetKeyState(VK_MENU) & 0x8000) ? 4 : 0);
                c->events.push_back({3, 0, 0, k, mods});
            }
            return false;
        }
        case WM_KEYUP: {
            int k = vk_to_key(wParam);
            if (k != Key_None) c->events.push_back({4, 0, 0, k});
            return true;
        }
        case WM_SYSKEYUP: {
            int k = vk_to_key(wParam);
            if (k != Key_None) c->events.push_back({4, 0, 0, k});
            return false;
        }
        case WM_CHAR: {
            if (wParam >= 32 && wParam != 127) c->events.push_back({7, 0, 0, (int)wParam});
            return true;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            render_now();
            return true;
        }
        case WM_ERASEBKGND: {
            HDC dc = (HDC)wParam;
            RECT rc; GetClientRect(hwnd, &rc);
            HBRUSH br = CreateSolidBrush((COLORREF)(c->last_bg & 0xFFFFFF));
            FillRect(dc, &rc, br);
            DeleteObject(br);
            return true;
        }
        case WM_SIZE: {
            int old_w = w->bw, old_h = w->bh;
            Resize(w, LOWORD(lParam), HIWORD(lParam));
            if (wParam != SIZE_MINIMIZED) {
                int nw = w->bw, nh = w->bh;
                if (nw > old_w || nh > old_h) {
                    HDC dc = GetDC(hwnd);
                    if (dc) {
                        HBRUSH br = CreateSolidBrush((COLORREF)(c->last_bg & 0xFFFFFF));
                        if (nw > old_w) {
                            RECT r{old_w, 0, nw, nh};
                            FillRect(dc, &r, br);
                        }
                        if (nh > old_h) {
                            RECT r{0, old_h, old_w < nw ? old_w : nw, nh};
                            FillRect(dc, &r, br);
                        }
                        DeleteObject(br);
                        ReleaseDC(hwnd, dc);
                    }
                }
                render_now();
            }
            return true;
        }
        case WM_SETCURSOR: {
            if (LOWORD(lParam) == HTCLIENT) {
                LPCWSTR cur = IDC_ARROW;
                if (c->mouse_cursor == MouseCursor_ResizeEW) cur = IDC_SIZEWE;
                else if (c->mouse_cursor == MouseCursor_Hand) cur = IDC_HAND;
                SetCursor(LoadCursorW(nullptr, cur));
                return true;
            }
            return false;
        }
        case WM_MOUSEACTIVATE:
            return MA_ACTIVATE;
        default:
            return false;
    }
}

void BeginWindowFrame(GdiWindow* w) {
    if (!w || !w->ctx) return;
    SetContext(w->ctx);
    RECT rc; GetClientRect(w->hwnd, &rc);
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    if (cw != w->bw || ch != w->bh) Resize(w, cw, ch);
    BeginFrame();
    if (w->g) w->g->Clear(to_gdip(w->ctx->last_bg));
}

void EndWindowFrame(GdiWindow* w) {
    if (!w || !w->ctx || !w->g) return;
    Ctx* c = w->ctx;
    EndFrame();
    bool present = w->present || g_force_present;
    g_force_present = false;
    if (!present) {
        c->cmds.clear();
        c->deferred.clear();
        return;
    }
    replay_cmds(c, *w->g, c->cmds);
    replay_cmds(c, *w->g, c->deferred);
    {
        Graphics wg(w->hwnd);
        wg.DrawImage(w->bmp, 0, 0, 0, 0, w->bw, w->bh, UnitPixel);
    }
    if (c->mouse_inside) {
        LPCWSTR cur = IDC_ARROW;
        if (c->mouse_cursor == MouseCursor_ResizeEW) cur = IDC_SIZEWE;
        else if (c->mouse_cursor == MouseCursor_Hand) cur = IDC_HAND;
        SetCursor(LoadCursorW(nullptr, cur));
    }
}

bool CaptureWindow(GdiWindow* w, const std::string& path) {
    if (!w || !w->bmp) return false;
    int width = w->bw, height = w->bh;
    BitmapData bd{};
    Rect r(0, 0, width, height);
    if (w->bmp->LockBits(&r, ImageLockModeRead, PixelFormat32bppPARGB, &bd) != Ok) return false;
    BITMAPFILEHEADER bfh{};
    BITMAPINFOHEADER bih{};
    int row = width * 4;
    bfh.bfType = 0x4D42;
    bfh.bfOffBits = sizeof(bfh) + sizeof(bih);
    bfh.bfSize = bfh.bfOffBits + row * height;
    bih.biSize = sizeof(bih);
    bih.biWidth = width;
    bih.biHeight = height;
    bih.biPlanes = 1;
    bih.biBitCount = 32;
    bih.biCompression = BI_RGB;
    bih.biSizeImage = row * height;
    HANDLE f = CreateFileW(utf8_to_wide(path).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    bool ok = false;
    if (f != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(f, &bfh, sizeof(bfh), &wr, nullptr);
        WriteFile(f, &bih, sizeof(bih), &wr, nullptr);
        std::vector<unsigned char> rowbuf(row);
        for (int y = height - 1; y >= 0; y--) {
            const unsigned char* src = (const unsigned char*)bd.Scan0 + (size_t)y * bd.Stride;
            for (int x = 0; x < width; x++) {
                rowbuf[x * 4 + 0] = src[x * 4 + 0];
                rowbuf[x * 4 + 1] = src[x * 4 + 1];
                rowbuf[x * 4 + 2] = src[x * 4 + 2];
                rowbuf[x * 4 + 3] = 255;
            }
            WriteFile(f, rowbuf.data(), row, &wr, nullptr);
        }
        CloseHandle(f);
        ok = true;
    }
    w->bmp->UnlockBits(&bd);
    return ok;
}

void SetRenderCallback(GdiWindow* w, std::function<void()> cb) { if (w) w->render_cb = cb; }
void SetCloseCallback(GdiWindow* w, std::function<void()> cb) { if (w) w->close_cb = cb; }
void SetUserData(GdiWindow* w, void* data) { if (w) w->user = data; }
void* GetUserData(GdiWindow* w) { return w ? w->user : nullptr; }
HWND Hwnd(GdiWindow* w) { return w ? w->hwnd : nullptr; }
void Invalidate(GdiWindow* w) { if (w && w->hwnd) InvalidateRect(w->hwnd, nullptr, FALSE); }
void SetTitle(GdiWindow* w, const std::wstring& title) { if (w && w->hwnd) SetWindowTextW(w->hwnd, title.c_str()); }
void SetDpi(GdiWindow* w, float scale) { if (w) w->dpi = scale; }
void SetWindowFonts(GdiWindow* w, GdiFont* ui_font, GdiFont* small_font, GdiFont* semibold_font, GdiFont* bold_font, GdiFont* title_font, GdiFont* h1_font, GdiFont* mono_font, GdiFont* icons_font) {
    if (!w || !w->ctx) return;
    void* prev = CurrentContext();
    SetContext(w->ctx);
    SetFonts(ui_font, small_font, semibold_font, bold_font, title_font, h1_font, mono_font, icons_font);
    SetContext(prev);
}

} // namespace gdi
