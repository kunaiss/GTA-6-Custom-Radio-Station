//! Painting pictures in memory: rounded shapes, covers, and words in the PC's own fonts. What is painted here is
//! handed to the game as a texture and drawn by the game.

use std::collections::HashMap;
use std::sync::Arc;

use ttf_parser::{Face as Shapes, GlyphId, OutlineBuilder};

use crate::files::Mapped;

/// Red, green, blue, alpha.
pub type Color = [u8; 4];

pub const WHITE: Color = [255, 255, 255, 255];

const FONT_FOLDER: &str = "C:\\Windows\\Fonts";
/// The first of each row that is there is used.
const REGULAR: [&str; 3] = ["segoeui.ttf", "arial.ttf", "tahoma.ttf"];
const BOLD: [&str; 3] = ["segoeuib.ttf", "arialbd.ttf", "tahomabd.ttf"];
/// For letters those do not have: Chinese, Japanese, Korean, signs. Opened when such a letter is first drawn.
const OTHERS: [&str; 6] = ["msyh.ttc", "YuGothM.ttc", "meiryo.ttc", "malgun.ttf", "seguisym.ttf", "msgothic.ttc"];
const ELLIPSIS: &str = "...";

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Face {
    Regular,
    Bold,
}

/// The PC's fonts and the letters drawn with them.
pub struct Fonts {
    regular: Shapes<'static>,
    bold: Shapes<'static>,
    others: Vec<Shapes<'static>>,
    others_read: bool,
    /// Letters already drawn, by face, letter and size in quarter pixels.
    drawn: HashMap<(Face, char, u32), Arc<Glyph>>,
}

struct Glyph {
    width: usize,
    height: usize,
    left: i32,
    /// From the baseline up to the top of the letter's picture.
    top: i32,
    advance: f32,
    coverage: Vec<u8>,
}

fn font(name: &str) -> Option<Shapes<'static>> {
    // A font stays open for as long as the plugin is loaded: the file is mapped, not read.
    let file: &'static Mapped = Box::leak(Box::new(Mapped::open(&format!("{FONT_FOLDER}\\{name}"))?));
    Shapes::parse(file.bytes(), 0).ok()
}

impl Fonts {
    /// The PC's fonts; None when it has none of the ones we know.
    pub fn load() -> Option<Fonts> {
        let first = |names: &[&str]| names.iter().find_map(|name| font(name));
        Some(Fonts { regular: first(&REGULAR)?, bold: first(&BOLD)?, others: Vec::new(), others_read: false, drawn: HashMap::new() })
    }

    fn glyph(&mut self, face: Face, letter: char, size: f32) -> Arc<Glyph> {
        let key = (face, letter, (size * 4.0) as u32);
        if let Some(glyph) = self.drawn.get(&key) {
            return glyph.clone();
        }
        let own = if face == Face::Bold { &self.bold } else { &self.regular };
        if own.glyph_index(letter).is_none() && !letter.is_whitespace() && !self.others_read {
            self.others_read = true;
            self.others = OTHERS.iter().filter_map(|name| font(name)).collect();
        }
        let own = if face == Face::Bold { &self.bold } else { &self.regular };
        // A letter no font has takes no room, rather than showing as an empty box.
        let found = std::iter::once(own).chain(&self.others).find_map(|shapes| Some((shapes, shapes.glyph_index(letter)?)));
        let glyph = Arc::new(found.map_or_else(Glyph::nothing, |(shapes, id)| Glyph::draw(shapes, id, size)));
        self.drawn.insert(key, glyph.clone());
        glyph
    }

    /// How wide `text` is at `size`.
    pub fn width(&mut self, face: Face, size: f32, text: &str) -> f32 {
        text.chars().map(|letter| self.glyph(face, letter, size).advance).sum()
    }

    /// `text`, or its start with dots, in `room` pixels.
    pub fn fit(&mut self, face: Face, size: f32, text: &str, room: f32) -> String {
        if self.width(face, size, text) <= room {
            return text.to_string();
        }
        let dots = self.width(face, size, ELLIPSIS);
        let (mut used, mut kept) = (0.0, String::new());
        for letter in text.chars() {
            used += self.glyph(face, letter, size).advance;
            if used + dots > room {
                break;
            }
            kept.push(letter);
        }
        format!("{}{ELLIPSIS}", kept.trim_end())
    }
}

