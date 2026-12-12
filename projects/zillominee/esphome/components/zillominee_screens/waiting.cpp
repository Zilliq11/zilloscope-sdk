#include "waiting.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zillominee_effects/kit.h"
#include "style.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

constexpr Color kAmber = rgb(style::kAmberHex), kRed = rgb(255, 40, 20), kDimRed = rgb(70, 10, 5);
constexpr int kScopeX = 7, kScopeY = 7, kScopeR = 7, kBlips = 3;
constexpr uint32_t kSweepMs = 3000;

void rect(Frame &f, int x, int y, int w, int h, const Color &c) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++)
      f.set(float(i), float(j), c);
}

// Phosphor brightness to colour, Megazillo's.
Color phosphor(float v) { return {std::min(255.0f, v * v / 420), 10 + v * 0.94f, 4 + v * 0.4f}; }

// The radar: the phosphor behind the sweep decays over 1.6 s (a turn: 3 s); the blips light up as the sweep crosses
// them, each in a place per epoch of four turns, drifting a little at each turn.
void scope(Frame &f, uint32_t t) {
  const float sweep = float(uint64_t(t) * 256 % (uint64_t(kSweepMs) * 1024)) / kSweepMs;  // angle units, mod 1024
  const int turn = int(uint64_t(t) / kSweepMs);
  const auto since_ms = [&](float angle) { return wrapf(sweep - angle, 256) * kSweepMs / 256; };
  constexpr int R = kScopeR;
  for (int y = kScopeY - R; y <= kScopeY + R; y++)
    for (int x = kScopeX - R; x <= kScopeX + R; x++) {
      const int dx = x - kScopeX, dy = y - kScopeY;
      if (dx * dx + dy * dy > R * R || (dx == 0 && dy == 0))
        continue;
      f.set(float(x), float(y), phosphor(std::max(0.0f, 255 - since_ms(turn_of(float(dx), float(dy)) * 256) * 0.16f)));
    }
  for (int a = 0; a < 256; a += 4)  // rim
    f.set(kScopeX + cosine(a) * R, kScopeY + sine(a) * R, rgb(120, 110, 64));
  for (int a = 0; a < 256; a += 16)  // inner ring, dotted
    f.mix(kScopeX + cosine(a) * R * 0.55f, kScopeY + sine(a) * R * 0.55f, rgb(30, 110, 60), 0.8f);
  for (int i = -R + 1; i < R; i += 3) {  // crosshair
    f.mix(float(kScopeX + i), float(kScopeY), rgb(24, 80, 44), 0.7f);
    f.mix(float(kScopeX), float(kScopeY + i), rgb(24, 80, 44), 0.7f);
  }
  for (int b = 0; b < kBlips; b++) {
    const int epoch = (turn + b) / 4;
    const float angle = hashf(b, epoch * 3 + 1) * 256 + float((turn + b) % 4) * (hashf(b, epoch * 3 + 2) * 6 - 3);
    const float r = 2 + hashf(b, epoch * 3 + 3) * (R - 3);
    const float v = std::max(0.0f, 255 - since_ms(angle) * 0.16f);
    if (v > 0)
      f.add(kScopeX + wave(angle + 64) * r, kScopeY + wave(angle) * r, {v * 0.95f, v, v * 0.35f}, 1);
  }
  f.set(kScopeX, kScopeY, rgb(200, 255, 200));
}

// Megazillo's patrolling alien, 7 x 6, two walking frames, facing left as drawn.
void alien(Frame &f, float x, float y, int step, bool right) {
  static constexpr Key kKeys[] = {{'h', rgb(150, 255, 150)}, {'g', rgb(60, 200, 80)}, {'d', rgb(20, 110, 40)},
                                  {'w', rgb(255, 255, 255)}, {'k', rgb(10, 20, 10)}};
  const std::initializer_list<Key> keys = {kKeys[0], kKeys[1], kKeys[2], kKeys[3], kKeys[4]};
  if (step == 0)
    sprite(f, {"..hhh..", ".hgggd.", "hgwkggd", "hgggggd", ".ggggd.", ".d...d."}, keys, x, y, right);
  else
    sprite(f, {"..hhh..", ".hgggd.", "hgwkggd", "hgggggd", ".ggggd.", "..d.d.."}, keys, x, y, right);
}

}  // namespace

void WaitingScreen::render(Canvas &canvas, const ScreenContext &ctx) {
  const uint32_t t = uint32_t(ctx.elapsed_ms);  // since the screen started: small
  const int w = canvas.width(), h = canvas.height();
  light_.assign(size_t(w) * h * 3, 0.0f);
  Frame f(light_, w, h);
  const bool blink = (t / 500) % 2 == 1;
  const bool syncing = std::strcmp(ctx.status, "STARTING") != 0;

  scope(f, t);
  // The signal meter: five bars rising, then empty again.
  const int level = int((t / 260) % 7);
  for (int i = 0; i < 5; i++) {
    const int bar = 2 + i * 2;
    rect(f, 17 + i * 2, 6 - bar + 1, 1, bar, i < level ? kAmber : rgb(46, 40, 20));
  }
  rect(f, 31, 1, 2, 2, syncing ? kAmber : blink ? kRed : kDimRed);
  // The alien, back and forth between columns 16 and 28 at 12 px/s, stepping every 180 ms.
  const uint32_t span = 12000, p = uint32_t(uint64_t(t) * 12 % (2 * span));  // thousandths of a pixel
  const bool left = p < span;
  const float x = left ? 28 - float(p) / 1000 : 16 + float(p - span) / 1000;
  const int step = int((t / 180) % 2);
  alien(f, float(fx::round_js(x)), float(9 - step), step, !left);
  // The comet bouncing along the legacy colours.
  float c = float(t % 2400) / 1200;
  if (c > 1)
    c = 2 - c;
  for (int i = 0; i < 7; i++) {
    const float d = std::fabs(float(i) - c * 6), k = d < 2 ? 1 - d / 2 : 0;
    rect(f, i * 5, 17, 4, 2, mix(rgb(26, 24, 16), kPalette[i], k));
  }
  // The colour line: 6 px per colour, 0.75 px per 40 ms, the second row at half.
  const int offset = int(uint64_t(t) * 3 / 160);
  for (int x2 = 0; x2 < w; x2++) {
    const Color &col = kPalette[((x2 + offset) / 6) % kPaletteSize];
    f.set(float(x2), 23, col);
    f.set(float(x2), 24, {col.r / 2, col.g / 2, col.b / 2});
  }
  f.out(canvas);
}

}  // namespace zillominee
