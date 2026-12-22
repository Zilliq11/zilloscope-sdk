#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "life.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../zilloscope_fx/cycles.h"
#include "../zilloscope_fx/life_patterns.h"

namespace zillominee {

using namespace zilloscope;
using namespace fx::life_patterns;
using fx::Life;
using fx::rng_of;

namespace {

constexpr int kWidth = 35, kHeight = 25;
constexpr int kStepsPerFrame = 2;      // steps of the scene in a display step of 33 ms, at speed 1
constexpr int kChapter = 910;          // steps of a chapter: 15 s
constexpr int kBirth = 18;             // the seeds are seen for a moment before they live
constexpr int kGeneration = 4;         // steps between two generations: 15 a second
constexpr int kMandalaGeneration = 5;  // 12 a second
constexpr int kSweep = kChapter - 55;  // the ring of light clears the board

// mandala: a square board, so that Life keeps the mirrors of its diagonals; the display shows its middle rows.
constexpr int kSquare = 35, kTop = (kSquare - kHeight) / 2, kCenter = kSquare / 2;

// machines: the board goes on beyond the display, and what leaves is cleared out of sight on a band along its edges.
constexpr int kMargin = 14, kBand = 4;
constexpr int kBoardWidth = kWidth + 2 * kMargin, kBoardHeight = kHeight + 2 * kMargin;
constexpr int kLanes = 3;      // of the ships, far enough from each other never to touch
constexpr int kRewrite = 430;  // ZILLO is written a second time
constexpr int kReading = 50;   // and read for a moment, each time

constexpr int kTribes = 3;
constexpr Rgb kRed(255, 30, 90), kBlue(0, 190, 255), kOrange(255, 165, 0), kViolet(140, 60, 255), kGreen(30, 230, 110);
constexpr Rgb kPeoples[3][kTribes] = {{kRed, kBlue, kOrange}, {kViolet, kGreen, kOrange}, {kRed, kBlue, kGreen}};

constexpr int kLiving = 102;  // from this light on, a cell is alive

inline void paint(uint8_t *out, const Rgb &c, int level, int white) {
  out[0] = uint8_t(std::min(255, (c.r * level + (255 - c.r) * white) >> 10));
  out[1] = uint8_t(std::min(255, (c.g * level + (255 - c.g) * white) >> 10));
  out[2] = uint8_t(std::min(255, (c.b * level + (255 - c.b) * white) >> 10));
}

}  // namespace

LifeEffect::LifeEffect(const Params &params) : pace_(params) {
  const std::string style = param_text(params, "style", "colonies");
  style_ = style == "machines" ? Style::MACHINES : style == "mandala" ? Style::MANDALA : Style::COLONIES;
  for (int i = 0; i < 256; i++) {
    const float v = float(i) / 255;
    bright_[i] = uint16_t(i >= kLiving ? 1024 : v * 717);
    white_[i] = uint16_t(v > 0.66f ? (v - 0.66f) * 1024 : 0);  // a birth is a large LED here: far from all white
    land_wear_[i] = uint8_t(float(i) * 0.9606f);
    land_fade_[i] = uint8_t(float(i) * 0.9f);
  }
  if (style_ == Style::MANDALA) {
    distance_.resize(size_t(kWidth * kHeight));
    for (int y = 0; y < kHeight; y++)
      for (int x = 0; x < kWidth; x++) {
        const int dx = x - kWidth / 2, dy = y - kHeight / 2;
        distance_[size_t(y * kWidth + x)] = uint8_t(std::sqrt(float(dx * dx + dy * dy)) * 4);
      }
  }
}

void LifeEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  begun_ = false;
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

// Six soups on two rows, each colony having two of them.
void LifeEffect::begin_colonies_() {
  life_.reset(kWidth, kHeight, true, true);
  light_.reset(kWidth, kHeight, 0.86f, 0);
  land_.assign(size_t(kWidth * kHeight), 0);
  Rng rng = rng_of(seed_, chapter_);
  for (int b = 0; b < 6; b++) {
    const int x = (b % 3 * 2 + 1) * kWidth / 6 + rng.range(-2, 2);
    const int y = (b / 3 * 2 + 1) * kHeight / 4 + rng.range(-1, 1);
    life_.soup(rng, x - 3, y - 3, 7, 7, 42, (b + b / 3) % kTribes);
  }
}

// A cell and its seven reflections, (x, y) from the middle of the board.
void LifeEffect::mirror_(int x, int y) {
  for (int sx : {1, -1})
    for (int sy : {1, -1}) {
      life_.put(kCenter + x * sx, kCenter + y * sy);
      life_.put(kCenter + y * sx, kCenter + x * sy);
    }
}

void LifeEffect::begin_mandala_() {
  life_.reset(kSquare, kSquare, true, false);
  light_.reset(kSquare, kSquare, 0.9f, 0);
  Rng rng = rng_of(seed_, chapter_);
  hue_ = int(rng.next() >> 24);
  for (int j = 0; j < 6; j++)
    for (int i = 0; i <= j; i++)
      if (rng.below(100) < 45)
        mirror_(i, j);
}

void LifeEffect::begin_machines_() {
  life_.reset(kBoardWidth, kBoardHeight, false, false);
  light_.reset(kBoardWidth, kBoardHeight, 0.88f, 0);
  const uint32_t scene = scene_();
  palette_ = fx::life_palette(int(scene));
  if (scene == 0) {
    life_.stamp(pattern(kGun), kMargin, kMargin + 1);  // 36 cells wide: only its two end blocks are cut
  } else if (scene == 1) {
    spell_();
  } else if (scene == 2) {
    for (int lane = 0; lane < kLanes; lane++)
      sail_(lane, 5 + lane * 9, uint32_t(lane), 9);
  } else {
    life_.stamp(pattern(kPulsar), kMargin + 11, kMargin + 6);
  }
}

void LifeEffect::spell_() { life_.stamp(pattern(kZillo), kMargin + 4, kMargin + 9); }

// One of the three ships on a lane, drawn from (a, b): to the right on the middle lane, to the left on the others.
void LifeEffect::sail_(int lane, int x, uint32_t a, uint32_t b) {
  Rng rng = rng_of(seed_, chapter_, a, b);
  const uint32_t ship = rng.below(3);
  life_.stamp(ship == 0 ? pattern(kLightShip) : ship == 1 ? pattern(kMiddleShip) : pattern(kHeavyShip), kMargin + x,
              kMargin + 1 + lane * 8, lane % 2 == 1);
}

// Now and then a small seed or a glider of any colony, in the emptiest of a few places: so small a board falls asleep
// quickly.
void LifeEffect::visit_colonies_() {
  if (step_ < 90 || step_ > kSweep - 45 || step_ % 45)
    return;
  Rng rng = rng_of(seed_, chapter_, uint32_t(step_), 77);
  int least = 99, x = 0, y = 0;
  for (int t = 0; t < 8; t++) {
    const int left = int(rng.below(kWidth)), top = int(rng.below(kHeight));
    int count = 0;
    for (int j = kHeight - 2; j < kHeight + 6; j++)
      for (int i = kWidth - 2; i < kWidth + 6; i++)
        count += life_.alive((left + i) % kWidth, (top + j) % kHeight);
    if (count < least) {
      least = count;
      x = left;
      y = top;
    }
  }
  const bool glider = rng.below(3) == 2, flip_x = rng.below(2) == 1, flip_y = rng.below(2) == 1;
  life_.stamp(glider ? pattern(kGlider) : pattern(kRPentomino), x, y, flip_x, flip_y, int(rng.below(kTribes)));
}

// Every second a small seed on the eight sides at once, and without waiting when all is dead.
void LifeEffect::visit_mandala_() {
  if (step_ <= 90 || step_ >= kSweep - 60 || step_ % 15)
    return;
  if (step_ % 60 && !life_.empty(0, 0, kSquare, kSquare))
    return;
  Rng rng = rng_of(seed_, chapter_, uint32_t(step_), 5);
  const int x = int(rng.below(12)), y = int(rng.below(8));
  for (int j = 0; j < 3; j++)
    for (int i = 0; i < 3; i++)
      if (kRPentomino[j][i] == '#')
        mirror_(x + i, y + j);
}

void LifeEffect::visit_machines_() {
  const uint32_t scene = scene_();
  if (scene == 2 && step_ && step_ % 36 == 0 && step_ < kSweep - 60) {  // a ship, on each lane in turn
    const int lane = step_ / 36 % kLanes;
    const bool right = lane % 2 == 1;
    life_.clear(right ? 0 : kBoardWidth - 12, kMargin + lane * 8, 12, 7);
    sail_(lane, right ? -9 : kWidth + 2, uint32_t(step_), 8);
  } else if (scene == 3 && step_ > 330 && step_ < kSweep - 100 && step_ % 120 == 0) {
    Rng rng = rng_of(seed_, chapter_, uint32_t(step_), 6);
    const bool left = rng.below(2) == 1;
    life_.stamp(pattern(kGlider), kMargin + (left ? 30 : 2), kMargin - 5, left);
  }
}

// The next generation, when its time has come.
void LifeEffect::live_() {
  if (style_ != Style::MACHINES) {
    if (step_ >= kBirth && step_ % (style_ == Style::MANDALA ? kMandalaGeneration : kGeneration) == 0)
      life_.step();
    return;
  }
  const bool name = scene_() == 1;
  if (name && step_ == kRewrite) {
    life_.clear(0, 0, kBoardWidth, kBoardHeight);
    spell_();
  }
  if (step_ % kGeneration)
    return;
  if ((name && step_ >= kRewrite ? step_ - kRewrite : step_) >= (name ? kReading : kBirth))
    life_.step();
  life_.clear(0, 0, kBoardWidth, kBand);
  life_.clear(0, kBoardHeight - kBand, kBoardWidth, kBand);
  life_.clear(0, 0, kBand, kBoardHeight);
  life_.clear(kBoardWidth - kBand, 0, kBand, kBoardHeight);
}

// The land a colony lives on takes its colour, and loses it slowly once deserted.
void LifeEffect::tick_land_(bool fading) {
  const uint8_t *cells = life_.cells();
  const bool wear = step_ % 4 == 0;
  for (int i = 0; i < kWidth * kHeight; i++) {
    uint8_t &land = land_[size_t(i)];
    if (fading)
      land = land_fade_[land];
    else if (cells[i] & 1)
      land = uint8_t(std::min(255, land + 38));
    else if (wear)
      land = land_wear_[land];
  }
}

void LifeEffect::tick_() {
  step_++;
  live_();
  if (style_ == Style::MACHINES)
    visit_machines_();
  else if (style_ == Style::MANDALA)
    visit_mandala_();
  else
    visit_colonies_();
  const bool sweeping = step_ >= kSweep;
  const float radius = float(step_ - kSweep) * float(kWidth) * 0.62f / 38;
  if (sweeping)
    life_.clear(radius);
  light_.tick(life_, sweeping);
  if (sweeping)
    light_.ring(radius);
  if (style_ == Style::COLONIES)
    tick_land_(sweeping);
}

void LifeEffect::draw_colonies_(uint8_t *out) const {
  const uint8_t *cells = life_.cells(), *light = light_.light();
  const Rgb *colors = kPeoples[(chapter_ + seed_ % 3) % 3];
  for (int i = 0; i < kWidth * kHeight; i++, out += 3) {
    const int v = light[i], ground = land_[size_t(i)] * 133 >> 8;  // at most 13 % of the full level
    paint(out, colors[cells[i] >> 4], std::max<int>(bright_[v], ground), white_[v]);
  }
}

void LifeEffect::draw_mandala_(uint8_t *out) const {
  const uint8_t *light = light_.light() + kTop * kSquare;
  Rgb hues[84];  // by distance, to the corners, flowing outwards
  for (int d = 0; d < 84; d++)
    hues[d] = hsv(uint8_t(hue_ + (d * 500 - step_ * 190) * 256 / (190 * 500)), 235, 255);
  for (int i = 0; i < kWidth * kHeight; i++, out += 3)
    paint(out, hues[distance_[size_t(i)]], bright_[light[i]], white_[light[i]]);
}

void LifeEffect::draw_machines_(uint8_t *out) const {
  for (int y = 0; y < kHeight; y++) {
    const uint8_t *light = light_.light() + (y + kMargin) * kBoardWidth + kMargin;
    for (int x = 0; x < kWidth; x++, out += 3) {
      const uint8_t *c = palette_.data() + light[x] * 3;
      out[0] = c[0], out[1] = c[1], out[2] = c[2];
    }
  }
}

void LifeEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) * kStepsPerFrame / 33;
  const uint32_t chapter = uint32_t(step / kChapter);
  const int at = int(step % kChapter);
  if (!begun_ || chapter != chapter_ || at < step_)
    begin_(chapter);
  while (step_ < at)  // two steps, or the chapter so far for a mirror that joins
    tick_();
  if (style_ == Style::MACHINES)
    draw_machines_(canvas.data());
  else if (style_ == Style::MANDALA)
    draw_mandala_(canvas.data());
  else
    draw_colonies_(canvas.data());
}

void register_life(Registry &registry) { registry.effects().add<LifeEffect>("life"); }

}  // namespace zillominee
