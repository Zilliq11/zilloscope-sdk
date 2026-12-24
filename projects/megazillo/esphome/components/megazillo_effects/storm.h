#pragma once
#include <cstdint>
#include <memory>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "storm_place.h"

namespace megazillo {

// A storm by night, a round every 40 s, in three places in turn: behind a window (storm_window.h), down in the street
// (storm_street.h), out at sea (storm_sea.h). Another city, other lights and other strikes of lightning each round
// (storm_weather.h), in three moods of colours. The drawings and the colours to change are in storm_art.h.
// Nothing is kept from a frame to the next but what a round paints once, ahead of it: a frame depends on the seed and
// on the time alone.
// Options: place (tour, the three in turn, the default; or window, street, sea); cat (the cat of the window and its mug,
// on by default); speed.
class StormEffect : public zilloscope::Effect {
 public:
  static constexpr int kPlaces = 3;

  explicit StormEffect(const zilloscope::Params &params);
  const char *type() const override { return "storm"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // The round of this number on a display with this seed. place: the one the option names, or kTour. The test reads it
  // too.
  struct Bill {
    int place, mood;
  };
  static Bill bill_of(uint32_t seed, uint32_t number, int place);

 private:
  storm::Place &paint_(uint32_t number, int steps);

  int stay_;                   // the place that the option names, or kTour
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  // The three places in the tour, where the next round is always another one; else twice the same one, by turns.
  std::unique_ptr<storm::Place> places_[kPlaces];
};

// Adds the "storm" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_storm(zilloscope::Registry &registry);

}  // namespace megazillo
