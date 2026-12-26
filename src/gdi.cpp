#include "gdi.h"
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <map>
#include <memory>

using namespace Gdiplus;

// ---------------- helpers ----------------

static std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
static std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static inline Color to_gdip(GdiColor c) {
    return Color((BYTE)((c >> 24) & 0xFF), (BYTE)(c & 0xFF), (BYTE)((c >> 8) & 0xFF), (BYTE)((c >> 16) & 0xFF));
}
static inline GdiColor from_gdip(const Color& c) {
    return GDI_RGBA(c.GetR(), c.GetG(), c.GetB(), c.GetA());
}
static inline GdiColor with_alpha(GdiColor c, float mul) {
    int a = (int)(((c >> 24) & 0xFF) * mul);
    if (a < 0) a = 0;
    if (a > 255) a = 255;
    return (c & 0x00FFFFFF) | ((GdiColor)a << 24);
}

static ULONG_PTR g_gdiplus_token = 0;
static bool g_gdiplus_ready = false;
static StringFormat* g_sf_nowrap = nullptr;
static StringFormat* g_sf_wrap = nullptr;

static void ensure_gdiplus() {
    if (g_gdiplus_ready) return;
    GdiplusStartupInput in;
    GdiplusStartup(&g_gdiplus_token, &in, nullptr);
    g_sf_nowrap = new StringFormat(StringFormatFlagsNoWrap | StringFormatFlagsNoClip | StringFormatFlagsMeasureTrailingSpaces);
    g_sf_nowrap->SetAlignment(StringAlignmentNear);
    g_sf_nowrap->SetLineAlignment(StringAlignmentNear);
    g_sf_nowrap->SetTrimming(StringTrimmingNone);
    g_sf_wrap = new StringFormat(StringFormatFlagsNoClip | StringFormatFlagsMeasureTrailingSpaces);
    g_sf_wrap->SetAlignment(StringAlignmentNear);
    g_sf_wrap->SetLineAlignment(StringAlignmentNear);
    g_sf_wrap->SetTrimming(StringTrimmingNone);
    g_gdiplus_ready = true;
}

// ---------------- fonts ----------------

struct ScaledFont {
    Font* gdip = nullptr;
    HFONT hfont = nullptr;
    float em = 0;
    float scale = 1;
};

static std::unordered_map<GdiFont*, std::unordered_map<int, ScaledFont*>> g_scaled_fonts;

static ScaledFont* get_scaled_font(GdiFont* f, float size) {
    if (!f) return nullptr;
    if (size <= 0) size = f->px;
    int key = (int)std::lround(size * 2.0f);
    auto& m = g_scaled_fonts[f];
    auto it = m.find(key);
    if (it != m.end()) return it->second;
    ScaledFont* sf = new ScaledFont();
    sf->scale = size / f->px;
    sf->em = f->em_px * sf->scale;
    if (fabsf(sf->scale - 1.0f) < 0.01f && f->gdip) {
        sf->gdip = f->gdip;
        sf->hfont = f->hfont;
    } else {
        sf->gdip = new Font(f->family, sf->em, f->weight >= 700 ? FontStyleBold : FontStyleRegular, UnitPixel);
        LOGFONTW lf{};
        lf.lfHeight = -(LONG)std::lround(sf->em);
        lf.lfWeight = f->weight;
        lf.lfCharSet = DEFAULT_CHARSET;
        lf.lfQuality = CLEARTYPE_QUALITY;
        wcsncpy(lf.lfFaceName, f->face.c_str(), 31);
        sf->hfont = CreateFontIndirectW(&lf);
    }
    m[key] = sf;
    return sf;
}

static GdiPoint measure_text(GdiFont* f, float size, const std::string& text) {
    if (!f || text.empty()) return GdiPoint(0, size > 0 ? size : (f ? f->px : 0));
    ScaledFont* sf = get_scaled_font(f, size);
    std::wstring w = utf8_to_wide(text);
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, sf->hfont);
    SIZE sz{};
    GetTextExtentPoint32W(dc, w.c_str(), (int)w.size(), &sz);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
    return GdiPoint((float)sz.cx, size > 0 ? size : f->px);
}

GdiPoint GdiFont::CalcTextSizeA(float size, float max_width, float wrap_width, const char* text_begin, const char* text_end) const {
    if (!text_begin) return GdiPoint(0, size);
    std::string s = text_end ? std::string(text_begin, text_end) : std::string(text_begin);
    if (s.empty()) return GdiPoint(0, size);
    if (wrap_width <= 0) return measure_text(const_cast<GdiFont*>(this), size, s);
    // wrapped: split on spaces and newlines
    float line_w = 0, max_w = 0;
    int lines = 1;
    std::string word;
    auto flush_word = [&]() {
        if (word.empty()) return;
        float ww = measure_text(const_cast<GdiFont*>(this), size, word).x;
        if (line_w > 0 && line_w + ww > wrap_width) { max_w = std::max(max_w, line_w); lines++; line_w = 0; }
        line_w += ww;
        word.clear();
    };
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (c == '\n') { flush_word(); max_w = std::max(max_w, line_w); lines++; line_w = 0; }
        else if (c == ' ') { flush_word(); line_w += measure_text(const_cast<GdiFont*>(this), size, " ").x; }
        else word.push_back(c);
    }
    flush_word();
    max_w = std::max(max_w, line_w);
    return GdiPoint(max_w, lines * size);
}

