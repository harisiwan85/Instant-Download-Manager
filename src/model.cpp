#include "model.h"
#include "util.h"
#include "i18n.h"
#include <algorithm>
#include <windows.h>

std::string Download::final_path() const {
    return util::path_join(save_dir, file_name);
}
std::string Download::part_path() const {
    return util::path_join(save_dir, file_name + ".part");
}
std::string Download::state_path() const {
    return util::path_join(save_dir, file_name + ".idmstate");
}

namespace Model {

const char* kCategories[6] = {"Compressed", "Documents", "Music", "Programs", "Video", "Torrents"};
const char* kAllCategories[7] = {"General", "Compressed", "Documents", "Music", "Programs", "Video", "Torrents"};

const char* kColumnTitles[17] = {
    "File Name", "Q", "Size", "Status", "Time left", "Transfer rate", "Last Try Date",
    "Description", "Added", "Source", "Peers", "Share ratio", "Upload speed", "Save To",
    "Download duration", "Average speed", "No."
};
// Every column shown except Download duration, Average speed and No.
const int kDefaultVisible[17] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0};
// No., Source, File Name, Q, Size, Status, Time left, Transfer rate, Last Try Date,
// Description, Added, Upload speed, Peers, Share ratio, Download duration, Average speed, Save To
const int kColumnOrder[17] = {16, 9, 0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 10, 11, 14, 15, 13};
const float kDefaultWidths[17] = {
    130.0f, 20.0f, 68.0f, 136.0f, 74.0f, 90.0f, 150.0f, 172.0f, 145.0f, 72.0f, 64.0f, 92.0f, 100.0f, 220.0f, 150.0f, 125.0f, 52.0f
};

static bool app_path_exists(const wchar_t* exe) {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = sizeof(buf) - 1;
    std::wstring key = std::wstring(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\") + exe;
    HKEY h = nullptr;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, buf, &n) == ERROR_SUCCESS) return true;
    n = sizeof(buf) - 1;
    if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, buf, &n) == ERROR_SUCCESS) return true;
    return false;
}

std::vector<std::pair<std::string, bool>> detect_browsers() {
    struct Entry { const char* name; const wchar_t* exe; };
    static const Entry entries[] = {
        {"Google Chrome", L"chrome.exe"},
        {"Microsoft Edge", L"msedge.exe"},
        {"Mozilla Firefox", L"firefox.exe"},
        {"Brave Browser", L"brave.exe"},
        {"Opera", L"opera.exe"},
        {"Vivaldi", L"vivaldi.exe"},
    };
    std::vector<std::pair<std::string, bool>> out;
    for (auto& e : entries) {
        if (app_path_exists(e.exe)) out.push_back({e.name, true});
    }
    if (out.empty()) out.push_back({"Google Chrome", true});
    return out;
}

std::string default_downloads_dir() {
    return util::downloads_dir();
}

static std::vector<std::string> default_exts(const std::string& cat) {
    if (cat == "Compressed") return {"zip","rar","7z","tar","gz","bz2","xz","zst","cab","lz","lzma","tgz","tbz2","iso"};
    if (cat == "Documents") return {"pdf","doc","docx","xls","xlsx","ppt","pptx","txt","rtf","odt","ods","odp","csv","epub","mobi","md","json","xml"};
    if (cat == "Music") return {"mp3","wav","flac","aac","ogg","wma","m4a","opus","mid","midi","aiff"};
    if (cat == "Programs") return {"exe","msi","apk","bat","com","dll","msix","appx","deb","rpm","dmg","pkg","jar"};
    if (cat == "Video") return {"mp4","mkv","avi","mov","wmv","flv","webm","m4v","mpg","mpeg","3gp","ts","m2ts","vob"};
    if (cat == "Torrents") return {"torrent"};
    return {};
}

std::vector<std::string> all_categories(const Settings& s) {
    std::vector<std::string> out;
    for (const char* c : kCategories) out.push_back(c);
    for (auto& kv : s.file_types) {
        bool known = false;
        for (auto& c : out) if (c == kv.first) known = true;
        if (!known && kv.first != "General" && !kv.first.empty()) out.push_back(kv.first);
    }
    return out;
}

std::string category_dir(const Settings& s, const std::string& category) {
    auto it = s.category_dirs.find(category);
    if (it != s.category_dirs.end() && !it->second.empty()) return it->second;
    std::string base = s.default_dir.empty() ? default_downloads_dir() : s.default_dir;
    if (category.empty() || category == "General") return base;
    return util::path_join(base, category);
}

std::string category_for_ext(const Settings& s, const std::string& ext) {
    std::string e = util::lower(ext);
    if (e.empty()) return "General";
    for (auto& cat : all_categories(s)) {
        auto it = s.file_types.find(cat);
        if (it != s.file_types.end()) {
            for (auto& x : it->second) if (util::iequals(x, e)) return cat;
        } else {
            for (auto& x : default_exts(cat)) if (util::iequals(x, e)) return cat;
        }
    }
    return "General";
}

std::string category_for_file(const Settings& s, const std::string& filename) {
    return category_for_ext(s, util::path_ext(filename));
}

bool file_type_allowed(const Settings& s, const std::string& ext) {
    std::string e = util::lower(ext);
    if (e.empty()) return false;
    for (auto& cat : all_categories(s)) {
        auto it = s.file_types.find(cat);
        if (it != s.file_types.end()) {
            for (auto& x : it->second) if (util::iequals(x, e)) return true;
        } else {
            for (auto& x : default_exts(cat)) if (util::iequals(x, e)) return true;
        }
    }
    return false;
}

