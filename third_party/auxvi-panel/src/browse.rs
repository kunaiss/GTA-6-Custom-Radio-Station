//! The mod's music sources and where the listener is in them: the kinds along the top, the covers of a kind (Home: a
//! shelf for each), and inside a source its Play and Shuffle buttons and its songs. A press goes to what lies in its
//! direction on the screen. Nothing is drawn here: `screen` paints this.

use std::collections::HashMap;

/// Covers in a row of Home, shelves of one kind there at most, covers in a row of a kind's page, rows of it in view,
/// rows of a list in view.
pub const SHELF: usize = 6;
const SHELVES_ALONE: usize = 3;
const SHELVES_SHARED: usize = 1;
pub const COLUMNS: usize = 5;
pub const GRID_ROWS: usize = 2;
pub const LIST_ROWS: usize = 7;
/// Play (0) and Shuffle (1), at the head of what is opened.
pub const BUTTONS: usize = 2;
/// Songs of this many sources are kept, the last opened.
const LISTS_KEPT: usize = 4;

/// Where a source's music is, as the mod numbers it.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub enum Kind {
    Local = 1,
    YouTube = 2,
    Plex = 3,
    Subsonic = 4,
}

pub const KINDS: [Kind; 4] = [Kind::Local, Kind::YouTube, Kind::Plex, Kind::Subsonic];

impl Kind {
    pub fn of(number: i32) -> Option<Kind> {
        KINDS.into_iter().find(|kind| *kind as i32 == number)
    }

    pub fn name(self) -> &'static str {
        match self {
            Kind::Local => "Local music",
            Kind::YouTube => "YouTube",
            Kind::Plex => "Plex",
            Kind::Subsonic => "Subsonic",
        }
    }

    /// What one source of the kind is, in a word.
    pub fn one(self) -> &'static str {
        if self == Kind::Local { "Folder" } else { "Playlist" }
    }

    fn shelf(self, number: usize) -> &'static str {
        match (self, number) {
            (Kind::Local, 0) => "Your music folders",
            (Kind::Local, _) => "More folders",
            (Kind::YouTube, 0) => "Your YouTube playlists",
            (Kind::Plex, 0) => "Your Plex playlists",
            (Kind::Subsonic, 0) => "Your Subsonic playlists",
            _ => "More playlists",
        }
    }
}

#[derive(Debug, Clone, PartialEq)]
pub struct Source {
    pub id: String,
    pub kind: Kind,
    pub name: String,
    pub count: u32,
    pub cover: String,
    /// Another number when its songs are others than they were.
    pub version: u32,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub struct Song {
    pub id: String,
    pub title: String,
    pub by: String,
    pub seconds: f32,
    pub cover: String,
}

#[derive(Default)]
pub struct Library {
    pub sources: Vec<Source>,
    /// The songs of the sources opened last, the latest at the end.
    lists: Vec<(String, Vec<Song>)>,
    asked: Vec<String>,
    /// Goes up when anything here changed.
    pub version: u32,
}

/// A titled row of covers on Home, as numbers of `Library::sources`.
#[derive(Debug, Clone, PartialEq)]
pub struct Shelf {
    pub title: &'static str,
    pub cards: Vec<usize>,
}

impl Library {
    /// All the sources there are now. Lists of songs that are others now are forgotten.
    pub fn set_sources(&mut self, sources: Vec<Source>) {
        if self.sources == sources {
            return;
        }
        let before: HashMap<&str, u32> = self.sources.iter().map(|source| (source.id.as_str(), source.version)).collect();
        let same = |id: &str| sources.iter().any(|source| source.id == id && before.get(id) == Some(&source.version));
        self.lists.retain(|(id, _)| same(id));
        self.asked.retain(|id| same(id));
        self.sources = sources;
        self.version += 1;
    }

