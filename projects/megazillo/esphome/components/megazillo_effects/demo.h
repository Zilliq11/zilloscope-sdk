#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "demo_kit.h"

namespace megazillo {

// What computers showed off with, a chapter of 10 s each, a flash in between. This file and its .cpp only take them in
// turn; the chapters are in demo_home.h (the home computer: copper bars and their logo, words that wave over water, a
// texture that turns and zooms, solids, a ball that bounces, beads, a twister, circles) and in demo_pc.h (the PC, some
// years later: a tunnel, a flight over a land, a knot of metal, a plate under two lamps, a cloud of dots), what they
// share in demo_kit.h, and the letters, the words and the colours in demo_art.h.
// A frame depends on the seed, on the number of its chapter and on its step, on nothing else: the tables that some
// chapters need are always the same, made ahead a few rows a step, or at once when they are missing.
// Options: style (home, the default, or pc); chapter (tour, those of the style in turn, the default, from the one that
// the seed gives, or the one to stay in); text (the words of the scrollers of home); speed.
class DemoEffect : public zilloscope::Effect {
 public:
  explicit DemoEffect(const zilloscope::Params &params);
  const char *type() const override { return "demo"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // For the test: the chapters of the style, the one that plays at a number since the start, and what plays them.
  int count() const { return count_; }
  int chapter_of(uint64_t number) const { return moment_of_(number * uint64_t(demo::kSteps)).chapter; }
  const std::string &words() const { return words_; }
  demo::Style &style() { return *style_; }

 private:
  demo::Moment moment_of_(uint64_t step) const;

  bool pc_;
  int count_, stay_;  // the chapters; the one to stay in, or kTour
  std::string words_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  int look_{0}, first_{0};     // from the seed: the first look, the first chapter of the tour
  std::unique_ptr<demo::Style> style_;
};

// Adds the "demo" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_demo(zilloscope::Registry &registry);

}  // namespace megazillo
