#pragma once
// The race of the tiny racers (tiny_racers.h), without any drawing: the road that goes round a table, and four drivers
// who play by themselves. Whoever is left behind, out of the picture, is out; the last one scores, and all start again
// from there; three points win. A race follows from its place and its draw alone, step by step.
#include <cmath>
#include <cstdint>

#include "../zilloscope_fx/fx.h"
#include "../zilloscope_gfx/rng.h"

namespace megazillo {
namespace tiny_racers {

// The tables that they race on, in the order of the tour.
enum Place : uint8_t { BREAKFAST, DESK, WORKBENCH, BILLIARDS, BATH, POND, BEDROOM, GARDEN, kPlaceCount };

struct Point {
  float x, y;
};

// The direction of (x, y) in steps of the sine table, -128 to 128 (256 a turn): an arctangent by a polynomial, within
// 0.001 step, in plain floats.
inline float direction(float x, float y) {
  const float wide = std::fabs(x), high = std::fabs(y), most = wide > high ? wide : high;
  if (!(most > 0))
    return 0;
  const float t = (wide > high ? high : wide) / most, q = t * t;
  float a = t * (40.738205f + q * (-13.457612f + q * (7.339605f + q * (-3.468630f + q * 0.848898f))));
  if (high > wide)
    a = 64 - a;
  if (x < 0)
    a = 128 - a;
  return y < 0 ? -a : a;
}
// The same angle between -128 and 128.
inline float half_turn(float a) { return a - 256 * zilloscope::fx::floor(a / 256 + 0.5f); }

// The road: a closed line through the points of its place, mirrored or not. A place along it is counted in marks, 4
// pixels apart; across it, in pixels from its middle.
class Circuit {
 public:
  static constexpr int kWide = 600, kHigh = 200;  // the table
  static constexpr float kRoad = 21;              // half the width of the road
  static constexpr float kApart = 4;              // pixels from a mark to the next
  static constexpr int kMost = 352;               // marks
  static constexpr int kSpills = 4;
  struct Spill {  // on the road: who drives in it spins
    int s;
    float d, radius;
    int shape;
  };

  // In parts of about the same length: the road, then the map of what is near it, some rows at a time, downwards then
  // upwards.
  static constexpr int kBands = 5, kParts = 1 + 2 * kBands;
  void begin(Place place, uint32_t draw, int part);

  int count() const { return count_; }  // marks
  int wrap(int i) const {
    i %= count_;
    return i < 0 ? i + count_ : i;
  }
  Point mark(int i) const { return {x_[i], y_[i]}; }
  // Where a place of the road is, s any number.
  Point at(float s, float d = 0) const;
  float turn(float s) const;  // where the road goes, in steps of the sine table
  float bend(int i) const { return bend_[wrap(i)]; }  // how much it turns, in radians a pixel
  int jump() const { return jump_; }                  // the ramp: the first mark after it
  int spill_count() const { return spill_count_; }
  const Spill &spill(int i) const { return spills_[i]; }

  // How far a point of the table is from the middle of the road, and where along it, in pixels.
  struct Off {
    float away, along;
  };
  Off off(float x, float y) const;
  // The same for a row of the table, the middle of the pixels x0 to x1 (excluded): kOn on the road, kEdge within `edge`
  // pixels of its side, and there only, how far along.
  static constexpr uint8_t kOn = 1, kEdge = 2;
  void row(int y, int x0, int x1, float edge, uint8_t *kinds, float *along) const;

  // What is left of the draw for the things of the table.
  zilloscope::Rng draws() const { return rng_; }

 private:
  static constexpr int kCell = 4, kColumns = kWide / kCell, kRows = kHigh / kCell;  // of the map
  static constexpr uint16_t kNone = 0xFFFF;
  static float middle(int cell) { return float(cell * kCell) + kCell / 2.0f; }