impl Glyph {
    fn nothing() -> Glyph {
        Glyph { width: 0, height: 0, left: 0, top: 0, advance: 0.0, coverage: Vec::new() }
    }

    fn draw(shapes: &Shapes, id: GlyphId, size: f32) -> Glyph {
        let scale = size / f32::from(shapes.units_per_em());
        let advance = f32::from(shapes.glyph_hor_advance(id).unwrap_or(0)) * scale;
        let Some(bounds) = shapes.glyph_bounding_box(id) else {
            return Glyph { advance, ..Glyph::nothing() };
        };
        let (left, right) = ((f32::from(bounds.x_min) * scale).floor(), (f32::from(bounds.x_max) * scale).ceil());
        let (foot, top) = ((f32::from(bounds.y_min) * scale).floor(), (f32::from(bounds.y_max) * scale).ceil());
        let mut pen = Pen::new((right - left) as usize, (top - foot) as usize, [left, top], scale);
        shapes.outline_glyph(id, &mut pen);
        Glyph { width: pen.width, height: pen.height, left: left as i32, top: top as i32, advance, coverage: pen.coverage() }
    }
}

/// Fills an outline: every edge adds, to the pixels it crosses, how much of them lies to its right; summed along a
/// row that is how much of each pixel the shape covers.
struct Pen {
    width: usize,
    height: usize,
    origin: [f32; 2],
    scale: f32,
    /// A column more than the picture is wide, on either side of what an edge can touch.
    row: usize,
    sums: Vec<f32>,
    at: [f32; 2],
    from: [f32; 2],
}

impl Pen {
    fn new(width: usize, height: usize, origin: [f32; 2], scale: f32) -> Pen {
        let row = width + 2;
        Pen { width, height, origin, scale, row, sums: vec![0.0; row * height], at: [0.0; 2], from: [0.0; 2] }
    }

    /// A point of the font on the picture: rows from the top, never outside it.
    fn point(&self, x: f32, y: f32) -> [f32; 2] {
        [(x * self.scale - self.origin[0]).clamp(0.0, self.width as f32), (self.origin[1] - y * self.scale).clamp(0.0, self.height as f32)]
    }

    fn edge(&mut self, to: [f32; 2]) {
        let from = std::mem::replace(&mut self.at, to);
        if from[1] == to[1] {
            return;
        }
        let (sign, [x0, y0], [x1, y1]) = if from[1] < to[1] { (1.0, from, to) } else { (-1.0, to, from) };
        let slope = (x1 - x0) / (y1 - y0);
        let mut x = x0;
        for y in y0 as usize..(y1.ceil() as usize).min(self.height) {
            let tall = ((y + 1) as f32).min(y1) - (y as f32).max(y0);
            let next = x + slope * tall;
            let (low, high) = if x < next { (x, next) } else { (next, x) };
            let line = &mut self.sums[y * self.row..(y + 1) * self.row];
            let (first, last) = (low as usize, high as usize);
            let amount = sign * tall;
            if first == last {
                let inside = 1.0 - ((low + high) / 2.0 - first as f32);
                line[first] += amount * inside;
                line[first + 1] += amount * (1.0 - inside);
            } else {
                // The edge crosses several pixels in this row: each gets its share by the width it is crossed over.
                let per = amount / (high - low);
                let mut before = 0.0;
                for (column, sum) in line.iter_mut().enumerate().take(last + 1).skip(first) {
                    let (a, b) = (low.max(column as f32), high.min((column + 1) as f32));
                    let crossed = (b - a).max(0.0) * per;
                    let inside = 1.0 - ((a + b) / 2.0 - column as f32);
                    *sum += before + crossed * inside;
                    before = crossed * (1.0 - inside);
                }
                line[last + 1] += before;
            }
            x = next;
        }
    }

    fn curve(&mut self, steps: usize, at: impl Fn(f32) -> [f32; 2]) {
        for step in 1..=steps {
            self.edge(at(step as f32 / steps as f32));
        }
    }

    fn coverage(&self) -> Vec<u8> {
        let mut coverage = Vec::with_capacity(self.width * self.height);
        for line in self.sums.chunks(self.row) {
            let mut sum = 0.0f32;
            coverage.extend(line[..self.width].iter().map(|share| {
                sum += share;
                (sum.abs().min(1.0) * 255.0).round() as u8
            }));
        }
        coverage
    }
}

