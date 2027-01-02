// phone_remote.cpp  --  the web server behind the phone page (see phone_remote.hpp).
#include "phone_remote.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>

#include "json_lite.hpp"
#include "phone_remote_page.inc"

namespace fm {
namespace {

using json::Json;
using json::JsonParser;

constexpr size_t kMaxRequest = 4096;                // the page's own requests are a few hundred bytes
constexpr size_t kMaxClients = 16;
constexpr size_t kMaxSessions = 8;
constexpr size_t kMaxQueue = 16;
constexpr size_t kMaxSongs = 10000;                 // of a source, on the page
constexpr size_t kMaxLink = 2048;
constexpr unsigned long long kClientMs = 5000;      // a request must be in, and its answer out, by then
constexpr unsigned long long kStaleMs = 1500;       // no tick for this long: the game is paused or loading
constexpr int kWrongPins = 5;
constexpr unsigned long long kLockMs = 60000;       // after that many wrong PINs in a row

LogFn g_log = nullptr;
std::thread g_thread;
std::atomic<bool> g_quit{false}, g_on{false};
SOCKET g_listen = INVALID_SOCKET;

std::mutex g_mu;                                    // everything below
std::string g_help;
PhoneState g_state;
unsigned long long g_state_ms = 0;                  // 0 = nothing published yet
std::deque<PhoneCommand> g_queue;
unsigned g_list_no = 0;                             // the last number given to a source's list
std::string g_said;
unsigned g_said_no = 0;

// Server thread only (set before it starts).
std::string g_pin;
std::vector<std::string> g_sessions;
int g_wrong = 0;
unsigned long long g_locked_until = 0;

struct Client {
    SOCKET s = INVALID_SOCKET;
    std::string in, out;
    size_t sent = 0;
    unsigned long long since = 0;
};

struct Request {
    std::string method, path, token, body;
    bool from_page = false;     // carries the page's own header: another web site can't send it (no CORS answer)
};

std::string lower(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

std::string random_text(size_t n, const char* letters, unsigned count)
{
    std::string out;
    while (out.size() < n) {
        unsigned char b[64];
        if (BCryptGenRandom(nullptr, b, sizeof b, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return {};
        const unsigned fair = 256 - 256 % count;    // the same chance for every letter
        for (unsigned char c : b)
            if (c < fair && out.size() < n) out += letters[c % count];
    }
    return out;
}

// phone-pin.txt: 4 to 12 digits, yours or made here the first time. Empty = no PIN could be made.
std::string load_pin(const std::wstring& dir)
{
    const std::wstring path = dir + L"\\phone-pin.txt";
    std::string pin;
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
        char b[64] = {};
        const size_t n = fread(b, 1, sizeof b - 1, f);
        fclose(f);
        for (size_t i = 0; i < n; ++i)
            if (!isspace((unsigned char)b[i])) pin += b[i];
        if (pin.size() >= 4 && pin.size() <= 12 && pin.find_first_not_of("0123456789") == std::string::npos) return pin;
        g_log("phone: phone-pin.txt doesn't hold 4 to 12 digits: a new PIN was made");
    }
    pin = random_text(6, "0123456789", 10);
    if (FILE* f = pin.empty() ? nullptr : _wfopen(path.c_str(), L"wb")) {
        fputs(pin.c_str(), f);
        fclose(f);
    } else if (!pin.empty()) {
        g_log("phone: couldn't write phone-pin.txt (the PIN is another one after a restart)");
    }
    return pin;
}

// This PC's addresses on the home network, those with a way out (a router) first.
std::vector<std::string> home_addresses()
{
    ULONG size = 32 * 1024;
    std::vector<unsigned long long> buf;
    auto* list = (IP_ADAPTER_ADDRESSES*)nullptr;
    ULONG err = ERROR_BUFFER_OVERFLOW;
    for (int i = 0; i < 3 && err == ERROR_BUFFER_OVERFLOW; ++i) {
        buf.resize(size / sizeof buf[0] + 1);
        list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
        err = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                                GAA_FLAG_SKIP_DNS_SERVER, nullptr, list, &size);
    }
    std::vector<std::string> routed, other;
    if (err != NO_ERROR) return other;
    for (auto* a = list; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET) continue;
            const auto ip = ntohl(reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr.s_addr);
            if (!phone_home_address(ip) || (ip >> 24) == 127 || (ip >> 16) == 0xA9FE) continue;   // (169.254: no router)
            char t[24];
            snprintf(t, sizeof t, "%lu.%lu.%lu.%lu", (unsigned long)(ip >> 24), (unsigned long)(ip >> 16 & 255),
                     (unsigned long)(ip >> 8 & 255), (unsigned long)(ip & 255));
            (a->FirstGatewayAddress ? routed : other).push_back(t);
        }
    }
    return routed.empty() ? other : routed;
}

void quote(std::string& out, const std::string& s)
{
    out += '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else out += (char)c;
    }
    out += '"';
}

