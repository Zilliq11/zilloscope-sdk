#pragma once
// The street of the storm effect (storm.h): neon signs, umbrellas, cars and a bus, and all of it again on the wet road.
#include <vector>

#include "storm_city.h"
#include "storm_place.h"

namespace megazillo {
namespace storm {

class Street : public Place {
 public:
  Street();
  void draw(Pen &pen, int at) override;

  const Sign (&signs() const)[kHung] { return signs_; }

 private:
  static constexpr int kGround = 46;  // the first row of the pavement; the road is under it
  static constexpr int kWetRows = kHeight - kGround;
  static constexpr int kCars = 7, kWalkers = 7;
  struct Car {
    int16_t from;    // the step it comes at
    int8_t speed;    // tenths of a pixel a step
    uint8_t paint;
    bool right, bus;
  };
  struct Walker {
    int16_t from;   // a column
    int8_t speed;   // hundredths of a pixel a step
    uint8_t color;  // of the umbrella
  };

  void begin_() override;
  int pieces_() const override;
  void paint_(int piece) override;
  void open_shops_();

  void draw_sky_(Pen &pen, const Flash &flash) const;
  void draw_lights_(Pen &pen, int at) const;
  void draw_walkers_(Pen &pen, int at) const;
  void draw_wet_ground_(Pen &pen, int at, const Flash &flash) const;
  void draw_car_(Pen &pen, const Car &car, int at) const;
  void draw_splashes_(Pen &pen, int at) const;

  Houses houses_;
  Sign signs_[kHung];
  Car cars_[kCars];
  Walker walkers_[kWalkers];
  std::vector<uint8_t> back_;    // above the pavement, 192 x 46 pixels of three bytes
  // The wet ground, 192 x 18 bytes each, always the same: how much its ripples move the picture that a pixel mirrors,
  // in 64ths; how much of that picture it gives back, in 256ths.
  std::vector<uint8_t> ripple_, wet_;
};

}  // namespace storm
}  // namespace megazillo
