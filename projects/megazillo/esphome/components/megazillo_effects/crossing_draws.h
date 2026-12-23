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

// What is asked of a round: all home between these steps, some roads and some water to cross, nobody who stands on the
// same spot for too long, no two who cross as one, no step where thinking costs too much. In a few of them somebody is
// bumped: it is funny.
inline constexpr int kFirstEnd = 670, kLastEnd = 830;
inline constexpr int kLeastRoads = 2, kLeastRivers = 2;     // lanes
inline constexpr int kLongestStay = 60, kLongestPair = 20;  // steps
inline constexpr int kMostLooks = 400;                      // places looked at in a step, by all of them together
inline constexpr int kMostBumps = 2;

inline constexpr int kDrawCount = 16;  // a power of two: the rounds for each place and each number of animals
inline constexpr int kBumped = 6;      // of these, those with a bump
inline constexpr uint16_t kDraws[kPlaceCount][CrossingRound::kMost][kDrawCount] = {
    {  // THE COUNTRY: one animal, two...
        {437, 905, 808, 21, 706, 87, 12, 2801, 1145, 29, 1777, 2741, 240, 45, 660, 60},
        {88, 1298, 435, 9, 22, 380, 84, 562, 836, 798, 784, 884, 822, 81, 1255, 60},
        {27, 21, 47, 7, 20, 32, 9, 5, 3, 8, 1, 53, 46, 16, 28, 37},
        {14, 42, 27, 25, 56, 11, 94, 5, 48, 57, 96, 31, 50, 46, 16, 33},
        {63, 42, 47, 48, 29, 77, 8, 49, 36, 73, 71, 50, 53, 46, 39, 33},
        {54, 19, 27, 2, 9, 11, 22, 10, 18, 70, 8, 64, 73, 50, 66, 34},
        {54, 14, 19, 35, 41, 2, 25, 13, 125, 100, 92, 49, 36, 53, 66, 37},
        {51, 63, 259, 355, 137, 11, 87, 421, 62, 55, 49, 240, 119, 31, 190, 50},
        {51, 67, 137, 27, 52, 47, 2, 61, 22, 135, 85, 3, 36, 89, 90, 37},
        {74, 41, 27, 331, 7, 428, 557, 223, 486, 3, 8, 76, 119, 230, 60, 34},
    },
    {  // THE CITY: one animal, two...
        {619, 20, 642, 5, 1256, 395, 10, 1197, 57, 55, 631, 45, 939, 28, 924, 933},
        {498, 42, 27, 2, 20, 900, 997, 73, 610, 700, 680, 874, 629, 28, 840, 994},
        {14, 32, 9, 56, 5, 22, 29, 77, 18, 3, 8, 49, 26, 72, 76, 66},
        {93, 91, 13, 9, 6, 23, 86, 110, 17, 106, 1, 73, 72, 45, 31, 113},
        {186, 51, 63, 184, 41, 140, 32, 23, 38, 18, 3, 36, 72, 28, 37, 33},
        {21, 30, 2, 13, 132, 5, 48, 4, 126, 117, 95, 131, 16, 122, 90, 33},
        {42, 19, 40, 150, 5, 24, 136, 17, 106, 1, 120, 81, 16, 39, 144, 28},
        {54, 297, 247, 63, 58, 19, 2, 12, 55, 141, 344, 255, 53, 181, 105, 318},
        {54, 121, 78, 47, 2, 205, 11, 107, 62, 84, 106, 114, 1, 66, 128, 33},
        {42, 35, 75, 333, 32, 266, 23, 287, 17, 18, 168, 95, 347, 373, 299, 378},
    },
    {  // THE JUNGLE: one animal, two...
        {1646, 51, 67, 1517, 94, 1528, 380, 1567, 62, 49, 1102, 1745, 50, 81, 1279, 318},
        {767, 101, 61, 6, 277, 688, 577, 534, 680, 300, 778, 82, 424, 66, 244, 103},
        {14, 41, 30, 2, 20, 25, 12, 5, 23, 8, 55, 49, 31, 50, 16, 33},
        {42, 58, 41, 30, 7, 61, 13, 9, 6, 11, 59, 29, 38, 3, 49, 39},
        {54, 14, 35, 52, 30, 13, 24, 92, 86, 10, 38, 18, 8, 49, 26, 45},
        {129, 58, 27, 47, 5, 22, 10, 18, 114, 112, 143, 50, 39, 28, 33, 209},
        {44, 27, 21, 102, 2, 40, 11, 94, 5, 24, 107, 29, 110, 8, 46, 33},
        {195, 14, 19, 121, 27, 242, 21, 164, 56, 11, 287, 168, 109, 26, 222, 284},
        {186, 83, 101, 7, 253, 61, 9, 12, 29, 38, 250, 57, 241, 50, 167, 34},
        {186, 525, 19, 79, 317, 437, 157, 719, 69, 18, 36, 26, 190, 373, 39, 645},
    },
    {  // THE SNOW: one animal, two...
        {35, 791, 7, 214, 20, 25, 630, 774, 18, 800, 457, 26, 700, 693, 504, 166},
        {58, 301, 596, 198, 40, 24, 635, 678, 382, 55, 449, 694, 26, 700, 329, 37},
        {35, 41, 21, 47, 7, 32, 13, 18, 3, 1, 36, 31, 50, 16, 39, 33},
        {41, 47, 40, 32, 62, 10, 84, 85, 97, 64, 55, 1, 71, 28, 43, 37},
        {42, 2, 56, 11, 22, 69, 84, 18, 64, 1, 49, 26, 65, 16, 28, 90},
        {74, 42, 19, 179, 91, 40, 6, 107, 86, 62, 17, 163, 68, 118, 28, 43},
        {74, 83, 27, 21, 32, 9, 56, 38, 17, 18, 15, 1, 26, 89, 53, 81},
        {99, 80, 52, 7, 156, 5, 24, 95, 76, 148, 119, 50, 28, 160, 66, 34},
        {63, 242, 20, 4, 108, 69, 233, 17, 70, 222, 131, 206, 16, 82, 111, 33},
        {247, 19, 93, 175, 25, 6, 174, 203, 77, 298, 275, 197, 127, 89, 279, 318},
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