// How the page names a song: its YouTube / server id, or a number made from the file's path (paths stay here).
std::string file_key(const std::wstring& path)
{
    unsigned long long h = 14695981039346656037ull;
    for (wchar_t c : path) h = (h ^ (unsigned)c) * 1099511628211ull;
    char b[24];
    snprintf(b, sizeof b, "f%016llx", h);
    return b;
}
std::string utf8(const std::wstring& w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)std::max(n, 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring utf16(const std::string& s)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)std::max(n, 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
// The file's name, without folder and ending.
std::string file_title(const std::wstring& path)
{
    std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);   // (npos + 1: the whole of it)
    if (const size_t dot = name.rfind(L'.'); dot != std::wstring::npos && dot) name.resize(dot);
    return utf8(name);
}
size_t song_count(const SongList& l) { return l.tracks ? l.tracks->size() : l.files ? l.files->size() : 0; }

// The song with this key in a source's list, and its title. Empty: not there.
std::wstring find_song(const SongList& l, const std::string& key, std::string& title)
{
    if (key.empty()) return {};
    if (l.tracks) {
        for (const YtTrack& t : *l.tracks)
            if (t.id == key) { title = t.title; return utf16(t.id); }
    } else if (l.files) {
        for (const auto& f : *l.files)
            if (file_key(f) == key) { title = file_title(f); return f; }
    }
    return {};
}

std::string state_json()
{
    std::lock_guard<std::mutex> lk(g_mu);
    const PhoneState& s = g_state;
    const bool running = g_state_ms && GetTickCount64() - g_state_ms < kStaleMs && !s.game_paused;
    std::string j = "{\"running\":";
    j += running ? "true" : "false";
    const auto flag = [&](const char* k, bool v) { j += ",\""; j += k; j += v ? "\":true" : "\":false"; };
    const auto num = [&](const char* k, long long v) { j += ",\""; j += k; j += "\":" + std::to_string(v); };
    const auto text = [&](const char* k, const std::string& v) { j += ",\""; j += k; j += "\":"; quote(j, v); };
    const auto ms = [](double v) { return std::isfinite(v) && v > 0 && v < 1e7 ? (long long)(v * 1000) : 0ll; };
    flag("here", s.here); flag("paused", s.paused); flag("shuffle", s.shuffle); flag("repeat", s.repeat);
    num("station", s.station); num("volume", s.volume); num("pos", ms(s.pos_s)); num("len", ms(s.len_s));
    text("name", s.name); text("title", s.title); text("artist", s.artist);
    num("source", s.source); num("said", g_said_no); text("say", g_said);
    std::string song;
    j += ",\"sources\":[";   // index, name, number of its list, songs
    for (size_t i = 0; i < s.sources.size(); ++i) {
        const PhoneSource& p = s.sources[i];
        j += i ? ",[" : "[";
        j += std::to_string(p.index) + ",";
        quote(j, p.name);
        j += "," + std::to_string(p.list) + "," + std::to_string(song_count(p.songs)) + "]";
        if (p.index == s.source && !s.song.empty()) song = p.songs.files ? file_key(s.song) : utf8(s.song);
    }
    j += "],\"queued\":[";
    for (size_t i = 0; i < s.queued.size(); ++i) {
        j += (i ? ",[" : "[") + std::to_string(s.queued[i].id) + ",";
        quote(j, s.queued[i].title);
        j += "]";
    }
    j += "],\"links\":[";
    for (size_t i = 0; i < s.links.size(); ++i) {
        j += i ? ",[" : "[";
        quote(j, s.links[i].url); j += ",";
        quote(j, s.links[i].name); j += ",";
        quote(j, s.links[i].status);
        j += "]";
    }
    j += "]";
    text("song", song);
    return j + "}";
}

