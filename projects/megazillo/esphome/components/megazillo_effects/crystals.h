#pragma once
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

// Snow crystals: twenty-two six-armed crystals (arms of 3 to 6 pixels, a pair of side branches near the tip of the
// longer ones), spinning one way or the other as they fall and sway, a glint in their heart now and then, in front of
// a fine snowfall on a night-blue gradient. The Zillominee's snow, redrawn for 192 x 64. Stateless: every frame is a
// function of the time and of the seed drawn at the start; blends in integers on the canvas, a crystal drawn only on
// its own pixels. Option: speed.
class CrystalsEffect : public zilloscope::Effect {
 public:
  explicit CrystalsEffect(const zilloscope::Params &params);
  const char *type() const override { return "crystals"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  struct Crystal {
    float x, start;      // column it sways around; its place in the fall at the start, 0..1
    int arm;             // arm length, pixels
    uint32_t fall_mpx;   // falling speed, thousandths of a pixel per second
    uint32_t spin_ms;    // one turn every
  };
  struct Flake {
    float x, start;
    uint32_t fall_mpx;
  };
  static constexpr int kCrystals = 22, kFlakes = 130;

  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  Crystal crystals_[kCrystals]{};
  Flake flakes_[kFlakes]{};
  std::vector<uint8_t> sky_;  // per row
};

// Adds the "crystals" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_crystals(zilloscope::Registry &registry);

}  // namespace megazillo
