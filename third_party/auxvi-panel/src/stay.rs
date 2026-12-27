//! When the panel under the radio wheel is on screen, and what the pad does in it. All of it is told here from presses
//! and times alone, so that it is tried without the game.
//!
//! With the wheel open on the station the panel shows under it, to be looked at: `Peek`. The left thumb is on the
//! D-pad, which holds the wheel open, so the right stick moves: down goes in (`Inside`), then it moves in four
//! directions. A takes, B goes back one step and, from the row of pages, gives the stick back to the wheel; B kept down
//! does so from anywhere. X pauses, Y is the next song. A thumb that rolls over the D-pad moves too, and has not let go.
//! Letting go of the D-pad is to be rid of all of it.

use std::time::{Duration, Instant};

use crate::browse::{Asked, Browser, Library, Way};
use crate::hold::{self, Stick, Told};
use crate::keys::{self, Buttons};

/// In the panel: the D-pad not touched for this long is let go. Less is a thumb that slipped.
const SLIP: Duration = Duration::from_millis(300);
/// A or B down this long is held for what the stick does with it; before that the stick is already on its way to the
/// next thing, and the button was a press.
const MODIFIER: Duration = Duration::from_millis(220);
/// B kept down this long leaves the panel from wherever the listener is.
const CLOSE_HOLD: Duration = Duration::from_millis(700);
/// A direction kept down moves on after this long, and then this often.
const REPEAT_AFTER: Duration = Duration::from_millis(400);
const REPEAT_EVERY: Duration = Duration::from_millis(110);
/// No frame of the game for this long: it stood still. Its pause menu was open, or it was loading.
const STOOD_STILL: Duration = Duration::from_millis(500);
/// The panel goes in this time.
const GOING: Duration = Duration::from_millis(120);
/// In the panel: the wheel not seen for this long is closed, whatever closed it. What tells of it may miss a moment.
const WHEEL_GONE: Duration = Duration::from_millis(1500);

const PANELS: u16 = hold::UP | hold::DOWN | hold::RIGHT | hold::A | hold::B | hold::X | hold::Y;

/// What the presses come to.
#[derive(Debug, Clone, Copy, PartialEq)]
enum Did {
    Move(Way),
    Take,
    Back,
    /// B kept down: out of the panel.
    Close,
    /// The next (true) or the previous song; louder (true) or quieter.
    Song(bool),
    Volume(bool),
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Button {
    Move(Way),
    Take,
    Back,
}

/// The stick, A and B inside the panel. A and B count when they are let go, so that either can be held with a
/// direction.
#[derive(Default)]
struct Pad {
    /// A (false) or B while it is held, whether it was used with a direction, and since when.
    held: Option<(bool, bool, Instant)>,
    /// A direction kept down, and when it next moves on.
    repeat: Option<(Way, Instant)>,
}

impl Pad {
    fn update(&mut self, fresh: &[Button], down: impl Fn(Button) -> bool, now: Instant) -> Vec<Did> {
        let button = |back: bool| if back { Button::Back } else { Button::Take };
        let did_of = |back: bool| if back { Did::Back } else { Did::Take };
        let mut did = Vec::new();
        for pressed in fresh {
            match (*pressed, &mut self.held) {
                (Button::Move(way), Some((back, used, since))) if now.duration_since(*since) < MODIFIER => {
                    if !std::mem::replace(used, true) {
                        did.push(did_of(*back));
                    }
                    did.push(Did::Move(way));
                }
                (Button::Move(way), Some((back, used, _))) => {
                    *used = true;
                    did.extend(with(*back, way));
                }
                (Button::Move(way), None) => {
                    did.push(Did::Move(way));
                    self.repeat = Some((way, now + REPEAT_AFTER));
                }
                (_, Some(_)) => {}
                (pressed, None) => (self.held, self.repeat) = (Some((pressed == Button::Back, false, now)), None),
            }
        }
        self.repeat = self.repeat.filter(|(way, _)| self.held.is_none() && down(Button::Move(*way)));
        if let Some((way, at)) = self.repeat
            && now >= at
        {
            did.push(Did::Move(way));
            self.repeat = Some((way, now + REPEAT_EVERY));
        }
        match self.held {
            Some((back, used, _)) if !down(button(back)) => {
                self.held = None;
                if !used {
                    did.push(did_of(back));
                }
            }
            Some((true, false, since)) if now.duration_since(since) >= CLOSE_HOLD => {
                self.held = Some((true, true, since));
                did.push(Did::Close);
            }
            _ => {}
        }
        did
    }
}

/// A direction with A held: the song before or after. With B held: the volume.
fn with(back: bool, way: Way) -> Option<Did> {
    match (back, way) {
        (false, Way::Left) => Some(Did::Song(false)),
        (false, Way::Right) => Some(Did::Song(true)),
        (true, Way::Down) => Some(Did::Volume(false)),
        (true, Way::Up) => Some(Did::Volume(true)),
        _ => None,
    }
}

/// Why the panel went away.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Why {
    /// The D-pad was let go.
    LetGo,
    /// The car is no longer on the station, or the listener no longer in the car.
    TunedAway,
    /// The game stood still: its pause menu.
    Paused,
    /// The game closed the wheel by itself.
    WheelGone,
}

