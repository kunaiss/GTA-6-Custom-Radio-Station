// The phone page's server (src/phone_remote.cpp), asked over real sockets on 127.0.0.1.
//   gta6cr_phone_tests <empty folder>            the checks
//   gta6cr_phone_tests <folder> --serve [port]   a made-up radio to try the page with (PIN 2468)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "../src/json_lite.hpp"
#include "../src/phone_remote.hpp"

using fm::PhoneCommand;
using fm::PhoneState;

static int checks = 0;
#define T(x) do { ++checks; if (!(x)) { std::cerr << "FAILED line " << __LINE__ << ": " #x "\n"; std::exit(1); } } while (0)

static std::string g_log;
static void log_line(const char* f, ...)
{
    char b[512];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    g_log += std::string(b) + "\n";
}

static int g_port = 18690;

struct Reply { int status = 0; std::string head, body; };

// Sends the text in the given pieces and reads until the server closes.
static Reply raw(const std::vector<std::string>& pieces)
{
    Reply r;
    const SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)g_port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof a)) { closesocket(s); return r; }
    for (const auto& p : pieces) {
        send(s, p.data(), (int)p.size(), 0);
        if (pieces.size() > 1) Sleep(30);
    }
    std::string all;
    char b[4096];
    for (int n; (n = recv(s, b, sizeof b, 0)) > 0;) all.append(b, (size_t)n);
    closesocket(s);
    if (const size_t cut = all.find("\r\n\r\n"); cut != std::string::npos) {
        r.status = atoi(all.c_str() + 9);
        r.head = all.substr(0, cut);
        r.body = all.substr(cut + 4);
    }
    return r;
}
static std::string request(const std::string& method, const std::string& path, const std::string* token, const std::string& body = {})
{
    return method + " " + path + " HTTP/1.1\r\nHost: x\r\n" + (token ? "X-Radio-Token: " + *token + "\r\n" : std::string()) +
           (method == "POST" ? "Content-Length: " + std::to_string(body.size()) + "\r\n" : std::string()) + "\r\n" + body;
}
static Reply ask(const std::string& method, const std::string& path, const std::string* token, const std::string& body = {})
{
    return raw({request(method, path, token, body)});
}
static fm::json::Json read(const std::string& s)
{
    fm::json::Json j;
    fm::json::JsonParser p{s.data(), s.data() + s.size()};
    T(p.value(j) && j.kind == fm::json::Json::Obj);
    return j;
}

static PhoneState sample()
{
    PhoneState s;
    s.here = true;
    s.volume = 60;
    s.pos_s = 61.5;
    s.len_s = 201;
    s.name = "Custom";
    s.title = "Say \"hi\" \\ <b>\n\xD9\x84\xD9\x8A\xD9\x84";   // quotes, a backslash, markup, a line break, Arabic
    s.artist = "Artist";
    s.source = 2;
    s.sources = {{0, "Local Music"}, {2, "Chill Mix"}};
    return s;
}

static const std::vector<fm::YtTrack> kTracks = {
    {"aaaaaaaaaa1", "Say \"hi\" \\ <b>", "Artist", 201.4}, {"sc-55", "\xD9\x84\xD9\x8A\xD9\x84", "", 0}, {"-_bbbbbbbb2", "Three", "Band", 3700}};
static const std::vector<std::wstring> kFiles = {L"C:\\Users\\somebody\\music\\One.mp3", L"C:\\Users\\somebody\\music\\Dr. Two \u0644.flac", L"C:\\Users\\somebody\\b\\One.mp3"};
static PhoneState with_songs()
{
    static const auto tracks = std::make_shared<const std::vector<fm::YtTrack>>(kTracks);
    static const auto files = std::make_shared<const std::vector<std::wstring>>(kFiles);
    PhoneState s = sample();
    s.sources = {{0, "Local Music", {nullptr, files}}, {2, "Chill Mix", {tracks, nullptr}}, {3, "Live Radio", {}}};
    s.song = L"sc-55";
    s.queued = {{7, "Next \"one\""}};
    s.links = {{"https://youtube.com/playlist?list=PLx", "Chill Mix", "Ready"}};
    return s;
}