  void draw_road_(Place place);
  void draw_spills_();
  void sweep_(int row, int step);
  int straight_(int from) const;
  float square_(int i, float x, float y) const {
    const float a = x - x_[i], b = y - y_[i];
    return a * a + b * b;
  }
  Off off_from_(int i, float x, float y) const;

  zilloscope::Rng rng_;
  int count_{0}, jump_{0}, spill_count_{0};
  Spill spills_[kSpills];
  float x_[kMost], y_[kMost], angle_[kMost], bend_[kMost];
  float ahead_x_[kMost], ahead_y_[kMost];       // the road's direction: its cosine and its sine
  uint16_t nearest_[size_t(kColumns) * kRows];  // the mark nearest to the middle of each cell
};

class Race {
 public:
  static constexpr int kSlot = 1380;   // steps, 45.5 s, whatever happens in it
  static constexpr int kStart = 74;    // they wait until then
  static constexpr int kGoal = 3;      // points
  static constexpr int kRest = 60;     // steps after a point
  static constexpr int kDrivers = 4;
  static constexpr int kMostMarks = 160, kMostPuffs = 48;
  // The race ends at the first point scored after kLast, whoever leads; from kStop on, who is ahead scores at once.
  static constexpr int kLast = kSlot - 330, kStop = kSlot - 200;
  static constexpr int kViewWide = 192, kViewHigh = 64;

  struct Car {
    int points;
    int place;           // on the starting line
    int out;             // the step they were left behind at, 0 while they race
    float s, d;          // on the road
    float v;             // speed, in pixels a step
    float lane;          // where they want to be across the road
    float slide, steer;  // radians
    int spin;            // steps left
    float form;          // how fast they are in this heat
    int think, late;
    float x, y, high;  // on the table; high: above it, in a jump, 0 to 1
    float angle;       // where they look, in steps of the sine table
  };
  struct Mark {  // left on the table by who slides
    float x, y, ahead_x, ahead_y;
    int at;
  };
  struct Puff {  // of dust, or of who is out
    float x, y;
    int at, driver;  // -1 for dust
  };

  void begin(const Circuit &circuit, uint32_t draw);
  void step();

  int at() const { return at_; }          // steps played
  int over() const { return over_; }      // the step it ended at, 0 before
  int winner() const { return winner_; }  // once it is over
  int heat() const { return heat_; }
  bool waiting() const { return wait_ > 0; }  // on the starting line
  int rest() const { return rest_; }          // steps left before the next heat, once a point is scored
  int scored() const { return scored_; }      // who took the last one
  const Car &car(int i) const { return cars_[i]; }
  int alive() const;
  int leader() const;  // among those who race
  int mark_count() const { return mark_count_; }
  const Mark &mark(int i) const { return marks_[(first_mark_ + i) % kMostMarks]; }  // the oldest first
  int puff_count() const { return puff_count_; }
  const Puff &puff(int i) const { return puffs_[(first_puff_ + i) % kMostPuffs]; }
  // The pixel of the table in the top left corner of the picture.
  int view_x() const;
  int view_y() const;

 private:
  void line_up_(float s);
  void place_(Car &car);
  void think_(Car &car, float bend);
  void drive_(Car &car, const Car &lead, const Car &last);
  void push_apart_();
  void judge_(Car &lead, Car &last);
  void look_(const Car &lead, float follow);
  Point view_() const;
  void add_puff_(float x, float y, int driver);

  const Circuit *circuit_{nullptr};
  zilloscope::Rng rng_;
  int at_{0}, over_{0}, winner_{0}, heat_{0}, wait_{0}, since_{0}, rest_{0}, scored_{0};
  Car cars_[kDrivers];
  Point eye_{};  // the middle of the picture, before the sides of the table hold it
  int first_mark_{0}, mark_count_{0}, first_puff_{0}, puff_count_{0};
  Mark marks_[kMostMarks];
  Puff puffs_[kMostPuffs];
};

}  // namespace tiny_racers
}  // namespace megazillo
