#include "util.h"
#include <shlobj.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <sstream>

namespace util {

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

std::string lower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}
std::string upper(std::string s) {
    for (auto& c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    return s;
}
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ') a++;
    while (b > a && (unsigned char)s[b - 1] <= ' ') b--;
    return s.substr(a, b - a);
}
bool starts_with(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}
bool ends_with(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}
bool iequals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}
bool icontains(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    return lower(hay).find(lower(needle)) != std::string::npos;
}
std::string replace_all(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}
std::string join(const std::vector<std::string>& v, const std::string& sep) {
    std::string out;
    for (size_t i = 0; i < v.size(); i++) {
        if (i) out += sep;
        out += v[i];
    }
    return out;
}

std::string fmt_bytes(uint64_t bytes, int decimals) {
    static const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double v = (double)bytes;
    int u = 0;
    while (v >= 1024.0 && u < 4) { v /= 1024.0; u++; }
    char buf[64];
    if (u == 0) snprintf(buf, sizeof(buf), "%.0f %s", v, units[u]);
    else snprintf(buf, sizeof(buf), "%.*f %s", decimals, v, units[u]);
    return buf;
}

std::string fmt_speed(double bps) {
    if (bps < 0.5) return "";
    static const char* units[] = {"B/sec", "KB/sec", "MB/sec", "GB/sec"};
    double v = bps;
    int u = 0;
    while (v >= 1024.0 && u < 3) { v /= 1024.0; u++; }
    char buf[64];
    if (u == 0) snprintf(buf, sizeof(buf), "%.0f %s", v, units[u]);
    else snprintf(buf, sizeof(buf), "%.3f %s", v, units[u]);
    return buf;
}

std::string fmt_time_left(double seconds) {
    if (seconds < 0 || seconds > 1e12 || std::isnan(seconds) || std::isinf(seconds)) return "";
    uint64_t s = (uint64_t)(seconds + 0.5);
    char buf[96];
    if (s >= 86400) {
        uint64_t d = s / 86400, h = (s % 86400) / 3600;
        snprintf(buf, sizeof(buf), "%llu day%s %llu hr", (unsigned long long)d, d == 1 ? "" : "s", (unsigned long long)h);
    } else if (s >= 3600) {
        uint64_t h = s / 3600, m = (s % 3600) / 60;
        snprintf(buf, sizeof(buf), "%llu hr %llu min", (unsigned long long)h, (unsigned long long)m);
    } else if (s >= 60) {
        uint64_t m = s / 60, sec = s % 60;
        snprintf(buf, sizeof(buf), "%llu min %llu sec", (unsigned long long)m, (unsigned long long)sec);
    } else {
        snprintf(buf, sizeof(buf), "%llu sec", (unsigned long long)s);
    }
    return buf;
}

std::string fmt_duration(uint64_t seconds) {
    char buf[64];
    uint64_t h = seconds / 3600, m = (seconds % 3600) / 60, s = seconds % 60;
    if (h) snprintf(buf, sizeof(buf), "%llu:%02llu:%02llu", (unsigned long long)h, (unsigned long long)m, (unsigned long long)s);
    else snprintf(buf, sizeof(buf), "%llu:%02llu", (unsigned long long)m, (unsigned long long)s);
    return buf;
}

std::string fmt_count(uint64_t n) {
    std::string s = std::to_string(n);
    std::string out;
    int c = 0;
    for (int i = (int)s.size() - 1; i >= 0; i--) {
        out.push_back(s[i]);
        if (++c % 3 == 0 && i > 0) out.push_back(',');
    }
    std::reverse(out.begin(), out.end());
    return out;
}

std::string fmt_date(time_t t) {
    if (t == 0) return "";
    struct tm tmv;
    localtime_s(&tmv, &t);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tmv);
    return buf;
}
std::string fmt_clock(time_t t) {
    struct tm tmv;
    localtime_s(&tmv, &t);
    char buf[32];
    strftime(buf, sizeof(buf), "%H:%M:%S", &tmv);
    return buf;
}