// A source's songs: key, title, artist, seconds. The list is only read here (nobody changes a published one).
std::string songs_json(int source)
{
    PhoneSource p;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        const auto it = std::find_if(g_state.sources.begin(), g_state.sources.end(), [&](const auto& s) { return s.index == source; });
        if (it == g_state.sources.end()) return {};
        p = *it;
    }
    const size_t all = song_count(p.songs), n = std::min(all, kMaxSongs);
    std::string j = "{\"list\":" + std::to_string(p.list) + ",\"total\":" + std::to_string(all) + ",\"songs\":[";
    j.reserve(n * 96 + 64);
    for (size_t i = 0; i < n; ++i) {
        j += i ? ",[" : "[";
        if (p.songs.tracks) {
            const YtTrack& t = (*p.songs.tracks)[i];
            quote(j, t.id); j += ",";
            quote(j, t.title); j += ",";
            quote(j, t.artist); j += ",";
            j += std::to_string(std::isfinite(t.duration) && t.duration > 0 && t.duration < 1e6 ? (int)t.duration : 0);
        } else {
            const std::wstring& f = (*p.songs.files)[i];
            quote(j, file_key(f)); j += ",";
            quote(j, file_title(f)); j += ",\"\",0";
        }
        j += "]";
    }
    return j + "]}";
}

std::string answer(int status, const char* type, const std::string& body)
{
    const char* what = status == 200 ? "OK" : status == 401 ? "Unauthorized" : status == 403 ? "Forbidden"
                     : status == 404 ? "Not Found" : status == 409 ? "Conflict" : status == 429 ? "Too Many Requests" : "Bad Request";
    return "HTTP/1.1 " + std::to_string(status) + " " + what + "\r\nContent-Type: " + type +
           "\r\nContent-Length: " + std::to_string(body.size()) +
           "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY"
           "\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; connect-src 'self'; "
           "script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:; base-uri 'none'; form-action 'none'"
           "\r\n\r\n" + body;
}
std::string answer_json(int status, const std::string& body) { return answer(status, "application/json; charset=utf-8", body); }

bool same_secret(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}

std::string login(const Json& j)
{
    const auto now = GetTickCount64();
    if (now < g_locked_until)   // also for the right PIN, or the answer would tell a guesser that it is right
        return answer_json(429, "{\"wait\":" + std::to_string((g_locked_until - now) / 1000 + 1) + "}");
    if (!same_secret(j.s("pin"), g_pin)) {
        if (++g_wrong >= kWrongPins) {
            g_wrong = 0;
            g_locked_until = now + kLockMs;
            g_log("phone: %d wrong PINs in a row: no new phones for a minute", kWrongPins);
        }
        return answer_json(401, "{}");
    }
    const std::string token = random_text(32, "0123456789abcdef", 16);
    if (token.empty()) return answer_json(400, "{}");
    g_wrong = 0;
    if (g_sessions.size() >= kMaxSessions) g_sessions.erase(g_sessions.begin());
    g_sessions.push_back(token);
    g_log("phone: a phone connected with the PIN");
    return answer_json(200, "{\"token\":\"" + token + "\"}");
}

