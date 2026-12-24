#pragma once
// The chapters of the home computer (demo.h, style home): copper, scroller, rotozoom, solids, ball, beads, twister,
// circles, each one drawn the way these machines did it: a colour a row, a texture read along slanted lines, faces
// filled a row at a time, a picture made in advance.
#include <cstdint>
#include <vector>

#include "demo_kit.h"

namespace megazillo {
namespace demo {

class HomeStyle : public Style {
 public:
  enum Chapter { COPPER, SCROLLER, ROTOZOOM, SOLIDS, BALL, BEADS, TWISTER, CIRCLES, kCount };
  static constexpr int kBeads = 64;

  HomeStyle();
  void draw(Pen &pen, const Moment &moment) override;
  int pieces(int chapter) const override;
  int place(int chapter) const override { return chapter == CIRCLES ? 1 : 0; }

 protected:
  void make(int chapter, int piece) override;

 private:
  // The first place, in the internal memory with the effect: both are read in no order.
  static constexpr int kTile = 64;   // the side of the four tiles of `rotozoom`
  static constexpr int kRadius = 21;  // of the ball
  static constexpr int kBallSide = 2 * kRadius + 1;
  struct Ball {
    // For each pixel of the ball: how far round it is, in 512ths of a turn; its light, and in the highest bit whether
    // its band of squares begins with the other colour.
    int8_t round[kBallSide][kBallSide];
    uint8_t light[kBallSide][kBallSide];
    uint8_t half[kBallSide];  // of the width of a row
  };
  union Near {
    uint8_t tiles[kTile * kTile];  // the number of a colour
    Ball ball;
  };
  // The second one: the distance from the centre of the circles, in 256ths of a ring, for a quarter of the reach.
  static constexpr int kFarColumns = 168, kFarRows = 60;

  // What a frame works with, off the stack of the display's loop.
  static constexpr int kLevels = 64;  // of the light of `rotozoom`
  struct Slice {  // a column of `twister`
    float angle, radius, middle;
  };
  union Work {
    Work() {}
    uint32_t tones[kLevels * 8];
    uint32_t ball_tones[2][128];
    struct {
      Point at[kBeads];
      int order[kBeads];
    } beads;
    Slice slices[kWidth];
  };

  void make_tiles_(int row);
  void make_ball_(int row);
  void make_distances_(int row);

  void copper_(Pen &pen, const Moment &now) const;
  void scroller_(Pen &pen, const Moment &now) const;
  void rotozoom_(Pen &pen, const Moment &now);
  void solids_(Pen &pen, const Moment &now) const;
  void ball_(Pen &pen, const Moment &now);
  void beads_(Pen &pen, const Moment &now);
  void twister_(Pen &pen, const Moment &now);
  void circles_(Pen &pen, const Moment &now) const;

  Near near_;
  Work work_;
  std::vector<uint16_t> distances_;
};

}  // namespace demo
}  // namespace megazillo