    /// Some of a source's songs: those from `first` on, of `total`.
    pub fn set_songs(&mut self, id: &str, total: usize, first: usize, songs: Vec<Song>) {
        self.asked.retain(|asked| asked != id);
        let at = self.lists.iter().position(|(known, _)| known == id).unwrap_or_else(|| {
            self.lists.push((id.to_string(), Vec::new()));
            self.lists.len() - 1
        });
        let rows = &mut self.lists[at].1;
        rows.resize(total, Song::default());
        rows.iter_mut().skip(first).zip(songs).for_each(|(row, song)| *row = song);
        if self.lists.len() > LISTS_KEPT {
            self.lists.remove(0);
        }
        self.version += 1;
    }

    /// The songs of a source; None while they are not known.
    pub fn songs(&self, id: &str) -> Option<&[Song]> {
        self.lists.iter().find(|(known, _)| known == id).map(|(_, songs)| songs.as_slice())
    }

    pub fn source(&self, id: &str) -> Option<&Source> {
        self.sources.iter().find(|source| source.id == id)
    }

    /// True once for a source whose songs are neither known nor asked for: they are to be fetched.
    pub fn ask(&mut self, id: &str) -> bool {
        if let Some(at) = self.lists.iter().position(|(known, _)| known == id) {
            let list = self.lists.remove(at);
            self.lists.push(list);
            return false;
        }
        let fresh = !self.asked.iter().any(|asked| asked == id);
        if fresh {
            self.asked.push(id.to_string());
        }
        fresh
    }

    /// The pages along the top: Home (None), then a kind each, of those there are.
    pub fn pages(&self) -> Vec<Option<Kind>> {
        let there = |kind: &Kind| self.sources.iter().any(|source| source.kind == *kind);
        std::iter::once(None).chain(KINDS.into_iter().filter(there).map(Some)).collect()
    }

    fn of_kind(&self, kind: Kind) -> Vec<usize> {
        self.sources.iter().enumerate().filter(|(_, source)| source.kind == kind).map(|(at, _)| at).collect()
    }

    /// Home: the first covers of each kind. A kind that is alone there has more shelves.
    pub fn home(&self) -> Vec<Shelf> {
        let kinds = self.pages().len() - 1;
        let shelves = if kinds == 1 { SHELVES_ALONE } else { SHELVES_SHARED };
        let mut home = Vec::new();
        for kind in KINDS {
            home.extend(self.of_kind(kind).chunks(SHELF).take(shelves).enumerate().map(|(number, cards)| Shelf { title: kind.shelf(number), cards: cards.to_vec() }));
        }
        home
    }

    /// The covers of a page, as numbers of `sources`.
    pub fn cards(&self, page: Option<Kind>) -> Vec<usize> {
        match page {
            Some(kind) => self.of_kind(kind),
            None => self.home().into_iter().flat_map(|shelf| shelf.cards).collect(),
        }
    }
}

/// The shelf of Home the card numbered `at` is in, and which one of it that is.
pub fn shelf_of(shelves: &[Shelf], at: usize) -> (usize, usize) {
    let mut before = 0;
    for (number, shelf) in shelves.iter().enumerate() {
        if at < before + shelf.cards.len() {
            return (number, at - before);
        }
        before += shelf.cards.len();
    }
    (shelves.len().saturating_sub(1), shelves.last().map_or(0, |shelf| shelf.cards.len().saturating_sub(1)))
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Way {
    Up,
    Down,
    Left,
    Right,
}

/// What the listener asked for.
#[derive(Debug, Clone, PartialEq)]
pub enum Asked {
    Nothing,
    /// Start this song of the source; the source from its beginning when it is empty.
    Play { source: String, song: String },
    Shuffle,
    /// Pause, or play on.
    Pause,
}

/// A source, opened.
#[derive(Debug, Clone, PartialEq)]
pub struct Detail {
    pub source: String,
    /// The row the listener is on, and the first row in view.
    pub at: usize,
    pub first: usize,
    /// On Play (0) or Shuffle (1) instead of on a row.
    pub button: Option<usize>,
}

#[derive(Debug, Clone, PartialEq, Default)]
pub struct Browser {
    /// The page in view: Home, or a kind.
    pub page: Option<Kind>,
    /// On what is playing, not in the library.
    pub on_now: bool,
    /// On the row of pages along the top.
    pub tabs: bool,
    /// The cover the listener is on, and the first row of covers in view.
    pub at: usize,
    pub first_row: usize,
    pub detail: Option<Detail>,
}

/// Where the listener is, as the presses take it.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Stop {
    Now,
    Tab,
    Card(usize),
    Button(usize),
    Row(usize),
}

/// A row of covers as it stands on the screen: its first card, how many there are, how many there is room for.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct Line {
    first: usize,
    len: usize,
    slots: usize,
}

