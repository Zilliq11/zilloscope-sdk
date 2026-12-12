#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "aurora.h"

#include <algorithm>
#include <cmath>

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr int kHorizon = 46;

// exp(-(d - 3) / 9) for d = 3..35, the curtains' fade above their bright band, written out (std::exp may round
// differently on the device and in WebAssembly). Generated once with Python (math.exp in double, rounded to float).
constexpr float kFade[33] = {
    1.0f, 0.894839346f, 0.800737381f, 0.716531336f, 0.641180396f, 0.573753417f,
    0.513417125f, 0.459425837f, 0.411112279f, 0.36787945f, 0.329192996f, 0.294574827f,
    0.263597131f, 0.235877082f, 0.211072087f, 0.188875601f, 0.169013321f, 0.151239753f,
    0.135335281f, 0.121103331f, 0.108368024f, 0.0969719663f, 0.0867743269f, 0.0776490793f,
    0.0694834515f, 0.0621765256f, 0.0556379966f, 0.0497870669f, 0.0445514247f, 0.0398663692f,
    0.0356739946f, 0.0319224931f, 0.0285654999f,
};


// Colour x intensity of each curtain by height above its hem (40 rows).
struct AuroraLut {
  float c1[40 * 3], c2[40 * 3];
  AuroraLut() {
    for (int k = 0; k < 40; k++) {
      const float d = float(k - 4);
      const float inten = d < 0 ? (1 + d / 4.5f) * 0.9f : d < 3 ? 1.0f : kFade[int(d) - 3];
      const float t = std::min(1.0f, std::max(0.0f, d / 26.0f));
      float a[3];
      if (t < 0.4f) {
        a[0] = 40 + (30 - 40) * t / 0.4f;
        a[1] = 255 + (200 - 255) * t / 0.4f;
        a[2] = 120 + (170 - 120) * t / 0.4f;
      } else {
        a[0] = 30 + 120 * (t - 0.4f) / 0.6f;
        a[1] = 200 - 140 * (t - 0.4f) / 0.6f;
        a[2] = 170 + 50 * (t - 0.4f) / 0.6f;
      }
      const float b[3] = {150 + 60 * t, 60 + 60 * (1 - t), 200};
      for (int c = 0; c < 3; c++) {
        c1[k * 3 + c] = a[c] * inten * 1.35f;
        c2[k * 3 + c] = b[c] * inten * 0.6f;
      }
    }
  }
};

const AuroraLut &lut() {
  static const AuroraLut l;
  return l;
}

}  // namespace

AuroraEffect::AuroraEffect(const Params &params) : pace_(params) {}

void AuroraEffect::start(Canvas &canvas, Rng &rng) {
  const int W = canvas.width();
  lut();
  if (sky_.empty())
    sky_ = fx::gradient({{0, 0, 2, 10}, {0.7f, 3, 10, 26}, {1, 10, 24, 40}}, kHorizon);
  base1_.assign(W, 0);
  ray1_.assign(W, 0);
  base2_.assign(W, 0);
  ray2_.assign(W, 0);
  hm_.assign(W, 0);
  tl_.assign(W, 0);
  const int p1 = fx::below(rng, 256), p2 = fx::below(rng, 256), p3 = fx::below(rng, 256);
  for (int x = 0; x < W; x++) {
    hm_[x] = uint8_t(std::min(
        45, fx::round_js(37 + 4 * fx::isin(x * 2 + p1) + 3 * fx::isin(x * 5 + p2) + 1.5f * fx::isin(x * 11 + p3))));
    tl_[x] = uint8_t(x % 4 == 0 ? 3 + fx::below(rng, 4) : 0);
  }
  for (int i = 0; i < kStars; i++) {
    stars_[i * 3] = uint8_t(fx::below(rng, W));
    stars_[i * 3 + 1] = uint8_t(fx::below(rng, 40));
    stars_[i * 3 + 2] = uint8_t(fx::below(rng, 256));
  }
  fx::Fb(canvas).fill(0);
}

void AuroraEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, Rng &rng) {
  const uint64_t now_ms = pace_.at(elapsed_ms);  // the speed option
  fx::Fb fb(canvas);
  const int W = fb.width(), H = fb.height();
  uint8_t *p = fb.data();
  const AuroraLut &l = lut();
  const uint32_t tA = fx::tmul(now_ms, 11, 1000), tB = fx::tmul(now_ms, 17, 1000), tC = now_ms / 20,
                 tD = fx::tmul(now_ms, 23, 1000);
  const int tA13 = int(fx::tmul(tA, 13, 10)), tC17 = int(fx::tmul(tC, 17, 10)), tC08 = int(fx::tmul(tC, 8, 10));
  const float g = 0.75f + 0.25f * fx::isin(int(now_ms / 250));
  for (int x = 0; x < W; x++) {
    base1_[x] = 28 + 5 * fx::isin(x + int(tA)) + 3 * fx::isin(x * 3 - int(tB));
    float r = 0.62f + 0.5f * fx::isin(x * 9 + int(tC)) * fx::isin(x * 4 - int(tD)) + 0.3f * fx::isin(x * 23 - tC17);
    ray1_[x] = (r < 0 ? 0 : r > 1 ? 1 : r) * g;
    base2_[x] = 17 + 4 * fx::isin(x * 2 - tA13 + 80) + 2 * fx::isin(x * 5 + int(tB));
    r = 0.4f + 0.4f * fx::isin(x * 7 - tC08 + 40);
    ray2_[x] = r * g;
  }
  for (int y = 0; y < kHorizon; y++) {
    const float SR = sky_[y * 3], SG = sky_[y * 3 + 1], SB = sky_[y * 3 + 2];
    for (int x = 0; x < W; x++) {
      float r = SR, gg = SG, b = SB;
      float d = base1_[x] - y + 4;
      if (d >= 0 && d < 40) {
        const int k = int(d) * 3;
        const float a = ray1_[x];
        r += l.c1[k] * a;
        gg += l.c1[k + 1] * a;
        b += l.c1[k + 2] * a;
      }
      d = base2_[x] - y + 4;
      if (d >= 0 && d < 40) {
        const int k = int(d) * 3;
        const float a = ray2_[x];
        r += l.c2[k] * a;
        gg += l.c2[k + 1] * a;
        b += l.c2[k + 2] * a;
      }
      uint8_t *q = p + (y * W + x) * 3;
      q[0] = uint8_t(r > 255 ? 255 : r);
      q[1] = uint8_t(gg > 255 ? 255 : gg);
      q[2] = uint8_t(b > 255 ? 255 : b);
    }
  }
  const int twinkle = int(fx::tmul(now_ms, 8, 100));
  for (int i = 0; i < kStars; i++) {
    const float v = 70 + 60 * fx::isin(stars_[i * 3 + 2] + twinkle);
    fb.add(stars_[i * 3], stars_[i * 3 + 1], int(v), int(v), int(v * 1.1f));
  }
  for (int x = 0; x < W; x++) {
    const int top = hm_[x];
    for (int y = top; y < kHorizon; y++) {
      const bool cap = top < 38 && y < top + 2;
      fb.set(x, y, cap ? 70 : 3, cap ? 82 : 4, cap ? 104 : 9);
    }
    const int t = tl_[x];
    for (int j = 0; j < t; j++) {
      const int hw = j >> 1;
      for (int d = -hw; d <= hw; d++)
        fb.set(x + d, kHorizon - t + j, 2, 5, 8);
    }
  }
  // Lake: mirrored rows with a ripple offset per row.
  const int ripple = int(fx::tmul(now_ms, 9, 100));
  for (int y = kHorizon; y < H; y++) {
    const int src = 2 * kHorizon - 1 - y;
    const int off = fx::round_js(fx::isin(y * 23 + ripple) * (1 + (y - kHorizon) * 0.12f));
    for (int x = 0; x < W; x++) {
      int sx = x + off;
      if (sx < 0)
        sx = 0;
      else if (sx >= W)
        sx = W - 1;
      const uint8_t *s = p + (src * W + sx) * 3;
      uint8_t *q = p + (y * W + x) * 3;
      q[0] = uint8_t(s[0] * 0.45f);
      q[1] = uint8_t(int(s[1] * 0.45f) + 2);
      q[2] = uint8_t(int(s[2] * 0.45f) + 7);
    }
  }
}

void register_aurora(Registry &registry) {
  registry.effects().add("aurora", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new AuroraEffect(params));
  });
}

}  // namespace megazillo