std::string command(const Json& j)
{
    static constexpr struct { const char* name; PhoneCommand::Kind kind; int low, high; } known[] = {
        {"next", PhoneCommand::next_song, 0, 0}, {"prev", PhoneCommand::prev_song, 0, 0},
        {"next_source", PhoneCommand::next_source, 0, 0}, {"prev_source", PhoneCommand::prev_source, 0, 0},
        {"source", PhoneCommand::source, 0, 1000}, {"pause", PhoneCommand::pause, 0, 1},
        {"shuffle", PhoneCommand::shuffle, 0, 1}, {"repeat", PhoneCommand::repeat, 0, 1},
        {"volume", PhoneCommand::volume, 0, 100}, {"seek", PhoneCommand::seek, 0, 86400},
        {"play", PhoneCommand::play, 0, 1000}, {"queue", PhoneCommand::queue, 0, 1000},
        {"unqueue", PhoneCommand::unqueue, 1, 2000000000}, {"link_add", PhoneCommand::link_add, 0, 0},
        {"link_remove", PhoneCommand::link_remove, 0, 0}, {"link_retry", PhoneCommand::link_retry, 0, 0}};
    const std::string what = j.s("do");
    const double value = j.n("value"), station = j.n("station");
    for (const auto& k : known) {
        if (what != k.name) continue;
        if (!(value >= k.low && value <= k.high) || !(station >= -1 && station <= 1000)) break;
        std::lock_guard<std::mutex> lk(g_mu);
        // Nothing is kept for later: a pile of presses must not go off when the game comes back.
        if (!g_state_ms || GetTickCount64() - g_state_ms >= kStaleMs || g_state.game_paused) return answer_json(409, "{}");
        PhoneCommand c{k.kind, (int)value, (int)station};
        if (c.kind == PhoneCommand::play || c.kind == PhoneCommand::queue) {
            for (const auto& s : g_state.sources)
                if (s.index == c.value && c.station == g_state.station) c.song = find_song(s.songs, j.s("song"), c.text);
            if (c.song.empty()) return answer_json(404, "{}");   // the page's list is an old one
        } else if (c.kind == PhoneCommand::link_add || c.kind == PhoneCommand::link_remove || c.kind == PhoneCommand::link_retry) {
            c.text = j.s("link");
            if (c.text.empty() || c.text.size() > kMaxLink ||
                std::any_of(c.text.begin(), c.text.end(), [](unsigned char ch) { return ch < 0x20 || ch == 0x7f; })) break;
        }
        // A dragged slider: only its last place counts.
        if (!g_queue.empty() && g_queue.back().kind == c.kind && (c.kind == PhoneCommand::volume || c.kind == PhoneCommand::seek))
            g_queue.back() = c;
        else if (g_queue.size() < kMaxQueue) g_queue.push_back(c);
        return answer_json(200, "{}");
    }
    return answer_json(400, "{}");
}

std::string respond(const Request& r)
{
    if (r.method == "GET" && r.path == "/") return answer(200, "text/html; charset=utf-8", kPhonePage);
    if (r.path.rfind("/api/", 0) != 0) return answer(404, "text/plain", "Not found");
    if (!r.from_page) return answer_json(403, "{}");
    Json body;
    if (r.method == "POST") {
        JsonParser p{r.body.data(), r.body.data() + r.body.size()};
        if (!p.value(body) || body.kind != Json::Obj) return answer_json(400, "{}");
        if (r.path == "/api/login") return login(body);
    }
    if (std::none_of(g_sessions.begin(), g_sessions.end(), [&](const auto& t) { return same_secret(t, r.token); }))
        return answer_json(401, "{}");
    if (r.method == "GET" && r.path == "/api/state") return answer_json(200, state_json());
    if (r.method == "POST" && r.path == "/api/do") return command(body);
    if (const std::string songs = "/api/songs/"; r.method == "GET" && r.path.rfind(songs, 0) == 0) {
        const std::string n = r.path.substr(songs.size());
        if (!n.empty() && n.size() < 5 && n.find_first_not_of("0123456789") == std::string::npos)
            if (const std::string j = songs_json(atoi(n.c_str())); !j.empty()) return answer_json(200, j);
    }
    return answer_json(404, "{}");
}