namespace gdi {

GdiFont* CreateFont(const wchar_t* face, float px, int weight) {
    ensure_gdiplus();
    GdiFont* f = new GdiFont();
    f->face = face;
    f->px = px;
    f->FontSize = px;
    f->weight = weight;
    f->family = new FontFamily(face);
    if (!f->family->IsAvailable() && wcscmp(face, L"Segoe UI") != 0) {
        delete f->family;
        f->family = new FontFamily(L"Segoe UI");
        f->face = L"Segoe UI";
        if (weight >= 600 && weight < 700) weight = 700;
        f->weight = weight;
    }
    int style = FontStyleRegular;
    UINT16 emh = f->family->GetEmHeight(style);
    UINT16 asc = f->family->GetCellAscent(style);
    UINT16 desc = f->family->GetCellDescent(style);
    float em = px;
    if (emh > 0 && asc + desc > 0) em = px * (float)emh / (float)(asc + desc);
    f->em_px = em;
    f->ascent = px * (float)asc / (float)(asc + desc);
    f->descent = px - f->ascent;
    f->gdip = new Font(f->family, em, weight >= 700 ? FontStyleBold : FontStyleRegular, UnitPixel);
    LOGFONTW lf{};
    lf.lfHeight = -(LONG)std::lround(em);
    lf.lfWeight = weight;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcsncpy(lf.lfFaceName, f->face.c_str(), 31);
    f->hfont = CreateFontIndirectW(&lf);
    // measure cap height and baseline offset with a temporary bitmap
    {
        Bitmap tmp(8, 8, PixelFormat32bppPARGB);
        Graphics g(&tmp);
        GraphicsPath path;
        FontFamily fam(f->face.c_str());
        path.AddString(L"H", 1, &fam, FontStyleRegular, em, PointF(0, 0), g_sf_nowrap);
        RectF b;
        path.GetBounds(&b);
        float cap_h = b.Height > 0 ? b.Height : em * 0.7f;
        f->baseline_off = b.Y + b.Height;
        f->cap_bot = f->ascent;
        f->cap_top = f->ascent - cap_h;
    }
    return f;
}

void DestroyFont(GdiFont* f) {
    if (!f) return;
    auto it = g_scaled_fonts.find(f);
    if (it != g_scaled_fonts.end()) {
        for (auto& kv : it->second) {
            ScaledFont* sf = kv.second;
            if (sf->gdip && sf->gdip != f->gdip) delete sf->gdip;
            if (sf->hfont && sf->hfont != f->hfont) DeleteObject(sf->hfont);
            delete sf;
        }
        g_scaled_fonts.erase(it);
    }
    if (f->gdip) delete f->gdip;
    if (f->hfont) DeleteObject(f->hfont);
    if (f->family) delete f->family;
    delete f;
}

GdiImage LoadImageResource(const wchar_t* name) {
    ensure_gdiplus();
    HRSRC h = FindResourceW(nullptr, name, RT_RCDATA);
    if (!h) return nullptr;
    DWORD sz = SizeofResource(nullptr, h);
    HGLOBAL g = LoadResource(nullptr, h);
    void* data = LockResource(g);
    if (!data || !sz) return nullptr;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sz);
    if (!mem) return nullptr;
    void* p = GlobalLock(mem);
    memcpy(p, data, sz);
    GlobalUnlock(mem);
    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(mem, TRUE, &stream)) || !stream) { GlobalFree(mem); return nullptr; }
    Bitmap* bmp = Bitmap::FromStream(stream, FALSE);
    stream->Release();
    if (!bmp || bmp->GetLastStatus() != Ok) { delete bmp; return nullptr; }
    return bmp;
}

GdiImage LoadImageFile(const wchar_t* path) {
    ensure_gdiplus();
    Bitmap* bmp = Bitmap::FromFile(path, FALSE);
    if (!bmp || bmp->GetLastStatus() != Ok) { delete bmp; return nullptr; }
    return bmp;
}

void FreeImage(GdiImage tex) { if (tex) delete tex; }
int ImageWidth(GdiImage tex) { return tex ? (int)tex->GetWidth() : 0; }
int ImageHeight(GdiImage tex) { return tex ? (int)tex->GetHeight() : 0; }

// ---------------- draw list ----------------

struct GdiCanvas::Cmd {
    int type = 0; // 0 rect filled, 1 rect stroke, 2 line, 3 text, 4 image, 5 circle filled, 6 circle stroke, 7 polyline
    GdiPoint a, b;
    GdiColor col = 0;
    float rounding = 0, thickness = 1;
    int flags = 0;
    GdiFont* font = nullptr;
    float size = 0;
    std::string text;
    float wrap = 0;
    GdiImage tex = nullptr;
    GdiPoint uv0, uv1;
    GdiPoint clip_min, clip_max;
    std::vector<GdiPoint> pts;
};

