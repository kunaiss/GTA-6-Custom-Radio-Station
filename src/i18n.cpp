#include "i18n.hpp"
#include "menu_settings_layout.hpp"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace fm::i18n {
namespace {

namespace fs = std::filesystem;

struct State {
    std::string locale = "en";
    bool cjk = false;
    std::unordered_map<std::string, std::string> strings;
    std::string display_name = "English";
};

std::mutex g_mu;
State g_state;

std::string narrow_utf8(const std::wstring& w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), out.data(), n, nullptr, nullptr);
    return out;
}

std::string_view trim_view(std::string_view s)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

std::string unescape(std::string_view raw)
{
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\\' && i + 1 < raw.size()) {
            const char next = raw[i + 1];
            if (next == 'n') { out.push_back('\n'); ++i; continue; }
            if (next == 'r') { out.push_back('\r'); ++i; continue; }
            if (next == 't') { out.push_back('\t'); ++i; continue; }
            if (next == '\\') { out.push_back('\\'); ++i; continue; }
        }
        out.push_back(raw[i]);
    }
    return out;
}

bool cjk_code(std::string_view code)
{
    const std::string low = ascii_lower(code);
    return low.starts_with("zh") || low.starts_with("ja") || low.starts_with("ko");
}

bool read_utf8_file(const fs::path& path, std::string& out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream buf;
    buf << in.rdbuf();
    out = buf.str();
    if (out.size() >= 3 && (unsigned char)out[0] == 0xEF && (unsigned char)out[1] == 0xBB &&
        (unsigned char)out[2] == 0xBF)
        out.erase(0, 3);
    return true;
}

// Parse a pack file into map + optional @code / @name metadata.
void parse_pack(std::string_view content, std::unordered_map<std::string, std::string>& map,
                std::string* out_code, std::string* out_name)
{
    if (content.size() >= 3 && (unsigned char)content[0] == 0xEF && (unsigned char)content[1] == 0xBB &&
        (unsigned char)content[2] == 0xBF)
        content.remove_prefix(3);

    size_t pos = 0;
    while (pos < content.size()) {
        size_t end = content.find('\n', pos);
        if (end == std::string_view::npos) end = content.size();
        std::string_view line = trim_view(content.substr(pos, end - pos));
        pos = end + (end < content.size() ? 1 : 0);
        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string_view key = trim_view(line.substr(0, eq));
        std::string_view val = line.substr(eq + 1);
        if (!val.empty() && val.front() == ' ') val.remove_prefix(1);
        if (key.empty()) continue;
        if (key == "@code") {
            const std::string_view trimmed = trim_view(val);
            if (out_code && valid_code(trimmed)) *out_code = std::string(trimmed);
            continue;
        }
        if (key == "@name") {
            if (out_name) *out_name = std::string(trim_view(val));
            continue;
        }
        map[std::string(key)] = unescape(val);
    }
}

// Find a pack file inside lang_dir matching code case-insensitively.
// Returns the canonical stem (matching file name) and full path.
bool find_pack(const std::wstring& lang_dir, std::string_view code, std::string& canonical, fs::path& full)
{
    if (lang_dir.empty() || !valid_code(code)) return false;
    const std::string wanted = ascii_lower(code);
    std::error_code ec;
    for (fs::directory_iterator it(fs::path(lang_dir), ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const fs::path p = it->path();
        if (ascii_lower(narrow_utf8(p.extension().wstring())) != ".ini") continue;
        const std::string stem = narrow_utf8(p.stem().wstring());
        if (valid_code(stem) && ascii_lower(stem) == wanted) {
            canonical = stem;
            full = p;
            return true;
        }
    }
    return false;
}

std::string windows_ui_tag(const std::wstring& override_tag)
{
    if (!override_tag.empty()) return narrow_utf8(override_tag);
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    if (!LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0))
        return "en";
    return narrow_utf8(name);
}

