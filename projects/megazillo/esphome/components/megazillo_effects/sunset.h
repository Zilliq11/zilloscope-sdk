#pragma once
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

// Retro synthwave horizon: a striped sun sinking behind two mountain ranges under a violet to orange sky, a magenta
// perspective grid rolling toward the viewer and twinkling stars. Ported from the animation lab (SunsetAnim). Per-row
// depth precomputed, grid columns drawn as short spans per row, sun glow from a table indexed by squared distance.
// Options (the Zillominee's, redrawn for 192 x 64; they combine freely): cycle (the sun sets behind the horizon and
// rises again over 90 s, the sky going to night), background (mountains, or city: a skyline lower under the sun, its
// windows changing every 4 s), foreground (grid, or sea: the sun's reflection in swaying, flickering streaks), speed.
class SunsetEffect : public zilloscope::Effect {
 public:
  explicit SunsetEffect(const zilloscope::Params &params);
  const char *type() const override { return "sunset"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  static constexpr int kStars = 40;
  void city_(zilloscope::Canvas &canvas, uint64_t now);
  void sea_(zilloscope::Canvas &canvas, uint64_t now, float dusk, float dim);

  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  bool cycle_, city_on_, sea_on_;
  uint32_t city_seed_{0};
  std::vector<uint8_t> hf_, hn_, sky_, night_, sea_colors_, body_;
  std::vector<float> zt_, zb_;
  uint8_t stars_[kStars * 3]{};
};

// Adds the "sunset" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_sunset(zilloscope::Registry &registry);

}  // namespace megazillo
