#include <windows.h>
#include <shlobj.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cstdint>

static const wchar_t* kHostName = L"com.instantdownloadmanager.host";
static const wchar_t* kExtId = L"ljjkpaalcgingaojgedpfmoacaljifgc";

static std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}
static std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), n);
    return out;
}

static std::string json_escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else o += c;
    }
    return o;
}

static bool json_string(const std::string& json, const char* key, std::string& out) {
    std::string pat = std::string("\"") + key + "\"";
    size_t p = json.find(pat);
    if (p == std::string::npos) return false;
    p = json.find(':', p + pat.size());
    if (p == std::string::npos) return false;
    p = json.find('"', p + 1);
    if (p == std::string::npos) return false;
    std::string v;
    for (size_t i = p + 1; i < json.size(); i++) {
        char c = json[i];
        if (c == '\\' && i + 1 < json.size()) {
            char n = json[++i];
            if (n == 'n') v += '\n';
            else if (n == 'r') v += '\r';
            else if (n == 't') v += '\t';
            else v += n;
        } else if (c == '"') {
            out = v;
            return true;
        } else v += c;
    }
    return false;
}

static std::string read_msg() {
    uint32_t len = 0;
    if (fread(&len, 4, 1, stdin) != 1) return "";
    if (len == 0 || len > 4 * 1024 * 1024) return "";
    std::string buf(len, '\0');
    if (fread(&buf[0], 1, len, stdin) != len) return "";
    return buf;
}

static void write_msg(const std::string& s) {
    uint32_t len = (uint32_t)s.size();
    fwrite(&len, 4, 1, stdout);
    fwrite(s.data(), 1, len, stdout);
    fflush(stdout);
}

static std::wstring exe_dir() {
    wchar_t buf[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, buf, MAX_PATH * 2);
    std::wstring p(buf);
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : p.substr(0, pos);
}

static std::wstring app_data_dir() {
    wchar_t envbuf[MAX_PATH * 2];
    DWORD en = GetEnvironmentVariableW(L"IDM_DATA_DIR", envbuf, MAX_PATH * 2);
    if (en > 0 && en < MAX_PATH * 2) return std::wstring(envbuf, en);
    wchar_t* p = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &p)) && p) {
        out = std::wstring(p) + L"\\InstantDownloadManager";
        CoTaskMemFree(p);
    } else {
        out = exe_dir() + L"\\data";
    }
    CreateDirectoryW(out.c_str(), nullptr);
    return out;
}

static void mark_seen() {
    std::wstring dir = app_data_dir();
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring path = dir + L"\\extension_seen.txt";
    FILE* f = _wfopen(path.c_str(), L"w");
    if (f) { fprintf(f, "seen\n"); fclose(f); }
}