/// Straight pieces a curve is drawn with: enough for the largest letters here.
fn steps(a: [f32; 2], b: [f32; 2]) -> usize {
    (((a[0] - b[0]).abs() + (a[1] - b[1]).abs()) / 3.0).ceil().clamp(2.0, 12.0) as usize
}

impl OutlineBuilder for Pen {
    fn move_to(&mut self, x: f32, y: f32) {
        self.at = self.point(x, y);
        self.from = self.at;
    }

    fn line_to(&mut self, x: f32, y: f32) {
        let to = self.point(x, y);
        self.edge(to);
    }

    fn quad_to(&mut self, x1: f32, y1: f32, x: f32, y: f32) {
        let (a, b, c) = (self.at, self.point(x1, y1), self.point(x, y));
        self.curve(steps(a, c), |t| [0, 1].map(|i| (1.0 - t) * (1.0 - t) * a[i] + 2.0 * (1.0 - t) * t * b[i] + t * t * c[i]));
    }

    fn curve_to(&mut self, x1: f32, y1: f32, x2: f32, y2: f32, x: f32, y: f32) {
        let (a, b, c, d) = (self.at, self.point(x1, y1), self.point(x2, y2), self.point(x, y));
        self.curve(steps(a, d) + 2, |t| {
            let u = 1.0 - t;
            [0, 1].map(|i| u * u * u * a[i] + 3.0 * u * u * t * b[i] + 3.0 * u * t * t * c[i] + t * t * t * d[i])
        });
    }

    fn close(&mut self) {
        self.edge(self.from);
    }
}

/// A picture being painted: `width` x `height` pixels, rows from the top, alpha not multiplied in.
#[derive(Clone, PartialEq)]
pub struct Canvas {
    pub width: u32,
    pub height: u32,
    pub pixels: Vec<u8>,
}

impl Canvas {
    pub fn new(width: u32, height: u32) -> Canvas {
        Canvas { width, height, pixels: vec![0; width as usize * height as usize * 4] }
    }

    /// Empties the picture. One whose pixels were let go (`rest`) has them back here: every painting of a page begins
    /// with this.
    pub fn clear(&mut self) {
        let whole = self.width as usize * self.height as usize * 4;
        if self.pixels.len() == whole {
            self.pixels.fill(0);
        } else {
            self.pixels = vec![0; whole];
        }
    }

    /// Lets the pixels go while the picture is not shown. Nothing may be painted on it before `clear`.
    pub fn rest(&mut self) {
        self.pixels = Vec::new();
    }

    /// Lays `color` over the pixel, as much as `coverage` (0 to 1) says.
    pub fn blend(&mut self, x: i32, y: i32, color: Color, coverage: f32) {
        if x < 0 || y < 0 || x >= self.width as i32 || y >= self.height as i32 {
            return;
        }
        let over = f32::from(color[3]) / 255.0 * coverage.clamp(0.0, 1.0);
        if over <= 0.0 {
            return;
        }
        let at = (y as usize * self.width as usize + x as usize) * 4;
        let under = f32::from(self.pixels[at + 3]) / 255.0 * (1.0 - over);
        let alpha = over + under;
        for channel in 0..3 {
            self.pixels[at + channel] = ((f32::from(color[channel]) * over + f32::from(self.pixels[at + channel]) * under) / alpha).round() as u8;
        }
        self.pixels[at + 3] = (alpha * 255.0).round() as u8;
    }

    pub fn fill(&mut self, [x, y, w, h]: [i32; 4], color: Color) {
        for row in y.max(0)..(y + h).min(self.height as i32) {
            for column in x.max(0)..(x + w).min(self.width as i32) {
                self.put(column, row, color);
            }
        }
    }

    /// Lays `color` over the pixel; one that hides what is under it is simply written.
    fn put(&mut self, x: i32, y: i32, color: Color) {
        if color[3] == 255 {
            let at = (y as usize * self.width as usize + x as usize) * 4;
            self.pixels[at..at + 4].copy_from_slice(&color);
        } else {
            self.blend(x, y, color, 1.0);
        }
    }

