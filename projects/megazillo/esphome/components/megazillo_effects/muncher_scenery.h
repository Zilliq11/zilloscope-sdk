#pragma once
// The maze of the muncher effect (muncher.cpp) and its floor, all that does not move: painted once for a level, row
// after row, as many at a time as there is time for.
#include <cstdint>
#include <vector>

#include "muncher_level.h"
#include "pen.h"

namespace megazillo {
namespace muncher {

// On the display, in pixels: a cell of the maze, the corner of the first one.
inline constexpr int kCell = 12, kLeft = 6, kTop = 2;
static_assert(MuncherMaze::kColumns * kCell + 2 * kLeft == Pen::kWidth &&
                  MuncherMaze::kRows * kCell + 2 * kTop == Pen::kHeight,
              "the whole maze on the display");

class Scenery {
 public:
  void start();  // takes its memory, once
  void begin(const MuncherMaze &maze, int world, bool retro);
  void paint(int rows);              // the first `rows` rows, those not painted yet
  int rows() const { return rows_; }  // painted
  const uint8_t *pixels() const { return pixels_.data(); }

 private:
  static constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;

  void measure_(int y);
  void raise_(int y);
  bool wall_at_(int x, int y) const { return x >= 0 && x < kWidth && walls_[y & 3][x]; }
  void paint_lines_(int y, uint8_t *out);
  void paint_tubes_(int y, uint8_t *out);
  void paint_stones_(int y, uint8_t *out);

  std::vector<uint8_t> pixels_;
  MuncherMaze maze_;
  int world_{0};
  bool retro_{false};
  int rows_{0};
  uint8_t squares_[kWidth];   // how far the last row measured is from the walls
  bool walls_[4][kWidth];     // where the walls are, in the last four rows raised: the row y in y & 3
};

}  // namespace muncher
}  // namespace megazillo
