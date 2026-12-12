#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "warp.h"

#include <algorithm>
#include <cmath>

#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

// ---- the 14 s cycle: depth per second, and depth travelled ----

constexpr float kCruise = 0.18f, kJump = 2.2f;
constexpr uint32_t kCycle = 14000;
constexpr uint64_t kMicro = 1000000;               // depth in millionths
constexpr uint64_t kPerCycle = 10196000;           // depth travelled in one cycle: 10.196
constexpr uint64_t kDepth = 950000;                // a star's depth goes from 1 down to 0.05

float smooth(float u) { return u * u * (3 - 2 * u); }
float smooth_area(float u) { return u * u * u - u * u * u * u / 2; }  // integral of smooth from 0 to u

float speed_at(uint32_t c) {
  if (c < 7000)
    return kCruise;
  if (c < 8800)
    return kCruise + (kJump - kCruise) * smooth(float(c - 7000) / 1800);
  if (c < 10800)
    return kJump;
  if (c < 12600)
    return kJump - (kJump - kCruise) * smooth(float(c - 10800) / 1800);
  return kCruise;
}

// Depth travelled since the cycle began: the speed's integral.
float travel_in(uint32_t c) {
  constexpr float r = kJump - kCruise;
  if (c < 7000)
    return kCruise * float(c) / 1000;
  float d = kCruise * 7;
  if (c < 8800)
    return d + kCruise * float(c - 7000) / 1000 + r * 1.8f * smooth_area(float(c - 7000) / 1800);
  d += kCruise * 1.8f + r * 0.9f;
  if (c < 10800)
    return d + kJump * float(c - 8800) / 1000;
  d += kJump * 2;
  if (c < 12600)
    return d + kJump * float(c - 10800) / 1000 - r * 1.8f * smooth_area(float(c - 10800) / 1800);
  d += kJump * 1.8f - r * 0.9f;
  return d + kCruise * float(c - 12600) / 1000;
}

// ---- drawing ----

// Additive, spread over the 2 x 2 LED around (x, y).
void soft_add(Frame &f, float x, float y, const Color &c, float a) {
  const float gx = x - 0.5f, gy = y - 0.5f, x0 = fx::floor(gx), y0 = fx::floor(gy), fx = gx - x0, fy = gy - y0;
  f.add(x0, y0, c, a * (1 - fx) * (1 - fy));
  f.add(x0 + 1, y0, c, a * fx * (1 - fy));
  f.add(x0, y0 + 1, c, a * (1 - fx) * fy);
  f.add(x0 + 1, y0 + 1, c, a * fx * fy);
}
// A soft line: a sample every third of a LED.
void soft_line(Frame &f, float x0, float y0, float x1, float y1, const Color &c) {
  const float dx = x1 - x0, dy = y1 - y0;
  const int n = std::max(1, int(std::ceil(std::sqrt(dx * dx + dy * dy) * 3)));
  for (int s = 0; s <= n; s++)
    soft_add(f, x0 + dx * float(s) / float(n), y0 + dy * float(s) / float(n), c, 1.0f / 3);
}

// 3 x 5 digits for the warp factor, read from the top left.
constexpr uint16_t kDigits[10] = {0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001111001111,
                                  0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001001001001,
                                  0b111101111101111, 0b111101111001111};
void digit(Frame &f, int d, int x, int y, const Color &c) {
  for (int k = 0; k < 15; k++)
    if (kDigits[d] & (1u << (14 - k)))
      f.set(float(x + k % 3), float(y + k / 3), c);
}

}  // namespace

WarpEffect::WarpEffect(const Params &params)
    : pace_(params),
      hud_(param_bool(params, "hud", true)),
      tunnel_(param_bool(params, "tunnel", false)),
      colors_(param_bool(params, "colors", false)) {}

void WarpEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = pace_.at(elapsed_ms);
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);
  const uint32_t c = uint32_t(now % kCycle);
  const float sp = speed_at(c), jump = (sp - kCruise) / (kJump - kCruise);
  const uint64_t travel = now / kCycle * kPerCycle + uint64_t(fx::floor(travel_in(c) * float(kMicro) + 0.5f));
  constexpr float F = 12;  // focal length, in LED
  const float cx = float(w) / 2, cy = float(h) / 2;

  const Color sky = jump > 0.05f ? Color{0, 14 * jump / 4, 14 * jump} : rgb(0, 0, 0);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      f.put(x, y, sky);

  // Tunnel: during the jump, eight rings rush past, blue to violet.
  if (tunnel_ && jump > 0.02f) {
    float radius[8], strength[8];
    Color ring[8];
    const float spin = float(now % 6283) / 1000 * kUnits;  // a radian per second
    for (int k = 0; k < 8; k++) {
      const float q = float((travel * 14 / 10 + uint64_t(k) * kMicro / 8) % kMicro) / float(kMicro);
      const float z = 1 - q * 0.95f;
      radius[k] = 0.7f * F / z;
      strength[k] = (1.05f - z) * jump * 0.8f;
      ring[k] = hsvf(0.6f + 0.12f * wave(float(k) * kUnits + spin), 0.8f, 1);
    }
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        const float dx = float(x) + 0.5f - cx, dy = (float(y) + 0.5f - cy) * 1.2f, d = std::sqrt(dx * dx + dy * dy);
        for (int k = 0; k < 8; k++) {
          const float a = std::max(0.0f, 1 - std::fabs(d - radius[k]) * 1.2f) * strength[k];
          if (a > 0)
            f.add(float(x), float(y), ring[k], a);
        }
      }
  }

  // Stars: each comes back, at a new place, every 0.95 of depth travelled.
  const int stars = hud_ ? 60 : 80;
  const float hue_turn = float(now % 20000) / 20000;  // colors: the rainbow turns once in 20 s
  for (int i = 0; i < stars; i++) {
    const uint64_t q = travel + uint64_t(hashf(i, 1) * float(kDepth));
    const int gen = int(q / kDepth);
    const float z = 1 - float(q % kDepth) / float(kMicro);
    float sx, sy;
    int k = 0;
    do {
      sx = (hashf(i * 31 + k, gen * 3 + 2) * 2 - 1) * 1.5f;
      sy = (hashf(i * 31 + k, gen * 3 + 3) * 2 - 1) * 1.05f;
      k++;
    } while (std::fabs(sx) < 0.06f && std::fabs(sy) < 0.06f);
    const float hx = cx + sx / z * F, hy = cy + sy / z * F;
    if (hx < -2 || hx > float(w + 2) || hy < -2 || hy > float(h + 2))
      continue;
    const int tint = int(hashf(i, gen * 3 + 4) * 3);
    const float bri = std::min(255.0f, (1.05f - z) * 330);
    Color col = {tint == 2 ? bri : bri * 0.82f, bri * 0.9f, tint == 1 ? bri : bri * 0.85f};
    if (colors_ && jump > 0)
      col = mix(col, hsvf(turn_of(sx, sy) + hue_turn, 0.9f, bri / 255), jump);
    const float tz = std::min(1.0f, z + sp * 0.14f);  // longer than Megazillo's 0.06: the display is 5 times smaller
    if (tz - z > 0.004f)
      soft_line(f, cx + sx / tz * F, cy + sy / tz * F, hx, hy, {col.r * 0.7f, col.g * 0.7f, col.b * 0.75f});
    soft_add(f, hx, hy, col, z < 0.25f ? 1.6f : 1);
  }

  // Megazillo's HUD, shrunk: brackets around the centre, its red dot, the warp factor at the bottom left.
  if (hud_) {
    const Color amber = rgb(140, 128, 70), bright = rgb(255, 176, 48);
    constexpr int kCorners[4][4] = {{13, 9, 1, 1}, {21, 9, -1, 1}, {13, 15, 1, -1}, {21, 15, -1, -1}};
    for (const auto &k : kCorners)
      for (int j = 0; j < 3; j++) {
        f.set(float(k[0] + k[2] * j), float(k[1]), amber);
        f.set(float(k[0]), float(k[1] + k[3] * j), amber);
      }
    f.set(17, 12, rgb(200, 60, 40));
    const float wf = 1 + jump * 8;
    const int wi = std::min(9, int(wf)), wd = std::min(9, int((wf - float(wi)) * 10));
    digit(f, wi, 1, 19, bright);
    f.set(5, 23, bright);
    digit(f, wd, 7, 19, bright);
  }
  f.out(canvas);
}

void register_warp(zilloscope::Registry &registry) {
  registry.effects().add("warp", [](const zilloscope::Params &params, zilloscope::Registry &) {
    return std::unique_ptr<zilloscope::Effect>(new WarpEffect(params));
  });
}

}  // namespace zillominee
