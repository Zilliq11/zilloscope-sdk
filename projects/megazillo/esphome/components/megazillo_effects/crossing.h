#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "crossing_round.h"

namespace megazillo {

class Pen;

// Animals who cross roads, rails and rivers by themselves, from left to right: a frog, a rabbit, a hen, a hedgehog and
// a duck. Nobody is hurt: whoever is bumped flies off and starts again. A round every 33 s. The lanes and the animals
// are in crossing_round.h, the rounds shown one after the other in crossing_draws.h, the drawings and the colours in
// crossing_art.h.
// Options: animals (how many cross: random, another number each round, the default; or 1 to 10); place (tour, the four
// in turn, the default; or country, city, jungle, winter); hud (a dot for each animal, which takes its colour once it
// is home; on by default); speed.
class CrossingEffect : public zilloscope::Effect {
 public:
  explicit CrossingEffect(const zilloscope::Params &params);
  const char *type() const override { return "crossing"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // The round of this number on a display with this seed. place, animals: those the options name, or kTour and 0. The
  // test reads them too.
  struct Bill {
    int place, animals;
    uint32_t draw;
  };
  static Bill bill_of(uint32_t seed, uint32_t number, int place, int animals);

 private:
  using Round = CrossingRound;
  static constexpr int kWidth = Round::kLanes * Round::kWide, kHeight = Round::kSpan;

  // A round, and its ground: what does not move, painted once. The water is drawn at each step, over nothing.
  struct Stage {
    bool begun{false};
    uint32_t number{0};
    int painted{0};              // columns
    Round round;
    std::vector<uint8_t> ground;  // 192 x 64 pixels of three bytes
    std::vector<uint8_t> light;   // the glow of the lamps, a byte per pixel; empty where there is no night
  };

  void play_(uint64_t step);
  void prepare_(Stage &stage, uint32_t number) const;
  void take_colors_();

  void draw_ground_(Pen &pen) const;
  void draw_water_(Pen &pen, int y, int lane) const;
  void draw_ripple_(Pen &pen, const Round::Event &event) const;
  void draw_lane_(Pen &pen, int index) const;
  void draw_headlights_(Pen &pen, int middle, int from, int toward) const;
  void draw_thing_(Pen &pen, const Round::Lane &lane, const Round::Thing &thing, int left, int top) const;
  void draw_signals_(Pen &pen, int index) const;
  void draw_event_(Pen &pen, const Round::Event &event) const;
  void draw_animals_(Pen &pen) const;
  void draw_walker_(Pen &pen, const Round::Animal &animal) const;
  void draw_flight_(Pen &pen, const Round::Animal &animal) const;
  void draw_weather_(Pen &pen) const;
  void draw_dots_(Pen &pen) const;
  void draw_words_(Pen &pen) const;

  int stay_place_;            // the one the option names, or kTour
  int stay_animals_;          // 1 to 10, 0: another number each round
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};

  Stage stages_[2];  // this round, and the next one: its ground is painted a few columns a step before it is shown
  int shown_{0};
  int at_{0};  // the step of the round that is drawn

  uint8_t swell_[256];          // half a wave of the water, by its angle
  zilloscope::Rgb water_[256];  // its colour, by the sum of two waves
  int water_of_{-1};            // the place that these are of
};

// Adds the "crossing" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_crossing(zilloscope::Registry &registry);

}  // namespace megazillo
