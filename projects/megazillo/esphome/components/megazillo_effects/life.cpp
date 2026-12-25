#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "life.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/life_patterns.h"
#include "cycles.h"

namespace megazillo {

using namespace zilloscope;
using fx::Life;
using fx::load4;
using namespace fx::life_patterns;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr int kStepsPerFrame = 2;           // steps of the scene in a display step of 33 ms, at speed 1
constexpr int kChapter = 1365;              // steps of a chapter: 22.5 s
constexpr int kBirth = 18;                  // the seeds are seen for a moment before they live
constexpr int kGeneration = 3;              // steps between two generations: 20 a second
constexpr int kMandalaGeneration = 4;       // 15 a second
constexpr int kSweep = kChapter - 75;       // the ring of light clears the board

// machines: 2 x 2 pixels per cell; the board goes on beyond the display, where what leaves dies out of sight.
constexpr int kMargin = 16, kColumns = kWidth / 2, kRows = kHeight / 2;
constexpr int kBoardWidth = kColumns + 2 * kMargin, kBoardHeight = kRows + 2 * kMargin;

constexpr int kTribes = 5;
constexpr uint32_t kHalo = 61;  // of 256: what the halo adds to the level of the colonies
constexpr uint32_t kPair = 0x00FF00FF;  // two of four bytes, each with room for 16 bits
constexpr Rgb kColors[kTribes] = {Rgb(255, 30, 90), Rgb(0, 190, 255), Rgb(255, 165, 0), Rgb(140, 60, 255),
                                  Rgb(30, 230, 110)};

}  // namespace

LifeEffect::LifeEffect(const Params &params) : pace_(params) {
  const std::string style = param_text(params, "style", "colonies");
  style_ = style == "machines" ? Style::MACHINES : style == "mandala" ? Style::MANDALA : Style::COLONIES;
}

void LifeEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
  if (style_ == Style::MACHINES)
    return;
  if (style_ == Style::MANDALA) {
    for (int i = 0; i < 256; i++) {
      const float v = float(i) / 255;
      bright_[i] = uint16_t(512 * (i > 102 ? 1 : v * 0.75f) + 512 * std::min(1.0f, v * v * 1.5f + v * 0.25f));
      white_[i] = uint16_t(v > 0.68f ? (v - 0.68f) * 2458 : 0);
    }
    distance_.resize(size_t(kWidth * kHeight));
    for (int y = 0; y < kHeight; y++)
      for (int x = 0; x < kWidth; x++) {
        const float dx = float(x) - kWidth / 2 + 0.5f, dy = float(y) - kHeight / 2 + 0.5f;
        distance_[size_t(y * kWidth + x)] = uint8_t(std::sqrt(dx * dx + dy * dy));
      }
    return;
  }
  land_.assign(size_t(kWidth * kHeight), 0);
  for (int i = 0; i < 256; i++) {
    const float v = float(i) / 255;
    const bool living = i > 102;
    ByLight &light = by_light_[i];
    ByLand &land = by_land_[i];
    light.bright = uint16_t((living ? 512 : 0) + 512 * std::min(1.0f, v * v * 1.9f));
    light.dim = uint16_t(living ? 0 : 358 * v);
    light.white = uint16_t(v > 0.66f ? (v - 0.66f) * 1741 : 0);
    light.soil = living ? 0 : 0xFFFF;
    land.soil = uint16_t(v > 0.6f ? 51 : v > 0.3f ? 26 : 0);  // two flat tones: held for long, or lately lost
    land.tint = uint16_t(v * 67);
    land_wear_[i] = uint8_t(float(i) * 0.976f);
    land_fade_[i] = uint8_t(float(i) * 0.93f);
  }
  for (int i = 0; i < 256; i++)
    land_fade2_[i] = land_fade_[land_fade_[i]];
  for (int i = 0; i < 256; i++)
    land_level_[i] = uint8_t(by_land_[i].tint + std::max(by_light_[0].dim, by_land_[i].soil));
  // A cell without light draws its land and the halo: a level under 256, hence no white and no ceiling
  for (int t = 0; t < kTribes; t++) {
    tone_[t][0] = kColors[t].r, tone_[t][1] = kColors[t].g, tone_[t][2] = kColors[t].b;
    for (uint32_t level = 0; level < 256; level++)
      dark_[t * 256 + level] = (kColors[t].r * level >> 10) | (kColors[t].g * level >> 10) << 8 |
                               (kColors[t].b * level >> 10) << 16;
  }
}

