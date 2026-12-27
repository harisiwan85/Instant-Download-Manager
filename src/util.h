#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <cstdint>
#include <ctime>

namespace util {

std::string utf8(const std::wstring& w);
std::wstring wide(const std::string& s);
std::string lower(std::string s);
std::string upper(std::string s);
std::string trim(const std::string& s);
bool starts_with(const std::string& s, const std::string& p);
bool ends_with(const std::string& s, const std::string& p);
bool iequals(const std::string& a, const std::string& b);
bool icontains(const std::string& hay, const std::string& needle);
std::string replace_all(std::string s, const std::string& from, const std::string& to);
std::vector<std::string> split(const std::string& s, char sep);
std::string join(const std::vector<std::string>& v, const std::string& sep);

std::string fmt_bytes(uint64_t bytes, int decimals = 2);
std::string fmt_speed(double bps);
std::string fmt_time_left(double seconds);
std::string fmt_duration(uint64_t seconds);
std::string fmt_count(uint64_t n);
std::string fmt_date(time_t t);
std::string fmt_clock(time_t t);

std::string url_decode(const std::string& s);
std::string url_encode(const std::string& s);
std::string url_scheme(const std::string& url);
std::string url_host(const std::string& url);
std::string url_path(const std::string& url);
std::string url_filename(const std::string& url);
bool looks_like_domain_url(const std::string& url);
std::string resolve_url(const std::string& base, const std::string& rel);
bool is_http_url(const std::string& s);
bool looks_like_url(const std::string& s);
std::string sanitize_filename(const std::string& name);
std::string base64_encode(const std::string& in);

std::string exe_dir();
std::string app_data_dir();
std::string downloads_dir();
std::string documents_dir();
bool file_exists(const std::string& path);
bool dir_exists(const std::string& path);
bool ensure_dir(const std::string& path);
uint64_t file_size(const std::string& path);
bool delete_file(const std::string& path);
bool move_replace(const std::string& from, const std::string& to);
bool copy_file(const std::string& from, const std::string& to);
std::string unique_path(const std::string& dir, const std::string& name);
std::string path_join(const std::string& a, const std::string& b);
std::string normalize_path(const std::string& p);
std::string path_dirname(const std::string& p);
std::string path_basename(const std::string& p);
std::string path_ext(const std::string& p);
std::string absolute_path(const std::string& p);

std::string clipboard_get();
bool clipboard_set(const std::string& text);
bool open_file(const std::string& path);
bool open_with(const std::string& path);
bool open_folder(const std::string& path);
bool reveal_in_explorer(const std::string& path);
bool delete_to_recycle_bin(const std::string& path);
bool set_startup(bool on);
bool get_startup();
bool system_prefers_dark();
void play_sound(const char* alias);
void notify_shell(const std::string& title, const std::string& body);

std::string browse_folder(HWND owner, const std::string& initial);
std::string browse_open_file(HWND owner, const std::string& title, const wchar_t* filter);
std::string browse_save_file(HWND owner, const std::string& title, const wchar_t* filter, const std::string& default_name);

std::string read_text_file(const std::string& path);
bool write_text_file(const std::string& path, const std::string& data);
std::string escape_field(const std::string& s);
std::string unescape_field(const std::string& s);

} // namespace util
