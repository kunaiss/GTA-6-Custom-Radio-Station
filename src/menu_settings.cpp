#include "menu_settings.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
namespace fm::menu {
const std::vector<Field> &fields() {
    static const std::vector<Field> v = {
#include "menu_catalog.inc"
    };
    return v;
}
const Field *field(const std::string &k) {
    for (auto &f : fields())
        if (f.key == k)
            return &f;
    return nullptr;
}
static std::string lower(std::string s) {
    for (auto &c : s)
        c = (char)tolower((unsigned char)c);
    return s;
}
bool valid(const Field &f, const std::string &v) {
    if (v.empty() || v.find_first_not_of(f.kind == "int" ? "-+0123456789" : "-+.0123456789") != v.npos)
        return false;
    char *end = nullptr;
    double x = strtod(v.c_str(), &end);
    return end != v.c_str() && *end == 0 && std::isfinite(x) && x >= f.low && x <= f.high;
}
struct Line {
    std::string key;
    size_t a = 0, b = 0;
};
static Line parse(const std::string &s) {
    auto a = s.rfind("\xef\xbb\xbf", 0) == 0 ? 3u : 0u;
    auto k = s.find_first_not_of(" \t", a);
    if (k == s.npos || s[k] == ';' || s[k] == '#')
        return {};
    auto eq = s.find('=', k);
    if (eq == s.npos)
        return {};
    auto end = s.find_last_not_of(" \t", eq - 1);
    if (end == s.npos || end < k)
        return {};
    size_t begin = eq + 1;
    auto comment = s.find(" ;", begin);
    auto stop = comment == s.npos ? s.size() : comment;
    while (begin < stop && (s[begin] == ' ' || s[begin] == '\t'))
        ++begin;
    while (stop > begin && (s[stop - 1] == ' ' || s[stop - 1] == '\t'))
        --stop;
    auto key = lower(s.substr(k, end - k + 1));
    // Match load_config's last-wins aliases without changing their spelling on disk.
    if (key == "key_next" || key == "key_prev" || key == "pad_next" || key == "pad_prev") key += "_source";
    else if (key == "key_skip") key = "key_next_track";
    else if (key == "pad_skip") key = "pad_next_track";
    return {std::move(key), begin, stop};
}
template <class Fn> static std::string lines(const std::string &s, Fn fn) {
    std::string o;
    size_t p = 0;
    while (p < s.size()) {
        auto n = s.find('\n', p);
        if (n == s.npos)
            n = s.size();
        size_t e = n;
        if (e > p && s[e - 1] == '\r')
            --e;
        std::string l = s.substr(p, e - p);
        size_t next = n + (n < s.size());
        if (fn(l))
            o += l + s.substr(e, next - e);
        p = next;
    }
    return o;
}
std::map<std::string, std::string> values(const std::string &s) {
    std::map<std::string, std::string> m;
    lines(s, [&](std::string &l) {
        auto t = parse(l);
        if (!t.key.empty())
            m[t.key] = l.substr(t.a, t.b - t.a);
        return false;
    });
    return m;
}
std::string edited(const std::string &s, const std::string &key, const std::string &v) {
    bool seen = false;
    auto o = lines(s, [&](std::string &l) {
        auto t = parse(l);
        if (t.key == key) {
            l.replace(t.a, t.b - t.a, v);
            seen = true;
        }
        return true;
    });
    if (!seen) {
        auto e = s.find('\n') == s.npos || s.find("\r\n") != s.npos ? "\r\n" : "\n";
        if (!o.empty() && o.back() != '\n')
            o += e;
        o += key + "=" + v + e;
    }
    return o;
}
bool read_file(const std::filesystem::path &p, std::string &s) {
    std::ifstream in(p, std::ios::binary);
    if (!in)
        return false;
    std::ostringstream out;
    out << in.rdbuf();
    if (in.bad())
        return false;
    s = out.str();
    return true;
}
bool replace_file(const std::filesystem::path &p, const std::string &old, const std::string &data, std::string &err) {
    if (old.find('\0') != old.npos || old.rfind("\xff\xfe", 0) == 0 || old.rfind("\xfe\xff", 0) == 0) {
        err = "Unsupported text encoding. File was not changed.";
        return false;
    }
    std::string current;
    if (!read_file(p, current) || current != old) {
        err = "File changed or is unreadable. Reopen the menu and try again.";
        return false;
    }
    auto tmp =
        p.wstring() + L".menu-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
    auto backup = p.wstring() + L".before-menu";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        err = "Could not create a temporary file.";
        return false;
    }
    DWORD n = 0;
    bool ok = data.size() <= MAXDWORD && WriteFile(f, data.data(), (DWORD)data.size(), &n, nullptr) &&
              n == data.size() && FlushFileBuffers(f);
    CloseHandle(f);
    if (ok)
        ok = read_file(p, current) && current == old;
    if (ok)
        ok = ReplaceFileW(p.c_str(), tmp.c_str(), backup.c_str(), 0, nullptr, nullptr) != 0;
    if (!ok) {
        DeleteFileW(tmp.c_str());
        err = "Save failed. Check file access or reopen after an external edit.";
        return false;
    }
    return true;
}
} // namespace fm::menu
