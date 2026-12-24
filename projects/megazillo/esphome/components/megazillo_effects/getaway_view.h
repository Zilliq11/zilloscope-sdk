#pragma once
// How the city of the getaway is seen (getaway.h): the eye above it, masks of the display, a bit per pixel, and the
// light of the hour and of the lamps, kept on a grid of a quarter of the pixels.
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "../zilloscope_gfx/color.h"

namespace megazillo {
namespace getaway {

inline constexpr int kWidth = 192, kHeight = 64;

// ======================= whole pixels =======================

// Rounded down, for what is never far from the display: no test and no call.
inline int down(float v) { return int(v + 8192.0f) - 8192; }
// The first pixel whose middle is after an edge. From first(a) to first(b), without it: what is between a and b. Two
// shapes that share an edge leave no gap and do not overlap.
inline int first(float edge) { return down(edge + 0.5f); }
inline int first(float edge, int least, int most) { return std::clamp(first(edge), least, most); }

// Three bytes in a word: red first, as the canvas has them.
constexpr uint32_t packed(zilloscope::Rgb c) { return uint32_t(c.r) | uint32_t(c.g) << 8 | uint32_t(c.b) << 16; }
inline void write(uint8_t *q, uint32_t c) {
  q[0] = uint8_t(c);
  q[1] = uint8_t(c >> 8);
  q[2] = uint8_t(c >> 16);
}

// ======================= the eye =======================

// Above the middle of the display. What stands leans away from it: at a height z, everything is kHigh / (kHigh - z)
// times larger around the middle.
struct Eye {
  static constexpr float kHigh = 140;
  float x{0}, y{0};    // the ground under it
  float zoom{1};       // pixels of the display for one of the ground
  float per_pixel{1};  // the inverse

  void look(float at_x, float at_y, float scale) {
    x = at_x;
    y = at_y;
    zoom = scale;
    per_pixel = 1 / scale;
  }
  // A place of the ground on the display.
  float across(float at) const { return kWidth / 2 + (at - x) * zoom; }
  float along(float at) const { return kHeight / 2 + (at - y) * zoom; }
  // Whether something of this radius there may be seen.
  bool sees(float at_x, float at_y, float reach) const {
    const float dx = at_x - x, dy = at_y - y;
    return (dx < 0 ? -dx : dx) - reach < (kWidth / 2) * per_pixel &&
           (dy < 0 ? -dy : dy) - reach < (kHeight / 2) * per_pixel;
  }
};

// ======================= a bit per pixel =======================

class Mask {
 public:
  static constexpr int kWords = kWidth / 32;

  void clear() { std::memset(rows_, 0, sizeof(rows_)); }
  uint32_t *row(int y) { return rows_[y]; }
  const uint32_t *row(int y) const { return rows_[y]; }
  void set(int x, int y) { rows_[y][x >> 5] |= 1u << (x & 31); }
  // Columns `from` to `to`, without the last one; both on the display.
  void fill(int y, int from, int to) {
    each_word_(y, from, to, [](uint32_t &word, uint32_t bits) { word |= bits; });
  }
  void erase(int y, int from, int to) {
    each_word_(y, from, to, [](uint32_t &word, uint32_t bits) { word &= ~bits; });
  }

 private:
  template<typename Change> void each_word_(int y, int from, int to, const Change &change) {
    if (from >= to)
      return;
    const int last = (to - 1) >> 5;
    uint32_t bits = ~0u << (from & 31);
    for (int word = from >> 5; word < last; word++, bits = ~0u)
      change(rows_[y][word], bits);
    change(rows_[y][last], bits & (~0u >> (31 - ((to - 1) & 31))));
  }

  uint32_t rows_[kHeight][kWords];
};

// ======================= the light =======================

// The hour multiplies the picture, and lamps lift it around them. What shines by itself (a lit window) stays as it is:
// the mask `shining`.
class Light {
 public:
  static constexpr int kColumns = kWidth / 2, kRows = kHeight / 2;

  // A kind of lamp in this frame: how its light falls, (1 - d^2 / r^2)^2, by steps of the squared distance. Each step
  // holds the three colours in one word, in 64ths: 11 bits for red, 10 for green, 11 for blue. That is 16 times the
  // light of the day, which the lamps that meet somewhere do not reach.
  struct Lamp {
    static constexpr int kSteps = 64;
    uint32_t at[kSteps];
    int reach;         // squared, in 256ths of a square of the grid
    uint32_t inverse;  // 2^31 / reach
    int wide;          // 16ths of a square
  };
  // radius: pixels of the display. red, green, blue: at its middle, 1 for the light of the day.
  static Lamp lamp(float radius, float red, float green, float blue);

  // The light where there is no lamp, 1 for the day's.
  void begin(float red, float green, float blue);
  // A lamp there, in pixels of the display.
  void add(const Lamp &lamp, float x, float y);
  void apply(uint8_t *pixels, const Mask &shining) const;

 private:
  uint32_t squares_[kRows][kColumns];
  int first_row_, last_row_;  // those with some light
  int red_, green_, blue_;    // without any lamp, in 256ths
};

}  // namespace getaway
}  // namespace megazillo
