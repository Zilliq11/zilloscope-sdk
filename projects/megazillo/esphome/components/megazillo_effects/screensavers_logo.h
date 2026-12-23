#pragma once
#include <cstdint>

#include "screensaver.h"

namespace megazillo {

// The corner: a logo bounces and changes colour at each edge, and everybody hopes to see it hit a corner. It does, exactly
// once a chapter, with fireworks, at a step drawn at the start. No memory: its place is a triangle wave of the time counted
// from that step. The logo is in screensavers_logo_art.h.
class LogoSaver : public ScreenSaver {
 public:
  void begin(uint32_t seed, int length) override;
  void draw(Pen &pen, int at) override;

  struct Place {
    int x, y;
  };
  Place place(float t) const;  // its top left corner, t steps after the corner
  int hit() const { return hit_; }

 private:
  bool once_(int length) const;
  void fireworks_(Pen &pen, int t) const;

  uint32_t seed_{0};
  int hit_{0};            // the step of the corner
  float vy_{0};           // in pixels per step
  bool left_{false}, top_{false};  // which corner
};

}  // namespace megazillo
