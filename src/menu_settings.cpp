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
std::string upper(std::string s) {
    for (auto &c : s)
        c = (char)toupper((unsigned char)c);
    return s;
}
static std::string lower(std::string s) {
    for (auto &c : s)
        c = (char)tolower((unsigned char)c);
    return s;
}
static bool oneof(const std::string &s, const std::string &choices) {
    return !s.empty() && s.find('|') == s.npos && ("|" + choices + "|").find("|" + s + "|") != std::string::npos;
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
std::string link_url(const std::string &line) {
    std::string l = line;
    if (l.rfind("\xef\xbb\xbf", 0) == 0)
        l.erase(0, 3);
    auto k = l.find_first_not_of(" \t");
    if (k == l.npos || l[k] == '#' || l[k] == ';')
        return {};
    auto h = l.find("http", k);
    if (h == l.npos)
        return {};
    auto end = l.find_first_of(" \t\r\n\"<>", h);
    auto url = l.substr(h, end - h);
    auto slash = url.find("://");
    if (slash == url.npos || !oneof(url.substr(0, slash), "https|http"))
        return {};
    auto a = slash + 3, b = url.find('/', a);
    if (b == url.npos || b + 1 == url.size() ||
        !oneof(lower(url.substr(a, b - a)),
               "youtube.com|www.youtube.com|music.youtube.com|m.youtube.com|youtu.be|www.youtu.be"))
        return {};
    if (url.find_first_of("\\\"'<>|") != url.npos ||
        std::any_of(url.begin(), url.end(), [](unsigned char c) { return c < 32; }))
        return {};
    return url;
}
std::string youtube_identity(const std::string &url) {
    if (url.empty() || link_url(url)!=url) return {};
    const auto start=url.find("://")+3, slash=url.find('/',start);
    const auto host=lower(url.substr(start,slash-start));
    const auto fragment=url.find('#',slash);
    const auto tail=url.substr(slash,fragment==url.npos ? url.npos : fragment-slash);
    const auto query=tail.find('?');
    const auto path=tail.substr(0,query);
    auto param=[&](const std::string &name) -> std::string {
        if (query==tail.npos) return {};
        for (auto i=query+1;i<tail.size();) {
            const auto end=tail.find('&',i);
            const auto part=tail.substr(i,end==tail.npos ? tail.npos : end-i);
            if (part.starts_with(name+"=")) return part.substr(name.size()+1);
            if (end==tail.npos) break;
            i=end+1;
        }
        return {};
    };
    auto id=[](const std::string &s){return !s.empty() && s.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==s.npos;};
    const bool short_host=host=="youtu.be" || host=="www.youtu.be";
    const bool deep=path.starts_with("/shorts/") || path.starts_with("/embed/") || path.starts_with("/live/");
    if (!short_host && !deep && path!="/watch" && path!="/playlist") return {};
    const auto list=param("list");
    if (id(list)) return "https://www.youtube.com/playlist?list="+list;
    const auto video=short_host ? path.substr(1) : deep ? path.substr(path.find('/',1)+1) :
                     path=="/watch" ? param("v") : std::string{};
    return id(video) ? "https://youtu.be/"+video : std::string{};
}
std::string without_link(const std::string &s, const std::string &url) {
    if (url.empty()) return s;
    const auto identity=youtube_identity(url);
    auto bom = s.rfind("\xef\xbb\xbf", 0) == 0 ? 3u : 0u;
    return s.substr(0,bom)+lines(s.substr(bom),[&](std::string &line) {
        const auto saved=link_url(line.substr(0,line.find(" ;")));
        return saved!=url && (identity.empty() || saved.empty() || youtube_identity(saved)!=identity);
    });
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
