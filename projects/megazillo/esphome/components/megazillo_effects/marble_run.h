#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

class Pen;

// The machine of the marble run, in units of a pixel of the display seen whole. A marble leaves the lift every kPeriod
// steps and takes one of three ways, in an order that never changes. Each way is followed once, in build(): gravity on
// the slopes, arcs in the air. It gives a table, a place per step: where a marble is depends on its number and on the
// time, nothing else, and a mirror that joins at any time has nothing to catch up.
class MarbleMachine {
 public:
  static constexpr int kPeriod = 40;  // 1.3 s
  static constexpr float kRadius = 2.4f;
  static constexpr int kBars = 4;
  // The box at the foot of the lift, from the left edge down to the floor: marbles meet there, behind it.
  static constexpr int kBoxRight = 16, kBoxTop = 57;

  enum Way : uint8_t { BARS, WHEEL, BOWL };
  static constexpr int kWays = 3;
  static Way way_of(uint32_t marble) { return marble & 1 ? (marble & 2 ? BOWL : WHEEL) : BARS; }

  struct Point {
    float x, y;
  };
  // The middle of a marble that rolls on a rail follows `count` points from points()[first]; the rail is kUnder away
  // from them, below, or on one side of the way when it turns over: 1 on its right, -1 on its left, 0 for below.
  static constexpr float kUnder = 3;
  struct Rail {
    int first, count, side;
    bool posts;  // it stands on some
  };
  // The steps of a way where something happens to its marble.
  struct Marks {
    int share;        // on the see-saw (every way)
    int drum;         // it jumps (wheel and bowl)
    int gate;         // to the wheel or to the bowl
    int wheel, bell;  // in a cup, out of it
    int bars[kBars];  // it touches them
  };

  void build();

  int length(Way way) const { return length_[way]; }
  int longest() const { return longest_; }
  const Marks &marks() const { return marks_; }
  const std::vector<Rail> &rails() const { return rails_; }
  const std::vector<Point> &points() const { return points_; }
  // The middle of a marble, `part` of a step (0 to 1) after a step of its way.
  Point place(Way way, int step, float part = 0) const;
  // What the close up looks at: a marble from the box to the end of the gutter, then another that takes another way.
  struct Followed {
    Way way;
    int step;
  };
  static Followed followed(uint64_t step);
  Point eye(uint64_t step, float part) const;

 private:
  class Tracer;
  static constexpr float kFine = 128;  // of a unit, in the tables
  struct Place {
    int16_t x, y;
  };

  std::vector<Place> places_;  // of the three ways, one after the other: 10 KB
  int first_[kWays]{}, length_[kWays]{}, longest_{0};
  Marks marks_{};
  std::vector<Point> points_;
  std::vector<Rail> rails_;
};

// A marble run: a lift, a loop, a see-saw that shares the marbles out, then a zigzag and four bars that ring on the
// left, a jump through a ring, a big wheel or a bowl on the right. Its colours and drawings are in marble_run_art.h.
// Options: style workshop (the whole machine, in wood and steel, the default) or close_up (twice as large, a toy in the
// open air: the display follows a marble, then another); neon (lines of light in the dark, a trail behind each marble;
// off by default); speed.
class MarbleRunEffect : public zilloscope::Effect {
 public:
  explicit MarbleRunEffect(const zilloscope::Params &params);
  const char *type() const override { return "marble_run"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  struct Moment {  // a step, and the part of the next one that is gone (0 at speed 1)
    uint64_t step;
    float part;
  };
  struct Stage;  // the machine on the display, at its scale

  void mix_palette_();
  void paint_();
  void lift_(const Stage &stage, const Moment &at) const;
  void switches_(const Stage &stage, const Moment &at) const;
  void wheel_(const Stage &stage, const Moment &at) const;
  void instruments_(const Stage &stage, const Moment &at) const;
  void marbles_(const Stage &stage, const Moment &at) const;

  bool close_up_, neon_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  int scale_;                  // pixels per unit of the machine
  uint32_t seed_{0};
  MarbleMachine machine_;
  // What never moves, painted once: a byte per pixel (12 KB, 48 KB in the close up, wider and higher than the display),
  // the letter of its colour in marble_run_art.h, or from kLit a piece of the wall and the light of the lamps on it.
  static constexpr int kLit = 128, kLights = 42;  // 3 kinds of pieces x 42 lights
  std::vector<uint8_t> picture_;
  zilloscope::Rgb palette_[256];
};

// Adds the "marble_run" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_marble_run(zilloscope::Registry &registry);

}  // namespace megazillo
