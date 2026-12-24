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

void draw_ice(Band &pen, const uint8_t *ice) {
  static_assert(kWidth % 4 == 0, "read by words");
  for (int y = pen.top(); y < pen.bottom(); y++) {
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
    levels_[i] = over > 0 ? uint8_t(fx::round_js(over * over / kPeak * 255)) : uint8_t(0);
  }
  for (int i = 0; i < 256; i++) {
    across_[i] = int16_t(3 * fx::round_js(kAcross * fx::isin(i)));
    down_[i] = int16_t(3 * kBedWidth * fx::round_js(kDown * fx::isin(i)));
  }
}

void Waves::at(float t, float day) {
  // 0.25 by night. Rounded once, here: a level is a whole part of a channel at most.
  const float strength = kPeak * (0.25f + day) / 255;
  if (strength != strength_)  // the same most of the time
    for (int i = 0; i < 256; i++) {
      const float k = float(i) * strength;
      light_[i] = uint32_t(fx::channel(float(kWaveLight.r) * k)) | uint32_t(fx::channel(float(kWaveLight.g) * k)) << 8 |
                  uint32_t(fx::channel(float(kWaveLight.b) * k)) << 16;
    }
  strength_ = strength;
  const auto angles = [](float first, float second) { return uint32_t(angle(first)) | uint32_t(angle(second)) << 16; };
  for (int y = 0; y < kHeight; y++) {
    const float v = float(y);
    rows_[y] = angles(30 * fx::wave(v * 4.7f - t * 0.9f), v * 8.1f - t * 1.3f);
    bend_rows_[y] = angles(v * 9 + t * 2.3f, 16 * fx::isin(y * 5));
  }
  for (int x = 0; x <= kWidth; x++) {
    const float u = float(x);
    columns_[x] = angles(u * 4.3f + t * 1.6f, 34 * fx::wave(u * 2.9f + t * 0.7f));
  }
  for (int i = 0; i < kWidth / 4; i++) {
    const float u = float(4 * i);
    bend_columns_[i] = angles(20 * fx::wave(u * 3 + t), u * 7 - t * 1.9f);
  }
}

// The lines of light along a row, ready to be added to it: three words for four pixels, as on the canvas. They are wide:
// their level is worked out every two pixels, and it is the mean of them in between.
// Two loops for a row, this one and the bed's: in a single one, the chip runs out of registers.
void Waves::take_lines_(int y, uint32_t *lines) const {
  const uint32_t row = rows_[y], row_second = row & kSecond;
  const uint32_t *column = columns_, *const light = light_;
  int here = level_(*column, row, row_second);
  for (int i = 0; i < kWidth / 4; i++, lines += 3) {
    const int middle = level_(column[2], row, row_second), next = level_(column[4], row, row_second), before = here;
    column += 4;
    here = next;
    if (!(before | middle | next)) {  // in the dark, half of the time
      lines[0] = lines[1] = lines[2] = 0;
      continue;
    }
    const uint32_t l0 = light[before], l1 = light[(before + middle) >> 1], l2 = light[middle],
                   l3 = light[(middle + next) >> 1];
    lines[0] = l0 | l1 << 24;
    lines[1] = l1 >> 8 | l2 << 16;
    lines[2] = l2 >> 16 | l3 << 8;
  }
}

namespace {

// The word that starts `bits` after the start of the first of two that follow each other: 0 to 24.
inline uint32_t join(uint32_t first, uint32_t second, uint32_t bits) {
  bits &= 31;
  return bits ? first >> bits | second << (32 - bits) : first;
}

}  // namespace

// Four pixels side by side come from the same place of the bed: the waves bend it by whole pixels, over many of them. The
// bed is read by words, from any byte, and the light is added to four channels at once: no sum goes over 255.
void Waves::draw_bed(Band &pen, const uint8_t *bed) const {
  uint32_t lines[kWidth / 4 * 3];
  uint8_t *q = pen.row(pen.top());
  for (int y = pen.top(); y < pen.bottom(); y++) {
    take_lines_(y, lines);
    const uint8_t *from = bed + ((y + 1) * kBedWidth + 1) * 3;
    const uint32_t *line = lines;
    const uint32_t row = bend_rows_[y], row_second = row & kSecond;
    const uint32_t *column = bend_columns_;
    const int16_t *const to_side = across_, *const to_row = down_;
    for (int i = 0; i < kWidth / 4; i++, from += 12, q += 12, line += 3) {
      const uint32_t angles = *column++;
      const uint8_t *p = from + to_side[(angles + row) >> 8 & 255] + to_row[(angles + row_second) >> 24];
      const uint32_t past = uint32_t(reinterpret_cast<uintptr_t>(p)) & 3, bits = past * 8;
      p -= past;
      const uint32_t w0 = fx::load4(p), w1 = fx::load4(p + 4), w2 = fx::load4(p + 8), w3 = fx::load4(p + 12);
      fx::store4(q, join(w0, w1, bits) + line[0]);
      fx::store4(q + 4, join(w1, w2, bits) + line[1]);
      fx::store4(q + 8, join(w2, w3, bits) + line[2]);
    }
  }
}

}  // namespace koi
}  // namespace megazillo
