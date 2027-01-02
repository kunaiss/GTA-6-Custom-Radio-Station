// Tests the real decoder and worker. Replace the waveOut endpoint (CI need not have speakers)
// and have a server's song cache "download" a local WAV; no external players or downloaders are started.
#include "../src/radio_engine.hpp"
#include "../src/server_music.hpp"
#include <windows.h>
#include <mmsystem.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
DWORD rate_hz, frame_size;
MMRESULT test_open(HWAVEOUT* dev, UINT, LPCWAVEFORMATEX fmt, DWORD_PTR, DWORD_PTR, DWORD) {
    rate_hz = fmt->nSamplesPerSec;
    frame_size = fmt->nBlockAlign;
    *dev = reinterpret_cast<HWAVEOUT>(1);
    return MMSYSERR_NOERROR;
}
MMRESULT test_device(HWAVEOUT) { return MMSYSERR_NOERROR; }
MMRESULT test_header(HWAVEOUT, WAVEHDR*, UINT) { return MMSYSERR_NOERROR; }
MMRESULT test_write(HWAVEOUT, WAVEHDR* hdr, UINT) {
    Sleep(hdr->dwBufferLength * 1000 / (rate_hz * frame_size));
    hdr->dwFlags |= WHDR_DONE;
    return MMSYSERR_NOERROR;
}
}
namespace fm {
SongCache fixture_plex("plex-"), fixture_subsonic("subsonic-");
SongCache* test_server_songs(const std::string& id) {
    for (SongCache* c : {&fixture_plex, &fixture_subsonic}) if (c->owns(id)) return c;
    return nullptr;
}
}
#define server_songs test_server_songs
#define waveOutOpen test_open
#define waveOutClose test_device
#define waveOutPause test_device
#define waveOutRestart test_device
#define waveOutReset test_device
#define waveOutPrepareHeader test_header
#define waveOutUnprepareHeader test_header
#define waveOutWrite test_write
#include "../src/radio_engine.cpp"

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {
void silent(const char*, ...) {}
void write_silence(const fs::path& path) {
    std::ofstream f(path, std::ios::binary);
    auto u16 = [&](uint16_t n) { f.write(reinterpret_cast<const char*>(&n), 2); };
    auto u32 = [&](uint32_t n) { f.write(reinterpret_cast<const char*>(&n), 4); };
    constexpr uint32_t rate = 22050, bytes = rate * 2 * 12;
    f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8); u32(16);
    u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
    f.write("data", 4); u32(bytes); f << std::string(bytes, '\0');
}
struct Fixture {
    fm::RadioEngine engine;
    explicit Fixture(const std::vector<std::wstring>& files, const std::wstring& resume = {},
                     int feed = 0, bool game_feed = false) {
        if (!resume.empty()) engine.set_resume(0, resume, 4.0);
        engine.set_feed(feed);
        engine.set_game_feed(game_feed);
        engine.start(silent, {{L"Local",""}, {L"Offline Spotify","",false,1},
                              {L"Offline playlist","fixture",true}}, files, false, 0, 0);
        engine.set_radio_clock(true);
        engine.set_clock_running(true);
        engine.heartbeat();
        engine.set_playing(true);
    }
    ~Fixture() { engine.stop(); }
    void pump(std::chrono::milliseconds ms) {
        auto until = std::chrono::steady_clock::now() + ms;
        do { engine.heartbeat(); Sleep(10); } while (std::chrono::steady_clock::now() < until);
    }
    template<class P> bool until(P accepts) {
        auto deadline = std::chrono::steady_clock::now() + 2500ms;
        do {
            if (accepts(engine.now_playing())) return true;
            pump(10ms);
        } while (std::chrono::steady_clock::now() < deadline);
        auto n = engine.now_playing();
        std::cerr << " (observed " << n.title << " at " << n.pos_s << " s)";
        return false;
    }
    bool hear(const char* title, double after = 0) {
        return until([&](const fm::NowPlaying& n) { return n.title == title && n.pos_s >= after && n.len_s > 0; });
    }
};
#define CHECK(expr) do { if (!(expr)) { std::cerr << " FAIL line " << __LINE__ << ": " #expr << '\n'; return false; } } while (0)
bool resume_in_order(const std::vector<std::wstring>& files, bool remote) {
    Fixture f(files, remote ? L"" : files[1]);
    if (remote) {
        f.engine.set_resume(2, L"plex-b", 4.0);
        f.engine.set_tracks(2, {{"plex-a","A","",12}, {"plex-b","B","",12}, {"plex-c","C","",12}});
        f.engine.prev_station();
    }
    CHECK(f.hear("B", 3.9));
    f.engine.next_track(); CHECK(f.hear("C"));
    f.engine.next_track(); CHECK(f.hear("A"));
    f.engine.next_track(); CHECK(f.hear("B"));
    return true;
}
bool unreadable_resume(std::vector<std::wstring> files) {
    files.back() += L".missing";
    Fixture f(files, files.back());
    CHECK(f.hear("A"));
    CHECK(f.engine.now_playing().pos_s < 3.0);
    return true;
}
bool refresh(const std::vector<std::wstring>& files, bool ready) {
    Fixture f(files);
    CHECK(f.hear("A", 0.1));
    f.engine.next_track(); CHECK(f.hear("B"));
    f.engine.set_tracks(2, ready ? std::vector<fm::YtTrack>{{"fixture","Fixture","",12}}
                                : std::vector<fm::YtTrack>{});
    CHECK(f.engine.track_list_state(2) == (ready ? 1 : 2));
    f.pump(150ms); f.engine.next_track();
    CHECK(f.hear("C"));
    return true;
}
bool remove_current(const std::vector<std::wstring>& files, const std::wstring& added, int scenario) {
    Fixture f(files);
    CHECK(f.hear("A", 0.1));
    if (scenario == 1) {
        f.engine.next_track(); CHECK(f.hear("B"));
        // Later old entries vanished too: prefer the old round's wrapped A to the new 0.
        f.engine.set_files({added, files[0]});
    } else {
        f.engine.set_files({files[1], files[2]});
        if (scenario == 2) {
            // A is still playing but no longer in the list. Inserting a file must not skip B.
            f.pump(160ms); f.engine.set_files({added, files[1], files[2]});
        }
    }
    f.pump(160ms); f.engine.next_track();
    CHECK(f.hear(scenario == 1 ? "A" : "B"));
    return true;
}
bool remote_refresh(const std::vector<std::wstring>& files, const std::string& server) {
    Fixture f(files);
    CHECK(f.hear("A", 0.1));
    std::vector<fm::YtTrack> list = {{server + "a","Remote A","",12}, {server + "b","Remote B","",12}};
    f.engine.set_tracks(2, list);
    f.engine.prev_station();
    CHECK(f.hear("Remote A"));
    int other = f.engine.add_station({L"Other playlist","fixture2",true});
    CHECK(other == 3);
    f.engine.set_tracks(other, {});
    f.engine.next_track(); CHECK(f.hear("Remote B"));
    f.engine.set_tracks(2, {{server + "c","Remote C","",12}});
    f.engine.next_track(); CHECK(f.hear("Remote C"));
    return true;
}
// Songs the server can't give are passed over, and seeking works in the ones it can.
bool server_trouble(const std::vector<std::wstring>& files) {
    Fixture f(files);
    f.engine.set_tracks(2, {{"subsonic-a","Remote A","Band",12}, {"subsonic-broken","Broken","",12}, {"subsonic-b","Remote B","",12}});
    f.engine.prev_station();
    CHECK(f.hear("Remote A", 0.1));
    CHECK(f.engine.now_playing().artist == "Band" && f.engine.now_playing().len_s == 12);
    f.engine.seek_by(5000); CHECK(f.hear("Remote A", 4.5));
    f.engine.next_track(); CHECK(f.hear("Remote B"));
    f.engine.set_tracks(2, {{"subsonic-broken","Broken","",12}});
    f.engine.next_track(); f.pump(300ms);
    f.engine.next_station(); CHECK(f.hear("A"));   // nothing playable there: other sources still work
    return true;
}
// A song picked from the list plays at once, also on another source, and the round goes on after it.
bool picked(const std::vector<std::wstring>& files) {
    Fixture f(files);
    CHECK(f.hear("A", 0.1));
    CHECK(f.engine.songs(0).files && *f.engine.songs(0).files == files && !f.engine.songs(0).tracks);
    CHECK(!f.engine.songs(1).files && !f.engine.songs(1).tracks && !f.engine.songs(2).tracks && !f.engine.songs(9).files);
    CHECK(!f.engine.play_song(-1, files[0]) && !f.engine.play_song(9, files[0]));
    CHECK(f.engine.play_song(0, files[1])); CHECK(f.hear("B", 0.1));
    f.engine.next_track(); CHECK(f.hear("C"));
    CHECK(f.engine.play_song(0, files[0])); CHECK(f.hear("A"));
    CHECK(f.engine.play_song(0, L"gone.wav")); CHECK(f.hear("B"));   // not there any more: on with the round
    // Another source; no old place of it is used.
    f.engine.set_resume(2, L"plex-b", 4.0);
    f.engine.set_tracks(2, {{"plex-a","Remote A","",12}, {"plex-b","Remote B","",12}, {"plex-c","Remote C","",12}});
    CHECK(f.engine.songs(2).tracks && f.engine.songs(2).tracks->size() == 3 && !f.engine.songs(2).files);
    CHECK(f.engine.play_song(2, L"plex-b")); CHECK(f.hear("Remote B")); CHECK(f.engine.now_playing().pos_s < 2);
    // Back on a source with its own clock: the pick, not the song it was on.
    CHECK(f.engine.play_song(0, files[2])); CHECK(f.hear("C"));
    CHECK(f.engine.now_playing().pos_s < 2);
    // A picked song comes before the ones waiting, which stay.
    CHECK(f.engine.queue_song(0, files[0], "A") && f.engine.play_song(0, files[1])); CHECK(f.hear("B", 0.1));
    CHECK(f.engine.queued(0).size() == 1);
    f.engine.next_track(); CHECK(f.hear("A")); CHECK(f.engine.queued(0).empty());
    return true;
}
// With shuffle, a new round begins with the song: the others follow, each once.
bool picked_in_shuffle(const std::vector<std::wstring>& files) {
    Fixture f(files);
    CHECK(f.hear("A", 0.1));
    f.engine.set_shuffle(true);
    f.pump(100ms);
    CHECK(f.engine.play_song(0, files[1])); CHECK(f.hear("B", 0.1));
    f.engine.next_track(); f.pump(200ms);
    const auto second = f.engine.now_playing().title;
    CHECK(second == "A" || second == "C");
    f.engine.next_track(); CHECK(f.hear(second == "A" ? "C" : "A"));
    return true;
}
// Queued songs come when the song ends or is skipped, each once, before the rest of the round.
bool queued_songs(const std::vector<std::wstring>& files) {
    Fixture f(files);
    CHECK(f.hear("A", 0.1));
    CHECK(f.engine.queue_song(0, files[2], "C") && f.engine.queue_song(0, L"gone.wav", "Gone") && f.engine.queue_song(0, files[0], "A"));
    CHECK(!f.engine.queue_song(1, files[0], "") && !f.engine.queue_song(9, files[0], ""));
    CHECK(f.engine.queued(0).size() == 3 && f.engine.queued(2).empty() && f.engine.queued(0)[0].label == "C");
    CHECK(f.engine.now_playing().title == "A");
    // Repeat comes first, then the queue.
    f.engine.set_repeat(true);
    f.engine.seek_by(10700);
    CHECK(f.until([](const fm::NowPlaying& n) { return n.pos_s > 10; }));
    CHECK(f.until([](const fm::NowPlaying& n) { return n.title == "A" && n.pos_s < 5; }));
    CHECK(f.engine.queued(0).size() == 3);
    f.engine.set_repeat(false);
    f.engine.seek_by(10700);
    CHECK(f.hear("C", 0.1)); CHECK(f.engine.queued(0).size() == 2);
    f.engine.prev_track(); CHECK(f.hear("A")); CHECK(f.engine.queued(0).size() == 2);   // back: not the queue
    f.engine.next_track(); f.pump(150ms); CHECK(f.hear("A")); CHECK(f.engine.queued(0).empty());   // the missing one is passed over
    f.engine.next_track(); CHECK(f.hear("C"));
    f.engine.next_track(); CHECK(f.hear("B"));
    CHECK(f.engine.queue_song(0, files[0], "A") && f.engine.queue_song(0, files[1], "B"));
    f.engine.unqueue_song(f.engine.queued(0)[0].id);
    CHECK(f.engine.queued(0).size() == 1 && f.engine.queued(0)[0].label == "B");
    for (int i = 0; i < 49; ++i) CHECK(f.engine.queue_song(0, files[0], ""));
    CHECK(!f.engine.queue_song(0, files[0], ""));
    return true;
}
bool clock_off(const std::vector<std::wstring>& files, bool spotify) {
    Fixture f(files);
    f.engine.set_radio_clock(false);
    CHECK(f.hear("A", 0.1));
    f.engine.next_track(); CHECK(f.hear("B"));
    f.engine.seek_by(3200); CHECK(f.hear("B", 3.0));
    const double before = f.engine.now_playing().pos_s;
    if (spotify) {
        f.engine.next_station();
        CHECK(f.until([](const fm::NowPlaying& n) { return n.len_s == 0; }));
    } else {
        f.engine.set_tracks(2, {{"plex-x","Remote X","",12}});
        f.engine.prev_station(); CHECK(f.hear("Remote X"));
    }
    f.pump(950ms);
    if (spotify) f.engine.prev_station(); else f.engine.next_station();
    CHECK(f.hear("B"));
    double moved = f.engine.now_playing().pos_s - before;
    CHECK(moved >= -0.10 && moved < 0.50);
    f.engine.next_track(); CHECK(f.hear("C"));
    return true;
}
bool detour(const std::vector<std::wstring>& files, bool pause, bool cross_end) {
    Fixture f(files);
    CHECK(f.hear("A", 0.15));
    if (cross_end) { f.engine.seek_by(10700); CHECK(f.hear("A", 10.7)); }
    const auto before = f.engine.now_playing().pos_s;
    f.engine.next_station();
    CHECK(f.until([](const fm::NowPlaying& n) { return n.len_s == 0; }));
    if (pause) f.engine.set_clock_running(false);
    f.pump(cross_end ? 1900ms : 1300ms);
    f.engine.set_clock_running(true);
    f.engine.prev_station();
    if (cross_end) { CHECK(f.hear("B")); CHECK(f.engine.now_playing().pos_s > 0.25); }
    else {
        // Check the first restored position, not where the song eventually gets to.
        CHECK(f.hear("A"));
        double moved = f.engine.now_playing().pos_s - before;
        std::cout << " detour progress=" << moved << " s";
        CHECK(pause ? moved < 0.50 : moved >= 1.0 && moved < 2.0);
    }
    return true;
}
// Tuning away with radio_clock=1 flushes stale ring audio immediately, rolls local tracks forward
// in the background while away (updating now_playing for the wheel), and resumes at the right spot.
bool away_background_rollover(const std::vector<std::wstring>& files) {
    fm::game_audio_install(silent);
    Fixture f(files, {}, 7, true);
    CHECK(f.hear("A", 0.15));
    f.engine.seek_by(10800);
    CHECK(f.hear("A", 10.7));
    f.pump(120ms);
    const uint64_t before_cursor = fm::game_feed_reader_start(48000 * 15 / 100, 7);
    CHECK(fm::game_feed_reader_ahead(before_cursor, 7) > 0);
    f.engine.set_playing(false);
    // Stale audio must be flushed while away so tuning back cannot briefly replay Song A.
    auto flush_deadline = std::chrono::steady_clock::now() + 500ms;
    while (fm::game_feed_reader_ahead(before_cursor, 7) > 0 && std::chrono::steady_clock::now() < flush_deadline)
        f.pump(10ms);
    CHECK(fm::game_feed_reader_ahead(before_cursor, 7) == 0);
    // While still away (playing_ == false), Song A ends and rolls over to Song B in the background.
    CHECK(f.until([](const fm::NowPlaying& n) { return n.title == "B"; }));
    CHECK(fm::game_feed_reader_ahead(before_cursor, 7) == 0);
    f.pump(350ms);
    f.engine.set_playing(true);
    CHECK(f.hear("B", 0.25));
    auto ready_deadline = std::chrono::steady_clock::now() + 500ms;
    const uint64_t after_cursor = fm::game_feed_reader_start(48000 * 15 / 100, 7);
    while (fm::game_feed_reader_ahead(after_cursor, 7) < 48000 * 8 / 100 && std::chrono::steady_clock::now() < ready_deadline)
        f.pump(10ms);
    CHECK(fm::game_feed_reader_ahead(after_cursor, 7) >= 48000 * 8 / 100);
    CHECK(fm::game_feed_is_fast(7));
    return true;
}
// Songs that go by while you are away come from the round: a queued one waits until you are back, then comes next.
bool queue_waits_while_away(const std::vector<std::wstring>& files) {
    Fixture f(files);
    CHECK(f.hear("A", 0.15));
    CHECK(f.engine.queue_song(0, files[2], "C"));
    f.engine.seek_by(10800);
    CHECK(f.hear("A", 10.7));
    f.engine.set_playing(false);
    CHECK(f.until([](const fm::NowPlaying& n) { return n.title == "B"; }));
    CHECK(f.engine.queued(0).size() == 1);
    f.engine.set_playing(true);
    CHECK(f.hear("B")); CHECK(f.engine.queued(0).size() == 1);
    f.engine.next_track(); CHECK(f.hear("C")); CHECK(f.engine.queued(0).empty());
    return true;
}
// Short away detours (< 3 s) on local files still advance continuously instead of snapping back.
bool away_short_advance(const std::vector<std::wstring>& files) {
    Fixture f(files);
    CHECK(f.hear("A", 0.2));
    f.engine.seek_by(2000);
    CHECK(f.hear("A", 1.9));
    const double before = f.engine.now_playing().pos_s;
    f.engine.set_playing(false);
    f.pump(1100ms);
    f.engine.set_playing(true);
    CHECK(f.hear("A", before + 0.7));
    const double moved = f.engine.now_playing().pos_s - before;
    CHECK(moved >= 0.7 && moved < 2.2);
    return true;
}
// Pause menu (clock_running=false) keeps buffered ring audio intact and holds song position.
bool pause_keeps_ring(const std::vector<std::wstring>& files) {
    fm::game_audio_install(silent);
    Fixture f(files, {}, 8, true);
    CHECK(f.hear("A", 0.15));
    f.pump(150ms);
    const uint64_t cursor = fm::game_feed_reader_start(48000 * 15 / 100, 8);
    CHECK(fm::game_feed_reader_ahead(cursor, 8) > 0);
    const double before = f.engine.now_playing().pos_s;
    f.engine.set_clock_running(false);
    f.engine.set_playing(false);
    f.pump(500ms);
    CHECK(fm::game_feed_reader_ahead(cursor, 8) > 0);
    f.engine.set_clock_running(true);
    f.engine.set_playing(true);
    CHECK(f.hear("A"));
    CHECK(f.engine.now_playing().pos_s - before < 0.60);
    return true;
}
}
// A group: each source has its own volume, or the one all share.
static bool check_source_settings() {
    fm::RadioEngine e;
    e.start(silent, {{L"One", ""}, {L"Two", ""}, {L"Three", ""}}, {}, true, 60, 0);
    e.set_source_volume(0, 80);
    e.set_source_volume(1, 20);
    e.set_source_shuffle(1, 0);
    bool ok = e.volume() == 80 && e.source_shuffle(0) && !e.source_shuffle(1);
    e.next_station();
    ok = ok && e.volume() == 20;
    e.set_source_volume(1, 25);
    e.set_volume(50);
    ok = ok && e.volume() == 25 && e.source_volume(0) == 80;
    e.next_station();
    ok = ok && e.volume() == 50;
    e.set_shuffle(false);
    ok = ok && !e.source_shuffle(0) && !e.source_shuffle(2);
    e.stop();
    return ok;
}
int wmain(int argc, wchar_t** argv) {
    if (argc == 5 && std::wstring(argv[1]) == L"--live") {
        fm::YtConfig cfg;
        cfg.dir = argv[2];
        cfg.auto_download = false;
        cfg.auto_update = false;
        fm::yt_start(silent, cfg, {}, [](int, std::vector<fm::YtTrack>) {});
        const auto tools_deadline = std::chrono::steady_clock::now() + 10s;
        while (!fm::yt_tools_ready() && std::chrono::steady_clock::now() < tools_deadline) Sleep(20);
        if (!fm::yt_tools_ready()) {
            std::cerr << "Live test tools are unavailable.\n";
            fm::yt_stop();
            return 1;
        }
        fm::Station a{L"AAC", fm::narrow(argv[3])};
        fm::Station b{L"HLS", fm::narrow(argv[4])};
        a.live_ffmpeg = b.live_ffmpeg = true;
        fm::RadioEngine engine;
        engine.start(silent, {a, b}, {}, false, 0, 0);
        engine.set_playing(true);
        auto hear_live = [&](const char* title) {
            const auto deadline = std::chrono::steady_clock::now() + 45s;
            while (std::chrono::steady_clock::now() < deadline) {
                engine.heartbeat();
                auto np = engine.now_playing();
                if (np.title == title && np.pos_s > 0.3 && np.len_s == 0) return true;
                Sleep(20);
            }
            return false;
        };
        const bool aac = hear_live("AAC");
        engine.next_station();
        const bool hls = hear_live("HLS");
        engine.stop();
        fm::yt_stop();
        std::cout << "AAC: " << (aac ? "PASS" : "FAIL") << "\nHLS: " << (hls ? "PASS" : "FAIL") << '\n';
        return aac && hls ? 0 : 1;
    }
    if (argc != 2 || !fs::create_directories(argv[1])) {
        std::cerr << "Supply a fresh fixture directory.\n"; return 2;
    }
    fs::path root = argv[1];
    std::vector<std::wstring> files;
    for (auto name : {L"A.wav", L"B.wav", L"C.wav"}) {
        write_silence(root / name); files.push_back((root / name).wstring());
    }
    auto added = (root / L"0.wav").wstring(); write_silence(added);
    const auto download = [&](const std::string& id, const std::wstring& to) -> std::string {
        std::error_code ec;
        return id.ends_with("broken") || !fs::copy_file(files[0], to, ec) ? "" : ".wav";
    };
    fm::fixture_plex.start(silent, (root / L"plex").wstring(), 256, download);
    fm::fixture_subsonic.start(silent, (root / L"subsonic").wstring(), 256, download);
    int failures = 0;
    auto run = [&](const char* name, bool pass) {
        std::cout << ' ' << name << (pass ? ": PASS\n" : ": FAIL\n"); failures += !pass;
    };
    run("resume in order, local", resume_in_order(files, false));
    run("resume in order, server", resume_in_order(files, true));
    run("unreadable last song on resume wraps to first", unreadable_resume(files));
    run("unrelated playlist ready", refresh(files, true));
    run("unrelated playlist empty", refresh(files, false));
    run("removed current", remove_current(files, added, 0));
    run("removed current and successors, wrap old order", remove_current(files, added, 1));
    run("two updates while removed track still plays", remove_current(files, added, 2));
    run("Spotify detour", detour(files, false, false));
    run("paused Spotify detour", detour(files, true, false));
    run("Spotify detour across track end", detour(files, false, true));
    run("current versus unrelated remote playlist refresh", remote_refresh(files, "plex-"));
    run("the same with Subsonic", remote_refresh(files, "subsonic-"));
    run("Subsonic songs that can't be had", server_trouble(files));
    run("clock Off, Spotify detour holds position and order", clock_off(files, true));
    run("clock Off, library detour holds position and order", clock_off(files, false));
    run("a song you pick, on this source and another", picked(files));
    run("a song you pick, with shuffle", picked_in_shuffle(files));
    run("songs you queue", queued_songs(files));
    run("a queued song while you are away", queue_waits_while_away(files));
    run("away background rollover and stale ring flush", away_background_rollover(files));
    run("away short advance without 3s cliff", away_short_advance(files));
    run("pause menu keeps ring and position", pause_keeps_ring(files));
    run("a group: volume and shuffle for each source", check_source_settings());
    fm::fixture_plex.stop();
    fm::fixture_subsonic.stop();
    return failures ? 1 : 0;
}
