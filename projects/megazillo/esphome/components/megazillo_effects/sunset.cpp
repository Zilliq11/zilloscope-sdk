#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "sunset.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "cycles.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr int kHorizon = 38;

// Sun glow by squared distance (no sqrt at run time).
struct SunGlow {
  uint8_t v[26 * 26];
  SunGlow() {
    for (int d2 = 0; d2 < 676; d2++) {
      const float d = std::sqrt(float(d2)), k = 1 - (d - 18) / 8;
      v[d2] = uint8_t(d > 18 && d < 26 ? fx::round_js(70 * k * k) : 0);
    }
  }
};

const SunGlow &glow() {
  static const SunGlow g;
  return g;
}

}  // namespace

SunsetEffect::SunsetEffect(const Params &params)
    : pace_(params),
      cycle_(param_bool(params, "cycle", false)),
      city_on_(param_text(params, "background", "mountains") == "city"),
      sea_on_(param_text(params, "foreground", "grid") == "sea") {}

void SunsetEffect::start(Canvas &canvas, Rng &rng) {
  const int W = canvas.width(), H = canvas.height();
  glow();
  if (sky_.empty()) {
    sky_ = fx::gradient({{0, 6, 2, 24}, {0.5f, 44, 8, 74}, {0.85f, 96, 20, 96}, {1, 150, 40, 100}}, kHorizon);
    body_ = fx::gradient({{0, 255, 236, 110}, {0.5f, 255, 150, 60}, {1, 255, 50, 140}}, 36);
    night_ = fx::gradient({{0, 1, 1, 8}, {0.6f, 8, 4, 30}, {1, 30, 10, 50}}, kHorizon);
    sea_colors_ = fx::gradient({{0, 40, 8, 60}, {1, 6, 2, 24}}, H - kHorizon - 1);
  }
  hf_.assign(W, 0);
  hn_.assign(W, 0);
  zt_.assign(H, 0);
  zb_.assign(H, 0);
  const int p1 = fx::below(rng, 256), p2 = fx::below(rng, 256);
  for (int x = 0; x < W; x++) {
    const float e = std::abs(x - 96) / 96.0f, e2 = std::max(0.0f, (std::abs(x - 96) - 34) / 62.0f);
    hf_[x] = uint8_t(kHorizon - std::max(0, fx::round_js(e * (10 + 3 * fx::isin(x * 4 + p1) + 2 * fx::isin(x * 9 + p2)))));
    hn_[x] = uint8_t(kHorizon -
                     std::max(0, fx::round_js(e2 * (7 + 2 * fx::isin(x * 6 + p2) + 1.5f * fx::isin(x * 13 + p1)))));
  }
  for (int y = kHorizon + 1; y < H; y++) {
    zt_[y] = 220.0f / float(y - kHorizon);
    zb_[y] = 220.0f / float(y - kHorizon + 1);
  }
  for (int i = 0; i < kStars; i++) {
    stars_[i * 3] = uint8_t(fx::below(rng, W));
    stars_[i * 3 + 1] = uint8_t(fx::below(rng, 18));
    stars_[i * 3 + 2] = uint8_t(fx::below(rng, 256));
  }
  if (city_on_)
    city_seed_ = rng.next();  // drawn last, and only for the city: the other draws are unchanged
  fx::Fb(canvas).fill(0);
}

void SunsetEffect::city_(Canvas &canvas, uint64_t now) {
  // A skyline: buildings 8 to 15 pixels wide, lower under the sun (4 to 10 pixels) than elsewhere (8 to 29); windows
  // of 2 x 2 pixels on floors every 4 pixels, each lit or not for 4 s at a time, from a hash of its building, its
  // place and its 4 s slot.
  fx::Fb fb(canvas);
  const int W = fb.width();
  for (int x = 0, b = 0; x < W; b++) {
    const int bw = 8 + int(hash32(city_seed_, b, 1) % 8);
    const bool middle = std::abs(2 * x + bw - 192) < 60;  // |x + bw / 2 - 96| < 30: under the sun and its glow
    const int bh = middle ? 4 + int(hash32(city_seed_, b, 2) % 7) : 8 + int(hash32(city_seed_, b, 2) % 22);
    const int top = kHorizon - bh;
    for (int i = x; i < std::min(W, x + bw); i++)
      for (int y = top; y < kHorizon; y++) {
        const int column = i - x - 2, floor = kHorizon - 1 - y - 2;
        const bool window = column >= 0 && i - x <= bw - 3 && column % 3 < 2 && floor >= 0 && floor % 4 < 2 && y > top + 1;
        if (window) {
          const uint32_t cell = uint32_t(column / 3 * 16 + floor / 4);
          const uint64_t slot = (now + hash32(city_seed_, b, 100 + cell) % 4000) / 4000;
          if (hash32(city_seed_ ^ uint32_t(slot), b, 200 + cell) < 1932735283u) {  // 0.45 of them
            fb.set(i, y, 255, 190, 90);
            continue;
          }
        }
        if (y == top)
          fb.set(i, y, 90, 30, 110);
        else
          fb.set(i, y, 14, 4, 26);
      }
    x += bw + (hash32(city_seed_, b, 3) % 10 < 3 ? 2 : 0);
  }
}

