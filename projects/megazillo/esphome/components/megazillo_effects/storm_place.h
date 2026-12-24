#pragma once
// A place of the storm effect (storm.h): the window, the street or the sea. What does not move there is painted once a
// round, piece by piece over the end of the round before; the rest is drawn at each step, from the seed, the number of
// the round and the step alone.
#include <cstdint>

#include "storm_weather.h"

namespace megazillo {

class Pen;

namespace storm {

struct Round {
  uint32_t seed{0}, number{0};
  int mood{0};  // of the colours, in storm_art.h
};

class Place {
 public:
  static constexpr int kPaintSteps = 120;  // over which a round is painted ahead

  virtual ~Place() = default;

  // Paints a round as far as it should be, this many steps after its painting began: all of it from kPaintSteps on. The
  // pieces always follow the same order, however many are painted at once.
  void paint(const Round &round, int steps) {
    if (!begun_ || round.seed != round_.seed || round.number != round_.number) {
      begun_ = true;
      round_ = round;
      painted_ = 0;
      lightning_.draw(round.seed, round.number);
      begin_();
    }
    const int due = steps < kPaintSteps ? pieces_() * steps / kPaintSteps : pieces_();
    while (painted_ < due)
      paint_(painted_++);
  }
  // Draws a step of the round that is painted, the whole display.
  virtual void draw(Pen &pen, int at) = 0;

  const Lightning &lightning() const { return lightning_; }

 protected:
  virtual void begin_() = 0;
  virtual int pieces_() const = 0;
  virtual void paint_(int piece) = 0;

  Round round_;
  Lightning lightning_;

 private:
  bool begun_{false};
  int painted_{0};  // pieces
};

}  // namespace storm
}  // namespace megazillo
