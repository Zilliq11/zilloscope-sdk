#pragma once
// The maps of the demons effect: rooms of all heights, the passages between them, who waits there. No drawing here
// (demons_view.cpp).
#include <cstdint>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {
namespace demons {

enum Kind : uint8_t { FIEND, BRUTE, SKULL, LORD };  // of the demons

// A map: a start, three rooms of different kinds (pillars, a pool, crates, a courtyard or ledges), then the courtyard
// of the lord, with a passage of two or three steps from each one to the next. Cells are 1 wide, heights are in cells.
class Level {
 public:
  static constexpr int kSide = 48, kCells = kSide * kSide;
  static constexpr int kRooms = 5, kPassage = 3;  // the cells of the longest passage
  static constexpr int kWidest = 9;               // cells of a room
  static constexpr int kStops = 4 * kRooms;       // of the way
  static constexpr int kMostFoes = 14, kMostFinds = 3, kMostKegs = 4;

  // A floor or a ceiling: all the cells that share it are one flat for the eye. Rooms have one of each, and a second
  // floor for what stands apart (a pool, crates, ledges); each step of a passage has its own.
  enum class Ground : uint8_t { STONE, POOL, CRATE };
  struct Flat {
    float height, light;
    Ground ground;
    bool sky;  // a ceiling that is none
    uint8_t room;
  };
  static constexpr int kFlats = kRooms + 3 + (kRooms - 1) * kPassage;  // at most, floors or ceilings

  static constexpr uint16_t kSolid = 0xffff;
  struct Cell {
    uint16_t flats;  // its floor, and its ceiling above (<< 8); kSolid for a wall
    uint8_t room;    // 0 to 4; a passage belongs to the room it comes from
    bool passage;
  };
  struct Stop {
    uint8_t x, y, room;
  };
  struct Foe {
    float x, y;
    Kind kind;
    uint8_t room;
    int wait;  // steps before its first strike
  };
  struct Thing {
    float x, y;
    uint8_t room;
  };

  // A map from these draws; false when it does not fit, and is then not to be used.
  bool build(zilloscope::Rng rng);

  static constexpr int cell(int x, int y) { return y * kSide + x; }
  const Cell *cells() const { return cells_; }
  bool solid(int cell) const { return cells_[cell].flats == kSolid; }
  bool free(int cell) const { return free_[cell]; }  // the soldier may walk there
  const Flat &floor(int cell) const { return floors_[cells_[cell].flats & 255]; }  // not of a wall
  const Flat &ceiling(int cell) const { return ceilings_[cells_[cell].flats >> 8]; }
  int floor_count() const { return floor_count_; }
  const Flat &floor_at(int i) const { return floors_[i]; }
  int ceiling_count() const { return ceiling_count_; }
  const Flat &ceiling_at(int i) const { return ceilings_[i]; }

  // The way through the map: four stops a room, where one enters, its middle, a corner, where one leaves; the last one
  // is the gate.
  const Stop &stop(int i) const { return way_[i]; }
  int foe_count() const { return foe_count_; }
  const Foe &foe(int i) const { return foes_[i]; }
  int find_count() const { return find_count_; }  // things to pick up, one in the middle of rooms 1 to 3
  const Thing &find(int i) const { return finds_[i]; }
  int keg_count() const { return keg_count_; }  // barrels
  const Thing &keg(int i) const { return kegs_[i]; }

 private:
  enum class Room : uint8_t { PILLARS, POOL, CRATES, COURT, LEDGE, START };
  int add_floor_(float height, float light, Ground ground, int room);
  int add_ceiling_(float height, float light, bool sky, int room);

  Cell cells_[kCells];
  bool free_[kCells];
  Flat floors_[kFlats], ceilings_[kFlats];
  int floor_count_{0}, ceiling_count_{0};
  Stop way_[kStops];
  Foe foes_[kMostFoes];
  Thing finds_[kMostFinds], kegs_[kMostKegs];
  int foe_count_{0}, find_count_{0}, keg_count_{0};
};

}  // namespace demons
}  // namespace megazillo
