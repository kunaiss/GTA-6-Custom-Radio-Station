// SPDX-License-Identifier: AGPL-3.0-only
//! AuxVI's cover library under GTA VI's radio wheel (github.com/MenfaMAN/auxvi), for another radio mod to use.
//!
//! The mod tells the panel its sources, their songs, what plays and the pad, once a tick, and is told what the listener
//! asked for: see `include/auxvi_panel.h`. The panel starts no thread and opens no file but Windows' fonts. It draws by
//! two calls the mod gives it, and the one thing it changes by itself is what the game is told of the pad while the
//! listener is in the panel (`hold`).

#![allow(clippy::too_many_arguments)]

mod browse;
mod covers;
mod files;
mod hold;
mod keys;
mod paint;
mod screen;
mod sprite;
mod stay;

use std::ffi::{CStr, CString, c_char, c_void};
use std::sync::atomic::{AtomicI32, Ordering};
use std::sync::{Mutex, MutexGuard};
use std::time::{Duration, Instant};

use browse::{Asked, Browser, Kind, Library, Song, Source};
use covers::Covers;
use screen::{Foot, HEIGHT, Names, Playing, Screen, WIDTH};
use sprite::Pictures;
use stay::{Act, Stay};

/// The panel was not shown for this long: its page, its covers and the game's pictures of it are let go.
const REST_AFTER: Duration = Duration::from_secs(10);
/// What was picked is said to be starting for this long at most.
const STARTING: Duration = Duration::from_secs(12);

/// What the panel asks of the mod. Called during the panel's own calls: they must not call the panel back.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Host {
    pub ctx: *mut c_void,
    pub picture: extern "C" fn(*mut c_void, *const c_char, u32, u32, *const u8, usize) -> u64,
    pub sprite: extern "C" fn(*mut c_void, *const u64, i32),
    pub log: extern "C" fn(*mut c_void, *const c_char),
}

// The mod's own pointer, handed back to it as it is.
unsafe impl Send for Host {}

impl Host {
    fn say(&self, text: &str) {
        if let Ok(text) = CString::new(text.replace('\0', " ")) {
            (self.log)(self.ctx, text.as_ptr());
        }
    }
}

#[repr(C)]
pub struct CSource {
    id: *const c_char,
    name: *const c_char,
    cover: *const c_char,
    kind: i32,
    count: u32,
    version: u32,
}

#[repr(C)]
pub struct CSong {
    id: *const c_char,
    title: *const c_char,
    artist: *const c_char,
    cover: *const c_char,
    seconds: f32,
}

#[repr(C)]
pub struct CHint {
    action: *const c_char,
    buttons: *const c_char,
}

#[repr(C)]
pub struct CFrame {
    wheel: bool,
    tuned: bool,
    paused: bool,
    shuffle: bool,
    repeat: bool,
    buttons: i32,
    fade: f32,
    shape: f32,
    accent: [u8; 4],
    pad: u16,
    stick: [i16; 2],
    seconds: f64,
    length: f64,
    title: *const c_char,
    artist: *const c_char,
    source: *const c_char,
    song: *const c_char,
    cover: *const c_char,
    said: *const c_char,
    hints: *const CHint,
    hint_count: i32,
}

#[repr(C)]
pub struct CAsked {
    what: i32,
    source: *const c_char,
    song: *const c_char,
}

const ASKED_PLAY: i32 = 1;
const ASKED_SONGS: i32 = 2;
const ASKED_PAUSE: i32 = 3;
const ASKED_NEXT: i32 = 4;
const ASKED_PREVIOUS: i32 = 5;
const ASKED_SHUFFLE: i32 = 6;
const ASKED_LOUDER: i32 = 7;
const ASKED_QUIETER: i32 = 8;

