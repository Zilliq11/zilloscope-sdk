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