static int serve_demo(const std::wstring& dir)
{
    std::ofstream(std::filesystem::path(dir) / "phone-pin.txt") << "2468";
    if (!fm::phone_start(log_line, dir, g_port)) { std::cerr << fm::phone_help() << "\n"; return 1; }
    std::cout << fm::phone_help() << std::endl;
    static const char* songs[][2] = {{"Night Drive", "The Example Band"}, {"\xD9\x84\xD9\x8A\xD9\x84\xD8\xA9 \xD8\xB5\xD9\x8A\xD9\x81", "\xD9\x81\xD8\xB1\xD9\x82\xD8\xA9 \xD9\x85\xD8\xAB\xD8\xA7\xD9\x84"},
                                     {"A Very Long Song Title That Goes On And On (Extended Club Remix) [Remastered]", "Someone feat. Someone Else"}};
    PhoneState s = with_songs();
    std::vector<fm::YtTrack> many;
    for (int i = 0; i < 1123; ++i) {
        const auto& from = songs[i % 3];
        many.push_back({"demo" + std::to_string(i), i < 3 ? from[0] : from[0] + (" " + std::to_string(i)), from[1], 120.0 + i % 200});
    }
    const auto list = std::make_shared<const std::vector<fm::YtTrack>>(many);
    s.sources[1].songs.tracks = list;
    s.queued.clear();
    unsigned ids = 0;
    int song = 0;
    for (auto last = GetTickCount64();;) {
        Sleep(16);
        const auto now = GetTickCount64();
        if (!s.paused) s.pos_s += double(now - last) / 1000;
        last = now;
        const PhoneCommand c = fm::phone_take();
        switch (c.kind) {
        case PhoneCommand::next_song: song = (song + 1) % 1123; s.pos_s = 0; if (!s.queued.empty()) s.queued.erase(s.queued.begin()); break;
        case PhoneCommand::prev_song: song = (song + 1122) % 1123; s.pos_s = 0; break;
        case PhoneCommand::play:
            s.source = c.value;
            s.pos_s = 0;
            for (int i = 0; i < 1123; ++i) if (std::wstring(many[i].id.begin(), many[i].id.end()) == c.song) song = i;
            break;
        case PhoneCommand::queue: s.queued.push_back({++ids, c.text}); break;
        case PhoneCommand::unqueue: std::erase_if(s.queued, [&](const auto& q) { return (int)q.id == c.value; }); break;
        case PhoneCommand::link_add: s.links.push_back({c.text, c.text, c.text.find("bad") == std::string::npos ? "Checking" : "Failed"});
            fm::phone_say("Link added. Checking it now."); break;
        case PhoneCommand::link_remove: std::erase_if(s.links, [&](const auto& l) { return l.url == c.text; });
            fm::phone_say("Link removed. Downloaded music was kept."); break;
        case PhoneCommand::link_retry: for (auto& l : s.links) if (l.url == c.text) l.status = "Checking"; break;
        case PhoneCommand::source: s.source = c.value; break;
        case PhoneCommand::pause: s.paused = c.value != 0; break;
        case PhoneCommand::shuffle: s.shuffle = c.value != 0; break;
        case PhoneCommand::repeat: s.repeat = c.value != 0; break;
        case PhoneCommand::volume: s.volume = c.value; break;
        case PhoneCommand::seek: s.pos_s = c.value; break;
        default: break;
        }
        s.title = many[song].title;
        s.artist = many[song].artist;
        s.song = s.source == 2 ? std::wstring(many[song].id.begin(), many[song].id.end()) : kFiles[0];
        // Files in the folder switch the made-up radio to its other states.
        s.here = !std::filesystem::exists(std::filesystem::path(dir) / "away");
        s.game_paused = std::filesystem::exists(std::filesystem::path(dir) / "paused");
        fm::phone_publish(s);
    }
}

