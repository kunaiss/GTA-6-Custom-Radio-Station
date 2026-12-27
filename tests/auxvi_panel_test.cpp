// The cover library under the wheel, from the music folder to the game's sprite calls: the plugin's own code with a
// made-up runner around it (fake_vise_core.cpp) and a sound device that makes no sound (silent_engine.cpp). No game, no network.
//   gta6cr_panel_test <new folder>                                    the checks
//   gta6cr_panel_test --pictures <radio data folder> <screenshot> <folder>   draws what the game would, as PNGs
// By hand, with the network: a real link, listed, shown and played by the mod's own YouTube code.
//   gta6cr_panel_test --youtube <radio data folder> <link> <screenshot> <folder>
#include "../src/plugin.cpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <wincodec.h>
#include <wrl/client.h>
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;

#define REQUIRE(expr)                                                                                                  \
    do {                                                                                                               \
        if (!(expr)) {                                                                                                 \
            std::cerr << "FAIL " << __LINE__ << " " << #expr << std::endl;                                             \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (0)

using PictureFn = uint64_t (*)(const char* name, uint32_t w, uint32_t h, const uint8_t* rgba);
extern "C" void fake_runner(bool ready, PictureFn on_picture, WORD buttons, SHORT rx, SHORT ry);
extern "C" void fake_key(int key, bool down);

namespace {
struct Picture { uint32_t w = 0, h = 0; std::vector<uint8_t> rgba; int given = 0; ULONGLONG drawn = 0; bool torn = false; };
struct Sprite { uint64_t key; float x, y, w, h, u0, v0, u1, v1; uint8_t color[4]; };
std::map<uint64_t, Picture> g_pictures;   // the game's, by VISE's key
std::vector<Sprite> g_sprites;            // drawn in this frame
int g_bad_calls = 0;
XINPUT_STATE g_seen{};                    // the pad as the game was told of it
bool g_vise_ready = true;
int g_volume_asked = 0;

uint64_t on_picture(const char* name, uint32_t w, uint32_t h, const uint8_t* rgba)
{
    const uint64_t key = std::hash<std::string>{}(name) | 1;
    Picture& p = g_pictures[key];
    // Given again while a frame that draws from it may still be on its way: some runners crash on that.
    if (p.drawn && GetTickCount64() - p.drawn < 250) p.torn = true;
    p.w = w; p.h = h; ++p.given;
    p.rgba.assign(rgba, rgba + size_t(w) * h * 4);
    return key;
}

vise_status_t VISE_CALL on_native(void*, uint64_t hash, vise_native_ctx_v1* c)
{
    if (hash != 0x9F47B86CD5A28148ull) return VISE_OK;
    const auto real = [&](int i) { float f; const uint32_t bits = uint32_t(c->args[i]); std::memcpy(&f, &bits, 4); return f; };
    const auto it = g_pictures.find(c->args[0]);
    if (c->arg_count != 15 || it == g_pictures.end()) { ++g_bad_calls; return VISE_OK; }
    it->second.drawn = GetTickCount64();
    Sprite s{c->args[0], real(2), real(3), real(4), real(5), real(11), real(12), real(13), real(14), {}};
    for (int i = 0; i < 4; ++i) s.color[i] = uint8_t(c->args[7 + i]);
    g_sprites.push_back(s);
    return VISE_OK;
}

// One frame: the game reads its pad, then the mod's tick runs. wheel: the radio wheel is open on Custom.
void frame(WORD buttons = 0, SHORT rx = 0, SHORT ry = 0, bool wheel = true, int wait_ms = 10)
{
    fake_runner(g_vise_ready, on_picture, buttons, rx, ry);
    g_seen = {};
    XInputGetState(0, &g_seen);
    g_sprites.clear();
    g_engine.heartbeat();
    poll_pad();
    library_tick(wheel, true, 1.f, [](int d) { g_volume_asked += d; return 90 + g_volume_asked; });
    Sleep(wait_ms);
}
constexpr WORD kLeft = XINPUT_GAMEPAD_DPAD_LEFT;
void frames(int n) { while (n-- > 0) frame(kLeft); }
// A button or a push of the stick, with D-pad Left held as always.
void press(WORD button, SHORT rx = 0, SHORT ry = 0)
{
    for (int i = 0; i < 3; ++i) frame(WORD(kLeft | button), rx, ry);
    frames(3);
}
void push_down() { press(0, 0, -32768); }
void push_right() { press(0, 32767, 0); }
void push_up() { press(0, 0, 32767); }
void push_left() { press(0, -32768, 0); }
// A key, with the wheel held open by another; true when the game saw it.
bool key(int vk)
{
    fake_key(vk, true);
    for (int i = 0; i < 3; ++i) frame();
    const bool seen = GetAsyncKeyState(vk) & 0x8000;
    fake_key(vk, false);
    for (int i = 0; i < 3; ++i) frame();
    return seen;
}
template <class F> bool until(F done, int ms = 8000)
{
    for (const ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end;) {
        if (done()) return true;
        frames(1);
    }
    return done();
}
// The songs of what was just opened are there: down goes on to the first of them, and up is back on Play.
bool songs_in_view()
{
    const auto on_a_song = [] { return std::any_of(g_sprites.begin(), g_sprites.end(), [](const Sprite& s) { return s.w > .55f && s.w < .62f; }); };
    const bool there = until([&] { push_down(); return on_a_song(); });
    push_up();
    return there && !on_a_song();
}
bool plays(const std::string& title) { return until([&] { const auto n = g_engine.now_playing(); return n.title == title && n.len_s > 0; }); }

void write_wav(const fs::path& path, int seconds)
{
    fs::create_directories(path.parent_path());
    std::ofstream f(path, std::ios::binary);
    auto u16 = [&](uint16_t n) { f.write(reinterpret_cast<const char*>(&n), 2); };
    auto u32 = [&](uint32_t n) { f.write(reinterpret_cast<const char*>(&n), 4); };
    const uint32_t rate = 8000, bytes = rate * 2 * seconds;
    f.write("RIFF", 4); u32(36 + bytes); f.write("WAVEfmt ", 8); u32(16);
    u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
    f.write("data", 4); u32(bytes); f << std::string(bytes, '\0');
}

bool write_png(const fs::path& path, UINT w, UINT h, const std::vector<uint8_t>& rgba)
{
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> enc;
    ComPtr<IWICBitmapFrameEncode> out;
    ComPtr<IWICBitmap> bmp;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    ComPtr<IWICFormatConverter> conv;
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
           SUCCEEDED(f->CreateBitmapFromMemory(w, h, GUID_WICPixelFormat32bppRGBA, w * 4, (UINT)rgba.size(), const_cast<BYTE*>(rgba.data()), &bmp)) &&
           SUCCEEDED(f->CreateFormatConverter(&conv)) &&
           SUCCEEDED(conv->Initialize(bmp.Get(), format, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)) &&
           SUCCEEDED(f->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
           SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
           SUCCEEDED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache)) && SUCCEEDED(enc->CreateNewFrame(&out, nullptr)) &&
           SUCCEEDED(out->Initialize(nullptr)) && SUCCEEDED(out->SetSize(w, h)) && SUCCEEDED(out->SetPixelFormat(&format)) &&
           SUCCEEDED(out->WriteSource(conv.Get(), nullptr)) && SUCCEEDED(out->Commit()) && SUCCEEDED(enc->Commit());
}

// The frame's sprites over `screen` (w x h, RGBA) as the game draws them: each picture stretched over its area, tinted.
void draw_sprites(std::vector<uint8_t>& screen, int w, int h)
{
    for (const Sprite& s : g_sprites) {
        const Picture& p = g_pictures.at(s.key);
        const float left = (s.x - s.w / 2) * w, top = (s.y - s.h / 2) * h, wide = s.w * w, tall = s.h * h;
        for (int y = std::max(0, (int)std::ceil(top - .5f)); y < h && y + .5f < top + tall; ++y)
            for (int x = std::max(0, (int)std::ceil(left - .5f)); x < w && x + .5f < left + wide; ++x) {
                const float u = (s.u0 + (s.u1 - s.u0) * (x + .5f - left) / wide) * p.w - .5f;
                const float v = (s.v0 + (s.v1 - s.v0) * (y + .5f - top) / tall) * p.h - .5f;
                const int x0 = (int)std::floor(u), y0 = (int)std::floor(v);
                float c[4] = {};
                for (int k = 0; k < 4; ++k) {
                    const int px = std::clamp(x0 + (k & 1), 0, (int)p.w - 1), py = std::clamp(y0 + (k >> 1), 0, (int)p.h - 1);
                    const float part = (k & 1 ? u - x0 : 1 - (u - x0)) * (k >> 1 ? v - y0 : 1 - (v - y0));
                    for (int i = 0; i < 4; ++i) c[i] += part * p.rgba[(size_t(py) * p.w + px) * 4 + i];
                }
                uint8_t* to = &screen[(size_t(y) * w + x) * 4];
                const float a = c[3] / 255 * s.color[3] / 255;
                for (int i = 0; i < 3; ++i) to[i] = (uint8_t)std::clamp(to[i] * (1 - a) + c[i] * s.color[i] / 255 * a + .5f, 0.f, 255.f);
            }
    }
}

struct List { const char* name; const char* id; int kind; std::vector<fm::YtTrack> songs; };

// Custom as the plugin sets it up at its start, with these sources and the switch of radio.ini.
void start_custom(const fs::path& dir, const std::vector<List>& lists, bool library)
{
    static vise_host_api_v1 host{};
    host.size = sizeof host;
    host.invoke_native = on_native;
    g_xinput = reinterpret_cast<XInputGetStateFn>(GetProcAddress(GetModuleHandleW(L"vise_core.dll"), "XInputGetState"));
    g_cfg = parse_config(library ? "auxvi_panel=on\nshuffle=0\n" : "auxvi_panel=off\nshuffle=0\n");
    g_dir = dir.wstring();
    plex_scope = "plex:";
    subsonic_scope = "subsonic:";
    std::vector<std::wstring> files;
    scan_music((dir / L"music").wstring(), files);
    std::vector<fm::Station> stations{{L"Local Music", ""}};
    source_ids.fill({});
    source_ids[0] = "local";
    for (const List& l : lists) {
        source_ids[stations.size()] = l.id;
        stations.push_back({widen(l.name), l.id, true});
    }
    if (g_cfg.auxvi_panel && g_cfg.wheel_mode && fm::panel_start(&logf, &host, g_dir)) fm::panel_set_files(files);
    g_engine.start(&logf, stations, files, g_cfg.shuffle, 0, 0);
    for (size_t i = 0; i < lists.size(); ++i)
        if (!lists[i].songs.empty()) g_engine.set_tracks((int)i + 1, lists[i].songs);
    g_engine.set_playing(true);
    g_custom_live = true;
}

struct Stop {
    ~Stop() { fm::panel_stop(); g_engine.stop(); }
};

int checks(const fs::path& root)
{
    REQUIRE(!fs::exists(root));
    if (std::getenv("PANEL_LOG")) g_log_file = stdout;
    for (const char* f : {"loose one", "loose two"}) write_wav(root / L"music" / (std::string(f) + ".wav"), 30);
    for (const char* f : {"01 First", "02 Second", "03 Third"}) write_wav(root / L"music" / L"Night Drive" / (std::string(f) + ".wav"), 30);
    for (int i = 1; i <= 60; ++i) write_wav(root / L"music" / L"\u0416 Gym" / (std::to_string(i) + ".wav"), 1);
    REQUIRE(write_png(root / L"music" / L"Night Drive" / L"cover.png", 40, 20, [] {
        std::vector<uint8_t> p(40 * 20 * 4, 255);   // red, with blue ends that the square cuts off
        for (int i = 0; i < 40 * 20; ++i) { const bool end = i % 40 < 10 || i % 40 >= 30; p[i * 4] = end ? 0 : 255; p[i * 4 + 1] = 0; p[i * 4 + 2] = end ? 255 : 0; }
        return p;
    }()));
    // The switch: on when radio.ini says so or says nothing.
    REQUIRE(parse_config(kDefaultIni).auxvi_panel && parse_config("").auxvi_panel && parse_config("auxvi_panel=1\n").auxvi_panel);
    REQUIRE(!parse_config("auxvi_panel=off\n").auxvi_panel && !parse_config("auxvi_panel=OFF\n").auxvi_panel && !parse_config("auxvi_panel=0\n").auxvi_panel);
    std::puts("PASS the switch in radio.ini");
    {
        std::vector<uint8_t> square;
        const auto song = (root / L"music" / L"Night Drive" / L"01 First.wav").wstring();
        REQUIRE(fm::cover_square(song, 16, true, square) && square.size() == 16 * 16 * 4);
        bool red = true;
        for (size_t i = 0; i < square.size(); i += 4) red = red && square[i] > 200 && square[i + 2] < 60;
        REQUIRE(red);
        REQUIRE(!fm::cover_square((root / L"music" / L"loose one.wav").wstring(), 16, true, square));
        std::puts("PASS a folder's picture as a square cut from its middle");
    }
    const std::vector<List> lists{{"Road Trip", "yt:1", AUXVI_YOUTUBE, {{"aaaaaaaaaaa", "Song A", "Band", 100}, {"bbbbbbbbbbb", "Song B", "Band", 100}}},
                                  {"Still loading", "yt:2", AUXVI_YOUTUBE, {}},
                                  {"Server mix", "plex:list:3", AUXVI_PLEX, {{"plex-1", "Song P", "Band", 100}}}};

    {   // Off: nothing of it runs, and the pad is what it was.
        Stop stop;
        start_custom(root, lists, false);
        for (int i = 0; i < 20; ++i) frame(kLeft | XINPUT_GAMEPAD_A, 0, -32768);
        REQUIRE(!fm::panel_on() && !fm::panel_shown() && g_sprites.empty() && g_pictures.empty());
        REQUIRE(g_pad_now == (kLeft | XINPUT_GAMEPAD_A) && g_seen.Gamepad.wButtons == g_pad_now && g_seen.Gamepad.sThumbRY == -32768);
        REQUIRE(plays("01 First") || plays("loose one") || plays("1"));
    }
    std::puts("PASS switched off: no picture, no sprite, no thread, the pad untouched, the music plays");

    Stop stop;
    start_custom(root, lists, true);
    REQUIRE(fm::panel_on() && g_engine.track_list(1)->size() == 2 && !g_engine.track_list(2));
    // VISE's table comes a moment after the plugins: until then the wheel is as it was.
    g_vise_ready = false;
    frames(5);
    REQUIRE(!fm::panel_shown() && g_sprites.empty());
    g_vise_ready = true;
    REQUIRE(until([] { return fm::panel_shown(); }));
    // On the wheel every button is still the game's, only the stick's way down isn't.
    frame(kLeft | XINPUT_GAMEPAD_A, 0, -9000);
    REQUIRE(g_seen.Gamepad.wButtons == (kLeft | XINPUT_GAMEPAD_A) && g_seen.Gamepad.sThumbRY == 0 && g_pad_now == g_seen.Gamepad.wButtons);
    frames(3);
    push_down();
    REQUIRE(auxvi_panel_state() == 2);
    for (WORD b : {XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_RIGHT_SHOULDER}) {
        frame(WORD(kLeft | b), 12000, 12000);
        REQUIRE(g_seen.Gamepad.wButtons == (kLeft | b) && g_seen.Gamepad.sThumbRX == 0 && g_pad_now == g_seen.Gamepad.wButtons);
    }
    std::puts("PASS shown under the wheel; inside, the game and the mod's own wheel buttons see D-pad Left held and nothing of the rest");

    // Home: the folders (loose songs first, then by name), then the YouTube playlist that has loaded, then Plex.
    const auto sources = library_sources();
    REQUIRE(sources.size() == 4 && sources[1].tracks && !sources[2].tracks && sources[3].kind == AUXVI_PLEX);
    REQUIRE(until([] { return g_engine.now_playing().len_s > 0; }));
    push_down();                        // the first folder: Local Music
    push_right();                       // Night Drive
    press(XINPUT_GAMEPAD_A);            // open
    REQUIRE(songs_in_view());
    push_down();
    push_down();                        // its second song
    press(XINPUT_GAMEPAD_A);
    REQUIRE(plays("02 Second"));
    g_engine.next_track();
    REQUIRE(plays("03 Third"));
    std::puts("PASS a song picked in a folder plays, and the folder goes on after it");

    press(XINPUT_GAMEPAD_X);
    REQUIRE(g_user_paused);
    press(XINPUT_GAMEPAD_X);
    REQUIRE(!g_user_paused);
    press(XINPUT_GAMEPAD_Y);
    REQUIRE(until([] { return g_engine.now_playing().title != "03 Third"; }));
    for (int i = 0; i < 30; ++i) frame(kLeft | XINPUT_GAMEPAD_B);   // held, with the stick: the volume
    for (int i = 0; i < 3; ++i) frame(kLeft | XINPUT_GAMEPAD_B, 0, 32767);
    frames(3);
    REQUIRE(g_volume_asked == g_cfg.volume_step);
    std::puts("PASS pause, next song and volume");

    // Shuffle on, then a song of the big folder: the rest of that folder comes before anything else.
    g_cfg.shuffle = true;
    g_engine.set_shuffle(true);
    const std::wstring gym = (root / L"music" / L"\u0416 Gym").wstring();
    REQUIRE(g_engine.play_song(0, gym + L"\\7.wav") && plays("7"));
    std::set<std::string> heard{"7"};
    for (int i = 0; i < 12; ++i) {
        const std::string before = g_engine.now_playing().title;
        g_engine.next_track();
        REQUIRE(until([&] { return g_engine.now_playing().title != before; }));
        int st = -1; std::wstring song; double pos = 0;
        REQUIRE(until([&] { return g_engine.now_song(st, song, pos) && song.starts_with(gym) && !heard.count(narrow(song)); }));
        heard.insert(narrow(song));
    }
    g_cfg.shuffle = false;
    g_engine.set_shuffle(false);
    REQUIRE(!g_engine.play_song(99, L"x") && !g_engine.play_song(-1, L"x"));
    std::puts("PASS with shuffle on, the picked song first and its folder after it, no song twice");

    // B twice to the row of pages, once more back to the wheel, whose buttons are the game's again; then let go.
    press(XINPUT_GAMEPAD_B);
    press(XINPUT_GAMEPAD_B);
    REQUIRE(auxvi_panel_state() == 2);
    press(XINPUT_GAMEPAD_B);
    REQUIRE(auxvi_panel_state() == 1);
    frame(kLeft | XINPUT_GAMEPAD_X);
    REQUIRE(g_seen.Gamepad.wButtons == (kLeft | XINPUT_GAMEPAD_X));
    for (int i = 0; i < 30; ++i) frame(0, 0, 0, false);
    REQUIRE(!fm::panel_shown() && g_sprites.empty());
    frame(XINPUT_GAMEPAD_A, 5000, -20000, false);
    REQUIRE(g_seen.Gamepad.wButtons == XINPUT_GAMEPAD_A && g_seen.Gamepad.sThumbRX == 5000 && g_seen.Gamepad.sThumbRY == -20000);
    std::puts("PASS back to the wheel and gone with it, the pad the game's own again");

    // From the keyboard: the wheel is open, and no controller's D-pad Left was down.
    Sleep(1100);
    for (int i = 0; i < 3; ++i) frame();
    REQUIRE(auxvi_panel_state() == 1 && key(VK_RETURN) && auxvi_panel_state() == 1);
    REQUIRE(!key('K') && auxvi_panel_state() == 2);
    REQUIRE(!key('K') && !key(VK_RETURN) && key(VK_LEFT) && key('W'));   // Local Music is opened; the car's keys stay its own
    for (int i = 0; i < 20; ++i) frame();
    REQUIRE(!key('K') && !key(VK_RETURN) && g_seen.Gamepad.wButtons == 0);
    REQUIRE(plays("loose one"));
    for (int i = 0; i < 3; ++i) REQUIRE(!key(VK_BACK));
    REQUIRE(auxvi_panel_state() == 1 && key(VK_BACK));
    for (int i = 0; i < 30; ++i) frame(0, 0, 0, false);
    fake_key('K', true);
    REQUIRE(!fm::panel_shown() && (GetAsyncKeyState('K') & 0x8000));
    fake_key('K', false);
    std::puts("PASS the same from the keyboard, and the game sees none of its keys meanwhile");

    size_t held = 0;
    for (const auto& [key, p] : g_pictures) { held += p.rgba.size(); REQUIRE(!p.torn); }
    REQUIRE(g_bad_calls == 0 && g_pictures.size() <= 6);
    std::printf("PASS no picture given again within 250 ms of being drawn; %zu pictures, %zu KB\n", g_pictures.size(), held / 1024);
    fm::panel_stop();
    frame(kLeft | XINPUT_GAMEPAD_A, 0, -32768);
    REQUIRE(g_seen.Gamepad.wButtons == (kLeft | XINPUT_GAMEPAD_A) && g_seen.Gamepad.sThumbRY == -32768 && !fm::panel_shown());
    std::puts("PASS stopped: the runner's own XInputGetState is back in its place");
    return 0;
}

// lists.txt: "#<kind> <id> <name>" and under it "<song id>|<title>|<artist>|<seconds>".
std::vector<List> read_lists(const fs::path& file, std::deque<std::string>& texts)
{
    std::vector<List> out;
    std::ifstream f(file);
    for (std::string line; std::getline(f, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line[0] == '#') {
            const size_t a = line.find(' '), b = line.find(' ', a + 1);
            texts.push_back(line.substr(a + 1, b - a - 1));
            texts.push_back(line.substr(b + 1));
            out.push_back({texts.back().c_str(), texts[texts.size() - 2].c_str(), atoi(line.c_str() + 1), {}});
            continue;
        }
        const size_t a = line.find('|'), b = line.find('|', a + 1), c = line.find('|', b + 1);
        out.back().songs.push_back({line.substr(0, a), line.substr(a + 1, b - a - 1), line.substr(b + 1, c - b - 1), atof(line.c_str() + c + 1)});
    }
    return out;
}

// A picture of the game, over which the frame's sprites are drawn as it would draw them.
struct Screen {
    fs::path out;
    std::vector<uint8_t> screen;
    UINT w = 0, h = 0;
    bool load(const fs::path& screenshot, const fs::path& folder)
    {
        ComPtr<IWICImagingFactory> f;
        ComPtr<IWICBitmapDecoder> dec;
        ComPtr<IWICBitmapFrameDecode> pic;
        ComPtr<IWICFormatConverter> conv;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) ||
            FAILED(f->CreateDecoderFromFilename(screenshot.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) ||
            FAILED(dec->GetFrame(0, &pic)) || FAILED(pic->GetSize(&w, &h)) || FAILED(f->CreateFormatConverter(&conv)) ||
            FAILED(conv->Initialize(pic.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            return false;
        screen.resize(size_t(w) * h * 4);
        g_game_w = (int)w;
        g_game_h = (int)h;
        out = folder;
        fs::create_directories(out);
        return SUCCEEDED(conv->CopyPixels(nullptr, w * 4, (UINT)screen.size(), screen.data()));
    }
    bool save(const char* name, bool keyboard = false) const
    {
        for (int i = 0; i < 60; ++i) frame(keyboard ? 0 : kLeft);   // the covers come, and the last painting is taken
        auto picture = screen;
        draw_sprites(picture, (int)w, (int)h);
        std::printf("%s: %zu sprites\n", name, g_sprites.size());
        return write_png(out / name, w, h, picture);
    }
};

int youtube(const fs::path& data, const std::string& link, const fs::path& screenshot, const fs::path& out)
{
    Screen screen;
    REQUIRE(screen.load(screenshot, out));
    g_log_file = stdout;
    Stop stop;
    start_custom(data, {{"YouTube", "yt:1", AUXVI_YOUTUBE, {}}}, true);
    fm::yt_start(&logf, {data.wstring(), true, false, 200}, {link}, [](int, std::vector<fm::YtTrack> songs) { g_engine.set_tracks(1, std::move(songs)); });
    struct End { ~End() { fm::yt_stop(); } } end;
    REQUIRE(until([] { return g_engine.track_list(1) != nullptr; }, 240000) && !g_engine.track_list(1)->empty());
    frames(150);
    push_down();
    push_right();
    push_right();
    push_down();
    REQUIRE(screen.save("youtube-1.png"));
    press(XINPUT_GAMEPAD_A);
    REQUIRE(songs_in_view());
    push_down();
    push_down();
    frames(300);
    press(XINPUT_GAMEPAD_A);
    const fm::YtTrack second = g_engine.track_list(1)->at(1);
    REQUIRE(until([&] { const auto n = g_engine.now_playing(); return n.title == second.title && n.pos_s > 5; }, 90000));
    REQUIRE(screen.save("youtube-2.png"));
    std::printf("PASS %zu songs listed, the second picked and playing: %s\n", g_engine.track_list(1)->size(), second.title.c_str());
    return 0;
}

int pictures(const fs::path& data, const fs::path& screenshot, const fs::path& out)
{
    std::deque<std::string> texts;
    const auto lists = read_lists(data / L"lists.txt", texts);
    Screen screen;
    REQUIRE(screen.load(screenshot, out));
    const auto save = [&](const char* name) { return screen.save(name); };
    {
        Stop stop;
        start_custom(data, lists, false);
        frames(30);
        push_down();
        REQUIRE(g_sprites.empty() && g_pictures.empty() && save("6-switched-off.png"));
    }
    Stop stop;
    start_custom(data, lists, true);
    REQUIRE(until([] { return g_engine.now_playing().len_s > 0; }));
    frames(150);
    REQUIRE(save("1-under-the-wheel.png"));
    push_down();
    push_down();
    push_right();
    REQUIRE(save("2-home.png"));
    press(XINPUT_GAMEPAD_A);
    REQUIRE(songs_in_view());
    for (int i = 0; i < 3; ++i) push_down();
    press(XINPUT_GAMEPAD_A);
    REQUIRE(until([] { return g_engine.now_playing().pos_s > 1; }, 8000));
    g_engine.seek_by(64000);
    push_down();
    REQUIRE(save("3-inside-a-folder.png"));
    for (int i = 0; i < 2; ++i) press(XINPUT_GAMEPAD_B);
    push_right();
    push_right();
    push_down();
    REQUIRE(save("4-youtube.png"));
    press(XINPUT_GAMEPAD_A);
    REQUIRE(songs_in_view());
    push_down();
    push_down();
    REQUIRE(save("5-inside-a-playlist.png"));
    push_left();
    press(XINPUT_GAMEPAD_A);
    g_cfg.button_names = 1;   // a PlayStation controller's names
    REQUIRE(save("7-now-playing-paused.png"));
    for (int i = 0; i < 120; ++i) frame(0, 0, 0, false);
    for (int i = 0; i < 100; ++i) frame();   // opened again, from the keyboard
    key('K');
    key('K');
    key('L');
    REQUIRE(screen.save("8-keyboard.png", true));
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (argc == 5 && std::wstring(argv[1]) == L"--pictures") return pictures(fs::absolute(argv[2]).make_preferred(), argv[3], argv[4]);
    if (argc == 6 && std::wstring(argv[1]) == L"--youtube") return youtube(fs::absolute(argv[2]).make_preferred(), narrow(argv[3]), argv[4], argv[5]);
    if (argc == 2) return checks(argv[1]);
    std::fputs("usage: gta6cr_panel_test <new folder> | --pictures <radio data folder> <screenshot> <folder>\n", stderr);
    return 2;
}
