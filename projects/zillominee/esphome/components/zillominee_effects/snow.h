#pragma once
// The Zillominee's snow: five six-branched crystals, of three sizes, turning one way or the other as they fall and
// sway, a glint lighting up in their heart now and then, in front of a fine snowfall on a night-blue gradient.
// "Flocons" of the first snow mock-up, chosen by the user (2026-11-27) in place of the original snow.
//
// Stateless like the aquarium (kit.h): each frame is a function of the time since the effect started.
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/params.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

class SnowEffect : public zilloscope::Effect {
 public:
  explicit SnowEffect(const zilloscope::Params &params);
  const char *type() const override { return "snow"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;             // thousandths of the mock-up's pace (option "speed", 1 = 1000)
  std::vector<float> light_;  // the frame being drawn, RGB as floats (blended, then rounded once)
};

// Adds the "snow" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_snow(zilloscope::Registry &registry);

}  // namespace zillominee