fn lines(count: usize, columns: usize, first: usize) -> impl Iterator<Item = Line> {
    (0..count.div_ceil(columns)).map(move |row| Line { first: first + row * columns, len: columns.min(count - row * columns), slots: columns })
}

/// The card in `to` that lies most under (or over) the one numbered `slot` of `from`.
fn across(from: &Line, slot: usize, to: &Line) -> usize {
    let under = (2 * slot + 1) * to.slots / (2 * from.slots);
    to.first + under.min(to.len - 1)
}

/// The card a press in this direction goes to; None: there is none.
fn beside(lines: &[Line], at: usize, way: Way) -> Option<usize> {
    let on = lines.iter().position(|line| (line.first..line.first + line.len).contains(&at))?;
    let (line, slot) = (&lines[on], at - lines[on].first);
    match way {
        Way::Left => (slot > 0).then(|| at - 1),
        Way::Right => (slot + 1 < line.len).then_some(at + 1),
        Way::Up => on.checked_sub(1).map(|above| across(line, slot, &lines[above])),
        Way::Down => lines.get(on + 1).map(|below| across(line, slot, below)),
    }
}

impl Browser {
    /// The wheel was opened, or the listener goes in: on the row of pages, nothing opened, each page from its top.
    pub fn look(&mut self) {
        *self = Browser { page: self.page, tabs: true, ..Browser::default() };
    }

    /// Before anything is done with it: what is gone from the library is gone from here.
    pub fn settle(&mut self, library: &Library) {
        if !library.pages().contains(&self.page) {
            self.page = None;
            self.look();
        }
        if self.detail.as_ref().is_some_and(|detail| library.source(&detail.source).is_none()) {
            self.look();
        }
        let cards = library.cards(self.page).len();
        self.at = self.at.min(cards.saturating_sub(1));
        if let Some(detail) = &mut self.detail {
            let rows = library.songs(&detail.source).map_or(0, <[Song]>::len);
            detail.at = detail.at.min(rows.saturating_sub(1));
            detail.first = detail.first.min(rows.saturating_sub(LIST_ROWS)).min(detail.at);
            if rows == 0 && detail.button.is_none() {
                detail.button = Some(0);
            }
        } else if cards == 0 && !self.on_now {
            self.tabs = true;
        }
    }

    pub fn stop(&self) -> Stop {
        match &self.detail {
            _ if self.on_now => Stop::Now,
            Some(Detail { button: Some(button), .. }) => Stop::Button(*button),
            Some(detail) => Stop::Row(detail.at),
            None if self.tabs => Stop::Tab,
            None => Stop::Card(self.at),
        }
    }

    fn to(&mut self, on_now: bool, tabs: bool) {
        (self.on_now, self.tabs) = (on_now, tabs);
    }

    /// Puts the listener on this cover of the page and keeps it in view.
    fn go_to(&mut self, at: usize) {
        self.at = at;
        let row = at / COLUMNS;
        self.first_row = self.first_row.clamp((row + 1).saturating_sub(GRID_ROWS), row);
    }

