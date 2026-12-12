#include "offline.h"

#include <cmath>
#include <cstdlib>

#include "../zillominee_effects/kit.h"
#include "style.h"
#include "../zilloscope_fonts/fonts.h"

namespace zillominee {

using namespace zilloscope;

namespace {

using style::kAmber, style::kKhaki, style::kDimKhaki, style::kWhite;
constexpr Rgb kMast = Rgb::hex(0x6f8a4a), kRed = Rgb::hex(0xff321e);
constexpr Rgb kSpark = Rgb::hex(0xffdc78), kPin = Rgb::hex(0xc8c8c8), kSocket = Rgb::hex(0x3c3c38);

uint8_t level(float k) { return uint8_t(std::lround(std::fmin(1.0f, std::fmax(0.0f, k)) * 255)); }

// An arc of `radius` around (cx, cy), from -45 to 45 degrees on both sides, every `step` degrees.
void arcs(Canvas &canvas, int cx, int cy, float radius, int step, Rgb color) {
  for (int a = -45; a <= 45; a += step) {
    const float u = float(a) * 256 / 360, s = kit::wave(u) * radius, c = kit::wave(u + 64) * radius;
    canvas.set(cx + fx::round_js(c), cy + fx::round_js(s), color);
    canvas.set(cx + fx::round_js(-c), cy + fx::round_js(s), color);
  }
}

void mast(Canvas &canvas, uint64_t t) {
  constexpr int kX = 8, kTop = 6, kBase = 20;
  for (int y = kTop; y <= kBase; y++) {
    const int half = fx::round_js(5.0f * float(y - kTop) / float(kBase - kTop));
    canvas.set(kX - half, y, kMast);
    canvas.set(kX + half, y, kMast);
    if ((y - kTop) % 4 == 3)  // bracing
      canvas.hline(kX - half, y, 2 * half + 1, kDimKhaki);
  }
  canvas.hline(kX - 7, kBase, 15, kMast);
  canvas.fill_rect(kX - 1, kTop - 2, 3, 2, kKhaki);
  // Waves searching outwards for 1.2 s, then a red cross blinking over them.
  const uint32_t c = t % 2400;
  for (int k = 0; k < 3; k++)
    arcs(canvas, kX, 4, float(3 + 2 * k), 10, scale(kKhaki, c < 1200 && int(c / 400) == k ? 255 : 64));
  if (c >= 1200 && (c / 300) % 2 == 0)
    for (int d = -3; d <= 3; d++) {
      canvas.set(kX + d, 4 + d, kRed);
      canvas.set(kX + d, 4 - d, kRed);
    }
  canvas.text(25, 8, fonts::HUD_5, "OFF", kAmber, 1, Align::CENTER);
}

void unplugged(Canvas &canvas, uint64_t t) {
  constexpr uint32_t kSwayMs = 4398;  // a sway every 700 ms x 2 pi
  const int sway = fx::round_js(kit::wave(float(t % kSwayMs) * 256 / kSwayMs));
  canvas.hline(0, 10, 7, kDimKhaki);  // the cable
  canvas.fill_rect(7, 7 + sway, 6, 7, kKhaki);
  canvas.hline(13, 8 + sway, 3, kPin);
  canvas.hline(13, 12 + sway, 3, kPin);
  canvas.fill_rect(22, 6, 7, 9, kSocket);
  canvas.set(22, 8, Rgb());
  canvas.set(22, 12, Rgb());
  canvas.hline(29, 10, 6, kDimKhaki);
  const uint32_t c = t % 1600;
  if (c < 120 || (c > 240 && c < 320)) {
    canvas.set(18, 9, kWhite);
    canvas.set(19, 10, kSpark);
    canvas.set(17, 11, kSpark);
    canvas.set(19, 12, kWhite);
  }
  if ((t / 800) % 2 == 0)
    canvas.text(17, 16, fonts::HUD_5, "OFF", kRed, 1, Align::CENTER);
}

void no_signal(Canvas &canvas, uint64_t t) {
  const int w = canvas.width(), h = canvas.height();
  // The step's time since the epoch (64 bits): reduced before int
  const int step = int(uint32_t(t * 30 / 1000) & 0x7fffffff), band = int(t / 70 % uint32_t(h + 8)) - 4;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      const float v = kit::hashf(x * 131 + y, step) * (std::abs(y - band) < 3 ? 25 : 70);
      canvas.set(x, y, Rgb(uint8_t(v), uint8_t(v), uint8_t(std::fmin(255.0f, v * 1.05f))));
    }
  const int chip = text_width(fonts::HUD_5, "OFF") + 4, cx = (w - chip) / 2;
  canvas.fill_rect(cx, 8, chip, 9, Rgb());
  canvas.rect(cx, 8, chip, 9, kRed);
  canvas.text(w / 2, 9, fonts::HUD_5, "OFF", kWhite, 1, Align::CENTER);
}

}  // namespace

OfflineScreen::OfflineScreen(const Params &params)
    : style_(param_text(params, "style", "mast") == "unplugged"   ? Style::UNPLUGGED
             : param_text(params, "style", "mast") == "no_signal" ? Style::NO_SIGNAL
                                                                  : Style::MAST),
      scroller_(param_bool(params, "scroller", true)) {}

void OfflineScreen::render(Canvas &canvas, const ScreenContext &ctx) {
  canvas.clear();
  const uint64_t t = ctx.elapsed_ms;
  switch (style_) {
    case Style::MAST: mast(canvas, t); break;
    case Style::UNPLUGGED: unplugged(canvas, t); break;
    case Style::NO_SIGNAL: no_signal(canvas, t); break;
  }
  if (scroller_) {  // the colour line, unlit, a slow sweep crossing it: the card is alive, the device is not
    const int w = canvas.width(), sweep = int(t / 12 % uint32_t(w + 24)) - 12;
    for (int x = 0; x < w; x++) {
      const int d = std::abs(x - sweep);
      canvas.set(x, canvas.height() - 1, scale(style::kPalette[(x / 5) % style::kPaletteSize], level(d < 12 ? 0.16f + float(12 - d) * 0.05f : 0.16f)));
    }
  }
}

}  // namespace zillominee
