// auxvi_panel.hpp  --  the cover library under the radio wheel (from AuxVI, github.com/MenfaMAN/auxvi).
//
// While you hold the radio wheel open on Custom, a panel under it shows Custom's own sources as covers: the folders of
// your music folder, your YouTube links, your Plex and Subsonic playlists. Right stick down goes in, the stick moves,
// A opens a cover and picks a song, B goes back: Custom plays the song. From the keyboard: K goes in, I J K L move,
// Enter and Backspace are A and B. In a car.
//
// The panel itself is third_party/auxvi-panel (Rust, AGPL-3.0): it lays out and paints. This file is what it needs of
// the mod: the sources, songs, tags and covers (read by a thread of its own), and the drawing: its picture goes to the
// game through VISE's picture_rgba and is drawn with the game's own script sprites, not with the overlay.
// auxvi_panel=off in radio.ini: panel_start is never called and nothing here runs.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <vise.h>

#include "../third_party/auxvi-panel/include/auxvi_panel.h"   // AUXVI_LOCAL, AUXVI_PLAY, ...
#include "overlay.hpp"   // ControlHint
#include "youtube.hpp"   // YtTrack, LogFn

namespace fm {

// One of Custom's sources. kind: AUXVI_LOCAL (your music folder: a cover for each folder in it) or a list of songs.
struct PanelSource {
    int station = -1;            // its place in the engine
    int kind = 0;                // AUXVI_LOCAL, AUXVI_YOUTUBE, AUXVI_PLEX, AUXVI_SUBSONIC
    std::string id, name;
    std::shared_ptr<const std::vector<YtTrack>> tracks;   // null for AUXVI_LOCAL
};

struct PanelTick {
    bool wheel = false;          // the wheel is open on Custom (the panel comes while `pad` has D-pad Left down)
    bool tuned = false;          // you sit in a car whose radio is on Custom
    float fade = 1.f;            // the wheel HUD's fade
    float shape = 0.f;           // the game picture's width / height
    uint32_t color = 0;          // RGBA, for what is chosen or on
    uint16_t pad = 0;            // the buttons as they are pressed, or the keys that stand for them
    int16_t stick[2] = {};       // the right stick, right and up are more
    int buttons = AUXVI_PLAYSTATION;   // AUXVI_XBOX, AUXVI_KEYBOARD: the names of the buttons
    bool paused = false, shuffle = false, repeat = false;
    std::string title, artist, source;
    std::wstring song, file;     // what plays: its file or id, and the file its sound comes from
    std::shared_ptr<const std::vector<uint8_t>> art;   // the playing app's picture
    double pos_s = 0, len_s = 0;
    std::string note;            // a message of the mod's, shown in the panel's foot
    std::vector<ControlHint> controls;   // the wheel's own buttons
};

struct PanelAsk {
    int what = 0;                // AUXVI_PLAY, AUXVI_PAUSE, ...
    int station = -1;            // AUXVI_PLAY: the source and the song (its file, or its id)
    std::wstring song;
};

// dir: plugins\gta6-custom-radio. False (and a line in the log) when it can't run here.
bool panel_start(LogFn log, const vise_host_api_v1* host, const std::wstring& dir);
void panel_stop();
bool panel_on();
// The music folder's songs, whenever they change (any thread).
void panel_set_files(const std::vector<std::wstring>& files);
void panel_set_sources(std::vector<PanelSource> sources);
// Once a game tick: draws the panel while it is to be seen. Gives what you asked for in it.
std::vector<PanelAsk> panel_tick(const PanelTick& t);
void panel_say(const std::string& text);   // in the panel's foot, for a moment
bool panel_shown();
// The controller as the game is told of it: in the panel its buttons aren't the wheel's.
uint16_t panel_pad(uint16_t buttons);
// Around the mod's own reading of the pads and keys, which the panel answers for: they are read as they are.
struct PanelPadAsItIs { PanelPadAsItIs(); ~PanelPadAsItIs(); };

} // namespace fm
