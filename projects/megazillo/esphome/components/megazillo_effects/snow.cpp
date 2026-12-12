#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "snow.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace megazillo {

using namespace zilloscope;

namespace {

struct SnowSprites {
  fx::Sprite deer_a, deer_b, sleigh;
  SnowSprites() {
    const std::initializer_list<fx::Key> deer = {{'a', 190, 160, 110}, {'b', 140, 85, 40}, {'d', 60, 30, 15},
                                                 {'k', 25, 14, 8},     {'w', 230, 225, 210}, {'g', 235, 185, 40}};
    deer_a = fx::make_sprite({"..........a..a", "..........aaa.", "..........bkbb", "..........bbbd", ".........bb...",
                              ".wbbbbbbbbb...", "..bggbbbbbbb..", "..bbbbbbbbbb..", "..b..b...b..b.", ".k...k..k....k"},
                             deer);
    deer_b = fx::make_sprite({"..........a..a", "..........aaa.", "..........bkbb", "..........bbbd", ".........bb...",
                              ".wbbbbbbbbb...", "..bggbbbbbbb..", "..bbbbbbbbbb..", "...bb....bb...", "....k.....k..."},
                             deer);
    sleigh = fx::make_sprite(
        {
            "..........w...........",
            ".........rr...........",
            "........rrr...........",
            "........wwww..........",
            "..nnn...sks...........",
            ".nnnnn..wwww..........",
            ".nnnnn.rrwwrr.......g.",
            "RRRRRRRRRRRRRRRRRR..g.",
            "RYYYYYYYYYYYYYYYYR..g.",
            ".RRRRRRRRRRRRRRRRR.g..",
            "...g.....g.....g..g...",
            "..gggggggggggggggg....",
        },
        {{'w', 240, 240, 240},
         {'r', 220, 30, 30},
         {'s', 240, 180, 140},
         {'k', 20, 10, 10},
         {'n', 150, 110, 60},
         {'R', 170, 20, 30},
         {'Y', 240, 190, 50},
         {'g', 200, 160, 60}});
  }
};

const SnowSprites &sprites() {
  static const SnowSprites s;
  return s;
}

}  // namespace

namespace {

constexpr int kSpawnAbove = 2;  // a flake falls again from this many pixels above the top

}  // namespace

SnowEffect::SnowEffect(const Params &params)
    : pace_(params) {}

