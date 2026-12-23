#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "drawing.h"

namespace megazillo {

class Pen;
namespace train {
struct Car;
struct Kind;
struct Land;
}  // namespace train

// A train on its way through a land, drawn from the seed of its ride and the time alone: nothing is kept from one frame
// to the next. The ground is a plane in perspective: a pixel of row y is worth zoom(y) pixels of the rails, and what
// stands on it stands at a place of that plane.
class TrainRide {
 public:
  // In the order of the options `style` and `landscape`.
  enum Style : int { STEAM, BULLET, FREIGHT, NIGHT, FRONTIER, METRO };
  enum Landscape : int { COUNTRY, BAY, PLAINS, NORTH, DESERT, CITY };
  static constexpr int kTrains = 6;

  void begin(uint32_t seed, int style, int landscape);
  // time: since the ride began, in 256ths of a step of 33 ms. hour: a place in the day, 0 to 1 (from 5 in the morning,
  // the night from 0.75), below 0 for a day that goes by. weather: the petals, the snow, the rain and the storms.
  void render(Pen &pen, uint64_t time, float hour, bool weather) const;

 private:
  static constexpr int kCars = 13, kStars = 60, kNoise = 256;
  struct Coach {
    const train::Car *car;
    int16_t at;      // its left column, from the nose of the train
    bool reversed;   // the engine at the other end
    int8_t paint;    // of its containers, -1 for none
  };
  struct Star {
    uint8_t x, y, phase;
  };
  struct Moment;   // the time, the place and the light of a frame
  struct Skyline;  // the outline of the city's towers

  void couple_(const train::Car &car, bool reversed = false, int paint = -1);
  float noise_(float u) const;
  const train::Kind &kind_(int64_t stretch) const;
  float nose_(const Moment &now) const;

  void sky_(Pen &pen, const Moment &now) const;
  void horizon_(Pen &pen, const Moment &now) const;
  void range_(Pen &pen, const Moment &now, float high, float wide, float snow_line, zilloscope::Rgb rock) const;
  void hills_(Pen &pen, const Moment &now, zilloscope::Rgb green) const;
  void ridge_(Pen &pen, const Moment &now) const;
  void taiga_(Pen &pen, const Moment &now) const;
  void volcano_(Pen &pen, const Moment &now) const;
  void mesas_(Pen &pen, const Moment &now) const;
  void ground_(Pen &pen, const Moment &now, int bottom) const;
  void things_(Pen &pen, const Moment &now) const;
  void bank_(Pen &pen, const Moment &now) const;
  void city_(Pen &pen, const Moment &now) const;
  template<typename Draw> void each_tower_(const Moment &now, int layer, const Draw &draw) const;
  void towers_(Pen &pen, const Moment &now, int layer, const Skyline &skyline) const;
  void street_(Pen &pen, const Moment &now) const;
  void wires_(Pen &pen, const Moment &now) const;
  void cars_(Pen &pen, const Moment &now) const;
  void smoke_(Pen &pen, const Moment &now, int x0) const;
  void front_(Pen &pen, const Moment &now) const;
  void air_(Pen &pen, const Moment &now) const;

  uint32_t seed_{0};
  int style_{0}, landscape_{0};
  int long_{1};  // a stretch of country, in pixels of the rails
  Coach coaches_[kCars];
  int count_{0}, length_{0};
  float noise_table_[kNoise];
  int8_t waves_[256];  // the sine table in 64ths, for the water
  Star stars_[kStars];
  std::vector<uint8_t> night_;  // the sky of the city, a colour per row
};

// Six trains seen from outside, each in a land of its own: a steam train in the country, a high-speed one by a volcano,
// a freight train on the plains, a night express in the snow, a frontier train in a desert, a metro in a city at night.
// The camera stays by the engine, slides along the cars to the last one and comes back. The drawings are in train_art.h
// and train_scenery_art.h.
// Options: style tour (the default: each train in turn, 40 s each, in a new order each round; a cliff passes in front
// and hides the change), steam, bullet, freight, night, frontier or metro; landscape own (the train's, the default),
// country, bay, plains, north, desert or city; light cycle (a day in 4 minutes, the default), morning, day, evening or
// night (the city's is always the night's); weather (petals, snow, rain, storms, on by default); speed.
class TrainEffect : public zilloscope::Effect {
 public:
  explicit TrainEffect(const zilloscope::Params &params);
  const char *type() const override { return "train"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  static constexpr int kChapter = 1212, kCliff = 34;  // of the tour, in steps: a train, half the way of the cliff

  void begin_(uint32_t chapter);
  bool cliff_(Pen &pen, float t, bool ask) const;

  int style_;      // a TrainRide::Style, or kTour
  int landscape_;  // a TrainRide::Landscape, -1 for the train's
  float hour_;     // of TrainRide::render
  bool weather_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  uint32_t chapter_{0};  // the one the ride is of
  bool begun_{false};
  TrainRide ride_;
};

// Adds the "train" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_train(zilloscope::Registry &registry);

}  // namespace megazillo