    /// A press in this direction. True when it went anywhere.
    pub fn step(&mut self, way: Way, library: &Library) -> bool {
        self.settle(library);
        let before = self.clone();
        match (self.stop(), way) {
            // From what is playing, back to where the listener was in the library.
            (Stop::Now, Way::Right) => {
                let empty = self.detail.is_none() && library.cards(self.page).is_empty();
                self.to(false, empty || self.tabs);
            }
            (Stop::Now, _) => {}
            (Stop::Tab, Way::Left | Way::Right) => {
                let pages = library.pages();
                let at = pages.iter().position(|page| *page == self.page).unwrap_or(0);
                match (at, way) {
                    (0, Way::Left) => self.to(true, true),
                    (at, way) => {
                        let to = if way == Way::Left { at - 1 } else { (at + 1).min(pages.len() - 1) };
                        if to != at {
                            *self = Browser { page: pages[to], tabs: true, ..Browser::default() };
                        }
                    }
                }
            }
            (Stop::Tab, Way::Down) => {
                if !library.cards(self.page).is_empty() {
                    self.to(false, false);
                }
            }
            (Stop::Tab, Way::Up) => {}
            (Stop::Card(at), way) => {
                let lines: Vec<Line> = match self.page {
                    Some(_) => lines(library.cards(self.page).len(), COLUMNS, 0).collect(),
                    None => {
                        let mut first = 0;
                        library.home().iter().map(|shelf| {
                            first += shelf.cards.len();
                            Line { first: first - shelf.cards.len(), len: shelf.cards.len(), slots: SHELF }
                        }).collect()
                    }
                };
                match (beside(&lines, at, way), way) {
                    (Some(to), _) => self.go_to(to),
                    (None, Way::Up) => self.to(false, true),
                    (None, Way::Left) => self.to(true, false),
                    (None, _) => {}
                }
            }
            (Stop::Button(0) | Stop::Row(_), Way::Left) => self.to(true, false),
            (stop, way) => {
                let Some(detail) = &mut self.detail else {
                    return false;
                };
                let rows = library.songs(&detail.source).map_or(0, <[Song]>::len);
                match (stop, way) {
                    (Stop::Button(button), Way::Left) => detail.button = Some(button - 1),
                    (Stop::Button(button), Way::Right) => detail.button = Some((button + 1).min(BUTTONS - 1)),
                    (Stop::Button(_), Way::Down) if rows > 0 => detail.button = None,
                    (Stop::Row(0), Way::Up) => detail.button = Some(0),
                    (Stop::Row(row), Way::Up) => detail.at = row - 1,
                    (Stop::Row(row), Way::Down) => detail.at = (row + 1).min(rows.saturating_sub(1)),
                    _ => {}
                }
                detail.first = detail.first.clamp((detail.at + 1).saturating_sub(LIST_ROWS), detail.at);
            }
        }
        *self != before
    }

    /// The button that takes.
    pub fn take(&mut self, library: &Library) -> Asked {
        self.settle(library);
        match (self.stop(), &self.detail) {
            (Stop::Now, _) => return Asked::Pause,
            (Stop::Tab, _) => {
                self.step(Way::Down, library);
            }
            (Stop::Card(at), _) => {
                if let Some(source) = library.cards(self.page).get(at).and_then(|at| library.sources.get(*at)) {
                    self.detail = Some(Detail { source: source.id.clone(), at: 0, first: 0, button: Some(0) });
                }
            }
            (Stop::Button(0), Some(detail)) => return Asked::Play { source: detail.source.clone(), song: String::new() },
            (Stop::Button(_), _) => return Asked::Shuffle,
            (Stop::Row(row), Some(detail)) => {
                if let Some(song) = library.songs(&detail.source).and_then(|songs| songs.get(row)).filter(|song| !song.id.is_empty()) {
                    return Asked::Play { source: detail.source.clone(), song: song.id.clone() };
                }
            }
            (Stop::Row(_), None) => {}
        }
        Asked::Nothing
    }

    /// The button that goes back: out of what is opened, up to the row of pages. True: from there, out of the panel.
    pub fn back(&mut self) -> bool {
        if self.detail.take().is_some() {
            self.to(false, false);
            return false;
        }
        if self.tabs && !self.on_now {
            return true;
        }
        self.to(false, true);
        false
    }