void LifeEffect::begin_(uint32_t chapter) {
  chapter_ = chapter;
  begun_ = true;
  step_ = -1;
  if (style_ == Style::MACHINES)
    begin_machines_();
  else if (style_ == Style::MANDALA)
    begin_mandala_();
  else
    begin_colonies_();
}

// Ten soups on two rows, each colony having two of them.
void LifeEffect::begin_colonies_() {
  life_.reset(kWidth, kHeight, true, true);
  light_.reset(kWidth, kHeight, 0.9f);
  std::fill(land_.begin(), land_.end(), 0);
  land_fades_ = 0;
  Rng rng = rng_of(seed_, chapter_);
  const int first = int(rng.below(kTribes));
  for (int b = 0; b < 10; b++) {
    const int x = (b % 5 * 2 + 1) * kWidth / 10 + rng.range(-7, 7);
    const int y = (b / 5 * 2 + 1) * kHeight / 4 + rng.range(-5, 5);
    life_.soup(rng, x - 7, y - 6, 14, 12, 38, (first + b + (b >= 5 ? 2 : 0)) % kTribes);
  }
}

// A cell and its three reflections, (x, y) from the middle of the display.
void LifeEffect::mirror_(int x, int y) {
  constexpr int cx = kWidth / 2, cy = kHeight / 2;
  life_.put(cx + x, cy + y);
  life_.put(cx - 1 - x, cy + y);
  life_.put(cx + x, cy - 1 - y);
  life_.put(cx - 1 - x, cy - 1 - y);
}

// A square in the middle, with the mirrors of its diagonals too, and a smaller one on each side.
void LifeEffect::begin_mandala_() {
  life_.reset(kWidth, kHeight, true, false);
  light_.reset(kWidth, kHeight, 0.965f);
  Rng rng = rng_of(seed_, chapter_);
  for (int j = 0; j < 11; j++)
    for (int i = 0; i <= j; i++)
      if (rng.below(100) < 42) {
        mirror_(i, j);
        mirror_(j, i);
      }
  for (int j = 0; j < 9; j++)
    for (int i = -8; i <= 0; i++)
      if (rng.below(100) < 38) {
        mirror_(58 + i, j);
        mirror_(57 - i, j);
      }
  hue_ = int(rng.next() >> 24);
}

void LifeEffect::begin_machines_() {
  life_.reset(kBoardWidth, kBoardHeight, false, false);
  light_.reset(kBoardWidth, kBoardHeight, 0.95f);
  const uint32_t scene = scene_();
  palette_ = fx::life_palette(int(scene));
  const auto put = [this](const Life::Pattern &p, int x, int y, bool flip = false) {
    life_.stamp(p, x + kMargin, y + kMargin, flip);
  };
  if (scene == 0) {
    put(pattern(kGun), 3, 2);
    put(pattern(kGun), kColumns - 3 - 36, 2, true);
  } else if (scene == 1) {  // each point of the letters is 3 x 3 cells, four cells between two letters
    for (int j = 0; j < 7 * 3; j++)
      for (int i = 0; i < 27 * 3; i++) {
        const int column = i / 3, letter = (column >= 6) + (column >= 10) + (column >= 16) + (column >= 22);
        if (kZillo[j / 3][column] == '#')
          life_.put(kMargin + 5 + i + letter, kMargin + 5 + j);
      }
  } else if (scene == 3) {
    for (int x : {10, 41, 73})
      put(pattern(kPulsar), x, 9);
    for (int x : {27, 58})
      put(pattern(kPentadecathlon), x, 14);
  }
}

