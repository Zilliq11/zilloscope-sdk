#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "crystals.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

using namespace zilloscope;

namespace {

using fx::turn;  // an angle on the sine table going round once per period (fx.h)

// Where something falling at `mpx` thousandths of a pixel per second is, on a loop `span` pixels tall, having started
// at `start` (0..1 of the loop): the fall as an exact integer, wrapped, so it stays precise for days.
float falling(uint64_t now, uint32_t mpx, float start, int span) {
  const float v = start * float(span) + float(uint32_t(now * mpx / 1000 % uint64_t(span * 1000))) / 1000;
  return v - float(span) * fx::floor(v / float(span));
}

// Blends a colour over the pixel nearest to (x, y), by alpha in 256ths.
inline void blend(uint8_t *p, int w, int h, float x, float y, int r, int g, int b, int alpha) {
  const int px = int(fx::floor(x + 0.5f)), py = int(fx::floor(y + 0.5f));
  if (px < 0 || py < 0 || px >= w || py >= h)
    return;
  uint8_t *q = p + (py * w + px) * 3;
  q[0] = uint8_t((q[0] * 256 + (r - q[0]) * alpha + 128) >> 8);
  q[1] = uint8_t((q[1] * 256 + (g - q[1]) * alpha + 128) >> 8);
  q[2] = uint8_t((q[2] * 256 + (b - q[2]) * alpha + 128) >> 8);
}

constexpr int kArms[6] = {0, 43, 85, 128, 171, 213};  // every sixth of a turn
constexpr int kSide = 37;                             // a side branch, 0.9 radian off its arm

}  // namespace

CrystalsEffect::CrystalsEffect(const Params &params)
    : pace_(uint32_t(std::max(1L, std::lround(param_float(params, "speed", 1.0f) * 1000)))) {}

void CrystalsEffect::start(Canvas &canvas, Rng &rng) {
  const int W = canvas.width(), H = canvas.height();
  const uint32_t seed = rng.next();
  for (int k = 0; k < kCrystals; k++) {
    Crystal &c = crystals_[k];
    c.x = (float(k) + 0.2f + unit(seed, k, 1) * 0.6f) * float(W) / kCrystals;
    c.arm = 3 + int(unit(seed, k, 2) * 4);
    c.fall_mpx = uint32_t(fx::round_js((4 + unit(seed, k, 3) * 4) * 1000));  // 4 to 8 px/s
    c.spin_ms = uint32_t(12000 + unit(seed, k, 4) * 6000);                    // a turn in 12 to 18 s
    c.start = unit(seed, k, 5);
  }
  for (int k = 0; k < kFlakes; k++) {
    Flake &f = flakes_[k];
    f.fall_mpx = uint32_t(fx::round_js((5 + unit(seed, 100 + k, 1) * 3) * 1000));
    f.start = unit(seed, 100 + k, 2);
    f.x = unit(seed, 100 + k, 3) * float(W + 6);
  }
  sky_.resize(size_t(H) * 3);
  for (int y = 0; y < H; y++) {  // night blue, lighter towards the bottom
    const float t = float(y) / float(H);
    sky_[y * 3] = uint8_t(fx::round_js(4 * t));
    sky_[y * 3 + 1] = uint8_t(fx::round_js(6 + 24 * t));
    sky_[y * 3 + 2] = uint8_t(fx::round_js(30 + 50 * t));
  }
}

void CrystalsEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = elapsed_ms * pace_ / 1000;
  const int W = canvas.width(), H = canvas.height();
  uint8_t *p = canvas.data();
  for (int y = 0; y < H; y++) {
    uint8_t *row = p + size_t(y) * W * 3;
    for (int x = 0; x < W; x++)
      row[x * 3] = sky_[y * 3], row[x * 3 + 1] = sky_[y * 3 + 1], row[x * 3 + 2] = sky_[y * 3 + 2];
  }
  // The fine snow behind: 5 to 8 px/s, swaying.
  const int sway_fine = turn(now, 4833);
  for (int k = 0; k < kFlakes; k++) {
    const Flake &f = flakes_[k];
    const float y = falling(now, f.fall_mpx, f.start, H + 4) - 2;
    const float span = float(W + 6), v = f.x + fx::isin(sway_fine + k * 85) * 2;
    blend(p, W, H, v - span * fx::floor(v / span) - 3, y, 120, 150, 220, 115);  // 0.45
  }
  const int sway = turn(now, 7854), glint = turn(now, 2094);
  for (int k = 0; k < kCrystals; k++) {
    const Crystal &c = crystals_[k];
    const float y = falling(now, c.fall_mpx, c.start, H + 2 * c.arm + 4) - float(c.arm) - 2;
    const float x = c.x + fx::isin(sway + k * 41) * 4;
    const int spin = (k % 2 == 0 ? 1 : -1) * turn(now, c.spin_ms) + k * 41;
    for (const int arm : kArms) {
      const int a = spin + arm;
      const float ca = fx::icos(a), sa = fx::isin(a);
      for (int i = 2; i <= 2 * c.arm; i++)  // every half pixel
        blend(p, W, H, x + ca * float(i) * 0.5f, y + sa * float(i) * 0.5f, 215, 235, 255, 243);  // 0.95
      if (c.arm >= 4) {  // a pair of side branches at 0.7 of the arm
        const float bx = x + ca * float(c.arm) * 0.7f, by = y + sa * float(c.arm) * 0.7f;
        const float len = std::max(1.5f, float(c.arm) * 0.3f);
        for (const int side : {-kSide, kSide}) {
          const float cb = fx::icos(a + side), sb = fx::isin(a + side);
          for (int i = 1; float(i) * 0.5f <= len; i++)
            blend(p, W, H, bx + cb * float(i) * 0.5f, by + sb * float(i) * 0.5f, 170, 210, 255, 205);  // 0.8
        }
      }
    }
    blend(p, W, H, x, y, 255, 255, 255, 256);
    if (fx::isin(glint + k * 128) > 0.92f) {  // a glint in its heart now and then
      fx::Fb fb(canvas);
      const float hx = fx::floor(x + 0.5f), hy = fx::floor(y + 0.5f);
      fb.add(hx, hy, 200, 220, 255);
      fb.add(hx + 1, hy, 72, 84, 120);
      fb.add(hx - 1, hy, 72, 84, 120);
      fb.add(hx, hy + 1, 72, 84, 120);
      fb.add(hx, hy - 1, 72, 84, 120);
    }
  }
}

void register_crystals(Registry &registry) {
  registry.effects().add("crystals", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new CrystalsEffect(params));
  });
}

}  // namespace megazillo
