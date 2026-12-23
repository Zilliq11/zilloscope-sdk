#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "blocks_scenery.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_fx/fx.h"
#include "blocks_art.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace blocks {

using namespace zilloscope;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;

// A draw in [0, 1) for something of a scenery: always the same picture.
float drawn(int x, int y, uint32_t what = 0) {
  return float(hash32(90 + what, uint32_t(x), uint32_t(y)) % 1000) / 1000.0f;
}

struct Row {
  uint8_t *pixels;
  void put(int x, Rgb c) {
    if (x >= 0 && x < kWidth)
      Pen::write(pixels + x * 3, c);
  }
  void span(int left, int right, Rgb c) {  // both included
    for (int x = std::max(left, 0); x <= std::min(right, kWidth - 1); x++)
      Pen::write(pixels + x * 3, c);
  }
};

// Smooth noise along a row: a draw at each corner of a grid of `wide` x `high` pixels, and all shades in between.
class Noise {
 public:
  Noise(int y, float wide, float high, uint32_t what) : step_(1 / wide) {
    const float at = float(y) / high, line = fx::floor(at), part = fx::smoothstep(at - line);
    const int corners = std::min(kMost, int(float(kWidth) * step_) + 2);
    for (int i = 0; i < corners; i++) {
      const float above = drawn(i, int(line), what), below = drawn(i, int(line) + 1, what);
      corners_[i] = above + (below - above) * part;
    }
  }
  float at(int x) const {
    const float at = float(x) * step_;
    const int i = int(at);
    return corners_[i] + (corners_[i + 1] - corners_[i]) * fx::smoothstep(at - float(i));
  }

 private:
  static constexpr int kMost = 41;  // for a grid of 5 pixels, the finest
  float step_;
  float corners_[kMost];
};

// Rock, then crystals that hang from the top and grow from the foot in turn.
void paint_cave(Row &row, int y) {
  const Noise large(y, 14, 10, 1), small(y, 5, 5, 2);
  const float light = float(y - 32) / 200.0f - 0.12f;
  for (int x = 0; x < kWidth; x++) {
    const float level = large.at(x) * 0.7f + small.at(x) * 0.35f + light;
    row.put(x, pen::mixed(kCave.rock[0], kCave.rock[1], std::clamp(level, 0.0f, 1.0f)));
  }
  for (int i = 0; i < 34; i++) {
    const float along = float(i & 1 ? kHeight - 1 - y : y), length = 8 + drawn(i, 2) * 16;
    if (along >= length)
      continue;
    const float half = (2.5f + drawn(i, 3) * 3) * std::min(1.0f, (length - along) / 6);
    const float middle = drawn(i, 1) * float(kWidth) + (drawn(i, 4) - 0.5f) * 8 * along / length;
    const float bright = 0.6f + 0.5f * along / length;
    const Rgb c = kCave.crystals[i % 3];
    for (float u = -half; u <= half; u += 0.5f) {
      const float face = u < -half * 0.2f ? 0.7f : u < half * 0.4f ? 0.45f : 0.26f;
      row.put(pen::floor(middle + u), pen::scaled(c, face * bright));
    }
  }
}

// Two rows of houses, one behind the other, some of their windows lit.
void paint_town(Row &row, int y) {
  const float low = std::max(0.0f, float(y - 6) / 58.0f);
  row.span(0, kWidth - 1, pen::mixed(kTown.sky[0], kTown.sky[1], low * low));
  for (uint32_t plane = 1; plane <= 2; plane++) {
    const int least = plane == 1 ? 30 : 16;
    for (int i = 0, x = -4; x < kWidth; i++) {
      const int wide = 8 + int(hash32(plane, uint32_t(i), 5) % 11);
      const int down = y - (kHeight - least - int(hash32(plane, uint32_t(i), 6) % 24));  // from its roof
      if (down >= 0)
        row.span(x, x + wide - 1, kTown.houses[plane - 1]);
      if (down >= 2 && (down - 2) % 3 == 0)
        for (int u = x + 1; u < x + wide - 1; u += 2)
          if (drawn(u, y, plane) < 0.34f)
            row.put(u, pen::scaled(kTown.windows[hash32(uint32_t(u), uint32_t(y)) % 3], 0.3f + float(plane) * 0.22f));
      x += wide + 1;
    }
  }
}