static bool forward_to_app(const std::string& url, const std::string& filename) {
    AllowSetForegroundWindow(ASFW_ANY);
    HWND h = FindWindowW(L"InstantDownloadManagerWnd", nullptr);
    if (h) {
        std::string payload = url;
        if (!filename.empty()) payload += "\n" + filename;
        COPYDATASTRUCT cds{};
        cds.dwData = 1;
        cds.cbData = (DWORD)payload.size();
        cds.lpData = (void*)payload.data();
        SendMessageW(h, WM_COPYDATA, 0, (LPARAM)&cds);
        return true;
    }
    std::wstring app = exe_dir() + L"\\InstantDownloadManager.exe";
    if (GetFileAttributesW(app.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    std::wstring wurl = wide(url);
    std::wstring cmd = L"\"" + app + L"\" --incoming \"" + wurl + L"\"";
    if (!filename.empty()) {
        std::string safe = filename;
        for (char& c : safe) if (c == '"' || c == '\r' || c == '\n') c = ' ';
        cmd += L" --incoming-name \"" + wide(safe) + L"\"";
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(app.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return true;
    }
    return false;
}

static std::string trim_str(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

static std::string lower_str(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

static std::string file_types_csv() {
    std::string data;
    std::wstring path = app_data_dir() + L"\\settings.ini";
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) data.append(buf, n);
        fclose(f);
    }
    std::vector<std::string> exts;
    bool any = false;
    size_t pos = 0;
    while (pos < data.size()) {
        size_t nl = data.find('\n', pos);
        std::string line = data.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? data.size() : nl + 1;
        line = trim_str(line);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim_str(line.substr(0, eq));
        if (key.rfind("filetypes.", 0) != 0) continue;
        any = true;
        std::string val = line.substr(eq + 1);
        size_t p = 0;
        while (p <= val.size()) {
            size_t c = val.find(',', p);
            std::string e = lower_str(trim_str(val.substr(p, c == std::string::npos ? std::string::npos : c - p)));
            if (!e.empty() && e[0] == '.') e = e.substr(1);
            if (!e.empty()) exts.push_back(e);
            if (c == std::string::npos) break;
            p = c + 1;
        }
    }
    if (!any) {
        static const char* defs[] = {
            "zip","rar","7z","tar","gz","bz2","xz","zst","cab","lz","lzma","tgz","tbz2","iso",
            "pdf","doc","docx","xls","xlsx","ppt","pptx","txt","rtf","odt","ods","odp","csv","epub","mobi","md","json","xml",
            "mp3","wav","flac","aac","ogg","wma","m4a","opus","mid","midi","aiff",
            "exe","msi","apk","bat","com","dll","msix","appx","deb","rpm","dmg","pkg","jar",
            "mp4","mkv","avi","mov","wmv","flv","webm","m4v","mpg","mpeg","3gp","ts","m2ts","vob",
            "torrent"
        };
        for (auto* e : defs) exts.push_back(e);
    }
    std::string out;
    for (auto& e : exts) {
        bool dup = false;
        for (size_t i = 0; i < out.size();) {
            size_t c = out.find(',', i);
            std::string cur = out.substr(i, c == std::string::npos ? std::string::npos : c - i);
            if (cur == e) { dup = true; break; }
            if (c == std::string::npos) break;
            i = c + 1;
        }
        if (dup) continue;
        if (!out.empty()) out += ",";
        out += e;
    }
    return out;
}

static std::wstring manifest_path() {
    return app_data_dir() + L"\\nmhost\\" + kHostName + L".json";
}

static bool write_manifest() {
    std::wstring mp = manifest_path();
    std::wstring dir = mp.substr(0, mp.find_last_of(L"\\/"));
    CreateDirectoryW((app_data_dir() + L"\\nmhost").c_str(), nullptr);
    std::wstring host_exe = exe_dir() + L"\\InstantDownloadManagerHost.exe";
    std::string json = "{\n";
    json += "  \"name\": \"" + utf8(kHostName) + "\",\n";
    json += "  \"description\": \"Instant Download Manager native messaging host\",\n";
    json += "  \"path\": \"" + json_escape(utf8(host_exe)) + "\",\n";
    json += "  \"type\": \"stdio\",\n";
    json += "  \"allowed_origins\": [\"chrome-extension://" + utf8(kExtId) + "/\"]\n";
    json += "}\n";
    FILE* f = _wfopen(mp.c_str(), L"wb");
    if (!f) return false;
    fwrite(json.data(), 1, json.size(), f);
    fclose(f);
    return true;
}

static std::wstring firefox_manifest_path() {
    return app_data_dir() + L"\\nmhost\\com.instantdownloadmanager.host.firefox.json";
}

static bool write_firefox_manifest() {
    std::wstring mp = firefox_manifest_path();
    CreateDirectoryW((app_data_dir() + L"\\nmhost").c_str(), nullptr);
    std::wstring host_exe = exe_dir() + L"\\InstantDownloadManagerHost.exe";
    std::string json = "{\n";
    json += "  \"name\": \"" + utf8(kHostName) + "\",\n";
    json += "  \"description\": \"Instant Download Manager native messaging host\",\n";
    json += "  \"path\": \"" + json_escape(utf8(host_exe)) + "\",\n";
    json += "  \"type\": \"stdio\",\n";
    json += "  \"allowed_extensions\": [\"instantdownloadmanager@harisiwan85\"]\n";
    json += "}\n";
    FILE* f = _wfopen(mp.c_str(), L"wb");
    if (!f) return false;
    fwrite(json.data(), 1, json.size(), f);
    fclose(f);
    return true;
}

static const wchar_t* kRegKeys[] = {
    L"Software\\Google\\Chrome\\NativeMessagingHosts\\com.instantdownloadmanager.host",
    L"Software\\Microsoft\\Edge\\NativeMessagingHosts\\com.instantdownloadmanager.host",
    L"Software\\BraveSoftware\\Brave-Browser\\NativeMessagingHosts\\com.instantdownloadmanager.host",
    L"Software\\Chromium\\NativeMessagingHosts\\com.instantdownloadmanager.host",
    L"Software\\Mozilla\\NativeMessagingHosts\\com.instantdownloadmanager.host",
};

static bool register_host() {
    if (!write_manifest()) return false;
    if (!write_firefox_manifest()) return false;
    std::wstring mp = manifest_path();
    std::wstring fmp = firefox_manifest_path();
    for (auto* key : kRegKeys) {
        HKEY h = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, nullptr, 0, KEY_WRITE, nullptr, &h, nullptr) != ERROR_SUCCESS) continue;
        const std::wstring& path = (wcsstr(key, L"Mozilla") != nullptr) ? fmp : mp;
        RegSetValueExW(h, nullptr, 0, REG_SZ, (const BYTE*)path.c_str(), (DWORD)((path.size() + 1) * sizeof(wchar_t)));
        RegCloseKey(h);
    }
    return true;
}

static void unregister_host() {
    for (auto* key : kRegKeys) RegDeleteKeyW(HKEY_CURRENT_USER, key);
    DeleteFileW(manifest_path().c_str());
    DeleteFileW(firefox_manifest_path().c_str());
}

int wmain(int argc, wchar_t** argv) {
    for (int i = 1; i < argc; i++) {
        if (wcscmp(argv[i], L"--register") == 0) {
            bool ok = register_host();
            fwprintf(stdout, L"%s\n", ok ? L"Native messaging host registered." : L"Could not register the native messaging host.");
            return ok ? 0 : 1;
        }
        if (wcscmp(argv[i], L"--unregister") == 0) {
            unregister_host();
            fwprintf(stdout, L"Native messaging host removed.\n");
            return 0;
        }
    }
    for (;;) {
        std::string msg = read_msg();
        if (msg.empty()) break;
        std::string action;
        json_string(msg, "action", action);
        if (action == "ping") {
            write_msg("{\"ok\":true,\"app\":\"Instant Download Manager\"}");
            continue;
        }
        if (action == "download") {
            std::string url, filename;
            json_string(msg, "url", url);
            json_string(msg, "filename", filename);
            if (url.empty()) {
                write_msg("{\"ok\":false,\"error\":\"no url\"}");
                continue;
            }
            mark_seen();
            bool ok = forward_to_app(url, filename);
            write_msg(ok ? "{\"ok\":true}" : "{\"ok\":false,\"error\":\"app not found\"}");
            continue;
        }
        if (action == "diag") {
            std::string data;
            json_string(msg, "data", data);
            std::wstring dir = app_data_dir() + L"\\nmhost";
            CreateDirectoryW(app_data_dir().c_str(), nullptr);
            CreateDirectoryW(dir.c_str(), nullptr);
            std::wstring path = dir + L"\\diag.log";
            FILE* f = _wfopen(path.c_str(), L"ab");
            if (f) { fwrite(data.data(), 1, data.size(), f); fputc('\n', f); fclose(f); }
            write_msg("{\"ok\":true}");
            continue;
        }
        if (action == "rules") {
            write_msg("{\"ok\":true,\"types\":\"" + json_escape(file_types_csv()) + "\"}");
            continue;
        }
        write_msg("{\"ok\":false,\"error\":\"unknown action\"}");
    }
    return 0;
}