    /// What that button does here, in a word.
    pub fn back_word(&self) -> &'static str {
        if self.stop() == Stop::Tab { "Close" } else { "Back" }
    }

    /// What the button that takes does here, in a word.
    pub fn take_word(&self, paused: bool) -> &'static str {
        match self.stop() {
            Stop::Now if paused => "Play on",
            Stop::Now => "Pause",
            Stop::Tab | Stop::Card(_) => "Open",
            Stop::Button(1) => "Change",
            Stop::Button(_) | Stop::Row(_) => "Play",
        }
    }
}

#[cfg(test)]
pub mod tests {
    use super::*;
    use std::collections::HashSet;

    pub fn library(counts: &[(Kind, usize)]) -> Library {
        let mut library = Library::default();
        let sources = counts.iter().copied().flat_map(|(kind, count)| (0..count).map(move |number| Source { id: format!("{kind:?}{number}"), kind, name: format!("{} {number}", kind.name()), count: 20, cover: format!("c{number}"), version: 1 }));
        library.set_sources(sources.collect());
        library
    }

    pub fn songs(count: usize) -> Vec<Song> {
        (0..count).map(|number| Song { id: format!("s{number}"), title: format!("Song {number}"), by: "Someone".into(), seconds: 200.0, cover: String::new() }).collect()
    }

    const WAYS: [Way; 4] = [Way::Up, Way::Down, Way::Left, Way::Right];

    #[test]
    fn home_has_a_shelf_for_each_kind_and_a_page_for_each_that_is_there() {
        let library = library(&[(Kind::Local, 9), (Kind::YouTube, 2), (Kind::Subsonic, 1)]);
        assert_eq!(library.pages(), [None, Some(Kind::Local), Some(Kind::YouTube), Some(Kind::Subsonic)]);
        let shape: Vec<(&str, usize)> = library.home().iter().map(|shelf| (shelf.title, shelf.cards.len())).collect();
        assert_eq!(shape, [("Your music folders", 6), ("Your YouTube playlists", 2), ("Your Subsonic playlists", 1)]);
        assert_eq!((library.cards(None).len(), library.cards(Some(Kind::Local)).len()), (9, 9));
        assert_eq!((shelf_of(&library.home(), 0), shelf_of(&library.home(), 7), shelf_of(&library.home(), 99)), ((0, 0), (1, 1), (2, 0)));
        // A kind that is alone has more shelves there, and with nothing at all there is only Home.
        let alone = super::tests::library(&[(Kind::YouTube, 20)]);
        assert_eq!(alone.home().iter().map(|shelf| shelf.cards.len()).collect::<Vec<_>>(), [6, 6, 6]);
        assert_eq!(Library::default().pages(), [None]);
    }

    #[test]
    fn every_place_is_reached_with_the_four_directions_and_every_press_leads_to_what_is_beside() {
        let mut library = library(&[(Kind::Local, 9), (Kind::YouTube, 3)]);
        library.set_songs("Local0", 30, 0, songs(30));
        for opened in [false, true] {
            let mut start = Browser::default();
            start.look();
            if opened {
                start.step(Way::Down, &library);
                start.take(&library);
                assert_eq!(start.stop(), Stop::Button(0));
            }
            let mut seen: HashSet<(Option<Kind>, Stop)> = HashSet::new();
            let mut open = vec![start];
            while let Some(browser) = open.pop() {
                if !seen.insert((browser.page, browser.stop())) {
                    continue;
                }
                for way in WAYS {
                    let mut next = browser.clone();
                    let went = next.step(way, &library);
                    assert_eq!(went, next != browser);
                    assert_eq!(next.detail.is_some(), opened, "a direction never opens nor closes");
                    open.push(next);
                }
            }
            let stops = |page: Option<Kind>| seen.iter().filter(|(on, _)| *on == page).map(|(_, stop)| *stop).collect::<HashSet<_>>();
            if opened {
                assert!((0..30).all(|row| stops(None).contains(&Stop::Row(row))) && stops(None).contains(&Stop::Button(1)) && stops(None).contains(&Stop::Now));
            } else {
                assert_eq!((stops(None).len(), stops(Some(Kind::Local)).len(), stops(Some(Kind::YouTube)).len()), (9 + 2, 9 + 1 + 1, 3 + 1 + 1));
            }
        }
    }