    /// A rectangle with its corners rounded by `radius`.
    pub fn round(&mut self, [x, y, w, h]: [i32; 4], radius: f32, color: Color) {
        let edge = radius.min(w as f32 / 2.0).min(h as f32 / 2.0).ceil() as i32 + 1;
        for row in y.max(0)..(y + h).min(self.height as i32) {
            for column in x.max(0)..(x + w).min(self.width as i32) {
                // Only the corners are rounded: the rest is simply filled.
                let (from_left, from_top) = (column - x, row - y);
                if (from_left >= edge && from_left < w - edge) || (from_top >= edge && from_top < h - edge) {
                    self.put(column, row, color);
                    continue;
                }
                let depth = rounded(from_left as f32 + 0.5, from_top as f32 + 0.5, w as f32, h as f32, radius);
                if depth > -0.5 {
                    self.blend(column, row, color, depth + 0.5);
                }
            }
        }
    }

    /// `color` over the rectangle, as strong as `alpha` at its top and thinning to nothing at its foot, the top corners
    /// rounded by `radius`: the tint behind the head of a page.
    pub fn wash(&mut self, [x, y, w, h]: [i32; 4], radius: f32, color: [u8; 3], alpha: u8) {
        for row in y.max(0)..(y + h).min(self.height as i32) {
            let strength = (1.0 - (row - y) as f32 / h as f32).powf(1.6) * f32::from(alpha);
            for column in x.max(0)..(x + w).min(self.width as i32) {
                // Taller than it is, so that only the top corners are rounded.
                let depth = rounded((column - x) as f32 + 0.5, (row - y) as f32 + 0.5, w as f32, h as f32 + radius * 4.0, radius);
                if depth > -0.5 {
                    self.blend(column, row, [color[0], color[1], color[2], strength.round() as u8], depth + 0.5);
                }
            }
        }
    }

    /// Takes away what is in the rectangle.
    pub fn erase(&mut self, [x, y, w, h]: [i32; 4]) {
        for row in y.max(0)..(y + h).min(self.height as i32) {
            let (from, to) = (x.clamp(0, self.width as i32) as usize, (x + w).clamp(0, self.width as i32) as usize);
            let line = row as usize * self.width as usize * 4;
            self.pixels[line + from * 4..line + to * 4].fill(0);
        }
    }

    /// Thins what is in the rectangle out towards its foot, to nothing: what goes on below the view.
    pub fn fade(&mut self, [x, y, w, h]: [i32; 4]) {
        for row in y.max(0)..(y + h).min(self.height as i32) {
            let keep = 1.0 - (row - y + 1) as f32 / h as f32;
            for column in x.max(0)..(x + w).min(self.width as i32) {
                let at = (row as usize * self.width as usize + column as usize) * 4 + 3;
                self.pixels[at] = (f32::from(self.pixels[at]) * keep) as u8;
            }
        }
    }

    /// The outline, `thick` pixels inwards, of a rectangle with rounded corners.
    pub fn ring(&mut self, [x, y, w, h]: [i32; 4], radius: f32, thick: f32, color: Color) {
        self.shape([x, y, w, h], color, |px, py| {
            let outer = rounded(px, py, w as f32, h as f32, radius);
            outer.min(thick - outer)
        });
    }

    pub fn circle(&mut self, cx: f32, cy: f32, radius: f32, color: Color) {
        let side = (radius * 2.0).ceil() as i32 + 2;
        let (x, y) = ((cx - radius).floor() as i32 - 1, (cy - radius).floor() as i32 - 1);
        self.shape([x, y, side, side], color, |px, py| radius - ((px + x as f32 - cx).powi(2) + (py + y as f32 - cy).powi(2)).sqrt());
    }

    /// A triangle pointing right (the play sign), in the square of `side` at `x`, `y`.
    pub fn play_sign(&mut self, x: f32, y: f32, side: f32, color: Color) {
        let (left, tip) = (side * 0.16, side * 0.94);
        let slope = side / 2.0 / (tip - left);
        let norm = (1.0 + slope * slope).sqrt();
        self.shape([x as i32, y as i32, side as i32 + 1, side as i32 + 1], color, |px, py| {
            let (px, py) = (px + x.floor() - x, py + y.floor() - y);
            let along = (px - left) * slope;
            (px - left).min((py - along) / norm).min((side - along - py) / norm)
        });
    }

