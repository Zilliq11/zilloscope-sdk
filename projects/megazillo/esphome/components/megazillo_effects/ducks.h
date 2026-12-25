#pragma once
#include <cstdint>
#include <memory>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "ducks_scenes.h"

namespace megazillo {

// Cartoon ducks, in five styles, each a scene of its own (ducks_scenes.h):
// - pond (the default): a mother and her ducklings in a line, something happens to them every 10 s;
// - bath: rubber ducks in fancy dress on the waves of a bathtub, a large wave every 13 s;
// - dance: a troupe on the beat under a mirror ball, seven moves;
// - squadron: ducks in formation over the fields, something happens to them every 12 s;
// - popart: large portraits like screen prints, that talk in turn and shout together.
// The ducks are described as shapes and baked into pictures when their pose changes (ducks_figure.h, toon.h).
// A frame depends on the seed and on the time alone.
// Options: style, ducks, plumage, costume, time (pond, squadron), quack, gags, bubbles (bath), speed.
class DucksEffect : public zilloscope::Effect {
 public:
  explicit DucksEffect(const zilloscope::Params &params);
  const char *type() const override { return "ducks"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;
  // false once a picture had no room for its duck, or a duck too many shapes (the tests look at it).
  bool whole() const { return scene_->flock().whole(); }

 private:
  zilloscope::fx::Pace pace_;
  std::unique_ptr<ducks::Scene> scene_;
};

// Adds the "ducks" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_ducks(zilloscope::Registry &registry);

}  // namespace megazillo
