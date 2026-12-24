#pragma once
// The water of the koi effect (koi.cpp): the bed and the ice, painted once a round, piece after piece; the waves, that
// bend what is under them and throw lines of light on it; and the noise that all of it is made of.
#include <cstdint>

#include "../zilloscope/types.h"
#include "koi_art.h"
#include "koi_band.h"

namespace megazillo {
namespace koi {

constexpr uint32_t kStepMs = zilloscope::kStepMs;

// A smooth noise from 0 to 1, a value per whole number and between them a smooth way from one to the next. `count`
// values of a row at height y, from x (x and y 0 or more), dx apart (1 at most). kind: another noise.
void noise_row(float *out, int count, float x, float dx, float y, uint32_t kind);

// ======================= the bed =======================

// The bed goes a little past the display: the waves move what is seen of it by a pixel or two. It has the colour of the
// water in it already.
constexpr int kBedWidth = kWidth + 3, kBedHeight = kHeight + 2;
constexpr int kBedBytes = kBedWidth * kBedHeight * 3 + 6;  // read by words: to the end of the last one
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
void draw_ice(Band &pen, const uint8_t *ice);

// ======================= the waves =======================

class Waves {
 public:
  void start();
  // The waves at a time in steps. day: how much daylight there is, 0 to 1.
  void at(float t, float day);
  // The bed through the waves, and their light.
  void draw_bed(Band &pen, const uint8_t *bed) const;

  // The light along a row, at a pixel: red, green and blue to add, from the lowest byte of the word.
  class Row {
   public:
    uint32_t at(int x) const { return waves_.light_[waves_.level_(waves_.columns_[x], row_, row_ & kSecond)]; }

   private:
    friend class Waves;
    Row(const Waves &waves, int y) : waves_(waves), row_(waves.rows_[y]) {}
    const Waves &waves_;
    uint32_t row_;
  };
  Row row(int y) const { return Row(*this, y); }
  static constexpr int kMostLight = 61;  // of a channel

 private:
  static constexpr int kOne = 256;  // a wave at its highest
  // Angles go by two in a word, 65536 for a turn: the sum of two words is right for the lower one; for the upper one, the
  // second word comes without its lower half.
  static constexpr uint32_t kSecond = 0xffff0000;
  int level_(uint32_t column, uint32_t row, uint32_t row_second) const {
    return levels_[wave_[(column + row) >> 6 & 1023] + wave_[(column + row_second) >> 22] + 2 * kOne];
  }

  void take_lines_(int y, uint32_t *lines) const;

  int16_t wave_[1024];            // a turn
  uint8_t levels_[4 * kOne + 1];  // of light, by the sum of two waves
  int16_t across_[256];           // how far the bed moves, in bytes, by the angle of a wave
  int16_t down_[256];

  // A frame's
  float strength_{-1};            // of the light
  uint32_t light_[256];           // the light by its level, a word as those of Row
  uint32_t rows_[kHeight], columns_[kWidth + 1];              // the angles of the two waves of the light
  uint32_t bend_rows_[kHeight], bend_columns_[kWidth / 4];  // and of the two that bend the bed: across, down
};

}  // namespace koi
}  // namespace megazillo
