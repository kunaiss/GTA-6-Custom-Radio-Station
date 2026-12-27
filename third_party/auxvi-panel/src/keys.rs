//! The pad's buttons as the panel knows them, a bit each, with the right stick as four buttons of its own.

pub const LEFT: u32 = 1;
pub const UP: u32 = 1 << 1;
pub const RIGHT: u32 = 1 << 2;
pub const DOWN: u32 = 1 << 3;
pub const A: u32 = 1 << 4;
pub const B: u32 = 1 << 5;
pub const X: u32 = 1 << 6;
pub const Y: u32 = 1 << 7;
pub const STICK_UP: u32 = 1 << 8;
pub const STICK_DOWN: u32 = 1 << 9;
pub const STICK_RIGHT: u32 = 1 << 10;
pub const STICK_LEFT: u32 = 1 << 11;
const STICK: [u32; 4] = [STICK_UP, STICK_DOWN, STICK_RIGHT, STICK_LEFT];
/// How far the stick goes to count as pushed, and how far back it comes to count as let go.
const STICK_OUT: i32 = 18_000;
const STICK_BACK: i32 = 11_000;

/// XInput's bits for them.
const PAD: [(u16, u32); 8] = [(0x0004, LEFT), (0x0001, UP), (0x0008, RIGHT), (0x0002, DOWN), (0x1000, A), (0x2000, B), (0x4000, X), (0x8000, Y)];

/// What is down now, and what was down a frame ago.
#[derive(Debug, Clone, Copy, Default)]
pub struct Buttons {
    now: u32,
    before: u32,
}

impl Buttons {
    /// The next frame: `pad` as XInput has the buttons, `stick` the right stick, up and right being more.
    pub fn read(&mut self, pad: u16, stick: [i16; 2]) {
        self.before = self.now;
        let way = STICK.into_iter().find(|way| self.before & way != 0);
        self.now = PAD.iter().filter(|(bit, _)| pad & bit != 0).fold(0, |down, (_, key)| down | key) | pushed(stick, way).unwrap_or(0);
    }

    pub fn down(&self, key: u32) -> bool {
        self.now & key != 0
    }

    /// Went down in this frame.
    pub fn fresh(&self, key: u32) -> bool {
        self.now & !self.before & key != 0
    }
}

/// The one way the stick is pushed, given the way it was pushed a frame ago.
fn pushed([x, y]: [i16; 2], before: Option<u32>) -> Option<u32> {
    let (x, y) = (i32::from(x), i32::from(y));
    let far = |way: u32| match way {
        STICK_UP => y,
        STICK_DOWN => -y,
        STICK_RIGHT => x,
        _ => -x,
    };
    let most = STICK.into_iter().max_by_key(|way| far(*way))?;
    match before {
        // Held on while it is not well back and no other way is clearly meant.
        Some(way) if far(way) > STICK_BACK && (most == way || far(most) < STICK_OUT || far(most) < far(way) * 3 / 2) => Some(way),
        _ => (far(most) >= STICK_OUT).then_some(most),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_stick_is_four_buttons_and_does_not_flicker_at_their_edges() {
        assert_eq!(pushed([9000, -20000], None), Some(STICK_DOWN));
        assert_eq!(pushed([16000, -15000], Some(STICK_DOWN)), Some(STICK_DOWN), "on its way back, askew");
        assert_eq!(pushed([2000, -9000], Some(STICK_DOWN)), None);
        assert_eq!(pushed([32000, -12000], Some(STICK_DOWN)), Some(STICK_RIGHT), "rolled round to the right");
        let mut buttons = Buttons::default();
        buttons.read(0x1004, [0, -32768]);
        assert!(buttons.fresh(A) && buttons.fresh(LEFT) && buttons.fresh(STICK_DOWN) && !buttons.down(B));
        buttons.read(0x0004, [0, -32768]);
        assert!(!buttons.down(A) && buttons.down(LEFT) && !buttons.fresh(LEFT) && !buttons.fresh(STICK_DOWN));
    }
}