// Clouds, hills of cream under their icing, lollipops.
void paint_sweets(Row &row, int y) {
  row.span(0, kWidth - 1, pen::mixed(kSweets.sky[0], kSweets.sky[1], float(y) / 63.0f));
  for (int i = 0; i < 9; i++)
    for (int k = 0; k < 5; k++) {  // a cloud
      const float cx = float(i * 26) + drawn(i, 1) * 12 + float(k * 4), r = 3 + drawn(i, k + 3) * 3;
      const float dy = float(y) - (12 + drawn(i, 2) * 20 + float((k & 1) * 2)), square = r * r - dy * dy;
      if (square < 0)
        continue;
      const float half = std::sqrt(square);
      row.span(pen::ceil(cx - half), pen::floor(cx + half), kSweets.cloud);
    }
  for (int x = 0; x < kWidth; x++) {
    const float top = 50 + 5 * fx::wave(float(x) * (fx::kUnits / 15)) + 2 * fx::wave(float(x) * (fx::kUnits / 6));
    if (y < pen::floor(top))
      continue;
    const float deep = float(y) - top;
    row.put(x, deep < 2 ? kSweets.icing : pen::mixed(kSweets.hill[0], kSweets.hill[1], deep / 14));
  }
  for (int i = 0; i < 9; i++) {
    const int x = int(float(10 + i * 22) + drawn(i, 8) * 8), v = y - int(34 + drawn(i, 9) * 10);
    if (v >= 0)
      row.put(x, kSweets.stick);
    if (v < -5 || v > 5)
      continue;
    for (int u = -5; u <= 5; u++) {
      const int square = u * u + v * v;
      if (square >= 36)
        continue;
      // A swirl of two arms, the sine of 1.3 x the distance + twice the angle: of the sum of two angles, no arctangent
      const float turn = std::sqrt(float(square)) * (1.3f * fx::kUnits);
      const float swirl = fx::wave(turn) * float(u * u - v * v) + fx::wave(turn + 64) * float(2 * u * v);
      row.put(x + u, swirl > 0 ? kSweets.lollipops[i % 3] : kSweets.white);
    }
  }
}

// Wallpaper with flowers, and the table the wells stand on.
void paint_nursery(Row &row, int y) {
  constexpr int kTable = 52, kEdge = 2, kTile = 24;
  if (y >= kTable && y < kTable + kEdge) {
    row.span(0, kWidth - 1, kNursery.edge);
    return;
  }
  if (y >= kTable) {  // the grain is in long lines
    const Noise grain(y, 20, 1.6f, 4);
    const float deep = float(y - kTable - kEdge) / 30.0f;
    for (int x = 0; x < kWidth; x++)
      row.put(x, pen::mixed(kNursery.table[0], kNursery.table[1], std::min(1.0f, grain.at(x) + deep)));
    return;
  }
  for (int x = 0; x < kWidth; x++) {
    const int across = x % kTile, dx = across - kTile / 2;
    const int dy = (y + (x / kTile & 1) * (kTile / 2)) % kTile - kTile / 2, square = dx * dx + dy * dy;
    row.put(x, square < 9     ? kNursery.heart
               : square <= 19 ? kNursery.petals  // 4.4 pixels
               : across == 0  ? kNursery.stripe
                              : kNursery.paper[(x ^ y) & 1]);
  }
}

}  // namespace

void paint_scenery(int scenery, int y, uint8_t *pixels) {
  Row row{pixels};
  switch (scenery) {
    case 0:
      paint_cave(row, y);
      break;
    case 1:
      paint_town(row, y);
      break;
    case 2:
      paint_sweets(row, y);
      break;
    default:
      paint_nursery(row, y);
      break;
  }
}

}  // namespace blocks
}  // namespace megazillo
