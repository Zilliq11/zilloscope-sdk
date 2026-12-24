#pragma once
// Drawing kit of the effects, ported from the animation lab of Megazillo (design/animations/ in Megazillo's original
// repository) so that its animations port line by line: the same pixel helpers (set, saturating add, per-channel max), Bresenham line,
// midpoint circles, string sprites with palettes, gradient tables, the 256-step sine table and the 5x7 font.
// Everything works on the RGB888 buffer of a Canvas, or on a one-byte mask for text.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <type_traits>
#include <vector>

#include "../zilloscope/params.h"
#include "../zilloscope_gfx/canvas.h"
#include "../zilloscope_gfx/rng.h"

namespace zilloscope {
namespace fx {

// std::floor without its library call, slow on the ESP32 (the effects call it for every sample): the same float for
// every input. A float of magnitude 2^23 or more is already whole, and comes back as it is, as do NaN and infinities;
// a whole float too, which keeps the sign of a zero.
inline float floor(float v) {
  if (!(std::fabs(v) < 8388608.0f))
    return v;
  const float t = float(int(v));  // toward zero
  return t == v ? v : t > v ? t - 1 : t;
}

// 256 steps per turn, as isin()/icos() of the lab.
extern const float kSineTable[256];
inline float isin(int a) { return kSineTable[a & 255]; }
inline float icos(int a) { return kSineTable[(a + 64) & 255]; }
int8_t isin8(int a);  // -127..127
// The sine at a fractional angle in table steps (256 per turn): the table read between its steps, in float.
inline float wave(float a) {
  const float a0 = floor(a);
  const int i = int(a0);
  return isin(i) + (isin(i + 1) - isin(i)) * (a - a0);
}
// Sine and cosine of a fraction of a turn, phase / period (phase taken modulo period), interpolated linearly between
// the 256 steps of the table (error under 1e-4). Unlike std::sin, the same float on the device and in WebAssembly;
// and exact however long a time phase grows, where a float of milliseconds (now_ms / 1500.0f) loses its fraction.
// E.g. sin(now_ms / 1500.0f), a period of 2 pi x 1500 ms: sin_phase(now_ms, 9425).
float sin_phase(uint64_t phase, uint32_t period);  // a 64-bit time: no wrap
float cos_phase(uint64_t phase, uint32_t period);

// The lab's (now * num / den) | 0 on a millisecond time, exact for any uptime (no float rounding of large times).
inline uint32_t tmul(uint64_t now_ms, uint32_t num, uint32_t den) { return uint32_t(now_ms * num / den); }

// std::min and std::max of two integers of different types, such as a uint32_t and an unsigned literal: uint32_t is
// unsigned long on the ESP32's Xtensa (ESP-IDF 5) but unsigned int on the PC and in WebAssembly, so std::min(t, 7000u)
// builds natively and fails for the device. Both of the same signedness (mixed, they would compare as unsigned); the
// result has the wider type, the value is std::min's.
template<typename A, typename B> constexpr std::common_type_t<A, B> min(A a, B b) {
  static_assert(std::is_integral_v<A> && std::is_integral_v<B> && std::is_signed_v<A> == std::is_signed_v<B>,
                "fx::min: two integers of the same signedness");
  using C = std::common_type_t<A, B>;
  return C(a) < C(b) ? C(a) : C(b);
}
template<typename A, typename B> constexpr std::common_type_t<A, B> max(A a, B b) {
  static_assert(std::is_integral_v<A> && std::is_integral_v<B> && std::is_signed_v<A> == std::is_signed_v<B>,
                "fx::max: two integers of the same signedness");
  using C = std::common_type_t<A, B>;
  return C(a) < C(b) ? C(b) : C(a);
}

// The lab's Math.round: halves round up (toward +infinity), also for negative values.
inline int round_js(float v) { return int(floor(v + 0.5f)); }
// A colour channel rounded once (round_js) and bounded to 0..255.
inline uint8_t channel(float v) { return uint8_t(std::clamp(round_js(v), 0, 255)); }

// An effect's `speed` option (registry.SPEED in its schema: 0.25 to 4), in thousandths and at least 1 (the test bench
// may send 0), and the effect's time at that speed: `now = pace_.at(elapsed_ms)`, in 64 bits.
class Pace {
 public:
  explicit Pace(const Params &params, const char *key = "speed", float fallback = 1.0f)
      : thousandths_(uint32_t(std::max(1L, std::lround(param_float(params, key, fallback) * 1000)))) {}
  uint64_t at(uint64_t elapsed_ms) const { return elapsed_ms * thousandths_ / 1000; }
  uint32_t thousandths() const { return thousandths_; }

