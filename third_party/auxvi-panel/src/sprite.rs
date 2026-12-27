//! Pictures of ours drawn by the game itself, as its scripts draw theirs: a picture is given to the game through VISE
//! (it becomes a texture of the game's), and drawn each frame with the game's script sprite call. Nothing is laid over
//! the game from outside, so frame generation sees it as any other game UI.

use std::ffi::CString;
use std::time::{Duration, Instant};

use crate::Host;

/// How many pictures of the game's stand behind one name of ours. A picture given again under its name is let go by
/// the game at once, while the frame that draws from it may still be on its way to the screen: one runner then fell
/// over in its own drawing. So a new painting goes into a picture the game is not drawing from, and the ones behind a
/// name take turns.
const TURNS: usize = 3;
/// A picture is given anew only when nothing was drawn from it for this long: several frames at any rate.
const REST: Duration = Duration::from_millis(300);
/// A picture behind a name that is no longer the one drawn from, left alone for this long, is given again as a few
/// pixels: three whole pictures behind the panel's page would be three times its video memory.
const SPARE: Duration = Duration::from_secs(1);
/// The spare pictures are looked at this often.
const TIDY_EVERY: Duration = Duration::from_millis(250);
/// The side of a picture that holds nothing.
const SMALL: u32 = 4;
const NOTHING: [u8; (SMALL * SMALL * 4) as usize] = [0; (SMALL * SMALL * 4) as usize];

/// A picture the game holds: its key at VISE and its name's hash, as the sprite call takes them.
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Picture {
    key: u64,
    name: u32,
}

struct Turn {
    picture: Picture,
    drawn: Option<Instant>,
    /// It was given again as a few pixels, and holds nothing to draw.
    small: bool,
}

/// The pictures behind one name.
pub struct Pictures {
    name: &'static str,
    turns: Vec<Turn>,
    /// The picture the latest painting went into: the one that is drawn from.
    current: usize,
    looked: Option<Instant>,
}

impl Pictures {
    pub fn new(name: &'static str) -> Pictures {
        Pictures { name, turns: Vec::new(), current: 0, looked: None }
    }

    /// The name the game knows the picture of this turn by.
    fn under(&self, turn: usize) -> String {
        if turn == 0 { self.name.to_string() } else { format!("{}_{}", self.name, turn + 1) }
    }

    fn give(&self, host: &Host, turn: usize, width: u32, height: u32, pixels: &[u8]) -> Option<Picture> {
        let name = self.under(turn);
        let text = CString::new(name.as_str()).ok()?;
        let key = (host.picture)(host.ctx, text.as_ptr(), width, height, pixels.as_ptr(), pixels.len());
        (key != 0).then(|| Picture { key, name: name_hash(&name) })
    }

    /// Gives the game a new painting, which is the one to draw from now on. False: not taken, or every picture behind
    /// the name was drawn a moment ago and the painting has to be offered again (what is held stays good to draw).
    pub fn set(&mut self, host: &Host, width: u32, height: u32, pixels: &[u8]) -> bool {
        if pixels.len() != width as usize * height as usize * 4 {
            return false;
        }
        let Some(turn) = turn_for(&self.rested(Instant::now()), TURNS, REST) else {
            return false;
        };
        let Some(picture) = self.give(host, turn, width, height, pixels) else {
            return false;
        };
        let given = Turn { picture, drawn: None, small: false };
        self.current = turn;
        if turn < self.turns.len() {
            self.turns[turn] = given;
        } else {
            self.turns.push(given);
        }
        true
    }

    fn rested(&self, now: Instant) -> Vec<Option<Duration>> {
        self.turns.iter().map(|turn| turn.drawn.map(|drawn| now.saturating_duration_since(drawn))).collect()
    }

    /// The picture to draw from in this frame.
    pub fn current(&mut self) -> Option<Picture> {
        let turn = self.turns.get_mut(self.current).filter(|turn| !turn.small)?;
        turn.drawn = Some(Instant::now());
        Some(turn.picture)
    }

    /// Each frame: a spare picture that was left alone for `SPARE` is given again as a few pixels, so that the game
    /// holds one whole picture for a name and not three.
    pub fn tidy(&mut self, host: &Host) {
        let now = Instant::now();
        if self.looked.is_some_and(|at| now.duration_since(at) < TIDY_EVERY) {
            return;
        }
        self.looked = Some(now);
        for turn in spares(&self.rested(now), self.current, SPARE) {
            self.shrink(host, turn);
        }
    }

