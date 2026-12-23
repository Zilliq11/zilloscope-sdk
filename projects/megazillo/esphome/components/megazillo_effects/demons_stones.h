#pragma once
// The stones of a place of the demons effect: its walls, floors and ceilings, 32 x 32 pixels to a cell. Their colours
// are in demons_art.h, their patterns in demons_stones.cpp.
#include <cstdint>

#include "../zilloscope_gfx/color.h"

namespace megazillo {
namespace demons {

// The eight patterns of one place, a byte per pixel: the number of one of 256 colours, those of a pattern next to each
// other. They are painted a few rows at a time, so that those of the next place are ready when a map ends. About 9 KB:
// small enough for the internal memory of the chip, where the view reads them for each pixel.
class Stones {
 public:
  enum Pattern : int { WALL, OTHER_WALL, PASSAGE, FLOOR, ROOF, POOL, CRATE, STEP };
  static constexpr int kPatterns = 8, kSide = 32, kTones = 256;
  static constexpr int kRows = kPatterns * kSide;  // of a place

  void begin(int place);  // nothing is painted yet
  void paint(int rows);   // the next ones
  bool ready() const { return painted_ == kRows; }
  int place() const { return place_; }  // -1 for none
  const uint8_t *texels(int pattern) const { return texels_[pattern]; }
  const uint32_t *colors() const { return colors_; }  // red | green << 8 | blue << 16
  int brightest(int pattern) const { return brightest_[pattern]; }  // the largest channel of its colours
  int tones() const { return tones_; }  // used so far

 private:
  uint8_t tone_of_(zilloscope::Rgb color);

  uint8_t texels_[kPatterns][kSide * kSide];
  uint32_t colors_[kTones];
  uint8_t brightest_[kPatterns];
  int place_{-1}, painted_{0};
  int tones_{0}, first_{0};  // of the pattern that is painted
};

}  // namespace demons
}  // namespace megazillo
