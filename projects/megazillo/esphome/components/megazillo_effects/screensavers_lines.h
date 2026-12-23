#pragma once
#include <cstdint>

#include "screensaver.h"

namespace megazillo {

// Lines: two shapes whose corners bounce on the edges, and their echoes behind them, in colours that turn slowly. No
// memory: a corner's place is a triangle wave of the time.
class LinesSaver : public ScreenSaver {
 public:
  void begin(uint32_t seed, int length) override;
  void draw(Pen &pen, int at) override;

 private:
  static constexpr int kShapes = 2, kCorners = 4, kEchoes = 9;
  struct Corner {
    float x, y, vx, vy;
  };
  Corner corners_[kShapes][kCorners];
};

}  // namespace megazillo
