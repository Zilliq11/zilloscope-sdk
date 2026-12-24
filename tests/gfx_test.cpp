// Native tests of the drawing kit: the text's UTF-8 decoding (Latin-1 letters, French typography, other or truncated
// sequences), its alignments and its clipping at the edges, a font without '?', the generator's reference sequence and
// bounds, the colour helpers, the interpolated sine, the shapes' clipping, the gradient with fewer than two stops, and
// the drawings in letters.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>

#include "../components/zilloscope_fonts/font_hud_5.h"
#include "../components/zilloscope_fonts/font_pixelmix_8.h"
#include "../components/zilloscope_fonts/font_press_start_8.h"
#include "../components/zilloscope_fx/fx.h"
#include "../components/zilloscope_gfx/angle.h"
#include "../components/zilloscope_gfx/canvas.h"
#include "../components/zilloscope_gfx/drawing.h"
#include "../components/zilloscope_gfx/rng.h"
#include "../components/zilloscope_gfx/scroll.h"

using namespace zilloscope;
using zilloscope::fonts::HUD_5;

namespace {

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

// The pixels of a text drawn alone, at (1, 1) on a canvas wide enough.
std::string drawn(const char *text) {
  Canvas canvas(160, 10);
  canvas.text(1, 1, HUD_5, text, Rgb(255, 255, 255));
  return std::string(reinterpret_cast<const char *>(canvas.data()), size_t(canvas.width()) * canvas.height() * 3);
}

void same(const char *text, const char *ascii, const std::string &what) {
  Canvas canvas(1, 1);
  check(text_width(HUD_5, text) == text_width(HUD_5, ascii) && drawn(text) == drawn(ascii),
        "text: " + what);
}

void test_text() {
  same("caf\xC3\xA9 \xC3\x89t\xC3\xA9", "cafe Ete", "Latin-1 letters without their accents");
  same("\xC5\x93uf", "ouf", "oe");
  same("12\xC2\xB0", "12\x7F", "the degree sign in its slot");
  same("a\xC2\xA0" "b", "a b", "no-break space");
  const int space = text_width(HUD_5, " ");
  check(text_width(HUD_5, "prix\xE2\x80\xAF:") == text_width(HUD_5, "prix:") + (space + 1) / 2,
        "text: narrow no-break space (French typography before : ; ! ?, thousands): half a space");
  same("\xC2\xAB oui \xC2\xBB", "\" oui \"", "French quotes");
  same("\xE2\x80\x9C" "a" "\xE2\x80\x9D", "\"a\"", "English quotes");
  same("l\xE2\x80\x99" "eau", "l'eau", "apostrophe");
  same("a\xE2\x80\x93" "b\xE2\x80\x94" "c", "a-b-c", "dashes");
  same("fin\xE2\x80\xA6", "fin.", "ellipsis");
  same("\xE2\x82\xAC" "5", "?5", "another character: '?'");
  same("x\xE2\x80", "x?", "a sequence cut at the text's end: '?', nothing read beyond");
  same("x\xC3", "x?", "a Latin-1 letter cut at the text's end");
}

void test_font_without_question_mark() {
  // A font of the digits only: an unknown character falls back on its first glyph rather than outside its glyphs.
  Font digits = HUD_5;
  digits.first = '0';
  digits.last = '9';
  digits.glyphs = HUD_5.glyphs + ('0' - HUD_5.first);
  Canvas canvas(1, 1);
  check(text_width(digits, "A") == text_width(digits, "0"), "font without '?': its first glyph");
}

void test_rng() {
  // The sequence itself: the device, the simulator and every mirror draw from it, so it must never change
  Rng reference(12345);
  const uint32_t expected[] = {3336926330u, 1697253807u, 2816511904u, 1955480042u, 718842323u};
  bool sequence = true;
  for (uint32_t value : expected)
    sequence = sequence && reference.next() == value;
  check(sequence, "rng: the reference sequence of xorshift32");
  Rng zero(0), one(1);
  check(zero.next() == one.next(), "rng: a zero seed is taken as 1");
  Rng rng(12345);
  bool inside = true;
  for (int i = 0; i < 10000; i++) {
    const int32_t v = rng.range(-3, 3);
    inside = inside && v >= -3 && v <= 3;
  }
  check(inside, "rng: range(-3, 3) within its bounds");
  const int32_t min = std::numeric_limits<int32_t>::min(), max = std::numeric_limits<int32_t>::max();
  check(rng.range(min, max) == min, "rng: the full range, without overflow");
  check(rng.range(max - 1, max) >= max - 1, "rng: a range at the top");
  // rangef stays below its high bound, even for the draws that round to 1 in float.
  bool below = true;
  Rng top(1);
  for (int i = 0; i < 200000; i++)
    below = below && fx::rangef(top, 0.0f, 3.0f) < 3.0f;
  check(below, "rangef: below its high bound");
}

// Pixels lit (not black) in a canvas.
int lit(const Canvas &canvas) {
  int count = 0;
  for (size_t i = 0; i < size_t(canvas.width()) * canvas.height(); i++) {
    const uint8_t *p = canvas.data() + i * 3;
    count += (p[0] | p[1] | p[2]) != 0;
  }
  return count;
}

std::string pixels(const Canvas &canvas) {
  return std::string(reinterpret_cast<const char *>(canvas.data()), size_t(canvas.width()) * canvas.height() * 3);
}

// CENTER and RIGHT shift the text by half its width and by its width; each returns the width.
void test_alignment() {
  const char *text = "Zillo 21";
  const int width = text_width(HUD_5, text);
  Canvas left(80, 8), center(80, 8), right(80, 8);
  const int a = left.text(10, 1, HUD_5, text, Rgb(255, 255, 255));
  const int b = center.text(10 + width / 2, 1, HUD_5, text, Rgb(255, 255, 255), 1, Align::CENTER);
  const int c = right.text(10 + width, 1, HUD_5, text, Rgb(255, 255, 255), 1, Align::RIGHT);
  check(a == width && b == width && c == width, "align: each returns the width");
  check(lit(left) > 0 && pixels(left) == pixels(center) && pixels(left) == pixels(right),
        "align: the same pixels, moved by half the width and by the width");
  Canvas big(80, 16);
  check(big.text(0, 0, HUD_5, text, Rgb(9, 9, 9), 2) == text_width(HUD_5, text, 2) &&
            text_width(HUD_5, text, 2) == 2 * width,
        "align: a scale doubles the width");
}

// Text and shapes cut at the edges: what falls inside is what a larger canvas would show there.
void test_clipping() {
  const char *text = "AB8";
  Canvas cut(12, 7), whole(16, 7);
  cut.text(-4, 1, HUD_5, text, Rgb(200, 100, 50));
  whole.text(0, 1, HUD_5, text, Rgb(200, 100, 50));
  bool same_columns = true;
  for (int y = 0; y < 7; y++)
    for (int x = 0; x < 12; x++)
      same_columns = same_columns && cut.get(x, y) == whole.get(x + 4, y);
  check(lit(cut) > 0 && same_columns, "clip: a text cut on the left");
  Canvas below(12, 3);
  below.text(0, 0, HUD_5, text, Rgb(255, 0, 0));  // the glyphs start below y: 3 rows show part of them
  check(lit(below) > 0 && lit(below) < lit(whole), "clip: a text cut at the bottom");

  Canvas c(10, 6);
  c.fill_rect(-5, -5, 8, 7, Rgb(1, 2, 3));
  check(lit(c) == 3 * 2 && c.get(2, 1) == Rgb(1, 2, 3) && c.get(3, 0) == Rgb(), "clip: a rectangle over the corner");
  c.clear();
  c.fill_rect(10, 0, 5, 5, Rgb(255, 255, 255));
  c.fill_rect(0, -9, 5, 5, Rgb(255, 255, 255));
  c.set(-1, 0, Rgb(255, 255, 255));
  c.set(0, 6, Rgb(255, 255, 255));
  check(lit(c) == 0, "clip: outside, nothing drawn");
  c.line(-20, 3, 30, 3, Rgb(0, 255, 0));
  check(lit(c) == 10, "clip: a line across, its 10 pixels inside");
  c.clear();
  c.fill_circle(0, 0, 3, Rgb(0, 0, 255));
  check(lit(c) > 0 && c.get(0, 0) == Rgb(0, 0, 255) && c.get(5, 5) == Rgb(), "clip: a disc on the corner");
  c.clear(Rgb(7, 8, 9));
  check(c.get(9, 5) == Rgb(7, 8, 9) && c.get(0, 0) == Rgb(7, 8, 9), "clear: a colour everywhere");

  // A canvas copied into another (Canvas::blit): in place, and cut off at the edges
  Canvas small(3, 2);
  small.clear(Rgb(10, 20, 30));
  small.set(2, 1, Rgb(40, 50, 60));
  Canvas big(6, 4);
  big.blit(small, 2, 1);
  check(lit(big) == 6 && big.get(2, 1) == Rgb(10, 20, 30) && big.get(4, 2) == Rgb(40, 50, 60) && big.get(1, 1) == Rgb(),
        "blit: in place");
  big.clear();
  big.blit(small, -2, 3);
  check(lit(big) == 1 && big.get(0, 3) == Rgb(10, 20, 30), "blit: cut off at the left and the bottom");
  big.clear();
  big.blit(small, 6, 0);
  check(lit(big) == 0, "blit: outside, nothing copied");
}

void test_colors() {
  check(hsv(0, 255, 255) == Rgb(255, 0, 0), "hsv: red");
  check(hsv(123, 0, 77) == Rgb(77, 77, 77), "hsv: no saturation, grey");
  check(hsv(200, 255, 0) == Rgb(0, 0, 0), "hsv: no value, black");
  const Rgb green = hsv(85, 255, 255), blue = hsv(171, 255, 255);
  check(green.g == 255 && green.r < 8 && green.b == 0, "hsv: a third of the way, green");
  check(blue.b == 255 && blue.g < 8 && blue.r == 0, "hsv: two thirds, blue");
  check(scale(Rgb(200, 100, 255), 255) == Rgb(200, 100, 255) && scale(Rgb(200, 100, 255), 0) == Rgb() &&
            scale(Rgb(200, 100, 255), 128) == Rgb(100, 50, 128),
        "scale: whole, none, half");
  const Rgb a(0, 100, 255), b(255, 200, 0);
  check(mix(a, b, 0) == a && mix(a, b, 255) == b && mix(a, b, 128) == Rgb(128, 150, 127), "mix: ends and middle");
}

// The interpolated sine: its quarters, its wrapping, close to std::sin, and a long time phase stays exact.
void test_sin_phase() {
  const uint32_t period = 9425;
  // fx::min / fx::max: integers of two types (uint32_t is unsigned long on the ESP32)
  static_assert(fx::min(uint32_t(9000), 7000u) == 7000u && fx::max(uint32_t(3), 1u) == 3u, "fx::min, fx::max");
  static_assert(fx::min(uint64_t(1) << 40, 7000u) == 7000u && fx::max(-3, int64_t(-5)) == -3, "fx::min, fx::max");
  static_assert(std::is_same_v<decltype(fx::min(uint8_t(1), uint64_t(2))), uint64_t>, "fx::min: the wider type");
  check(fx::min(5ul, 6u) == 5u && fx::max(5ul, 6u) == 6u, "fx::min, fx::max: unsigned long");
  check(fx::sin_phase(0, period) == 0.0f && fx::cos_phase(0, period) == 1.0f, "sin_phase: at 0");
  check(std::fabs(fx::sin_phase(period / 4, period) - 1.0f) < 1e-3f &&
            std::fabs(fx::sin_phase(3 * period / 4, period) + 1.0f) < 1e-3f,
        "sin_phase: a quarter and three quarters");
  check(fx::sin_phase(period + 1234, period) == fx::sin_phase(1234, period), "sin_phase: modulo the period");
  float worst = 0;
  for (uint32_t phase = 0; phase < period; phase += 7) {
    const double angle = 2 * 3.14159265358979 * phase / period;
    worst = std::fmax(worst, std::fabs(fx::sin_phase(phase, period) - float(std::sin(angle))));
    worst = std::fmax(worst, std::fabs(fx::cos_phase(phase, period) - float(std::cos(angle))));
  }
  check(worst < 1e-4f, "sin_phase: within 1e-4 of std::sin, " + std::to_string(worst));
  const uint32_t late = 4000000000u - 4000000000u % period;  // 46 days of milliseconds, a whole number of periods
  check(fx::sin_phase(late + 2000, period) == fx::sin_phase(2000, period), "sin_phase: exact after 46 days");
}

void test_gradient() {
  const std::vector<uint8_t> one = fx::gradient({{0.0f, 10, 20, 30}}, 4);
  check(one.size() == 12 && one[9] == 10 && one[10] == 20 && one[11] == 30, "gradient: one stop, its colour");
  const std::vector<uint8_t> none = fx::gradient({}, 3);
  check(none.size() == 9 && none[0] == 0 && none[8] == 0, "gradient: no stop, black");
  const std::vector<uint8_t> two = fx::gradient({{0.0f, 0, 0, 0}, {1.0f, 200, 100, 50}}, 3);
  check(two[0] == 0 && two[6] == 200 && two[7] == 100 && two[8] == 50, "gradient: its two ends");
}

// draw_glyph: unclipped, the pixels Canvas::text draws (a scale too); clipped, only the rows of its window.
void test_draw_glyph() {
  for (int scale = 1; scale <= 2; scale++) {
    Canvas by_text(20, 20), by_glyph(20, 20);
    by_text.text(3, 2, HUD_5, "8", Rgb(255, 0, 0), scale);
    draw_glyph(by_glyph, HUD_5, '8', 3, 2, Rgb(255, 0, 0), scale, -1000, 1000);
    check(std::memcmp(by_text.data(), by_glyph.data(), 20 * 20 * 3) == 0,
          "draw_glyph: the pixels of Canvas::text, scale " + std::to_string(scale));
  }
  Canvas whole(20, 20), clipped(20, 20);
  draw_glyph(whole, HUD_5, '8', 3, 2, Rgb(0, 255, 0), 1, -1000, 1000);
  draw_glyph(clipped, HUD_5, '8', 3, 2, Rgb(0, 255, 0), 1, 4, 6);
  bool rows_ok = true;
  for (int y = 0; y < 20; y++)
    for (int x = 0; x < 20; x++)
      rows_ok = rows_ok && clipped.get(x, y) == (y >= 4 && y < 6 ? whole.get(x, y) : Rgb());
  check(rows_ok, "draw_glyph: only the rows of its window");
}

}  // namespace

