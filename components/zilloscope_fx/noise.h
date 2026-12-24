#pragma once
// Smooth noise for the textures and the slow motions of the effects: draws on a grid of whole coordinates, joined by
// smooth steps. In floats, from any draw (a row at once, or read along a row); and in whole numbers, 0 to 255, on a
// lattice of bytes, for what is read at every step. Plain float operations and integers: the same values on the
// device, natively and in WebAssembly.
#include <algorithm>
#include <cstdint>

#include "fx.h"

// A loop over points or pixels that is a function, and stays one: inserted in the middle of a longer function, on the
// ESP32-S3, its variables may no longer fit in the registers, and every turn then reads them again from the stack
// (PERFORMANCE.md). The lattice's loops are kept out of line as Megazillo's storm had them before they came here: the
// chip's code for them is the same, byte for byte but one. Not measured to matter there.
#if defined(__GNUC__)
#define ZILLOSCOPE_FX_OUT_OF_LINE __attribute__((noinline))
#else
#define ZILLOSCOPE_FX_OUT_OF_LINE
#endif

namespace zilloscope {
namespace fx {

// ======================= in floats =======================
//
// draw(column, row) gives the draw of a point of the grid, any float: fx::unit(seed, column, row) (cycles.h), or the
// effect's own. Between four points, the noise goes smoothly from one draw to the other.

// A row of noise: `count` values, at x, x + dx, x + 2 dx... of the row y of the grid (x and y from 0, dx up to 1). The
// draws are taken once a cell, not once a value.
template<typename Draw> void noise_row(float *out, int count, float x, float dx, float y, const Draw &draw) {
  const int row = int(y);
  const float down = smoothstep(y - float(row));
  const auto edge = [&](int column) {
    const float above = draw(column, row), below = draw(column, row + 1);
    return above + (below - above) * down;
  };
  int column = int(x);
  float left = edge(column), right = edge(column + 1);
  for (int i = 0; i < count;) {
    // A loop for each column: with a test in a single loop, GCC works out an edge for every value
    for (float at; i < count && int(at = x + float(i) * dx) == column; i++)
      out[i] = left + (right - left) * smoothstep(at - float(column));
    left = right;
    right = edge(++column + 1);
  }
}

// The same noise read at any x along the row y, one place after the other (below 0 too): the cells it is between are
// kept from a read to the next. noise_row() gives the same floats at the same places.
template<typename Draw> class NoiseCursor {
 public:
  NoiseCursor(float y, Draw draw) : draw_(draw), row_(whole_(y)), down_(smoothstep(y - float(row_))) {}
  float at(float x) {
    const int cell = whole_(x);
    if (cell != cell_ || !begun_) {
      left_ = begun_ && cell == cell_ + 1 ? right_ : corner_(cell);
      right_ = corner_(cell + 1);
      cell_ = cell;
      begun_ = true;
    }
    return left_ + (right_ - left_) * smoothstep(x - float(cell));
  }

 private:
  static int whole_(float v) {  // rounded down, without a branch
    const int whole = int(v);
    return whole - int(float(whole) > v);
  }
  float corner_(int cell) const {
    const float top = draw_(cell, row_);
    return top + (draw_(cell, row_ + 1) - top) * down_;
  }
  Draw draw_;
  int row_, cell_{0};
  bool begun_{false};
  float down_, left_{0}, right_{0};
};

// ======================= in whole numbers =======================
//
// Random bytes on a lattice of 64 x 64 points, 0 to 255, joined smoothly. It comes back after 64 points. `kind`:
// another noise for each number, all from the same lattice.

struct NoiseLattice {
  uint8_t at[64 * 64];
};
constexpr NoiseLattice make_noise_lattice() {
  NoiseLattice lattice{};
  for (uint32_t i = 0; i < 64 * 64; i++) {
    uint32_t h = (i + 1) * 0x9e3779b1u;
    h = (h ^ (h >> 15)) * 0x85ebca6bu;
    h = (h ^ (h >> 13)) * 0xc2b2ae35u;
    lattice.at[i] = uint8_t(h ^ (h >> 16));
  }
  return lattice;
}
inline constexpr NoiseLattice kNoiseLattice = make_noise_lattice();

// The row y of a noise, read at any x.
struct LatticeRow {
  const uint8_t *points;
  int shift;
  LatticeRow(int kind, int y) : points(kNoiseLattice.at + ((y + 29 * kind) & 63) * 64), shift(17 * kind) {}
  int operator[](int x) const { return points[(x + shift) & 63]; }
};

// The smooth step of t in [0, 1], in 256ths, 255 at most.
inline int smooth256(float t) { return std::min(255, int(smoothstep(t) * 256)); }

// The noise at (x, y) of the lattice.
ZILLOSCOPE_FX_OUT_OF_LINE inline int lattice_noise(int kind, float x, float y) {
  const float left = floor(x), above = floor(y);
  const int i = int(left), u = smooth256(x - left), v = smooth256(y - above);
  const LatticeRow top(kind, int(above)), under(kind, int(above) + 1);
  const int a = top[i] * 256 + (top[i + 1] - top[i]) * u, b = under[i] * 256 + (under[i + 1] - under[i]) * u;
  return (a * 256 + (b - a) * v) >> 16;
}

// The same for the W columns of a display at once, row by row: where each column falls between two points is worked
// out here, once.
template<int W> class LatticeColumns {
 public:
  // The column x is at x / wide + from. `wide` is 3 at least.
  ZILLOSCOPE_FX_OUT_OF_LINE explicit LatticeColumns(float wide, float from = 0) {
    const float step = 1 / wide;
    first_ = int(floor(from));
    from -= float(first_);
    for (int x = 0; x < W; x++) {
      const float at = float(x) * step + from;
      const int point = int(at);
      point_[x] = uint8_t(point);
      part_[x] = uint8_t(smooth256(at - float(point)));
    }
  }
  // The noise of each column, at the row y of the lattice.
  ZILLOSCOPE_FX_OUT_OF_LINE void row(uint8_t *out, int kind, float y) const {
    const float above = floor(y);
    const int v = smooth256(y - above);
    const LatticeRow top(kind, int(above)), under(kind, int(above) + 1);
    int points[kPoints];
    const int count = point_[W - 1] + 2;
    for (int i = 0; i < count; i++) {
      const int a = top[first_ + i];
      points[i] = a * 256 + (under[first_ + i] - a) * v;
    }
    for (int x = 0; x < W; x++) {
      const int *point = points + point_[x];
      out[x] = uint8_t((point[0] * 256 + (point[1] - point[0]) * part_[x]) >> 16);
    }
  }

 private:
  static constexpr int kPoints = W / 3 + 3;
  int first_;          // the point of the lattice on the left of the column 0
  uint8_t point_[W];   // from that one, the one on the left of each column
  uint8_t part_[W];    // and how much of the next one it takes, in 256ths
};

}  // namespace fx
}  // namespace zilloscope