// Now and then a glider or a small seed of any colony, in an empty place: the board never falls asleep.
void LifeEffect::visit_colonies_() {
  if (step_ < 200 || step_ > kSweep - 90 || step_ % 50)
    return;
  Rng rng = rng_of(seed_, chapter_, uint32_t(step_), 77);
  const int x = int(rng.below(kWidth)), y = int(rng.below(kHeight));
  if (!life_.empty(x - 3, y - 3, 12, 12))
    return;
  const bool glider = rng.below(2) == 1, flip_x = rng.below(2) == 1, flip_y = rng.below(2) == 1;
  life_.stamp(glider ? pattern(kGlider) : pattern(kRPentomino), x, y, flip_x, flip_y, int(rng.below(kTribes)));
}

// Every second, a small seed in the four quarters at once, near the middle then anywhere.
void LifeEffect::visit_mandala_() {
  if (step_ <= 100 || step_ >= kSweep - 100 || step_ % 60)
    return;
  Rng rng = rng_of(seed_, chapter_, uint32_t(step_), 5);
  const int x = step_ % 120 ? int(rng.below(20)) : 14 + int(rng.below(kWidth / 2 - 22));
  const int y = int(rng.below(kHeight / 2 - 8));
  for (int j = 0; j < 3; j++)
    for (int i = 0; i < 3; i++)
      if (kRPentomino[j][i] == '#')
        mirror_(x + i, y + j);
}

void LifeEffect::visit_machines_() {
  const uint32_t scene = scene_();
  if (scene == 2 && step_ % 24 == 0 && step_ < kSweep - 60) {  // the ships come from both sides, each on a lane
    Rng rng = rng_of(seed_, chapter_, uint32_t(step_), 8);
    const int lane = int(rng.below(5)), ship = int(rng.below(4));
    const bool right = lane % 2 == 1;
    life_.stamp(ship < 2 ? pattern(kLightShip) : ship == 2 ? pattern(kMiddleShip) : pattern(kHeavyShip),
                kMargin + (right ? -10 : kColumns + 3), kMargin + 1 + lane * 6, right);
  } else if (scene == 3 && step_ > 500 && step_ < kSweep - 100 && step_ % 110 == 0) {
    Rng rng = rng_of(seed_, chapter_, uint32_t(step_), 6);
    const int x = int(rng.below(kColumns - 20));
    life_.stamp(pattern(kGlider), kMargin + x + 10, kMargin - 6, rng.below(2) == 1);
  }
}

// The land a colony lives on takes its colour, and loses it slowly once deserted.
void LifeEffect::tick_land_() {
  const uint8_t *cells = life_.cells();
  const bool wear = step_ % 4 == 0;
  uint8_t *land = land_.data();
  for (int i = 0; i < kWidth * kHeight; i += 4) {
    const bool living = load4(cells + i) & 0x01010101;
    if (!living && (!wear || !load4(land + i)))
      continue;
    for (int k = i; k < i + 4; k++) {
      if (living && (cells[k] & 1))
        land[k] = uint8_t(std::min(255, land[k] + 31));
      else if (wear)
        land[k] = land_wear_[land[k]];
    }
  }
}

// At the end of a scene the land goes out, whatever lives on it: the steps of a frame are counted, then done here at
// once, two by two with a table of two steps.
void LifeEffect::fade_land_() {
  while (land_fades_ > 0) {
    const uint8_t *faded = land_fades_ >= 2 ? land_fade2_ : land_fade_;
    land_fades_ -= land_fades_ >= 2 ? 2 : 1;
    uint8_t *land = land_.data();
    for (int i = 0; i < kWidth * kHeight; i += 4) {
      if (!load4(land + i))
        continue;
      for (int k = i; k < i + 4; k++)
        land[k] = faded[land[k]];
    }
  }
}

void LifeEffect::tick_() {
  step_++;
  const bool machines = style_ == Style::MACHINES;
  const int birth = machines && scene_() == 1 ? 60 : kBirth;  // the time to read ZILLO
  if (step_ >= birth && step_ % (style_ == Style::MANDALA ? kMandalaGeneration : kGeneration) == 0)
    life_.step();
  if (machines)
    visit_machines_();
  else if (style_ == Style::MANDALA)
    visit_mandala_();
  else
    visit_colonies_();
  const bool sweeping = step_ >= kSweep;
  const float radius = float(step_ - kSweep) * float(machines ? kColumns : kWidth) * 0.56f / 38;
  if (sweeping)
    life_.clear(radius);
  light_.tick(life_, sweeping);
  if (sweeping)
    light_.ring(radius);
  if (style_ == Style::COLONIES) {
    if (sweeping)
      land_fades_++;
    else
      tick_land_();
  }
}