 private:
  uint32_t thousandths_;
};

// Time as an angle: on the sine table (256 per turn), something turning once every `period_ms`; exact for any uptime.
inline int turn(uint64_t now_ms, uint32_t period_ms) { return int(uint64_t(now_ms % period_ms) * 256 / period_ms); }
constexpr float kUnits = 40.743665f;  // sine table steps per radian
// Radians to sine table units.
inline int units(float radians) { return round_js(radians * kUnits); }
// x - n * floor(x / n): a position in a looping world.
inline float wrapf(float x, float n) { return x - n * floor(x / n); }
// There and back between 0 and n: what bounces between two walls.
inline float bounce(float v, float n) {
  v = wrapf(v, 2 * n);
  return v < n ? v : 2 * n - v;
}
// The direction of (x, y) in sine table steps, [0, 256): 0 along x, 64 along y. The quick arctangent, a polynomial of
// two terms within a quarter of a step (0.36 degree), plain float operations: the same float everywhere, where
// std::atan2 is not. 0 for the null vector.
inline float turn_of(float x, float y) {
  const float ax = std::fabs(x), ay = std::fabs(y), high = std::max(ax, ay), low = std::min(ax, ay);
  if (high == 0)
    return 0;
  const float t = low / high;
  float turn = 256 * t * (0.154763f - 0.030544f * t * t);
  if (ay > ax)
    turn = 64 - turn;
  if (x < 0)
    turn = 128 - turn;
  return y < 0 ? 256 - turn : turn;
}
// The same direction from -128 to 128, negative for y < 0: the fine arctangent, a polynomial of five terms within
// 0.001 step, for what steers a game or fills a table made ahead. 0 for the null vector.
inline float angle_of(float x, float y) {
  const float wide = std::fabs(x), high = std::fabs(y), most = wide > high ? wide : high;
  if (!(most > 0))
    return 0;
  const float t = (wide > high ? high : wide) / most, q = t * t;
  float a = t * (40.738205f + q * (-13.457612f + q * (7.339605f + q * (-3.468630f + q * 0.848898f))));
  if (high > wide)
    a = 64 - a;
  if (x < 0)
    a = 128 - a;
  return y < 0 ? -a : a;
}

// Four bytes at once, at an address multiple of 4: one instruction on the ESP32. Not std::memcpy: ESP-IDF's stays a
// real call there, even for four bytes.
#if defined(__GNUC__)
typedef uint32_t __attribute__((__may_alias__)) Bytes4;
inline uint32_t load4(const uint8_t *p) { return *reinterpret_cast<const Bytes4 *>(p); }
inline void store4(uint8_t *p, uint32_t v) { *reinterpret_cast<Bytes4 *>(p) = v; }
#else
inline uint32_t load4(const uint8_t *p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
inline void store4(uint8_t *p, uint32_t v) { std::memcpy(p, &v, 4); }
#endif

// The smooth step 3t^2 - 2t^3 of t in [0, 1].
inline float smoothstep(float t) { return t * t * (3 - 2 * t); }
// The same of v between a and b: 0 up to a, 1 from b.
inline float smoothstep(float a, float b, float v) {
  const float t = std::clamp((v - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3 - 2 * t);
}
// The smooth step of any t: 0 before 0, 1 after 1.
inline float ease(float t) { return smoothstep(std::clamp(t, 0.0f, 1.0f)); }

// e^-x for x >= 0, the same float everywhere, where std::exp is not: a table for the whole part, a polynomial for the
// rest, within a quarter of a percent. 1 for a negative x, 0 from 8.
inline float decay(float x) {
  static constexpr float kWhole[] = {1.0f,        0.36787944f,  0.13533528f,  0.04978707f,
                              0.01831564f, 0.006737947f, 0.002478752f, 0.000911882f};
  if (!(x > 0))
    return 1;
  if (x >= 8)
    return 0;
  const int whole = int(x);
  const float f = x - float(whole);
  return kWhole[whole] * (1 - f * (1 - f * (0.5f - f * (0.16666667f - f * (0.04166667f - f * 0.008f)))));
}

// A colour in floats, 0 to 255 a channel, not rounded yet: what is mixed before it is drawn.
struct Colorf {
  float r, g, b;
};
// Hue (in turns, any), saturation and value (0 to 1) to a colour.
inline Colorf hsvf(float h, float s, float v) {
  h -= floor(h);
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

// A colour in one word, in the order of the canvas's bytes (red the lowest): a product then works out red and blue at
// once, and a table of colours is read in one load.
constexpr uint32_t word(Rgb c) { return uint32_t(c.r) | uint32_t(c.g) << 8 | uint32_t(c.b) << 16; }
constexpr uint32_t word(int r, int g, int b) { return uint32_t(r) | uint32_t(g) << 8 | uint32_t(b) << 16; }
constexpr Rgb color_of(uint32_t word) { return Rgb(uint8_t(word), uint8_t(word >> 8), uint8_t(word >> 16)); }
// The three bytes of a pixel.
inline void write(uint8_t *q, uint32_t word) {
  q[0] = uint8_t(word);
  q[1] = uint8_t(word >> 8);
  q[2] = uint8_t(word >> 16);
}
// Between two such colours, k 256ths of the second (0 to 256). a * 256 + (b - a) * k is a * (256 - k) + b * k with
// one product less: what a channel borrows from its neighbour in the difference is given back by the sum.
inline uint32_t between(uint32_t a, uint32_t b, uint32_t k) {
  const uint32_t red_blue = a & 0xFF00FF, green = a >> 8 & 255;
  return ((red_blue * 256 + ((b & 0xFF00FF) - red_blue) * k) >> 8 & 0xFF00FF) |
         ((green * 256 + ((b >> 8 & 255) - green) * k) & 0xFF00);
}

// Angle reached after `now` ms turning at `rate` thousandths of a table step per second, kept within one turn as whole
// thousandths of a step: exact whatever the time (an argument of isin / wave).
inline float table_phase(uint64_t now, uint64_t rate) { return float(now * rate / 1000 % 256000) / 1000.0f; }

// Integer in [0, n) as an int (the lab's rng.below, for signed arithmetic).
inline int below(Rng &rng, int n) { return int(rng.below(uint32_t(n))); }

// Float in [low, high), from one draw of the generator (the lab's rng.range). In float, the 128 largest draws round
// to 1: they are kept just below it, so that int(rangef(rng, 0, n)) is never n (the other draws are unchanged).
inline float rangef(Rng &rng, float low, float high) {
  float unit = rng.next() / 4294967296.0f;
  if (unit >= 1.0f)
    unit = 0x1.fffffep-1f;  // the largest float below 1
  return low + unit * (high - low);
}

// Gradient table of n colours from stops {position 0..1, r, g, b}.
struct Stop {
  float pos;
  uint8_t r, g, b;
};
std::vector<uint8_t> gradient(std::initializer_list<Stop> stops, int n);

// String rows + one colour per key; '.' is transparent.
struct Sprite {
  int w{0}, h{0};
  std::vector<uint8_t> data;     // 0 = transparent, else palette index + 1
  std::vector<uint8_t> palette;  // RGB triplets
  std::vector<char> keys;
};
struct Key {
  char key;
  uint8_t r, g, b;
};
Sprite make_sprite(std::initializer_list<const char *> rows, std::initializer_list<Key> colors);
// Same keys, some colours replaced (colour variants).
std::vector<uint8_t> make_palette(const Sprite &sprite, std::initializer_list<Key> colors);

// How a pixel meets the one already there: replaced, added (saturating), or the brighter of each channel.
enum class Blend : uint8_t { SET, ADD, MAX };

// The framebuffer of a canvas, with the lab's helpers. Coordinates are rounded down like the lab's "| 0"; colour
// channels outside 0..255 are clamped.
class Fb {
 public:
  explicit Fb(Canvas &canvas) : p_(canvas.data()), w_(canvas.width()), h_(canvas.height()) {}
  // Any RGB888 buffer of w x h pixels (static backgrounds built once).
  Fb(uint8_t *pixels, int w, int h) : p_(pixels), w_(w), h_(h) {}
  uint8_t *data() { return p_; }
  int width() const { return w_; }
  int height() const { return h_; }
  int size() const { return w_ * h_ * 3; }

  void fill(uint8_t v);
  void set(float x, float y, int r, int g, int b) {
    if (uint8_t *q = at_(x, y)) {
      q[0] = clamp_(r);
      q[1] = clamp_(g);
      q[2] = clamp_(b);
    }
  }
  void add(float x, float y, int r, int g, int b) {
    if (uint8_t *q = at_(x, y)) {
      q[0] = clamp_(q[0] + r);
      q[1] = clamp_(q[1] + g);
      q[2] = clamp_(q[2] + b);
    }
  }
  void max(float x, float y, int r, int g, int b) {
    if (uint8_t *q = at_(x, y)) {
      if (r > q[0])
        q[0] = clamp_(r);
      if (g > q[1])
        q[1] = clamp_(g);
      if (b > q[2])
        q[2] = clamp_(b);
    }
  }
  void plot(float x, float y, int r, int g, int b, Blend blend) {
    if (blend == Blend::ADD)
      add(x, y, r, g, b);
    else if (blend == Blend::MAX)
      max(x, y, r, g, b);
    else
      set(x, y, r, g, b);
  }
  void fill_rect(float x, float y, float w, float h, int r, int g, int b);
  // Rounded to the nearest pixel; a line stops after 512 pixels.
  void line(float x0, float y0, float x1, float y1, int r, int g, int b, Blend blend);
  void circle(float cx, float cy, int rad, int r, int g, int b, Blend blend);
  void fill_circle(float cx, float cy, int rad, int r, int g, int b, Blend blend);
  void blit(const Sprite &sprite, float x, float y, bool flip_x = false, const uint8_t *palette = nullptr);
  void blit_scaled(const Sprite &sprite, float x, float y, int dw, int dh, bool flip_x = false,
                   const uint8_t *palette = nullptr);
  // 5x7 font, 6 px advance, scale sx x sy. Returns x after the last advance (the lab's drawText).
  int text(float x, float y, const char *str, int r, int g, int b, int sx = 1, int sy = 0);

 private:
  // The pixel at (x, y) truncated, nullptr outside (compared as floats: -0.5 is outside, as in the lab). Written so
  // that a coordinate that is not a number (an effect's division by zero) is outside too: every comparison with NaN
  // is false, and int(NaN) would point anywhere.
  uint8_t *at_(float x, float y) {
    if (!(x >= 0 && y >= 0 && x < w_ && y < h_))
      return nullptr;
    return p_ + (int(y) * w_ + int(x)) * 3;
  }
  static uint8_t clamp_(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

  uint8_t *p_;
  int w_, h_;
};

// Text into a one-byte mask (value written = v), as the lab's drawText with channels = 1.
int mask_text(uint8_t *mask, int w, int h, float x, float y, const char *str, uint8_t v, int sx = 1, int sy = 0);
int text_width(const char *str, int sx = 1);

}  // namespace fx
}  // namespace zilloscope