    #[test]
    fn a_cover_opens_on_play_and_a_song_is_played_in_its_source() {
        let mut library = library(&[(Kind::Local, 3), (Kind::YouTube, 7)]);
        let mut browser = Browser::default();
        browser.look();
        assert_eq!((browser.back_word(), browser.stop()), ("Close", Stop::Tab));
        assert_eq!(browser.take(&library), Asked::Nothing);
        browser.step(Way::Down, &library);
        // Under the first folder is the first of the YouTube playlists.
        assert_eq!(browser.stop(), Stop::Card(3));
        assert_eq!(browser.take(&library), Asked::Nothing);
        let source = browser.detail.as_ref().unwrap().source.clone();
        assert!(source == "YouTube0" && library.ask(&source) && !library.ask(&source));
        // Its songs are not here yet: Play works, down leads nowhere.
        assert!(!browser.step(Way::Down, &library));
        assert_eq!(browser.take(&library), Asked::Play { source: source.clone(), song: String::new() });
        library.set_songs(&source, 12, 0, songs(12));
        assert!(!library.ask(&source));
        browser.step(Way::Right, &library);
        assert_eq!((browser.take(&library), browser.take_word(false)), (Asked::Shuffle, "Change"));
        for _ in 0..10 {
            browser.step(Way::Down, &library);
        }
        let detail = browser.detail.clone().unwrap();
        assert_eq!((detail.at, detail.first, browser.stop()), (9, 3, Stop::Row(9)));
        assert_eq!(browser.take(&library), Asked::Play { source: source.clone(), song: "s9".into() });
        assert!(!browser.back());
        assert_eq!((browser.stop(), browser.detail.is_none()), (Stop::Card(3), true));
        assert!(!browser.back() && browser.back());
    }

    #[test]
    fn what_goes_away_while_it_is_looked_at_leaves_the_listener_somewhere_that_exists() {
        let mut library = library(&[(Kind::Local, 2), (Kind::YouTube, 2)]);
        library.set_songs("YouTube1", 9, 0, songs(9));
        let mut browser = Browser { page: Some(Kind::YouTube), at: 1, detail: Some(Detail { source: "YouTube1".into(), at: 8, first: 2, button: None }), ..Browser::default() };
        browser.settle(&library);
        assert_eq!(browser.stop(), Stop::Row(8));
        // The playlist was read again and is shorter now.
        let mut sources = library.sources.clone();
        sources[3].version = 2;
        library.set_sources(sources.clone());
        assert!(library.songs("YouTube1").is_none());
        browser.settle(&library);
        assert_eq!(browser.stop(), Stop::Button(0));
        // It was taken out of the mod's list, then all of its kind.
        sources.truncate(3);
        library.set_sources(sources.clone());
        browser.settle(&library);
        assert_eq!((browser.stop(), browser.page), (Stop::Tab, Some(Kind::YouTube)));
        sources.truncate(2);
        library.set_sources(sources);
        browser.settle(&library);
        assert_eq!((browser.stop(), browser.page), (Stop::Tab, None));
        let mut empty = Browser::default();
        empty.settle(&Library::default());
        assert!(!empty.step(Way::Down, &Library::default()) && empty.step(Way::Left, &Library::default()));
        assert_eq!((empty.stop(), empty.take(&Library::default())), (Stop::Now, Asked::Pause));
    }

    #[test]
    fn songs_come_in_parts_and_only_the_last_opened_are_kept() {
        let mut library = library(&[(Kind::Local, 6)]);
        library.set_songs("Local0", 5, 0, songs(2));
        library.set_songs("Local0", 5, 3, songs(9));
        let rows = library.songs("Local0").unwrap();
        assert_eq!(rows.iter().map(|song| song.id.as_str()).collect::<Vec<_>>(), ["s0", "s1", "", "s0", "s1"]);
        for number in 1..5 {
            library.set_songs(&format!("Local{number}"), 1, 0, songs(1));
        }
        assert!(library.songs("Local0").is_none() && library.songs("Local4").is_some());
    }
}
