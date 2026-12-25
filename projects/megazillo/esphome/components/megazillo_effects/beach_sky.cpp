#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "beach_scenes.h"

#include <cmath>

namespace megazillo {
namespace beach {

using namespace zilloscope;
using fx::between;
using fx::word;
using fx::wave;

namespace {

struct Depth {
  float at;
  Rgb color;
};
constexpr Depth kSea[] = {{0, {176, 240, 220}}, {8, {112, 224, 210}}, {26, {44, 190, 200}}, {62, {16, 134, 184}}, {120, {10, 84, 148}}};
constexpr Rgb kShade{92, 62, 70};  // of things on the sand

Rgb sea_at(float depth) {
  for (size_t i = 1; i < std::size(kSea); i++)
    if (depth < kSea[i].at)
      return mixed(kSea[i - 1].color, kSea[i].color, fx::clamp01((depth - kSea[i - 1].at) / (kSea[i].at - kSea[i - 1].at)));
  return kSea[std::size(kSea) - 1].color;
}

}  // namespace

void Sky::start(uint32_t seed) {
  start_(seed);
  const auto swell = [](float turn) {
    turn = fx::wrapf(turn, 1);
    return 8 * (turn < 0.36f ? fx::ease(turn / 0.36f) : 1 - fx::ease((turn - 0.36f) / 0.64f));
  };
  for (int i = 0; i < 256; i++) {
    const float turn = float(i) / 256;
    swell_[i] = swell(turn);
    wet_[i] = 0;
    for (int k = 0; k < 9; k++)
      wet_[i] = std::max(wet_[i], swell(turn - float(k * 550) / float(kSwell)) - float(k) * 0.35f);
  }
  for (int y = 0; y < kHeight; y++) {
    const float r = float(y);
    shore_y_[y] = 124 + 7 * wave(r * 2.2f + 20) + 2 * wave(r * 6.1f + 90);
    late_[y] = 20.5f * wave(r * 3 + 10);
  }
  for (int i = 0; i < kDepths; i++) {
    const float depth = float(i - 8);
    depths_[i] = word(sea_at(depth));
    net_[i] = uint16_t(3.2f * 256 * (0.34f - 0.2f * fx::clamp01(depth / 110)));
  }
  // The sand: eight shades toward the dunes, plain, in the hollow of a ripple, a grain, or both.
  static constexpr float kMarks[4] = {0, 0.13f, 0.2f, 0.33f};
  for (int i = 0; i < kPalette; i++) {
    const Rgb plain = mixed({244, 216, 160}, {255, 232, 184}, float(i / 4) / 7);
    const uint32_t dry = word(mixed(plain, {190, 140, 100}, kMarks[i & 3]));
    for (uint32_t level = 0; level < kLevels; level++)
      sands_[level][i] = between(dry, word(Rgb(186, 142, 108)), level * 192 / (kLevels - 1));
  }
  rocks_of_();
  for (Crown &crown : crowns_) {
    crown.cells.assign(size_t(kCrown) * kCrown, 0);
    crown.drawn = false;
  }
  sand_.resize(size_t(kWidth - kSand) * kHeight);
  for (int y = 0; y < kHeight; y++)
    for (int x = kSand; x < kWidth; x++) {
      const float ripple = wave(float(x * 13 + y * 7) + 30 * wave(float(y * 5 + x * 2)));
      const int shade = std::clamp((x - 140) * 7 / 50, 0, 7), grain = grain_[size_t(y * kWidth + x)] < 14 ? 2 : 0;
      sand_[size_t(y * (kWidth - kSand) + x - kSand)] = uint8_t(shade * 4 + grain + (ripple > 0.75f ? 1 : 0));
    }
}

// Rocks under the water: dark spots, three each, one over the other.
void Sky::rocks_of_() {
  rocks_.assign(size_t(kSand) * kHeight, 0);
  const auto spot = [&](float cx, float cy, float r) {
    for (int y = std::max(0, pen::ceil(cy - r)); y < std::min(kHeight, pen::floor(cy + r) + 1); y++)
      for (int x = std::max(0, pen::ceil(cx - r)); x < std::min(kSand, pen::floor(cx + r) + 1); x++) {
        const float dx = float(x) - cx, dy = float(y) - cy, far = 1 - (dx * dx + dy * dy) / (r * r);
        uint8_t &rock = rocks_[size_t(y * kSand + x)];
        if (far > 0)
          rock = uint8_t(std::min(220.0f, float(rock) + 74 * far * far));
      }
  };
  for (uint32_t i = 0; i < 9; i++) {
    const float x = float(hash32(seed_, i, 61) % 92), y = float(hash32(seed_, i, 62) % kHeight);
    const float r = float(4 + hash32(seed_, i, 63) % 7);
    spot(x, y, r * 1.4f);
    spot(x + r * 0.8f, y + 2, r * 0.84f);
    spot(x - r * 0.5f, y - r * 0.6f, r * 0.7f);
  }
}

void Sky::ground_(Pen &pen, uint64_t now) const {
  const int t1 = int(now % 25600) / 100, t2 = int(now % 33280) / 130;
  const float turn = float(uint32_t(now % kSwell)) * 256 / float(kSwell);
  const uint32_t light = word(Rgb(214, 255, 240)), rock = word(Rgb(14, 84, 116));
  int columns[kWidth];  // of the second wave of the net
  for (int x = 0; x < kWidth; x++)
    columns[x] = (26 * sine(x * 5 - t1) >> 8) - t2;
  struct Roll {
    float part;
    int white, dark;
  } rolls[3];
  for (int k = 0; k < 3; k++) {
    const float r = fx::wrapf(float(uint32_t(now % kRoll)) / float(kRoll) + float(k) / 3, 1);
    rolls[k] = {r, int(r * 217), int(r * 31)};
  }
  for (int y = 0; y < kHeight; y++) {
    const int i = int(fx::wrapf(turn + late_[y], 256)) & 255;
    const float edge = shore_y_[y] + swell_[i];
    const int dry = pen::ceil(edge), damp = int((shore_y_[y] + wet_[i]) * 16);
    const int row = (26 * sine(y * 6 + t2) >> 8) + t1, whole_edge = whole(edge);
    const uint8_t *rocks = &rocks_[size_t(y * kSand)];
    uint8_t *q = pen.row(y);
    int x = 0;
    for (; x < dry; x++, q += 3) {
      const int at = whole_edge - x + 8 + (6 * sine(x * 2 + y * 3) >> 8);
      const uint32_t depth = uint32_t(at < 0 ? 0 : at >= kDepths ? kDepths - 1 : at);
      uint32_t c = depths_[depth];
      const int v = sine_[(x * 7 + row) & 255] + sine_[(y * 9 + columns[x]) & 255], near = 80 - (v < 0 ? -v : v);
      if (near > 0)
        c = between(c, light, uint32_t(near * net_[depth]) >> 8);
      if (x < kSand && rocks[x])
        c = between(c, rock, rocks[x]);
      fx::write(q, c);
    }
    const uint8_t *sand = &sand_[size_t(y * (kWidth - kSand))];
    for (; x < kWidth; x++, q += 3) {
      const int wet = damp - x * 16;
      fx::write(q, sands_[wet > 0 ? std::min(kLevels - 1, 1 + (wet * 45 >> 8)) : 0][sand[x - kSand]]);
    }
    // The swell: lines of foam that come in and thicken, each with a hollow before it.
    const uint8_t *grain = &grain_[size_t(y) * kWidth];
    for (int k = 0; k < 3; k++) {
      const float r = rolls[k].part;
      const float at = edge - 74 * (1 - r) - 2.5f * wave(float(y * 4 + k * 80)) - 1.2f * wave(float(y * 11 + k * 40));
      for (int j = pen::ceil(at); j < std::min(dry, pen::ceil(at) + 5); j++)
        pen.mix(j, y, Rgb(10, 110, 150), rolls[k].dark);
      if (r <= 0.08f)
        continue;
      const float thick = 0.6f + r * 1.3f;
      for (int j = pen::ceil(at - thick); j < std::min(dry, pen::floor(at + thick) + 1); j++)
        if (j >= 0 && float(grain[j]) < 60 + r * 230)
          pen.mix(j, y, kWhite, rolls[k].white);
    }
    for (int j = dry - 1; j > dry - 10; j--) {
      const float d = edge - float(j);
      if (d < 1.4f)
        pen.put(j, y, kWhite);
      else if (d < 9 && float(grain[j] + (70 * sine(j * 17 + y * 23 + t1) >> 8)) > 105 + d * 15)
        pen.mix(j, y, kWhite, int((0.75f - d * 0.06f) * 256));
    }
  }
}

// A shoal of small fish, a turtle.
void Sky::creatures_(Pen &pen, uint64_t now) {
  const float gx = drift(now, 260, 170) - 20, gy = 32 + 20 * swing(now, 47000);
  for (uint32_t i = 0; i < 16; i++) {
    const int x = whole(gx + 22 * (unit(seed_, i, 71) - 0.5f) + 2 * swing(now, 3100, float(i * 50)));
    const int y = whole(gy + 14 * (unit(seed_, i, 72) - 0.5f));
    if (x >= 104)
      continue;
    pen.mix(x, y, Rgb(255, 200, 90), 190);
    pen.mix(x - 1, y, Rgb(250, 150, 70), 130);
  }
  static constexpr toon::Tones kShell{{104, 146, 76}, {150, 180, 90}, {80, 116, 66}}, kLimb{{170, 180, 104}, {196, 200, 120}, {140, 150, 90}};
  const int x = whole(126 - drift(now, 420, 170, 60)), y = whole(14 + 5 * swing(now, 21000));
  if (x >= 100)
    return;
  if (turtle_.due(then_[3])) {
    const float stroke = 1.5f * swing(then_[3], 1900);
    toon::Toon &t = turtle_.describe(1);
    t.group();
    for (const float side : {-1.0f, 1.0f})
      t.stroke(-1, 0, 3, side * (5 + stroke), 1, 0.6f, kLimb).stroke(3, 0, 5, side * 3, 0.8f, 0.5f, kLimb);
    t.stroke(-5, 0, -5, 0, 1.5f, 1.5f, kLimb).stroke(-0.5f, 0, 1, 0, 3.2f, 2.8f, kShell);
    turtle_.bake();
  }
  Rgb palette[toon::kColors];
  std::copy(turtle_.picture().palette, turtle_.picture().palette + turtle_.picture().colors, palette);
  palette[1] = Rgb(30, 78, 84);
  turtle_.stamp(pen, x, y, false, palette, 200);
  pen.put(x, y, Rgb(60, 96, 60));
}

namespace {

// Along the coast, half a turn in front of the beach, and away: a place by the pixels gone.
struct Way {
  static constexpr float kStraight = 94, kRound = 18, kTurn = 56.549f, kLength = kStraight + kTurn + 185;
  bool flipped;
  struct Place {
    float x, y;
  };
  Place at(float gone) const {
    float x, y;
    if (gone < kStraight) {
      x = gone - 30, y = 50;
    } else if (gone < kStraight + kTurn) {
      const float angle = (gone - kStraight) * (fx::kUnits / kRound);
      x = 64 + kRound * wave(angle), y = 32 + kRound * wave(angle + 64);
    } else {
      x = 64 - (gone - kStraight - kTurn), y = 14;
    }
    return {x, flipped ? 64 - y : y};
  }
};
// A body along the way, seen from above; what is `back` pixels behind its head, and which way it goes there.
struct Spot {
  float x, y, dx, dy;
};
struct Body {
  const Way &way;
  float head, wag, turns, bend, late;  // its waves: how wide by pixel, at most; how many; when
  Spot at(float back) const {
    const auto a = way.at(head - back), b = way.at(head - back + 1);
    const float dx = b.x - a.x, dy = b.y - a.y, w = std::max(bend, back * wag) * wave(back * turns + late);
    return {a.x - dy * w, a.y + dx * w, dx, dy};
  }
};
// A body in its pose, then where it has gone since, in whole pixels.
struct Swimmer {
  Body body;
  int gone_x, gone_y;
  Swimmer(const Way &way, float then, float now, float wag, float turns, float bend, float late)
      : body{way, then, wag, turns, bend, late} {
    const auto a = way.at(then), b = way.at(now);
    gone_x = whole(b.x - a.x);
    gone_y = whole(b.y - a.y);
  }
  Spot at(float back) const {
    Spot s = body.at(back);
    s.x += float(gone_x);
    s.y += float(gone_y);
    return s;
  }
};
struct Girth {
  float at, r;
};
template<size_t N> float girth(const Girth (&table)[N], float at) {
  size_t i = 1;
  while (i < N - 1 && table[i].at < at)
    i++;
  return lerp(table[i - 1].r, table[i].r, fx::clamp01((at - table[i - 1].at) / (table[i].at - table[i - 1].at)));
}
constexpr Girth kHers[] = {{0, 2.6f}, {4, 3.4f}, {8, 2.3f}, {15, 2.4f}, {19, 4.6f}, {25, 7}, {31, 6}, {37, 3.4f}, {45, 1.9f}, {54, 0.7f}};
constexpr Girth kIts[] = {{0, 1.7f}, {3, 1.9f}, {6, 1.4f}, {11, 3.1f}, {15, 2.5f}, {24, 0.5f}};

}  // namespace

void Sky::nessie_(Pen &pen, const Visit &visit, uint64_t now) {
  const Way way{(hash32(seed_, visit.index, 79) & 1) != 0};
  const auto head_at = [&](uint64_t at) { return Visit::at(seed_, at).way * Way::kLength; };  // 0 before she comes
  // Under the water, then on it: 0 to 1.
  const float up = fx::ease((visit.u - 0.3f) / 0.12f) * (1 - fx::ease((visit.u - 0.74f) / 0.12f));
  constexpr Rgb kDeep{18, 104, 140}, kShadow{8, 70, 110};
  const auto colors = [&](const Figure &figure, Rgb *palette) {
    const toon::Picture &picture = figure.picture();
    for (int i = 2; i < picture.colors; i++)
      palette[i] = mixed(mixed(kDeep, picture.palette[i], 0.25f), picture.palette[i], up);
    palette[1] = mixed(kDeep, kSkinEdge, 0.3f + up * 0.7f);
  };
  const int seen = 150 + int(106 * up);
  Rgb palette[toon::kColors], shadow[toon::kColors];
  std::fill(shadow, shadow + toon::kColors, kShadow);
  const bool above = up > 0.3f;
  constexpr Rgb kPupil{8, 24, 32};

  if (visit.outfit == Outfit::BABY) {  // the little one follows, in her wake
    const uint64_t then = then_[2];
    const Swimmer it(way, head_at(then) - 60, head_at(now) - 60, 1.6f / 24, 14, 0, float(uint32_t(then % 1280)) / 5);
    if (baby_.due(then)) {
      const Body &body = it.body;
      toon::Toon &t = baby_.describe(1);
      t.group();
      for (const float back : {10.0f, 14.0f}) {
        const Spot s = body.at(back);
        const float row = 1 + swing(then, 1500, back * 9);
        for (const float side : {-1.0f, 1.0f})
          t.stroke(s.x, s.y, s.x - s.dy * side * 5 - s.dx * row, s.y + s.dx * side * 5 - s.dy * row, 1.3f, 0.7f, kSkin);
    }
    for (int back = 0; back < 24; back += 2) {
      const Spot a = body.at(float(back)), b = body.at(float(back + 2));
      t.stroke(a.x, a.y, b.x, b.y, girth(kIts, float(back)), girth(kIts, float(back + 2)), kSkin);
    }
    baby_.bake();
    }
    colors(baby_, palette);
    baby_.stamp(pen, it.gone_x, it.gone_y, false, palette, seen);
    const Spot s = it.at(1.5f);
    for (const float side : {-1.5f, 1.5f})
      if (above)
        pen.put(whole(s.x - s.dy * side), whole(s.y + s.dx * side), kWhite);
  }

  const uint64_t then = then_[0];
  const Swimmer she(way, head_at(then), head_at(now), 1.3f / 14, 7, 1.3f, float(uint32_t(then % 2304)) / 9);
  if (her_.due(then)) {
    const Body &body = she.body;
    toon::Toon &t = her_.describe(1);
    t.group();
    static constexpr float kFlippers[2][2] = {{21, 10.5f}, {32, 8.5f}};
    for (const auto &flipper : kFlippers) {
      const Spot s = body.at(flipper[0]);
      const float back = 4 + 2 * swing(then, 2600, flipper[0] * 9);
      for (const float side : {-flipper[1], flipper[1]})
        t.stroke(s.x, s.y, s.x - s.dy * side - s.dx * back, s.y + s.dx * side - s.dy * back, 2.4f, 1.2f, kSkin);
  }
  Spot a = body.at(54);  // from the tail to the head
  for (int back = 52; back >= 0; back -= 2) {
    const Spot b = body.at(float(back));
    t.stroke(a.x, a.y, b.x, b.y, girth(kHers, float(back + 2)), girth(kHers, float(back)), kSkin);
    a = b;
  }
  her_.bake();
  }
  her_.stamp(pen, she.gone_x + 3, she.gone_y + 4, false, shadow, 90);
  colors(her_, palette);
  her_.stamp(pen, she.gone_x, she.gone_y, false, palette, seen);
  for (int back = 9; back < 50; back += 5) {
    const Spot s = she.at(float(back));
    pen.mix(whole(s.x), whole(s.y), kSkin.dark, 150 + int(80 * up));
    pen.mix(whole(s.x) + 1, whole(s.y), kSkin.dark, 90 + int(60 * up));
  }
  if (above) {
    const Spot s = she.at(3);
    for (const float side : {-2.2f, 2.2f}) {
      const float x = s.x - s.dy * side, y = s.y + s.dx * side;
      pen.put(whole(x), whole(y), kWhite);
      pen.put(whole(x + s.dx), whole(y + s.dy), kPupil);
    }
    const float bx = s.x - s.dx * 2, by = s.y - s.dy * 2;
    if (visit.outfit == Outfit::BERET) {
      pen.disc(bx, by, 3, Rgb(214, 36, 52));
      pen.span(whole(bx) - 2, whole(bx) + 2, whole(by), Rgb(28, 92, 60));
      pen.put(whole(bx), whole(by), kWhite);
    } else if (visit.outfit == Outfit::HOLIDAY) {  // her rubber ring, in stripes
      const Spot n = she.at(14);
      Pen::rows_of_disc(n.x, n.y, 5.6f, [&](int y, int left, int right) {
        const float dy = float(y) - n.y;
        for (int x = left; x <= right; x++) {
          const float dx = float(x) - n.x;
          if (dx * dx + dy * dy > 9)
            pen.put(x, y, int(fx::turn_of(dx, dy)) >> 5 & 1 ? Rgb(255, 104, 146) : kWhite);
        }
      });
    }
  }
  if (up > 0.1f)  // the foam on her sides
    for (int j = 4; j < 40; j++) {
      if (grain_[(uint32_t(j * 37) + uint32_t(now / 120 % 9000)) % 9999] <= 70)
        continue;
      const float back = float(j) * 1.2f;
      const Spot s = she.at(back);
      const float out = girth(kHers, back) + 1.5f + float(j) * 0.22f;
      for (const float side : {-out, out})
        pen.mix(whole(s.x - s.dy * side), whole(s.y + s.dx * side), kWhite, int(up * float(200 - j * 4)));
    }
}

// The llama asleep in its rubber ring, that turns slowly.
void Sky::floater_(Pen &pen, uint64_t now) {
  const float turn = float(uint32_t(now % 29000)) * 256 / 29000, ux = wave(turn + 64), uy = wave(turn);
  const float x = 103 + 3 * swing(now, 13000), y = 34 + 7 * swing(now, 23000);
  pen.glow(x + 2, y + 3, 8.5f, -16, -48, -40);
  Pen::rows_of_disc(x, y, 6.6f, [&](int row, int left, int right) {
    const float dy = float(row) - y;
    for (int column = left; column <= right; column++) {
      const float dx = float(column) - x, square = dx * dx + dy * dy;
      if (square <= 7.8f)
        continue;
      const bool rim = square > 31.4f, pink = int(fx::turn_of(dx, dy) - turn + 512) >> 5 & 1;
      pen.put(column, row, pink ? (rim ? Rgb(226, 60, 100) : Rgb(255, 104, 146)) : rim ? Rgb(220, 214, 220) : kWhite);
    }
  });
  if (llama_.due(then_[1])) {
    const float turn = float(uint32_t(then_[1] % 29000)) * 256 / 29000, ux = wave(turn + 64), uy = wave(turn);
    toon::Toon &t = llama_.describe(1);
    t.group().stroke(-ux * 2, -uy * 2, ux * 1.5f, uy * 1.5f, 3, 2.7f, kWool);
    t.stroke(ux * 3, uy * 3, ux * 6, uy * 6, 1.9f, 1.5f, kFace);
    llama_.bake();
  }
  llama_.stamp(pen, whole(x), whole(y), false, Light(), kWoolEdge);
  pen.disc(x + ux * 2.4f, y + uy * 2.4f, 2.3f, kStraw.base);
  pen.put(whole(x + ux * 2.4f), whole(y + uy * 2.4f), Rgb(214, 70, 70));
  const float wide = float(cycle_at(now, 3600, 0).at) / 3600;
  pen.ring(x, y, 7 + wide * 10, 1.2f, Rgb(120, 150, 140), 1 - wide);
}

void Sky::parasol_(Pen &pen, int x, int y, int r, Rgb a, Rgb b, uint64_t now) const {
  Pen::rows_of_disc(float(x + 4), float(y + 4), float(r),
                    [&](int row, int left, int right) { pen.veil(left, row, right - left + 1, 1, kShade, 120); });
  const float turn = 256 + 3.8f * swing(now, 6000), rim = (float(r) - 1.1f) * (float(r) - 1.1f);
  const Rgb dark{70, 30, 70};
  Rgb colors[2][2][2];  // the panel, in the light or not, the rim or not
  for (int i = 0; i < 8; i++)
    colors[i & 1][i >> 1 & 1][i >> 2] = mixed(i & 1 ? a : b, i & 2 ? kWhite : dark, i & 4 ? 0.22f : 0.12f);
  Pen::rows_of_disc(float(x), float(y), float(r), [&](int row, int left, int right) {
    for (int column = left; column <= right; column++) {
      const int dx = column - x, dy = row - y;
      pen.put(column, row, colors[int(fx::turn_of(float(dx), float(dy)) + turn) >> 5 & 1][dx + dy < 0][float(dx * dx + dy * dy) > rim]);
    }
  });
  pen.put(x, y, kWhite);
}

void Sky::beach_(Pen &pen, uint64_t now) {
  const CycleAt c = cycle_at(now, 38000, 9000);
  if (c.at < 24000) {
    const float way = float(c.at) / 24000 * 7, run = way - fx::floor(way), at = (fx::floor(way) + fx::ease(run * 1.6f)) / 7;
    crab(pen, 143 + whole(3 * wave(at * 200)), whole(lerp(-8, 68, at)), now, run >= 0.6f, Light());
  }
  for (int i = 0; i < 13; i++) {  // steps in the sand
    const float q = float(i) / 13, x = 188 - q * 48, y = 33 + 4 * wave(q * 5 * fx::kUnits) + (i & 1 ? 1.0f : -1.0f);
    if (x > shore_y_[whole(y)] + 9)
      pen.mix(whole(x), whole(y), Rgb(160, 110, 84), 170);
  }
  const auto towel = [&](int x, int y, int w, int h, Rgb a, Rgb b) {
    pen.veil(x + 1, y + 1, w, h, kShade, 110);
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++)
        pen.put(x + i, y + j, (w > h ? i : j) % 4 < 2 ? a : b);
  };
  towel(153, 17, 17, 8, kWhite, Rgb(60, 150, 210));
  towel(160, 45, 8, 15, Rgb(255, 214, 90), Rgb(240, 110, 80));
  if (still_.due(0)) {  // another llama, in the sun
    still_.describe(1).group().stroke(-3, 0, 3, 0, 2.3f, 2.5f, kWool).stroke(4, 0, 7, 0, 1.6f, 1.6f, kFace);
    still_.bake();
  }
  still_.stamp(pen, 160, 21, false, Light(), kWoolEdge);
  pen.disc(165, 21, 1.6f, Rgb(255, 240, 200));
  parasol_(pen, 149, 11, 8, Rgb(240, 74, 84), Rgb(255, 246, 232), now);
  parasol_(pen, 175, 47, 8, Rgb(30, 160, 170), Rgb(255, 240, 200), now + 2000);
  parasol_(pen, 178, 20, 6, Rgb(255, 186, 60), Rgb(255, 250, 236), now + 4000);
}

// The crowns of two palms, seen from above: nine leaves each, drawn in a square of cells when it is their turn, then laid on
// the display twice, their shadow first.
void Sky::palms_(Pen &pen) {
  static constexpr int kMiddle = kCrown / 2, kPlaces[2][3] = {{190, 1, 0}, {146, 66, 80}};
  static constexpr Rgb kLeaves[4] = {{}, {150, 220, 104}, {64, 166, 86}, {30, 110, 74}};  // the rib, the leaf, its gaps
  for (uint32_t p = 0; p < 2; p++) {
    Crown &crown = crowns_[p];
    const uint64_t then = then_[p * 2 + 1];
    if (!crown.drawn || crown.then != then) {
      crown.drawn = true;
      crown.then = then;
      std::fill(crown.cells.begin(), crown.cells.end(), uint8_t(0));
      for (int i = 0; i < 9; i++) {
        const float angle = float(i) * 28.4f + float(kPlaces[p][2]) + 5 * swing(then, 5200, float(i * 30));
        const float ux = wave(angle + 64), uy = wave(angle);
        for (int k = 1; k < 17; k++) {
          const int half = whole(2.4f * wave(float(k + 1) * (128.0f / 19)));
          for (int j = -half; j <= half; j++) {
            const int x = kMiddle + whole(ux * float(k) - uy * float(j)), y = kMiddle + whole(uy * float(k) + ux * float(j));
            crown.cells[size_t(y * kCrown + x)] = j == 0 ? 1 : (k + (j > 0 ? 0 : 1)) % 3 == 0 ? 3 : 2;
          }
        }
      }
    }
    for (const int by : {5, 0}) {
      const int left = kPlaces[p][0] + by - kMiddle, top = kPlaces[p][1] + by - kMiddle;
      const int first = std::max(left, 0), last = std::min(left + kCrown, kWidth);
      for (int y = std::max(top, 0); y < std::min(top + kCrown, kHeight); y++) {
        const uint8_t *cell = &crown.cells[size_t((y - top) * kCrown + first - left)];
        uint8_t *q = pen.row(y) + first * 3;
        for (int x = first; x < last; x++, cell++, q += 3)
          if (*cell && by)
            Pen::blend(q, kShade, 84);
          else if (*cell)
            Pen::write(q, kLeaves[*cell]);
      }
    }
    pen.disc(float(kPlaces[p][0]), float(kPlaces[p][1]), 1.6f, Rgb(126, 76, 50));
  }
}

void Sky::draw(Pen &pen, uint64_t now) {
  ground_(pen, now);
  creatures_(pen, now);
  const Visit visit = Visit::at(seed_, now);
  if (visit.there)
    nessie_(pen, visit, now);
  floater_(pen, now);
  beach_(pen, now);
  palms_(pen);
  // A gull glides over, its shadow under it; then the shadow of the clouds.
  const float gx = drift(now, 34, 620) - 30, gy = 50 - gx * 0.16f, open = 1 + 0.075f * swing(now, 1700);
  const auto bird = [&](float x, float y, Rgb body, Rgb tips, Rgb beak, int k) {
    for (int i = -6; i <= 6; i++) {
      const int far = i < 0 ? -i : i;
      pen.mix(whole(x - float(far) * 0.5f) - (far > 3 ? 1 : 0), whole(y + float(i) * open), far > 4 ? tips : body, k);
      if (far < 4)
        pen.mix(whole(x - float(far) * 0.5f) - 1, whole(y) + i, body, k);
    }
    for (int i = -3; i <= 4; i++)
      pen.mix(whole(x) + i, whole(y), body, k);
    pen.mix(whole(x) + 5, whole(y), beak, k);
  };
  constexpr Rgb kUnder{40, 60, 80};
  bird(gx + 7, gy + 9, kUnder, kUnder, kUnder, 80);
  bird(gx, gy, Rgb(252, 252, 255), Rgb(70, 74, 90), Rgb(255, 180, 50), 256);
  const float cx = drift(now, 210, 380, 150) - 90;
  pen.glow(cx, 20, 34, -41, -36, -27);
  pen.glow(cx + 34, 36, 40, -41, -36, -27);
  pen.glow(cx - 30, 44, 28, -41, -36, -27);
}

}  // namespace beach
}  // namespace megazillo
