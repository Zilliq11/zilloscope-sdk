#pragma once
// The Zillominee's Christmas tree: a fir in tiers on the snow at night, its garland in the Zillominee's colours with a
// wave of light running down it, a twinkling star that flashes now and then, three presents, light snowfall, and
// Santa's sleigh with its three reindeer (the original firmware's sprites, display_effect.h) crossing the sky every
// 18 s. Proposal C of the snow mock-up, kept by the user as an effect of its own (2026-11-27).
//
// Stateless like the aquarium (kit.h): each frame is a function of the time since the effect started.
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/params.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

class SapinEffect : public zilloscope::Effect {
 public:
  explicit SapinEffect(const zilloscope::Params &params);
  const char *type() const override { return "sapin"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;             // thousandths of the mock-up's pace (option "speed", 1 = 1000)
  std::vector<float> light_;  // the frame being drawn, RGB as floats (blended, then rounded once)
};

// Adds the "sapin" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_sapin(zilloscope::Registry &registry);

}  // namespace zillominee
