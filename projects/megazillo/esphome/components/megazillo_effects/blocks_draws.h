#pragma once
// The games of the blocks effect (blocks.cpp), chosen in advance, and what changes from a game to the next.
//
// The players play by themselves: most draws taken at random give a game that is over too soon, or where nothing much
// happens. AFTER A CHANGE OF THE RULES (blocks_game.h, blocks_game.cpp), CHOOSE THEM AGAIN: the same draws then give
// other games. tools/run_tests.py says so when it is to be done (blocks_game: "choose the games again"); then
//     build/native/zs_blocks_game_test choose
// writes the lines to put in kDraws.
#include <cstdint>

#include "blocks_game.h"
#include "cycles.h"

namespace megazillo {
namespace blocks {

// What is asked of a game: it ends by itself, neither too soon nor by force, and leaves the winner some time on the
// display; four lines go at once in it, or the winner has been far behind, for a while, with a high pile.
inline constexpr int kFirstEnd = 1000, kLastEnd = BlocksGame::kForce;
inline constexpr int kBehind = 5, kHighPile = 9, kLongBehind = 20;  // rows, rows, steps

inline constexpr int kDrawCount = 64;  // a power of two; each side wins half of them
inline constexpr uint16_t kDraws[kDrawCount] = {
    341, 1867, 1817, 785, 288, 1432, 101, 137, 1446, 1544, 1742, 805, 1862, 1835, 1669, 908,
    1840, 418, 1437, 600, 1296, 277, 1023, 1425, 397, 909, 1811, 1622, 1031, 489, 1866, 949,
    1261, 1480, 1787, 659, 882, 1033, 1014, 273, 787, 1219, 938, 84, 257, 1569, 191, 890,
    883, 1359, 1345, 779, 1113, 65, 830, 1194, 594, 1778, 1251, 749, 973, 885, 507, 34,
};

// The draw of the game of this number, on a display with this seed. The games follow each other through the list with a
// stride that is odd: all of them are seen before one comes back.
inline uint32_t draw_of(uint32_t seed, uint32_t number) {
  const uint32_t start = hash32(seed, 1), stride = hash32(seed, 2) | 1;
  return kDraws[(start + number * stride) % uint32_t(kDrawCount)];
}

// One of `count` things (three at least) for the game of this number, never that of the game before nor of the next
// one, known without going through the others: an even game takes any of them, an odd one any but those of its two
// neighbours. `what`: another draw for each kind of thing.
inline int unlike_neighbours(uint32_t seed, uint32_t number, uint32_t what, int count) {
  const auto any = [&](uint32_t even) { return int(hash32(seed, even, what) % uint32_t(count)); };
  if (number % 2 == 0)
    return any(number);
  const int before = any(number - 1), after = any(number + 1);
  int left = int(hash32(seed, number, what) % uint32_t(count - (before == after ? 1 : 2)));
  for (int one = 0;; one++)
    if (one != before && one != after && left-- == 0)
      return one;
}

}  // namespace blocks
}  // namespace megazillo