int main(int argc, char** argv)
{
    if (argc < 2) { std::cerr << "usage: gta6cr_phone_tests <folder> [--serve [port]]\n"; return 2; }
    std::filesystem::create_directories(argv[1]);
    const std::wstring dir = std::filesystem::path(argv[1]).wstring();
    if (argc > 3) g_port = atoi(argv[3]);
    if (argc > 2) return serve_demo(dir);
    WSADATA w;
    T(WSAStartup(MAKEWORD(2, 2), &w) == 0);

    // Who is answered: home networks and this PC only.
    for (unsigned long ip : {0x0A000001ul, 0xAC100001ul, 0xAC1FFFFFul, 0xC0A80114ul, 0x7F000001ul, 0xA9FE0001ul}) T(fm::phone_home_address(ip));
    for (unsigned long ip : {0x08080808ul, 0xAC0FFFFFul, 0xAC200000ul, 0xC0A90001ul, 0x0B000001ul, 0x64400001ul, 0ul}) T(!fm::phone_home_address(ip));

    T(fm::phone_help().empty() && !fm::phone_running());
    T(fm::phone_start(log_line, dir, g_port) && fm::phone_running());

    // The PIN: made once, six digits, shown in the menu, never logged.
    std::string pin;
    std::ifstream(std::filesystem::path(dir) / "phone-pin.txt") >> pin;
    T(pin.size() == 6 && pin.find_first_not_of("0123456789") == std::string::npos);
    T(fm::phone_help().find("PIN: " + pin) != std::string::npos);

    // The page is for everyone; the rest needs the page's header, then a session.
    Reply r = ask("GET", "/", nullptr);
    T(r.status == 200 && r.body.find("</html>") != std::string::npos && r.body.find(pin) == std::string::npos);
    T(r.head.find("Content-Security-Policy: default-src 'none'") != std::string::npos);
    T(r.head.find("Access-Control") == std::string::npos);
    T(ask("GET", "/phone-pin.txt", nullptr).status == 404 && ask("GET", "/../radio.ini", nullptr).status == 404);
    const std::string none, bad(32, 'a');
    T(ask("GET", "/api/state", nullptr).status == 403);
    T(ask("POST", "/api/login", nullptr, "{\"pin\":\"" + pin + "\"}").status == 403);
    T(ask("OPTIONS", "/api/do", nullptr).status == 403);
    T(ask("GET", "/api/state", &none).status == 401 && ask("GET", "/api/state", &bad).status == 401);
    T(ask("POST", "/api/do", &bad, "{\"do\":\"next\"}").status == 401);

    const auto login = [&](const std::string& p) { return ask("POST", "/api/login", &none, "{\"pin\":\"" + p + "\"}"); };
    T(login("0").status == 401 && login("").status == 401);
    r = login(pin);
    T(r.status == 200);
    const std::string token = read(r.body).s("token");
    T(token.size() == 32);

    // Nothing published yet: the page says the game isn't running, and presses are refused, not kept.
    T(read(ask("GET", "/api/state", &token).body).get("running")->num == 0);
    const auto press = [&](const std::string& what, const std::string& value = "0") {
        return ask("POST", "/api/do", &token, "{\"do\":\"" + what + "\",\"value\":" + value + ",\"station\":-1}").status;
    };
    T(press("next") == 409);

    fm::phone_publish(sample());
    auto j = read(ask("GET", "/api/state", &token).body);
    T(j.get("running")->num == 1 && j.get("here")->num == 1 && j.get("paused")->num == 0);
    T(j.s("title") == sample().title && j.s("artist") == "Artist" && j.n("volume") == 60 && j.n("pos") == 61500 && j.n("len") == 201000);
    T(j.n("station") == -1 && j.n("source") == 2 && j.get("sources")->arr.size() == 2);
    T(j.get("sources")->arr[1].arr[0].num == 2 && j.get("sources")->arr[1].arr[1].str == "Chill Mix");

    // Presses arrive in order; a dragged slider only as its last place.
    T(fm::phone_take().kind == PhoneCommand::none);
    T(press("next") == 200 && press("pause", "1") == 200 && press("volume", "30") == 200 && press("volume", "45") == 200 && press("source", "2") == 200);
    T(fm::phone_take().kind == PhoneCommand::next_song);
    PhoneCommand c = fm::phone_take();
    T(c.kind == PhoneCommand::pause && c.value == 1);
    c = fm::phone_take();
    T(c.kind == PhoneCommand::volume && c.value == 45);
    c = fm::phone_take();
    T(c.kind == PhoneCommand::source && c.value == 2 && c.station == -1);
    T(fm::phone_take().kind == PhoneCommand::none);
    for (const char* v : {"101", "-1", "1e99", "\"5\"x"}) T(press("volume", v) == 400);
    T(press("quit") == 400 && press("source", "-2") == 400 && ask("POST", "/api/do", &token, "[]").status == 400);
    T(fm::phone_take().kind == PhoneCommand::none);
    for (int i = 0; i < 40; ++i) { fm::phone_publish(sample()); T(press("next") == 200); }
    int kept = 0;
    while (fm::phone_take().kind != PhoneCommand::none) ++kept;
    T(kept == 16);

    // The songs of a source, and one of them picked or queued. A file is named by a number: its folder stays here.
    const auto get = [&](const std::string& path) { return ask("GET", path, &token); };
    fm::phone_publish(with_songs());
    j = read(get("/api/state").body);
    const auto source = [&](int i, int k) { return j.get("sources")->arr[i].arr[k].num; };
    T(source(0, 3) == 3 && source(1, 3) == 3 && source(2, 3) == 0 && source(0, 2) > 0 && source(1, 2) > 0 && source(2, 2) == 0);
    T(source(0, 2) != source(1, 2) && j.s("song") == "sc-55");
    T(j.get("queued")->arr[0].arr[0].num == 7 && j.get("queued")->arr[0].arr[1].str == "Next \"one\"");
    T(j.get("links")->arr[0].arr[1].str == "Chill Mix" && j.get("links")->arr[0].arr[2].str == "Ready");
    const double list_no = source(1, 2);
    fm::phone_publish(with_songs());
    j = read(get("/api/state").body);
    T(source(1, 2) == list_no);   // the same list
    PhoneState renewed = with_songs();
    renewed.sources[1].songs.tracks = std::make_shared<const std::vector<fm::YtTrack>>(kTracks);
    renewed.source = 0;
    renewed.song = kFiles[1];
    fm::phone_publish(renewed);
    j = read(get("/api/state").body);
    T(source(1, 2) != list_no && source(1, 2) > 0);
    r = get("/api/songs/0");
    T(r.status == 200 && r.body.find("somebody") == std::string::npos && r.body.find("music") == std::string::npos);
    const std::string playing = j.s("song");
    auto l = read(r.body);
    const auto& rows = l.get("songs")->arr;
    T(l.n("total") == 3 && l.n("list") == source(0, 2) && rows.size() == 3 && rows[0].arr[1].str == "One" && rows[1].arr[1].str == "Dr. Two \xD9\x84");
    T(rows[0].arr[0].str != rows[2].arr[0].str && rows[1].arr[0].str == playing);
    const std::string file = rows[2].arr[0].str;
    l = read(get("/api/songs/2").body);
    T(l.get("songs")->arr[0].arr[1].str == kTracks[0].title && l.get("songs")->arr[0].arr[3].num == 201 && l.get("songs")->arr[1].arr[3].num == 0);
    T(read(get("/api/songs/3").body).get("songs")->arr.empty());
    for (const char* bad_path : {"/api/songs/1", "/api/songs/", "/api/songs/-2", "/api/songs/2x", "/api/songs/99999999999"}) T(get(bad_path).status == 404);
    T(ask("GET", "/api/songs/2", nullptr).status == 403 && ask("GET", "/api/songs/2", &bad).status == 401);
    const auto song = [&](const std::string& what, const std::string& src, const std::string& key, const std::string& station = "-1") {
        return ask("POST", "/api/do", &token, "{\"do\":\"" + what + "\",\"value\":" + src + ",\"song\":\"" + key + "\",\"station\":" + station + "}").status;
    };
    T(song("play", "0", file) == 200 && song("queue", "2", "-_bbbbbbbb2") == 200 && song("unqueue", "7", "") == 200);
    c = fm::phone_take();
    T(c.kind == PhoneCommand::play && c.value == 0 && c.song == kFiles[2] && c.text == "One");
    c = fm::phone_take();
    T(c.kind == PhoneCommand::queue && c.value == 2 && c.song == L"-_bbbbbbbb2" && c.text == "Three");
    c = fm::phone_take();
    T(c.kind == PhoneCommand::unqueue && c.value == 7);
    T(song("play", "0", "sc-55") == 404 && song("play", "3", "sc-55") == 404 && song("play", "2", "") == 404 && song("play", "9", file) == 404);
    T(song("play", "0", file, "4") == 404 && song("play", "0", "C:\\\\Windows\\\\win.ini") == 404);

    // Links, and what the radio says about them.
    const auto link = [&](const std::string& what, const std::string& url) {
        return ask("POST", "/api/do", &token, "{\"do\":\"" + what + "\",\"link\":\"" + url + "\",\"station\":-1}").status;
    };
    T(link("link_add", "https://youtu.be/abc") == 200 && link("link_remove", "https://youtu.be/abc") == 200 && link("link_retry", "x") == 200);
    c = fm::phone_take();
    T(c.kind == PhoneCommand::link_add && c.text == "https://youtu.be/abc");
    T(fm::phone_take().kind == PhoneCommand::link_remove && fm::phone_take().kind == PhoneCommand::link_retry);
    T(link("link_add", "") == 400 && link("link_add", "a\\nb") == 400 && link("link_add", std::string(2100, 'x')) == 400);
    T(fm::phone_take().kind == PhoneCommand::none);
    const double before = read(get("/api/state").body).n("said");
    fm::phone_say("Link added.\n\nMore");
    j = read(get("/api/state").body);
    T(j.n("said") == before + 1 && j.s("say") == "Link added.\n\nMore");

    // A very long list: its first 10000, whole.
    std::vector<fm::YtTrack> lots(12000, kTracks[0]);
    PhoneState big = sample();
    big.sources = {{2, "Big", {std::make_shared<const std::vector<fm::YtTrack>>(lots), nullptr}}};
    fm::phone_publish(big);
    l = read(get("/api/songs/2").body);
    T(l.n("total") == 12000 && l.get("songs")->arr.size() == 10000);

    // The game paused, or no tick for a while.
    PhoneState paused = sample();
    paused.game_paused = true;
    fm::phone_publish(paused);
    T(press("next") == 409 && read(ask("GET", "/api/state", &token).body).get("running")->num == 0);
    fm::phone_publish(sample());
    T(press("next") == 200);
    Sleep(1700);
    T(press("next") == 409 && read(ask("GET", "/api/state", &token).body).get("running")->num == 0);
    while (fm::phone_take().kind != PhoneCommand::none) {}

    // Requests in pieces, broken ones, and too long ones.
    const std::string whole = request("POST", "/api/do", &token, "{\"do\":\"next\",\"station\":-1}");
    fm::phone_publish(sample());
    T(raw({whole.substr(0, 10), whole.substr(10, 50), whole.substr(60)}).status == 200);
    T(fm::phone_take().kind == PhoneCommand::next_song);
    T(raw({"hello\r\n\r\n"}).status == 400);
    T(raw({"POST /api/do HTTP/1.1\r\nContent-Length: 99999\r\n\r\n"}).status == 400);
    T(raw({"POST /api/do HTTP/1.1\r\nContent-Length: -1\r\n\r\n"}).status == 400);
    T(raw({"POST /api/do HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n"}).status == 400);
    raw({"GET / HTTP/1.1\r\nA: " + std::string(9000, 'x')});
    raw({"\r\n\r\n"});
    T(ask("POST", "/api/do", &token, std::string(3000, '[')).status == 400);

    // Someone who connects and says nothing doesn't hold up the others, and is let go.
    std::vector<SOCKET> idle;
    for (int i = 0; i < 10; ++i) {
        const SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons((u_short)g_port);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        T(connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0);
        idle.push_back(s);
    }
    T(ask("GET", "/api/state", &token).status == 200);
    char b;
    T(recv(idle[0], &b, 1, 0) <= 0);
    for (SOCKET s : idle) closesocket(s);

    // Five wrong PINs in a row: a minute without new phones (the right PIN too); connected ones go on.
    for (int i = 0; i < 5; ++i) T(login("0000").status == 401);
    r = login(pin);
    T(r.status == 429 && read(r.body).n("wait") > 50 && read(r.body).n("wait") <= 61);
    T(ask("GET", "/api/state", &token).status == 200);

    // The port is taken: a second radio says so.
    const SOCKET other = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)(g_port + 1));
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    T(bind(other, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0 && listen(other, 1) == 0);
    fm::phone_stop();
    T(!fm::phone_running() && fm::phone_help().empty() && ask("GET", "/", nullptr).status == 0);
    T(!fm::phone_start(log_line, dir, g_port + 1) && fm::phone_help().find("phone_remote_port") != std::string::npos);
    closesocket(other);

    // On again: the same PIN, a new session. A PIN of your own is kept, a bad one replaced.
    T(fm::phone_start(log_line, dir, g_port) && ask("GET", "/api/state", &token).status == 401 && login(pin).status == 200);
    fm::phone_stop();
    { std::ofstream(std::filesystem::path(dir) / "phone-pin.txt") << "4321\n"; }
    T(fm::phone_start(log_line, dir, g_port) && login("4321").status == 200);
    fm::phone_stop();
    { std::ofstream(std::filesystem::path(dir) / "phone-pin.txt") << "abc"; }
    T(fm::phone_start(log_line, dir, g_port) && login("abc").status == 401);
    fm::phone_stop();

    T(g_log.find(pin) == std::string::npos && g_log.find(token) == std::string::npos && g_log.find("4321") == std::string::npos);
    std::cout << "Phone remote: " << checks << " checks passed.\n";
    return 0;
}
