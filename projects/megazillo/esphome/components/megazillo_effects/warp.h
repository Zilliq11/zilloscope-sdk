#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "warp_ludicrous.h"
#include "warp_stars.h"

namespace megazillo {

// 3D starfield seen through a HUD; every 14 s a hyperspace jump stretches the stars into streaks and tints the view
// blue, with a live warp factor readout. Ported from the animation lab (WarpAnim). The stars are in warp_stars.h: their
// depth is the distance flown since the effect's start, so that a mirror joining late draws the same ones.
// Options (the Zillominee's, redrawn for 192 x 64; they combine freely): hud (the HUD, on by default; 220 stars with
// it, 260 without), tunnel (during the jump, eight rings rush past, oval like the screen: the distance to the centre
// from a table built once, the rings' light from a table per distance filled each frame), colors (during the jump,
// each streak takes the colour of its direction), speed. ludicrous (tour, red, green, blue or gold; absent by default)
// gives another jump, through light speed, ridiculous speed and ludicrous speed until the stars weave a tartan:
// warp_ludicrous.h draws all of it, with 240 stars; tunnel and colors have no meaning there (the schema refuses
// them turned on).
class WarpEffect : public zilloscope::Effect {
 public:
  explicit WarpEffect(const zilloscope::Params &params);
  const char *type() const override { return "warp"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  void tunnel_(zilloscope::Canvas &canvas, uint64_t now, double depth, float jump);

  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  bool hud_, tunnel_on_, colors_;
  WarpStars stars_;
  std::unique_ptr<LudicrousJump> ludicrous_;  // the ludicrous option: it draws the whole effect
  std::vector<uint16_t> distances_;  // tunnel: per |dx|, |dy| from the centre, the oval distance in 1/16 pixel
  std::vector<int16_t> light_;       // tunnel: the rings' light per distance (r, g, b)
};

// Adds the "warp" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_warp(zilloscope::Registry &registry);

}  // namespace megazillo