struct Panel {
    host: Host,
    screen: Screen,
    library: Library,
    browser: Browser,
    stay: Stay,
    pad: keys::Buttons,
    covers: Covers,
    playing: Playing,
    foot: Foot,
    accent: [u8; 4],
    /// The game's pictures of the page and of the pieces, and the version of each the game has.
    pictures: [(Pictures, u32); 2],
    /// The song picked last, until it plays.
    starting: Option<(String, String, Instant)>,
    /// How the game can be told of the pad: known once the panel was to be shown. And whether it was said that it can't.
    served: Option<hold::Ways>,
    said_unserved: bool,
    shown_at: Option<Instant>,
    said_shown: bool,
    /// What was asked for in this tick, and the words of it, held until the next one.
    asked: Vec<(i32, CString, CString)>,
}

static PANEL: Mutex<Option<Panel>> = Mutex::new(None);
/// 0: away, 1: under the open wheel, 2: the listener is in it.
static STATE: AtomicI32 = AtomicI32::new(0);

fn lock() -> MutexGuard<'static, Option<Panel>> {
    PANEL.lock().unwrap_or_else(|poisoned| poisoned.into_inner())
}

/// The mod's words; bytes that are no UTF-8 become signs that say so.
unsafe fn words(text: *const c_char) -> String {
    if text.is_null() {
        return String::new();
    }
    let text = unsafe { CStr::from_ptr(text) }.to_string_lossy();
    if text.contains(char::is_control) { text.chars().map(|letter| if letter.is_control() { ' ' } else { letter }).collect() } else { text.into_owned() }
}

/// `words` into `to`, which most often holds them already.
unsafe fn set(to: &mut String, text: *const c_char) {
    let same = !text.is_null() && unsafe { CStr::from_ptr(text) }.to_bytes() == to.as_bytes();
    if !same {
        *to = unsafe { words(text) };
    }
}

unsafe fn list<'a, T>(from: *const T, count: i32) -> &'a [T] {
    if from.is_null() || count <= 0 { &[] } else { unsafe { std::slice::from_raw_parts(from, count as usize) } }
}

impl Panel {
    fn new(host: Host) -> Option<Panel> {
        let pictures = [(Pictures::new("auxvi_panel_page"), 0), (Pictures::new("auxvi_panel_pieces"), 0)];
        Some(Panel { host, screen: Screen::new()?, library: Library::default(), browser: Browser::default(), stay: Stay::default(), pad: Default::default(), covers: Covers::default(), playing: Playing::default(), foot: Foot::default(), accent: [255; 4], pictures, starting: None, served: None, said_unserved: false, shown_at: None, said_shown: false, asked: Vec::new() })
    }

    unsafe fn read(&mut self, frame: &CFrame) {
        self.pad.read(frame.pad, frame.stick);
        if !frame.wheel && !self.stay.is_shown() {
            // Nothing but the pad is told now, and a panel on its way out goes with the words it had.
            return;
        }
        let playing = &mut self.playing;
        unsafe {
            set(&mut playing.title, frame.title);
            set(&mut playing.by, frame.artist);
            set(&mut playing.from, frame.source);
            set(&mut playing.song, frame.song);
            set(&mut playing.cover, frame.cover);
            set(&mut self.foot.said, frame.said);
            let hints = list(frame.hints, frame.hint_count);
            self.foot.wheel.resize_with(hints.len(), Default::default);
            for (hint, [action, buttons]) in hints.iter().zip(&mut self.foot.wheel) {
                set(action, hint.action);
                set(buttons, hint.buttons);
            }
        }
        (playing.seconds, playing.length) = (frame.seconds, frame.length);
        (playing.paused, playing.shuffle, playing.repeat) = (frame.paused, frame.shuffle, frame.repeat);
        (self.foot.names, self.accent) = (Names::of(frame.buttons), frame.accent);
    }

    /// Whether what is pressed can be kept from the game, as far as is known.
    fn serves(&self, keyboard: bool) -> bool {
        self.served.is_none_or(|ways| ways.serve(keyboard))
    }

