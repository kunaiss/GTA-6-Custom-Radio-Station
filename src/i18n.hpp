#pragma once
// Lightweight, zero-dependency UTF-8 localization (i18n) for GTA6 Custom Radio.
// Canonical source keys, INI keys, enum values and tab lookup IDs remain English;
// translate at display boundaries only. Missing keys always fall back to English.
#include <cstddef>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace fm::i18n {

struct LocaleInfo {
    std::string code;         // Canonical file/locale code, e.g. "auto", "en", "zh-CN".
    std::string display_name; // Human-readable name shown in Settings.
};

// ASCII-only case helpers: never corrupt UTF-8 multibyte text.
std::string ascii_lower(std::string_view s);
std::string ascii_upper(std::string_view s);
std::string slug(std::string_view s);

// Locale code validation: [A-Za-z0-9_-]{2,20}, rejecting path separators and traversal.
bool valid_code(std::string_view code);

// Resolve "auto" (via Windows UI language, or windows_tag_override in tests) or an explicit
// locale code against lang_dir/*.ini. Traditional Chinese falls back to zh-CN when zh-TW.ini
// is absent; unknown languages fall back to "en".
std::string resolve_locale(std::string_view configured, const std::wstring& lang_dir,
                           const std::wstring& windows_tag_override = L"");

// Initialize the active language pack from lang_dir\<code>.ini.
// Returns true for "en" or when the pack loaded; false when falling back to "en".
bool init(std::string_view configured, const std::wstring& lang_dir,
          const std::wstring& windows_tag_override = L"");

// Deterministic helpers for offline tests.
void reset_to_english();
bool load_text(std::string_view locale_code, std::string_view ini_content);

std::string locale();
bool is_cjk();
bool has_cjk_chars(std::string_view s);

// Available languages for UI display: "auto", "en", plus discovered lang/*.ini packs.
std::vector<LocaleInfo> available_locales(const std::wstring& lang_dir);

// String lookup with fallback (usually built-in English source text).
std::string tr(std::string_view key, std::string_view fallback);
std::string tr_opt(std::string_view key);
// Single-pass positional formatting replacing {0}, {1}, ...
std::string trf(std::string_view key, std::string_view fallback,
                std::initializer_list<std::string_view> args);
// Format an already-resolved template string with {0}, {1}, ...
std::string format(std::string_view tmpl, std::initializer_list<std::string_view> args);

// Convenience wrappers for Settings / HUD domain keys.
std::string tab_title(size_t index);
std::string tab_title_upper(size_t index);
std::string tab_group(std::string_view english_group);
std::string section_name(std::string_view english_section);
std::string field_label(std::string_view key, std::string_view fallback);
std::string field_desc(std::string_view key, std::string_view fallback);
std::string field_note(std::string_view key, std::string_view fallback);
std::string default_station_name();

} // namespace fm::i18n
