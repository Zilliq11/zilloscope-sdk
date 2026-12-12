#pragma once
// The Zillominee's warp: Megazillo's starfield (warp.cpp) shrunk to 35 x 25. Stars rush towards the viewer; every 14 s
// a hyperspace jump stretches them into streaks and tints the view blue (cruise 7 s, jump 5.6 s). Mock-up of
// 2026-11-27; the user kept four of its proposals, which became three options that combine freely:
// - hud (default on): Megazillo's HUD shrunk, brackets around the centre and the warp factor at the bottom left; with
//   it 60 stars, without it 80;
// - tunnel (default off): during the jump, rings rush past, blue to violet;
// - colors (default off): during the jump, each streak takes the colour of its direction.
//
// Stateless (kit.h): Megazillo moves each star and draws a new place when it is gone; here the depth travelled is the
// speed's integral, known at any time, and each star's place is a hash of (star, how many times it came back). A star
// that leaves by the side shows again once its depth cycle ends (Megazillo's at once), hence more stars than its share.
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/params.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

class WarpEffect : public zilloscope::Effect {
 public:
  explicit WarpEffect(const zilloscope::Params &params);
  const char *type() const override { return "warp"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;             // thousandths of the mock-up's pace (option "speed", 1 = 1000)
  bool hud_, tunnel_, colors_;
  std::vector<float> light_;  // the frame being drawn, RGB as floats (rounded once)
};

// Adds the "warp" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_warp(zilloscope::Registry &registry);

}  // namespace zillominee
