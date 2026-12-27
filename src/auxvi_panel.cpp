// auxvi_panel.cpp  --  see auxvi_panel.hpp.
#include "auxvi_panel.hpp"

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

#include <vise/game_ui.hpp>

#include "cover_art.hpp"
#include "server_music.hpp"
#include "shell_tags.hpp"
#include "tags.hpp"

namespace fm {
namespace {

constexpr uint64_t kDrawSprite = 0x9F47B86CD5A28148ull;   // GRAPHICS::_DRAW_SCRIPT_SPRITE_WITH_UV
constexpr int kFolderTries = 6;            // songs of a folder looked at for its cover
constexpr size_t kCoverFiles = 2000;       // YouTube covers kept in cache\covers
constexpr size_t kSongsAtOnce = 40;        // a folder's songs whose tags are read in one go

LogFn g_log = nullptr;
std::atomic<bool> g_on{false};
const vise_host_api_v1* g_host = nullptr;
vise_gameui_api_v1 g_ui{};                 // VISE's game UI table, for its picture_rgba
bool g_ui_ok = false, g_ui_off = false;    // it is there; this VISE has none
uint64_t g_ui_next = 0;
std::wstring g_covers_dir;

struct Folder {
    std::string id, name;
    std::vector<std::wstring> files;
    uint32_t version = 0;
};
using Folders = std::shared_ptr<const std::vector<Folder>>;

// What the game tick and the panel's thread share.
std::mutex g_mu;
std::condition_variable g_wake;
std::thread g_thread;
std::atomic<bool> g_quit{false};
bool g_files_new = false;
std::vector<std::wstring> g_files;         // the music folder's songs, not sorted into folders yet
Folders g_folders;
std::vector<PanelSource> g_sources;
struct Job { std::string id; size_t at = 0; };
std::deque<Job> g_jobs;                    // sources whose songs are to be listed, from this one on
std::shared_ptr<const std::vector<uint8_t>> g_art;   // the playing app's picture (cover "a:...")

// Game tick only.
struct Seen { std::shared_ptr<const std::vector<YtTrack>> tracks; uint32_t version = 0; };
std::map<std::string, Seen> g_seen;        // a source's list as it was last told, to count its changes
std::string g_said;
uint64_t g_said_until = 0;

#define LOG(...) do { if (g_log) g_log(__VA_ARGS__); } while (0)

std::string utf8(const std::wstring& w)
{
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)std::max(n, 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

// VISE puts its table up a moment after the plugins are loaded: looked for when the wheel is opened.
bool pictures_ready()
{
    const uint64_t now = GetTickCount64();
    if (g_ui_ok || g_ui_off || now < g_ui_next) return g_ui_ok;
    g_ui_next = now + 1000;
    HMODULE core = GetModuleHandleW(L"vise_core.dll");
    using GetUi = int (VISE_CALL*)(void* out_api, uint32_t api_size);
    const auto get = core ? reinterpret_cast<GetUi>(GetProcAddress(core, "vise_core_get_gameui_api")) : nullptr;
    vise_gameui_api_v1 ui{};
    if (get && !get(&ui, (uint32_t)sizeof ui)) return false;   // not yet
    g_ui_ok = get && ui.version == VISE_GAMEUI_API_VERSION && ui.ctx && ui.picture_rgba &&
              ui.size >= offsetof(vise_gameui_api_v1, picture_rgba) + sizeof ui.picture_rgba;
    g_ui_off = !g_ui_ok;
    if (g_ui_ok) g_ui = ui;
    else LOG("library: this VISE takes no painted pictures (0.6.2 and newer do), so the wheel stays as it was");
    return g_ui_ok;
}

// ---- what the panel calls ------------------------------------------------------------------
uint64_t give_picture(void*, const char* name, uint32_t w, uint32_t h, const uint8_t* rgba, size_t size)
{
    uint64_t key = 0;
    const vise_status_t st = g_ui.picture_rgba(g_ui.ctx, name, w, h, rgba, size, &key);
    if (st == VISE_OK) return key;
    static int told = 0;
    if (st != VISE_ERR_UNAVAILABLE && told++ < 5) LOG("library: VISE didn't take a picture of %ux%u (status %d)", w, h, (int)st);
    return 0;
}

void draw_sprite(void*, const uint64_t* args, int count)
{
    vise_native_ctx_v1 call{};
    call.size = sizeof call;
    call.arg_count = (uint32_t)std::clamp(count, 0, (int)VISE_NATIVE_MAX_ARGS);
    std::copy_n(args, call.arg_count, call.args);
    const vise_status_t st = g_host->invoke_native(g_host->ctx, kDrawSprite, &call);
    static bool told = false;
    if (st != VISE_OK && !told) { told = true; LOG("library: the game's sprite call failed (status %d)", (int)st); }
}

void say(void*, const char* text) { LOG("library: %s", text); }

// ---- the panel's thread: folders, song lists, covers ---------------------------------------
std::wstring folder_of(const std::wstring& file)
{
    const size_t slash = file.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : file.substr(0, slash);
}

std::wstring name_of(const std::wstring& path)
{
    const size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

// The folders that hold songs, by name; the songs right in the music folder come first, as "Local Music".
Folders sort_into_folders(const std::vector<std::wstring>& files, const std::wstring& music)
{
    std::map<std::wstring, Folder> by_path;
    for (const std::wstring& f : files) by_path[folder_of(f)].files.push_back(f);
    auto out = std::make_shared<std::vector<Folder>>();
    for (auto& [path, folder] : by_path) {
        folder.id = "local:" + utf8(path);
        folder.name = _wcsicmp(path.c_str(), music.c_str()) == 0 ? "Local Music" : utf8(name_of(path));
        folder.version = 2166136261u;   // its songs, as a number (FNV)
        for (const std::wstring& f : folder.files)
            for (wchar_t c : f) folder.version = (folder.version ^ c) * 16777619u;
        out->push_back(std::move(folder));
    }
    const auto before = [&](const Folder& a, const Folder& b) {
        const bool ra = a.name == "Local Music", rb = b.name == "Local Music";
        if (ra != rb) return ra;
        const std::wstring wa = server::widen(a.name), wb = server::widen(b.name);
        const int c = CompareStringEx(LOCALE_NAME_USER_DEFAULT, LINGUISTIC_IGNORECASE | SORT_DIGITSASNUMBERS, wa.c_str(), -1,
                                      wb.c_str(), -1, nullptr, nullptr, 0);
        return c ? c == CSTR_LESS_THAN : a.id < b.id;
    };
    std::sort(out->begin(), out->end(), before);
    return out;
}

const Folder* find_folder(const Folders& folders, const std::string& id)
{
    if (folders)
        for (const Folder& f : *folders)
            if (f.id == id) return &f;
    return nullptr;
}

std::string cover_of(int kind, const YtTrack& t)
{
    if (kind != AUXVI_YOUTUBE) return "s:" + t.id;
    return soundcloud_track(t.id) ? std::string{} : "y:" + t.id;
}

// Songs as the panel takes them; the texts live here until it has them.
struct SongRows {
    struct Row { std::string id, title, artist, cover; float seconds = 0; };
    std::vector<Row> rows;
    void give(const std::string& source, size_t total, size_t first) const
    {
        std::vector<auxvi_song> out;
        for (const Row& r : rows) out.push_back({r.id.c_str(), r.title.c_str(), r.artist.c_str(), r.cover.c_str(), r.seconds});
        auxvi_panel_songs(source.c_str(), (int)total, (int)first, out.data(), (int)out.size());
    }
};

SongRows::Row file_row(const std::wstring& file, bool tags)
{
    SongRows::Row r;
    r.id = utf8(file);
    r.cover = "f:" + r.id;
    if (tags) {
        TrackTags t;
        if (FILE* f = _wfopen(file.c_str(), L"rb")) {
            read_tags(f, t);
            fclose(f);
        }
        double seconds = 0;
        if (t.title.empty() && file.size() > 4 && _wcsicmp(file.c_str() + file.size() - 4, L".wma") == 0)
            shell_tags(file, t.title, t.artist, seconds);
        r.title = t.title;
        r.artist = t.artist;
    }
    if (r.title.empty()) {   // no tags: the file's name
        const std::wstring name = name_of(file);
        r.title = utf8(name.substr(0, name.find_last_of(L'.')));
    }
    return r;
}

// The songs of a source that was opened. A big folder's: by their file names at once, then part by part with their tags.
// True: there is more of it to read (the next time, from job.at on).
bool list_songs(Job& job)
{
    const std::string& id = job.id;
    Folders folders;
    PanelSource list;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        folders = g_folders;
        for (const PanelSource& s : g_sources)
            if (s.id == id) list = s;
    }
    if (const Folder* f = find_folder(folders, id)) {
        const size_t n = f->files.size(), end = std::min(n, job.at + kSongsAtOnce);
        if (!job.at && n > kSongsAtOnce) {
            SongRows names;
            for (const std::wstring& file : f->files) names.rows.push_back(file_row(file, false));
            names.give(id, n, 0);
        }
        SongRows part;
        for (size_t i = job.at; i < end; ++i) part.rows.push_back(file_row(f->files[i], true));
        part.give(id, n, job.at);
        job.at = end;
        return end < n;
    }
    if (!list.tracks) return false;
    SongRows songs;
    for (const YtTrack& t : *list.tracks) songs.rows.push_back({t.id, t.title, t.artist, cover_of(list.kind, t), (float)t.duration});
    songs.give(id, songs.rows.size(), 0);
    return false;
}

// The picture YouTube shows for a video, kept in cache\covers. Its middle is cut out: a song's cover stands there
// between two bars.
bool youtube_cover(const std::string& id, int side, std::vector<uint8_t>& rgba)
{
    if (id.empty() || id.size() > 16 || id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") != std::string::npos)
        return false;
    const std::wstring file = g_covers_dir + L"\\" + server::widen(id) + L".jpg";
    if (GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES) {
        static uint64_t offline_until = 0;   // no answer: the other covers don't wait for the same again
        if (GetTickCount64() < offline_until) return false;
        server::Get get;
        get.url = "https://i.ytimg.com/vi/" + id + "/hqdefault.jpg";
        get.receive_ms = 8000;
        get.quit = &g_quit;
        std::string body;
        const unsigned long status = server::http_get(get, &body);
        if (!status) offline_until = GetTickCount64() + 30000;
        if (status != 200 || body.empty()) return false;
        CreateDirectoryW(folder_of(g_covers_dir).c_str(), nullptr);
        CreateDirectoryW(g_covers_dir.c_str(), nullptr);
        const std::wstring part = file + L".part";
        bool ok = false;
        if (FILE* f = _wfopen(part.c_str(), L"wb")) {
            ok = fwrite(body.data(), 1, body.size(), f) == body.size();
            ok = fclose(f) == 0 && ok;
        }
        if (!ok || !MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(part.c_str());
    }
    return cover_square_picture(file, side, 0.75f, rgba);   // 480x360, the picture between bars of 45
}

// key: what auxvi_panel_sources and auxvi_panel_songs gave as `cover`.
bool load_cover(const std::string& key, int side, std::vector<uint8_t>& rgba)
{
    const std::string kind = key.substr(0, 2), what = key.substr(std::min<size_t>(2, key.size()));
    if (kind == "f:") return cover_square(server::widen(what), side, false, rgba);
    if (kind == "y:") return youtube_cover(what, side, rgba);
    if (kind == "s:") {   // a Plex or Subsonic song: its own picture, once it was downloaded
        std::wstring file;
        SongCache* songs = server_songs(what);
        return songs && songs->cached(what, file) && cover_square(file, side, false, rgba);
    }
    if (kind == "a:") {
        std::shared_ptr<const std::vector<uint8_t>> art;
        { std::lock_guard<std::mutex> lk(g_mu); art = g_art; }
        return art && cover_square(*art, side, rgba);
    }
    // A source: the picture of the first of its songs that has one.
    Folders folders;
    PanelSource list;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        folders = g_folders;
        for (const PanelSource& s : g_sources)
            if (s.id == what) list = s;
    }
    if (const Folder* f = find_folder(folders, what)) {
        for (size_t i = 0; i < f->files.size() && i < (size_t)kFolderTries; ++i)
            if (cover_square(f->files[i], side, true, rgba)) return true;
        return false;
    }
    if (list.tracks)
        for (size_t i = 0; i < list.tracks->size() && i < (size_t)kFolderTries; ++i)
            if (const std::string one = cover_of(list.kind, (*list.tracks)[i]); !one.empty() && load_cover(one, side, rgba)) return true;
    return false;
}

// The oldest covers of YouTube songs go when there are too many.
void prune_covers()
{
    std::vector<std::pair<uint64_t, std::wstring>> files;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((g_covers_dir + L"\\*.jpg").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do files.emplace_back((uint64_t)fd.ftLastWriteTime.dwHighDateTime << 32 | fd.ftLastWriteTime.dwLowDateTime, fd.cFileName);
    while (FindNextFileW(h, &fd));
    FindClose(h);
    if (files.size() <= kCoverFiles) return;
    std::sort(files.begin(), files.end());
    for (size_t i = 0; i < files.size() - kCoverFiles; ++i) DeleteFileW((g_covers_dir + L"\\" + files[i].second).c_str());
}

void worker(std::wstring music)
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    prune_covers();
    for (;;) {
        std::vector<std::wstring> files;
        Job job;
        bool sort = false;
        {
            std::unique_lock<std::mutex> lk(g_mu);
            // Covers are asked for by painting: looked for while the panel is up, else it sleeps.
            const auto work = [] { return g_quit || g_files_new || !g_jobs.empty(); };
            if (auxvi_panel_state()) g_wake.wait_for(lk, std::chrono::milliseconds(20), work);
            else g_wake.wait(lk, [&] { return work() || auxvi_panel_state() != 0; });
            if (g_quit) break;
            if (g_files_new) {
                sort = true;
                g_files_new = false;
                files.swap(g_files);
            } else if (!g_jobs.empty()) {
                job = std::move(g_jobs.front());
                g_jobs.pop_front();
            }
        }
        if (sort) {
            Folders folders = sort_into_folders(files, music);
            std::lock_guard<std::mutex> lk(g_mu);
            g_folders = std::move(folders);
        }
        if (!job.id.empty()) {
            const bool more = list_songs(job);
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            std::lock_guard<std::mutex> lk(g_mu);
            if (more) g_jobs.push_back(std::move(job));
        }
        char key[2048];
        while (const int side = auxvi_panel_next_cover(key, (int)sizeof key)) {
            std::vector<uint8_t> rgba;
            const bool ok = load_cover(key, side, rgba) && rgba.size() == (size_t)side * side * 4;
            auxvi_panel_cover(key, side, ok ? rgba.data() : nullptr);
            std::lock_guard<std::mutex> lk(g_mu);
            if (g_quit || (!g_jobs.empty() && !g_jobs.front().at)) break;   // a source just opened comes first
        }
    }
    CoUninitialize();
}

} // namespace

bool panel_start(LogFn log, const vise_host_api_v1* host, const std::wstring& dir)
{
    g_log = log;
    g_host = host;
    g_ui_ok = g_ui_off = false;
    g_ui_next = 0;
    g_covers_dir = dir + L"\\cache\\covers";
    const auxvi_host calls{nullptr, give_picture, draw_sprite, say};
    if (!auxvi_panel_start(&calls)) {
        LOG("library: no font in C:\\Windows\\Fonts to write with, so the wheel stays as it was");
        return false;
    }
    g_quit = false;
    g_thread = std::thread(worker, dir + L"\\music");
    g_on = true;
    LOG("library: on: your music as covers under the radio wheel (auxvi_panel=off in radio.ini turns it off)");
    return true;
}

void panel_stop()
{
    if (!g_on.exchange(false)) return;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_quit = true;
    }
    g_wake.notify_all();
    if (g_thread.joinable()) g_thread.join();
    auxvi_panel_stop();
    std::lock_guard<std::mutex> lk(g_mu);
    g_folders.reset();
    g_sources.clear();
    g_files.clear();
    g_jobs.clear();
    g_art.reset();
    g_seen.clear();
}

bool panel_on() { return g_on; }
bool panel_shown() { return g_on && auxvi_panel_state() != 0; }
uint16_t panel_pad(uint16_t buttons) { return g_on ? auxvi_panel_pad(buttons) : buttons; }
PanelPadAsItIs::PanelPadAsItIs() { if (g_on) auxvi_panel_plain(true); }
PanelPadAsItIs::~PanelPadAsItIs() { if (g_on) auxvi_panel_plain(false); }

void panel_say(const std::string& text)
{
    g_said = text;
    g_said_until = GetTickCount64() + 1500;
}

void panel_set_files(const std::vector<std::wstring>& files)
{
    if (!g_on) return;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_files = files;
        g_files_new = true;
    }
    g_wake.notify_all();
}

void panel_set_sources(std::vector<PanelSource> sources)
{
    if (!g_on) return;
    Folders folders;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        folders = g_folders;
        g_sources = sources;
    }
    struct Row { std::string id, name, cover; int kind; uint32_t count, version; };
    std::vector<Row> rows;
    for (const PanelSource& s : sources) {
        if (s.kind == AUXVI_LOCAL) {   // a cover for each folder with songs
            if (folders)
                for (const Folder& f : *folders)
                    rows.push_back({f.id, f.name, "d:" + f.id, s.kind, (uint32_t)f.files.size(), f.version});
            continue;
        }
        if (!s.tracks || s.tracks->empty()) continue;
        Seen& seen = g_seen[s.id];
        if (seen.tracks != s.tracks) { seen.tracks = s.tracks; ++seen.version; }
        rows.push_back({s.id, s.name, "d:" + s.id, s.kind, (uint32_t)s.tracks->size(), seen.version});
    }
    std::vector<auxvi_source> out;
    for (const Row& r : rows) out.push_back({r.id.c_str(), r.name.c_str(), r.cover.c_str(), r.kind, r.count, r.version});
    auxvi_panel_sources(out.data(), (int)out.size());
}