static void dl_push(GdiCanvas* dl, const GdiCanvas::Cmd& c) {
    if (!dl->out) return;
    GdiCanvas::Cmd cc = c;
    cc.clip_min = dl->clip_min;
    cc.clip_max = dl->clip_max;
    dl->out->push_back(std::move(cc));
}

void GdiCanvas::AddRectFilled(GdiPoint a, GdiPoint b, GdiColor col, float rounding, int flags) {
    Cmd c; c.type = 0; c.a = a; c.b = b; c.col = col; c.rounding = rounding; c.flags = flags;
    dl_push(this, c);
}
void GdiCanvas::AddRect(GdiPoint a, GdiPoint b, GdiColor col, float rounding, int flags, float thickness) {
    Cmd c; c.type = 1; c.a = a; c.b = b; c.col = col; c.rounding = rounding; c.flags = flags; c.thickness = thickness;
    dl_push(this, c);
}
void GdiCanvas::AddLine(GdiPoint a, GdiPoint b, GdiColor col, float thickness) {
    Cmd c; c.type = 2; c.a = a; c.b = b; c.col = col; c.thickness = thickness;
    dl_push(this, c);
}
void GdiCanvas::AddText(GdiFont* font, float size, GdiPoint pos, GdiColor col, const char* text, const char* text_end, float wrap_width, const GdiColorF* clip) {
    if (!text || !*text) return;
    Cmd c; c.type = 3; c.a = pos; c.col = col; c.font = font; c.size = size;
    c.text = text_end ? std::string(text, text_end) : std::string(text);
    c.wrap = wrap_width;
    if (clip) {
        c.clip_min = GdiPoint(clip->x, clip->y);
        c.clip_max = GdiPoint(clip->z, clip->w);
    }
    dl_push(this, c);
}
void GdiCanvas::AddText(GdiPoint pos, GdiColor col, const char* text, const char* text_end) {
    extern GdiFont* dl_current_font();
    GdiFont* f = dl_current_font();
    if (!f) return;
    AddText(f, f->px, pos, col, text, text_end);
}
void GdiCanvas::AddText(GdiFont* font, GdiPoint pos, GdiColor col, const char* text, const char* text_end) {
    if (!font) return;
    AddText(font, font->px, pos, col, text, text_end);
}
void GdiCanvas::AddImage(GdiImage tex, GdiPoint a, GdiPoint b, GdiPoint uv0, GdiPoint uv1, GdiColor tint) {
    if (!tex) return;
    Cmd c; c.type = 4; c.a = a; c.b = b; c.tex = tex; c.uv0 = uv0; c.uv1 = uv1; c.col = tint;
    dl_push(this, c);
}
void GdiCanvas::AddCircleFilled(GdiPoint c, float r, GdiColor col, int segments) {
    Cmd cc; cc.type = 5; cc.a = c; cc.rounding = r; cc.col = col;
    dl_push(this, cc);
}
void GdiCanvas::AddCircle(GdiPoint c, float r, GdiColor col, int segments, float thickness) {
    Cmd cc; cc.type = 6; cc.a = c; cc.rounding = r; cc.col = col; cc.thickness = thickness;
    dl_push(this, cc);
}
void GdiCanvas::PushClipRect(GdiPoint min, GdiPoint max, bool intersect) {
    clip_stack.push_back({clip_min, clip_max});
    if (intersect) {
        clip_min.x = std::max(clip_min.x, min.x);
        clip_min.y = std::max(clip_min.y, min.y);
        clip_max.x = std::min(clip_max.x, max.x);
        clip_max.y = std::min(clip_max.y, max.y);
    } else {
        clip_min = min; clip_max = max;
    }
}
void GdiCanvas::PopClipRect() {
    if (clip_stack.empty()) return;
    clip_min = clip_stack.back().first;
    clip_max = clip_stack.back().second;
    clip_stack.pop_back();
}
void GdiCanvas::PathArcTo(GdiPoint c, float r, float a0, float a1, int segments) {
    if (segments <= 0) segments = 16;
    for (int i = 0; i <= segments; i++) {
        float t = a0 + (a1 - a0) * (float)i / (float)segments;
        path.push_back(GdiPoint(c.x + cosf(t) * r, c.y + sinf(t) * r));
    }
}
void GdiCanvas::PathStroke(GdiColor col, int flags, float thickness) {
    if (path.size() < 2) { path.clear(); return; }
    Cmd c; c.type = 7; c.col = col; c.thickness = thickness; c.pts = path;
    dl_push(this, c);
    path.clear();
}

} // namespace gdi

#include "gdi_core.inc"
#include "gdi_widgets.inc"
#include "gdi_edits.inc"
#include "gdi_render.inc"