/// What is to be done for the listener.
#[derive(Debug, Clone, PartialEq)]
pub enum Act {
    /// The panel shows under the wheel.
    Shown,
    /// The listener is in the panel.
    Entered,
    /// What was taken is to be done.
    Asked(Asked),
    Song(bool),
    Volume(bool),
    /// The stick is the wheel's again, the panel still under it.
    HandedBack,
    Gone(Why),
}

#[derive(Debug, Clone, Copy, PartialEq, Default)]
enum Phase {
    #[default]
    Away,
    Peek,
    Inside,
}

#[derive(Default)]
pub struct Stay {
    phase: Phase,
    pad: Pad,
    /// Inside: since when the D-pad is not touched, and the direction of it the thumb rolled on to.
    let_go: Option<Instant>,
    rolled: Option<u32>,
    /// The panel was left with a button still down: it is kept from the game until it is let go.
    letting_go: bool,
    /// The wheel's button was let go: the wheel takes a moment to close, and the panel does not come back with it.
    closing: bool,
    /// The game's last frame, the last one with the wheel open, and when the panel went.
    frame_at: Option<Instant>,
    wheel_at: Option<Instant>,
    gone_at: Option<Instant>,
}

impl Stay {
    /// The stick, A, B, X and Y are the panel's.
    pub fn is_inside(&self) -> bool {
        self.phase == Phase::Inside
    }

    pub fn is_shown(&self) -> bool {
        self.phase != Phase::Away
    }

    /// How much of the panel shows, 0 to 1.
    pub fn strength(&self, now: Instant) -> f32 {
        let left = |since: Instant, all: Duration| 1.0 - (now.duration_since(since).as_secs_f32() / all.as_secs_f32()).min(1.0);
        match self.phase {
            Phase::Away => self.gone_at.map_or(0.0, |at| left(at, GOING)),
            Phase::Peek => 1.0,
            Phase::Inside => self.let_go.map_or(1.0, |since| 0.2 + 0.8 * left(since, SLIP)),
        }
    }

    /// What the game is to be told of the pad in this frame.
    pub fn told(&self) -> Told {
        match self.phase {
            Phase::Inside => Told { hidden: PANELS, wheel: true, stick: Stick::Hidden },
            // Just come from the panel: what is still pressed was meant for it.
            _ if self.letting_go => Told { hidden: PANELS, wheel: false, stick: Stick::Hidden },
            // Down on the stick goes in; every button is still the wheel's.
            Phase::Peek => Told { hidden: 0, wheel: false, stick: Stick::NoDown },
            Phase::Away => Told::default(),
        }
    }

    /// One frame of the game. `wheel`: the radio wheel is open on the station and may show the panel. `tuned`: the
    /// listener sits in a car that is on the station.
    pub fn frame(&mut self, browser: &mut Browser, library: &Library, pad: &Buttons, wheel: bool, tuned: bool, now: Instant) -> Vec<Act> {
        let stood_still = self.frame_at.replace(now).is_some_and(|at| now.duration_since(at) > STOOD_STILL);
        if wheel || stood_still {
            self.wheel_at = Some(now);
        }
        let all = [keys::UP, keys::RIGHT, keys::DOWN, keys::A, keys::B, keys::X, keys::Y, keys::STICK_UP, keys::STICK_DOWN, keys::STICK_LEFT, keys::STICK_RIGHT];
        self.letting_go = self.letting_go && !stood_still && all.into_iter().any(|key| pad.down(key));
        let over = match self.phase {
            Phase::Away => None,
            _ if !tuned => Some(Why::TunedAway),
            // With the wheel's button still held it was no pause menu but a stall, and the panel stays: gone, the next A
            // would reach the wheel, where it turns the radio off.
            _ if stood_still && !pad.down(keys::LEFT) => Some(Why::Paused),
            Phase::Inside if self.wheel_at.is_some_and(|at| now.duration_since(at) >= WHEEL_GONE) => Some(Why::WheelGone),
            _ => None,
        };
        if let Some(why) = over {
            return self.leave(why, now);
        }
        self.closing = self.closing && wheel && !pad.fresh(keys::LEFT);
        // Open without the button that is the listener's hold on it, the wheel is left as it is.
        let held = pad.down(keys::LEFT);
        match self.phase {
            Phase::Away if wheel && held && tuned && !self.closing => {
                self.phase = Phase::Peek;
                browser.look();
                vec![Act::Shown]
            }
            Phase::Peek if !wheel || !held => self.leave(Why::LetGo, now),
            Phase::Peek if pad.fresh(keys::STICK_DOWN) && !self.letting_go => {
                browser.look();
                (self.phase, self.pad, self.let_go) = (Phase::Inside, Pad::default(), None);
                // A thumb already askew on the D-pad is no step.
                self.rolled = [keys::UP, keys::RIGHT, keys::DOWN].into_iter().find(|key| pad.down(*key));
                vec![Act::Entered]
            }
            Phase::Inside => self.inside(browser, library, pad, now),
            _ => Vec::new(),
        }
    }

