#pragma once
// Example effect made by tools/new_display.py: a rainbow sliding diagonally. Stateless: each frame is a function of
// the time since the effect started, so a late mirror draws the same pixels.
#include <cstdint>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"

namespace zillo {

class GradientEffect : public zilloscope::Effect {
 public:
  explicit GradientEffect(const zilloscope::Params &params);
  const char *type() const override { return "gradient"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  uint32_t period_ms_;  // one turn of the colours
};

// Adds the "gradient" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_gradient(zilloscope::Registry &registry);

}  // namespace zillo
