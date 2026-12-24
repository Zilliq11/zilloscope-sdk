#include "waiting.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../megazillo_effects/palette.h"
#include "../megazillo_effects/pen.h"
#include "../zilloscope_fonts/fonts.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

using namespace zilloscope;

namespace {

// The little walker of the last row, its two steps: a letter per pixel, '.' transparent.
constexpr const char *const kPipA[] = {
    "..hhh..",
    ".hgggd.",
    "hgwkggd",
    "hgggggd",
    ".ggggd.",
    ".d...d.",
};
constexpr const char *const kPipB[] = {
    "..hhh..",
    ".hgggd.",
    "hgwkggd",
    "hgggggd",
    ".ggggd.",
    "..d.d..",
};
constexpr Ink kPipInks[] = {{'h', {150, 255, 150}}, {'g', {60, 200, 80}}, {'d', {20, 110, 40}},
                            {'w', {255, 255, 255}}, {'k', {10, 20, 10}},  {'m', {10, 60, 20}}};
DRAWING_CHECK(kPipA, kPipInks);
DRAWING_CHECK(kPipB, kPipInks);
constexpr Drawing kPipBodyA = drawing(kPipA), kPipBodyB = drawing(kPipB);
constexpr Inks kPipColors = make_inks(kPipInks);

struct BootAssets {
  uint8_t phos_lut[256 * 3];  // phosphor brightness to colour
  BootAssets() {
    for (int v = 0; v < 256; v++) {
      phos_lut[v * 3] = uint8_t(std::min(255, v * v / 420));
      phos_lut[v * 3 + 1] = uint8_t(10 + int(v * 0.94f));
      phos_lut[v * 3 + 2] = uint8_t(4 + int(v * 0.4f));
    }
  }
};

const BootAssets &assets() {
  static const BootAssets a;
  return a;
}

}  // namespace

void WaitingScreen::start(Canvas &canvas, Rng &rng) {
  assets();
  std::memset(phos_, 0, sizeof(phos_));
  angle_ = 0;
  decay_acc_ = 0;
  wx_ = 176;
  wdir_ = -1;
  for (int i = 0; i < kBlips; i++) {
    blip_a_[i] = uint8_t(fx::below(rng, 256));
    blip_r_[i] = uint8_t(6 + fx::below(rng, 20));
    blip_v_[i] = 0;
  }
  Pen(canvas.data()).fill(0);
}