std::vector<PanelAsk> panel_tick(const PanelTick& t)
{
    std::vector<PanelAsk> asked;
    if (!g_on) return asked;
    const uint64_t now = GetTickCount64();
    std::vector<PanelSource> sources;
    Folders folders;
    const std::string song = utf8(t.song);
    std::string cover, source = t.source;
    const bool wheel = t.wheel && pictures_ready();
    if (wheel || auxvi_panel_state()) {   // else only its button state goes on
        std::lock_guard<std::mutex> lk(g_mu);
        sources = g_sources;
        folders = g_folders;
        g_art = t.art;
    }
    if (t.art) cover = "a:" + std::to_string(reinterpret_cast<size_t>(t.art.get()));
    else if (song.find_first_of("\\/") != std::string::npos) cover = "f:" + song;   // a file of the music folder
    else if (!song.empty()) cover = server_songs(song) ? "s:" + song : soundcloud_track(song) ? std::string{} : "y:" + song;
    else if (!t.file.empty()) cover = "f:" + utf8(t.file);
    if (const Folder* f = find_folder(folders, "local:" + utf8(folder_of(t.song)))) source = f->name;   // which folder

    std::vector<auxvi_hint> hints;
    for (const ControlHint& c : t.controls)
        if (!c.buttons.empty()) hints.push_back({c.action.c_str(), c.buttons.c_str()});
    auxvi_frame f{};
    f.wheel = wheel;
    f.tuned = t.tuned;
    f.buttons = t.buttons;
    f.paused = t.paused;
    f.shuffle = t.shuffle;
    f.repeat = t.repeat;
    f.fade = t.fade;
    f.shape = t.shape;
    for (int i = 0; i < 4; ++i) f.accent[i] = (uint8_t)(t.color >> (24 - 8 * i));
    f.accent[3] = 255;
    f.pad = t.pad;
    f.stick[0] = t.stick[0];
    f.stick[1] = t.stick[1];
    f.seconds = t.pos_s;
    f.length = t.len_s;
    f.title = t.title.c_str();
    f.artist = t.artist.c_str();
    f.source = source.c_str();
    f.song = song.c_str();
    f.cover = cover.c_str();
    f.said = now < g_said_until ? g_said.c_str() : t.note.c_str();
    f.hints = hints.data();
    f.hint_count = (int)hints.size();
    auxvi_asked out[8];
    const int n = auxvi_panel_tick(&f, out, (int)std::size(out));
    if (auxvi_panel_state()) g_wake.notify_one();   // the covers it wants now
    for (int i = 0; i < n; ++i) {
        const std::string id = out[i].source ? out[i].source : "";
        if (out[i].what == AUXVI_SONGS) {
            {
                std::lock_guard<std::mutex> lk(g_mu);
                g_jobs.push_front({id});
            }
            // You wait for these: with the game busy on every core they would come late.
            SetThreadPriority(g_thread.native_handle(), THREAD_PRIORITY_NORMAL);
            g_wake.notify_one();
            continue;
        }
        PanelAsk a;
        a.what = out[i].what;
        if (a.what == AUXVI_PLAY) {
            const std::string want = out[i].song ? out[i].song : "";
            const size_t dice = (size_t)now;
            if (const Folder* folder = find_folder(folders, id)) {
                for (const PanelSource& s : sources)
                    if (s.kind == AUXVI_LOCAL) a.station = s.station;
                a.song = !want.empty() ? server::widen(want) : folder->files[t.shuffle ? dice % folder->files.size() : 0];
            } else {
                for (const PanelSource& s : sources)
                    if (s.id == id && s.tracks && !s.tracks->empty()) {
                        a.station = s.station;
                        a.song = server::widen(!want.empty() ? want : (*s.tracks)[t.shuffle ? dice % s.tracks->size() : 0].id);
                    }
            }
            if (a.station < 0) continue;   // its source went away meanwhile
        }
        asked.push_back(std::move(a));
    }
    return asked;
}

} // namespace fm