// fx::Fb: what falls outside is not drawn, a coordinate that is not a number nor finite included (an effect's
// division by zero); -0.5 is outside, as in the lab.
void test_fx_bounds() {
  zilloscope::Canvas canvas(35, 25);
  zilloscope::fx::Fb fb(canvas);
  const float bad[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                       -std::numeric_limits<float>::infinity()};
  for (float v : bad) {
    fb.set(v, 3, 255, 0, 0);
    fb.set(3, v, 255, 0, 0);
    fb.add(v, v, 255, 0, 0);
    fb.max(v, 3, 255, 0, 0);
  }
  fb.set(-0.5f, 0, 255, 0, 0);
  fb.set(35, 0, 255, 0, 0);
  bool dark = true;
  for (int i = 0; i < 35 * 25 * 3; i++)
    dark = dark && canvas.data()[i] == 0;
  check(dark, "fx bounds: nothing drawn for NaN, infinities, -0.5 and the width");
  fb.set(34.9f, 24.9f, 255, 0, 0);
  check(canvas.data()[(24 * 35 + 34) * 3] == 255, "fx bounds: the last pixel, truncated");
}

// The integer angles (angle.h): the same on every platform, so plain values.
void test_angles() {
  check(sin_q14(30) == 8192 && cos_q14(60) == 8192 && sin_q14(-90) == -16384 && sin_q14(450) == 16384,
        "angle: the sine table");
  check(sin_q14_fine(30 * 16) == 8192 && sin_q14_fine(30 * 16 + 8) == (8192 + 8438 + 1) / 2,
        "angle: between the table's degrees");
  check(bearing_deg(0, 5) == 0 && bearing_deg(5, 0) == 90 && bearing_deg(0, -5) == 180 && bearing_deg(-5, 0) == 270,
        "angle: the four axes");
  check(bearing_deg(3, 3) == 45 && bearing_deg(3, -3) == 135 && bearing_deg(-3, -3) == 225 &&
            bearing_deg(-3, 3) == 315 && bearing_deg(0, 0) == 0,
        "angle: the diagonals, the null vector");
  // The floor: 1732 / 1000 is just under tan 60, so 59.999 degrees past south is 239.
  check(bearing_deg(1000, 1732) == 30 && bearing_deg(-1732, -1000) == 239, "angle: 30 degrees, and the floor");
}

