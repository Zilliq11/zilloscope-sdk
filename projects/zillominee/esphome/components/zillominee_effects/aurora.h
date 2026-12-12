#pragma once
// The Zillominee's northern lights: Megazillo's aurora (aurora.cpp) over the whole display, without its lake or
// mountains. A green curtain with a sharp hem and rays fading into violet, a fainter magenta curtain higher up, stars,
// and a line of pines in shadow along the bottom. Mock-up "Ciel entier", chosen by the user (2026-11-27).
//
// Megazillo's sky (rows 0 to 46, its horizon) is shrunk onto the 25 rows; each LED averages 3 x 3 samples so that the
// hem stays clean. Stateless like the aquarium (kit.h): each frame is a function of the time since the effect started.
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/params.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

class AuroraEffect : public zilloscope::Effect {
 public:
  explicit AuroraEffect(const zilloscope::Params &params);
  const char *type() const override { return "aurora"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;             // thousandths of the mock-up's pace (option "speed", 1 = 1000)
  std::vector<float> light_;  // the frame being drawn, RGB as floats (rounded once)
  // One sample column of the curtains: where each hem is (Megazillo rows) and how strong its rays are.
  struct Curtains {
    float hem1, rays1, hem2, rays2;
  };
  std::vector<Curtains> curtains_;  // per sample column, computed again each frame (a buffer kept to avoid allocations)
};

// Adds the "aurora" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_aurora(zilloscope::Registry &registry);

}  // namespace zillominee