void SunsetEffect::sea_(Canvas &canvas, uint64_t now, float dusk, float dim) {
  // A violet sea; per row, a streak of the sun's reflection: its half width and sideways sway follow two waves, every
  // third row in turn left plain (the flicker), the streak hotter near the horizon; gone at night.
  const int W = canvas.width(), H = canvas.height(), CX = 96;
  const float shimmer = float(now * 60 % 256000) / 1000, sway = float(now * 45 % 256000) / 1000;
  const uint64_t flicker = now * 3 / 1000;
  uint8_t *o = canvas.data() + size_t(kHorizon + 1) * W * 3;
  for (int y = kHorizon + 1; y < H; y++) {
    const float r = float(y - kHorizon - 1) / float(H - kHorizon - 2);
    const uint8_t *base = &sea_colors_[size_t(y - kHorizon - 1) * 3];
    const float half = 6 * 2.56f * (1 - r * 0.5f) * (0.6f + 0.4f * fx::wave(float(y * 37) + shimmer));
    const float swing = 1.2f * 2.56f * fx::wave(float(y * 53) + sway);
    const bool plain = dusk >= 1 || (uint64_t(y) + flicker) % 3 == 0;
    const uint8_t *streak = &body_[size_t(std::min(35, int((0.3f + r * 0.7f) * 35))) * 3];
    const uint8_t br = uint8_t(base[0] * dim), bg = uint8_t(base[1] * dim), bb = uint8_t(base[2] * dim);
    for (int x = 0; x < W; x++, o += 3) {
      const float from = std::fabs(float(x) + 0.5f - float(CX) - swing);
      if (plain || from >= half) {
        o[0] = br, o[1] = bg, o[2] = bb;
        continue;
      }
      // The streak fades into the sea away from its middle and lower down; at dusk, into the sea altogether
      const float a = (1 - std::min(1.0f, from / half * 0.7f + r * 0.3f)) * (1 - dusk);
      o[0] = uint8_t((base[0] + (streak[0] - base[0]) * a) * dim);
      o[1] = uint8_t((base[1] + (streak[1] - base[1]) * a) * dim);
      o[2] = uint8_t((base[2] + (streak[2] - base[2]) * a) * dim);
    }
  }
}

void SunsetEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, Rng &rng) {
  const uint64_t now_ms = pace_.at(elapsed_ms);
  fx::Fb fb(canvas);
  const int W = fb.width(), H = fb.height();
  uint8_t *p = fb.data();
  const uint8_t *sun_glow = glow().v;
  // cycle: dusk is 0 with the sun up, 1 when it is down, over 90 s; without it, 0 and every term below as before
  const float dusk = cycle_ ? 0.5f - 0.5f * fx::wave(float(now_ms % 90000) * 256 / 90000 + 64) : 0.0f;
  const float dim = 1 - 0.6f * dusk;
  const int HZ = kHorizon, CX = 96, CY = 27 + fx::round_js(dusk * 31), R = 18;
  const int shift6 = int((now_ms / 200) % 6);  // stripe drift, only used modulo 6
  for (int y = 0; y < HZ; y++) {
    const float SR = sky_[y * 3] + (night_[y * 3] - sky_[y * 3]) * dusk,
                SG = sky_[y * 3 + 1] + (night_[y * 3 + 1] - sky_[y * 3 + 1]) * dusk,
                SB = sky_[y * 3 + 2] + (night_[y * 3 + 2] - sky_[y * 3 + 2]) * dusk;
    const int dy = y - CY, o = y - (CY - 3);
    const int gap_w = o >= 0 ? std::min(4, 1 + o / 5) : 0;
    const bool gap = o >= 0 && (((o - shift6) % 6 + 6) % 6) < gap_w;
    for (int x = 0; x < W; x++) {
      float r = SR, g = SG, b = SB;
      const int dx = x - CX;
      if (dx > -26 && dx < 26 && dy > -26 && dy < 26) {
        const int d2 = dx * dx + dy * dy;
        if (d2 <= R * R + R && !gap) {
          const int k = std::min(35, y - (CY - R)) * 3;
          r = body_[k];
          g = body_[k + 1];
          b = body_[k + 2];
        } else if (d2 < 676) {
          const float k = sun_glow[d2] * (1 - dusk);
          r += k;
          g += k * 0.35f;
          b += k * 0.4f;
        }
      }
      uint8_t *q = p + (y * W + x) * 3;
      q[0] = uint8_t(r > 255 ? 255 : r);
      q[1] = uint8_t(g > 255 ? 255 : g);
      q[2] = uint8_t(b > 255 ? 255 : b);
    }
  }
  const int twinkle = int(fx::tmul(now_ms, 9, 100));
  for (int i = 0; i < kStars; i++) {
    const float v = (90 + 80 * fx::isin(stars_[i * 3 + 2] + twinkle)) * (1 + 0.6f * dusk);  // brighter at night
    fb.add(stars_[i * 3], stars_[i * 3 + 1], int(v), int(v * 0.85f), int(v));
  }
  if (city_on_)
    city_(canvas, now_ms);
  for (int x = 0; x < W && !city_on_; x++) {
    for (int y = hf_[x]; y < HZ; y++)
      fb.set(x, y, 40, 10, 64);
    if (hf_[x] < HZ)
      fb.set(x, hf_[x], 230, 80, 160);
    for (int y = hn_[x]; y < HZ; y++)
      fb.set(x, y, 16, 3, 30);
    if (hn_[x] < HZ)
      fb.set(x, hn_[x], 130, 36, 120);
  }
  for (int x = 0; x < W; x++)
    if (sea_on_)
      fb.set(x, HZ, 255, 110, 150);
    else
      fb.set(x, HZ, 255, 130, 170);
  if (sea_on_) {
    sea_(canvas, now_ms, dusk, dim);
    return;
  }
  // Grid: (now * 0.03) % 3, exact for any uptime since 100 ms of travel is one line spacing.
  const float scroll = float(now_ms % 100) * 0.03f, F = 110, SPC = 1.5f;
  for (int y = HZ + 1; y < H; y++) {
    const float zt = zt_[y], zb = zb_[y], fade = std::min(1.0f, float(y - HZ) / 14.0f),
                f = (0.25f + 0.75f * fade) * dim;
    const float base = (6 + (y - HZ) * 0.5f) * dim;
    const bool hline = std::floor((zt + scroll) / 3) != std::floor((zb + scroll) / 3) || zt - zb > 4;
    const uint8_t lr = uint8_t(std::min(255.0f, base * 0.5f + 255 * f)), lg = uint8_t(50 * f),
                  lb = uint8_t(std::min(255.0f, base + 200 * f));
    uint8_t *row = p + y * W * 3;
    for (int x = 0; x < W; x++) {
      uint8_t *q = row + x * 3;
      if (hline) {
        q[0] = lr, q[1] = lg, q[2] = lb;
      } else {
        q[0] = uint8_t(base * 0.5f), q[1] = 0, q[2] = uint8_t(base);
      }
    }
    if (hline)
      continue;
    const float st = SPC * F / zt, sb = SPC * F / zb;  // line spacing in pixels at the row's top and bottom edge
    if (st < 2.2f) {
      const uint8_t r = uint8_t(base * 0.5f + 115 * f), g = uint8_t(22 * f), b = uint8_t(base + 90 * f);
      for (int x = 0; x < W; x++) {
        uint8_t *q = row + x * 3;
        q[0] = r, q[1] = g, q[2] = b;
      }
      continue;
    }
    const int kmax = int(std::ceil(97 / st));
    for (int k = -kmax; k <= kmax; k++) {  // each column line covers a short span on this row
      const float xa = CX + k * st, xb = CX + k * sb;
      int x0 = int(std::floor(std::min(xa, xb))), x1 = int(std::floor(std::max(xa, xb)));
      if (x0 < 0)
        x0 = 0;
      if (x1 > W - 1)
        x1 = W - 1;
      for (int x = x0; x <= x1; x++) {
        uint8_t *q = row + x * 3;
        q[0] = lr, q[1] = lg, q[2] = lb;
      }
    }
  }
}

void register_sunset(Registry &registry) {
  registry.effects().add("sunset", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new SunsetEffect(params));
  });
}

}  // namespace megazillo