std::string file_type_icon(const std::string& filename) {
    std::string e = util::path_ext(filename);
    if (e == "zip" || e == "rar" || e == "7z" || e == "tar" || e == "gz" || e == "bz2" || e == "xz" || e == "zst" || e == "cab" || e == "tgz") return "ft-archive";
    if (e == "mp3" || e == "wav" || e == "flac" || e == "aac" || e == "ogg" || e == "wma" || e == "m4a" || e == "opus") return "ft-audio";
    if (e == "c" || e == "cpp" || e == "h" || e == "hpp" || e == "py" || e == "js" || e == "ts" || e == "java" || e == "rs" || e == "go" || e == "html" || e == "css" || e == "json" || e == "xml" || e == "sh" || e == "bat") return "ft-code";
    if (e == "iso" || e == "img" || e == "dmg" || e == "vhd" || e == "vmdk") return "ft-disk-image";
    if (e == "doc" || e == "docx" || e == "odt" || e == "rtf") return "ft-document";
    if (e == "exe" || e == "msi" || e == "apk" || e == "com" || e == "msix" || e == "appx" || e == "deb" || e == "rpm") return "ft-executable";
    if (e == "ttf" || e == "otf" || e == "woff" || e == "woff2" || e == "fon") return "ft-font";
    if (e == "png" || e == "jpg" || e == "jpeg" || e == "gif" || e == "bmp" || e == "webp" || e == "svg" || e == "ico" || e == "tif" || e == "tiff") return "ft-image";
    if (e == "pdf") return "ft-pdf";
    if (e == "ppt" || e == "pptx" || e == "odp") return "ft-presentation";
    if (e == "xls" || e == "xlsx" || e == "ods" || e == "csv") return "ft-spreadsheet";
    if (e == "txt" || e == "md" || e == "log" || e == "ini" || e == "cfg") return "ft-text";
    if (e == "torrent") return "ft-torrent";
    if (e == "mp4" || e == "mkv" || e == "avi" || e == "mov" || e == "wmv" || e == "flv" || e == "webm" || e == "m4v" || e == "mpg" || e == "mpeg" || e == "3gp" || e == "ts") return "ft-video";
    return "ft-generic";
}

std::string category_icon(const std::string& category) {
    if (category == "Compressed") return "cat-compressed";
    if (category == "Documents" || category == "General") return "cat-documents";
    if (category == "Music") return "cat-music";
    if (category == "Programs") return "cat-programs";
    if (category == "Video") return "cat-video";
    if (category == "Torrents") return "cat-torrents";
    return "cat-folder";
}

std::string status_text(const Download& d) {
    if (d.is_torrent) {
        if (d.status == (int)DStatus::Complete && d.torrent_phase == 2) return T("Seeding");
        if (d.status == (int)DStatus::Complete && d.torrent_phase == 3) return T("Complete");
        if (d.status == (int)DStatus::Downloading && d.torrent_phase == 0) return T("Checking...");
    }
    switch ((DStatus)d.status) {
        case DStatus::Complete: return T("Complete");
        case DStatus::Paused: return T("Paused");
        case DStatus::Queued: return T("Queued");
        case DStatus::Connecting: return T("Connecting...");
        case DStatus::Error: return d.error.empty() ? T("Error") : d.error;
        case DStatus::Downloading: {
            if (d.size > 0) {
                char buf[32];
                double p = d.progress() * 100.0;
                snprintf(buf, sizeof(buf), "%.2f%%", p);
                return buf;
            }
            return util::fmt_bytes(d.is_torrent ? d.downloaded_snapshot : d.downloaded());
        }
    }
    return "";
}

std::string status_icon(const Download& d) {
    if (d.is_torrent) {
        if (d.status == (int)DStatus::Complete && d.torrent_phase == 2) return "st-seeding";
        if (d.status == (int)DStatus::Downloading && d.torrent_phase == 0) return "st-queued";
    }
    switch ((DStatus)d.status) {
        case DStatus::Complete: return "st-complete";
        case DStatus::Paused: return "st-paused";
        case DStatus::Queued: return "st-queued";
        case DStatus::Connecting: return "st-queued";
        case DStatus::Error: return "st-error";
        case DStatus::Downloading: return "st-downloading";
    }
    return "st-queued";
}

std::string column_title(int i) {
    if (i < 0 || i >= 17) return "";
    return T(kColumnTitles[i]);
}

std::string queue_letter(const std::string& queue) {
    if (queue.empty() || queue == "Main download queue") return "";
    return queue.substr(0, 1);
}

} // namespace Model

Settings::Settings() {
    for (int i = 0; i < 17; i++) {
        col_visible[i] = Model::kDefaultVisible[i] != 0;
        col_width[i] = Model::kDefaultWidths[i];
    }
    for (const char* cat : Model::kCategories) {
        if (std::string(cat) == "Compressed") file_types[cat] = {"zip","rar","7z","tar","gz","bz2","xz","zst","cab","lz","lzma","tgz","tbz2","iso"};
        else if (std::string(cat) == "Documents") file_types[cat] = {"pdf","doc","docx","xls","xlsx","ppt","pptx","txt","rtf","odt","ods","odp","csv","epub","mobi","md","json","xml"};
        else if (std::string(cat) == "Music") file_types[cat] = {"mp3","wav","flac","aac","ogg","wma","m4a","opus","mid","midi","aiff"};
        else if (std::string(cat) == "Programs") file_types[cat] = {"exe","msi","apk","bat","com","dll","msix","appx","deb","rpm","dmg","pkg","jar"};
        else if (std::string(cat) == "Video") file_types[cat] = {"mp4","mkv","avi","mov","wmv","flv","webm","m4v","mpg","mpeg","3gp","ts","m2ts","vob"};
        else if (std::string(cat) == "Torrents") file_types[cat] = {"torrent"};
    }
}
