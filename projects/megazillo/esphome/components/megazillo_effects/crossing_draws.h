#pragma once
// The rounds of the crossing effect (crossing.cpp), chosen in advance, and what changes from a round to the next.
//
// The animals cross by themselves: with a draw taken at random, one may still be on its way at the end, or all of them
// home too soon. AFTER A CHANGE OF THE RULES (crossing_round.h, crossing_round.cpp), OF THE LENGTH OF A DRAWING OR OF
// WHAT DRIVES AND FLOATS IN A PLACE (crossing_art.h), CHOOSE THEM AGAIN: the same draws then give other rounds.
// tools/run_tests.py says so when it is to be done (crossing_round: "choose the rounds again"); then
//     build/native/zs_crossing_round_test choose
// writes the lines to put in kDraws.
#include <cstdint>

#include "crossing_art.h"
#include "crossing_round.h"
#include "cycles.h"

namespace megazillo {
namespace crossing {

// What is asked of a round: all home between these steps, which leaves 3 to 7 s to say so, some roads and some water to cross, nobody who stands on the
// same spot for too long, no two who cross as one, no step where thinking costs too much. In a few of them somebody is
// bumped: it is funny.
inline constexpr int kFirstEnd = 670, kLastEnd = 770;
inline constexpr int kLeastRoads = 2, kLeastRivers = 2;     // lanes
inline constexpr int kLongestStay = 60, kLongestPair = 20;  // steps
inline constexpr int kMostLooks = 400;                      // places looked at in a step, by all of them together
inline constexpr int kMostBumps = 2;

inline constexpr int kDrawCount = 16;  // a power of two: the rounds for each place and each number of animals
inline constexpr int kBumped = 6;      // of these, those with a bump
inline constexpr uint16_t kDraws[kPlaceCount][CrossingRound::kMost][kDrawCount] = {
    {  // THE COUNTRY: one animal, two...
        {437, 101, 905, 808, 21, 706, 12, 2801, 1145, 29, 1777, 2741, 240, 45, 660, 60},
        {88, 1298, 435, 9, 380, 84, 562, 114, 836, 798, 784, 884, 822, 81, 1255, 60},
        {27, 47, 7, 61, 20, 32, 9, 5, 3, 8, 1, 53, 46, 16, 28, 37},
        {14, 42, 58, 25, 56, 11, 94, 5, 48, 62, 57, 96, 31, 50, 46, 33},
        {63, 42, 47, 48, 29, 77, 8, 49, 36, 73, 71, 50, 53, 46, 39, 33},
        {54, 19, 2, 9, 22, 10, 18, 70, 8, 64, 73, 50, 39, 66, 37, 34},
        {54, 14, 58, 35, 41, 2, 25, 13, 125, 100, 92, 49, 36, 53, 66, 37},
        {51, 74, 259, 79, 355, 137, 11, 87, 421, 62, 55, 240, 119, 190, 50, 90},
        {51, 67, 137, 27, 52, 47, 61, 135, 84, 85, 3, 36, 89, 71, 144, 90},
        {74, 78, 41, 27, 331, 7, 428, 557, 223, 486, 107, 3, 76, 119, 230, 34},
    },
    {  // THE CITY: one animal, two...
        {619, 20, 642, 5, 1256, 86, 395, 1197, 55, 631, 45, 939, 81, 60, 924, 933},
        {498, 42, 27, 20, 900, 108, 86, 997, 610, 700, 680, 874, 629, 28, 840, 994},
        {14, 32, 9, 56, 5, 29, 77, 38, 18, 3, 8, 49, 72, 76, 66, 103},
        {93, 91, 13, 9, 23, 107, 86, 110, 17, 106, 1, 73, 65, 72, 45, 113},
        {186, 51, 63, 184, 41, 52, 140, 32, 23, 38, 18, 3, 36, 72, 28, 37},
        {21, 30, 2, 145, 150, 13, 132, 48, 4, 126, 117, 95, 16, 122, 90, 33},
        {42, 179, 40, 150, 5, 24, 17, 106, 70, 1, 120, 81, 16, 39, 144, 28},
        {54, 297, 247, 63, 58, 19, 2, 12, 55, 141, 344, 255, 349, 105, 318, 90},
        {54, 116, 121, 2, 214, 11, 107, 86, 106, 114, 109, 1, 95, 66, 128, 33},
        {35, 75, 333, 32, 266, 287, 17, 18, 168, 49, 95, 347, 373, 299, 378, 43},
    },
    {  // THE JUNGLE: one animal, two...
        {1646, 51, 1517, 145, 94, 1528, 380, 1567, 62, 97, 49, 1102, 1745, 50, 1279, 318},
        {767, 101, 61, 6, 277, 688, 142, 117, 577, 534, 680, 300, 778, 82, 424, 244},
        {41, 30, 2, 20, 25, 12, 5, 23, 38, 8, 55, 68, 49, 31, 16, 33},
        {51, 44, 42, 58, 41, 7, 61, 13, 9, 59, 29, 38, 3, 49, 45, 39},
        {14, 35, 52, 30, 13, 24, 92, 86, 10, 38, 18, 109, 8, 49, 26, 45},
        {51, 129, 58, 47, 5, 22, 10, 18, 114, 112, 143, 50, 39, 66, 33, 209},
        {44, 21, 102, 2, 40, 94, 5, 24, 48, 107, 29, 110, 114, 8, 46, 33},
        {312, 195, 14, 19, 121, 27, 242, 30, 164, 56, 11, 287, 109, 26, 222, 284},
        {186, 83, 101, 7, 253, 61, 9, 12, 29, 38, 250, 57, 241, 50, 167, 34},
        {186, 525, 19, 437, 101, 157, 87, 719, 731, 69, 18, 36, 26, 190, 373, 645},
    },
    {  // THE SNOW: one animal, two...
        {833, 791, 7, 214, 20, 25, 630, 86, 774, 18, 800, 457, 26, 859, 700, 504},
        {301, 596, 198, 40, 24, 635, 835, 382, 449, 694, 26, 65, 700, 60, 329, 37},
        {42, 35, 41, 21, 47, 40, 32, 13, 18, 3, 1, 36, 31, 50, 39, 33},
        {41, 47, 40, 32, 59, 62, 10, 84, 85, 97, 64, 55, 1, 71, 28, 37},
        {54, 42, 91, 61, 11, 22, 69, 84, 18, 64, 1, 68, 49, 65, 28, 90},
        {74, 83, 42, 19, 179, 91, 40, 6, 107, 86, 17, 163, 68, 118, 28, 43},
        {54, 74, 83, 27, 32, 56, 38, 17, 18, 15, 1, 26, 65, 89, 53, 81},
        {99, 80, 52, 156, 5, 24, 95, 89, 76, 148, 119, 50, 28, 160, 66, 34},
        {63, 124, 91, 242, 20, 4, 271, 233, 17, 70, 222, 131, 206, 16, 111, 33},
        {247, 19, 93, 175, 25, 6, 325, 203, 302, 298, 275, 197, 127, 299, 279, 318},
    },
};

// The draw of a round. visit: how many rounds that place has had. The rounds of a place and of a number of animals
// follow each other through their list with a stride that is odd: all of them are seen before one comes back.
inline uint32_t draw_of(uint32_t seed, int place, int animals, uint32_t visit) {
  const uint32_t start = hash32(seed, 1, uint32_t(place), uint32_t(animals)), stride = hash32(seed, 2) | 1;
  return kDraws[place][animals - 1][(start + visit * stride) % uint32_t(kDrawCount)];
}

// How many animals cross in the round of this number, 1 to kMost: never as many as in the round before nor in the next
// one, known without going through the others. An even round takes any number, an odd one any but those of its two
// neighbours.
inline int animals_of(uint32_t seed, uint32_t number) {
  constexpr int kMost = CrossingRound::kMost;
  const auto any = [&](uint32_t even) { return 1 + int(hash32(seed, even, 3) % uint32_t(kMost)); };
  if (number % 2 == 0)
    return any(number);
  const int before = any(number - 1), after = any(number + 1);
  int left = int(hash32(seed, number, 3) % uint32_t(kMost - (before == after ? 1 : 2)));
  for (int one = 1;; one++)
    if (one != before && one != after && left-- == 0)
      return one;
}

}  // namespace crossing
}  // namespace megazillo
