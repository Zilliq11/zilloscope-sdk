#pragma once
#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

// Northern lights: a bright green curtain with a sharp hem and rays fading into violet, a fainter magenta curtain
// higher up, snow-capped mountains and a pine treeline, all mirrored in a rippling lake. Ported from the animation lab
// (AuroraAnim). Per column: 6 sine lookups; per sky pixel: 2 table reads and adds; lake rows copied from mirrored rows.
class AuroraEffect : public zilloscope::Effect {
 public:
  explicit AuroraEffect(const zilloscope::Params &params);
  const char *type() const override { return "aurora"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  static constexpr int kStars = 70;
  std::vector<float> base1_, ray1_, base2_, ray2_;
  std::vector<uint8_t> hm_, tl_, sky_;
  uint8_t stars_[kStars * 3]{};
};

// Adds the "aurora" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_aurora(zilloscope::Registry &registry);

}  // namespace megazillo
