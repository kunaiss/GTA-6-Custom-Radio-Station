//! The covers of sources and songs, held at the sizes they are drawn in. The panel reads no file by itself: what it has
//! no picture of yet it asks for, and is given. Only so many bytes are held: the covers not asked for longest go first,
//! and those of the page on the screen always stay.

use std::collections::{HashMap, VecDeque};
use std::sync::Arc;

use crate::paint::Canvas;

/// Three or four pages' worth, so that going back to a page just left finds its covers there.
const KEPT_BYTES: usize = 8 * 1024 * 1024;

type Wanted = (String, u32);

/// What is known of a cover.
pub enum Cover {
    /// It has been asked for.
    Coming,
    /// There is no picture of this.
    None,
    Here(Arc<Canvas>),
}

struct Held {
    image: Option<Arc<Canvas>>,
    /// When it was last asked for, as `Covers::clock` counts, and for which painting of the page.
    used: u64,
    painting: u32,
}

#[derive(Default)]
pub struct Covers {
    held: HashMap<Wanted, Held>,
    bytes: usize,
    clock: u64,
    painting: u32,
    wanted: VecDeque<Wanted>,
    /// Handed out by `next` and not answered yet.
    asked: Vec<Wanted>,
    /// Goes up with every cover that arrived.
    pub version: u32,
}

impl Covers {
    /// The page is painted anew: covers it no longer shows need not be fetched any more.
    pub fn begin(&mut self) {
        self.painting += 1;
        self.wanted.clear();
    }

    /// The cover called `key` as a square of `size`.
    pub fn get(&mut self, key: &str, size: u32) -> Cover {
        if key.is_empty() {
            return Cover::None;
        }
        self.clock += 1;
        let wanted = (key.to_string(), size);
        if let Some(held) = self.held.get_mut(&wanted) {
            (held.used, held.painting) = (self.clock, self.painting);
            return held.image.clone().map_or(Cover::None, Cover::Here);
        }
        if !self.wanted.contains(&wanted) && !self.asked.contains(&wanted) {
            self.wanted.push_back(wanted);
        }
        Cover::Coming
    }

    /// The next cover to be fetched.
    pub fn next(&mut self) -> Option<Wanted> {
        let wanted = self.wanted.pop_front()?;
        self.asked.push(wanted.clone());
        Some(wanted)
    }

    /// A cover that was asked for: `size` x `size` pixels, or None when there is none.
    pub fn give(&mut self, key: &str, size: u32, pixels: Option<&[u8]>) {
        let wanted = (key.to_string(), size);
        self.asked.retain(|asked| *asked != wanted);
        let pixels = pixels.filter(|pixels| pixels.len() == size as usize * size as usize * 4);
        let image = pixels.map(|pixels| Arc::new(Canvas { width: size, height: size, pixels: pixels.to_vec() }));
        self.drop_one(&wanted);
        self.bytes += image.as_ref().map_or(0, |image| image.pixels.len());
        self.held.insert(wanted, Held { image, used: self.clock, painting: self.painting });
        self.version += 1;
        while self.bytes > KEPT_BYTES {
            let oldest = self.held.iter().filter(|(_, held)| held.painting != self.painting && held.image.is_some()).min_by_key(|(_, held)| held.used).map(|(wanted, _)| wanted.clone());
            match oldest {
                Some(wanted) => self.drop_one(&wanted),
                None => break,
            }
        }
    }

    fn drop_one(&mut self, wanted: &Wanted) {
        if let Some(held) = self.held.remove(wanted) {
            self.bytes -= held.image.map_or(0, |image| image.pixels.len());
        }
    }

    /// The panel was away for a while: nothing is held. What had no picture is asked for again, too.
    pub fn rest(&mut self) {
        (self.held, self.bytes) = (HashMap::new(), 0);
        self.wanted.clear();
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_cover_is_asked_for_once_and_then_held() {
        let mut covers = Covers::default();
        covers.begin();
        assert!(matches!(covers.get("a", 2), Cover::Coming) && matches!(covers.get("a", 2), Cover::Coming) && matches!(covers.get("", 2), Cover::None));
        assert_eq!((covers.next(), covers.next()), (Some(("a".into(), 2)), None));
        // Asked for again while it is on its way: not twice.
        covers.begin();
        assert!(matches!(covers.get("a", 2), Cover::Coming) && covers.next().is_none());
        covers.give("a", 2, Some(&[7; 16]));
        assert!(matches!(covers.get("a", 2), Cover::Here(image) if image.pixels == [7; 16]) && covers.version == 1);
        // None at all, and one of the wrong size: known not to be there.
        covers.give("b", 2, None);
        covers.give("c", 2, Some(&[7; 4]));
        assert!(matches!(covers.get("b", 2), Cover::None) && matches!(covers.get("c", 2), Cover::None));
    }

    #[test]
    fn a_page_that_was_left_is_not_fetched_and_the_oldest_covers_go_first() {
        let mut covers = Covers::default();
        covers.begin();
        covers.get("old", 2);
        covers.begin();
        covers.get("new", 2);
        assert_eq!((covers.next().map(|(key, _)| key), covers.next()), (Some("new".into()), None));
        let page = vec![0u8; 512 * 512 * 4];
        for number in 0..12 {
            covers.begin();
            covers.get(&format!("{number}"), 512);
            covers.give(&format!("{number}"), 512, Some(&page));
        }
        assert!(covers.bytes <= KEPT_BYTES && matches!(covers.get("11", 512), Cover::Here(_)) && matches!(covers.get("0", 512), Cover::Coming));
        covers.rest();
        assert_eq!((covers.bytes, covers.held.len()), (0, 0));
    }
}