// A text longer than its column (scroll.h): held, then scrolled in a loop. Drawn as the projects' views drew it before
// it moved to the kit (Megazillo's media view: the text whole, a second copy, then what spills out of the column
// cleared), at every step of a whole cycle, for a few texts, fonts and columns.
void test_scrolled_text() {
  const Scroll scroll{30, 1500, 20};
  const int width = 60;
  check(scroll_shift(100, 0, scroll) == 0 && scroll_shift(100, 1499, scroll) == 0 &&
            scroll_shift(100, 1500, scroll) == 0 && scroll_shift(100, 2500, scroll) == 30,
        "scroll: held at its start, then 30 pixels a second");
  // The cycle: the hold, then the text and its gap travelled (120 px at 30 px/s: 4 s)
  check(scroll_shift(100, 5499, scroll) == 119 && scroll_shift(100, 5500, scroll) == 0 &&
            scroll_shift(100, 7000, scroll) == 0,
        "scroll: the cycle starts again: " + std::to_string(scroll_shift(100, 5499, scroll)));
  const char *texts[] = {"AB", "AIR FRANCE KLM", "THE LONGEST AIRLINE NAME OF THE WORLD", "WIZZ AIR MALTA"};
  const Font *fonts[] = {&fonts::PIXELMIX_8, &fonts::PRESS_START_8};
  const Scroll scrolls[] = {{30, 1500, 20}, {20, 1500, 12}};
  ScrolledText scrolled;
  int frames = 0, different = 0;
  for (const char *text : texts)
    for (const Font *font : fonts)
      for (const Scroll &s : scrolls)
        for (int column : {width, 35, 20}) {
          const int text_w = text_width(*font, text);
          const int travel = text_w + s.gap;
          const uint64_t cycle = s.hold_ms + uint64_t(travel) * 1000 / uint64_t(s.pixels_per_second);
          for (uint64_t since = 0; since < cycle + 200; since += 33) {
            Canvas expected(96, 24), got(96, 24);
            const int x = 10, y = 7;
            // Before: whole, then the spill cleared
            const int shift = text_w <= column ? 0 : scroll_shift(text_w, since, s);
            expected.text(x - shift, y, *font, text, Rgb(255, 176, 0));
            if (text_w > column && travel - shift < column)
              expected.text(x - shift + travel, y, *font, text, Rgb(255, 176, 0));
            expected.fill_rect(0, 0, x, 24, Rgb());
            expected.fill_rect(x + column, 0, 96 - x - column, 24, Rgb());
            scrolled.draw(got, x, y, column, 10, *font, text, Rgb(255, 176, 0), Rgb(), since, s);
            frames++;
            if (std::memcmp(expected.data(), got.data(), size_t(96) * 24 * 3) != 0)
              different++;
          }
        }
  check(different == 0, "scroll: the same pixels as before, " + std::to_string(different) + " of " +
                            std::to_string(frames) + " frames different");
  // Columns of other sizes in turn (a view's lines), the strip kept: the same pixels
  Canvas wide(96, 24), narrow(96, 24);
  scrolled.draw(wide, 10, 7, 60, 10, fonts::PIXELMIX_8, "THE LONGEST AIRLINE NAME", Rgb(255, 255, 255), Rgb(), 3000,
                scroll);
  scrolled.draw(narrow, 10, 7, 20, 8, fonts::PIXELMIX_8, "THE LONGEST AIRLINE NAME", Rgb(255, 255, 255), Rgb(), 3000,
                scroll);
  bool cut = true;
  for (int y = 0; y < 24; y++)
    for (int x = 0; x < 96; x++)
      cut = cut && (narrow.get(x, y) == ((x >= 10 && x < 30 && y >= 7 && y < 15) ? wide.get(x, y) : Rgb()));
  check(cut, "scroll: a narrower column after a wider one, its part of the strip only");
  // On a background of its own: the column's strip only, nothing outside it
  Canvas canvas(96, 24);
  canvas.clear(Rgb(0, 0, 255));
  scrolled.draw(canvas, 10, 7, 20, 9, fonts::PIXELMIX_8, "A LONG TEXT", Rgb(255, 255, 255), Rgb(20, 20, 20), 0, scroll);
  check(canvas.get(9, 7) == Rgb(0, 0, 255) && canvas.get(30, 7) == Rgb(0, 0, 255) &&
            canvas.get(10, 16) == Rgb(0, 0, 255) && canvas.get(29, 15) == Rgb(20, 20, 20),
        "scroll: its strip on its background, in its column only");
}

