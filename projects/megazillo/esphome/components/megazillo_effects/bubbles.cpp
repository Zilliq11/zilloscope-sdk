#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "bubbles.h"

#include <cmath>

namespace megazillo {

using namespace zilloscope;

namespace {
constexpr int kVents[3] = {30, 101, 163};
}  // namespace

// Where bubble i rises from in a rise: a vent (2 in 3), or anywhere on the floor.
float BubblesEffect::x_of_(int i, uint32_t rise, int w) const {
  Rng rng = rng_of(seed_, i, rise);
  if (fx::below(rng, 3) == 0)
    return float(fx::below(rng, w));
  const int vent = kVents[fx::below(rng, 3)];
  return float(vent + fx::below(rng, 9) - 4);
}

BubblesEffect::BubblesEffect(const Params &params) : pace_(params) {}

void BubblesEffect::start(Canvas &canvas, Rng &rng) {
  const int h = canvas.height();
  if (int(rows_.size()) != h * 3)
    rows_ = fx::gradient({{0, 24, 90, 140}, {0.35f, 8, 50, 100}, {1, 0, 10, 34}}, h);
  for (int i = 0; i < kBubbles; i++) {
    const int q = fx::below(rng, 100);
    const int r = q < 40 ? 0 : q < 68 ? 1 : q < 86 ? 2 : q < 95 ? 3 : 4;
    br_[i] = uint8_t(r);
    by_[i] = float(fx::below(rng, h));
    bv_[i] = 6 + r * 3.5f + float(fx::below(rng, 5));
    bw_[i] = 0.5f + r * 0.38f;
  }
  seed_ = rng.next();
  for (int k = 0; k < kWeeds; k++) {
    wx_[k] = uint8_t(6 + k * 24 + fx::below(rng, 10));
    wh_[k] = uint8_t(8 + fx::below(rng, 16));
    wp_[k] = uint8_t(fx::below(rng, 256));
  }
}

void BubblesEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now_ms = pace_.at(elapsed_ms);  // the speed option
  fx::Fb fb(canvas);
  const int W = fb.width(), H = fb.height();
  uint8_t *p = fb.data();
  const int t1 = int(fx::tmul(now_ms, 2, 100) & 255), t2 = int(fx::tmul(now_ms, 13, 1000) & 255),
            t3 = int(fx::tmul(now_ms, 5, 100) & 255);
  for (int y = 0; y < H; y++) {
    const float R = rows_[y * 3], G = rows_[y * 3 + 1], B = rows_[y * 3 + 2];
    const float fall = y < 52 ? float(52 - y) / 52.0f * 40.0f : 0.0f;
    for (int x = 0; x < W; x++) {
      float r = R, g = G, b = B;
      if (fall > 0) {
        const float v = fx::isin(x * 2 + y + t1) + 0.6f * fx::isin(x * 3 - y * 2 - t2);
        if (v > 0.7f) {
          const float k = (v - 0.7f) * fall;
          r += k * 0.4f;
          g += k;
          b += k * 1.1f;
        }
      }
      if (y < 2) {
        const float s = fx::isin(x * 7 + t3 + y * 40);
        if (s > 0.7f) {
          const float k = (s - 0.7f) * 3;
          r += 60 * k;
          g += 90 * k;
          b += 110 * k;
        }
      }
      if (y >= 60) {
        const int n = ((x * 37 + y * 11) ^ (x >> 2)) & 7;
        r = float(60 + n * 3);
        g = float(52 + n * 3);
        b = float(36 + n * 2);
      }
      uint8_t *q = p + (y * W + x) * 3;
      q[0] = uint8_t(r > 255 ? 255 : r);
      q[1] = uint8_t(g > 255 ? 255 : g);
      q[2] = uint8_t(b > 255 ? 255 : b);
    }
  }
  // Seaweed.
  const int sway = int(fx::tmul(now_ms, 6, 100));
  for (int k = 0; k < kWeeds; k++) {
    const int h = wh_[k];
    for (int j = 0; j < h; j++) {
      const float off = fx::isin(wp_[k] + j * 10 - sway) * (float(j) / float(h)) * 3;
      const float x = wx_[k] + off, y = float(60 - j);
      fb.set(x, y, 30, 140, 70);
      if (j < h * 0.7f)
        fb.set(x + 1, y, 12, 80, 44);
    }
  }
  // Bubbles: each rises from below the floor (bottom) to the surface (top), then again; it pops there for kPopMs.
  const int wobble = int(fx::tmul(now_ms, 15, 100));
  for (int i = 0; i < kBubbles; i++) {
    const int r = br_[i];
    const float bottom = float(H + r + 7), top = float(r + 1), length = bottom - top;
    const double risen = double(bottom - by_[i]) + double(bv_[i]) * now_ms / 1000;
    const uint32_t rise = uint32_t(risen / length);
    const float into = float(risen - double(rise) * length);
    if (rise > 0 && into / bv_[i] * 1000 < kPopMs) {
      // Popped at the surface: a splash where the last rise ended.
      const float kk = 1 - into / bv_[i] * 1000 / kPopMs;
      const int v = int(200 * kk), x2 = v >> 1;
      const float x = x_of_(i, rise - 1, W);
      fb.add(x, 1, v, v, v);
      fb.add(x - 1, 1, x2, x2, x2);
      fb.add(x + 1, 1, x2, x2, x2);
      fb.add(x, 0, x2, x2, x2);
      if (kk < 0.5f) {
        fb.add(x - 2, 0, v, v, v);
        fb.add(x + 2, 0, v, v, v);
      }
    }
    const float y = bottom - into;
    if (y - r > H)
      continue;
    const float x = x_of_(i, rise, W) + fx::isin(int(hash32(seed_, 100 + i, rise) & 255) + wobble) * bw_[i];
    if (r == 0) {
      fb.add(x, y, 70, 150, 200);
      continue;
    }
    if (r >= 2)
      fb.fill_circle(x, y, r - 1, 8, 18, 26, fx::Blend::ADD);
    fb.circle(x, y, r, 110, 200, 235, fx::Blend::MAX);
    const int d = (r >> 1) + (r > 2 ? 1 : 0);
    fb.add(x - d, y - d, 140, 150, 150);
  }
}

void register_bubbles(Registry &registry) {
  registry.effects().add("bubbles", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new BubblesEffect(params));
  });
}

}  // namespace megazillo
