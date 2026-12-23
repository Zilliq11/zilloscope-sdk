#pragma once
#include <cstdint>
#include <memory>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "screensaver.h"
#include "tour.h"

namespace megazillo {

// The screen savers of the nineties, a chapter each, with the click of an old tube in between. This file and its .cpp only
// take them in turn; each one is in its own files, screensavers_<name>.h and .cpp: pipes, flying, lines, logo, maze,
// skyline. Only the running one is in memory.
// Options: style (tour, the savers in turn, the default, or the one to stay in); pipes, flying, lines, logo, maze, skyline
// (false leaves that one out of the tour); shuffle (a new order each round, the default, or the order above); duration
// (seconds of a chapter, 45 by default); tube (the picture of an old tube shuts and opens again between two chapters, on by
// default, or a plain cut); speed.
class ScreensaversEffect : public zilloscope::Effect {
 public:
  static constexpr int kCount = 6;

  explicit ScreensaversEffect(const zilloscope::Params &params);
  const char *type() const override { return "screensavers"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  int length() const { return length_; }     // of a chapter, in steps
  int saver_of(uint32_t chapter) const;       // which one plays then, from 0 in the order above

 private:
  void deal_(uint32_t round, int *order) const;
  void shut_(Pen &pen, int at) const;

  int playing_[kCount];  // the savers of the tour, `count_` of them
  int count_{0};
  bool shuffle_, tube_;
  int length_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  std::unique_ptr<ScreenSaver> saver_;  // of the chapter `chapter_`, last drawn at its step `at_`
  uint32_t chapter_{0};
  int at_{0};
};

// Adds the "screensavers" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_screensavers(zilloscope::Registry &registry);

}  // namespace megazillo
