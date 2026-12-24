#pragma once
// The window of the storm effect (storm.h): the city out of focus behind the glass, drops that hold it sharp and upside
// down, a cat who watches them run.
#include <vector>

#include "storm_city.h"
#include "storm_place.h"

namespace megazillo {
namespace storm {

class Window : public Place {
 public:
  explicit Window(bool cat);
  void draw(Pen &pen, int at) override;

  const Sign (&signs() const)[kHung] { return signs_; }

 private:
  static constexpr int kGlass = 60;                      // rows of the display above the sill
  static constexpr int kCellsWide = kWidth / 4, kCellsHigh = kHeight / 4;
  struct Runner;

  void begin_() override;
  int pieces_() const override;
  void paint_(int piece) override;
  void blur_rows_(int from, int to);
  void blur_columns_(int from, int to);
  void shrink_rows_(int from, int to);

  Runner runner_(int index, int at) const;
  void draw_city_(Pen &pen, const Flash &flash) const;
  void draw_far_lights_(Pen &pen, int at) const;
  void draw_drop_(Pen &pen, float x, float y, float r, const Flash &flash, int solid) const;
  void draw_runner_(Pen &pen, const Runner &runner, const Flash &flash) const;
  void draw_frame_(Pen &pen, const Flash &flash) const;
  void draw_cat_(Pen &pen, int at, const Flash &flash) const;
  void draw_mug_(Pen &pen, int at) const;

  bool cat_;
  Houses houses_;
  Sign signs_[kHung];
  std::vector<uint8_t> sharp_, soft_;             // the city, 192 x 64 pixels of three bytes each
  uint8_t small_[kCellsHigh][kCellsWide * 3];     // the sharp one, a pixel for 4 x 4: what a drop holds
};

}  // namespace storm
}  // namespace megazillo
