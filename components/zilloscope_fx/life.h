#pragma once
// Conway's Game of Life for the effects, for any size: the board (Life) and the light of its cells (LifeLight). The
// projects give the seeds, the pace, the colours and the drawing. Everything is whole numbers and tables: a board is a
// function of what was put on it and of its steps, the same on every platform.
#include <cstdint>
#include <vector>

#include "../zilloscope_gfx/rng.h"

namespace zilloscope {
namespace fx {

class Life {
 public:
  // A pattern, as rows of '#' (alive) and '.'.
  struct Pattern {
    const char *const *rows;
    int count;
  };

  // An empty board. wrap: its edges touch; otherwise the cells of its border are always dead, and what reaches it goes
  // out. colonies: a birth takes the kind of most of its three parents (0..15), otherwise every cell is of kind 0.
  void reset(int width, int height, bool wrap, bool colonies);
  void put(int x, int y, int kind = 0);
  void stamp(const Pattern &pattern, int x, int y, bool flip_x = false, bool flip_y = false, int kind = 0);
  // Random cells in a rectangle, `percent` of them alive.
  void soup(Rng &rng, int x, int y, int width, int height, uint32_t percent, int kind = 0);
  // The next generation (B3/S23).
  void step();
  // Kills the cells nearer than `radius` to the middle of the board.
  void clear(float radius);
  // Kills the cells of a rectangle, cut at the board's edges.
  void clear(int x, int y, int width, int height);
  // Whether no cell lives in the rectangle (the board's edges touching).
  bool empty(int x, int y, int width, int height) const;

  int width() const { return width_; }
  int height() const { return height_; }
  // One byte per cell: bit 0 alive, bits 1 and 2 its age in generations (3 and more: 3), bits 4 to 7 its kind, kept
  // after its death (the colour of its trail).
  const uint8_t *cells() const { return cells_.data(); }
  bool alive(int x, int y) const { return cells_[size_t(y * width_ + x)] & 1; }
  int kind(int x, int y) const { return cells_[size_t(y * width_ + x)] >> 4; }

 private:
  uint8_t next_cell_(const uint8_t *up, const uint8_t *row, const uint8_t *down, int x, int y, int total) const;

  int width_{0}, height_{0};
  bool wrap_{true}, colonies_{false};
  std::vector<uint8_t> cells_, next_;
  std::vector<uint32_t> sums_;  // of a row, a byte each: the living cells of each column over three rows
};

// The light of a board's cells, 0..255, moved at every step of the display while Life moves every few steps: a birth
// flashes, a living cell cools down to kRest, a dead one fades as a trail. The halo is the same light, blurred.
class LifeLight {
 public:
  static constexpr int kRest = 150;

  // trail: what a trail keeps of its light at each step (0.9 short, 0.95 long). softness: 0 for clean cells (a birth is
  // white at once, a dead cell dark at once, its trail short), 1 for a light that swells and fades slowly.
  void reset(int width, int height, float trail, float softness = 0.5f);
  // A step. fading: the trails go out quickly (the end of a scene).
  void tick(const Life &life, bool fading = false);
  // A ring of light around the middle of the board.
  void ring(float radius);
  // The halo, row after row (its edges touching): begin_halo() once the light has moved, then halo(y) for the rows
  // drawn, in order. The row returned holds until the next call.
  void begin_halo();
  const uint8_t *halo(int y);
  const uint8_t *light() const { return light_.data(); }

 private:
  int width_{0}, height_{0};
  bool blurred_row_(int y);

  std::vector<uint8_t> light_;
  // a row of the halo; the last 8 rows blurred along x (word by word of a row: the rows, their even cells then
  // their odd ones); a padded row; its even and its odd cells
  std::vector<uint32_t> soft_, rows_, line_, pairs_;
  int row_at_[8]{};                           // the row in each of them, and whether it is all dark
  bool row_dark_[8]{};
  std::vector<uint8_t> next_;  // the light after a step, by the cell's life and age (its bits 0 to 2), then its light
  uint8_t fade_[256]{};
};

// Four palettes of 256 colours (RGB) for that light, from the end of a trail to a birth: embers (0), water (1), moss (2),
// dusk (3).
std::vector<uint8_t> life_palette(int n);

}  // namespace fx
}  // namespace zilloscope
