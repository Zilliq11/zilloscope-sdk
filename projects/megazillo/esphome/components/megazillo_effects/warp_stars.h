#pragma once
// The stars of the warp effect, the same ones in its usual jump (warp.cpp) and in the ludicrous one
// (warp_ludicrous.cpp). Each star flies from depth 1 to the depth where it leaves the screen, then comes back from
// depth 1 in another direction (cycles.h): where it is follows from the depth flown since the effect's start, which
// each of the two jumps works out its own way. Per star: 2 divisions for head and tail projection plus a Bresenham
// line, additive, straight on the canvas's bytes.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "../zilloscope_fx/fx.h"
#include "../zilloscope_gfx/raster.h"
#include "cycles.h"

namespace megazillo {

class WarpStars {
 public:
  static constexpr int kMax = 260;
  static constexpr int kCenterX = 96, kCenterY = 32, kFocal = 40;
  static constexpr float kTail = 0.06f;  // the depth of a streak, for each depth per second

  // Which of its flights a star is on, and its depth: from 1 down to its exit().
  struct Place {
    uint32_t flight;
    float z;
  };
  // Its colour, 0 to 255 a channel.
  struct Light {
    float r, g, b;
  };

  void begin(uint32_t seed, int count) {
    seed_ = seed;
    count_ = count;
    for (int i = 0; i < count; i++) {
      // As stars spread evenly over x in [-2.4, 2.4] and y in [-0.8, 0.8]: the larger of |x| / 2.4 and |y| / 0.8.
      zilloscope::Rng star = rng_of(seed, i);
      // a flight of 0.05 at least
      exit_[i] = std::min(0.95f, std::max(0.03f, std::sqrt(zilloscope::fx::rangef(star, 0, 1))));
      offset_[i] = zilloscope::fx::rangef(star, 0, 1);
    }
  }
  int count() const { return count_; }
  // The depth where a star leaves the screen, the same at each of its flights.
  float exit(int i) const { return exit_[i]; }
  // The part of a flight that it had already flown at the start.
  float offset(int i) const { return offset_[i]; }

  // The sky behind the stars: black, blue in a jump (0 to 1).
  static void draw_sky(zilloscope::fx::Fb &fb, float jump) {
    fb.fill(0);
    if (jump > 0.05f) {
      const int b = int(14 * jump);
      uint8_t *p = fb.data();
      for (int i = 0; i < fb.size(); i += 3) {
        p[i + 1] = uint8_t(b >> 2);
        p[i + 2] = uint8_t(b);
      }
    }
  }

  // Draws a star seen from (cx, cy) and its streak, `tail` of depth behind it. color(edge, bri, light) may change its
  // light: edge, 0 to 8, is the point of the screen's edge it leaves by, and bri its brightness, 0 to 255.
  template<typename Color>
  void draw(zilloscope::fx::Fb &fb, int i, Place at, float cx, float cy, float tail, const Color &color) const {
    using namespace zilloscope;
    const int W = fb.width(), H = fb.height();
    const float F = kFocal, z = at.z;
    // A direction of this flight: a point of the screen's edge, seen at depth exit_
    Rng rng = rng_of(seed_, i, at.flight);
    const float edge = fx::rangef(rng, 0, 8), along = std::fmod(edge, 2.0f) - 1;
    const int side = std::min(3, int(edge / 2));
    const float ex = side == 0 ? -1 : side == 1 ? 1 : along, ey = side < 2 ? along : side == 2 ? -1 : 1;
    const float x = ex * exit_[i] * 2.4f, y = ey * exit_[i] * 0.8f;
    const int tint = fx::below(rng, 3);
    const float hx = cx + x / z * F, hy = cy + y / z * F;
    if (z <= 0.02f || hx < -1 || hx > W || hy < -1 || hy > H)
      return;
    float bri = (1.05f - z) * 255;
    if (bri > 255)
      bri = 255;
    Light light{tint == 2 ? bri : bri * 0.82f, bri * 0.9f, tint == 1 ? bri : bri * 0.85f};
    color(edge, bri, light);
    const float tz = std::min(1.0f, z + tail);
    if (tz - z > 0.004f) {
      const float tx = cx + x / tz * F, ty = cy + y / tz * F;
      const int r = int(light.r * 0.5f), g = int(light.g * 0.5f), b = int(light.b * 0.55f);
      uint8_t *pixels = fb.data();
      for_line(fx::round_js(tx), fx::round_js(ty), fx::round_js(hx), fx::round_js(hy), [=](int px, int py) {
        if (px < 0 || py < 0 || px >= W || py >= H)
          return;
        uint8_t *q = pixels + (py * W + px) * 3;
        q[0] = uint8_t(std::min(255, q[0] + r));
        q[1] = uint8_t(std::min(255, q[1] + g));
        q[2] = uint8_t(std::min(255, q[2] + b));
      });
    }
    const int ri = int(light.r), gi = int(light.g), bi = int(light.b);
    fb.add(hx, hy, ri, gi, bi);
    if (z < 0.25f) {
      fb.add(hx + 1, hy, ri, gi, bi);
      fb.add(hx, hy + 1, ri, gi, bi);
      fb.add(hx + 1, hy + 1, ri, gi, bi);
    }
  }

 private:
  uint32_t seed_{0};
  int count_{0};
  float exit_[kMax]{};
  float offset_[kMax]{};
};

}  // namespace megazillo
