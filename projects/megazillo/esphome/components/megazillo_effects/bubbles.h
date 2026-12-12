#pragma once
#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

// Underwater scene: light rays from the surface, seaweed on a sandy floor, bubbles of five sizes rising from three
// vents and popping at the surface. Ported from the animation lab (BubblesAnim). Per frame: ~12.3 k pixel writes and
// ~25 k sine table lookups, no sqrt. Each bubble keeps its size and speed, and rises again from a vent or from
// anywhere on the floor once it popped (cycles.h): its height is a function of the time, so that a mirror joining
// late draws the same bubbles.
class BubblesEffect : public zilloscope::Effect {
 public:
  explicit BubblesEffect(const zilloscope::Params &params);
  const char *type() const override { return "bubbles"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  float x_of_(int i, uint32_t rise, int w) const;

  static constexpr int kBubbles = 44, kWeeds = 8;
  static constexpr float kPopMs = 180;
  std::vector<uint8_t> rows_;  // water colour per row
  uint32_t seed_{0};
  float by_[kBubbles]{}, bv_[kBubbles]{}, bw_[kBubbles]{};  // height at the start, speed (px/s), wobble
  uint8_t br_[kBubbles]{};
  uint8_t wx_[kWeeds]{}, wh_[kWeeds]{}, wp_[kWeeds]{};
};

// Adds the "bubbles" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_bubbles(zilloscope::Registry &registry);

}  // namespace megazillo
