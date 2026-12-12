#pragma once
// The Zillominee's aquarium, in place of the original bubbles: a world 150 pixels wide (4.3 screens) that loops,
// from a lit reef (corals, an anemone and its clownfish, a starfish, an air stone) down a slope of kelp to the abyss
// (glowing jellyfish, plankton, a crab, a treasure chest letting out bubbles) and back. The camera glides along it,
// distant rocks scroll at half its speed. Mock-up validated by the user (2026-11-27).
//
// Stateless: each frame is a function of the time since the effect started, through hashes, the core's sine table
// (fx::isin) and plain float arithmetic, so any mirror, even one joining long after the start, draws the same pixels.
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/params.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

class AquariumEffect : public zilloscope::Effect {
 public:
  explicit AquariumEffect(const zilloscope::Params &params);
  const char *type() const override { return "aquarium"; }
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;             // thousandths of the mock-up's pace (option "speed", 1 = 1000; camera at 2 px/s)
  std::vector<float> light_;  // the frame being drawn, RGB as floats (blended, then rounded once)
};

// Adds the "aquarium" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_aquarium(zilloscope::Registry &registry);

}  // namespace zillominee