std::string resolve_impl(std::string_view configured, const std::wstring& lang_dir,
                         const std::wstring& windows_tag_override, fs::path* out_path)
{
    std::string cfg = ascii_lower(trim_view(configured));
    if (cfg == "en" || cfg == "en-us" || cfg == "en-gb") return "en";

    auto try_code = [&](std::string_view candidate, std::string& matched) -> bool {
        if (ascii_lower(candidate) == "en") {
            matched = "en";
            return true;
        }
        fs::path p;
        if (find_pack(lang_dir, candidate, matched, p)) {
            if (out_path) *out_path = p;
            return true;
        }
        return false;
    };

    std::string matched;
    if (!cfg.empty() && cfg != "auto") {
        if (try_code(trim_view(configured), matched)) return matched;
        // Fallback for explicit Chinese tags (e.g. zh-TW without zh-TW.ini -> zh-CN).
        if (cfg.starts_with("zh") && try_code("zh-CN", matched)) return matched;
        return "en";
    }

    const std::string raw_tag = windows_ui_tag(windows_tag_override);
    std::vector<std::string> parts;
    for (size_t at = 0; at <= raw_tag.size();) {
        const size_t dash = std::min(raw_tag.find('-', at), raw_tag.size());
        if (dash > at) parts.push_back(ascii_lower(std::string_view(raw_tag).substr(at, dash - at)));
        at = dash + 1;
    }
    if (parts.empty()) return "en";
    const std::string& lang = parts[0];
    std::string script, region;
    for (size_t i = 1; i < parts.size(); ++i) {
        if (parts[i].size() == 4) script = parts[i];
        else if (parts[i].size() == 2 || parts[i].size() == 3) region = parts[i];
    }
    if (lang == "en") return "en";
    // Exact tag first (e.g. zh-CN, pt-BR, ja-JP).
    if (!region.empty() && try_code(lang + "-" + region, matched)) return matched;
    if (try_code(raw_tag, matched)) return matched;
    if (lang == "zh") {
        const bool hant = script == "hant" || region == "tw" || region == "hk" || region == "mo";
        if (hant && try_code("zh-TW", matched)) return matched;
        if (try_code("zh-CN", matched)) return matched;
        return "en";
    }
    if (try_code(lang, matched)) return matched;
    return "en";
}

} // namespace

std::string ascii_lower(std::string_view s)
{
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return out;
}

std::string ascii_upper(std::string_view s)
{
    std::string out(s);
    for (char& c : out)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return out;
}

std::string slug(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    bool sep = false;
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z') {
            out.push_back(char(c - 'A' + 'a'));
            sep = false;
        } else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            out.push_back((char)c);
            sep = false;
        } else if (!out.empty() && !sep) {
            out.push_back('_');
            sep = true;
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

bool valid_code(std::string_view code)
{
    if (code.size() < 2 || code.size() > 20) return false;
    for (unsigned char c : code) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) return false;
    }
    return true;
}

std::string resolve_locale(std::string_view configured, const std::wstring& lang_dir,
                           const std::wstring& windows_tag_override)
{
    return resolve_impl(configured, lang_dir, windows_tag_override, nullptr);
}

bool init(std::string_view configured, const std::wstring& lang_dir,
          const std::wstring& windows_tag_override)
{
    fs::path pack_path;
    const std::string resolved = resolve_impl(configured, lang_dir, windows_tag_override, &pack_path);
    const std::string cfg = ascii_lower(trim_view(configured));

    State next;
    next.locale = resolved;
    next.cjk = cjk_code(resolved);
    next.display_name = resolved == "en" ? "English" : resolved;

    bool ok = true;
    if (resolved != "en") {
        std::string content;
        if (read_utf8_file(pack_path, content)) {
            std::string meta_code;
            parse_pack(content, next.strings, &meta_code, &next.display_name);
            if (!meta_code.empty()) {
                next.locale = meta_code;
                next.cjk = cjk_code(meta_code);
            }
        } else {
            next.locale = "en";
            next.cjk = false;
            next.display_name = "English";
            ok = false;
        }
    } else if (!cfg.empty() && cfg != "auto" && cfg != "en" && cfg != "en-us" && cfg != "en-gb") {
        ok = false;
    }

    std::lock_guard<std::mutex> lk(g_mu);
    g_state = std::move(next);
    return ok;
}

void reset_to_english()
{
    std::lock_guard<std::mutex> lk(g_mu);
    g_state = State{};
}

bool load_text(std::string_view locale_code, std::string_view ini_content)
{
    if (!valid_code(locale_code)) return false;
    State next;
    next.locale = std::string(locale_code);
    next.cjk = cjk_code(locale_code);
    next.display_name = next.locale;
    std::string meta_code;
    parse_pack(ini_content, next.strings, &meta_code, &next.display_name);
    if (!meta_code.empty()) {
        next.locale = meta_code;
        next.cjk = cjk_code(meta_code);
    }
    std::lock_guard<std::mutex> lk(g_mu);
    g_state = std::move(next);
    return true;
}

std::string locale()
{
    std::lock_guard<std::mutex> lk(g_mu);
    return g_state.locale;
}

bool is_cjk()
{
    std::lock_guard<std::mutex> lk(g_mu);
    return g_state.cjk;
}

