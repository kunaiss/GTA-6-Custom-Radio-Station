//! The panel as the mod uses it: through the calls of `include/auxvi_panel.h`, with a made-up game behind them.

use super::*;
use std::collections::HashMap;

/// What the made-up game was given: its pictures by key, and the sprites of the last tick.
#[derive(Default)]
struct Game {
    pictures: HashMap<String, (u32, u32, usize)>,
    sprites: usize,
    alpha: u64,
    said: Vec<String>,
}

extern "C" fn picture(ctx: *mut c_void, name: *const c_char, width: u32, height: u32, _: *const u8, size: usize) -> u64 {
    let (game, name) = unsafe { (&mut *ctx.cast::<Game>(), words(name)) };
    assert_eq!(size, width as usize * height as usize * 4);
    let paintings = game.pictures.get(&name).map_or(0, |(.., paintings)| *paintings);
    game.pictures.insert(name, (width, height, paintings + 1));
    7
}

extern "C" fn sprite(ctx: *mut c_void, cells: *const u64, count: i32) {
    let (game, cells) = unsafe { (&mut *ctx.cast::<Game>(), std::slice::from_raw_parts(cells, count as usize)) };
    let real = |at: usize| f32::from_bits(cells[at] as u32);
    assert_eq!((cells.len(), cells[0]), (15, 7));
    // On the screen, and a part of the picture.
    assert!((0.0..=1.0).contains(&real(2)) && (0.0..=1.0).contains(&real(3)) && real(4) >= 0.0 && real(5) > 0.0, "{} {} {} {}", real(2), real(3), real(4), real(5));
    assert!((11..15).all(|at| (0.0..=1.0).contains(&real(at))) && real(11) < real(13) && real(12) < real(14));
    game.sprites += 1;
    game.alpha = cells[10];
}

extern "C" fn log(ctx: *mut c_void, text: *const c_char) {
    unsafe { (*ctx.cast::<Game>()).said.push(words(text)) };
}

struct Words(Vec<CString>);

impl Words {
    fn give(&mut self, text: &str) -> *const c_char {
        self.0.push(CString::new(text).unwrap());
        self.0.last().unwrap().as_ptr()
    }
}

fn sources(kinds: &[(i32, usize)], version: u32) {
    let mut held = Words(Vec::new());
    let list: Vec<CSource> = kinds.iter().flat_map(|(kind, count)| (0..*count).map(move |number| (*kind, number))).map(|(kind, number)| CSource { id: held.give(&format!("{kind}:{number}")), name: held.give(&format!("Source {number}")), cover: held.give(&format!("c{kind}{number}")), kind, count: 9, version }).collect();
    unsafe { auxvi_panel_sources(list.as_ptr(), list.len() as i32) };
}

fn songs(source: &str, count: usize) {
    let mut held = Words(Vec::new());
    let list: Vec<CSong> = (0..count).map(|number| CSong { id: held.give(&format!("{source}/{number}")), title: held.give(&format!("Song {number}")), artist: held.give("Someone"), cover: held.give(&format!("s{number}")), seconds: 100.0 }).collect();
    unsafe { auxvi_panel_songs(CString::new(source).unwrap().as_ptr(), count as i32, 0, list.as_ptr(), count as i32) };
}

/// One tick with these buttons; gives what was asked for.
fn tick(game: &mut Game, pad: u16, stick: [i16; 2], wheel: bool, playing: &str) -> Vec<(i32, String, String)> {
    tick_with(1, game, pad, stick, wheel, playing)
}

fn tick_with(buttons: i32, game: &mut Game, pad: u16, stick: [i16; 2], wheel: bool, playing: &str) -> Vec<(i32, String, String)> {
    let mut held = Words(Vec::new());
    let hints = [CHint { action: held.give("Next song"), buttons: held.give("D-pad Up") }];
    let frame = CFrame { wheel, tuned: true, paused: false, shuffle: true, repeat: false, buttons, fade: 1.0, shape: 16.0 / 9.0, accent: [253, 138, 180, 255], pad, stick, seconds: 12.0, length: 180.0, title: held.give(playing), artist: held.give("Someone"), source: held.give("Local Music"), song: held.give(playing), cover: held.give("now"), said: std::ptr::null(), hints: hints.as_ptr(), hint_count: 1 };
    let mut out: [CAsked; 8] = std::array::from_fn(|_| CAsked { what: 0, source: std::ptr::null(), song: std::ptr::null() });
    game.sprites = 0;
    let count = unsafe { auxvi_panel_tick(&frame, out.as_mut_ptr(), 8) };
    out[..count as usize].iter().map(|asked| unsafe { (asked.what, words(asked.source), words(asked.song)) }).collect()
}