void SnowEffect::start(Canvas &canvas, Rng &rng) {
  const int W = canvas.width(), H = canvas.height();
  sprites();
  bg_.assign(size_t(W) * H * 3, 0);
  fx::Fb bg(bg_.data(), W, H);
  const std::vector<uint8_t> night = fx::gradient({{0, 2, 4, 16}, {0.65f, 10, 18, 44}, {1, 16, 24, 54}}, H);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      std::memcpy(&bg_[(size_t(y) * W + x) * 3], &night[y * 3], 3);
  for (int i = 0; i < kStars; i++) {
    sx_[i] = uint8_t(fx::below(rng, W));
    sy_[i] = uint8_t(fx::below(rng, 34));
    sp_[i] = uint8_t(fx::below(rng, 256));
  }
  // Moon with glow.
  const int mx = 162, my = 12;
  for (int dy = -12; dy <= 12; dy++)
    for (int dx = -12; dx <= 12; dx++) {
      const int d2 = dx * dx + dy * dy;
      if (d2 <= 49) {
        bg.set(mx + dx, my + dy, 235, 232, 200);
      } else if (d2 < 144) {
        const float k = (float(144 - d2) / 95.0f) * 22.0f;
        bg.add(mx + dx, my + dy, int(k), int(k), int(k * 0.8f));
      }
    }
  bg.set(mx - 2, my - 2, 200, 196, 168);
  bg.set(mx - 3, my - 2, 200, 196, 168);
  bg.set(mx + 2, my + 1, 200, 196, 168);
  bg.set(mx - 1, my + 3, 205, 200, 172);
  bg.set(mx + 3, my - 3, 210, 206, 178);
  // Far hills with pines.
  for (int x = 0; x < W; x++) {
    const int hf = fx::round_js(44 + 4 * fx::isin(x * 2 + 30) + 3 * fx::isin(x * 5 + 100));
    for (int y = hf; y < H; y++)
      bg.set(x, y, 18, 26, 48);
    bg.set(x, hf, 44, 56, 86);
    if (fx::below(rng, 9) == 0) {
      const int th = 4 + fx::below(rng, 6);
      for (int j = 0; j < th; j++) {
        const int hw = int(j * 0.4f);
        for (int d = -hw; d <= hw; d++)
          bg.set(x + d, hf - th + j, 8, 18, 24);
      }
    }
  }
  // Near snowy ground.
  std::vector<uint8_t> gy(W);
  for (int x = 0; x < W; x++) {
    gy[x] = uint8_t(fx::round_js(54 + 2 * fx::isin(x * 3 + 10) + 1.5f * fx::isin(x * 7)));
    for (int y = gy[x]; y < H; y++) {
      const int k = (y - gy[x]) * 4 + fx::below(rng, 8);
      bg.set(x, y, 205 - k, 215 - k, 235 - (k >> 1));
    }
  }
  // Village houses {x, width, height}.
  static const int kHouses[5][3] = {{18, 11, 7}, {33, 9, 6}, {112, 12, 8}, {128, 9, 6}, {176, 10, 7}};
  for (const auto &house : kHouses) {
    const int hx = house[0], hw = house[1], hh = house[2];
    const int base = gy[hx + (hw >> 1)] + 1;
    bg.fill_rect(hx, base - hh, hw, hh, 52, 36, 46);
    const int roof_h = (hw >> 1) + 1;
    for (int j = 0; j < roof_h; j++) {
      const int ind = roof_h - 1 - j;
      for (int x = hx - 1 + ind; x <= hx + hw - ind; x++)
        bg.set(x, base - hh - roof_h + j, 215, 225, 242);
    }
    for (int wx = hx + 2; wx < hx + hw - 2; wx += 3)
      if (fx::below(rng, 3)) {
        bg.set(wx, base - hh + 2, 255, 190, 80);
        bg.set(wx, base - hh + 3, 230, 150, 50);
      }
    bg.fill_rect(hx + hw - 3, base - 3, 2, 3, 30, 18, 20);
  }
  for (int i = 0; i < kFlakes; i++) {
    const int l = fx::below(rng, 10);
    fl_[i] = uint8_t(l < 4 ? 0 : l < 8 ? 1 : 2);
    fy_[i] = float(fx::below(rng, H));
    fv_[i] = fl_[i] == 0 ? fx::rangef(rng, 5, 9) : fl_[i] == 1 ? fx::rangef(rng, 10, 16) : fx::rangef(rng, 18, 26);
    fp_[i] = uint8_t(fx::below(rng, 256));
  }
  seed_ = rng.next();
  wind_[0] = 0;
  for (int k = 0; k < 256; k++)
    wind_[k + 1] = wind_[k] + fx::isin(k) * 6 * 0.5f;
}

