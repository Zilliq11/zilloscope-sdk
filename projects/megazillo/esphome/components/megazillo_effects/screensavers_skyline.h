#pragma once
#include <cstdint>
#include <vector>

#include "screensaver.h"

namespace megazillo {

// Skyline: a town at night drawn only by its windows, that light up one by one, then go out towards the end of the chapter;
// stars, a moon, a beacon, a plane, a shooting star now and then. No memory: each window has the steps when it lights up
// and when it goes out.
class SkylineSaver : public ScreenSaver {
 public:
  void begin(uint32_t seed, int length) override;
  void draw(Pen &pen, int at) override;

 private:
  static constexpr int kStars = 90;
  struct Window {
    uint8_t x, y;
    uint8_t kind;  // 0: a television, 1 and 2: a warm lamp, else a plain one
    uint16_t on, off;
  };

  void sky_(Pen &pen, int at) const;
  void town_(Pen &pen, int at) const;

  uint32_t seed_{0};
  uint8_t top_[Pen::kWidth];    // the first row of the building in each column
  uint8_t shade_[Pen::kWidth];  // which of the three
  int mast_{0};                 // the column of the beacon, on the highest one
  std::vector<Window> windows_;
};

}  // namespace megazillo
