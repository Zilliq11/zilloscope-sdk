#include "splash.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../megazillo_effects/palette.h"
#include "../megazillo_effects/pen.h"
#include "../zilloscope_fonts/fonts.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

using namespace zilloscope;

namespace {

// 8x8 ordered dither matrix (0..63), for the dissolve.
constexpr uint8_t kBayer8[64] = {0,  32, 8,  40, 2,  34, 10, 42, 48, 16, 56, 24, 50, 18, 58, 26,
                                 12, 44, 4,  36, 14, 46, 6,  38, 60, 28, 52, 20, 62, 30, 54, 22,
                                 3,  35, 11, 43, 1,  33, 9,  41, 51, 19, 59, 27, 49, 17, 57, 25,
                                 15, 47, 7,  39, 13, 45, 5,  37, 63, 31, 55, 23, 61, 29, 53, 21};

const std::vector<uint8_t> &title_gradient() {
  static const std::vector<uint8_t> g = fx::gradient(
      {{0, 255, 240, 150}, {0.35f, 255, 176, 40}, {0.75f, 235, 90, 20}, {1, 170, 40, 10}}, 28);
  return g;
}

}  // namespace

void SplashScreen::start(Canvas &canvas, Rng &rng) {
  title_gradient();
  mask_.assign(size_t(canvas.width()) * canvas.height(), 0);
  landed_ = 0;
  shake_ = 0;
  std::fill(life_, life_ + kParticles, 0.0f);
  Pen(canvas.data()).fill(0);
}

void SplashScreen::spawn_(float x, float y, float vx, float vy, float life_ms, uint8_t kind) {
  for (int i = 0; i < kParticles; i++) {
    if (life_[i] > 0)
      continue;
    px_[i] = x;
    py_[i] = y;
    vx_[i] = vx;
    vy_[i] = vy;
    life_[i] = life_ms;
    max_life_[i] = life_ms;
    kind_[i] = kind;
    return;
  }
}

