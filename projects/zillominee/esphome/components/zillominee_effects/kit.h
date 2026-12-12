#pragma once
// Drawing kit of the Zillominee's stateless effects (aquarium, sapin and the others): time as angles on the core's sine table, hashes,
// a float RGB frame blended then rounded once, and string sprites. Only integer arithmetic, hashes, fx::isin and plain
// float operations, so the device and its WebAssembly mirrors draw the same pixels.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "../zilloscope_fx/fx.h"
#include "../zilloscope_gfx/canvas.h"

namespace zillominee {
namespace kit {

using zilloscope::Canvas;
namespace fx = zilloscope::fx;

// ---- time and periodic motion ----

// turn (an angle on the sine table of something turning once a period), units (radians to table steps), wrapf (a
// position in a looping world): the core's (fx.h).
using fx::kUnits;
using fx::turn;
using fx::units;
using fx::wrapf;
inline float sine(int a) { return fx::isin(a); }
inline float cosine(int a) { return fx::icos(a); }
// The sine at a fractional angle: the table, read between its steps.
inline float wave(float a) { return fx::wave(a); }
inline int wrapi(int x, int n) { return ((x % n) + n) % n; }

// Direction of (x, y) in turns, [0, 1): an arctangent by a polynomial (within 0.001 turn), plain float operations.
inline float turn_of(float x, float y) {
  const float ax = std::fabs(x), ay = std::fabs(y), hi = std::max(ax, ay), lo = std::min(ax, ay);
  if (hi == 0)
    return 0;
  const float t = lo / hi;
  float a = t * (0.154763f - 0.030544f * t * t);
  if (ay > ax)
    a = 0.25f - a;
  if (x < 0)
    a = 0.5f - a;
  if (y < 0)
    a = 1 - a;
  return a;
}

// ---- the Zillominee palette ----

// Its original line of colours, the same in its effects and its screens (zillominee_screens/style.h).
constexpr uint32_t kPaletteHex[] = {0xa271ff, 0xff61b2, 0x61d3e3, 0x71e392, 0xebd320, 0xff7930, 0xa23000};
constexpr int kPaletteSize = sizeof(kPaletteHex) / sizeof(kPaletteHex[0]);

// ---- hashing ----

inline uint32_t hash(int x, int y) {
  uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
inline float hashf(int x, int y) { return float(hash(x, y) >> 8) / 16777216.0f; }  // [0, 1), exact in a float

// ---- colours and the frame ----

struct Color {
  float r, g, b;
};
constexpr Color rgb(int r, int g, int b) { return {float(r), float(g), float(b)}; }
constexpr Color rgb(uint32_t hex) { return rgb(int(hex >> 16), int(hex >> 8 & 0xff), int(hex & 0xff)); }
// The palette as colours of the float frame.
constexpr Color kPalette[] = {rgb(kPaletteHex[0]), rgb(kPaletteHex[1]), rgb(kPaletteHex[2]), rgb(kPaletteHex[3]),
                              rgb(kPaletteHex[4]), rgb(kPaletteHex[5]), rgb(kPaletteHex[6])};
inline Color mix(const Color &a, const Color &b, float f) {
  return {a.r + (b.r - a.r) * f, a.g + (b.g - a.g) * f, a.b + (b.b - a.b) * f};
}

// A gradient by stops: `at` rising from 0 to 1; v is clamped to 0..1, mixed linearly between the two stops around it.
struct Stop {
  float at;
  Color c;
};
template <size_t N> Color gradient(const Stop (&stops)[N], float v) {
  v = std::clamp(v, 0.0f, 1.0f);
  for (size_t i = 1; i < N; i++)
    if (v <= stops[i].at)
      return mix(stops[i - 1].c, stops[i].c, (v - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
  return stops[N - 1].c;
}

// Hue (turns), saturation and value (0 to 1) to a colour, in floats.
inline Color hsvf(float h, float s, float v) {
  h -= fx::floor(h);
  const float h6 = h * 6;
  const int i = std::min(5, int(h6));
  const float f = h6 - float(i), V = v * 255, p = V * (1 - s), q = V * (1 - f * s), t = V * (1 - (1 - f) * s);
  switch (i) {
    case 0: return {V, t, p};
    case 1: return {q, V, p};
    case 2: return {p, V, t};
    case 3: return {p, q, V};
    case 4: return {t, p, V};
    default: return {V, p, q};
  }
}

class Frame {
 public:
  Frame(std::vector<float> &light, int w, int h) : d_(light.data()), w_(w), h_(h) {}
  int width() const { return w_; }
  void put(int x, int y, const Color &c) {
    float *p = d_ + (y * w_ + x) * 3;
    p[0] = c.r, p[1] = c.g, p[2] = c.b;
  }
  void set(float x, float y, const Color &c) { mix(x, y, c, 1); }
  void mix(float x, float y, const Color &c, float a) {
    float *p = at_(x, y);
    if (p == nullptr || a <= 0)
      return;
    a = std::min(1.0f, a);
    p[0] += (c.r - p[0]) * a, p[1] += (c.g - p[1]) * a, p[2] += (c.b - p[2]) * a;
  }
  void add(float x, float y, const Color &c, float a) {
    float *p = at_(x, y);
    if (p == nullptr)
      return;
    p[0] += c.r * a, p[1] += c.g * a, p[2] += c.b * a;
  }
  void out(Canvas &canvas) const {
    uint8_t *o = canvas.data();
    for (int i = 0; i < w_ * h_ * 3; i++)
      o[i] = uint8_t(std::clamp(fx::round_js(d_[i]), 0, 255));
  }

 private:
  // The pixel at (x, y) rounded as fx::round_js, nullptr outside. Bounded before the conversion, on the same float
  // that round_js rounds: a coordinate that is not finite (NaN, an infinity) is outside, where int() of it differs
  // between the ESP32, the PC and WebAssembly.
  float *at_(float x, float y) {
    const float rx = x + 0.5f, ry = y + 0.5f;
    if (!(rx >= 0 && rx < w_ && ry >= 0 && ry < h_))
      return nullptr;
    return d_ + (int(std::floor(ry)) * w_ + int(std::floor(rx))) * 3;
  }
  float *d_;
  int w_, h_;
};

// String rows, one colour per letter, '.' transparent; drawn facing right, or mirrored.
struct Key {
  char key;
  Color color;
};
inline void sprite(Frame &f, std::initializer_list<const char *> rows, std::initializer_list<Key> keys, float x, float y,
            bool left = false) {
  const int x0 = int(fx::floor(x)), y0 = int(fx::floor(y));
  int row = 0;
  for (const char *r : rows) {
    const int w = int(std::strlen(r));
    for (int col = 0; col < w; col++)
      for (const Key &k : keys)
        if (r[col] == k.key)
          f.set(float(x0 + (left ? w - 1 - col : col)), float(y0 + row), k.color);
    row++;
  }
}


}  // namespace kit
}  // namespace zillominee
