#pragma once
#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "pen.h"
#include "cycles.h"

namespace megazillo {

// Integer heat propagation ("spread fire") on 1x, 2x or 4x blocks, with wind and sparks. Ported from the animation lab
// (FireAnim), which names no source; not the original Zillominee's fire (value noise, credited to Liemmerle, in
// projects/zillominee). Cost at 2x (default): ~2.5 k cell updates and ~0.6 k random draws per
// step, 24 steps/s; frames without a step do no work, the canvas keeps the last image.
// The same frames for a mirror joining late: the steps are numbered from the time, each draws from a generator of its
// own (cycles.h), and the heat comes from the last rows' steps only (a late mirror runs those); the sparks follow
// cycles of their own.
class FireEffect : public zilloscope::Effect {
 public:
  explicit FireEffect(int block_size, zilloscope::fx::Pace pace)
      : block_(block_size == 1 || block_size == 4 ? block_size : 2), pace_(pace) {}
  const char *type() const override { return "fire"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  void step_(uint32_t n);
  void draw_(Pen &pen);

  static constexpr int kSparks = 16;
  static constexpr uint32_t kSparkPeriod = 3200;  // ms: a spark rises once per period
  int block_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  int fw_{0}, fh_{0}, mask_{0}, base_{0}, rate_{0};
  uint32_t seed_{0};
  int64_t last_step_{0};  // the last step run (numbered from the effect's start)
  std::vector<uint8_t> heat_;
  std::vector<uint8_t> lut_;
  int8_t drift_[4]{};
  uint64_t now_ms_{0};  // the frame's time, for the sparks
};

// Adds the "fire" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_fire(zilloscope::Registry &registry);

}  // namespace megazillo
