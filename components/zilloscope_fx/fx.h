#pragma once
// The effects' kit: the maths that give the same float on the device, natively and in WebAssembly (the 256-step sine
// table, the arctangents, e^-x), the time of an effect, colours in floats and in one word, gradient tables and the
// 5 x 7 font. It began as a port of Megazillo's animation lab (design/animations/ in its original repository), so that
// its animations port line by line. What draws is the pen (pen.h): on the RGB888 bytes of a canvas.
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
#include "mini_font.h"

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

// std::sqrt (of 0 or more) and a / b without their library calls, for the inner loops: the same float for every input.
// The FPU of the ESP32 and of the ESP32-S3 has no instruction for them, but the steps of a sequence that ends exactly
// rounded (Xtensa ISA). The compiler leaves it behind a call (sqrtf, __divsf3), and no float register is kept across a
// call: all that a loop holds in them goes to the stack and back.
#if defined(__XTENSA__) && !defined(__XTENSA_SOFT_FLOAT__)
inline float sqrt(float v) {
  float root, a, b, c, d, e, f;
  asm("sqrt0.s %[a], %[v]\n const.s %[b], 0\n maddn.s %[b], %[a], %[a]\n nexp01.s %[c], %[v]\n"
      "const.s %[root], 3\n addexp.s %[c], %[root]\n maddn.s %[root], %[b], %[c]\n nexp01.s %[b], %[v]\n"
      "neg.s %[d], %[b]\n maddn.s %[a], %[root], %[a]\n const.s %[root], 0\n const.s %[e], 0\n"
      "const.s %[f], 0\n maddn.s %[root], %[d], %[a]\n maddn.s %[e], %[a], %[c]\n const.s %[c], 3\n"
      "maddn.s %[f], %[c], %[a]\n maddn.s %[b], %[root], %[root]\n maddn.s %[c], %[e], %[a]\n neg.s %[a], %[f]\n"
      "maddn.s %[root], %[b], %[a]\n maddn.s %[f], %[c], %[f]\n mksadj.s %[a], %[v]\n nexp01.s %[v], %[v]\n"
      "maddn.s %[v], %[root], %[root]\n neg.s %[b], %[f]\n addexpm.s %[root], %[a]\n addexp.s %[b], %[a]\n"
      "divn.s %[root], %[v], %[b]"
      : [root] "=&f"(root), [v] "+f"(v), [a] "=&f"(a), [b] "=&f"(b), [c] "=&f"(c), [d] "=&f"(d), [e] "=&f"(e),
        [f] "=&f"(f));
  return root;
}
inline float divide(float n, float by) {
  float ratio, a, b, c, d, e, f;
  asm("div0.s %[a], %[by]\n nexp01.s %[b], %[by]\n const.s %[c], 1\n maddn.s %[c], %[b], %[a]\n"
      "mov.s %[d], %[a]\n mov.s %[e], %[by]\n nexp01.s %[by], %[n]\n maddn.s %[d], %[c], %[d]\n"
      "const.s %[c], 1\n const.s %[ratio], 0\n neg.s %[f], %[by]\n maddn.s %[c], %[b], %[d]\n"
      "maddn.s %[ratio], %[f], %[a]\n mkdadj.s %[e], %[n]\n maddn.s %[d], %[c], %[d]\n maddn.s %[f], %[b], %[ratio]\n"
      "const.s %[a], 1\n maddn.s %[a], %[b], %[d]\n maddn.s %[ratio], %[f], %[d]\n neg.s %[by], %[by]\n"
      "maddn.s %[d], %[a], %[d]\n maddn.s %[by], %[b], %[ratio]\n addexpm.s %[ratio], %[e]\n addexp.s %[d], %[e]\n"
      "divn.s %[ratio], %[by], %[d]"
      : [ratio] "=&f"(ratio), [by] "+f"(by), [a] "=&f"(a), [b] "=&f"(b), [c] "=&f"(c), [d] "=&f"(d), [e] "=&f"(e),
        [f] "=&f"(f)
      : [n] "f"(n));
  return ratio;
}
#else
inline float sqrt(float v) { return std::sqrt(v); }
inline float divide(float n, float by) { return n / by; }
#endif

inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
// From a (t = 0) to b (t = 1), and beyond.
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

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
inline float cowave(float a) { return wave(a + 64); }  // the cosine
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

// How a pixel meets the one already there: replaced, added (saturating), or the brighter of each channel.
enum class Blend : uint8_t { SET, ADD, MAX };

// The glyph of a character in the 5 x 7 font (mini_font.h), lower case as upper case; -1 for none.
int glyph_index(char c);
// The pixels of a text in the 5 x 7 font, 6 px advance, each font pixel sx x sy (sy 0: as sx): put(x, y) for each, on
// any surface. The pen is rounded to the nearest pixel. Returns x after the last advance (the lab's drawText).
template<typename Put> int text_pixels(float x, float y, const char *str, int sx, int sy, Put put) {
  if (sx < 1)
    sx = 1;
  if (sy < 1)
    sy = sx;
  const int x0 = round_js(x), y0 = round_js(y);
  int cx = x0;
  for (const char *s = str; *s; s++) {
    const int gi = glyph_index(*s);
    if (gi > 0) {
      for (int row = 0; row < 7; row++) {
        const uint8_t bits = MINI_FONT_DATA[gi * 7 + row];
        if (!bits)
          continue;
        for (int col = 0; col < 5; col++) {
          if (!(bits & (16 >> col)))
            continue;
          for (int yy = 0; yy < sy; yy++)
            for (int xx = 0; xx < sx; xx++)
              put(cx + col * sx + xx, y0 + row * sy + yy);
        }
      }
    }
    cx += 6 * sx;
  }
  return cx;
}

// Text into a one-byte mask (value written = v), as the lab's drawText with channels = 1.
int mask_text(uint8_t *mask, int w, int h, float x, float y, const char *str, uint8_t v, int sx = 1, int sy = 0);
int text_width(const char *str, int sx = 1);

}  // namespace fx
}  // namespace zilloscope
