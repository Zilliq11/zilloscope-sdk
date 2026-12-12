#pragma once
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

// 3D starfield seen through a HUD; every 14 s a hyperspace jump stretches the stars into streaks and tints the view
// blue, with a live warp factor readout. Ported from the animation lab (WarpAnim). Per star: 2 divisions for head and
// tail projection plus a Bresenham line, additive. Each star flies from depth 1 to the depth where it leaves the
// screen, then comes back from depth 1 in another direction (cycles.h): its depth is the distance flown since the
// effect's start, so that a mirror joining late draws the same stars.
// Options (the Zillominee's, redrawn for 192 x 64; they combine freely): hud (the HUD, on by default; 220 stars with
// it, 260 without), tunnel (during the jump, eight rings rush past, oval like the screen: the distance to the centre
// from a table built once, the rings' light from a table per distance filled each frame), colors (during the jump,
// each streak takes the colour of its direction), speed.
class WarpEffect : public zilloscope::Effect {
 public:
  explicit WarpEffect(const zilloscope::Params &params);
  const char *type() const override { return "warp"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  static constexpr int kMaxStars = 260;
  void tunnel_(zilloscope::Canvas &canvas, uint64_t now, double depth, float jump);

  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  bool hud_, tunnel_on_, colors_;
  int stars_;
  uint32_t seed_{0};
  float exit_[kMaxStars]{};    // depth where the star leaves the screen (the same at each of its flights)
  double offset_[kMaxStars]{};  // depth already flown at the start
  std::vector<uint16_t> distances_;  // tunnel: per |dx|, |dy| from the centre, the oval distance in 1/16 pixel
  std::vector<int16_t> light_;       // tunnel: the rings' light per distance (r, g, b)
};

// Adds the "warp" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_warp(zilloscope::Registry &registry);

}  // namespace megazillo
