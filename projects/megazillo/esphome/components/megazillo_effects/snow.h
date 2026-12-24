#pragma once
#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "pen.h"
#include "cycles.h"

namespace megazillo {

// Moonlit winter village, twinkling stars, three depths of snowflakes pushed by a slow wind, and Santa's sleigh
// crossing the sky about every 26 s with a trail of sparkles. Ported from the animation lab (SnowAnim). The static
// background (sky, moon, hills, houses) is built once in start() and copied each frame. Everything that moves is a
// function of the time (cycles.h): a flake falls again from the top at another place, the wind pushes the flakes by
// its integral since the start, the sleigh crosses once per cycle and its sparkles are numbered from its start; so a
// mirror joining late draws the same sky. Option: speed.
class SnowEffect : public zilloscope::Effect {
 public:
  explicit SnowEffect(const zilloscope::Params &params);
  const char *type() const override { return "snow"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  void sleigh_(Pen &pen, uint64_t now_ms);

  static constexpr int kFlakes = 150, kStars = 36;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  static constexpr uint32_t kSleighCycle = 26000;  // ms: one crossing per cycle
  std::vector<uint8_t> bg_;
  uint32_t seed_{0};
  float fy_[kFlakes]{}, fv_[kFlakes]{};  // height at the start, speed (px/s)
  uint8_t fl_[kFlakes]{}, fp_[kFlakes]{};
  uint8_t sx_[kStars]{}, sy_[kStars]{}, sp_[kStars]{};
  float wind_[257]{};  // the wind's push (px) after k slots of 500 ms, over its 128 s period
};

// Adds the "snow" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_snow(zilloscope::Registry &registry);

}  // namespace megazillo
