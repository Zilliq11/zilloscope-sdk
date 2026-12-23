#pragma once
// A level of the dungeon effect, all of it worked out before it is played: the maze, the way to the stairs, the moves
// of the party, every blow of its two fights. A frame then reads the plan at its step. No drawing here
// (dungeon_view.cpp, dungeon.cpp).
#include <cstdint>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {
namespace dungeon {

enum Kind : uint8_t { SLIME, WRAITH, GOLEM, WATCHER, MUMMY, GOLD, POTION, CHEST };
inline constexpr int kMonsterKinds = GOLD;  // the first ones
enum Member : uint8_t { FIGHTER, MAGE, ARCHER, PRIEST };  // of the party
inline constexpr int kParty = 4;
// An angle of 64 from one to the next
inline constexpr int kDirections[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

class Plan {
 public:
  static constexpr int kSlot = 1380;                        // steps of a level, 45.5 s
  static constexpr int kSide = 31, kCells = kSide * kSide;  // the maze: its crossings have an odd x and an odd y
  static constexpr int kShortest = 44, kLongest = 52;       // the way, in cells
  static constexpr int kFights = 2, kBlows = 11, kStrikes = 6;  // at most, in a fight

  // ---- to make it ----

  // The level of this number, for the draws of this seed; the place only chooses the monsters.
  void begin(uint32_t seed, uint32_t number, int place);
  // Works out the next part. A few parts make a level: more when its first maze has no way that fits.
  void work();
  bool ready() const { return stage_ == Stage::READY; }
  bool is(uint32_t seed, uint32_t number, int place) const {  // whether it is that level, ready or not
    return stage_ != Stage::NONE && seed_ == seed && number_ == number && place_ == place;
  }

  // ---- the maze ----

  // What a wall shows on one of its sides.
  enum class Face : uint8_t { PLAIN, HUNG, TORCH, STAIRS };

  static constexpr int cell(int x, int y) { return y * kSide + x; }
  uint32_t number() const { return number_; }
  int place() const { return place_; }
  const uint8_t *walls() const { return walls_; }  // of each cell, 1 for a wall; the maze is closed
  bool wall(int cell) const { return walls_[cell]; }
  // The side of a wall that is seen when one looks in this direction.
  Face face(int cell, int way) const { return Face(faces_[cell] >> (2 * way) & 3); }
  // What the torches give to a cell, kLightOne for 1.
  static constexpr int kLightOne = 200;
  int light(int x, int y) const { return x < 0 || y < 0 || x >= kSide || y >= kSide ? 0 : light_[cell(x, y)]; }
  bool seen(int cell, int at) const { return seen_[cell] <= at; }  // by the party, from then on: for the map

  // ---- the party ----

  struct Pose {
    float x, y;     // in cells
    float angle;    // 256 a turn
    float stride;   // cells walked: up and down once for each one
    float leaving;  // down the stairs, 0 to 1
  };
  Pose pose(int at) const;
  int life(int member, int at) const;  // 100 at the start

  int length() const { return length_; }  // cells of the way
  int way(int i) const { return way_[i]; }
  int stairs() const { return stairs_; }  // a cell of wall, at the end of the way
  float walk() const { return walk_; }    // steps for a cell
  float end() const { return end_; }      // the last move is over
  int mazes() const { return attempt_ + 1; }  // made until one had a way that fits

  // ---- what stands on the way ----

  struct Thing {
    Kind kind;
    float x, y, gone;  // the step when it is not there any more
  };
  static constexpr int kThings = 5;
  enum ThingIndex : int { COINS, DRINK, BOX, BEASTS };  // then the monster of each fight
  const Thing &thing(int i) const { return things_[i]; }

  struct Door {
    int cell;
    bool across_y;  // one goes through it along y
    float from;     // when it starts to go up
  };
  static constexpr int kDoorRises = 26;
  const Door &door() const { return door_; }
  float door_up(int at) const;  // 0 shut, 1 open
  float box_opens() const { return box_opens_; }

  // ---- the fights ----

  struct Blow {  // of the party, or of the monster (a strike)
    float at;
    uint8_t who, strength;  // who gives it, or takes it
  };
  static constexpr int kLands = 6, kStrikeLands = 5;  // steps later
  struct Fight {
    Kind kind;
    float at, dead, end;
    int blow_count, strike_count, strength;  // the strength of all the blows
    Blow blows[kBlows], strikes[kStrikes];
  };
  const Fight &fight(int i) const { return fights_[i]; }

  // ---- what the line of text says ----

  enum class Event : uint8_t { NONE, MEETS, HITS, LOSES, FALLS, DOOR, GOLD, POTION, CHEST, STAIRS };
  struct Saying {
    Event what;
    uint8_t who, amount;  // a member, or a kind of monster
  };
  Saying saying(int at) const;

 private:
  enum class Stage : uint8_t { NONE, DIG, WAY, LIGHT, READY };
  struct Move {
    float at, steps;
    uint8_t x, y, way;
    int8_t turn;   // quarters
    float go;      // cells
    bool in, out;  // from a halt, to a halt
    bool last;     // down the stairs
  };
  static constexpr int kMoves = 2 * kLongest + 8;  // at most

  void dig_();
  bool find_way_();
  int find_spot_(int percent, bool passage, int *taken, int &count) const;
  bool furnish_();
  float move_(zilloscope::Rng rng, float walk);
  float fight_(zilloscope::Rng &rng, Fight &fight, float at, bool hard);
  void share_strikes_();
  void light_up_();

  Stage stage_{Stage::NONE};
  uint32_t seed_{0}, number_{0};
  int place_{0}, attempt_{0};
  zilloscope::Rng rng_;

  uint8_t walls_[kCells], faces_[kCells], light_[kCells];
  uint16_t seen_[kCells];
  uint16_t from_[kCells], far_[kCells];  // the cell before on the way from the start, how many there are
  uint16_t reached_[kCells / 2];         // the cells of the maze, the nearest first
  int reached_count_{0};

  int length_{0}, stairs_{0};
  uint16_t way_[kLongest + 1];
  uint8_t ways_[kLongest + 1];  // the direction from each cell of the way to the next one
  int stops_[kThings], door_stop_{0};  // the cell of the way in front of each thing, of the door
  Thing things_[kThings];
  Door door_{};
  float box_opens_{0}, walk_{0}, end_{0};
  Fight fights_[kFights];
  Move moves_[kMoves];
  int move_count_{0};
};

}  // namespace dungeon
}  // namespace megazillo
