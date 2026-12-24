#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "koi_water.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace koi {

using namespace zilloscope;

static_assert(kWidth == Pen::kWidth && kHeight == Pen::kHeight, "the display of the pen");

namespace {

float unit_of(uint32_t hash) { return float(hash & 1023) * (1.0f / 1023); }
float grain(int x, int y, uint32_t kind) { return unit_of(hash32(110 + kind, uint32_t(x), uint32_t(y))); }

// An angle of the sine table, in 65536ths of a turn.
uint16_t angle(float steps) { return uint16_t(int(fx::floor(steps * 256))); }

// The tint of the water over the bed, and over all that is in it.
constexpr float kDeep = 0.46f, kTint = 0.13f;

struct Color {
  float r, g, b;
};
Color times(Rgb c, float k) { return {float(c.r) * k, float(c.g) * k, float(c.b) * k}; }
Color toward(Color a, Rgb b, float k) {
  return {a.r + (float(b.r) - a.r) * k, a.g + (float(b.g) - a.g) * k, a.b + (float(b.b) - a.b) * k};
}

}  // namespace

void noise_row(float *out, int count, float x, float dx, float y, uint32_t kind) {
  const int row = int(y);
  const float down = fx::smoothstep(y - float(row));
  const auto edge = [&](int column) {
    const float above = grain(column, row, kind), below = grain(column, row + 1, kind);
    return above + (below - above) * down;
  };
  int column = int(x);
  float left = edge(column), right = edge(column + 1);
  for (int i = 0; i < count;) {
    // A loop for each column: with a test in a single loop, GCC works out an edge for every value
    for (float at; i < count && int(at = x + float(i) * dx) == column; i++)
      out[i] = left + (right - left) * fx::smoothstep(at - float(column));
    left = right;
    right = edge(++column + 1);
  }
}

Rgb under_water(Rgb c, const Season &season) { return pen::mixed(c, season.water, kTint); }

// ======================= the bed =======================

// Pebbles: each pixel belongs to the nearest of the points thrown one to a cell, and lies in a joint when another one is
// about as near. The cells are bent by a noise.
void paint_bed(uint8_t *bed, int piece, const Season &season, float stone, uint32_t kind) {
  constexpr int kMargin = 11;  // the noise is read from 0
  const int row = piece / (kBedPieces / kBedHeight), left = piece % (kBedPieces / kBedHeight) * kBedPiece;
  const float x0 = float(left + kMargin), y = float(row + kMargin);
  float bend_x[kBedPiece], bend_y[kBedPiece], depth[kBedPiece], mossy[kBedPiece];
  noise_row(bend_x, kBedPiece, x0 / 9, 1.0f / 9, y / 9, 1);
  noise_row(bend_y, kBedPiece, x0 / 9, 1.0f / 9, y / 9, 2);
  noise_row(depth, kBedPiece, x0 / 26, 1.0f / 26, y / 18, 3);
  noise_row(mossy, kBedPiece, x0 / 11, 1.0f / 11, y / 8, 5);

  // The points of the cells around this piece: a pixel moves by 0.6 of a cell at most.
  struct Point {
    float x, y;
    uint32_t stone;
  };
  constexpr int kDown = 4, kAcross = 12;
  Point points[kDown][kAcross];
  const float inverse = 1 / stone;
  const int first_x = int(x0 * inverse) - 1, first_y = int(y * inverse) - 1;
  const int across = std::min(kAcross, int((x0 + kBedPiece) * inverse + 0.6f) + 2 - first_x);
  for (int j = 0; j < kDown; j++)
    for (int i = 0; i < across; i++) {
      const uint32_t draw = hash32(kind, uint32_t(first_x + i), uint32_t(first_y + j));
      points[j][i] = {float(first_x + i) + 0.2f + 0.006f * float(draw % 100),
                      float(first_y + j) + 0.2f + 0.006f * float((draw >> 8) % 100), (draw >> 16) & 3};
    }

  uint8_t *q = bed + (row * kBedWidth + left) * 3;
  for (int i = 0; i < kBedPiece; i++, q += 3) {
    const float u = (x0 + float(i)) * inverse + 0.6f * bend_x[i], v = y * inverse + 0.6f * bend_y[i];
    const int column = int(u) - 1 - first_x, line = int(v) - 1 - first_y;
    float nearest = 81, second = 81, toward_x = 0, toward_y = 0;
    uint32_t mine = 0;
    for (int b = line; b < line + 3; b++)
      for (int a = column; a < column + 3; a++) {
        const Point &point = points[b][a];
        const float dx = point.x - u, dy = point.y - v, square = dx * dx + dy * dy;
        if (square < nearest) {
          second = nearest;
          nearest = square;
          mine = point.stone;
          toward_x = dx, toward_y = dy;
        } else if (square < second) {
          second = square;
        }
      }
    const bool joint = std::sqrt(second) - std::sqrt(nearest) < 0.13f;
    const float light = 1 + (toward_x + toward_y) * 0.42f, deep = 0.72f + 0.4f * depth[i];
    const float rough = 0.9f + 0.2f * grain(int(x0) + i, int(y), 4);
    Color c = times(season.stones[mine], light * deep * rough * (joint ? 0.42f : 1.0f));
    if (!joint && mossy[i] > 0.66f)
      c = toward(c, season.moss, 0.4f);
    c = toward(toward(c, season.water, kDeep), season.water, kTint);
    // The light of the waves is added without a look at the 255
    constexpr int kMost = 255 - Waves::kMostLight;
    q[0] = uint8_t(std::min(int(fx::channel(c.r)), kMost));
    q[1] = uint8_t(std::min(int(fx::channel(c.g)), kMost));
    q[2] = uint8_t(std::min(int(fx::channel(c.b)), kMost));
  }
}