    /// Paints where `inside` (given a pixel's middle, from the rectangle's corner) is positive; its value within a pixel
    /// of the edge is how far inside the middle is, which smooths the edge.
    fn shape(&mut self, [x, y, w, h]: [i32; 4], color: Color, inside: impl Fn(f32, f32) -> f32) {
        for row in y.max(0)..(y + h).min(self.height as i32) {
            for column in x.max(0)..(x + w).min(self.width as i32) {
                let depth = inside((column - x) as f32 + 0.5, (row - y) as f32 + 0.5);
                if depth > -0.5 {
                    self.blend(column, row, color, depth + 0.5);
                }
            }
        }
    }

    /// `image` as it is, its corners rounded by `radius`, its top left at `x`, `y`.
    pub fn image(&mut self, image: &Canvas, x: i32, y: i32, radius: f32) {
        let (w, h) = (image.width as i32, image.height as i32);
        let edge = radius.ceil() as i32 + 1;
        for row in 0..h {
            for column in 0..w {
                let (px, py) = (x + column, y + row);
                if px < 0 || py < 0 || px >= self.width as i32 || py >= self.height as i32 {
                    continue;
                }
                let at = ((row * w + column) * 4) as usize;
                let pixel = [image.pixels[at], image.pixels[at + 1], image.pixels[at + 2], image.pixels[at + 3]];
                // Only the corners are rounded: the rest is laid down as it is.
                if radius <= 0.0 || (column >= edge && column < w - edge) || (row >= edge && row < h - edge) {
                    self.put(px, py, pixel);
                    continue;
                }
                let depth = rounded(column as f32 + 0.5, row as f32 + 0.5, w as f32, h as f32, radius);
                if depth > -0.5 {
                    self.blend(px, py, pixel, depth + 0.5);
                }
            }
        }
    }

    /// Writes `text` from `x`, with its baseline at `baseline`. Gives where it ended.
    pub fn text(&mut self, fonts: &mut Fonts, face: Face, size: f32, x: f32, baseline: f32, color: Color, text: &str) -> f32 {
        let mut pen = x;
        for letter in text.chars() {
            let glyph = fonts.glyph(face, letter, size);
            let (left, top) = (pen.round() as i32 + glyph.left, baseline.round() as i32 - glyph.top);
            for row in 0..glyph.height {
                for column in 0..glyph.width {
                    let coverage = glyph.coverage[row * glyph.width + column];
                    if coverage > 0 {
                        self.blend(left + column as i32, top + row as i32, color, f32::from(coverage) / 255.0);
                    }
                }
            }
            pen += glyph.advance;
        }
        pen
    }

    /// `text` in `room` pixels at most, cut with dots when longer.
    pub fn text_in(&mut self, fonts: &mut Fonts, face: Face, size: f32, x: f32, baseline: f32, room: f32, color: Color, text: &str) -> f32 {
        let text = fonts.fit(face, size, text, room);
        self.text(fonts, face, size, x, baseline, color, &text)
    }

    /// `text` with its middle at `middle`.
    pub fn text_mid(&mut self, fonts: &mut Fonts, face: Face, size: f32, middle: f32, baseline: f32, color: Color, text: &str) {
        let wide = fonts.width(face, size, text);
        self.text(fonts, face, size, middle - wide / 2.0, baseline, color, text);
    }

    /// `text` ending at `right`. Gives where it began.
    pub fn text_right(&mut self, fonts: &mut Fonts, face: Face, size: f32, right: f32, baseline: f32, color: Color, text: &str) -> f32 {
        let left = right - fonts.width(face, size, text);
        self.text(fonts, face, size, left, baseline, color, text);
        left
    }
}

/// How far inside a rectangle of `w` x `h` with corners rounded by `radius` the point is (negative: outside).
fn rounded(px: f32, py: f32, w: f32, h: f32, radius: f32) -> f32 {
    let radius = radius.min(w / 2.0).min(h / 2.0);
    let (dx, dy) = ((px - w / 2.0).abs() - (w / 2.0 - radius), (py - h / 2.0).abs() - (h / 2.0 - radius));
    let outside = (dx.max(0.0).powi(2) + dy.max(0.0).powi(2)).sqrt();
    radius - outside - dx.max(dy).min(0.0)
}