fn start(game: &mut Game) {
    let host = Host { ctx: std::ptr::from_mut(game).cast(), picture, sprite, log };
    assert!(unsafe { auxvi_panel_start(&host) });
    // No runner here whose reading of the pad could be answered for.
    lock().as_mut().unwrap().served = Some(hold::Ways { sdl: false, xinput: true, keyboard: true });
}

const DPAD: u16 = 0x0004;
const NONE: [i16; 2] = [0, 0];
const DOWN: [i16; 2] = [0, -32768];

/// The panel is one for the whole program: one test at a time.
pub(crate) static ALONE: Mutex<()> = Mutex::new(());

#[test]
fn a_mod_shows_its_sources_and_plays_the_song_that_is_picked() {
    let _alone = ALONE.lock().unwrap_or_else(|poisoned| poisoned.into_inner());
    let mut game = Game::default();
    start(&mut game);
    sources(&[(1, 3), (2, 2)], 1);
    assert_eq!((tick(&mut game, 0, NONE, false, "a"), game.sprites, game.pictures.len(), auxvi_panel_state()), (vec![], 0, 0, 0));
    // The wheel is open: the panel is under it, its two pictures at the game.
    assert_eq!(tick(&mut game, DPAD, NONE, true, "a"), []);
    assert!(game.sprites > 20 && auxvi_panel_state() == 1 && auxvi_panel_pad(DPAD | 0x1000) == DPAD | 0x1000);
    assert_eq!((game.pictures["auxvi_panel_page"], game.pictures["auxvi_panel_pieces"]), ((1560, 756, 1), (256, 128, 1)));
    // It asks for the covers of what is seen, each once.
    let mut key = [0 as c_char; 64];
    let mut wanted = Vec::new();
    while let size @ 1.. = unsafe { auxvi_panel_next_cover(key.as_mut_ptr(), 64) } {
        wanted.push((unsafe { words(key.as_ptr()) }, size));
    }
    wanted.sort();
    assert_eq!(wanted, [("c10".into(), 168), ("c11".into(), 168), ("c12".into(), 168), ("c20".into(), 168), ("c21".into(), 168), ("now".into(), 316)]);
    unsafe { auxvi_panel_cover(c"c10".as_ptr(), 168, vec![90u8; 168 * 168 * 4].as_ptr()) };
    // In, down to the first cover, and it is opened: its songs are asked for once.
    let press = |game: &mut Game, pad: u16, stick: [i16; 2]| {
        let mut asked = tick(game, DPAD | pad, stick, true, "a");
        asked.extend(tick(game, DPAD, NONE, true, "a"));
        asked
    };
    press(&mut game, 0, DOWN);
    assert!(auxvi_panel_state() == 2 && auxvi_panel_pad(DPAD | 0x1000 | 0x4000) == DPAD);
    press(&mut game, 0, DOWN);
    assert_eq!(press(&mut game, 0x1000, NONE), [(ASKED_SONGS, "1:0".into(), String::new())]);
    songs("1:0", 12);
    assert_eq!(press(&mut game, 0x1000, NONE), [(ASKED_PLAY, "1:0".into(), String::new())]);
    press(&mut game, 0, DOWN);
    press(&mut game, 0, DOWN);
    assert_eq!(press(&mut game, 0x1000, NONE), [(ASKED_PLAY, "1:0".into(), "1:0/1".into())]);
    // Said to be starting until it plays.
    assert_eq!(lock().as_ref().unwrap().foot.said, "Starting Song 1...");
    tick(&mut game, DPAD, NONE, true, "1:0/1");
    tick(&mut game, DPAD, NONE, true, "1:0/1");
    assert_eq!(lock().as_ref().unwrap().foot.said, "");
    assert_eq!((press(&mut game, 0x4000, NONE), press(&mut game, 0x8000, NONE)), (vec![(ASKED_PAUSE, String::new(), String::new())], vec![(ASKED_NEXT, String::new(), String::new())]));
    // No picture was painted over within 300 ms of being drawn: the paintings took turns.
    assert!(game.pictures.iter().filter(|(name, _)| name.starts_with("auxvi_panel_page")).count() <= 3);
    assert!(game.said.iter().any(|line| line.starts_with("shown under the wheel: 5 sources")), "{:?}", game.said);
    auxvi_panel_stop();
    assert_eq!((tick(&mut game, DPAD, NONE, true, "a"), game.sprites, auxvi_panel_state()), (vec![], 0, 0));
}