// ======================= the ice =======================

namespace {

// What a byte of the ice does to a pixel: keep 256ths of it, and add the rest, in 256ths.
struct Cover {
  uint16_t keep, r, g, b;
};
constexpr int kFrosts = 64;  // clear ice, more or less white
enum IceByte : uint8_t { WATER, SNOW, EDGE, RIM, FROST };
constexpr Cover cover(Rgb c, int part) {
  return {uint16_t(256 - part), uint16_t(c.r * part + 128), uint16_t(c.g * part + 128), uint16_t(c.b * part + 128)};
}
struct Covers {
  Cover of[FROST + kFrosts];
};
constexpr Covers make_covers() {
  Covers covers{};
  covers.of[WATER] = {256, 0, 0, 0};
  covers.of[SNOW] = cover(kSnow, 236);
  covers.of[EDGE] = cover(kSnowEdge, 205);
  covers.of[RIM] = cover(kIce, 192);
  for (int i = 0; i < kFrosts; i++)
    covers.of[FROST + i] = cover(kIce, 87 + i * 51 / (kFrosts - 1));  // 0.34 to 0.54
  return covers;
}
constexpr Covers kCovers = make_covers();

}  // namespace

void paint_ice(uint8_t *ice, int piece) {
  const int y = piece / (kIcePieces / kHeight), left = piece % (kIcePieces / kHeight) * kIcePiece;
  float bank[kIcePiece], frost[kIcePiece];
  noise_row(bank, kIcePiece, float(left) / 15, 1.0f / 15, float(y) / 11, 71);
  noise_row(frost, kIcePiece, float(left) / 3, 1.0f / 3, float(y) / 9, 72);
  uint8_t *q = ice + y * kWidth + left;
  for (int i = 0; i < kIcePiece; i++) {
    const int x = left + i, side = std::min(x, kWidth - 1 - x), edge = std::min(y, kHeight - 1 - y);
    const float thick = 21 * bank[i] - float(side) * 0.55f - float(edge) * 1.1f;
    if (thick >= 0.7f && thick <= 4)
      q[i] = uint8_t(FROST + int(frost[i] * (kFrosts - 1)));
    else
      q[i] = thick > 6.5f ? SNOW : thick > 4 ? EDGE : thick > 0 ? RIM : WATER;
  }
}

void draw_ice(Pen &pen, const uint8_t *ice) {
  static_assert(kWidth % 4 == 0, "read by words");
  for (int y = 0; y < kHeight; y++) {
    const uint8_t *from = ice + y * kWidth;
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x += 4, q += 12) {
      if (!fx::load4(from + x))
        continue;  // most of the pond
      uint8_t *o = q;
      for (int i = 0; i < 4; i++, o += 3) {
        const Cover &over = kCovers.of[from[x + i]];
        o[0] = uint8_t((o[0] * over.keep + over.r) >> 8);
        o[1] = uint8_t((o[1] * over.keep + over.g) >> 8);
        o[2] = uint8_t((o[2] * over.keep + over.b) >> 8);
      }
    }
  }
}

