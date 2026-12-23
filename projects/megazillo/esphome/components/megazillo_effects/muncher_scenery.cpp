#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "muncher_scenery.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "muncher_art.h"

namespace megazillo {
namespace muncher {

using namespace zilloscope;
using Maze = MuncherMaze;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;

// A draw in [0, 1) for a pixel: always the same picture.
float drawn(int x, int y, uint32_t what) {
  return float(hash32(30 + what, uint32_t(x), uint32_t(y)) % 1000) / 1000.0f;
}

// Smooth noise along a row: a draw at each corner of a grid of `wide` x `high` pixels, and all shades in between.
class Noise {
 public:
  Noise(int y, int wide, int high) : wide_(wide) {
    const int line = y / high;
    const float down = fx::smoothstep(float(y % high) / float(high));
    for (int i = 0; i <= kWidth / wide + 1; i++) {
      const float above = drawn(i, line, 0), below = drawn(i, line + 1, 0);
      corners_[i] = above + (below - above) * down;
    }
    for (int i = 0; i < wide; i++)
      along_[i] = fx::smoothstep(float(i) / float(wide));
  }
  float at(int x) const {
    const int i = x / wide_;
    return corners_[i] + (corners_[i + 1] - corners_[i]) * along_[x - i * wide_];
  }

