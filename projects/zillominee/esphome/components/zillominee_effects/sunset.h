#pragma once
// The Zillominee's sunset: Megazillo's synthwave horizon (sunset.cpp) shrunk to 35 x 25, a striped sun under a violet
// to orange sky, stars, and three options that combine freely (mock-up of 2026-11-27, chosen by the user):
// - cycle (default off): the sun sets behind the background and rises again over 90 s, the sky going to night;
// - background: mountains (default, Megazillo's two ranges) or city (a skyline whose windows light up and go out);
// - foreground: grid (default, Megazillo's magenta grid rolling towards the viewer) or sea (the sun's reflection
//   broken into shimmering streaks).
//
// The sun's rim and the ground average 3 x 3 samples per LED. Stateless (kit.h): Megazillo's random mountains and stars
// become hashes, and each frame is a function of the time since the effect started.
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/params.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

class SunsetEffect : public zilloscope::Effect {
 public:
  explicit SunsetEffect(const zilloscope::Params &params);
  const char *type() const override { return "sunset"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  zilloscope::fx::Pace pace_;             // thousandths of the mock-up's pace (option "speed", 1 = 1000)
  bool cycle_, city_, sea_;
  std::vector<float> light_;  // the frame being drawn, RGB as floats (rounded once)
  std::vector<float> columns_;  // per sample column, px - kCX (a buffer kept to avoid allocations)
};

// Adds the "sunset" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_sunset(zilloscope::Registry &registry);

}  // namespace zillominee