std::string url_decode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            int a = hex(s[i + 1]), b = hex(s[i + 2]);
            if (a >= 0 && b >= 0) { out.push_back((char)(a * 16 + b)); i += 2; continue; }
        }
        if (s[i] == '+') out.push_back(' ');
        else out.push_back(s[i]);
    }
    return out;
}
std::string url_encode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') out.push_back((char)c);
        else { out.push_back('%'); out.push_back(hex[c >> 4]); out.push_back(hex[c & 15]); }
    }
    return out;
}
std::string url_scheme(const std::string& url) {
    auto p = url.find("://");
    if (p == std::string::npos) return "";
    return lower(url.substr(0, p));
}
std::string url_host(const std::string& url) {
    auto p = url.find("://");
    if (p == std::string::npos) return "";
    size_t a = p + 3;
    size_t b = url.find_first_of("/?#", a);
    std::string host = url.substr(a, b == std::string::npos ? std::string::npos : b - a);
    auto at = host.rfind('@');
    if (at != std::string::npos) host = host.substr(at + 1);
    auto colon = host.rfind(':');
    if (colon != std::string::npos && host.find(']') == std::string::npos) host = host.substr(0, colon);
    return host;
}
std::string url_path(const std::string& url) {
    auto p = url.find("://");
    if (p == std::string::npos) return "";
    size_t a = url.find_first_of("/?#", p + 3);
    if (a == std::string::npos || url[a] != '/') return "";
    size_t b = url.find_first_of("?#", a);
    return url.substr(a, b == std::string::npos ? std::string::npos : b - a);
}

bool looks_like_domain_url(const std::string& url) {
    std::string path = url_path(url);
    while (!path.empty() && path.back() == '/') path.pop_back();
    auto slash = path.rfind('/');
    std::string name = lower(url_decode(slash == std::string::npos ? path : path.substr(slash + 1)));
    auto dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0) return false;
    std::string ext = name.substr(dot + 1);
    if (ext.empty()) return false;
    static const char* tlds[] = {"com","net","org","edu","gov","mil","int","info","biz","name","pro","app","dev","io","co","ai","id","web","site","online","store","shop","tech","cloud","xyz","me","tv","us","uk","ca","au","de","fr","jp","cn","in","sg","my","ru","br","nl","eu","asia","mobi","travel","news","blog","page","live","link","email","design","space","world","today","life","group","team","digital","studio","agency","software","systems","solutions","network","media","health","finance","money","market","watch","video","music","photo","host","hosting","domain","website","website","email","click","shop","wiki","work","zone","top","vip","club","pro","art","run","chat","fun","help","host","lol","mom","dad","icu","buzz","monster","quest","rest","cam","tube","sex","porn","win","bid","loan","date","review","trade","science","party","racing","cricket","fyi","one","two","plus","moe","best","new","now","today","software","me","dev","so","ee","to","cc","tv"
    };
    for (auto* t : tlds) if (ext == t) return true;
    return false;
}

