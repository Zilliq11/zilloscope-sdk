#include "ota_stream.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "../zillominee_effects/kit.h"
#include "style.h"
#include "../zilloscope_fonts/fonts.h"

namespace zillominee {

using namespace zilloscope;

namespace {

using style::kAmber, style::kKhaki, style::kDimKhaki, style::kWhite;
constexpr Rgb kDone = Rgb::hex(0x50e66e), kError = Rgb::hex(0xff321e);

// Linear mix of two colours, f from 0 to 1.
Rgb blend(Rgb a, Rgb b, float f) {
  return mix(a, b, uint8_t(std::lround(std::fmin(1.0f, std::fmax(0.0f, f)) * 255)));
}

}  // namespace

void OtaScreen::render(Canvas &canvas, const ScreenContext &ctx) {
  canvas.clear();
  const bool done = std::strcmp(ctx.status, "DONE") == 0, error = std::strcmp(ctx.status, "ERROR") == 0;
  const Rgb color = done ? kDone : error ? kError : kAmber;
  canvas.text(canvas.width() / 2, 0, fonts::HUD_5, done ? "OK" : error ? "ERR" : "OTA", color, 1, Align::CENTER);
  canvas.rect(1, 9, 33, 7, kDimKhaki);
  // The fill, the cell at its edge in proportion, and a shine running along it every 1.1 s.
  const float fill = ctx.progress * 31;
  const float shine_x = float(ctx.elapsed_ms % 1125) / 25 - 7;
  for (int x = 0; x < 31; x++) {
    const float k = std::fmin(1.0f, fill - float(x));
    if (k <= 0)
      continue;
    const float shine = std::fmax(0.0f, 1 - std::fabs(float(x) - shine_x) / 3);
    const Rgb c = blend(scale(color, uint8_t(std::lround(k * 255))), kWhite, done || error ? 0 : shine * 0.6f * k);
    canvas.vline(2 + x, 10, 5, c);
  }
  char text[8];
  std::snprintf(text, sizeof(text), "%d%%", int(ctx.progress * 100));
  canvas.text(canvas.width() / 2, 16, fonts::HUD_5, text, kKhaki, 1, Align::CENTER);
}

void StreamWaitingScreen::render(Canvas &canvas, const ScreenContext &ctx) {
  const int w = canvas.width(), h = canvas.height();
  const int scan = int(ctx.elapsed_ms / 60 % uint32_t(h + 10));
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      canvas.set(x, y, scale(style::kPalette[(x / 5) % style::kPaletteSize], y == scan ? 153 : 46));
  const int chip = text_width(fonts::HUD_5, "E1.31") + 4, cx = (w - chip) / 2;
  canvas.fill_rect(cx, 8, chip, 9, Rgb());
  canvas.rect(cx, 8, chip, 9, kAmber);
  canvas.text(w / 2, 9, fonts::HUD_5, "E1.31", kAmber, 1, Align::CENTER);
}

void StreamRemoteScreen::render(Canvas &canvas, const ScreenContext &ctx) {
  canvas.clear();
  const uint64_t t = ctx.elapsed_ms;
  constexpr int kX = 17, kTop = 2;
  // The antenna: a lattice of three levels under a white tip.
  for (int y = kTop + 2; y <= kTop + 10; y++) {
    const int half = (y - kTop - 2) / 3;
    if ((y - kTop) % 3 == 0)
      canvas.hline(kX - half, y, 2 * half + 1, scale(kAmber, 153));
    canvas.set(kX - half, y, kAmber);
    canvas.set(kX + half, y, kAmber);
  }
  canvas.fill_rect(kX - 1, kTop, 3, 2, kWhite);
  // Three waves on each side, lit in turn every 150 ms.
  const int lit = int(t / 150 % 3);
  for (int k = 0; k < 3; k++) {
    const float r = float(4 + 3 * k);
    const Rgb c = scale(kKhaki, k == lit ? 255 : 64);
    for (int a = -50; a <= 50; a += 8) {
      const float u = float(a) * 256 / 360, s = kit::wave(u) * r, co = kit::wave(u + 64) * r;
      canvas.set(kX + fx::round_js(co), kTop + 1 + fx::round_js(s), c);
      canvas.set(kX + fx::round_js(-co), kTop + 1 + fx::round_js(s), c);
    }
  }
  canvas.text(19, 15, fonts::HUD_5, "LIVE", kWhite, 1, Align::CENTER);
  if ((t / 500) % 2 == 0)
    canvas.fill_rect(1, 17, 2, 2, kError);
  style::color_line(canvas, canvas.height() - 1, t, 40);  // the legacy colour line
}

}  // namespace zillominee
