#pragma once
#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

// A bar of light sweeping across the display and back, its colour slowly turning.
class SweepEffect : public zilloscope::Effect {
 public:
  explicit SweepEffect(const zilloscope::Params &params);
  const char *type() const override { return "sweep"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;     // the speed option, in thousandths
  uint8_t hue_ = 0;   // the first colour, drawn at the start
};

// Adds the "sweep" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_sweep(zilloscope::Registry &registry);

}  // namespace megazillo
