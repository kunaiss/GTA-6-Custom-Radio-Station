// phone_remote.hpp  --  control the radio from a phone's browser on the same Wi-Fi (no game code here).
//
// A small web server on its own thread: it serves one page, says what plays, and queues what the page
// asks for. The game tick publishes the state and takes one command at a time, so nothing here touches
// the game or the player. Off unless phone_remote=1.
//
// Only devices on the home network are answered, and each one needs the PIN (phone-pin.txt, shown in
// the radio's settings, never in radio.log).
#pragma once

#include <string>
#include <vector>

#include "youtube.hpp"

namespace fm {

using LogFn = void (*)(const char* fmt, ...);

struct PhoneCommand {
    enum Kind { none, next_song, prev_song, next_source, prev_source, source, pause, shuffle, repeat, volume, seek,
                play, queue, unqueue, link_add, link_remove, link_retry } kind = none;
    int value = 0;      // source, play, queue: the source's index; pause / shuffle / repeat: 1 on, 0 off; volume: 0-100;
                        // seek: seconds into the song; unqueue: the queued song's id
    int station = -1;   // the station the page showed: a source, a seek or a song for another one is dropped
    std::wstring song = {};   // play, queue: which one (its file, or its YouTube / server id), taken from the published list
    std::string text = {};    // play, queue: its title; link_*: the link
};

struct PhoneSource {
    int index = 0;
    std::string name;
    SongList songs;
    unsigned list = 0;          // set by phone_publish: another number = another list (0 = none)
};
struct PhoneQueued { unsigned id = 0; std::string title; };
struct PhoneLink { std::string url, name, status; };

struct PhoneState {
    bool here = false;          // Custom (or a station of yours) is what you hear: its song can be steered
    bool game_paused = false;
    bool paused = false;        // paused by you
    bool shuffle = false, repeat = false;
    int station = -1;           // -1 = Custom, else one of your own stations
    int volume = 0;
    double pos_s = 0, len_s = 0;   // len 0 = can't seek (live radio)
    std::string name, title, artist;
    int source = 0;
    std::vector<PhoneSource> sources;   // those on the station now
    std::wstring song;                  // the song playing now, as in the source's list (empty = not from a list)
    std::vector<PhoneQueued> queued;    // of the source playing
    std::vector<PhoneLink> links;       // your YouTube / SoundCloud links
};

// dir: where phone-pin.txt is kept. False when it couldn't start (phone_help says why).
bool phone_start(LogFn log, const std::wstring& dir, int port);
void phone_stop();
bool phone_running();

void phone_publish(PhoneState s);   // game tick
PhoneCommand phone_take();          // game tick: the next command, kind none when there is none
void phone_say(std::string text);   // what came of a command: shown on the page for a moment

// For the settings menu: the address to open and the PIN, or why it doesn't work. Empty while it is off.
std::string phone_help();

// An address on a home network (or this PC). Host byte order.
bool phone_home_address(unsigned long ip);

} // namespace fm
