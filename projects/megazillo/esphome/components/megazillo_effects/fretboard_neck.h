#pragma once
// The two necks of the fretboard effect (fretboard.h), with all that moves on them: the lines of the beat, the notes,
// the buttons, their flames. One in perspective, whose notes come down towards us; one that lies along the display,
// whose notes come from the right. Neither ever moves: only the time does.
#include <cstdint>
#include <vector>

#include "fretboard_song.h"
#include "fretboard_stage.h"
#include "pen.h"

namespace megazillo {
namespace fretboard {

// In perspective, in the middle of the display. What depends on the place only is worked out once: for each row how far
// ahead it is and how wide, for each pixel its cell of the board, a column of the grain.
class SteepNeck {
 public:
  SteepNeck();
  Cover cover() const;
  void draw(Pen &pen, const Song &song, const Now &now) const;
  size_t bytes() const { return sizeof(*this) + cells_.size(); }

 private:
  static constexpr int kTop = 15, kRows = Pen::kHeight - kTop;
  static constexpr int kCells = 48, kGrainRows = 32, kGrains = 16;
  static constexpr int kRootSteps = 256, kRoots = kRootSteps * 7 / 4;

  struct Row {
    int32_t ahead;            // in 256ths of a step
    uint16_t fade;            // 256 where it is whole, less where it comes out of the dark
    uint16_t long_fade;       // the same for the long notes
    int16_t left, right;      // its edges, three pixels each
    uint16_t cells;           // where its board begins in cells_
    int16_t string[kLanes];   // the columns of the strings
    uint8_t wide[kLanes];     // 1 or 2 pixels
    int32_t lane[kLanes];     // the middle of the lanes, in 256ths of a pixel
    int16_t half;             // half the width of a long note, in 256ths of a pixel
  };

  void draw_board_(Pen &pen, const Song &song, const Now &now) const;
  void draw_long_(Pen &pen, const Song::Note &note, const Now &now) const;
  void draw_button_(Pen &pen, int lane, const Song::Button &button) const;
  void draw_note_(Pen &pen, const Song::Note &note, const Now &now) const;
  // An ellipse with soft edges. Calls paint(pixel, q, above, k) for each of its pixels: q how far from its middle, 1024
  // on the edge; above its middle or not; k how much of the pixel it covers, in 256ths.
  template<typename Paint>
  void oval_(Pen &pen, float x, float y, float across, float down, float soft, const Paint &paint) const;

  Row rows_[kRows + 1];
  std::vector<uint8_t> cells_;
  uint8_t cell_phase_[kCells], wave_[256];  // the light of the power: a wave along the neck, a little late on one side
  uint8_t grain_[kGrainRows][kCells];
  Rgb board_[kGrains];
  uint16_t root_[kRoots];  // the square root of 256ths, in 1024ths
};

// Along the display, at the bottom: a bar is about a hundred pixels, and every step moves it by two whole pixels.
class LongNeck {
 public:
  static constexpr int kTop = 32;  // its first row

  LongNeck();
  Cover cover() const;
  void draw(Pen &pen, const Song &song, const Now &now);
  size_t bytes() const { return sizeof(*this); }

 private:
  void take_light_(int plank, int origin);
  void draw_wood_(Pen &pen, const Song &song, const Now &now, int origin);
  void draw_long_(Pen &pen, const Song::Note &note, const Now &now, int origin) const;
  void draw_button_(Pen &pen, int lane, const Song::Button &button, const Now &now) const;
  void draw_note_(Pen &pen, const Song::Note &note, const Now &now, int origin) const;

  Spot<9> ring_;
  // The light of the power on a row of wood [0] and on a string [1], for each column: how much of the wood is left, in
  // 256ths, and what is added to it.
  uint16_t keep_[2][Pen::kWidth]{};
  Rgb more_[2][Pen::kWidth];
};

}  // namespace fretboard
}  // namespace megazillo