bool has_cjk_chars(std::string_view s)
{
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        uint32_t cp = c;
        int n = 1;
        if (c >= 0xF0) { cp = c & 0x07; n = 4; }
        else if (c >= 0xE0) { cp = c & 0x0F; n = 3; }
        else if (c >= 0xC0) { cp = c & 0x1F; n = 2; }
        for (int k = 1; k < n && i + k < s.size(); ++k)
            cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        i += (size_t)n;
        if ((cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xAC00 && cp <= 0xD7AF) ||
            (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFE30 && cp <= 0xFE4F) ||
            (cp >= 0xFF00 && cp <= 0xFFEF) || (cp >= 0x20000 && cp <= 0x2EBEF))
            return true;
    }
    return false;
}

std::vector<LocaleInfo> available_locales(const std::wstring& lang_dir)
{
    std::vector<LocaleInfo> out;
    out.push_back({"auto", tr("choice.language.auto", "Automatic")});
    out.push_back({"en", "English"});
    if (lang_dir.empty()) return out;

    std::vector<LocaleInfo> packs;
    std::error_code ec;
    for (fs::directory_iterator it(fs::path(lang_dir), ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const fs::path p = it->path();
        if (ascii_lower(narrow_utf8(p.extension().wstring())) != ".ini") continue;
        const std::string stem = narrow_utf8(p.stem().wstring());
        if (!valid_code(stem) || ascii_lower(stem) == "en" || ascii_lower(stem) == "auto") continue;
        std::string content;
        std::string code = stem, name = stem;
        if (read_utf8_file(p, content)) {
            std::unordered_map<std::string, std::string> dummy;
            parse_pack(content, dummy, &code, &name);
        }
        packs.push_back({std::move(code), std::move(name)});
    }
    std::sort(packs.begin(), packs.end(), [](const LocaleInfo& a, const LocaleInfo& b) {
        return ascii_lower(a.code) < ascii_lower(b.code);
    });
    for (auto& info : packs) out.push_back(std::move(info));
    return out;
}

std::string tr(std::string_view key, std::string_view fallback)
{
    std::lock_guard<std::mutex> lk(g_mu);
    const auto it = g_state.strings.find(std::string(key));
    if (it != g_state.strings.end()) return it->second;
    return std::string(fallback);
}

std::string tr_opt(std::string_view key)
{
    std::lock_guard<std::mutex> lk(g_mu);
    const auto it = g_state.strings.find(std::string(key));
    return it != g_state.strings.end() ? it->second : std::string();
}

std::string format(std::string_view tmpl, std::initializer_list<std::string_view> args)
{
    std::string out;
    out.reserve(tmpl.size() + 32);
    for (size_t i = 0; i < tmpl.size(); ++i) {
        if (tmpl[i] == '{' && i + 2 < tmpl.size() && tmpl[i + 1] >= '0' && tmpl[i + 1] <= '9') {
            size_t j = i + 1;
            size_t idx = 0;
            while (j < tmpl.size() && tmpl[j] >= '0' && tmpl[j] <= '9') {
                idx = idx * 10 + size_t(tmpl[j] - '0');
                ++j;
            }
            if (j < tmpl.size() && tmpl[j] == '}' && idx < args.size()) {
                const std::string_view arg = *(args.begin() + idx);
                out.append(arg.data(), arg.size());
                i = j;
                continue;
            }
        }
        out.push_back(tmpl[i]);
    }
    return out;
}

std::string trf(std::string_view key, std::string_view fallback,
                std::initializer_list<std::string_view> args)
{
    return format(tr(key, fallback), args);
}

std::string tab_title(size_t index)
{
    if (index >= std::size(fm::menu::stock::tabs)) return {};
    const std::string_view en = fm::menu::stock::tabs[index].title;
    return tr("tab." + slug(en), en);
}

std::string tab_title_upper(size_t index)
{
    return ascii_upper(tab_title(index));
}

std::string tab_group(std::string_view english_group)
{
    return tr("group." + slug(english_group), english_group);
}

std::string section_name(std::string_view english_section)
{
    return tr("section." + slug(english_section), english_section);
}

std::string field_label(std::string_view key, std::string_view fallback)
{
    return tr("field." + std::string(key) + ".label", fallback);
}

std::string field_desc(std::string_view key, std::string_view fallback)
{
    return tr("field." + std::string(key) + ".desc", fallback);
}

std::string field_note(std::string_view key, std::string_view fallback)
{
    if (fallback.empty()) return {};
    return tr("field." + std::string(key) + ".note", fallback);
}

std::string default_station_name()
{
    return tr("station.default_name", "Custom");
}

} // namespace fm::i18n
