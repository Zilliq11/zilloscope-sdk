#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "storm_sea.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace storm {

using namespace zilloscope;

namespace {

constexpr Rgb kCloudEdge(150, 156, 190);
constexpr Rgb kCrest(214, 232, 246), kFoam(200, 220, 240), kGlint(130, 170, 210), kWaterLit(170, 180, 240);
constexpr Rgb kRock(58, 54, 70), kRockLit(200, 200, 250), kTowerRed(226, 60, 50), kTowerWhite(244, 240, 236);
constexpr Rgb kTowerLit(240, 240, 255);
constexpr Rgb kLight(255, 240, 190), kHalo(255, 236, 170), kLamp(255, 255, 240);
constexpr Rgb kBoatLit(220, 224, 255), kBoatLamp(255, 210, 110), kBow(240, 246, 255), kSpray(236, 244, 255);

constexpr Glare::Look kGlow{0.18f, 0.55f, 150, true, 0.45f, 1.2f, 110};

constexpr int kLantern = 13;    // its row
constexpr int kRockTop = 30, kTowerTop = 17, kTowerFoot = 39;

// The painting of a round, piece by piece.
constexpr int kRowsAPiece = 4;
constexpr int kCloudPieces = 10, kRockPieces = (kHeight - kRockTop + kRowsAPiece - 1) / kRowsAPiece;
constexpr int kTower = kCloudPieces + kRockPieces, kWater = kTower + 1, kPieces = kWater + 1;

constexpr int kTops = kWidth + 2;  // of a wave: its slope is measured over two columns

// The top of a wave at a column: two waves that cross. The farther, the lower and the tighter.
struct Swell {
  float middle, high, rate, phase, high2, rate2, phase2;
  Swell(int wave, int at) {
    const float k = float(wave), t = float(at), near = 1 + k * 0.55f;
    middle = 34 + k * 7.4f;
    high = 1.6f + k * 1.15f;
    rate = 2.7f / near;
    phase = t * (1.1f + k * 0.42f) + k * 70;
    high2 = 0.9f + k * 0.5f;
    rate2 = 6.1f / near;
    phase2 = k * 31 - t * (1.5f + k * 0.3f);
  }
  float at(float x) const { return middle + high * fx::wave(x * rate + phase) + high2 * fx::wave(x * rate2 + phase2); }
};

// The depth in the middle of a quarter of a pixel; the first one is half a pixel above the top.
constexpr float depth_of(int quarter) { return float(quarter) / 4 - 0.375f; }

}  // namespace

// ======================= painted once a round =======================

Sea::Sea()
    : clouds_(size_t(kSkyRows) * kThick * 3),
      island_(size_t(kIslandHigh) * kIslandWide * 3),
      water_(size_t(2) * kWaves),
      tops_(size_t(kWaves + 1) * kTops, int16_t((kHeight + 1) * 64)) {}

int Sea::pieces_() const { return kPieces; }

void Sea::begin_() { tower_ = round_.number & 1 ? 38 : 154; }

void Sea::paint_(int piece) {
  if (piece < kCloudPieces) {
    for (int y = piece * kRowsAPiece; y < std::min((piece + 1) * kRowsAPiece, kSkyRows); y++)
      paint_clouds_(y);
  } else if (piece < kTower) {
    if (piece == kCloudPieces)
      std::fill(island_.begin(), island_.end(), uint8_t(0));
    const int from = kRockTop + (piece - kCloudPieces) * kRowsAPiece;
    for (int y = from; y < std::min(from + kRowsAPiece, kHeight); y++)
      paint_rock_(y);
  } else if (piece == kTower) {
    paint_tower_();
  } else {
    mix_water_();
  }
}

