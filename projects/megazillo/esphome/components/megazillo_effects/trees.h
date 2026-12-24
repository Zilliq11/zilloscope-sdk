#pragma once
#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "pen.h"
#include "cycles.h"

namespace megazillo {

// Five Christmas trees on fresh snow under a night sky: snowy branch tips, gold tinsel swags, bulbs in the seven
// legacy colours cycling every 8 s through twinkle, chase and colour-wave modes, a pulsing star with a halo on the
// big tree, presents and a light snowfall. Ported from the animation lab (TreesAnim). Trees, tinsel and presents are
// pre-rendered once in start(); per frame: a copy, ~150 bulbs and a 13x13 halo.
class TreesEffect : public zilloscope::Effect {
 public:
  explicit TreesEffect(const zilloscope::Params &params);
  const char *type() const override { return "trees"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  int tree_(Pen &bg, int cx, int h, int hw, int tiers, int trunk_h, float shade, zilloscope::Rng &rng);

  static constexpr int kLights = 240, kTinsel = 400, kFlakes = 50;
  std::vector<uint8_t> bg_;
  int n_{0}, tin_{0};
  uint32_t seed_{0};  // the glints and the flakes' places, from the time (cycles.h)
  uint8_t lx_[kLights]{}, ly_[kLights]{}, lc_[kLights]{}, lp_[kLights]{};
  uint8_t tin_x_[kTinsel]{}, tin_y_[kTinsel]{};
  float fx_[kFlakes]{}, fy_[kFlakes]{}, fv_[kFlakes]{};
  int m_top1_{0}, m_top2_{0}, big_top_{0};
};

// Adds the "trees" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_trees(zilloscope::Registry &registry);

}  // namespace megazillo
