#pragma once
#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <functional>
#include <cstdint>
#include <cstdarg>
#include <cfloat>

typedef uint32_t GdiColor;
typedef Gdiplus::Bitmap* GdiImage;

struct GdiPoint {
    float x = 0, y = 0;
    GdiPoint() {}
    GdiPoint(float x_, float y_) : x(x_), y(y_) {}
};
struct GdiColorF {
    float x = 0, y = 0, z = 0, w = 0;
    GdiColorF() {}
    GdiColorF(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
};
inline GdiPoint operator+(GdiPoint a, GdiPoint b) { return GdiPoint(a.x + b.x, a.y + b.y); }
inline GdiPoint operator-(GdiPoint a, GdiPoint b) { return GdiPoint(a.x - b.x, a.y - b.y); }
inline GdiPoint operator*(GdiPoint a, float s) { return GdiPoint(a.x * s, a.y * s); }
inline GdiPoint operator/(GdiPoint a, float s) { return GdiPoint(a.x / s, a.y / s); }
inline bool operator==(GdiPoint a, GdiPoint b) { return a.x == b.x && a.y == b.y; }
inline bool operator!=(GdiPoint a, GdiPoint b) { return !(a == b); }

#define GDI_RGBA(r, g, b, a) (((GdiColor)(a) << 24) | ((GdiColor)(b) << 16) | ((GdiColor)(g) << 8) | ((GdiColor)(r)))
#define GDI_RGBA_WHITE GDI_RGBA(255, 255, 255, 255)

struct GdiFont {
    Gdiplus::Font* gdip = nullptr;
    Gdiplus::FontFamily* family = nullptr;
    HFONT hfont = nullptr;
    float px = 18.0f;
    float FontSize = 18.0f;
    float em_px = 13.5f;
    float ascent = 14.0f, descent = 4.0f;
    float cap_top = 3.5f, cap_bot = 14.0f;
    float baseline_off = 14.0f;
    int weight = 400;
    std::wstring face;
    GdiPoint CalcTextSizeA(float size, float max_width, float wrap_width, const char* text_begin, const char* text_end = nullptr) const;
};

namespace gdi {

enum Key {
    Key_None = 0,
    Key_A = 'A', Key_B, Key_C, Key_D, Key_E, Key_F, Key_G, Key_H, Key_I, Key_J, Key_K, Key_L, Key_M,
    Key_N, Key_O, Key_P, Key_Q, Key_R, Key_S, Key_T, Key_U, Key_V, Key_W, Key_X, Key_Y, Key_Z,
    Key_0 = '0', Key_1, Key_2, Key_3, Key_4, Key_5, Key_6, Key_7, Key_8, Key_9,
    Key_Enter = 0x100, Key_Escape, Key_Backspace, Key_Delete, Key_Tab, Key_Space,
    Key_LeftArrow, Key_RightArrow, Key_UpArrow, Key_DownArrow, Key_Home, Key_End,
    Key_PageUp, Key_PageDown, Key_Insert,
    Key_F1, Key_F2, Key_F3, Key_F4, Key_F5, Key_F6, Key_F7, Key_F8, Key_F9, Key_F10, Key_F11, Key_F12,
    Key_Comma, Key_Period, Key_Minus, Key_Equal, Key_Slash, Key_Backslash, Key_Semicolon, Key_Apostrophe,
    Key_LeftBracket, Key_RightBracket, Key_Grave, Key_COUNT = 512
};

enum MouseButton { MouseButton_Left = 0, MouseButton_Right = 1, MouseButton_Middle = 2 };

enum ColIdx {
    Col_Text, Col_TextDisabled, Col_WindowBg, Col_ChildBg, Col_PopupBg, Col_Border, Col_BorderShadow,
    Col_FrameBg, Col_FrameBgHovered, Col_FrameBgActive, Col_TitleBg, Col_TitleBgActive, Col_TitleBgCollapsed,
    Col_MenuBarBg, Col_ScrollbarBg, Col_ScrollbarGrab, Col_ScrollbarGrabHovered, Col_ScrollbarGrabActive,
    Col_CheckMark, Col_SliderGrab, Col_SliderGrabActive, Col_Button, Col_ButtonHovered, Col_ButtonActive,
    Col_Header, Col_HeaderHovered, Col_HeaderActive, Col_Separator, Col_SeparatorHovered, Col_SeparatorActive,
    Col_ResizeGrip, Col_ResizeGripHovered, Col_ResizeGripActive, Col_Tab, Col_TabHovered, Col_TabSelected,
    Col_TabSelectedOverline, Col_TabDimmed, Col_TabDimmedSelected, Col_PlotLines, Col_PlotLinesHovered,
    Col_PlotHistogram, Col_PlotHistogramHovered, Col_TableHeaderBg, Col_TableBorderStrong, Col_TableBorderLight,
    Col_TableRowBg, Col_TableRowBgAlt, Col_TextSelectedBg, Col_DragDropTarget, Col_NavCursor, Col_ModalWindowDimBg,
    Col_COUNT
};

enum StyleVar {
    Var_Alpha, Var_WindowPadding, Var_WindowRounding, Var_WindowBorderSize, Var_WindowMinSize,
    Var_ChildRounding, Var_ChildBorderSize, Var_PopupRounding, Var_PopupBorderSize, Var_FramePadding,
    Var_FrameRounding, Var_FrameBorderSize, Var_ItemSpacing, Var_ItemInnerSpacing, Var_CellPadding,
    Var_ScrollbarSize, Var_ScrollbarRounding, Var_GrabMinSize, Var_GrabRounding, Var_TabRounding, Var_DisabledAlpha
};

enum WinFlags {
    Win_None = 0,
    Win_NoTitleBar = 1 << 0,
    Win_NoResize = 1 << 1,
    Win_NoMove = 1 << 2,
    Win_NoScrollbar = 1 << 3,
    Win_NoScrollWithMouse = 1 << 4,
    Win_NoCollapse = 1 << 5,
    Win_AlwaysAutoResize = 1 << 6,
    Win_NoDecoration = 1 << 7,
    Win_NoSavedSettings = 1 << 8,
    Win_NoBringToFrontOnFocus = 1 << 9,
    Win_MenuBar = 1 << 10
};

enum TableFlags {
    Table_None = 0,
    Table_RowBg = 1 << 0,
    Table_Borders = 1 << 1,
    Table_BordersInnerH = 1 << 2,
    Table_BordersInnerV = 1 << 3,
    Table_BordersOuter = 1 << 4,
    Table_ScrollY = 1 << 5,
    Table_SizingFixedFit = 1 << 6
};

enum TableColumnFlags {
    ColFlag_None = 0,
    ColFlag_WidthFixed = 1 << 0,
    ColFlag_WidthStretch = 1 << 1
};

enum InputFlags {
    Input_None = 0,
    Input_Password = 1 << 0,
    Input_ReadOnly = 1 << 1,
    Input_EnterReturnsTrue = 1 << 2,
    Input_AutoSelectAll = 1 << 3
};

enum SelectFlags {
    Select_None = 0,
    Select_SpanAllColumns = 1 << 0,
    Select_AllowDoubleClick = 1 << 1
};

enum ComboFlags { Combo_None = 0, Combo_HeightLarge = 1 << 0 };
enum HoverFlags { Hover_None = 0, Hover_DelayShort = 1 << 0 };
enum Cond { Cond_None = 0, Cond_Always = 1 << 0, Cond_FirstUseEver = 1 << 1, Cond_Appearing = 1 << 2 };
enum DrawFlags { Draw_RoundCornersTop = 1 << 0 };
enum MouseCursor { MouseCursor_Arrow = 0, MouseCursor_ResizeEW = 1, MouseCursor_Hand = 2 };

struct GdiTheme {
    GdiColorF Colors[Col_COUNT];
    GdiPoint WindowPadding{10, 10};
    GdiPoint FramePadding{10, 6};
    GdiPoint ItemSpacing{8, 7};
    GdiPoint ItemInnerSpacing{6, 5};
    GdiPoint CellPadding{6, 4};
    float WindowRounding = 0.0f;
    float ChildRounding = 6.0f;
    float FrameRounding = 5.0f;
    float PopupRounding = 8.0f;
    float ScrollbarRounding = 6.0f;
    float GrabRounding = 5.0f;
    float TabRounding = 5.0f;
    float WindowBorderSize = 0.0f;
    float ChildBorderSize = 1.0f;
    float FrameBorderSize = 1.0f;
    float PopupBorderSize = 1.0f;
    float ScrollbarSize = 12.0f;
    float GrabMinSize = 10.0f;
    float DisabledAlpha = 0.55f;
};

struct GdiInputState {
    GdiPoint DisplaySize;
    GdiPoint MousePos{-FLT_MAX, -FLT_MAX};
    bool MouseDown[3]{};
    bool MouseClicked[3]{};
    bool MouseReleased[3]{};
    bool MouseDoubleClicked[3]{};
    float MouseWheel = 0.0f;
    bool KeyCtrl = false, KeyShift = false, KeyAlt = false;
    bool WantTextInput = false;
    float DeltaTime = 0.016f;
    bool KeysDown[Key_COUNT]{};
    bool KeysPressed[Key_COUNT]{};
    void AddMousePosEvent(float x, float y);
    void AddKeyEvent(int key, bool down);
};

struct GdiViewport { GdiPoint Pos{0, 0}; GdiPoint Size{0, 0}; };
struct GdiWindowRect { GdiPoint Pos; GdiPoint Size; };

struct GdiCanvas {
    struct Cmd;
    void* ctx = nullptr;
    std::vector<Cmd>* out = nullptr;
    GdiPoint clip_min, clip_max;
    std::vector<std::pair<GdiPoint, GdiPoint>> clip_stack;
    std::vector<GdiPoint> path;
    void AddRectFilled(GdiPoint a, GdiPoint b, GdiColor col, float rounding = 0.0f, int flags = 0);
    void AddRect(GdiPoint a, GdiPoint b, GdiColor col, float rounding = 0.0f, int flags = 0, float thickness = 1.0f);
    void AddLine(GdiPoint a, GdiPoint b, GdiColor col, float thickness = 1.0f);
    void AddText(GdiFont* font, float size, GdiPoint pos, GdiColor col, const char* text, const char* text_end = nullptr, float wrap_width = 0.0f, const GdiColorF* clip = nullptr);
    void AddText(GdiPoint pos, GdiColor col, const char* text, const char* text_end = nullptr);
    void AddText(GdiFont* font, GdiPoint pos, GdiColor col, const char* text, const char* text_end = nullptr);
    void AddImage(GdiImage tex, GdiPoint a, GdiPoint b, GdiPoint uv0 = GdiPoint(0, 0), GdiPoint uv1 = GdiPoint(1, 1), GdiColor tint = GDI_RGBA_WHITE);
    void AddCircleFilled(GdiPoint c, float r, GdiColor col, int segments = 0);
    void AddCircle(GdiPoint c, float r, GdiColor col, int segments = 0, float thickness = 1.0f);
    void PushClipRect(GdiPoint min, GdiPoint max, bool intersect = true);
    void PopClipRect();
    void PathArcTo(GdiPoint c, float r, float a0, float a1, int segments = 0);
    void PathStroke(GdiColor col, int flags = 0, float thickness = 1.0f);
};

// context / frame
void* CreateContext();
void DestroyContext(void* ctx);
void SetContext(void* ctx);
void* CurrentContext();
void BeginFrame();
void EndFrame();
void CommitTheme();
GdiInputState& Input();
GdiTheme& Theme();
GdiViewport* MainViewport();
double Now();
void SetFonts(GdiFont* ui_font, GdiFont* small_font, GdiFont* semibold_font, GdiFont* bold_font, GdiFont* title_font, GdiFont* h1_font, GdiFont* mono_font, GdiFont* icons_font);

// panels
void SetPanelPos(GdiPoint pos, int cond = 0, GdiPoint pivot = GdiPoint(0, 0));
void SetPanelSize(GdiPoint size, int cond = 0);
bool BeginPanel(const char* name, bool* open = nullptr, int flags = 0);
void EndPanel();
void MovePanel(GdiPoint pos);
bool BeginGroup(const char* id, GdiPoint size = GdiPoint(0, 0), bool border = false, int flags = 0);
void EndGroup();
bool BeginPopup(const char* id);
bool BeginDialog(const char* id, bool* open = nullptr, int flags = 0);
void EndPopup();
void OpenPopup(const char* id);
void ClosePopup();
bool IsPopupOpen(const char* id);
bool BeginMenuBar();
void EndMenuBar();
bool BeginMenu(const char* label, bool enabled = true);
void EndMenu();
bool MenuItem(const char* label, const char* shortcut = nullptr, bool* selected = nullptr, bool enabled = true);
bool MenuItem(const char* label, const char* shortcut, bool selected, bool enabled = true);
bool BeginCombo(const char* label, const char* preview_value, int flags = 0);
void EndCombo();
bool BeginTooltip();
void EndTooltip();
void SetTooltip(const char* fmt, ...);
GdiWindowRect* FindPanel(const char* name);

// layout
void SameRow(float offset_from_start_x = 0.0f, float spacing = -1.0f);
void AddSpace();
void Reserve(GdiPoint size);
void Divider();
void AlignText();
void SetPos(GdiPoint pos);
void SetPosX(float x);
void SetScreenPos(GdiPoint pos);
GdiPoint GetScreenPos();
GdiPoint GetPos();
float GetPosY();
GdiPoint GetPanelPos();
float GetPanelWidth();
float GetPanelHeight();
GdiPoint GetAvail();
void SetItemWidth(float w);
void SetScroll(float y);
void PushWrap(float wrap_local_pos_x = 0.0f);
void PopWrap();

// text
void Label(const char* text, const char* text_end = nullptr);
void LabelFmt(const char* fmt, ...);
void LabelWrapped(const char* fmt, ...);
void LabelDisabled(const char* fmt, ...);
GdiPoint MeasureText(const char* text, const char* text_end = nullptr, bool hide_text_after_double_hash = false, float wrap_width = -1.0f);
void PushFont(GdiFont* font);
void PopFont();
GdiFont* CurrentFont();
float CurrentFontSize();

// canvas
GdiCanvas* Canvas();

// widgets
bool Button(const char* label, GdiPoint size = GdiPoint(0, 0));
bool HitArea(const char* id, GdiPoint size);
bool ListItem(const char* label, bool selected = false, int flags = 0, GdiPoint size = GdiPoint(0, 0));
bool Checkbox(const char* label, bool* v);
bool Radio(const char* label, bool active);
bool Edit(const char* label, std::string* str, int flags = 0);
bool EditHint(const char* label, const char* hint, std::string* str, int flags = 0);
bool EditMultiline(const char* label, std::string* str, GdiPoint size = GdiPoint(0, 0), int flags = 0);
bool EditInt(const char* label, int* v, int step = 1, int step_fast = 100);
bool EditDouble(const char* label, double* v, double step = 0.1, double step_fast = 1.0, const char* format = "%.2f");
void DrawImage(GdiImage tex, GdiPoint size, GdiPoint uv0 = GdiPoint(0, 0), GdiPoint uv1 = GdiPoint(1, 1));

// tables
bool BeginTable(const char* id, int columns, int flags = 0, GdiPoint outer_size = GdiPoint(0, 0));
void TableColumn(const char* label, int flags = 0, float init_width_or_weight = 0.0f);
void TableHeader();
void TableRow();
bool TableCell(int col);
void EndTable();

// ids / disabled / theme stacks
void PushId(const char* id);
void PushId(int id);
void PopId();
void BeginDisabled(bool disabled = true);
void EndDisabled();
void PushColor(int idx, GdiColorF col);
void PushColor(int idx, GdiColor col);
void PopColor(int count = 1);
void PushTheme(int idx, float val);
void PushTheme(int idx, GdiPoint val);
void PopTheme(int count = 1);

// item queries
bool IsHovered(int flags = 0);
bool IsClicked(int button = 0);
bool IsActive();
bool IsEdited();
bool IsDeactivated();
GdiPoint ItemMin();
GdiPoint ItemMax();
void SetDefaultFocus();
void FocusNext(int offset = 0);

// input
bool KeyPressed(int key, bool repeat = true);
bool MouseClicked(int button);
bool MouseDown(int button);
bool MouseDragging(int button, float lock_threshold = -1.0f);
bool MouseDoubleClicked(int button);
void SetCursorShape(int cursor);

// color
GdiColorF ToColorF(GdiColor col);
GdiColor ToColor(GdiColorF col);

// fonts / images
GdiFont* CreateFont(const wchar_t* face, float px, int weight);
void DestroyFont(GdiFont* f);
GdiImage LoadImageResource(const wchar_t* name);
GdiImage LoadImageFile(const wchar_t* path);
void FreeImage(GdiImage tex);
int ImageWidth(GdiImage tex);
int ImageHeight(GdiImage tex);

// window host
struct GdiWindow;
GdiWindow* CreateGdiWindow(HINSTANCE hInst, const wchar_t* cls, const wchar_t* title, DWORD style, DWORD exstyle, HWND parent, int x, int y, int w, int h, WNDPROC wndproc);
void DestroyGdiWindow(GdiWindow* w);
GdiWindow* WindowFromHwnd(HWND hwnd);
bool HandleMessage(GdiWindow* w, HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
void BeginWindowFrame(GdiWindow* w);
void EndWindowFrame(GdiWindow* w);
void SetFrameCallback(void (*fn)());
void SetPresent(GdiWindow* w, bool on);
bool NeedsPresent(GdiWindow* w);
bool CaptureWindow(GdiWindow* w, const std::string& path);
void SetRenderCallback(GdiWindow* w, std::function<void()> cb);
void SetCloseCallback(GdiWindow* w, std::function<void()> cb);
void SetUserData(GdiWindow* w, void* data);
void* GetUserData(GdiWindow* w);
HWND Hwnd(GdiWindow* w);
void Invalidate(GdiWindow* w);
void Resize(GdiWindow* w, int cw, int ch);
void SetTitle(GdiWindow* w, const std::wstring& title);
void SetDpi(GdiWindow* w, float scale);
void SetWindowFonts(GdiWindow* w, GdiFont* ui_font, GdiFont* small_font, GdiFont* semibold_font, GdiFont* bold_font, GdiFont* title_font, GdiFont* h1_font, GdiFont* mono_font, GdiFont* icons_font);

} // namespace gdi

using GdiCanvas = gdi::GdiCanvas;
using GdiInputState = gdi::GdiInputState;
using GdiTheme = gdi::GdiTheme;
using GdiViewport = gdi::GdiViewport;
using GdiWindowRect = gdi::GdiWindowRect;

// global aliases for enum constants
constexpr int GdiKey_Escape = gdi::Key_Escape;
constexpr int GdiKey_Enter = gdi::Key_Enter;
constexpr int GdiKey_Backspace = gdi::Key_Backspace;
constexpr int GdiKey_Delete = gdi::Key_Delete;
constexpr int GdiKey_Tab = gdi::Key_Tab;
constexpr int GdiKey_Space = gdi::Key_Space;
constexpr int GdiKey_LeftArrow = gdi::Key_LeftArrow;
constexpr int GdiKey_RightArrow = gdi::Key_RightArrow;
constexpr int GdiKey_UpArrow = gdi::Key_UpArrow;
constexpr int GdiKey_DownArrow = gdi::Key_DownArrow;
constexpr int GdiKey_Home = gdi::Key_Home;
constexpr int GdiKey_End = gdi::Key_End;
constexpr int GdiKey_A = gdi::Key_A;
constexpr int GdiKey_C = gdi::Key_C;
constexpr int GdiKey_F = gdi::Key_F;
constexpr int GdiKey_F3 = gdi::Key_F3;
constexpr int GdiKey_N = gdi::Key_N;
constexpr int GdiKey_O = gdi::Key_O;
constexpr int GdiKey_P = gdi::Key_P;
constexpr int GdiKey_V = gdi::Key_V;
constexpr int GdiKey_X = gdi::Key_X;
constexpr int GdiMouse_Left = gdi::MouseButton_Left;
constexpr int GdiMouse_Right = gdi::MouseButton_Right;
constexpr int GdiMouse_Middle = gdi::MouseButton_Middle;
constexpr int GdiCursor_ResizeEW = gdi::MouseCursor_ResizeEW;
constexpr int GdiCursor_Hand = gdi::MouseCursor_Hand;
constexpr int GdiColor_Text = gdi::Col_Text;
constexpr int GdiColor_TextDisabled = gdi::Col_TextDisabled;
constexpr int GdiColor_WindowBg = gdi::Col_WindowBg;
constexpr int GdiColor_ChildBg = gdi::Col_ChildBg;
constexpr int GdiColor_PopupBg = gdi::Col_PopupBg;
constexpr int GdiColor_Border = gdi::Col_Border;
constexpr int GdiColor_BorderShadow = gdi::Col_BorderShadow;
constexpr int GdiColor_FrameBg = gdi::Col_FrameBg;
constexpr int GdiColor_FrameBgHovered = gdi::Col_FrameBgHovered;
constexpr int GdiColor_FrameBgActive = gdi::Col_FrameBgActive;
constexpr int GdiColor_TitleBg = gdi::Col_TitleBg;
constexpr int GdiColor_TitleBgActive = gdi::Col_TitleBgActive;
constexpr int GdiColor_TitleBgCollapsed = gdi::Col_TitleBgCollapsed;
constexpr int GdiColor_MenuBarBg = gdi::Col_MenuBarBg;
constexpr int GdiColor_ScrollbarBg = gdi::Col_ScrollbarBg;
constexpr int GdiColor_ScrollbarGrab = gdi::Col_ScrollbarGrab;
constexpr int GdiColor_ScrollbarGrabHovered = gdi::Col_ScrollbarGrabHovered;
constexpr int GdiColor_ScrollbarGrabActive = gdi::Col_ScrollbarGrabActive;
constexpr int GdiColor_CheckMark = gdi::Col_CheckMark;
constexpr int GdiColor_SliderGrab = gdi::Col_SliderGrab;
constexpr int GdiColor_SliderGrabActive = gdi::Col_SliderGrabActive;
constexpr int GdiColor_Button = gdi::Col_Button;
constexpr int GdiColor_ButtonHovered = gdi::Col_ButtonHovered;
constexpr int GdiColor_ButtonActive = gdi::Col_ButtonActive;
constexpr int GdiColor_Header = gdi::Col_Header;
constexpr int GdiColor_HeaderHovered = gdi::Col_HeaderHovered;
constexpr int GdiColor_HeaderActive = gdi::Col_HeaderActive;
constexpr int GdiColor_Separator = gdi::Col_Separator;
constexpr int GdiColor_SeparatorHovered = gdi::Col_SeparatorHovered;
constexpr int GdiColor_SeparatorActive = gdi::Col_SeparatorActive;
constexpr int GdiColor_ResizeGrip = gdi::Col_ResizeGrip;
constexpr int GdiColor_ResizeGripHovered = gdi::Col_ResizeGripHovered;
constexpr int GdiColor_ResizeGripActive = gdi::Col_ResizeGripActive;
constexpr int GdiColor_Tab = gdi::Col_Tab;
constexpr int GdiColor_TabHovered = gdi::Col_TabHovered;
constexpr int GdiColor_TabSelected = gdi::Col_TabSelected;
constexpr int GdiColor_TabSelectedOverline = gdi::Col_TabSelectedOverline;
constexpr int GdiColor_TabDimmed = gdi::Col_TabDimmed;
constexpr int GdiColor_TabDimmedSelected = gdi::Col_TabDimmedSelected;
constexpr int GdiColor_PlotLines = gdi::Col_PlotLines;
constexpr int GdiColor_PlotLinesHovered = gdi::Col_PlotLinesHovered;
constexpr int GdiColor_PlotHistogram = gdi::Col_PlotHistogram;
constexpr int GdiColor_PlotHistogramHovered = gdi::Col_PlotHistogramHovered;
constexpr int GdiColor_TableHeaderBg = gdi::Col_TableHeaderBg;
constexpr int GdiColor_TableBorderStrong = gdi::Col_TableBorderStrong;
constexpr int GdiColor_TableBorderLight = gdi::Col_TableBorderLight;
constexpr int GdiColor_TableRowBg = gdi::Col_TableRowBg;
constexpr int GdiColor_TableRowBgAlt = gdi::Col_TableRowBgAlt;
constexpr int GdiColor_TextSelectedBg = gdi::Col_TextSelectedBg;
constexpr int GdiColor_DragDropTarget = gdi::Col_DragDropTarget;
constexpr int GdiColor_NavCursor = gdi::Col_NavCursor;
constexpr int GdiColor_ModalWindowDimBg = gdi::Col_ModalWindowDimBg;
constexpr int GdiVar_WindowPadding = gdi::Var_WindowPadding;
constexpr int GdiVar_WindowRounding = gdi::Var_WindowRounding;
constexpr int GdiVar_WindowBorderSize = gdi::Var_WindowBorderSize;
constexpr int GdiVar_ChildRounding = gdi::Var_ChildRounding;
constexpr int GdiVar_ChildBorderSize = gdi::Var_ChildBorderSize;
constexpr int GdiVar_PopupRounding = gdi::Var_PopupRounding;
constexpr int GdiVar_PopupBorderSize = gdi::Var_PopupBorderSize;
constexpr int GdiVar_FramePadding = gdi::Var_FramePadding;
constexpr int GdiVar_FrameRounding = gdi::Var_FrameRounding;
constexpr int GdiVar_FrameBorderSize = gdi::Var_FrameBorderSize;
constexpr int GdiVar_ItemSpacing = gdi::Var_ItemSpacing;
constexpr int GdiVar_ItemInnerSpacing = gdi::Var_ItemInnerSpacing;
constexpr int GdiVar_CellPadding = gdi::Var_CellPadding;
constexpr int GdiVar_ScrollbarSize = gdi::Var_ScrollbarSize;
constexpr int GdiVar_DisabledAlpha = gdi::Var_DisabledAlpha;
constexpr int GdiWin_NoTitleBar = gdi::Win_NoTitleBar;
constexpr int GdiWin_NoResize = gdi::Win_NoResize;
constexpr int GdiWin_NoMove = gdi::Win_NoMove;
constexpr int GdiWin_NoScrollbar = gdi::Win_NoScrollbar;
constexpr int GdiWin_NoScrollWithMouse = gdi::Win_NoScrollWithMouse;
constexpr int GdiWin_NoCollapse = gdi::Win_NoCollapse;
constexpr int GdiWin_AlwaysAutoResize = gdi::Win_AlwaysAutoResize;
constexpr int GdiWin_NoDecoration = gdi::Win_NoDecoration;
constexpr int GdiWin_NoSavedSettings = gdi::Win_NoSavedSettings;
constexpr int GdiWin_NoBringToFrontOnFocus = gdi::Win_NoBringToFrontOnFocus;
constexpr int GdiWin_MenuBar = gdi::Win_MenuBar;
constexpr int GdiTable_RowBg = gdi::Table_RowBg;
constexpr int GdiTable_Borders = gdi::Table_Borders;
constexpr int GdiTable_BordersInnerH = gdi::Table_BordersInnerH;
constexpr int GdiTable_ScrollY = gdi::Table_ScrollY;
constexpr int GdiColFlag_WidthFixed = gdi::ColFlag_WidthFixed;
constexpr int GdiColFlag_WidthStretch = gdi::ColFlag_WidthStretch;
constexpr int GdiEdit_Password = gdi::Input_Password;
constexpr int GdiEdit_ReadOnly = gdi::Input_ReadOnly;
constexpr int GdiEdit_EnterReturnsTrue = gdi::Input_EnterReturnsTrue;
constexpr int GdiSelect_SpanAllColumns = gdi::Select_SpanAllColumns;
constexpr int GdiSelect_AllowDoubleClick = gdi::Select_AllowDoubleClick;
constexpr int GdiCombo_HeightLarge = gdi::Combo_HeightLarge;
constexpr int GdiHover_DelayShort = gdi::Hover_DelayShort;
constexpr int GdiCond_Always = gdi::Cond_Always;
constexpr int GdiCond_FirstUseEver = gdi::Cond_FirstUseEver;
constexpr int GdiCond_Appearing = gdi::Cond_Appearing;
constexpr int GdiDraw_RoundCornersTop = gdi::Draw_RoundCornersTop;
