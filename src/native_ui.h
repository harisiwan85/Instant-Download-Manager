#pragma once
#include <windows.h>
#include <string>
#include <functional>
#include <cstdint>

class App;

namespace native_ui {

// Native Win32 menu bar (HMENU) replacing the custom-drawn menu.
void menu_sync(App& app);
bool menu_command(App& app, UINT id);

// Native modal-style dialog windows (owned by the main window, main loop keeps running).
void open_options(App& app);
void open_add_url(App& app);
void open_confirm(App& app, const std::string& text, std::function<void()> action);
void open_duplicate(App& app, uint64_t id, const std::string& name);
void message(App& app, const std::string& text, const std::string& title, UINT flags);

void open_row_context_menu(App& app, uint64_t row_id, int screen_x, int screen_y);
bool dialog_key(HWND top, WPARAM vk);
void restyle_borders(HWND root);
void activate_owner(HWND owner);
void mark_owner_visibility(HWND owner);
void bring_to_front(HWND hwnd);
void open_file_info(App& app);
void open_properties(App& app, uint64_t id);
void open_find(App& app);
void open_scheduler(App& app);
void open_grabber(App& app);
void open_batch(App& app);
void open_columns(App& app);
void open_statistics(App& app);
void open_language(App& app);
void open_speed_limiter(App& app);
void open_add_torrent(App& app);
void open_queue_name(App& app);
void open_category_edit(App& app);

void wtrace(const char* m);
void render_child_windows(App& app);
HWND find_child_hwnd(int kind, uint64_t id);
void destroy_child_windows();

// Test helpers.
HWND options_hwnd();
void options_set_tab(int tab);
void options_close();
void options_click(int id);
void options_ok();
void close_add_url();
HWND find_dialog(const wchar_t* cls);

} // namespace native_ui