    /// The game is told of the pad what `stay` wants it told. False when this runner reads the pad in a way that is not
    /// known here: then the panel's presses would be the wheel's too, and the panel stays away.
    fn tell_the_game(&mut self, keyboard: bool) -> bool {
        let mut told = self.stay.told();
        if told != Default::default() && self.served.is_none() {
            let ways = hold::install();
            self.served = Some(ways);
            self.host.say(&format!("while you browse, the wheel does not see what you press: SDL {}, XInput {}, keyboard {}", ways.sdl, ways.xinput, ways.keyboard));
        }
        let serves = self.serves(keyboard);
        if !serves && !std::mem::replace(&mut self.said_unserved, true) {
            self.host.say(&format!("this runner reads the {} in a way that is not known here, so the library stays away", if keyboard { "keyboard" } else { "controller" }));
        }
        // On the keyboard the wheel's own key holds it, and no pad is to look held.
        told.wheel &= !keyboard;
        hold::ask(if serves { told } else { Default::default() });
        serves
    }

    fn ask(&mut self, what: i32, source: &str, song: &str) {
        let word = |text: &str| CString::new(text).unwrap_or_default();
        self.asked.push((what, word(source), word(song)));
    }

    fn tick(&mut self, frame: &CFrame) {
        let now = Instant::now();
        self.asked.clear();
        let keyboard = Names::of(frame.buttons) == Names::Keyboard;
        let wheel = frame.wheel && self.serves(keyboard);
        let acts = self.stay.frame(&mut self.browser, &self.library, &self.pad, wheel, frame.tuned, now);
        if !self.tell_the_game(keyboard) {
            self.stay = Stay::default();
            STATE.store(0, Ordering::Release);
            return;
        }
        for act in acts {
            self.done(act, now);
        }
        STATE.store(if self.stay.is_inside() { 2 } else { i32::from(self.stay.is_shown()) }, Ordering::Release);
        if self.stay.is_shown() {
            self.shown_at = Some(now);
        }
        // It comes with the wheel's own fade, and goes with one of its own.
        let coming = if self.stay.is_shown() && !self.stay.is_inside() { frame.fade.clamp(0.0, 1.0) } else { 1.0 };
        let strength = self.stay.strength(now) * coming;
        if self.shown_at.is_none() || (!self.stay.is_shown() && strength <= 0.0) {
            self.rest(now);
            return;
        }
        self.browser.settle(&self.library);
        if let Some(source) = self.browser.detail.as_ref().map(|detail| detail.source.clone())
            && self.library.ask(&source)
        {
            self.ask(ASKED_SONGS, &source, "");
        }
        self.show(frame.shape, strength, now);
    }

    fn done(&mut self, act: Act, now: Instant) {
        match act {
            Act::Asked(Asked::Play { source, song }) => {
                let title = self.library.songs(&source).and_then(|songs| songs.iter().find(|known| known.id == song)).map(|song| song.title.clone());
                let title = title.or_else(|| self.library.source(&source).map(|source| source.name.clone())).unwrap_or_default();
                self.host.say(&format!("play \"{title}\""));
                self.ask(ASKED_PLAY, &source, &song);
                self.starting = Some((self.playing.song.clone(), title, now + STARTING));
            }
            Act::Asked(Asked::Shuffle) => self.ask(ASKED_SHUFFLE, "", ""),
            Act::Asked(Asked::Pause) => self.ask(ASKED_PAUSE, "", ""),
            Act::Asked(Asked::Nothing) => {}
            Act::Song(next) => self.ask(if next { ASKED_NEXT } else { ASKED_PREVIOUS }, "", ""),
            Act::Volume(up) => self.ask(if up { ASKED_LOUDER } else { ASKED_QUIETER }, "", ""),
            Act::Shown => self.said_shown = false,
            Act::Entered => self.host.say("you are in the library (the wheel does not see the stick, A, B, X and Y now)"),
            Act::HandedBack => self.host.say("back on the wheel"),
            Act::Gone(why) => self.host.say(&format!("the library is gone ({why:?})")),
        }
    }