// A row of the sky: its colour for each level of the clouds.
void Sea::paint_clouds_(int y) {
  const SeaMood &mood = kSeaMoods[round_.mood];
  const float down = std::min(1.0f, float(y) / 44);
  const Rgb sky = pen::mixed(mood.high, mood.low, down * std::sqrt(down)), thick = pen::scaled(mood.low, 0.5f);
  uint8_t *q = clouds_.data() + y * kThick * 3;
  for (int i = 0; i < kThick; i++, q += 3) {
    const float level = float(i) / (kThick - 1);
    const float solid = std::clamp((level - 0.36f) * 2.2f, 0.0f, 1.0f) * (1 - float(y) / 46);
    Pen::write(q, pen::mixed(sky, pen::mixed(thick, kCloudEdge, level * 0.45f), solid * 0.8f));
  }
}

void Sea::paint_rock_(int y) {
  const NoiseColumns edges(4), stones(3);
  uint8_t edge[kWidth], stone[kWidth];
  edges.row(edge, 19, float(y) / 4);
  stones.row(stone, 20, float(y) / 3);
  const int half = pen::ceil(13 + float(y - 34) * 1.15f);
  uint8_t *row = island_.data() + (y - kIslandTop) * kIslandWide * 3;
  for (int away = -std::min(half, kIslandLeft); away <= std::min(half, kIslandLeft); away++) {
    const int x = tower_ + away;
    if (x < 0 || x >= kWidth)
      continue;
    const float rough = 5 * (float(edge[x]) / 255 - 0.5f);
    if (float(y) < 36 + float(std::abs(away)) * 0.55f + rough)
      continue;
    const float light = 0.75f + 0.6f * float(stone[x]) / 255 - float(away) * 0.012f;
    Pen::write(row + (away + kIslandLeft) * 3, pen::scaled(kRock, light));
  }
}

// The tower and its lantern, over the rock.
void Sea::paint_tower_() {
  const auto rect = [&](int x, int y, int w, int h, Rgb c) {
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++)
        Pen::write(island_.data() + ((y + j - kIslandTop) * kIslandWide + kIslandLeft + x + i) * 3, c);
  };
  for (int y = kTowerTop; y < kTowerFoot; y++) {
    const int half = pen::floor(3 + float(y - kTowerTop) * 0.1f);
    const Rgb band = (y - kTowerTop) / 5 & 1 ? kTowerRed : kTowerWhite;
    for (int x = -half; x <= half; x++)
      rect(x, y, 1, 1, pen::scaled(band, 0.62f - float(x) * 0.085f));
  }
  rect(0, 34, 1, 4, Rgb(40, 26, 40));     // the door
  rect(0, 24, 1, 2, Rgb(255, 220, 130));  // a window
  rect(-4, 16, 9, 1, Rgb(40, 40, 56));    // the gallery
  rect(-2, 11, 5, 5, Rgb(90, 80, 60));    // the lantern
  rect(-1, 11, 3, 5, Rgb(255, 246, 200));
  rect(-3, 10, 7, 1, Rgb(150, 40, 40));   // its roof
  rect(-2, 9, 5, 1, Rgb(190, 50, 50));
  rect(0, 7, 1, 2, Rgb(60, 60, 80));
}

// The colours of the waves, darker with the depth, under a crest that is whiter as they come near.
void Sea::mix_water_() {
  constexpr float kNear[kWaves] = {0, 0.16f, 0.36f, 0.66f, 1};
  const SeaMood &mood = kSeaMoods[round_.mood];
  for (int wave = 0; wave < kWaves; wave++) {
    const Rgb color = pen::mixed(mood.sea, mood.low, 0.5f - float(wave) * 0.12f);
    Water &water = water_[size_t(wave)];
    for (int i = 0; i < kDeep; i++) {
      const float deep = depth_of(i);
      const Rgb plain = pen::scaled(color, std::max(0.0f, 1.12f - deep * 0.045f - float(wave) * 0.07f));
      const Rgb crest = pen::mixed(plain, kCrest, 0.32f + 0.4f * kNear[wave]);
      const bool top = deep < 1.2f;
      water.of[PLAIN][i] = top ? crest : plain;
      water.of[GLINT][i] = top ? crest : pen::mixed(plain, kGlint, 0.22f);
      water.of[FOAM][i] = top ? crest : pen::mixed(plain, kFoam, 0.4f);
    }
  }
}

// ======================= at each step =======================

