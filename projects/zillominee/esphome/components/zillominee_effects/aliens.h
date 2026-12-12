#pragma once
// The Zillominee's aliens: Megazillo's planet (aliens.cpp) redrawn for 35 x 25, in a world 160 pixels wide that loops.
// Stars, a ringed giant and its moon, far hills and the ground scroll at their own share of the camera's motion; Blorbs
// hop (one is gold), Kriks walk then rest, Zibs float, and every 20 s a saucer comes over a spot drawn at random and
// beams the ground. The camera strolls from one random spot to the next with a pause at each, and makes a detour to
// the saucer while it is there. Mock-up "Balade" with the saucer detour, chosen by the user (2026-11-27).
//
// Stateless like the aquarium (kit.h): each frame is a function of the time since the effect started; everyone moves,
// seen or not.
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/params.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

class AliensEffect : public zilloscope::Effect {
 public:
  explicit AliensEffect(const zilloscope::Params &params);
  const char *type() const override { return "aliens"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;             // thousandths of the mock-up's pace (option "speed", 1 = 1000)
  std::vector<float> light_;  // the frame being drawn, RGB as floats (blended, then rounded once)
};

// Adds the "aliens" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_aliens(zilloscope::Registry &registry);

}  // namespace zillominee