// 0 = more to come, 1 = the whole request is in r, -1 = not one we answer.
int parse(const std::string& in, Request& r)
{
    const size_t head = in.find("\r\n\r\n");
    if (head == std::string::npos) return in.size() > kMaxRequest ? -1 : 0;
    const size_t line = in.find("\r\n");
    const size_t a = in.find(' '), b = a == std::string::npos ? a : in.find(' ', a + 1);
    if (b == std::string::npos || b > line || in.compare(b + 1, 7, "HTTP/1.") != 0) return -1;
    r.method = in.substr(0, a);
    r.path = in.substr(a + 1, b - a - 1);
    r.path = r.path.substr(0, r.path.find('?'));
    size_t length = 0;
    for (size_t at = line + 2; at < head + 2;) {
        const size_t end = in.find("\r\n", at), colon = in.find(':', at);
        if (colon != std::string::npos && colon < end) {
            const std::string key = lower(in.substr(at, colon - at));
            size_t v = colon + 1, e = end;
            while (v < e && (in[v] == ' ' || in[v] == '\t')) ++v;
            while (e > v && (in[e - 1] == ' ' || in[e - 1] == '\t')) --e;
            const std::string value = in.substr(v, e - v);
            if (key == "content-length") {
                if (value.empty() || value.size() > 5 || value.find_first_not_of("0123456789") != std::string::npos) return -1;
                length = (size_t)atoi(value.c_str());
            } else if (key == "transfer-encoding") return -1;
            else if (key == "x-radio-token") { r.token = value; r.from_page = true; }
        }
        at = end + 2;
    }
    if (length > kMaxRequest || head > kMaxRequest) return -1;
    if (in.size() < head + 4 + length) return 0;
    r.body = in.substr(head + 4, length);
    return 1;
}

// True while the client is still needed.
bool serve(Client& c, bool readable, bool writable)
{
    if (readable && c.out.empty()) {
        char b[2048];
        const int n = recv(c.s, b, sizeof b, 0);
        if (n == 0) return false;
        if (n < 0) return WSAGetLastError() == WSAEWOULDBLOCK;
        c.in.append(b, (size_t)n);
        Request r;
        const int done = parse(c.in, r);
        if (done) {
            c.out = done > 0 ? respond(r) : answer(400, "text/plain", "Bad request");
            writable = true;
        }
    }
    if (writable && !c.out.empty()) {
        const int n = send(c.s, c.out.data() + c.sent, (int)(c.out.size() - c.sent), 0);
        if (n < 0) return WSAGetLastError() == WSAEWOULDBLOCK;
        c.sent += (size_t)n;
        if (c.sent == c.out.size()) { shutdown(c.s, SD_SEND); return false; }
    }
    return true;
}

void server()
{
    std::vector<Client> clients;
    while (!g_quit) {
        fd_set rd, wr;
        FD_ZERO(&rd);
        FD_ZERO(&wr);
        if (clients.size() < kMaxClients) FD_SET(g_listen, &rd);
        for (const Client& c : clients) FD_SET(c.s, c.out.empty() ? &rd : &wr);
        timeval wait{0, 200000};
        const int n = select(0, &rd, &wr, nullptr, &wait);
        if (n == SOCKET_ERROR) { Sleep(200); }
        const auto now = GetTickCount64();
        for (size_t i = 0; i < clients.size();) {
            Client& c = clients[i];
            const bool keep = now - c.since < kClientMs &&
                              (n <= 0 || serve(c, FD_ISSET(c.s, &rd) != 0, FD_ISSET(c.s, &wr) != 0));
            if (keep) { ++i; continue; }
            closesocket(c.s);
            clients.erase(clients.begin() + (ptrdiff_t)i);
        }
        if (n > 0 && FD_ISSET(g_listen, &rd)) {
            sockaddr_in from{};
            int len = sizeof from;
            const SOCKET s = accept(g_listen, reinterpret_cast<sockaddr*>(&from), &len);
            if (s != INVALID_SOCKET) {
                u_long nonblocking = 1;
                if (!phone_home_address(ntohl(from.sin_addr.s_addr)) || ioctlsocket(s, FIONBIO, &nonblocking)) closesocket(s);
                else { Client c; c.s = s; c.since = now; clients.push_back(std::move(c)); }
            }
        }
    }
    for (const Client& c : clients) closesocket(c.s);
}

void set_help(std::string text)
{
    std::lock_guard<std::mutex> lk(g_mu);
    g_help = std::move(text);
}

} // namespace