/// "3:07", "1:02:45"
pub fn clock(seconds: f64) -> String {
    let seconds = seconds.max(0.0) as u64;
    if seconds >= 3600 { format!("{}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60) } else { format!("{}:{:02}", seconds / 60, seconds % 60) }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn an_outline_covers_just_the_pixels_it_encloses() {
        // A square from 1.5 to 4.5, and a hole in it wound the other way.
        let mut pen = Pen::new(6, 6, [0.0, 6.0], 1.0);
        for square in [[(1.5, 1.5), (4.5, 1.5), (4.5, 4.5), (1.5, 4.5)], [(2.0, 2.0), (2.0, 3.0), (3.0, 3.0), (3.0, 2.0)]] {
            pen.move_to(square[0].0, square[0].1);
            square[1..].iter().for_each(|(x, y)| pen.line_to(*x, *y));
            pen.close();
        }
        let coverage = pen.coverage();
        let at = |x: usize, y: usize| coverage[y * 6 + x];
        assert_eq!((at(0, 0), at(3, 2), at(1, 2), at(1, 1), at(2, 3), at(5, 5)), (0, 255, 128, 64, 0, 0));
        let sum: u32 = coverage.iter().map(|share| u32::from(*share)).sum();
        assert!(sum.abs_diff(8 * 255) <= 8, "{sum}");
        // A slanted edge: half of the square it runs through.
        let mut pen = Pen::new(4, 4, [0.0, 4.0], 1.0);
        pen.move_to(0.0, 0.0);
        pen.line_to(4.0, 0.0);
        pen.line_to(4.0, 4.0);
        pen.close();
        let sum: u32 = pen.coverage().iter().map(|share| u32::from(*share)).sum();
        assert!(sum.abs_diff(8 * 255) <= 8, "{sum}");
    }

    #[test]
    fn words_have_a_width_and_a_long_one_is_cut_with_dots() {
        let mut fonts = Fonts::load().expect("a font");
        let whole = fonts.width(Face::Bold, 20.0, "Blinding Lights");
        assert!(whole > 100.0 && whole < 200.0);
        assert_eq!(fonts.fit(Face::Bold, 20.0, "Blinding Lights", whole), "Blinding Lights");
        let cut = fonts.fit(Face::Bold, 20.0, "Blinding Lights", 90.0);
        assert!(cut.ends_with("...") && cut.len() < 15 && fonts.width(Face::Bold, 20.0, &cut) <= 90.0);
        let mut canvas = Canvas::new(200, 40);
        let end = canvas.text(&mut fonts, Face::Bold, 20.0, 4.0, 28.0, WHITE, "Blinding Lights");
        assert!((end - 4.0 - whole).abs() < 0.01);
        let painted = canvas.pixels.chunks(4).filter(|pixel| pixel[3] > 128).count();
        assert!((300..1500).contains(&painted), "{painted}");
    }

    #[test]
    fn letters_the_first_font_lacks_come_from_another_one() {
        let mut fonts = Fonts::load().expect("a font");
        if fonts.regular.glyph_index('\u{6b4c}').is_some() || !OTHERS.iter().any(|name| font(name).is_some_and(|shapes| shapes.glyph_index('\u{6b4c}').is_some())) {
            return;
        }
        assert!(fonts.width(Face::Regular, 20.0, "\u{6b4c}") > 10.0);
        // No font has a letter for this: it takes no room.
        assert_eq!(fonts.width(Face::Regular, 20.0, "\u{10ffff}"), 0.0);
    }

    #[test]
    fn a_rounded_rectangle_is_full_in_the_middle_and_empty_in_its_corners() {
        let mut canvas = Canvas::new(40, 20);
        canvas.round([0, 0, 40, 20], 8.0, [10, 20, 30, 255]);
        let alpha = |x: usize, y: usize| canvas.pixels[(y * 40 + x) * 4 + 3];
        assert_eq!([alpha(20, 10), alpha(0, 0), alpha(39, 19), alpha(0, 10)], [255, 0, 0, 255]);
        canvas.rest();
        assert!(canvas.pixels.is_empty());
        canvas.clear();
        assert_eq!(canvas.pixels.len(), 40 * 20 * 4);
        canvas.fill([0, 0, 1, 1], [0, 0, 0, 255]);
        canvas.fill([0, 0, 1, 1], [255, 255, 255, 128]);
        assert_eq!(canvas.pixels[..4], [128, 128, 128, 255]);
        assert_eq!((clock(187.4), clock(3765.0)), ("3:07".into(), "1:02:45".into()));
    }
}