void WaitingScreen::render(Canvas &canvas, const ScreenContext &ctx) {
  const uint64_t now_ms = ctx.elapsed_ms, dt_ms = ctx.dt_ms;
  Rng &rng = ctx.rng;
  const char *status = ctx.status;
  Pen pen(canvas.data());
  const int W = pen.width();
  const BootAssets &as = assets();
  pen.fill(0);
  const int RC = 31, RR = 28, RS = kScope;
  // Phosphor decay (integer, time based).
  decay_acc_ += float(dt_ms) * 0.16f;
  int dec = int(decay_acc_);
  decay_acc_ -= float(dec);
  if (dec > 255)
    dec = 255;
  if (dec > 0)
    for (uint8_t &p : phos_) {
      const int v = p - dec;
      p = uint8_t(v < 0 ? 0 : v);
    }
  for (uint8_t &v : blip_v_)
    v = uint8_t(v > dec ? v - dec : 0);
  // Sweep: one ray per integer angle step crossed this frame.
  const float prev = angle_;
  angle_ += float(dt_ms) * 256.0f / 3000.0f;
  const int steps = std::min(64, int(angle_) - int(prev));
  for (int k = 1; k <= steps; k++) {
    const int a = (int(prev) + k) & 255;
    const float c = fx::icos(a), s = fx::isin(a);
    for (int r = 2; r <= RR; r++)
      phos_[int(RC + s * r + 0.5f) * RS + int(RC + c * r + 0.5f)] = 255;
    for (int b = 0; b < kBlips; b++) {
      if (blip_a_[b] != a)
        continue;
      if (fx::below(rng, 5) == 0) {
        blip_a_[b] = uint8_t(fx::below(rng, 256));
        blip_r_[b] = uint8_t(6 + fx::below(rng, 20));
      } else {
        blip_v_[b] = 255;
        blip_a_[b] = uint8_t((a + fx::below(rng, 3) - 1) & 255);
      }
    }
  }
  if (angle_ >= 256)
    angle_ -= 256;
  // Scope disc, rings, ticks and crosshair.
  for (int y = 0; y < RS; y++) {
    const int dy = y - RC;
    for (int x = 0; x < RS; x++) {
      const int dx = x - RC;
      if (dx * dx + dy * dy > RR * RR)
        continue;
      const uint8_t *c = as.phos_lut + phos_[y * RS + x] * 3;
      pen.set(x, y, c[0], c[1], c[2]);
    }
  }
  for (int a = 0; a < 256; a += 2)
    pen.set(RC + fx::icos(a) * 29 + 0.5f, RC + fx::isin(a) * 29 + 0.5f, 120, 110, 64);
  for (int a = 0; a < 256; a += 8) {
    pen.max(RC + fx::icos(a) * 19 + 0.5f, RC + fx::isin(a) * 19 + 0.5f, 30, 110, 60);
    pen.max(RC + fx::icos(a + 4) * 10 + 0.5f, RC + fx::isin(a + 4) * 10 + 0.5f, 30, 110, 60);
  }
  for (int a = 0; a < 256; a += 16)
    pen.set(RC + fx::icos(a) * 31 + 0.5f, RC + fx::isin(a) * 31 + 0.5f, 150, 138, 80);
  for (int i = -RR; i <= RR; i += 3) {
    pen.max(RC + i, RC, 24, 80, 44);
    pen.max(RC, RC + i, 24, 80, 44);
  }
  for (int b = 0; b < kBlips; b++) {
    const int v = blip_v_[b];
    if (!v)
      continue;
    const int bx = int(RC + fx::icos(blip_a_[b]) * blip_r_[b] + 0.5f);
    const int by = int(RC + fx::isin(blip_a_[b]) * blip_r_[b] + 0.5f);
    const int r = int(v * 0.95f), g = v, bb = int(v * 0.35f);
    pen.add(bx, by, r, g, bb);
    pen.add(bx + 1, by, r, g, bb);
    pen.add(bx, by + 1, r, g, bb);
    pen.add(bx + 1, by + 1, r, g, bb);
  }
  pen.set(RC, RC, 200, 255, 200);

  // Terminal panel.
  const int X0 = 68;
  pen.text(X0, 2, "MEGAZILLO", 255, 176, 48);
  pen.fill_rect(160, 1, 31, 9, 255, 176, 48);
  pen.text(164, 2, "BOOT", 28, 16, 0);
  if ((now_ms / 500) & 1)
    pen.fill_rect(153, 4, 3, 3, 255, 40, 20);
  else
    pen.fill_rect(153, 4, 3, 3, 70, 10, 5);
  for (int x = X0; x < 190; x += 2)
    pen.set(x, 12, 110, 100, 58);
  char line[40];
  std::snprintf(line, sizeof(line), "> %s", status);
  const int ex = pen.text(X0, 16, line, 110, 255, 150);
  const int dots = int((now_ms / 350) % 4);
  for (int i = 0; i < dots; i++)
    pen.fill_rect(ex + i * 4, 21, 2, 2, 110, 255, 150);
  if ((now_ms / 450) & 1)
    pen.fill_rect(ex + 13, 16, 5, 7, 110, 255, 150);
  const uint32_t secs = now_ms / 1000, mm = (secs / 60) % 100, ss = secs % 60;
  std::snprintf(line, sizeof(line), "T+%02u:%02u", unsigned(mm), unsigned(ss));
  pen.text(X0, 28, line, 50, 170, 90);
  pen.text(122, 28, "LINK", 50, 170, 90);
  const int level = int((now_ms / 260) % 7);
  for (int i = 0; i < 5; i++) {
    const int bh = 2 + i * 2;
    const bool lit = i < level;
    pen.fill_rect(162 + i * 6, 36 - bh, 4, bh, lit ? 255 : 46, lit ? 176 : 40, lit ? 48 : 20);
  }
  // Segmented progress bar with a bouncing comet in the legacy colours.
  float p = float(now_ms % 2400) / 1200.0f;
  if (p > 1)
    p = 2 - p;
  const float pos = p * 19;
  for (int i = 0; i < 20; i++) {
    const float d = std::fabs(i - pos), k = d < 3.5f ? 1 - d / 3.5f : 0.0f;
    const uint8_t *c = kLegacy[i % 7];
    const float r = 26 + (c[0] - 26) * k, g = 24 + (c[1] - 24) * k, b = 16 + (c[2] - 16) * k;
    pen.fill_rect(69 + i * 6, 41, 5, 5, int(r), int(g), int(b));
  }
  // Patrolling alien.
  wx_ += wdir_ * float(dt_ms) * 0.012f;
  if (wx_ < 68) {
    wx_ = 68;
    wdir_ = 1;
  }
  if (wx_ > 183) {
    wx_ = 183;
    wdir_ = -1;
  }
  const int step = int((now_ms / 180) & 1);
  pen.draw(step ? kPipBodyA : kPipBodyB, fx::round_js(wx_), 52 - step, kPipColors, wdir_ < 0);
  // Legacy multicolour line.
  const int off = int(fx::tmul(now_ms, 3, 100));
  for (int x = 0; x < W; x++) {
    const uint8_t *c = kLegacy[((x + off) / 6) % 7];
    pen.set(x, 62, c[0], c[1], c[2]);
    pen.set(x, 63, c[0] >> 1, c[1] >> 1, c[2] >> 1);
  }
}

}  // namespace megazillo
