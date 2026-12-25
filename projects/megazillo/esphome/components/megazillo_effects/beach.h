#pragma once
#include <cstdint>
#include <memory>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "beach_scenes.h"

namespace megazillo {

// Rest by the sea, in three scenes (beach_scenes.h): cove (the default, a day in three minutes), sky (from above),
// waterline (half in the water). Nessie comes by once a minute in each, dressed otherwise every time: a tartan beret, her
// baby, sunglasses and a rubber ring, or nothing.
// A frame depends on the seed and on the time alone.
// Options: scene, speed.
class BeachEffect : public zilloscope::Effect {
 public:
  explicit BeachEffect(const zilloscope::Params &params);
  const char *type() const override { return "beach"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;
  uint32_t seed() const { return seed_; }
  // false once a figure had no room in its picture (the tests look at it).
  bool fits() const { return scene_->fits(); }

 private:
  zilloscope::fx::Pace pace_;
  std::unique_ptr<beach::Scene> scene_;
  uint32_t seed_{0};
};

// Adds the "beach" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_beach(zilloscope::Registry &registry);

}  // namespace megazillo
