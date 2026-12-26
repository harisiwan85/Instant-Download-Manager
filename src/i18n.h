#pragma once
#include <string>
#include <vector>

struct LanguageInfo {
    const char* code;
    const char* english;
    const char* native;
    const char* flag;
};

struct TrEntry {
    const char* en;
    const char* tr;
};

namespace i18n {

extern const LanguageInfo kLanguages[];
extern const int kLanguageCount;
const TrEntry* find_translations(const char* code, int* count);

void init();
void set_language(const std::string& code);
const std::string& current_code();
const std::string& current_native();
bool is_rtl();
std::string system_code();
std::string normalize_code(const std::string& code);
const char* tr(const char* en);
const LanguageInfo* find_language(const std::string& code);

} // namespace i18n

inline const char* T(const char* en) { return i18n::tr(en); }
