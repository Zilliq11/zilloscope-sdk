#pragma once
// What drives and flies in the getaway (getaway.h): the drawings of getaway_art.h, turned at any angle and at any size.
// Four points a pixel, in whole numbers, once for the vehicle and for its shadow.
#include <cstdint>
#include <memory>

#include "getaway_art.h"
#include "getaway_view.h"

namespace megazillo {
namespace getaway {

class Garage {
 public:
  Garage();

  // On the display: its middle, its angle on the sine table, 0 to the right, its length in pixels.
  struct Pose {
    float x, y, angle, size;
  };
  // Where its shadow is from it, in pixels, and how dark: 256 for black.
  struct Shadow {
    int x, y, part;
  };
  static constexpr int kTaxiPaints = kPaintCount;  // after the paints: the taxi's yellow
  // light: 256 for its colours as they are.
  void draw(uint8_t *pixels, VehicleKind kind, int paint, const Pose &pose, const Shadow &shadow, int light = 256);
  void draw_copter(uint8_t *pixels, const Pose &pose, const Shadow &shadow);

  size_t bytes() const { return sizeof(*this) + sizeof(Shot); }

 private:
  static constexpr int kHigh = 14, kMostWide = 44, kMostInks = 24, kSide = 60;
  struct Picture {
    int16_t wide;
    uint8_t ink[kHigh][kMostWide];  // 0: nothing
  };
  // The colour of an ink in two words: its red and its blue; its green, and one more point.
  struct Color {
    uint32_t red_blue, green_one;
  };
  using Palette = Color[kMostInks];
  // A vehicle as it comes out: for each pixel the sum of its points, 8 bits a colour, and how many there are.
  struct Shot {
    uint32_t pixels[kSide * kSide];
    int16_t from[kSide], to[kSide];  // the columns of each row
  };

  void take_(const Picture &picture, const Palette &palette, const Pose &pose, const Shadow &shadow);
  void put_(uint8_t *pixels, const Shadow &shadow, int light) const;

  Picture pictures_[kVehicleKinds + 1]{};  // the helicopter last
  Palette palettes_[kPaintCount + 2]{};    // the paints, the taxi's, the helicopter's; nothing for the ink 0
  std::unique_ptr<Shot> shot_;
  int left_{0}, top_{0}, rows_{0};  // where it is on the display
};

}  // namespace getaway
}  // namespace megazillo