void Sea::draw(Pen &pen, int at) {
  const Flash flash(lightning_, at);
  const bool lit = flash.light > 0;
  if (lit)
    light_water_(flash);
  raise_waves_(at);
  draw_clouds_(pen, at, flash);
  if (flash.bolt())
    draw_bolt(pen, flash, 36, nullptr);
  const float turn = float(at) * 2.1f, side = fx::wave(turn), toward_us = fx::wave(turn + 64);
  draw_beam_(pen, side > 0 ? 1 : -1, std::fabs(side));

  draw_wave_(pen, 0, at, lit);
  draw_wave_(pen, 1, at, lit);
  draw_boat_(pen, at, flash);
  draw_wave_(pen, 2, at, lit);
  draw_island_(pen, flash);
  draw_lantern_(pen, std::max(0.0f, toward_us));
  draw_wave_(pen, 3, at, lit);
  draw_spray_(pen, at);
  draw_wave_(pen, 4, at, lit);
  draw_rain(pen, at, 3.4f, 0.3f + 0.4f * flash.light);
}

// Two noises that drift, one faster than the other; a flash lights them in the same pass.
void Sea::draw_clouds_(Pen &pen, int at, const Flash &flash) const {
  const NoiseColumns large(21, float(at) * 0.012f), small(8, float(at) * 0.02f);
  const float drift = float(round_.number * 5 % 64);  // other clouds each round
  uint8_t one[kWidth], two[kWidth];
  const auto thickness = [&](int x) { return (one[x] * 166 + two[x] * 90) >> 9; };  // 0.65 and 0.35, in 128ths
  const auto rows = [&](const auto &draw) {
    for (int y = 0; y < kSkyRows; y++) {
      large.row(one, 15, float(y) / 7 + drift);
      small.row(two, 16, float(y) / 4);
      draw(y, clouds_.data() + y * kThick * 3, pen.row(y));
    }
  };
  if (!(flash.light > 0)) {
    rows([&](int, const uint8_t *colors, uint8_t *q) {
      for (int x = 0; x < kWidth; x++, q += 3) {
        const uint8_t *color = colors + thickness(x) * 3;
        q[0] = color[0];
        q[1] = color[1];
        q[2] = color[2];
      }
    });
    return;
  }
  const Glare glare(flash, kGlow, float(flash.strike.id % 50));
  uint8_t light[kWidth];
  rows([&](int y, const uint8_t *colors, uint8_t *q) {
    glare.row(light, y);
    for (int x = 0; x < kWidth; x++, q += 3) {
      const uint8_t *color = colors + thickness(x) * 3;
      const int k = light[x];
      q[0] = uint8_t(std::min(255, color[0] + (Glare::kColor.r * k >> 8)));
      q[1] = uint8_t(std::min(255, color[1] + (Glare::kColor.g * k >> 8)));
      q[2] = uint8_t(std::min(255, color[2] + (Glare::kColor.b * k >> 8)));
    }
  });
}

// Column by column away from the lantern: wider and paler, the most at its middle. strength: 1 when it is square to us.
void Sea::draw_beam_(Pen &pen, int toward, float strength) const {
  if (strength <= 0.03f)
    return;
  const float longest = 200 * strength, slope = 1 / longest, widens = 0.1f + 0.05f * (1 - strength);
  const float bright = 0.62f * (0.4f + 0.6f * strength) * 256;
  for (int i = 2; float(i) < longest; i++) {
    const int x = tower_ + toward * i;
    if (x < 0 || x >= kWidth)
      return;
    const float half = 1.2f + float(i) * widens, middle = kLantern + float(i) * 0.03f;
    const float light = bright * (1 - float(i) * slope);
    const int most = int(light * 65536), fall = int(light * 256 / half);  // 65536ths; for a 256th of a row
    const int top = std::max(0, pen::ceil(middle - half)), bottom = std::min(kSkyRows - 1, pen::floor(middle + half));
    const int heart = int(middle * 256);
    uint8_t *q = pen.row(top) + x * 3;
    for (int y = top; y <= bottom; y++, q += kWidth * 3)
      Pen::light(q, kLight, std::max(0, most - std::abs(y * 256 - heart) * fall) >> 16);
  }
}