bool phone_home_address(unsigned long ip)
{
    const unsigned a = ip >> 24 & 255, b = ip >> 16 & 255;
    return a == 10 || a == 127 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) || (a == 169 && b == 254);
}

bool phone_start(LogFn log, const std::wstring& dir, int port)
{
    if (g_on) return true;
    g_log = log;
    g_pin = load_pin(dir);
    if (g_pin.empty()) {
        set_help("Could not make a PIN. Restart the game and try again.");
        log("phone: off, no PIN could be made");
        return false;
    }
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) {
        set_help("Windows networking isn't available.");
        log("phone: off, Windows networking isn't available");
        return false;
    }
    g_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    BOOL yes = TRUE;
    u_long nonblocking = 1;
    sockaddr_in at{};
    at.sin_family = AF_INET;
    at.sin_port = htons((u_short)port);
    at.sin_addr.s_addr = htonl(INADDR_ANY);
    // Exclusive: no other program can listen on the same port and answer the phone instead.
    if (g_listen == INVALID_SOCKET || setsockopt(g_listen, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&yes), sizeof yes) ||
        bind(g_listen, reinterpret_cast<const sockaddr*>(&at), sizeof at) || listen(g_listen, SOMAXCONN) ||
        ioctlsocket(g_listen, FIONBIO, &nonblocking)) {
        const int err = WSAGetLastError();
        if (g_listen != INVALID_SOCKET) closesocket(g_listen);
        g_listen = INVALID_SOCKET;
        WSACleanup();
        set_help("Port " + std::to_string(port) + " can't be used (another program may have it). Set another "
                 "phone_remote_port in radio.ini and restart the game.");
        log("phone: off, port %d can't be used (Windows error %d)", port, err);
        return false;
    }
    const auto found = home_addresses();
    std::string help;
    for (size_t i = 0; i < found.size() && i < 3; ++i)
        help += (i ? "\nor http://" : "http://") + found[i] + ":" + std::to_string(port);
    if (help.empty()) help = "This PC has no home network address. Connect it, then turn this off and on.";
    else help = "Open this in your phone's browser, on the same network:\n" + help;
    set_help(help + "\nPIN: " + g_pin);
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_queue.clear();
        g_state_ms = 0;
        g_state = {};
        g_said.clear();
    }
    g_sessions.clear();
    g_wrong = 0;
    g_locked_until = 0;
    g_quit = false;
    g_thread = std::thread(server);
    g_on = true;
    log("phone: on, port %d, %zu home network address(es); the address and the PIN are in Settings, Controls", port, found.size());
    return true;
}

void phone_stop()
{
    set_help({});
    if (!g_on) return;
    g_quit = true;
    if (g_thread.joinable()) g_thread.join();
    closesocket(g_listen);
    g_listen = INVALID_SOCKET;
    WSACleanup();
    g_on = false;
    g_log("phone: off");
}

bool phone_running() { return g_on; }

void phone_publish(PhoneState s)
{
    std::lock_guard<std::mutex> lk(g_mu);
    // The same list keeps its number. (The old lists are still held here, so a new one can't have an old one's address.)
    for (auto& now : s.sources) {
        if (!now.songs.tracks && !now.songs.files) continue;
        for (const auto& old : g_state.sources)
            if (old.index == now.index && g_state.station == s.station && old.songs.tracks == now.songs.tracks &&
                old.songs.files == now.songs.files) now.list = old.list;
        if (!now.list) now.list = ++g_list_no;
    }
    g_state = std::move(s);
    g_state_ms = GetTickCount64();
}

PhoneCommand phone_take()
{
    if (!g_on) return {};
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_queue.empty()) return {};
    const PhoneCommand c = std::move(g_queue.front());
    g_queue.pop_front();
    return c;
}

void phone_say(std::string text)
{
    std::lock_guard<std::mutex> lk(g_mu);
    g_said = std::move(text);
    ++g_said_no;
}

std::string phone_help()
{
    std::lock_guard<std::mutex> lk(g_mu);
    return g_help;
}

} // namespace fm
