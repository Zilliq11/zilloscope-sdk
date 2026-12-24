#pragma once
#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "drawing.h"

namespace megazillo {

// Original creatures on a purple planet under a ringed giant: hopping Blorbs (squash and stretch, blink, one gold),
// walking Kriks, drifting Zibs, pulsing spore plants, and about every 26 s a saucer with chasing lights sweeping the
// ground with its tractor beam. Ported from the animation lab (AliensAnim). Static background built once in start().
// Every creature's place is a function of the time (cycles.h): the Blorbs hop and the Zibs drift at a steady pace
// from where they started, a Krik walks from one spot to the next once per cycle, the saucer crosses once per
// cycle; so a mirror joining late draws the same scene.
class AliensEffect : public zilloscope::Effect {
 public:
  explicit AliensEffect(const zilloscope::Params &params);
  const char *type() const override { return "aliens"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  static constexpr int kStars = 50;
  std::vector<uint8_t> bg_, gy_;
  Inks saucer_inks_;  // the saucer's colours, its lights rewritten each frame
  uint8_t stars_[kStars * 3]{};
  static constexpr uint32_t kKrikCycle = 9000, kUfoCycle = 26000, kBlinkCycle = 3130;  // ms
  uint32_t seed_{0};
  float bx_[3]{}, bs_[3]{};  // Blorbs: place at the start, speed (px/s)
  uint32_t bph_[3]{};         // Blorbs: time into their 1 s hop at the start
  int8_t bd_[3]{};
  float zx_[2]{}, zy_[2]{};  // Zibs: place at the start
  uint8_t zp_[2]{};
  int8_t zd_[2]{};
  float krik_spot_(int i, uint32_t cycle) const;  // where Krik i stands at the start of a cycle
};

// Adds the "aliens" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_aliens(zilloscope::Registry &registry);

}  // namespace megazillo