// The sleigh crosses once per cycle, from a time of its cycle (the first at 2.5 s), with its trail of sparkles.
void SnowEffect::sleigh_(fx::Fb &fb, uint64_t now_ms) {
  constexpr float kFrom = -96, kSpeed = 34;  // px, px/s
  constexpr uint32_t kCrossing = 8800, kEmitMs = 25, kTrailLife = 1300;
  const uint32_t cycle = now_ms / kSleighCycle, in = now_ms % kSleighCycle;
  Rng rng = rng_of(seed_, 1, cycle);
  const uint32_t start = cycle == 0 ? 2500 : fx::below(rng, int(kSleighCycle - kCrossing - kTrailLife));
  const int base_y = 8 + fx::below(rng, 12);
  if (in < start)
    return;
  const uint32_t t = in - start;  // ms since the sleigh appeared
  auto x_at = [&](uint64_t ms) { return kFrom + kSpeed * float(ms) / 1000; };
  auto y_at = [&](uint64_t ms) {
    return fx::round_js(base_y + fx::isin(int(fx::tmul(ms, 25, 100)) - 40) * 1.2f);
  };
  const bool on = x_at(t) <= 200;
  const SnowSprites &sp = sprites();
  if (on) {
    const float x = x_at(t);
    const int bob = int(fx::tmul(now_ms, 25, 100)), sy = y_at(now_ms);
    float px = x + 12, py = float(sy + 6);
    const uint32_t gallop = now_ms / 150;
    for (int k = 0; k < 4; k++) {
      const int rx = fx::round_js(x + 27 + k * 17);
      const int ry = fx::round_js(base_y + 2 + fx::isin(bob + k * 48) * 1.5f);
      fb.line(px, py, float(rx + 3), float(ry + 6), 170, 130, 50, fx::Blend::SET);
      fb.blit(((gallop + k) & 1) ? sp.deer_a : sp.deer_b, float(rx), float(ry));
      px = float(rx + 10);
      py = float(ry + 6);
    }
    fb.blit(sp.sleigh, x, float(sy));
  }
  // Sparkles: one every kEmitMs while the sleigh flies, each with its own draws; the last ones still alive.
  const uint32_t last = std::min(t, kCrossing) / kEmitMs, first = t > kTrailLife ? (t - kTrailLife) / kEmitMs : 1;
  const uint32_t frame = now_ms / kStepMs;
  for (uint32_t e = fx::max(first, 1u); e <= last; e++) {
    const uint32_t at = e * kEmitMs;
    if (x_at(at) > 200)
      break;
    Rng spark = rng_of(seed_, 2, cycle, e);
    const float x0 = x_at(at) + 1 + float(fx::below(spark, 3));
    const float y0 = float(y_at(now_ms - t + at) + 8 + fx::below(spark, 3));
    const float vx = fx::rangef(spark, -6, 4), vy = fx::rangef(spark, 3, 10), life = fx::rangef(spark, 700, 1300);
    const float age = float(t - at);
    if (age >= life || !(hash32(seed_, frame, e, cycle) & 3))
      continue;
    const float k = (life - age) / life;
    fb.add(x0 + vx * age / 1000, y0 + vy * age / 1000, int(255 * k), int(210 * k), int(90 * k));
  }
}

void SnowEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now_ms = pace_.at(elapsed_ms);
  fx::Fb fb(canvas);
  const int W = fb.width(), H = fb.height();
  std::memcpy(fb.data(), bg_.data(), bg_.size());
  const int twinkle = int(fx::tmul(now_ms, 6, 100));
  for (int i = 0; i < kStars; i++) {
    const float v = 90 + 80 * fx::isin(sp_[i] + twinkle);
    if (v > 20)
      fb.max(sx_[i], sy_[i], int(v), int(v), int(v * 1.1f > 255 ? 255 : v * 1.1f));
  }
  sleigh_(fb, now_ms);
  // Snow: each flake falls at its speed, and from the top again at another place; the wind pushes it sideways by
  // the wind's integral since the start (a slow sine, by 500 ms slots, plus 2 px/s).
  const uint32_t slot = now_ms / 500;
  const double wind = double(slot / 256) * wind_[256] + wind_[slot % 256] +
                      double(fx::isin(int(slot)) * 6) * (now_ms % 500) / 1000.0 + 2.0 * now_ms / 1000.0;
  const int drift = int(fx::tmul(now_ms, 8, 100));
  const int span = W + 4, height = H + 1 + kSpawnAbove + 1;
  for (int i = 0; i < kFlakes; i++) {
    const int l = fl_[i];
    const float f = l == 0 ? 0.4f : l == 1 ? 0.7f : 1.0f;
    const double fallen = fy_[i] + kSpawnAbove + double(fv_[i]) * now_ms / 1000;
    const uint32_t fall = uint32_t(fallen / height);
    const float y = float(fallen - double(fall) * height) - kSpawnAbove;
    const uint32_t start_x = fall == 0 ? hash32(seed_, 3, i) : hash32(seed_, 4, i, fall);
    double xs = std::fmod(double(start_x % uint32_t(W)) + 2 + wind * f, double(span));
    if (xs < 0)
      xs += span;
    const float x = float(xs) - 2 + fx::isin(fp_[i] + drift) * 1.5f;
    if (l == 0) {
      fb.max(x, y, 110, 120, 140);
    } else if (l == 1) {
      fb.max(x, y, 185, 195, 215);
    } else {
      fb.set(x, y, 255, 255, 255);
      fb.max(x + 1, y, 170, 175, 190);
      fb.max(x, y + 1, 170, 175, 190);
      fb.max(x + 1, y + 1, 120, 125, 140);
    }
  }
}

void register_snow(Registry &registry) {
  registry.effects().add("snow", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new SnowEffect(params));
  });
}

}  // namespace megazillo