std::string url_filename(const std::string& url) {
    std::string path = url_path(url);
    while (!path.empty() && path.back() == '/') path.pop_back();
    auto slash = path.rfind('/');
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    name = url_decode(name);
    name = sanitize_filename(name);
    if (name.empty()) name = "download";
    return name;
}
std::string resolve_url(const std::string& base, const std::string& rel) {
    std::string r = trim(rel);
    if (r.empty()) return "";
    if (starts_with(r, "http://") || starts_with(r, "https://")) return r;
    auto p = base.find("://");
    if (p == std::string::npos) return r;
    std::string scheme = base.substr(0, p);
    size_t host_start = p + 3;
    size_t host_end = base.find_first_of("/?#", host_start);
    std::string origin = base.substr(0, host_end == std::string::npos ? base.size() : host_end);
    if (starts_with(r, "//")) return scheme + ":" + r;
    if (starts_with(r, "/")) return origin + r;
    if (starts_with(r, "?")) {
        std::string path = url_path(base);
        return origin + (path.empty() ? "/" : path) + r;
    }
    if (starts_with(r, "#")) return "";
    std::string path = url_path(base);
    auto slash = path.rfind('/');
    std::string dir = slash == std::string::npos ? "/" : path.substr(0, slash + 1);
    std::string full = dir + r;
    // normalize . and ..
    std::vector<std::string> parts;
    for (auto& seg : split(full, '/')) {
        if (seg == "." || seg.empty()) continue;
        if (seg == "..") { if (!parts.empty()) parts.pop_back(); continue; }
        parts.push_back(seg);
    }
    std::string norm = "/";
    for (size_t i = 0; i < parts.size(); i++) { if (i) norm += "/"; norm += parts[i]; }
    return origin + norm;
}
bool is_http_url(const std::string& s) {
    std::string l = lower(trim(s));
    return starts_with(l, "http://") || starts_with(l, "https://");
}
bool looks_like_url(const std::string& s) {
    std::string t = trim(s);
    if (t.size() < 8 || t.find(' ') != std::string::npos) return false;
    return is_http_url(t) || starts_with(lower(t), "ftp://") || starts_with(lower(t), "magnet:?");
}
std::string sanitize_filename(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (c < 32 || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*') out.push_back('_');
        else out.push_back((char)c);
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    while (!out.empty() && (out.front() == ' ' || out.front() == '.')) out.erase(out.begin());
    if (out.empty()) out = "download";
    static const char* reserved[] = {"CON","PRN","AUX","NUL","COM1","COM2","COM3","COM4","COM5","COM6","COM7","COM8","COM9","LPT1","LPT2","LPT3","LPT4","LPT5","LPT6","LPT7","LPT8","LPT9"};
    std::string stem = out;
    auto dot = stem.find('.');
    if (dot != std::string::npos) stem = stem.substr(0, dot);
    for (auto r : reserved) if (iequals(stem, r)) { out = "_" + out; break; }
    if (out.size() > 200) {
        auto dot2 = out.rfind('.');
        std::string ext = (dot2 != std::string::npos && out.size() - dot2 <= 16) ? out.substr(dot2) : "";
        out = out.substr(0, 200 - ext.size()) + ext;
    }
    return out;
}
std::string base64_encode(const std::string& in) {
    static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, valb = -6;
    for (unsigned char c : in) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) { out.push_back(tbl[(val >> valb) & 0x3F]); valb -= 6; }
    }
    if (valb > -6) out.push_back(tbl[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

std::string exe_dir() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    std::wstring w(buf, n);
    auto p = w.find_last_of(L"\\/");
    if (p != std::wstring::npos) w = w.substr(0, p);
    return utf8(w);
}
std::string app_data_dir() {
    wchar_t envbuf[MAX_PATH * 2];
    DWORD en = GetEnvironmentVariableW(L"IDM_DATA_DIR", envbuf, MAX_PATH * 2);
    if (en > 0 && en < MAX_PATH * 2) {
        std::string out = utf8(std::wstring(envbuf, en));
        ensure_dir(out);
        return out;
    }
    wchar_t* p = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &p)) && p) {
        out = utf8(p) + "\\InstantDownloadManager";
        CoTaskMemFree(p);
    } else {
        out = exe_dir() + "\\data";
    }
    ensure_dir(out);
    return out;
}
std::string downloads_dir() {
    wchar_t* p = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &p)) && p) {
        out = utf8(p);
        CoTaskMemFree(p);
    } else {
        out = exe_dir() + "\\Downloads";
    }
    return out;
}
std::string documents_dir() {
    wchar_t* p = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &p)) && p) {
        out = utf8(p);
        CoTaskMemFree(p);
    } else out = exe_dir();
    return out;
}
bool file_exists(const std::string& path) {
    DWORD a = GetFileAttributesW(wide(path).c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool dir_exists(const std::string& path) {
    DWORD a = GetFileAttributesW(wide(path).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
bool ensure_dir(const std::string& path) {
    if (path.empty()) return false;
    if (dir_exists(path)) return true;
    std::string parent = path_dirname(path);
    if (!parent.empty() && parent != path && !dir_exists(parent)) ensure_dir(parent);
    return CreateDirectoryW(wide(path).c_str(), nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
}
uint64_t file_size(const std::string& path) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(wide(path).c_str(), GetFileExInfoStandard, &d)) return 0;
    return ((uint64_t)d.nFileSizeHigh << 32) | d.nFileSizeLow;
}
bool delete_file(const std::string& path) {
    if (DeleteFileW(wide(path).c_str())) return true;
    SetFileAttributesW(wide(path).c_str(), FILE_ATTRIBUTE_NORMAL);
    return DeleteFileW(wide(path).c_str()) != 0;
}
bool move_replace(const std::string& from, const std::string& to) {
    return MoveFileExW(wide(from).c_str(), wide(to).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}
bool copy_file(const std::string& from, const std::string& to) {
    return CopyFileW(wide(from).c_str(), wide(to).c_str(), FALSE) != 0;
}
std::string normalize_path(const std::string& p) {
    std::string s = trim(p);
    if (s.empty()) return s;
    std::string out;
    bool unc = s.size() >= 2 && (s[0] == '\\' || s[0] == '/') && (s[1] == '\\' || s[1] == '/');
    size_t i = 0;
    bool prev_sep = false;
    if (unc) { out = "\\\\"; i = 2; prev_sep = true; }
    for (; i < s.size(); i++) {
        char c = s[i];
        if (c == '\\' || c == '/') {
            if (!prev_sep) { out += '\\'; prev_sep = true; }
        } else {
            out += c;
            prev_sep = false;
        }
    }
    return out;
}
std::string path_join(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    if (a.back() == '\\' || a.back() == '/') return a + b;
    return a + "\\" + b;
}
std::string path_dirname(const std::string& p) {
    auto pos = p.find_last_of("\\/");
    if (pos == std::string::npos) return "";
    if (pos == 2 && p[1] == ':') return p.substr(0, 3);
    return p.substr(0, pos);
}
std::string path_basename(const std::string& p) {
    auto pos = p.find_last_of("\\/");
    return pos == std::string::npos ? p : p.substr(pos + 1);
}
std::string path_ext(const std::string& p) {
    std::string b = path_basename(p);
    auto pos = b.rfind('.');
    if (pos == std::string::npos || pos == 0) return "";
    return lower(b.substr(pos + 1));
}
std::string unique_path(const std::string& dir, const std::string& name) {
    std::string p = path_join(dir, name);
    if (!file_exists(p) && !dir_exists(p)) return p;
    auto dot = name.rfind('.');
    std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
    std::string ext = dot == std::string::npos ? "" : name.substr(dot);
    for (int i = 1; i < 10000; i++) {
        std::string cand = path_join(dir, stem + " (" + std::to_string(i) + ")" + ext);
        if (!file_exists(cand) && !dir_exists(cand)) return cand;
    }
    return p;
}
std::string absolute_path(const std::string& p) {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetFullPathNameW(wide(p).c_str(), MAX_PATH * 2, buf, nullptr);
    if (!n) return p;
    return utf8(std::wstring(buf, n));
}

std::string clipboard_get() {
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        wchar_t* p = (wchar_t*)GlobalLock(h);
        if (p) { out = utf8(p); GlobalUnlock(h); }
    }
    CloseClipboard();
    return out;
}
bool clipboard_set(const std::string& text) {
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    std::wstring w = wide(text);
    size_t bytes = (w.size() + 1) * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (h) {
        void* p = GlobalLock(h);
        memcpy(p, w.c_str(), bytes);
        GlobalUnlock(h);
        SetClipboardData(CF_UNICODETEXT, h);
    }
    CloseClipboard();
    return true;
}
bool open_file(const std::string& path) {
    return (INT_PTR)ShellExecuteW(nullptr, L"open", wide(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
}
bool open_with(const std::string& path) {
    return (INT_PTR)ShellExecuteW(nullptr, L"openas", wide(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
}
bool open_folder(const std::string& path) {
    std::string p = normalize_path(path);
    std::string dir = dir_exists(p) ? p : path_dirname(p);
    return (INT_PTR)ShellExecuteW(nullptr, L"explore", wide(dir).c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
}
bool reveal_in_explorer(const std::string& path) {
    std::string p = normalize_path(path);
    if (dir_exists(p)) return open_folder(p);
    if (!file_exists(p)) return open_folder(p);
    PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(wide(p).c_str());
    if (pidl) {
        HRESULT hr = SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
        ILFree(pidl);
        if (SUCCEEDED(hr)) return true;
    }
    std::wstring args = L"/select,\"" + wide(p) + L"\"";
    return (INT_PTR)ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL) > 32;
}
bool delete_to_recycle_bin(const std::string& path) {
    std::wstring w = wide(path);
    w.push_back(L'\0');
    w.push_back(L'\0');
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = w.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    return SHFileOperationW(&op) == 0;
}
bool set_startup(bool on) {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return false;
    bool ok;
    if (on) {
        std::wstring exe = wide(exe_dir() + "\\InstantDownloadManager.exe");
        std::wstring val = L"\"" + exe + L"\" --minimized";
        ok = RegSetValueExW(key, L"InstantDownloadManager", 0, REG_SZ, (const BYTE*)val.c_str(), (DWORD)((val.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    } else {
        ok = RegDeleteValueW(key, L"InstantDownloadManager") == ERROR_SUCCESS || GetLastError() == ERROR_FILE_NOT_FOUND;
    }
    RegCloseKey(key);
    return ok;
}
bool get_startup() {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    bool found = RegQueryValueExW(key, L"InstantDownloadManager", nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(key);
    return found;
}
bool system_prefers_dark() {
    HKEY key;
    DWORD val = 1, sz = sizeof(val), type = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type, (BYTE*)&val, &sz);
        RegCloseKey(key);
    }
    return val == 0;
}
void play_sound(const char* alias) {
    PlaySoundW(wide(alias).c_str(), nullptr, SND_ALIAS | SND_ASYNC | SND_NODEFAULT);
}
void notify_shell(const std::string& title, const std::string& body) {
    (void)title; (void)body;
}

std::string browse_folder(HWND owner, const std::string& initial) {
    wchar_t buf[MAX_PATH * 2] = {0};
    BROWSEINFOW bi{};
    bi.hwndOwner = owner;
    bi.lpszTitle = L"Select a folder";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    if (!initial.empty()) {
        std::wstring w = wide(initial);
        wcsncpy(buf, w.c_str(), MAX_PATH * 2 - 1);
        bi.pszDisplayName = buf;
        bi.lpfn = [](HWND hwnd, UINT msg, LPARAM, LPARAM data) -> int {
            if (msg == BFFM_INITIALIZED && data) SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data);
            return 0;
        };
        bi.lParam = (LPARAM)w.c_str();
    }
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return "";
    wchar_t path[MAX_PATH * 2] = {0};
    std::string out;
    if (SHGetPathFromIDListW(pidl, path)) out = utf8(path);
    CoTaskMemFree(pidl);
    return out;
}

std::string browse_open_file(HWND owner, const std::string& title, const wchar_t* filter) {
    wchar_t buf[MAX_PATH * 2] = {0};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH * 2;
    std::wstring wt = wide(title);
    ofn.lpstrTitle = wt.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return "";
    return utf8(buf);
}

std::string browse_save_file(HWND owner, const std::string& title, const wchar_t* filter, const std::string& default_name) {
    wchar_t buf[MAX_PATH * 2] = {0};
    std::wstring dn = wide(default_name);
    wcsncpy(buf, dn.c_str(), MAX_PATH * 2 - 1);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH * 2;
    std::wstring wt = wide(title);
    ofn.lpstrTitle = wt.c_str();
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return "";
    return utf8(buf);
}

std::string read_text_file(const std::string& path) {
    HANDLE h = CreateFileW(wide(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return "";
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart > 64 * 1024 * 1024) { CloseHandle(h); return ""; }
    std::string data((size_t)sz.QuadPart, '\0');
    DWORD read = 0;
    if (sz.QuadPart > 0) ReadFile(h, data.data(), (DWORD)sz.QuadPart, &read, nullptr);
    CloseHandle(h);
    data.resize(read);
    return data;
}
bool write_text_file(const std::string& path, const std::string& data) {
    ensure_dir(path_dirname(path));
    std::string tmp = path + ".tmp";
    HANDLE h = CreateFileW(wide(tmp).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(h, data.data(), (DWORD)data.size(), &written, nullptr);
    CloseHandle(h);
    if (!ok || written != data.size()) { DeleteFileW(wide(tmp).c_str()); return false; }
    return move_replace(tmp, path);
}
std::string escape_field(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '\t') out += "\\t";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out.push_back(c);
    }
    return out;
}
std::string unescape_field(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[++i];
            if (n == 't') out.push_back('\t');
            else if (n == 'n') out.push_back('\n');
            else if (n == 'r') out.push_back('\r');
            else out.push_back(n);
        } else out.push_back(s[i]);
    }
    return out;
}

} // namespace util