#[test]
fn without_a_way_to_answer_for_the_pad_the_panel_stays_away() {
    let _alone = ALONE.lock().unwrap_or_else(|poisoned| poisoned.into_inner());
    let mut game = Game::default();
    start(&mut game);
    lock().as_mut().unwrap().served = None;
    for _ in 0..3 {
        assert_eq!((tick(&mut game, DPAD, NONE, true, "a"), game.sprites, auxvi_panel_state()), (vec![], 0, 0));
    }
    assert!(game.said.len() == 2 && game.said[1].ends_with("so the library stays away"), "{:?}", game.said);
    // One way known, the other not: with that one it is there.
    lock().as_mut().unwrap().served = Some(hold::Ways { sdl: false, xinput: false, keyboard: true });
    tick(&mut game, DPAD, NONE, true, "a");
    assert_eq!(auxvi_panel_state(), 0);
    tick_with(2, &mut game, DPAD, NONE, true, "a");
    tick_with(2, &mut game, DPAD, DOWN, true, "a");
    assert_eq!(auxvi_panel_state(), 2);
    // The keyboard's own key holds the wheel: no pad is told to be held.
    assert_eq!(auxvi_panel_pad(0x1000), 0);
    auxvi_panel_stop();
}

#[test]
fn whatever_is_pressed_and_whatever_changes_meanwhile_the_panel_goes_on() {
    let _alone = ALONE.lock().unwrap_or_else(|poisoned| poisoned.into_inner());
    let mut game = Game::default();
    start(&mut game);
    let mut dice = 88_172_645_463_325_252u64;
    let mut roll = move |sides: u64| {
        dice ^= dice << 13;
        dice ^= dice >> 7;
        dice ^= dice << 17;
        dice % sides
    };
    let (mut pad, mut stick, mut inside, mut played) = (DPAD, NONE, 0, 0);
    let mut key = [0 as c_char; 64];
    for number in 0..6000 {
        if roll(3) == 0 {
            pad = if roll(40) == 0 { 0 } else { DPAD } | [0, 0, 0x1000, 0x1000, 0x2000, 0x4000, 0x8000, 0x0002][roll(8) as usize];
            stick = [NONE, DOWN, DOWN, [32767, 0], [0, 32767], [-32768, 0]][roll(6) as usize];
        }
        if roll(200) == 0 {
            let some: Vec<(i32, usize)> = (0..5).map(|kind| (kind, [0, 1, 3, 7, 23][roll(5) as usize])).collect();
            sources(&some, roll(3) as u32);
        }
        if let size @ 1.. = unsafe { auxvi_panel_next_cover(key.as_mut_ptr(), 64) } {
            let pixels = vec![roll(255) as u8; size as usize * size as usize * 4];
            unsafe { auxvi_panel_cover(key.as_ptr(), size, if roll(4) == 0 { std::ptr::null() } else { pixels.as_ptr() }) };
        }
        for (what, source, _) in tick(&mut game, pad, stick, roll(300) != 0, if roll(50) == 0 { "" } else { "x" }) {
            if what == ASKED_SONGS && roll(4) != 0 {
                songs(&source, [0, 1, 6, 40][roll(4) as usize]);
            }
            played += i32::from(what == ASKED_PLAY);
        }
        inside += i32::from(auxvi_panel_state() == 2);
        assert!(auxvi_panel_state() == 0 || game.sprites > 0 || number < 3);
    }
    assert!(inside > 2000 && played > 20, "{inside} {played}");
    auxvi_panel_stop();
}