// The effects' time and colour helpers of the kit (fx.h), at their bounds.
void test_fx_helpers() {
  check(fx::turn(0, 1000) == 0 && fx::turn(999, 1000) == 255 && fx::turn(1000, 1000) == 0 && fx::turn(250, 1000) == 64,
        "fx: turn, a quarter turn and the period's ends");
  check(fx::turn(uint64_t(1) << 40, 3000) == int(((uint64_t(1) << 40) % 3000) * 256 / 3000), "fx: turn for days");
  check(fx::wrapf(-1.0f, 10.0f) == 9.0f && fx::wrapf(10.0f, 10.0f) == 0.0f && fx::wrapf(3.5f, 10.0f) == 3.5f,
        "fx: wrapf below, at and within the loop");
  check(fx::units(0.0f) == 0 && fx::units(3.14159265f) == 128, "fx: units, half a turn");
  const fx::Pace normal(Params{}), slow(Params{{"speed", "0.25"}}), none(Params{{"speed", "0"}}),
      weather(Params{}, "speed", 2.0f), fast(Params{{"speed", "4"}});
  const uint64_t days35 = uint64_t(35) * 24 * 3600 * 1000;
  check(normal.at(1234) == 1234 && slow.at(1000) == 250 && none.thousandths() == 1 && none.at(5000) == 5 &&
            weather.at(33) == 66 && fast.at(days35) == days35 * 4,
        "fx: Pace, the speed option in thousandths (at least 1), the time at that speed for weeks");
  check(fx::channel(-3.0f) == 0 && fx::channel(254.5f) == 255 && fx::channel(300.0f) == 255 && fx::channel(12.4f) == 12,
        "fx: channel, rounded once and bounded");
}

