#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "snow.h"

#include <algorithm>
#include <cmath>

#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

// Where something falling at `speed_mpx` thousandths of a pixel per second is, on a loop `span` pixels tall, having
// started at `start` (0..1 of the loop): the fall as an exact integer, wrapped, so it stays precise for days.
float falling(uint64_t now_ms, uint32_t speed_mpx, float start, int span) {
  const uint32_t fall_mpx = uint32_t(uint64_t(now_ms) * speed_mpx / 1000 % uint64_t(span * 1000));
  return wrapf(start * span + float(fall_mpx) / 1000, float(span));
}

// The fine snow behind the crystals: 22 dots, 2 to 3 px/s, swaying.
void fine_snow(Frame &f, int h, uint64_t now_ms) {
  constexpr int kSeed = 7, kCount = 22;
  const int span_y = h + 4, span_x = f.width() + 6;
  const int sway_turn = turn(now_ms, 4833);  // 1.3 radians per second
  for (int k = 0; k < kCount; k++) {
    const uint32_t speed_mpx = uint32_t(fx::round_js(2.5f * (0.8f + 0.4f * hashf(kSeed * 7919 + 2, k)) * 1000));
    const float y = falling(now_ms, speed_mpx, hashf(kSeed * 7919 + 1, k), span_y) - 2;
    const float sway = sine(sway_turn + units(k * 2.1f)) * 0.8f;
    const float x = wrapf(hashf(kSeed * 7919 + 3, k) * span_x + sway, float(span_x)) - 3;
    f.mix(x, y, rgb(120, 150, 220), 0.45f);
  }
}

struct Crystal {
  float x;            // column it sways around
  int radius;         // arm length
  uint32_t fall_mpx;  // falling speed, thousandths of a pixel per second
  uint32_t spin_ms;   // one turn every
  bool clockwise;
};
constexpr Crystal kCrystals[] = {
    {6, 3, 2200, 12566, false}, {15, 4, 1600, 15708, true}, {25, 3, 2600, 12566, false},
    {31, 2, 3200, 15708, true}, {20, 2, 3000, 12566, false},
};
// The six arms, every sixth of a turn on the sine table.
constexpr int kArms[6] = {0, 43, 85, 128, 171, 213};
constexpr int kSideBranch = 37;  // 0.9 radian either side of the arm, one pixel from its tip
constexpr Color kArm = rgb(215, 235, 255), kBranch = rgb(170, 210, 255), kHeart = rgb(255, 255, 255);

}  // namespace

SnowEffect::SnowEffect(const Params &params)
    : pace_(params) {}

void SnowEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  // The whole scene runs at `speed` times the mock-up's pace.
  const uint64_t now_ms = pace_.at(elapsed_ms);  // 64 bits: `speed` times the time
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);

  for (int y = 0; y < h; y++)  // night blue, lighter towards the bottom
    for (int x = 0; x < w; x++)
      f.put(x, y, mix(rgb(0, 6, 30), rgb(4, 30, 80), float(y) / float(h)));
  fine_snow(f, h, now_ms);

  const int sway_turn = turn(now_ms, 7854), glint_turn = turn(now_ms, 2094);
  for (int k = 0; k < int(sizeof(kCrystals) / sizeof(kCrystals[0])); k++) {
    const Crystal &c = kCrystals[k];
    const int span = h + 2 * c.radius + 4;
    const float y = falling(now_ms, c.fall_mpx, hashf(9, k), span) - c.radius - 2;
    const float x = c.x + sine(sway_turn + units(float(k))) * 2;
    const int spin = (c.clockwise ? 1 : -1) * turn(now_ms, c.spin_ms) + units(float(k));
    for (const int arm : kArms) {
      const int a = spin + arm;
      const float ca = cosine(a), sa = sine(a);
      for (int d = 1; d <= c.radius; d++)
        f.mix(x + ca * d, y + sa * d, kArm, 0.95f);
      if (c.radius >= 3)
        for (const int side : {-kSideBranch, kSideBranch}) {
          const float tip = float(c.radius - 1);
          f.mix(x + ca * tip + cosine(a + side), y + sa * tip + sine(a + side), kBranch, 0.8f);
        }
    }
    f.mix(x, y, kHeart, 1);
    if (sine(glint_turn + units(k * 2.0f)) > 0.92f)  // a glint in its heart now and then
      f.add(x, y, rgb(200, 220, 255), 1);
  }

  f.out(canvas);
}

void register_snow(zilloscope::Registry &registry) {
  registry.effects().add("snow", [](const zilloscope::Params &params, zilloscope::Registry &) {
    return std::unique_ptr<zilloscope::Effect>(new SnowEffect(params));
  });
}

}  // namespace zillominee