// The drawing of the colonies is cut into short functions that are not inlined: each then keeps what it needs in the
// chip's registers, and what a group of cells does not need is not worked out for it. They take the cells four at a
// time, as words (little-endian: the first cell is the lowest byte).

// A cell: with light, the colour of its colony at the level that its light, its land and the halo give, and white on
// a flash; without light, its land and the halo, from the table.
inline __attribute__((always_inline)) void LifeEffect::draw_cell_(uint8_t *out, uint32_t tribe, uint32_t light,
                                                                 uint32_t land, uint32_t glow) const {
  if (!light) {
    const uint32_t c = dark_[tribe * 256 + land_level_[land] + glow];
    out[0] = uint8_t(c), out[1] = uint8_t(c >> 8), out[2] = uint8_t(c >> 16);
    return;
  }
  const ByLight &lit = by_light_[light];
  const ByLand &soil = by_land_[land];
  const int level = lit.bright + soil.tint + int(glow) + std::max<int>(lit.dim, soil.soil & lit.soil);
  const uint32_t *c = tone_[tribe];
  const int r = int(c[0]), g = int(c[1]), b = int(c[2]), white = lit.white;
  if (!white) {
    out[0] = uint8_t(std::min(255, r * level >> 10));
    out[1] = uint8_t(std::min(255, g * level >> 10));
    out[2] = uint8_t(std::min(255, b * level >> 10));
  } else {
    out[0] = uint8_t(std::min(255, (r * level + (255 - r) * white) >> 10));
    out[1] = uint8_t(std::min(255, (g * level + (255 - g) * white) >> 10));
    out[2] = uint8_t(std::min(255, (b * level + (255 - b) * white) >> 10));
  }
}

// Four cells of which one at least has light. What the halo adds is worked out for two cells at once.
__attribute__((noinline)) void LifeEffect::draw_lit_(uint8_t *out, uint32_t kinds, uint32_t lights, uint32_t lands,
                                                     uint32_t halos) const {
  const uint32_t even = (halos & kPair) * kHalo >> 8, odd = (halos >> 8 & kPair) * kHalo >> 8;
  draw_cell_(out, kinds >> 4 & 15, lights & 255, lands & 255, even & 255);
  draw_cell_(out + 3, kinds >> 12 & 15, lights >> 8 & 255, lands >> 8 & 255, odd & 255);
  draw_cell_(out + 6, kinds >> 20 & 15, lights >> 16 & 255, lands >> 16 & 255, even >> 16 & 255);
  draw_cell_(out + 9, kinds >> 28, lights >> 24, lands >> 24, odd >> 16 & 255);
}

// Four cells without light, most of those that are drawn: four colours from the table, written as three words.
__attribute__((noinline)) void LifeEffect::draw_dark_(uint8_t *out, uint32_t kinds, uint32_t lands,
                                                      uint32_t halos) const {
  const uint32_t even = (halos & kPair) * kHalo >> 8, odd = (halos >> 8 & kPair) * kHalo >> 8;
  const uint8_t *level = land_level_;
  const uint32_t *dark = dark_;
  const uint32_t c0 = dark[(kinds >> 4 & 15) * 256 + level[lands & 255] + (even & 255)];
  const uint32_t c1 = dark[(kinds >> 12 & 15) * 256 + level[lands >> 8 & 255] + (odd & 255)];
  const uint32_t c2 = dark[(kinds >> 20 & 15) * 256 + level[lands >> 16 & 255] + (even >> 16 & 255)];
  const uint32_t c3 = dark[(kinds >> 28) * 256 + level[lands >> 24] + (odd >> 16 & 255)];
  fx::store4(out, c0 | c1 << 24), fx::store4(out + 4, c1 >> 8 | c2 << 16), fx::store4(out + 8, c2 >> 16 | c3 << 8);
}

