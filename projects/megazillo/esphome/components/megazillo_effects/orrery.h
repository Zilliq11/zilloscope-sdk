#pragma once
#include <cstdint>
#include <memory>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

namespace orrery {
class Journey;
class LowOrbit;
}  // namespace orrery

// The Solar System. Two styles: a journey, from the whole system down to a body, its moons and its figures, then back,
// each body in turn (orrery_journey.h); or a low orbit, a probe around a world that fills the bottom of the display
// (orrery_low.h). The globes and their maps are in orrery_globes.h, the sky in orrery_sky.h; the bodies, their figures,
// the lands and the cities of the Earth in orrery_art.h.
// Options: style (journey, the default, or orbit); planet (tour, each in turn, the default, or the one to stay with:
// the Sun in the journey alone, the Moon in the orbit alone); hud (the marks, the names and the figures, on by
// default; without them, a body is looked at in the middle of the display); speed.
class OrreryEffect : public zilloscope::Effect {
 public:
  explicit OrreryEffect(const zilloscope::Params &params);
  ~OrreryEffect() override;
  const char *type() const override { return "orrery"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // The style that is used, nullptr for the other one; the test reads them too.
  const orrery::Journey *journey() const { return journey_.get(); }
  const orrery::LowOrbit *low() const { return low_.get(); }

 private:
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  std::unique_ptr<orrery::Journey> journey_;
  std::unique_ptr<orrery::LowOrbit> low_;
};

// Adds the "orrery" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_orrery(zilloscope::Registry &registry);

}  // namespace megazillo