    /// Has the game draw the panel in this frame.
    fn show(&mut self, shape: f32, strength: f32, now: Instant) {
        // Picked, and not playing yet: said in the foot, as the card on the left still shows the song before.
        self.starting = self.starting.take().filter(|(before, _, until)| now < *until && (*before == self.playing.song || self.playing.song.is_empty()));
        self.foot.inside = self.stay.is_inside();
        if let Some((_, title, _)) = &self.starting
            && self.foot.said.is_empty()
        {
            self.foot.said = format!("Starting {title}...");
        }
        let before = self.screen.layers[0].version;
        let sprites = self.screen.panel(&self.browser, &self.library, &self.playing, &self.foot, &mut self.covers, self.accent);
        let painted = now.elapsed();
        for (layer, (pictures, given)) in self.screen.layers.iter().zip(&mut self.pictures) {
            // Not taken now: what the game holds stays on the screen and the painting is offered again.
            if *given != layer.version && pictures.set(&self.host, layer.canvas.width, layer.canvas.height, &layer.canvas.pixels) {
                *given = layer.version;
            }
        }
        if !self.said_shown && self.screen.layers[0].version != before {
            self.said_shown = true;
            let milliseconds = |time: Duration| time.as_secs_f32() * 1000.0;
            self.host.say(&format!("shown under the wheel: {} sources, painted in {:.1} ms, given to the game in {:.1} ms{}", self.library.sources.len(), milliseconds(painted), milliseconds(now.elapsed() - painted), if self.pictures[0].1 == 0 { " (not taken yet)" } else { "" }));
        }
        let held = [self.pictures[0].0.current(), self.pictures[1].0.current()];
        // The panel is laid out for 16 to 9: on a wider game it keeps its shape in the middle.
        let shape = if shape > 0.1 { shape } else { WIDTH / HEIGHT } / (WIDTH / HEIGHT);
        let (across, down) = if shape >= 1.0 { (1.0 / shape, 1.0) } else { (1.0, shape) };
        for sprite in sprites {
            let Some(picture) = held[sprite.layer] else {
                continue;
            };
            let ([x, y, w, h], [r, g, b, a]) = (sprite.area, sprite.color);
            let area = [0.5 + (x / WIDTH - 0.5) * across, 0.5 + (y / HEIGHT - 0.5) * down, w / WIDTH * across, h / HEIGHT * down];
            sprite::draw(&self.host, picture, area, [r, g, b, (f32::from(a) * strength) as u8], sprite.part);
        }
        self.pictures.iter_mut().for_each(|(pictures, _)| pictures.tidy(&self.host));
    }

    /// Away for a good while: nothing of the panel is held any more.
    fn rest(&mut self, now: Instant) {
        if self.shown_at.take_if(|at| now.duration_since(*at) > REST_AFTER).is_some() {
            self.screen.rest();
            self.covers.rest();
            for (pictures, given) in &mut self.pictures {
                pictures.rest(&self.host);
                *given = 0;
            }
        }
    }
}

/// Starts the panel. False when the PC has no font it knows: the mod then goes on without it.
///
/// # Safety
/// `host` points to a filled `Host` whose calls stay good until `auxvi_panel_stop`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn auxvi_panel_start(host: *const Host) -> bool {
    let panel = if host.is_null() { None } else { Panel::new(unsafe { *host }) };
    let started = panel.is_some();
    *lock() = panel;
    started
}

#[unsafe(no_mangle)]
pub extern "C" fn auxvi_panel_stop() {
    hold::uninstall();
    STATE.store(0, Ordering::Release);
    *lock() = None;
}

/// All the sources there are now, in their order. Nothing happens when they are the same as before.
///
/// # Safety
/// `sources` points to `count` filled entries; every text ends with a zero.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn auxvi_panel_sources(sources: *const CSource, count: i32) {
    let sources = unsafe { list(sources, count) };
    let read = |source: &CSource| unsafe { Some(Source { id: words(source.id), kind: Kind::of(source.kind)?, name: words(source.name), count: source.count, cover: words(source.cover), version: source.version }) };
    let sources = sources.iter().filter_map(read).collect();
    if let Some(panel) = lock().as_mut() {
        panel.library.set_sources(sources);
    }
}

