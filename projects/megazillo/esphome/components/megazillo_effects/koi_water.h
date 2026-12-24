#pragma once
// The water of the koi effect (koi.cpp): the bed and the ice, painted once a round, piece after piece; the waves, that
// bend what is under them and throw lines of light on it; and the noise that all of it is made of.
#include <cstdint>

#include "koi_art.h"

namespace megazillo {

class Pen;

namespace koi {

constexpr int kWidth = 192, kHeight = 64;
constexpr uint32_t kStepMs = 33;

// A smooth noise from 0 to 1, a value per whole number and between them a smooth way from one to the next. `count`
// values of a row at height y, from x (x and y 0 or more), dx apart (1 at most). kind: another noise.
void noise_row(float *out, int count, float x, float dx, float y, uint32_t kind);

// ======================= the bed =======================

// The bed goes a little past the display: the waves move what is seen of it by a pixel or two. It has the colour of the
// water in it already.
constexpr int kBedWidth = kWidth + 3, kBedHeight = kHeight + 2, kBedBytes = kBedWidth * kBedHeight * 3;
constexpr int kBedPiece = 39, kBedPieces = kBedWidth / kBedPiece * kBedHeight;  // columns of a row; of them in all
static_assert(kBedWidth % kBedPiece == 0, "whole pieces");
// stone: the size of the pebbles. kind: other pebbles.
void paint_bed(uint8_t *bed, int piece, const Season &season, float stone, uint32_t kind);

// The colour of something under water.
Rgb under_water(Rgb c, const Season &season);

// ======================= the ice =======================

// The ice and the snow on the banks, a byte a pixel: 0 for the water, else a row of a table of colours.
constexpr int kIceBytes = kWidth * kHeight, kIcePiece = 64, kIcePieces = kWidth / kIcePiece * kHeight;
void paint_ice(uint8_t *ice, int piece);
void draw_ice(Pen &pen, const uint8_t *ice);

// ======================= the waves =======================

class Waves {
 public:
  void start();
  // The waves at a time in steps. day: how much daylight there is, 0 to 1.
  void at(float t, float day);
  // The whole display: the bed through the waves, and their light.
  void draw_bed(Pen &pen, const uint8_t *bed) const;

  // The light at a pixel: the three channels, to add.
  const uint8_t *light(int x, int y) const { return light_[level_at_(row_a_[y], row_b_[y], x)]; }
  static constexpr int kMostLight = 61;  // of a channel

 private:
  static constexpr int kOne = 256;  // a wave at its highest
  int level_at_(uint32_t a, uint32_t b, int x) const {
    return level_[wave_[(a + column_a_[x]) >> 6 & 1023] + wave_[(b + column_b_[x]) >> 6 & 1023] + 2 * kOne];
  }

  int16_t wave_[1024];            // a turn
  uint8_t level_[4 * kOne + 1];   // of light, by the sum of two waves
  int8_t across_[256];            // how far the bed moves, in bytes, by the angle of a wave
  int16_t down_[256];

  // A frame's. Angles: 65536 for a turn.
  uint8_t light_[256][4];         // the light by its level
  uint16_t row_a_[kHeight], row_b_[kHeight], column_a_[kWidth + 1], column_b_[kWidth + 1];
  uint16_t row_across_[kHeight], row_down_[kHeight], column_across_[kWidth / 4], column_down_[kWidth / 4];
};

}  // namespace koi
}  // namespace megazillo
