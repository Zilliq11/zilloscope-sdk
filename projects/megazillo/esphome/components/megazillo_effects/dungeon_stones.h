#pragma once
// The stones of a place of the dungeon effect: the six patterns of its walls, its floor, its ceiling and its door
// (stones.h). Their colours are in dungeon_art.h, their patterns in dungeon_stones.cpp. About 7 KB.
#include "stones.h"

namespace megazillo {
namespace dungeon {

class Stones : public StonePatterns<6> {
 public:
  enum Pattern : int { WALL, HUNG, STAIRS, FLOOR, ROOF, DOOR };

  void paint(int rows);  // the next ones
};

}  // namespace dungeon
}  // namespace megazillo