    fn leave(&mut self, why: Why, now: Instant) -> Vec<Act> {
        (self.letting_go, self.closing) = (self.is_inside(), why != Why::TunedAway);
        (self.phase, self.pad, self.let_go, self.gone_at) = (Phase::Away, Pad::default(), None, Some(now));
        vec![Act::Gone(why)]
    }

    /// Whether the left thumb still holds the wheel, and the D-pad's direction it has just rolled on to. With Left down
    /// another direction is a thumb that sits askew, not a step.
    fn thumb(&mut self, pad: &Buttons, now: Instant) -> (bool, Option<u32>) {
        let left = pad.down(keys::LEFT);
        let before = self.rolled.filter(|key| pad.down(*key));
        let other = [keys::UP, keys::RIGHT, keys::DOWN].into_iter().find(|key| pad.down(*key));
        self.rolled = before.or(other.filter(|_| !left));
        self.let_go = if left || other.is_some() { None } else { self.let_go.or(Some(now)) };
        (self.let_go.is_none(), self.rolled.filter(|key| before != Some(*key)))
    }

    fn inside(&mut self, browser: &mut Browser, library: &Library, pad: &Buttons, now: Instant) -> Vec<Act> {
        let (held, rolled) = self.thumb(pad, now);
        if !held {
            // The stick is the game's camera again in a moment: it moves nothing here.
            let over = self.let_go.is_some_and(|since| now.duration_since(since) >= SLIP);
            return if over { self.leave(Why::LetGo, now) } else { Vec::new() };
        }
        let mut acts = Vec::new();
        acts.extend(pad.fresh(keys::X).then_some(Act::Asked(Asked::Pause)));
        acts.extend(pad.fresh(keys::Y).then_some(Act::Song(true)));
        const MOVES: [(u32, u32, Way); 4] = [(keys::STICK_UP, keys::UP, Way::Up), (keys::STICK_DOWN, keys::DOWN, Way::Down), (keys::STICK_LEFT, keys::LEFT, Way::Left), (keys::STICK_RIGHT, keys::RIGHT, Way::Right)];
        let mut fresh: Vec<Button> = MOVES.iter().filter(|(stick, key, _)| pad.fresh(*stick) || rolled == Some(*key)).map(|(.., way)| Button::Move(*way)).collect();
        fresh.extend([(keys::A, Button::Take), (keys::B, Button::Back)].into_iter().filter(|(key, _)| pad.fresh(*key)).map(|(_, button)| button));
        let on = self.rolled;
        let down = |button: Button| match button {
            Button::Move(way) => MOVES.iter().any(|(stick, key, to)| *to == way && (pad.down(*stick) || on == Some(*key))),
            Button::Take => pad.down(keys::A),
            Button::Back => pad.down(keys::B),
        };
        for did in self.pad.update(&fresh, down, now) {
            match did {
                Did::Move(way) => {
                    browser.step(way, library);
                }
                Did::Take => match browser.take(library) {
                    Asked::Nothing => {}
                    asked => acts.push(Act::Asked(asked)),
                },
                Did::Song(next) => acts.push(Act::Song(next)),
                Did::Volume(up) => acts.push(Act::Volume(up)),
                Did::Back if !browser.back() => {}
                // Left is still held: the wheel is the game's again, and the way in is where it was.
                Did::Back | Did::Close => {
                    (self.phase, self.letting_go) = (Phase::Peek, true);
                    browser.look();
                    acts.push(Act::HandedBack);
                    return acts;
                }
            }
        }
        acts
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::browse::tests::{library, songs};
    use crate::browse::{Kind, Stop};

    const DPAD: u16 = 0x0004;
    const NONE: [i16; 2] = [0, 0];
    const DOWN: [i16; 2] = [0, -32768];
    const RIGHT: [i16; 2] = [32767, 0];

    /// A drive: the pad, the panel and a clock that goes on 16 ms a frame.
    struct Drive {
        stay: Stay,
        browser: Browser,
        library: Library,
        pad: Buttons,
        at: Instant,
    }

    impl Drive {
        fn new() -> Drive {
            let mut library = library(&[(Kind::Local, 3), (Kind::YouTube, 2)]);
            library.set_songs("Local0", 12, 0, songs(12));
            Drive { stay: Stay::default(), browser: Browser::default(), library, pad: Buttons::default(), at: Instant::now() }
        }

        fn frame(&mut self, buttons: u16, stick: [i16; 2], wheel: bool) -> Vec<Act> {
            self.at += Duration::from_millis(16);
            self.pad.read(buttons, stick);
            self.stay.frame(&mut self.browser, &self.library, &self.pad, wheel, true, self.at)
        }

        fn for_ms(&mut self, ms: u64, buttons: u16, stick: [i16; 2]) -> Vec<Act> {
            (0..ms / 16).flat_map(|_| self.frame(buttons, stick, true)).collect()
        }

        /// A button or a push and its letting go, with D-pad Left held.
        fn press(&mut self, buttons: u16, stick: [i16; 2]) -> Vec<Act> {
            let mut acts = self.for_ms(64, DPAD | buttons, stick);
            acts.extend(self.for_ms(64, DPAD, NONE));
            acts
        }
    }

    #[test]
    fn the_panel_shows_with_the_wheel_and_goes_with_it_and_every_button_is_the_wheels_until_the_stick_goes_in() {
        let mut drive = Drive::new();
        assert_eq!(drive.frame(DPAD, NONE, false), []);
        assert_eq!(drive.stay.told(), Told::default());
        assert_eq!(drive.frame(0, NONE, true), [], "a wheel that something else holds open");
        assert_eq!(drive.frame(DPAD, NONE, true), [Act::Shown]);
        // A, B, X and Y do on the wheel what they always did.
        assert_eq!(drive.press(hold::A, NONE), []);
        assert_eq!(drive.stay.told(), Told { hidden: 0, wheel: false, stick: Stick::NoDown });
        assert_eq!(drive.frame(0, NONE, false), [Act::Gone(Why::LetGo)]);
        assert!(!drive.stay.is_shown() && drive.stay.told() == Told::default());
        assert!(drive.stay.strength(drive.at) == 1.0 && drive.stay.strength(drive.at + GOING) == 0.0);
    }

    #[test]
    fn down_goes_in_and_a_song_is_picked_with_the_left_thumb_on_the_dpad_all_the_while() {
        let mut drive = Drive::new();
        drive.frame(DPAD, NONE, true);
        assert_eq!(drive.press(0, DOWN), [Act::Entered]);
        assert_eq!((drive.stay.told().edited(DPAD | hold::A | hold::X), drive.stay.told().stick), (hold::LEFT, Stick::Hidden));
        assert_eq!(drive.browser.stop(), Stop::Tab);
        drive.press(0, DOWN);
        assert_eq!(drive.browser.stop(), Stop::Card(0));
        assert_eq!(drive.press(hold::A, NONE), []);
        assert_eq!(drive.browser.stop(), Stop::Button(0));
        drive.press(0, DOWN);
        drive.press(0, DOWN);
        assert_eq!(drive.press(hold::A, NONE), [Act::Asked(Asked::Play { source: "Local0".into(), song: "s1".into() })]);
        // Kept down, the stick runs through the list.
        drive.for_ms(1200, DPAD, DOWN);
        assert!(matches!(drive.browser.stop(), Stop::Row(row) if row > 6));
        drive.for_ms(64, DPAD, NONE);
        assert_eq!(drive.press(hold::X, NONE), [Act::Asked(Asked::Pause)]);
        assert_eq!(drive.press(hold::Y, NONE), [Act::Song(true)]);
        // Out of the source, to the row of pages, out of the panel: the wheel is the game's again, without the B.
        assert_eq!((drive.press(hold::B, NONE), drive.press(hold::B, NONE)), (vec![], vec![]));
        let mut acts = drive.for_ms(64, DPAD | hold::B, NONE);
        acts.extend(drive.frame(DPAD, NONE, true));
        assert_eq!(acts, [Act::HandedBack]);
        assert_eq!(drive.frame(DPAD, NONE, true), []);
        assert_eq!(drive.stay.told(), Told { hidden: 0, wheel: false, stick: Stick::NoDown });
        // And in again.
        assert_eq!(drive.press(0, DOWN), [Act::Entered]);
    }

    #[test]
    fn letting_go_of_the_dpad_is_to_be_rid_of_it_and_a_thumb_that_slips_is_not() {
        let mut drive = Drive::new();
        drive.frame(DPAD, NONE, true);
        drive.press(0, DOWN);
        // The thumb slips for a moment; it rolls on to Down, which is a step.
        assert_eq!(drive.for_ms(160, 0, NONE), []);
        assert!(drive.stay.is_inside() && drive.stay.strength(drive.at) < 1.0);
        drive.for_ms(64, DPAD, NONE);
        drive.for_ms(64, hold::DOWN, NONE);
        assert_eq!(drive.browser.stop(), Stop::Card(0));
        drive.for_ms(64, DPAD, NONE);
        // Askew, with Left still down, it is not.
        drive.for_ms(64, DPAD | hold::DOWN, NONE);
        assert_eq!(drive.browser.stop(), Stop::Card(0));
        // Down that way for a while, the wheel not told of: still held.
        assert_eq!((0..60).flat_map(|_| drive.frame(hold::DOWN, NONE, true)).collect::<Vec<_>>(), []);
        assert!(drive.stay.is_inside());
        drive.for_ms(64, DPAD, NONE);
        // Gone with A still down: the game does not hear of that A.
        assert_eq!(drive.for_ms(400, hold::A, NONE), [Act::Gone(Why::LetGo)]);
        assert_eq!(drive.stay.told().edited(hold::A), 0);
        // The wheel takes a moment to close, and is opened again.
        assert_eq!((drive.frame(0, NONE, true), drive.stay.told()), (vec![], Told::default()));
        assert_eq!(drive.frame(DPAD, NONE, true), [Act::Shown]);
    }

    #[test]
    fn a_and_b_held_with_the_stick_are_the_song_and_the_volume() {
        let mut drive = Drive::new();
        drive.frame(DPAD, NONE, true);
        drive.press(0, DOWN);
        drive.press(0, DOWN);
        let before = drive.browser.clone();
        drive.for_ms(320, DPAD | hold::A, NONE);
        assert_eq!(drive.for_ms(64, DPAD | hold::A, RIGHT), [Act::Song(true)]);
        assert_eq!(drive.for_ms(64, DPAD, NONE), []);
        drive.for_ms(320, DPAD | hold::B, NONE);
        assert_eq!(drive.for_ms(64, DPAD | hold::B, DOWN), [Act::Volume(false)]);
        assert_eq!(drive.for_ms(64, DPAD, NONE), []);
        assert_eq!(drive.browser, before);
        // B kept down leaves from anywhere.
        assert_eq!(drive.for_ms(900, DPAD | hold::B, NONE), [Act::HandedBack]);
    }

    #[test]
    fn a_wheel_the_game_closed_takes_the_panel_with_it_and_a_missed_moment_does_not() {
        let mut drive = Drive::new();
        drive.frame(DPAD, NONE, true);
        drive.press(0, DOWN);
        assert_eq!((0..60).flat_map(|_| drive.frame(DPAD, NONE, false)).collect::<Vec<_>>(), []);
        assert_eq!(drive.for_ms(64, DPAD, NONE), []);
        assert_eq!((0..100).flat_map(|_| drive.frame(DPAD, NONE, false)).collect::<Vec<_>>(), [Act::Gone(Why::WheelGone)]);
        assert_eq!(drive.stay.told(), Told::default());
    }

    #[test]
    fn another_station_and_the_pause_menu_end_it_and_a_stall_does_not() {
        let mut drive = Drive::new();
        drive.frame(DPAD, NONE, true);
        drive.press(0, DOWN);
        drive.at += Duration::from_secs(2);
        assert_eq!(drive.frame(DPAD, NONE, true), []);
        assert!(drive.stay.is_inside());
        drive.at += Duration::from_secs(2);
        assert_eq!(drive.frame(0, NONE, true), [Act::Gone(Why::Paused)]);
        drive.frame(DPAD, NONE, true);
        drive.pad.read(DPAD, NONE);
        assert_eq!(drive.stay.frame(&mut drive.browser, &drive.library, &drive.pad, true, false, drive.at), [Act::Gone(Why::TunedAway)]);
        assert_eq!(drive.stay.frame(&mut drive.browser, &drive.library, &drive.pad, true, false, drive.at), []);
    }
}
