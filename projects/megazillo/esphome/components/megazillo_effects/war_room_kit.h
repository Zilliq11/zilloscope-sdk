#pragma once
// What the styles of the war room share (war_room.cpp, war_room_film.cpp): how things slow down and cool, the text, the
// mushroom cloud.
#include <algorithm>
#include <cstdint>

#include "../zilloscope_fx/fx.h"
#include "pen.h"

namespace megazillo {
namespace war_room {

using zilloscope::fx::decay;  // e^-x for x >= 0, the same float everywhere
// From 0 to 1, at first quickly.
inline float ease(float t, float tau) { return 1 - decay(t / tau); }

inline float unit01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// The angle of a vector, 256 a turn, clockwise from the right (y goes down): at start() only.
float direction(int x, int y);

inline void write(zilloscope::fx::Fb &fb, int x, int y, const char *text, zilloscope::Rgb c, int scale = 1) {
  fb.text(float(x), float(y), text, c.r, c.g, c.b, scale, scale);
}

// The mushroom cloud: puffs of smoke, the farthest first. Its cap is a ring of them that rolls, over its stem and the dust
// at its foot. A puff is hotter below: one colour a row.
class Cloud {
 public:
  // s: the seconds since the blast; ground: the row where it stands; colors: 256 of them, from cold to hot.
  void draw(Pen &pen, float s, int ground, uint32_t seed, const zilloscope::Rgb *colors);

 private:
  static constexpr int kDust = 26, kStem = 20, kAround = 16, kAcross = 6, kTop = 9;
  static constexpr int kPuffs = kDust + kStem + kAround * kAcross + kTop;
  struct Puff {
    float depth, x, y, r, heat;
  };
  Puff puffs_[kPuffs];  // of the frame being drawn: too much for the stack of the task that draws (3 KB of its 8)
};

}  // namespace war_room
}  // namespace megazillo
