#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "warp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr float kCruise = 0.18f, kJump = 2.2f;

// Depth speed (z/s) along the 14 s cycle: cruise 7 s, 1.8 s ramp up, 2 s hold, 1.8 s ramp down.
float speed_at(uint64_t now_ms) {
  const uint32_t c = now_ms % 14000;
  if (c < 7000)
    return kCruise;
  if (c < 8800)
    return kCruise + (kJump - kCruise) * fx::smoothstep(float(c - 7000) / 1800.0f);
  if (c < 10800)
    return kJump;
  if (c < 12600)
    return kJump - (kJump - kCruise) * fx::smoothstep(float(c - 10800) / 1800.0f);
  return kCruise;
}

// Depth flown since the start of the 14 s cycle, at speed_at (the smoothstep's integral: u^3 - u^4 / 2).
double flown_in_cycle(uint32_t c) {
  auto ramp = [](float u) { return double(u * u * u - u * u * u * u / 2) * 1.8; };
  double d = 0;
  d += kCruise * fx::min(c, 7000u) / 1000.0;
  if (c > 7000)
    d += kCruise * fx::min(c - 7000, 1800u) / 1000.0 + (kJump - kCruise) * ramp(fx::min(c - 7000, 1800u) / 1800.0f);
  if (c > 8800)
    d += kJump * fx::min(c - 8800, 2000u) / 1000.0;
  if (c > 10800)
    d += kJump * fx::min(c - 10800, 1800u) / 1000.0 - (kJump - kCruise) * ramp(fx::min(c - 10800, 1800u) / 1800.0f);
  if (c > 12600)
    d += kCruise * (c - 12600) / 1000.0;
  return d;
}

// Depth flown since the effect's start.
double flown(uint64_t now_ms) { return now_ms / 14000 * flown_in_cycle(14000) + flown_in_cycle(now_ms % 14000); }

constexpr int kCX = 96, kCY = 32, kFocal = 40;
constexpr float kOval = 3;        // the tunnel's rings: 3 times as wide as tall, like the screen and the starfield
constexpr int kDistanceSteps = 16;  // per pixel
constexpr int kRings = 8;

}  // namespace

WarpEffect::WarpEffect(const Params &params)
    : pace_(uint32_t(std::max(1L, std::lround(param_float(params, "speed", 1.0f) * 1000)))),
      hud_(param_bool(params, "hud", true)),
      tunnel_on_(param_bool(params, "tunnel", false)),
      colors_(param_bool(params, "colors", false)),
      stars_(hud_ ? 220 : kMaxStars) {}

void WarpEffect::start(Canvas &canvas, Rng &rng) {
  seed_ = rng.next();
  for (int i = 0; i < stars_; i++) {
    // As stars spread evenly over x in [-2.4, 2.4] and y in [-0.8, 0.8]: the larger of |x| / 2.4 and |y| / 0.8.
    Rng star = rng_of(seed_, i);
    exit_[i] = std::min(0.95f, std::max(0.03f, std::sqrt(fx::rangef(star, 0, 1))));  // a flight of 0.05 at least
    offset_[i] = fx::rangef(star, 0, 1);
  }
  if (tunnel_on_) {
    // The oval distance of each pixel's centre to the screen's centre, by |dx| and |dy| (pixel centres are k + 0.5
    // away from it)
    const int half_w = canvas.width() / 2, half_h = canvas.height() / 2;
    distances_.resize(size_t(half_w) * half_h);
    uint16_t farthest = 0;
    for (int ay = 0; ay < half_h; ay++)
      for (int ax = 0; ax < half_w; ax++) {
        const float dx = float(ax) + 0.5f, dy = (float(ay) + 0.5f) * kOval;
        const uint16_t d = uint16_t(fx::round_js(std::sqrt(dx * dx + dy * dy) * kDistanceSteps));
        distances_[size_t(ay) * half_w + ax] = d;
        farthest = std::max(farthest, d);
      }
    light_.resize((size_t(farthest) + 1) * 3);
  }
  fx::Fb(canvas).fill(0);
}

void WarpEffect::tunnel_(Canvas &canvas, uint64_t now, double depth, float jump) {
  // Eight rings rush past, blue to violet; a ring at depth z has a radius of 0.7 F / z and its light falls off over
  // 1.7 pixels on each side. Their light summed per distance, then added to each pixel by its distance.
  std::fill(light_.begin(), light_.end(), 0);
  const size_t levels = light_.size() / 3;
  const float spin = float(now % 6283) / 1000 * (256 / 6.2831853f);  // a radian per second, in table steps
  for (int k = 0; k < kRings; k++) {
    const double q = std::fmod(depth * 1.4 + k / 8.0, 1.0);
    const float z = float(1 - q * 0.95), radius = 0.7f * kFocal / z, strength = (1.05f - z) * jump * 0.8f;
    const Rgb color = hsv(uint8_t(fx::round_js((0.6f + 0.12f * fx::wave(float(k) * (256 / 6.2831853f) + spin)) * 256)),
                          204, 255);
    const int from = std::max(0, int((radius - 1.7f) * kDistanceSteps));
    const int to = std::min(int(levels) - 1, int((radius + 1.7f) * kDistanceSteps) + 1);
    for (int i = from; i <= to; i++) {
      const float a = std::max(0.0f, 1 - std::fabs(float(i) / kDistanceSteps - radius) * 0.6f) * strength;
      light_[size_t(i) * 3] += int16_t(fx::round_js(color.r * a));
      light_[size_t(i) * 3 + 1] += int16_t(fx::round_js(color.g * a));
      light_[size_t(i) * 3 + 2] += int16_t(fx::round_js(color.b * a));
    }
  }
  const int width = canvas.width(), height = canvas.height(), half_w = width / 2, half_h = height / 2;
  uint8_t *o = canvas.data();
  for (int y = 0; y < height; y++) {
    const uint16_t *row = &distances_[size_t(y < half_h ? half_h - 1 - y : y - half_h) * half_w];
    for (int x = 0; x < width; x++, o += 3) {
      const int16_t *l = &light_[size_t(row[x < half_w ? half_w - 1 - x : x - half_w]) * 3];
      o[0] = uint8_t(std::min(255, o[0] + l[0]));
      o[1] = uint8_t(std::min(255, o[1] + l[1]));
      o[2] = uint8_t(std::min(255, o[2] + l[2]));
    }
  }
}

void WarpEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now_ms = elapsed_ms * pace_ / 1000;
  fx::Fb fb(canvas);
  const int W = fb.width(), H = fb.height();
  const float sp = speed_at(now_ms), jump = (sp - kCruise) / (kJump - kCruise);
  fb.fill(0);
  if (jump > 0.05f) {
    const int b = int(14 * jump);
    uint8_t *p = fb.data();
    for (int i = 0; i < fb.size(); i += 3) {
      p[i + 1] = uint8_t(b >> 2);
      p[i + 2] = uint8_t(b);
    }
  }
  const float CX = kCX, CY = kCY, F = kFocal;
  const double depth = flown(now_ms);
  if (tunnel_on_ && jump > 0.02f)
    tunnel_(canvas, now_ms, depth, jump);
  const float hue_turn = float(now_ms % 20000) / 20000;  // colors: the rainbow turns once in 20 s
  for (int i = 0; i < stars_; i++) {
    // Its flight: from depth 1 down to exit_ (where it leaves the screen), then again.
    const double span = 1.0 - exit_[i], travelled = depth + offset_[i] * span;
    const uint32_t flight = uint32_t(travelled / span);
    const float z = float(1.0 - (travelled - double(flight) * span));
    // A direction of this flight: a point of the screen's edge, seen at depth exit_
    Rng rng = rng_of(seed_, i, flight);
    const float edge = fx::rangef(rng, 0, 8), along = std::fmod(edge, 2.0f) - 1;
    const int side = std::min(3, int(edge / 2));
    const float ex = side == 0 ? -1 : side == 1 ? 1 : along, ey = side < 2 ? along : side == 2 ? -1 : 1;
    const float x = ex * exit_[i] * 2.4f, y = ey * exit_[i] * 0.8f;
    const int tint = fx::below(rng, 3);
    const float hx = CX + x / z * F, hy = CY + y / z * F;
    if (z <= 0.02f || hx < -1 || hx > W || hy < -1 || hy > H)
      continue;
    float bri = (1.05f - z) * 255;
    if (bri > 255)
      bri = 255;
    float r = tint == 2 ? bri : bri * 0.82f, g = bri * 0.9f, b = tint == 1 ? bri : bri * 0.85f;
    if (colors_ && jump > 0) {  // the colour of its direction: the point of the edge it leaves the screen by
      const Rgb c = hsv(uint8_t(int(fx::floor((edge / 8 + hue_turn) * 256)) & 255), 230, uint8_t(bri));
      r += (float(c.r) - r) * jump, g += (float(c.g) - g) * jump, b += (float(c.b) - b) * jump;
    }
    const float tz = std::min(1.0f, z + sp * 0.06f);
    if (tz - z > 0.004f) {
      const float tx = CX + x / tz * F, ty = CY + y / tz * F;
      fb.line(tx, ty, hx, hy, int(r * 0.5f), int(g * 0.5f), int(b * 0.55f), fx::Blend::ADD);
    }
    const int ri = int(r), gi = int(g), bi = int(b);
    fb.add(hx, hy, ri, gi, bi);
    if (z < 0.25f) {
      fb.add(hx + 1, hy, ri, gi, bi);
      fb.add(hx, hy + 1, ri, gi, bi);
      fb.add(hx + 1, hy + 1, ri, gi, bi);
    }
  }
  if (!hud_)
    return;
  // HUD: corner brackets around the centre, warp factor and heading.
  static const int kCorners[4][4] = {{84, 24, 1, 1}, {108, 24, -1, 1}, {84, 40, 1, -1}, {108, 40, -1, -1}};
  for (const auto &c : kCorners)
    for (int k = 0; k < 4; k++) {
      fb.set(c[0] + c[2] * k, c[1], 140, 128, 70);
      fb.set(c[0], c[1] + c[3] * k, 140, 128, 70);
    }
  fb.set(96, 32, 200, 60, 40);
  const float wf = 1 + jump * 8;
  const int wi = int(wf), wd = int((wf - wi) * 10);
  char text[16];
  std::snprintf(text, sizeof(text), "WARP %d.%d", wi, wd);
  fb.text(2, 56, text, 255, 176, 48);
  std::snprintf(text, sizeof(text), "HDG 0%d", int(42 + (now_ms / 2000) % 3));
  fb.text(149, 56, text, 140, 128, 70);
}

void register_warp(Registry &registry) {
  registry.effects().add("warp", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new WarpEffect(params));
  });
}

}  // namespace megazillo