    /// Nothing of the name was drawn for a good while: every picture behind it is given again as a few pixels.
    pub fn rest(&mut self, host: &Host) {
        (0..self.turns.len()).for_each(|turn| self.shrink(host, turn));
    }

    fn shrink(&mut self, host: &Host, turn: usize) {
        if !self.turns[turn].small
            && let Some(picture) = self.give(host, turn, SMALL, SMALL, &NOTHING)
        {
            (self.turns[turn].picture, self.turns[turn].small) = (picture, true);
        }
    }
}

/// The pictures behind a name that may be made small: not the one drawn from (`current`), and left alone for `spare` or
/// never drawn from at all.
fn spares(rested: &[Option<Duration>], current: usize, spare: Duration) -> Vec<usize> {
    rested.iter().enumerate().filter(|(turn, rested)| *turn != current && rested.is_none_or(|rested| rested >= spare)).map(|(turn, _)| turn).collect()
}

/// Which of a name's pictures the next painting goes into, given how long ago each was drawn from (None: never): the
/// one left alone longest if that is `rest` or more, else a further one while fewer than `most` are held. None: all are
/// in use, later. So a picture that is never painted anew while it is shown stays one picture.
fn turn_for(rested: &[Option<Duration>], most: usize, rest: Duration) -> Option<usize> {
    let longest = rested.iter().enumerate().max_by_key(|(_, rested)| rested.unwrap_or(Duration::MAX)).filter(|(_, rested)| rested.is_none_or(|rested| rested >= rest));
    longest.map(|(turn, _)| turn).or((rested.len() < most).then_some(rested.len()))
}

/// Draws the part `uv` (left, top, right, bottom, 0 to 1) of `picture` in `area` (left, top, width, height, as parts of
/// the screen), tinted with `color`. For this frame only.
pub fn draw(host: &Host, picture: Picture, [x, y, w, h]: [f32; 4], color: [u8; 4], uv: [f32; 4]) {
    let real = |value: f32| u64::from(value.to_bits());
    let [r, g, b, a] = color.map(u64::from);
    let cells = [
        picture.key,
        u64::from(picture.name),
        real(x + w / 2.0),
        real(y + h / 2.0),
        real(w),
        real(h),
        real(0.0),
        r,
        g,
        b,
        a,
        real(uv[0]),
        real(uv[1]),
        real(uv[2]),
        real(uv[3]),
    ];
    (host.sprite)(host.ctx, cells.as_ptr(), cells.len() as i32);
}

/// The game's hash of a name.
fn name_hash(name: &str) -> u32 {
    let mut hash = 0u32;
    for byte in name.bytes() {
        hash = hash.wrapping_add(u32::from(byte.to_ascii_lowercase()));
        hash = hash.wrapping_add(hash << 10);
        hash ^= hash >> 6;
    }
    hash = hash.wrapping_add(hash << 3);
    hash ^= hash >> 11;
    hash.wrapping_add(hash << 15)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn ms(ms: u64) -> Option<Duration> {
        Some(Duration::from_millis(ms))
    }

    #[test]
    fn a_painting_never_goes_into_a_picture_the_game_still_draws_from() {
        assert_eq!(turn_for(&[], 3, REST), Some(0));
        assert_eq!(turn_for(&[ms(0)], 3, REST), Some(1));
        assert_eq!(turn_for(&[ms(120), ms(0)], 3, REST), Some(2));
        // One left alone long enough is taken again before a third is made.
        assert_eq!(turn_for(&[ms(500), ms(0)], 3, REST), Some(0));
        assert_eq!(turn_for(&[ms(120), ms(40), ms(0)], 3, REST), None);
        assert_eq!(turn_for(&[ms(300), ms(40), ms(0)], 3, REST), Some(0));
        // One that was given and never drawn from is as rested as can be.
        assert_eq!(turn_for(&[ms(900), None, ms(0)], 3, REST), Some(1));
    }

    #[test]
    fn spare_pictures_are_made_small_and_the_one_drawn_from_never_is() {
        assert_eq!(spares(&[ms(700), ms(400), ms(0)], 2, SPARE), Vec::<usize>::new());
        assert_eq!(spares(&[ms(1300), ms(1000), ms(0)], 2, SPARE), [0, 1]);
        assert_eq!(spares(&[ms(0), None, ms(20)], 0, SPARE), [1]);
        assert_eq!(spares(&[ms(60_000), ms(60_200)], 0, SPARE), [1]);
    }
}
