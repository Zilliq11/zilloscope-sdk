#pragma once
// The stones of a place of the demons effect: the eight patterns of its walls, floors and ceilings (stones.h). Their
// colours are in demons_art.h, their patterns in demons_stones.cpp. About 9 KB.
#include "stones.h"

namespace megazillo {
namespace demons {

class Stones : public StonePatterns<8> {
 public:
  enum Pattern : int { WALL, OTHER_WALL, PASSAGE, FLOOR, ROOF, POOL, CRATE, STEP };

  void paint(int rows);  // the next ones
};

}  // namespace demons
}  // namespace megazillo