void Sea::light_water_(const Flash &flash) {
  for (int wave = 0; wave < kWaves; wave++) {
    const Water &from = water_[size_t(wave)];
    Water &to = water_[size_t(kWaves + wave)];
    for (int i = 0; i < kDeep; i++) {
      const int k = part(flash.light * (depth_of(i) < 2 ? 0.6f : 0.18f));
      for (int kind = 0; kind < kKinds; kind++) {
        Rgb color = from.of[kind][i];
        color.r = uint8_t(color.r + ((kWaterLit.r - color.r) * k >> 8));
        color.g = uint8_t(color.g + ((kWaterLit.g - color.g) * k >> 8));
        color.b = uint8_t(color.b + ((kWaterLit.b - color.b) * k >> 8));
        to.of[kind][i] = color;
      }
    }
  }
}

void Sea::raise_waves_(int at) {
  int16_t *top = tops_.data();
  for (int wave = 0; wave < kWaves; wave++) {
    const Swell swell(wave, at);
    for (int x = 0; x < kTops; x++)
      *top++ = int16_t(swell.at(float(x)) * 64);
  }
}

// Row by row, between its top and the top of the next one, which hides it.
void Sea::draw_wave_(Pen &pen, int wave, int at, bool lit) const {
  constexpr int kShines = 183, kFoams = 127;      // levels of the noises: 0.72, 0.5
  constexpr int kFoamFrom = 7, kFoamTo = 14;      // quarters of a pixel: from 1.2 to 3 pixels deep
  constexpr int kSteep = 13;                      // in 64ths, over two columns: the back of a wave
  const int16_t *tops = tops_.data() + wave * kTops, *next = tops + kTops;
  const auto row_of = [](int top) { return (top + 32) >> 6; };
  const int first = row_of(*std::min_element(tops, tops + kWidth));
  const int last = std::min(row_of(*std::max_element(next, next + kWidth)), kHeight);
  const Water &water = water_[size_t(lit ? kWaves + wave : wave)];
  const NoiseColumns shine(6, float(at) * -0.03f);
  uint8_t glint[kWidth];
  for (int y = first; y < last; y++) {
    shine.row(glint, 18, float(y) / 1.6f + float(wave * 20));
    const int line = y * 64 + 31;
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3) {
      if (tops[x] > line || next[x] <= line)
        continue;
      const int deep = (line + 1 - tops[x]) >> 4;
      int kind = glint[x] > kShines ? GLINT : PLAIN;
      if (deep >= kFoamFrom && deep < kFoamTo && tops[x] - tops[x + 2] > kSteep &&
          lattice_noise(17, float(x) / 3 + float(at) * 0.05f, float(wave * 9) + depth_of(deep)) > kFoams)
        kind = FOAM;
      Pen::write(q, water.of[kind][deep]);
    }
  }
}