/// Some of a source's songs, those from `first` on, of `total`.
///
/// # Safety
/// `songs` points to `count` filled entries; every text ends with a zero.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn auxvi_panel_songs(source: *const c_char, total: i32, first: i32, songs: *const CSong, count: i32) {
    let read = |song: &CSong| unsafe { Song { id: words(song.id), title: words(song.title), by: words(song.artist), seconds: song.seconds, cover: words(song.cover) } };
    let songs = unsafe { list(songs, count) }.iter().map(read).collect();
    let source = unsafe { words(source) };
    if let Some(panel) = lock().as_mut() {
        panel.library.set_songs(&source, total.max(0) as usize, first.max(0) as usize, songs);
    }
}

/// One tick of the game, on its script thread: draws the panel when it is to be seen, and gives what the listener asked
/// for in it, at most `room` things. The words of those are good until the next tick.
///
/// # Safety
/// `frame` points to a filled frame, `out` to room for `room` entries.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn auxvi_panel_tick(frame: *const CFrame, out: *mut CAsked, room: i32) -> i32 {
    let mut held = lock();
    let (Some(panel), Some(frame)) = (held.as_mut(), unsafe { frame.as_ref() }) else {
        return 0;
    };
    unsafe { panel.read(frame) };
    panel.tick(frame);
    let count = panel.asked.len().min(if out.is_null() { 0 } else { room.max(0) as usize });
    for (at, (what, source, song)) in panel.asked.iter().take(count).enumerate() {
        unsafe { out.add(at).write(CAsked { what: *what, source: source.as_ptr(), song: song.as_ptr() }) };
    }
    count as i32
}

/// The next cover the panel has no picture of: its name goes into `key` (`room` bytes with the zero), and its side in
/// pixels is given. 0: none is wanted. From any thread.
///
/// # Safety
/// `key` points to `room` bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn auxvi_panel_next_cover(key: *mut c_char, room: i32) -> i32 {
    let mut held = lock();
    let Some(panel) = held.as_mut().filter(|_| !key.is_null()) else {
        return 0;
    };
    while let Some((name, size)) = panel.covers.next() {
        if name.len() < room.max(0) as usize {
            unsafe {
                std::ptr::copy_nonoverlapping(name.as_ptr(), key.cast(), name.len());
                key.add(name.len()).write(0);
            }
            return size as i32;
        }
        panel.covers.give(&name, size, None);
    }
    0
}

/// The picture of a cover that was asked for: `size` x `size` pixels, red, green, blue, alpha, rows from the top. Null:
/// there is none. From any thread.
///
/// # Safety
/// `rgba` is null or points to `size` x `size` x 4 bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn auxvi_panel_cover(key: *const c_char, size: i32, rgba: *const u8) {
    let (key, size) = (unsafe { words(key) }, size.clamp(0, 4096) as u32);
    let pixels = (!rgba.is_null()).then(|| unsafe { std::slice::from_raw_parts(rgba, size as usize * size as usize * 4) });
    if let Some(panel) = lock().as_mut() {
        panel.covers.give(&key, size, pixels);
    }
}

/// 0: away, 1: under the open wheel, 2: the listener is in it.
#[unsafe(no_mangle)]
pub extern "C" fn auxvi_panel_state() -> i32 {
    STATE.load(Ordering::Acquire)
}

/// The pad's buttons as the game is told of them now: for the mod's own shortcuts, which are not to hear of a press
/// that was the panel's either.
#[unsafe(no_mangle)]
pub extern "C" fn auxvi_panel_pad(buttons: u16) -> u16 {
    hold::told_now().map_or(buttons, |told| told.edited(buttons))
}

/// While on, this thread is given the pad as it is: for the mod's own reading of it through the runner's SDL.
#[unsafe(no_mangle)]
pub extern "C" fn auxvi_panel_plain(on: bool) {
    hold::plain(on);
}

#[cfg(test)]
mod tests;