void SplashScreen::render(Canvas &canvas, const ScreenContext &ctx) {
  const uint64_t now_ms = ctx.elapsed_ms, dt_ms = ctx.dt_ms;
  Rng &rng = ctx.rng;
  Pen pen(canvas.data());
  const int W = pen.width(), H = pen.height();
  uint8_t *p = pen.data();
  pen.fill(0);
  if (now_ms >= kDurationMs)
    return;
  const float now = float(now_ms);
  if (now_ms < 450) {  // CRT power-on
    if (now_ms < 180) {
      const float half = now / 180 * 96;
      for (int x = int(96 - half); x < 96 + half; x++) {
        pen.set(x, 31, 255, 255, 235);
        pen.set(x, 32, 255, 255, 235);
        pen.set(x, 30, 80, 80, 70);
        pen.set(x, 33, 80, 80, 70);
      }
    } else {
      const float u = (now - 180) / 270, half = 1 + u * 31;
      for (int y = 0; y < H; y++) {
        const float d = std::fabs(y - 31.5f);
        if (d > half)
          continue;
        const int v = int(230 * (1 - u) * (1 - d / (half + 1)));
        for (int x = 0; x < W; x++)
          pen.set(x, y, v, v, int(v * 0.9f));
      }
    }
    return;
  }
  static const char kTitle[] = "MEGAZILLO";
  const int X0 = 16, Y0 = 6, ADV = 18;
  uint8_t *mask = mask_.data();
  std::memset(mask, 0, mask_.size());
  for (int i = 0; i < 9; i++) {
    const uint32_t s = 450 + i * 120;
    if (now_ms < s) {
      letter_y_[i] = -100;
      continue;
    }
    float u = float(now_ms - s) / 260;
    if (u > 1)
      u = 1;
    const int y = fx::round_js(Y0 - 46 + 46 * u * u);
    letter_y_[i] = int16_t(y);
    if (u >= 1 && !(landed_ & (1u << i))) {
      landed_ |= 1u << i;
      shake_ = 2.6f;
      for (int k = 0; k < 10; k++) {  // dust, drawn in the lab's argument order
        const int dir = k & 1 ? 1 : -1;
        const int x = X0 + i * ADV + fx::below(rng, 15);
        const int vx = dir * (10 + fx::below(rng, 30));
        const int vy = -(6 + fx::below(rng, 22));
        const int life = 500 + fx::below(rng, 400);
        spawn_(float(x), float(Y0 + 27), float(vx), float(vy), float(life), 0);
      }
    }
    const char letter[2] = {kTitle[i], 0};
    fx::mask_text(mask, W, H, float(X0 + i * ADV), float(y), letter, uint8_t(i + 1), 3, 4);
  }
  int ox = 0, oy = 0;
  if (shake_ > 0) {
    shake_ -= float(dt_ms) * 0.01f;
    if (shake_ > 0) {
      const int sign = (rng.next() & 1) ? 1 : -1;
      oy = sign * int(std::ceil(shake_ * 0.6f));
      ox = shake_ > 1.6f ? fx::below(rng, 3) - 1 : 0;
    }
  }
  // Ground line with ruler ticks.
  if (now_ms > 1700) {
    const float L = std::min(86.0f, (now - 1700) * 0.25f);
    for (int x = int(96 - L); x < 96 + L; x++) {
      pen.set(x + ox, 37 + oy, 120, 110, 64);
      if ((x & 3) == 0)
        pen.set(x + ox, 38 + oy, 90, 82, 48);
      if ((x & 15) == 0)
        pen.set(x + ox, 39 + oy, 90, 82, 48);
    }
  }
  // Shadow pass.
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      if (mask[y * W + x])
        pen.set(x + 1 + ox, y + 1 + oy, 70, 22, 0);
  // Letter pass: gradient, bevel and the atomic wave.
  const uint8_t *grad = title_gradient().data();
  const bool wave_on = now_ms > 1840 && now_ms < 3900;
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      const int m = mask[y * W + x];
      if (!m)
        continue;
      int ly = y - letter_y_[m - 1];
      ly = ly < 0 ? 0 : ly > 27 ? 27 : ly;
      float r = grad[ly * 3], g = grad[ly * 3 + 1], b = grad[ly * 3 + 2];
      if (y == 0 || !mask[(y - 1) * W + x]) {
        r = std::min(255.0f, r + 40);
        g = std::min(255.0f, g + 50);
        b = std::min(255.0f, b + 40);
      }
      if (wave_on) {
        const float d = now - (1900 + (x + 20) / 0.232f);
        float k = 0;
        if (d < 0 && d > -60)
          k = 1 + d / 60;
        else if (d >= 0 && d < 900)
          k = 1 - d / 900;
        if (k > 0) {
          r += (150 - r) * k;
          g += (235 - g) * k;
          b += (255 - b) * k;
          if (d >= 0 && d < 120) {
            const float w = (1 - d / 120) * 0.8f;
            r += (255 - r) * w;
            g += (255 - g) * w;
            b += (255 - b) * w;
          }
        }
      }
      pen.set(x + ox, y + oy, int(r), int(g), int(b));
    }
  }
  if (now_ms >= 1900 && now_ms < 3000) {  // sparks thrown by the wave
    const int wx = int(-20 + (now - 1900) * 0.232f);
    for (int k = 0; k < 3; k++) {
      const int sx = wx + fx::below(rng, 4);
      const int sy = Y0 + fx::below(rng, 28);
      if (sx >= 0 && sx < W && mask[sy * W + sx]) {
        const int vx = 15 + fx::below(rng, 45);
        const int vy = -(30 + fx::below(rng, 60));
        const int life = 450 + fx::below(rng, 350);
        spawn_(float(sx), float(sy), float(vx), float(vy), float(life), 1);
      }
    }
  }
  // Particles.
  const float s = float(dt_ms) / 1000.0f;
  for (int i = 0; i < kParticles; i++) {
    if (life_[i] <= 0)
      continue;
    life_[i] -= float(dt_ms);
    if (life_[i] <= 0)
      continue;
    vy_[i] += (kind_[i] ? 140 : 50) * s;
    px_[i] += vx_[i] * s;
    py_[i] += vy_[i] * s;
    const float k = life_[i] / max_life_[i];
    if (kind_[i])
      pen.add(px_[i] + ox, py_[i] + oy, int(190 * k), int(240 * k), int(255 * k));
    else
      pen.add(px_[i] + ox, py_[i] + oy, int(130 * k), int(112 * k), int(70 * k));
  }
  // Tagline types out.
  if (now_ms > 2900) {
    static const char kTag[] = "12288 PIXELS ONLINE";
    constexpr int kTagLength = sizeof(kTag) - 1;
    const int tx = 39;
    const int n = std::min(kTagLength, int((now_ms - 2900) / 40));
    char text[kTagLength + 1];
    std::memcpy(text, kTag, size_t(n));
    text[n] = 0;
    pen.text(tx, 46, text, 200, 190, 130);
    if (n < kTagLength || ((now_ms / 300) & 1))
      pen.fill_rect(tx + n * 6, 46, 5, 7, 255, 255, 255);
  }
  // Legacy colour bar grows under the tagline.
  if (now_ms > 3700) {
    const float k = std::min(1.0f, (now - 3700) / 500);
    const int w = fx::round_js(12 * k);
    for (int i = 0; i < 7; i++) {
      const uint8_t *c = kLegacy[i];
      pen.fill_rect(54 + i * 12 + ((12 - w) >> 1), 58, w, 2, c[0], c[1], c[2]);
    }
  }
  // Ordered-dither dissolve.
  if (now_ms > 4900) {
    const float th = (now - 4900) / 700 * 64;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++)
        if (kBayer8[((y & 7) << 3) | (x & 7)] < th) {
          uint8_t *q = p + (y * W + x) * 3;
          q[0] = q[1] = q[2] = 0;
        }
  }
  return;
}

}  // namespace megazillo