// A row, four cells at a time: some light, land and halo only, or nothing.
__attribute__((noinline)) void LifeEffect::draw_row_(uint8_t *out, const uint8_t *cells, const uint8_t *light,
                                                     const uint8_t *land, const uint8_t *halo) const {
  for (int x = 0; x < kWidth; x += 4, out += 12) {
    const uint32_t lights = load4(light + x), halos = load4(halo + x), lands = load4(land + x);
    if (lights)
      draw_lit_(out, load4(cells + x), lights, lands, halos);
    else if (halos | lands)
      draw_dark_(out, load4(cells + x), lands, halos);
    else
      fx::store4(out, 0), fx::store4(out + 4, 0), fx::store4(out + 8, 0);
  }
}

void LifeEffect::draw_colonies_(uint8_t *out) {
  const uint8_t *cells = life_.cells(), *light = light_.light(), *land = land_.data();
  light_.begin_halo();
  for (int y = 0; y < kHeight; y++, cells += kWidth, light += kWidth, land += kWidth, out += kWidth * 3)
    draw_row_(out, cells, light, land, light_.halo(y));
}

void LifeEffect::draw_mandala_(uint8_t *out) {
  const uint8_t *light = light_.light(), *distance = distance_.data();
  Rgb hues[128];  // by distance, flowing outwards
  for (int d = 0; d < 128; d++)
    hues[d] = hsv(uint8_t(hue_ + (d * 1100 - step_ * 150) * 256 / (150 * 1100)), 224, 255);
  light_.begin_halo();
  for (int y = 0; y < kHeight; y++, light += kWidth, distance += kWidth) {
    const uint8_t *halo = light_.halo(y);
    for (int x = 0; x < kWidth; x += 4) {
      if (!(load4(light + x) | load4(halo + x))) {
        fx::store4(out, 0), fx::store4(out + 4, 0), fx::store4(out + 8, 0);
        out += 12;
        continue;
      }
      for (int i = x; i < x + 4; i++, out += 3) {
        const Rgb &c = hues[distance[i]];
        const int level = bright_[light[i]] + (halo[i] * 144 >> 8), white = white_[light[i]];
        out[0] = uint8_t(std::min(255, (c.r * level + (255 - c.r) * white) >> 10));
        out[1] = uint8_t(std::min(255, (c.g * level + (255 - c.g) * white) >> 10));
        out[2] = uint8_t(std::min(255, (c.b * level + (255 - c.b) * white) >> 10));
      }
    }
  }
}

void LifeEffect::draw_machines_(uint8_t *out) {
  const uint8_t *colors = palette_.data();
  light_.begin_halo();
  constexpr int kLine = kWidth * 3;
  for (int y = 0; y < kRows; y++, out += 2 * kLine) {
    const uint8_t *light = light_.light() + (y + kMargin) * kBoardWidth + kMargin;
    const uint8_t *halo = light_.halo(y + kMargin) + kMargin;
    uint8_t *o = out;
    for (int x = 0; x < kColumns; x++, o += 6) {
      const uint8_t *a = colors + light[x] * 3, *b = colors + (halo[x] >> 1) * 3;
      for (int k = 0; k < 3; k++)
        o[k] = o[k + 3] = uint8_t(std::min(255, a[k] + (b[k] >> 2)));
    }
    std::memcpy(out + kLine, out, kLine);
  }
}

void LifeEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) * kStepsPerFrame / kStepMs;
  const uint32_t chapter = uint32_t(step / kChapter);
  const int at = int(step % kChapter);
  if (!begun_ || chapter != chapter_ || at < step_)
    begin_(chapter);
  while (step_ < at)  // two steps, or the chapter so far for a mirror that joins
    tick_();
  fade_land_();
  if (style_ == Style::MACHINES)
    draw_machines_(canvas.data());
  else if (style_ == Style::MANDALA)
    draw_mandala_(canvas.data());
  else
    draw_colonies_(canvas.data());
}

void register_life(Registry &registry) { registry.effects().add<LifeEffect>("life"); }

}  // namespace megazillo
