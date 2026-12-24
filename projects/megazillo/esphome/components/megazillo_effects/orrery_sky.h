#pragma once
// The sky behind the two styles of the orrery effect (orrery.h), and what else they share: the time in steps, letters
// that come one by one and fade.
#include <cstdint>

#include "../zilloscope_fx/fx.h"
#include "../zilloscope_gfx/color.h"

namespace megazillo {

class Pen;

namespace orrery {

constexpr int kStepMs = 33;

// The time in steps of 33 ms, in a cycle of `period` steps: exact whatever the time (0.004 step for the longest, of
// 320000 steps). Between two steps too, at a speed other than 1.
inline float steps_in(uint64_t now_ms, uint32_t period) {
  return float(uint32_t(now_ms % (uint64_t(period) * kStepMs))) / kStepMs;
}

// The smooth step of t, bounded to [0, 1].
inline float ease(float t) { return zilloscope::fx::smoothstep(t < 0 ? 0.0f : t > 1 ? 1.0f : t); }
inline float sine(float angle) { return zilloscope::fx::wave(angle); }  // 256 a turn
inline float cosine(float angle) { return zilloscope::fx::wave(angle + 64); }

// The first `letters` of a text, over what is there, k 256ths of them.
void write_text(Pen &pen, const char *text, int letters, int x, int y, zilloscope::Rgb color, int scale, int k);

// Columns that something hides, both included; none when `left` is greater than `right`.
struct Span {
  int16_t left, right;
};

// Stars that twinkle, and a faint milky way. Its clouds are read between the points of a small lattice, for two pixels
// at a time: they glide by less than a pixel and take no memory.
class Sky {
 public:
  void start();
  // The whole display, but what `hidden` says, a span per row (nullptr: nothing is hidden). (x, y): how far the camera
  // has gone; the nearest stars go by 0.8 of it. drifts: they also glide slowly by themselves.
  void draw(Pen &pen, uint64_t now_ms, float x, float y, bool drifts, const Span *hidden) const;

 private:
  static constexpr int kStars = 150, kAround = 26, kDown = 8, kWaves = 12;
  static constexpr int kReach = 160;  // the half of the milky way, in eighths of a pixel
  struct Star {
    float x, y;  // thousandths of the sky, that is larger than the display
    float red, green, blue;
    uint8_t near, rate, phase;
  };
  struct Pair {  // of columns
    int16_t middle;       // how far above the display the middle of the milky way is, in eighths of a pixel
    uint16_t cell, part;  // the place in the lattice of the clouds
  };
  void light_pairs_(uint8_t *o, const Pair *pair, const Pair *end, const int *line, int down) const;

  Star stars_[kStars];
  uint8_t clouds_[kDown][kAround + 1];  // the lattice of the clouds
  uint8_t wave_[kWaves + 1];            // that of the middle of the milky way
  uint8_t fall_[kReach + 1];            // how it fades on both sides
  uint8_t gleam_[256];                  // the light of a value of the lattice
  zilloscope::Rgb tones_[256];          // the sky, by its light
};

// A value of the noise that everything here is made of, 0 to 255: always the same at a place of a lattice.
uint8_t grain(int x, int y, int seed);
// The smooth step of a 256th, in 256ths.
struct Ease {
  uint16_t at[256];
};
constexpr Ease make_ease() {
  Ease ease{};
  for (int i = 0; i < 256; i++)
    ease.at[i] = uint16_t((i * i * (768 - 2 * i) + 32768) / 65536);
  return ease;
}
inline constexpr Ease kEase = make_ease();

}  // namespace orrery
}  // namespace megazillo
