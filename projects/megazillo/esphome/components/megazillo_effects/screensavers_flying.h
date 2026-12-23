#pragma once
#include <cstdint>

#include "drawing.h"
#include "screensaver.h"

namespace megazillo {

// Flying sets: winged television sets, doughnuts and slices of toast that cross the night, each on a slanted lane of its
// own; the far ones are drawn first, darker and slower. No memory: everything comes from the time. The drawings are in
// screensavers_flying_art.h.
class FlyingSaver : public ScreenSaver {
 public:
  void begin(uint32_t seed, int length) override;
  void draw(Pen &pen, int at) override;

 private:
  static constexpr int kThings = 26, kStars = 46, kDepths = 3;

  void sky_(Pen &pen, int at) const;
  void thing_(Pen &pen, int at, int i) const;

  uint32_t seed_{0};
  Inks bodies_[kDepths], wings_[kDepths];  // the colours at each distance; wings_: of the far wing
};

}  // namespace megazillo
