#pragma once
// The stones of a place that is seen from inside (demons_stones.h, dungeon_stones.h): its walls, floors and ceilings,
// 32 x 32 pixels to a cell. A byte per pixel, the number of one of 256 colours, those of a pattern next to each other.
// They are painted a few rows at a time, so that those of the next place are ready when a level ends. A kilobyte each:
// small enough for the internal memory of the chip, where a view reads them for each pixel.
#include <algorithm>
#include <cstdint>
#include <cstdlib>

#include "../zilloscope_gfx/color.h"

namespace megazillo {

template<int kCount> class StonePatterns {
 public:
  static constexpr int kPatterns = kCount, kSide = 32, kTones = 256;
  static constexpr int kRows = kPatterns * kSide;  // of a place

  void begin(int place) {  // nothing is painted yet
    place_ = place;
    painted_ = tones_ = first_ = 0;
  }
  bool ready() const { return painted_ == kRows; }
  int place() const { return place_; }  // -1 for none
  const uint8_t *texels(int pattern) const { return texels_[pattern]; }
  const uint32_t *colors() const { return colors_; }  // red | green << 8 | blue << 16
  int brightest(int pattern) const { return brightest_[pattern]; }  // the largest channel of its colours
  int tones() const { return tones_; }  // used so far

 protected:
  // The next rows; stone(place, pattern, x, y) gives the colour of a pixel.
  template<typename Stone> void paint_rows_(int rows, const Stone &stone) {
    for (; rows > 0 && painted_ < kRows; rows--, painted_++) {
      const int pattern = painted_ / kSide, y = painted_ % kSide;
      if (y == 0) {
        first_ = tones_;
        brightest_[pattern] = 0;
      }
      for (int x = 0; x < kSide; x++) {
        const zilloscope::Rgb color = stone(place_, pattern, x, y);
        texels_[pattern][y * kSide + x] = tone_of_(color);
        brightest_[pattern] = std::max({brightest_[pattern], color.r, color.g, color.b});
      }
    }
  }

 private:
  // The number of a colour of the pattern that is painted: one that is the same or nearly, else a new one, else the
  // nearest.
  uint8_t tone_of_(zilloscope::Rgb color) {
    constexpr int kNearly = 5;  // the three differences, together
    int best = first_, least = 1 << 20;
    for (int i = first_; i < tones_ && least > 0; i++) {
      const uint32_t known = colors_[i];
      const int off = std::abs(int(known & 255) - color.r) + std::abs(int(known >> 8 & 255) - color.g) +
                      std::abs(int(known >> 16) - color.b);
      if (off < least) {
        least = off;
        best = i;
      }
    }
    if (least > kNearly && tones_ < kTones) {
      best = tones_++;
      colors_[best] = uint32_t(color.r) | uint32_t(color.g) << 8 | uint32_t(color.b) << 16;
    }
    return uint8_t(best);
  }

  uint8_t texels_[kPatterns][kSide * kSide];
  uint32_t colors_[kTones];
  uint8_t brightest_[kPatterns];
  int place_{-1}, painted_{0};
  int tones_{0}, first_{0};  // of the pattern that is painted
};

}  // namespace megazillo
