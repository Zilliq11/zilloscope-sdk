#pragma once
// The rules of the lightbikes effect (lightbikes.h), without any drawing: four riders who play by themselves on 48 x 16
// cells, each leaving a wall behind it. Who runs into a wall has lost, and their wall burns away; the last one wins.
#include <cstdint>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {

// A round, played step by step from its draw alone, all integers but where the cameras look. It lasts kSlot steps
// whatever happens in it, and always ends before: from kClose on the arena shrinks, a ring of cells at a time. The
// rounds that are shown are chosen among all the draws (lightbikes_draws.h).
class BikeRound {
 public:
  static constexpr int kWidth = 48, kHeight = 16;                  // cells
  static constexpr int kSlot = 768;                                // 25 s
  static constexpr int kStart = 48;                                // the countdown until then
  static constexpr int kPace = 3;                                  // steps from a cell to the next
  static constexpr int kClose = 570, kRing = 15, kMostClosed = 7;  // a ring every 15 steps, seven at most
  static constexpr int kGone = 36;                                 // a wall burns in as many steps
  static constexpr int kRiders = 4;
  static constexpr int kMostPath = (kSlot - kStart) / kPace + 2;   // cells, more than a round has moves
  // The ways to go: right, down, left, up.
  static constexpr int kWayX[4] = {1, 0, -1, 0}, kWayY[4] = {0, 1, 0, -1};

  struct Cell {
    uint8_t x, y;
  };
  struct Point {
    float x, y;
  };
  struct Rider {
    int x, y, way;       // its cell, and where it goes
    int from_x, from_y;  // the cell it comes from
    int moved;           // the step of its last move
    int dead;            // the step it lost at, 0 while it rides
    int bold;            // 0 to 99: above 40 it goes for the others
    int whim;            // moves until it thinks again, if nothing is in the way
    float look;          // where a camera behind it looks, 256 a turn: it follows the turns, a little late
    int length;          // of its path, its cell included
    Cell path[kMostPath];
    int way_x() const { return kWayX[way]; }
    int way_y() const { return kWayY[way]; }
  };
  struct Blast {
    int x, y;  // the cell
    int at, rider;
  };

  void begin(uint32_t draw);
  void step();

  int at() const { return at_; }          // steps played
  int closed() const { return closed_; }  // rings of cells the arena has lost on every side
  int over() const { return over_; }      // the step it ended at, 0 before
  int winner() const { return winner_; }  // once it is over: a rider, never one who lost
  const Rider &rider(int i) const { return riders_[i]; }
  int blast_count() const { return blast_count_; }
  const Blast &blast(int i) const { return blasts_[i]; }
  // Where a rider is on its way from a cell to the next, in cells: the middle of the first one is (0.5, 0.5).
  Point head(const Rider &rider) const;
  // How many cells of a rider's wall still stand: it burns from the rider back to its start.
  int standing(const Rider &rider) const;

 private:
  // The board has a border, so that a search never looks outside: 0 for a free cell, a rider + 1, or kOut.
  static constexpr int kStride = kWidth + 2, kCells = kStride * (kHeight + 2);
  static constexpr uint8_t kOut = 255;
  static constexpr int kSteps[4] = {1, kStride, -1, -kStride};  // from a cell to its neighbour, by way
  static constexpr int kRoom = 200;                             // cells a search counts at most
  static constexpr int cell_(int x, int y) { return (y + 1) * kStride + x + 1; }

  int room_(int cell);
  int ahead_(int cell, int way) const;
  void think_(Rider &rider);
  void move_(Rider &rider);
  void lose_(Rider &rider);
  void close_ring_();
  int riding_() const;
  void play_();

  zilloscope::Rng rng_;
  int at_{0}, closed_{0}, over_{0}, winner_{0}, blast_count_{0};
  Rider riders_[kRiders];
  Blast blasts_[kRiders];
  uint8_t board_[kCells];
  uint16_t seen_[kCells];  // the last search that came by
  uint16_t search_{0};
  uint16_t queue_[kRoom + 4];
};

}  // namespace megazillo
