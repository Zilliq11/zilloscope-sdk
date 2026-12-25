#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "gradient.h"

#include <memory>

#include "pen.h"

namespace zillo {

using namespace zilloscope;

namespace {

// A colour of the wheel, 0 to 767.
Rgb wheel(uint32_t h) {
  h %= 768;
  const uint8_t v = uint8_t(h % 256);
  if (h < 256) return Rgb(uint8_t(255 - v), v, 0);
  if (h < 512) return Rgb(0, uint8_t(255 - v), v);
  return Rgb(v, 0, uint8_t(255 - v));
}

}  // namespace

GradientEffect::GradientEffect(const Params &params)
    : period_ms_(uint32_t(60000.0f / param_float(params, "speed", 6.0f))) {}

void GradientEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, Rng &rng) {
  const uint32_t shift = uint32_t(uint64_t(elapsed_ms % period_ms_) * 768 / period_ms_);
  Pen pen(canvas.data());  // straight on the canvas's bytes
  const int span = Pen::kWidth + Pen::kHeight;
  for (int y = 0; y < Pen::kHeight; y++) {
    uint8_t *q = pen.row(y);
    for (int x = 0; x < Pen::kWidth; x++, q += 3) Pen::write(q, wheel(uint32_t((x + y) * 768 / span) + shift));
  }
}

void register_gradient(Registry &registry) { registry.effects().add<GradientEffect>("gradient"); }

}  // namespace zillo
