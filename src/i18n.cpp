#include "i18n.h"
#include <windows.h>
#include <unordered_map>
#include <algorithm>
#include <cstring>

namespace i18n {

static std::string g_code = "en";
static std::string g_native = "English";
static std::unordered_map<std::string, std::string> g_map;

static std::string lower_ascii(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

const LanguageInfo* find_language(const std::string& code) {
    for (int i = 0; i < kLanguageCount; i++) {
        if (code == kLanguages[i].code) return &kLanguages[i];
    }
    return nullptr;
}

std::string normalize_code(const std::string& raw) {
    std::string c = lower_ascii(raw);
    if (c.empty() || c == "system" || c == "default") return "";
    if (find_language(c)) return c;
    // common Windows locale names
    if (c == "zh-cn" || c == "zh-sg") return "zh-hans";
    if (c == "zh-tw" || c == "zh-hk" || c == "zh-mo") return "zh-hant";
    if (c == "sr-latn-rs") return "sr-latn";
    if (c == "pt-pt") return "pt";
    if (c == "es-419") return "es";
    // exact language prefix
    std::string base = c;
    auto dash = base.find('-');
    if (dash != std::string::npos) base = base.substr(0, dash);
    // prefer a region variant matching the full tag
    for (int i = 0; i < kLanguageCount; i++) {
        std::string lc = kLanguages[i].code;
        if (lc == c) return lc;
    }
    for (int i = 0; i < kLanguageCount; i++) {
        std::string lc = kLanguages[i].code;
        if (lc == base) return lc;
    }
    for (int i = 0; i < kLanguageCount; i++) {
        std::string lc = kLanguages[i].code;
        if (lc.rfind(base + "-", 0) == 0) return lc;
    }
    return "";
}

std::string system_code() {
    wchar_t buf[LOCALE_NAME_MAX_LENGTH] = {0};
    if (GetUserDefaultLocaleName(buf, LOCALE_NAME_MAX_LENGTH) > 0) {
        std::string name;
        for (wchar_t* p = buf; *p; p++) name.push_back((char)*p);
        std::string c = normalize_code(name);
        if (!c.empty()) return c;
    }
    LANGID lang = GetUserDefaultUILanguage();
    switch (PRIMARYLANGID(lang)) {
        case LANG_INDONESIAN: return "id";
        case LANG_ENGLISH: return "en";
        case LANG_SPANISH: return "es";
        case LANG_FRENCH: return "fr";
        case LANG_GERMAN: return "de";
        case LANG_PORTUGUESE: return "pt-br";
        case LANG_RUSSIAN: return "ru";
        case LANG_JAPANESE: return "ja";
        case LANG_KOREAN: return "ko";
        case LANG_CHINESE: return (SUBLANGID(lang) == SUBLANG_CHINESE_SIMPLIFIED || SUBLANGID(lang) == SUBLANG_CHINESE_SINGAPORE) ? "zh-hans" : "zh-hant";
        case LANG_ARABIC: return "ar";
        case LANG_DUTCH: return "nl";
        case LANG_ITALIAN: return "it";
        case LANG_POLISH: return "pl";
        case LANG_TURKISH: return "tr";
        case LANG_VIETNAMESE: return "vi";
        case LANG_THAI: return "th";
        case LANG_HINDI: return "hi";
        case LANG_MALAY: return "ms";
        case LANG_UKRAINIAN: return "uk";
        default: return "en";
    }
}

void init() {
    set_language("");
}

void set_language(const std::string& code) {
    std::string c = normalize_code(code);
    if (c.empty()) c = system_code();
    if (!find_language(c)) c = "en";
    g_code = c;
    const LanguageInfo* info = find_language(c);
    g_native = info ? info->native : "English";
    g_map.clear();
    int count = 0;
    const TrEntry* entries = find_translations(c.c_str(), &count);
    if (entries) {
        g_map.reserve((size_t)count * 2);
        for (int i = 0; i < count; i++) g_map[entries[i].en] = entries[i].tr;
    }
}

const std::string& current_code() { return g_code; }
const std::string& current_native() { return g_native; }

bool is_rtl() {
    return g_code == "ar" || g_code == "he" || g_code == "fa" || g_code == "ur" || g_code == "ps" || g_code == "yi" || g_code == "ug" || g_code == "sd";
}

const char* tr(const char* en) {
    if (!en || !*en) return en;
    if (g_map.empty()) return en;
    auto it = g_map.find(en);
    if (it != g_map.end()) return it->second.c_str();
    return en;
}

} // namespace i18n