 private:
  static constexpr int kFinest = 3, kWidest = 9;
  int wide_;
  float corners_[kWidth / kFinest + 2], along_[kWidest];
};

// Whether there is a wall on the left of a cell, or above it; the cell may be out of the maze.
bool wall_beside(const Maze &maze, int column, int row) {
  if (row < 0 || row >= Maze::kRows)
    return false;
  const int cell = row * Maze::kColumns + column;
  if (column == 0)
    return !maze.open(cell, Maze::LEFT);
  return !(Maze::pen(cell - 1) && Maze::pen(cell)) && !maze.open(cell - 1, Maze::RIGHT);
}
bool wall_above(const Maze &maze, int column, int row) {
  if (column < 0 || column >= Maze::kColumns)
    return false;
  const int cell = row * Maze::kColumns + column;
  return row == 0 || row == Maze::kRows || (cell != Maze::kPen && !maze.open(cell - Maze::kColumns, Maze::DOWN));
}

constexpr float kLine = 1.1f, kTube = 1.02f, kStone = 1.44f;  // half the width of a wall, in pixels

}  // namespace

void Scenery::start() {
  pixels_.assign(size_t(kWidth) * kHeight * 3, 0);
  rows_ = 0;
}

void Scenery::begin(const Maze &maze, int world, bool retro) {
  maze_ = maze;
  world_ = world;
  retro_ = retro;
  rows_ = 0;
}

void Scenery::paint(int rows) {
  for (; rows_ < std::min(rows, kHeight); rows_++) {
    uint8_t *out = &pixels_[size_t(rows_) * kWidth * 3];
    if (retro_)
      paint_lines_(rows_, out);
    else if (world_ == FACTORY)
      paint_tubes_(rows_, out);
    else
      paint_stones_(rows_, out);
  }
}

// How far each pixel of a row is from the nearest wall: the square of twice its distance, a whole number. A wall is a
// side of a cell: only the nearest side in each direction, and the corner where they meet, can be near.
void Scenery::measure_(int y) {
  constexpr int kSide = 2 * kCell;  // in half pixels, from the corner of the maze to the middle of a pixel
  const int down = 2 * (y - kTop) + 1, line = (down + kCell) / kSide, dy = down - line * kSide;
  const int row = down < 0 ? -1 : down / kSide;
  bool beside[Maze::kColumns + 1], corner[Maze::kColumns + 1], above[Maze::kColumns + 2];  // above: from column -1 on
  for (int i = 0; i <= Maze::kColumns + 1; i++)
    above[i] = wall_above(maze_, i - 1, line);
  for (int i = 0; i <= Maze::kColumns; i++) {
    beside[i] = i < Maze::kColumns ? wall_beside(maze_, i, row) : beside[0];  // the same on both sides
    corner[i] = above[i] || above[i + 1] || beside[i] ||
                wall_beside(maze_, i % Maze::kColumns, row == line ? line - 1 : line);
  }
  for (int x = 0; x < kWidth; x++) {
    const int across = 2 * (x - kLeft) + 1, side = (across + kCell) / kSide, dx = across - side * kSide;
    int square = 255;
    if (above[(across + kSide) / kSide])
      square = dy * dy;
    if (beside[side])
      square = std::min(square, dx * dx);
    if (corner[side])
      square = std::min(square, dx * dx + dy * dy);
    squares_[x] = uint8_t(square);
  }
}

// ======================= the style retro =======================

void Scenery::paint_lines_(int y, uint8_t *out) {
  constexpr int kReach = int(4 * kLine * kLine);
  const Rgb line = kWorlds[world_].wall[1];
  measure_(y);
  for (int x = 0; x < kWidth; x++, out += 3)
    Pen::write(out, squares_[x] <= kReach ? line : Rgb(0, 0, 0));
}

// ======================= the factory =======================

// Tubes, white in the middle, and their light on a floor of plates.
void Scenery::paint_tubes_(int y, uint8_t *out) {
  constexpr float kShines = kCell * 0.16f;  // pixels
  const World &colors = kWorlds[world_];
  const Rgb joint = pen::scaled(colors.floor[0], 0.7f);
  const int down = y - kTop + kCell;  // a cell more: never under 0
  measure_(y);
  for (int x = 0; x < kWidth; x++, out += 3) {
    const float distance = std::sqrt(float(squares_[x])) * 0.5f;
    if (distance < kTube) {
      Pen::write(out, colors.wall[distance < kTube * 0.5f ? 2 : 1]);
      continue;
    }
    const int across = x - kLeft + kCell;
    Rgb c = joint;
    if (across % kCell && down % kCell)
      c = pen::scaled(colors.floor[(across / kCell + down / kCell) & 1], 0.96f + drawn(x, y, 0) * 0.08f);
    if (distance < kTube + kShines)
      c = pen::mixed(c, colors.wall[1], 0.42f * (1 - (distance - kTube) / kShines));
    Pen::write(out, c);
  }
}

// ======================= the garden, the reef and the manor =======================

// Finds where the walls are in a row: straight in the manor, uneven in the two others.
void Scenery::raise_(int y) {
  constexpr float kBump = 0.6f, kMost = kStone + kBump / 2;
  constexpr int kReach = int(4 * kMost * kMost) + 1;
  bool *walls = walls_[y & 3];
  if (y >= kHeight) {
    std::fill(walls, walls + kWidth, false);
    return;
  }
  measure_(y);
  for (int x = 0; x < kWidth; x++) {
    walls[x] = false;
    if (squares_[x] > kReach)
      continue;
    const float bump = world_ == MANOR ? 0.0f : (drawn(x, y, 4) - 0.5f) * kBump;
    walls[x] = std::sqrt(float(squares_[x])) * 0.5f < kStone + bump;
  }
}

// The light comes from the top left: it needs the walls of the next row, and of the two rows before.
void Scenery::paint_stones_(int y, uint8_t *out) {
  if (y == 0) {
    for (bool(&walls)[kWidth] : walls_)
      std::fill(walls, walls + kWidth, false);
    raise_(0);
  }
  raise_(y + 1);
  const World &colors = kWorlds[world_];
  const Noise noise(y, world_ == GARDEN ? 3 : 9, world_ == GARDEN ? 3 : 6);
  const auto floor_at = [&](int x) {
    if (world_ == GARDEN)
      return pen::mixed(colors.floor[0], colors.floor[1], noise.at(x) * 1.4f - 0.2f);
    if (world_ == REEF)
      return pen::mixed(colors.floor[0], colors.floor[1], std::clamp(noise.at(x) * 1.5f - 0.3f, 0.0f, 1.0f));
    constexpr int kFlag = kCell / 2;  // flagstones; two of them more: never under 0
    const int flags = (x - kLeft + kCell) / kFlag + (y - kTop + kCell) / kFlag;
    return pen::scaled(colors.floor[flags & 1], 0.9f + drawn(x, y, 0) * 0.2f);
  };
  const auto body_at = [&](int x, float grain) {
    if (world_ != MANOR)
      return pen::mixed(colors.wall[0], colors.wall[1], 0.45f + grain * 0.7f);
    constexpr int kCourse = 3, kLong = 6;  // stones, a course shifted by half of one from the next; a course more
    const int down = y - kTop + kCourse, shift = down / kCourse & 1 ? 0 : kLong / 2;
    return down % kCourse == 0 || (x + shift) % kLong == 0 ? pen::mixed(colors.wall[0], colors.wall[1], 0.4f)
                                                          : colors.wall[1];
  };
  const float specks = world_ == GARDEN ? 0.965f : world_ == REEF ? 0.93f : 1.0f;  // one in as many has none
  for (int x = 0; x < kWidth; x++, out += 3) {
    if (!wall_at_(x, y)) {
      const Rgb c = floor_at(x);
      Pen::write(out, wall_at_(x - 1, y - 1) || wall_at_(x - 2, y - 2) ? pen::scaled(c, 0.5f) : c);
      continue;
    }
    const float grain = drawn(x, y, 7);
    if (grain > specks)
      Pen::write(out, colors.speck);
    else if (!wall_at_(x - 1, y - 1))
      Pen::write(out, colors.wall[2]);
    else if (!wall_at_(x + 1, y + 1))
      Pen::write(out, colors.wall[0]);
    else
      Pen::write(out, body_at(x, grain));
  }
}

}  // namespace muncher
}  // namespace megazillo
