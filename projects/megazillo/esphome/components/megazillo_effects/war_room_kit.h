#pragma once
// What the styles of the war room share (war_room.cpp, war_room_film.cpp): how things slow down and cool, the text, the
// mushroom cloud.
#include <algorithm>
#include <cstdint>

#include "../zilloscope_fx/fx.h"
#include "pen.h"

namespace megazillo {
namespace war_room {

// e^-x for x >= 0, the same float everywhere: a table for the whole part, a polynomial for the rest.
inline float decay(float x) {
  static constexpr float kWhole[] = {1.0f,          0.36787944f,   0.13533528f,   0.04978707f,
                                     0.01831564f,   0.006737947f,  0.002478752f,  0.000911882f};
  if (!(x > 0))
    return 1;
  if (x >= 8)
    return 0;
  const int whole = int(x);
  const float f = x - float(whole);
  return kWhole[whole] * (1 - f * (1 - f * (0.5f - f * (0.16666667f - f * (0.04166667f - f * 0.008f)))));
}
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
