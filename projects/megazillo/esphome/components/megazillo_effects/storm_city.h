#pragma once
// The city of the storm effect, behind the window and along the street: its sky, its houses, its neon signs.
#include <cstdint>

#include "storm_art.h"
#include "storm_weather.h"

namespace megazillo {

class Pen;

namespace storm {

// ======================= painted once a round =======================

// Rows of the night sky, from the top of the display; `bottom`: where it is the palest.
void paint_sky(uint8_t *pixels, int from, int to, int bottom, const Mood &mood, uint32_t number);

// The houses side by side, from left to right: those far away, then the near ones in front of them.
class Houses {
 public:
  struct Look {
    bool far;
    int ground, tall;  // the row of their feet; the tallest
  };
  // Pieces that paint a whole row of them: a near house, or two far ones, which are narrower.
  static constexpr int kFarPieces = 13, kNearPieces = 16;

  void begin(uint32_t seed, uint32_t number, uint32_t city);
  // To paint, in this order: the pieces of the far ones, then those of the near ones.
  void paint(uint8_t *pixels, const Mood &mood, const Look &look, int piece);
  zilloscope::Rng &rng() { return rng_; }  // for what comes after them

  // The first row that something hides, for each column.
  const uint8_t *tops() const { return tops_; }

  // The masts of the tallest of the far ones: a red light at the top.
  struct Mast {
    int16_t x, y;
  };
  const Mast *begin_masts() const { return masts_; }
  const Mast *end_masts() const { return masts_ + mast_count_; }

 private:
  static constexpr int kMostMasts = 2 * kFarPieces;
  void build_(Pen &pen, const Mood &mood, const Look &look);

  zilloscope::Rng rng_;
  int x_{0};  // where the next one goes
  uint8_t tops_[kWidth];
  Mast masts_[kMostMasts];
  int mast_count_{0};
};

// ======================= the neon signs =======================

struct Sign {
  const char *text;
  bool down;  // a letter under the other
  int16_t x, y, w, h;
  zilloscope::Rgb color;
  uint32_t id;  // of its flicker
};
constexpr int kHung = 6;  // signs at once

// Hangs them from the column x0 to x1, between the rows y0 and y1.
void hang_signs(Sign (&signs)[kHung], zilloscope::Rng &rng, int x0, int x1, int y0, int y1);
// The light of a sign at a step: 1, or less when it flickers.
float light_of(const Sign &sign, int at);
void draw_sign(Pen &pen, const Sign &sign, float light);

}  // namespace storm
}  // namespace megazillo
