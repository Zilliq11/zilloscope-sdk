#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "sweep.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_fx/fx.h"

namespace megazillo {

using namespace zilloscope;

SweepEffect::SweepEffect(const Params &params)
    : pace_(params) {}

void SweepEffect::start(Canvas &canvas, Rng &rng) { hue_ = uint8_t(rng.below(256)); }

void SweepEffect::render(Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, Rng &rng) {
  const uint64_t now = pace_.at(now_ms);
  const int width = canvas.width(), height = canvas.height();
  // One way and back in 4 s; the colour turns once in 25.6 s
  const float bar = (fx::sin_phase(now, 4000) + 1.0f) * 0.5f * float(width - 1);
  const uint8_t hue = uint8_t(hue_ + fx::tmul(now, 1, 100));
  for (int x = 0; x < width; x++) {
    const float distance = std::fabs(float(x) - bar);
    const uint8_t value = distance >= 24.0f ? 0 : uint8_t(255.0f - distance * 10.0f);  // a glow 24 pixels wide
    const Rgb color = hsv(hue, 255, value);
    for (int y = 0; y < height; y++)
      canvas.set(x, y, color);
  }
}

void register_sweep(Registry &registry) {
  registry.effects().add("sweep", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new SweepEffect(params));
  });
}

}  // namespace megazillo