// The boat goes along the second wave, which pitches it.
void Sea::draw_boat_(Pen &pen, int at, const Flash &flash) const {
  static constexpr Drawing kArt = drawing(kBoat);
  constexpr int kAround = kWidth + 80, kPast = 6, kKeel = 16;  // the row of the drawing that lies on the water
  const bool to_left = tower_ < kWidth / 2;
  const float way = fx::wrapf(float(at) * 0.24f, kAround) - 45;
  const float left = to_left ? float(kWidth - kArt.w) - way : way, middle = left + 17;
  const Swell swell(1, at);
  const float water = (swell.at(middle - 9) + swell.at(middle + 9)) / 2;
  const float tilt = std::clamp((swell.at(middle + 13) - swell.at(middle - 13)) / 26, -0.4f, 0.4f);
  Inks inks = make_inks(kBoatInks);
  for (const Ink &ink : kBoatInks)
    inks.of[uint8_t(ink.key)] = pen::mixed(pen::scaled(ink.color, 0.72f), kBoatLit, flash.light * 0.4f);

  // From a pixel of the display to a letter, in 65536ths: a turn as small as this one is two slopes.
  const int x0 = pen::round(left), y0 = pen::round(water) - kKeel, slope = int(tilt * 65536);
  for (int v = std::max(-kPast, -y0); v < kArt.h + kPast; v++) {
    const int from = std::max(-4, -x0), to = std::min(kArt.w + 4, kWidth - x0);
    int i = from * 65536 + (v - kKeel) * slope + 32768;
    int j = v * 65536 - (from - kArt.w / 2) * slope + 32768;
    uint8_t *q = from < to ? pen.row(y0 + v) + (x0 + from) * 3 : nullptr;
    for (int u = from; u < to; u++, q += 3, i += 65536, j -= slope) {
      const int column = i >> 16, row = j >> 16;
      if (column < 0 || row < 0 || column >= kArt.w || row >= kArt.h)
        continue;
      const char letter = kArt.rows[row][to_left ? kArt.w - 1 - column : column];
      if (letter != '.')
        Pen::write(q, inks.of[uint8_t(letter)]);
    }
  }

  const int toward = to_left ? -1 : 1;
  for (uint32_t i = 0; i < 16; i++) {  // the water that its bow throws up
    const uint32_t hash = hash32(i, uint32_t(at >> 3), 29);
    const int x = pen::round(middle + float(toward * (14 + int(hash % 6))));
    if (uint8_t *q = pen.at(x, pen::round(water - 2) - int((hash >> 6) % 7)))
      Pen::blend(q, kBow, part(0.6f));
  }
  pen.glow(middle + float(toward), water - 9, 7, kBoatLamp, 0.5f);
}

void Sea::draw_island_(Pen &pen, const Flash &flash) const {
  const int left = tower_ - kIslandLeft, first = std::max(0, -left), last = std::min(int(kIslandWide), kWidth - left);
  const int rock = part(flash.light * 0.35f), tower = part(flash.light * 0.4f);
  for (int j = 0; j < kIslandHigh; j++) {
    const uint8_t *from = island_.data() + (j * kIslandWide + first) * 3;
    uint8_t *q = pen.row(kIslandTop + j) + (left + first) * 3;
    for (int i = first; i < last; i++, q += 3, from += 3) {
      if (!from[2])
        continue;
      Pen::write(q, Rgb(from[0], from[1], from[2]));
      if (rock && j >= kTowerTop - kIslandTop)  // not the lantern, which has its own light
        j < kTowerFoot - kIslandTop && std::abs(i - kIslandLeft) <= 5 ? Pen::blend(q, kTowerLit, tower)
                                                                      : Pen::blend(q, kRockLit, rock);
    }
  }
}

// It dazzles when the beam comes round to us.
void Sea::draw_lantern_(Pen &pen, float toward_us) const {
  const float most = toward_us * toward_us;
  pen.glow(float(tower_), kLantern, 10 + 16 * most, kHalo, 0.6f + 0.4f * most);
  if (toward_us > 0.94f)
    pen.disc(float(tower_), kLantern, 3.4f, kLamp);
}

// The waves that break on the rock, three places in turn.
void Sea::draw_spray_(Pen &pen, int at) const {
  constexpr int kLasts = 44, kDrops = 46;
  for (uint32_t i = 0; i < 3; i++) {
    const CycleAt now = cycle_at(uint64_t(at), 130 + i * 37, i * 50);
    if (now.at > kLasts)
      continue;
    const float age = float(now.at);
    const int solid = part(0.9f * (1 - age / 50));
    for (uint32_t j = 0; j < kDrops; j++) {
      const uint32_t hash = hash32(j, now.index, i, 23);
      const float up = 0.35f + float(hash % 100) / 105, aside = (float((hash >> 7) % 100) - 50) / 42;
      const float x = float(tower_ + (int(i) - 1) * 15) + aside * age * 0.55f;
      const float y = 51 - up * age + 0.026f * age * age;
      if (y < 58)
        if (uint8_t *q = pen.at(pen::round(x), pen::round(y)))
          Pen::blend(q, kSpray, solid);
    }
  }
}

}  // namespace storm
}  // namespace megazillo
