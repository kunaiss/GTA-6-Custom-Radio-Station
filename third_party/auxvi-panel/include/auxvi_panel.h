/* auxvi_panel.h  --  AuxVI's cover library under the radio wheel (github.com/MenfaMAN/auxvi).
 * SPDX-License-Identifier: AGPL-3.0-only
 *
 * The mod tells the panel its sources, their songs, what plays and the pad, once a tick, and is told what the listener
 * asked for. The panel starts no thread and opens no file but Windows' fonts. It draws by the two calls in
 * auxvi_host. The one thing it changes by itself is what the game is told of the pad while the listener is in the panel
 * (src/hold.rs): put in when the panel is first shown, taken out by auxvi_panel_stop.
 *
 * All text is UTF-8 and ends with a zero; a null pointer is an empty text. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Called while the panel works: they must not call the panel back. */
typedef struct auxvi_host {
    void* ctx;
    /* Gives the game a picture under a name (VISE's picture_rgba): its key, or 0 when it isn't taken now. */
    uint64_t (*picture)(void* ctx, const char* name, uint32_t width, uint32_t height, const uint8_t* rgba, size_t size);
    /* Draws one sprite in this frame: the arguments of _DRAW_SCRIPT_SPRITE_WITH_UV (0x9F47B86CD5A28148). */
    void (*sprite)(void* ctx, const uint64_t* args, int count);
    void (*log)(void* ctx, const char* text);
} auxvi_host;

enum { AUXVI_LOCAL = 1, AUXVI_YOUTUBE = 2, AUXVI_PLEX = 3, AUXVI_SUBSONIC = 4 };

typedef struct auxvi_source {
    const char* id;
    const char* name;
    const char* cover;    /* what auxvi_panel_next_cover asks for; empty = it has no picture */
    int32_t kind;         /* AUXVI_LOCAL, ... */
    uint32_t count;       /* its songs (0 = not known yet) */
    uint32_t version;     /* another number when its songs changed */
} auxvi_source;

typedef struct auxvi_song {
    const char* id;
    const char* title;
    const char* artist;
    const char* cover;
    float seconds;        /* 0 = unknown */
} auxvi_song;

/* What the wheel's own buttons do, for the foot of the panel: "Next song", "D-pad Up". */
typedef struct auxvi_hint {
    const char* action;
    const char* buttons;
} auxvi_hint;

enum { AUXVI_PLAYSTATION = 0, AUXVI_XBOX = 1, AUXVI_KEYBOARD = 2 };

typedef struct auxvi_frame {
    bool wheel;           /* the radio wheel is open on the station (the panel comes while `pad` has D-pad Left down) */
    bool tuned;           /* you sit in a car whose radio is on the station */
    bool paused, shuffle, repeat;
    int32_t buttons;      /* AUXVI_PLAYSTATION, ...: what is held, for the names of the buttons */
    float fade;           /* the wheel's own fade, 0 to 1 */
    float shape;          /* the game picture's width / height (0 = 16 to 9) */
    uint8_t accent[4];    /* the colour of what is chosen or on, RGBA */
    uint16_t pad;         /* XInput's button bits; from the keyboard, D-pad Left for as long as the wheel is open */
    int16_t stick[2];     /* the right stick: right and up are more */
    double seconds, length;
    const char* title;
    const char* artist;
    const char* source;   /* where the song playing comes from */
    const char* song;     /* its id */
    const char* cover;
    const char* said;     /* shown in the foot for as long as it isn't empty */
    const auxvi_hint* hints;
    int32_t hint_count;
} auxvi_frame;

enum {
    AUXVI_PLAY = 1,       /* song of source; an empty song = the source from its start */
    AUXVI_SONGS = 2,      /* source was opened: auxvi_panel_songs is wanted */
    AUXVI_PAUSE = 3,
    AUXVI_NEXT = 4,
    AUXVI_PREVIOUS = 5,
    AUXVI_SHUFFLE = 6,
    AUXVI_LOUDER = 7,
    AUXVI_QUIETER = 8
};

typedef struct auxvi_asked {
    int32_t what;
    const char* source;   /* good until the next tick */
    const char* song;
} auxvi_asked;

/* False when the PC has no font it knows. */
bool auxvi_panel_start(const auxvi_host* host);
void auxvi_panel_stop(void);
/* All the sources there are now. Nothing happens when they are the same as before. From any thread. */
void auxvi_panel_sources(const auxvi_source* sources, int count);
/* Some of a source's songs: those from `first` on, of `total`. From any thread. */
void auxvi_panel_songs(const char* source, int total, int first, const auxvi_song* songs, int count);
/* Once a tick, on the game's script thread. Gives how many things were asked for. */
int auxvi_panel_tick(const auxvi_frame* frame, auxvi_asked* out, int room);
/* The next cover the panel has no picture of: gives the side of the square it wants (0 = none is wanted), and is
 * answered with auxvi_panel_cover (null = there is none). From any thread. */
int auxvi_panel_next_cover(char* key, int room);
void auxvi_panel_cover(const char* key, int size, const uint8_t* rgba);
/* 0: away, 1: under the open wheel, 2: the listener is in it. */
int auxvi_panel_state(void);
/* The pad's buttons as the game is told of them now, for the mod's own shortcuts. */
uint16_t auxvi_panel_pad(uint16_t buttons);
/* While on, this thread is given the pad as it is, for the mod's own reading of it through the runner's SDL. */
void auxvi_panel_plain(bool on);

#ifdef __cplusplus
}
#endif