// A drawing in letters (drawing.h): its size read from its rows, the colours of its letters, a variant of them, and what
// DRAWING_CHECK asks at build time, from any namespace.
constexpr const char *const kBoat[] = {
    ".S.",
    "SSS",
    "HHH",
};
constexpr Ink kBoatInks[] = {{'S', Rgb(250, 250, 250)}, {'H', Rgb(120, 60, 20)}};
DRAWING_CHECK(kBoat, kBoatInks);
namespace elsewhere {
DRAWING_CHECK(kBoat, kBoatInks);
}  // namespace elsewhere
constexpr const char *const kUneven[] = {"SS", "S"};
constexpr Ink kHullOnly[] = {{'H', Rgb(1, 2, 3)}};
static_assert(!rows_even(kUneven), "drawing: rows of different lengths are refused");
static_assert(!rows_inked(kBoat, kHullOnly), "drawing: a letter without a colour is refused");
static_assert(rows_inked(kUneven, kBoatInks) && row_length("") == 0 && row_length(kBoat[0]) == 3,
              "drawing: the letters of a table, the length of a row");

void test_drawing() {
  constexpr Drawing boat = drawing(kBoat);
  static_assert(boat.w == 3 && boat.h == 3, "drawing: its size is that of its rows");
  constexpr Inks inks = make_inks(kBoatInks);
  constexpr Ink kRedSail[] = {{'S', Rgb(200, 0, 0)}};
  constexpr Inks red = change_inks(inks, kRedSail);
  check(boat.rows == kBoat && boat.rows[0][1] == 'S' && boat.rows[0][0] == '.', "drawing: its rows, as written");
  check(inks.of[uint8_t('S')] == Rgb(250, 250, 250) && inks.of[uint8_t('H')] == Rgb(120, 60, 20) &&
            inks.of[uint8_t('.')] == Rgb() && inks.of[uint8_t('Z')] == Rgb(),
        "drawing: each letter its colour, black for the others");
  check(red.of[uint8_t('S')] == Rgb(200, 0, 0) && red.of[uint8_t('H')] == inks.of[uint8_t('H')] &&
            inks.of[uint8_t('S')] == Rgb(250, 250, 250),
        "drawing: a variant changes its letters only, and leaves the first table as it was");
}

int main() {
  test_drawing();
  test_fx_helpers();
  test_scrolled_text();
  test_angles();
  test_text();
  test_fx_bounds();
  test_font_without_question_mark();
  test_rng();
  test_alignment();
  test_clipping();
  test_colors();
  test_sin_phase();
  test_gradient();
  test_draw_glyph();
  std::printf("gfx: %d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