// ======================= the waves =======================

namespace {

// The bed moves by this many pixels at most: whole ones, 2 to the right and 1 elsewhere.
constexpr float kAcross = 1.5f, kDown = 1.2f;
// A line of light is where two waves cancel each other out: its level is (1 - 0.72 |sum| - 0.55)^2, 0.45^2 at most.
constexpr float kNarrow = 0.72f, kFloor = 0.55f, kPeak = (1 - kFloor) * (1 - kFloor);

}  // namespace

void Waves::start() {
  for (int i = 0; i < 1024; i++)
    wave_[i] = int16_t(fx::round_js(fx::wave(float(i) * 0.25f) * kOne));
  for (int i = 0; i <= 4 * kOne; i++) {
    const float over = 1 - std::fabs(float(i - 2 * kOne) / kOne) * kNarrow - kFloor;
    level_[i] = over > 0 ? uint8_t(fx::round_js(over * over / kPeak * 255)) : uint8_t(0);
  }
  for (int i = 0; i < 256; i++) {
    across_[i] = int8_t(3 * fx::round_js(kAcross * fx::isin(i)));
    down_[i] = int16_t(3 * kBedWidth * fx::round_js(kDown * fx::isin(i)));
  }
}

void Waves::at(float t, float day) {
  // 0.25 by night. Rounded once, here: a level is a whole part of a channel at most.
  const float strength = kPeak * (0.25f + day) / 255;
  for (int i = 0; i < 256; i++) {
    const float k = float(i) * strength;
    light_[i][0] = fx::channel(float(kWaveLight.r) * k);
    light_[i][1] = fx::channel(float(kWaveLight.g) * k);
    light_[i][2] = fx::channel(float(kWaveLight.b) * k);
  }
  for (int y = 0; y < kHeight; y++) {
    const float v = float(y);
    row_across_[y] = angle(v * 9 + t * 2.3f);
    row_down_[y] = angle(16 * fx::isin(y * 5));
    row_a_[y] = angle(30 * fx::wave(v * 4.7f - t * 0.9f));
    row_b_[y] = angle(v * 8.1f - t * 1.3f);
  }
  for (int x = 0; x <= kWidth; x++) {
    const float u = float(x);
    column_a_[x] = angle(u * 4.3f + t * 1.6f);
    column_b_[x] = angle(34 * fx::wave(u * 2.9f + t * 0.7f));
  }
  for (int i = 0; i < kWidth / 4; i++) {
    const float u = float(4 * i);
    column_across_[i] = angle(20 * fx::wave(u * 3 + t));
    column_down_[i] = angle(u * 7 - t * 1.9f);
  }
}

// Four pixels side by side come from the same place of the bed: the waves bend it by whole pixels, over many of them. The
// lines of light are wide: their level is worked out every two pixels, and it is the mean of them in between.
void Waves::draw_bed(Pen &pen, const uint8_t *bed) const {
  uint8_t *q = pen.row(0);
  const auto lit = [&](int at, const uint8_t *p, int level) {
    const uint8_t *over = light_[level];
    q[at] = uint8_t(p[at] + over[0]);
    q[at + 1] = uint8_t(p[at + 1] + over[1]);
    q[at + 2] = uint8_t(p[at + 2] + over[2]);
  };
  for (int y = 0; y < kHeight; y++) {
    const uint8_t *from = bed + ((y + 1) * kBedWidth + 1) * 3;
    const uint32_t across = row_across_[y], down = row_down_[y], a = row_a_[y], b = row_b_[y];
    int here = level_at_(a, b, 0);
    for (int i = 0; i < kWidth / 4; i++, from += 12, q += 12) {
      const uint8_t *p = from + across_[(across + column_across_[i]) >> 8 & 255] +
                         down_[(down + column_down_[i]) >> 8 & 255];
      const int middle = level_at_(a, b, 4 * i + 2), next = level_at_(a, b, 4 * i + 4);
      lit(0, p, here);
      lit(3, p, (here + middle) >> 1);
      lit(6, p, middle);
      lit(9, p, (middle + next) >> 1);
      here = next;
    }
  }
}

}  // namespace koi
}  // namespace megazillo
