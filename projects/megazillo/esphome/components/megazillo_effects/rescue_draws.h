#pragma once
// The levels of the rescue effect (rescue.cpp), chosen in advance: with a draw taken at random, the last gnomes may
// come home too late for the words of the end. For each level, its draw alone: the display plays it, it does not search.
//
// AFTER A CHANGE OF THE RULES (rescue_cave.h, rescue_cave.cpp), CHOOSE THEM AGAIN: the same draws then give other
// levels. tools/run_tests.py says so when it is to be done (rescue_cave: "choose the levels again"); then
//     build/native/zs_rescue_cave_test choose
// writes the lines to put in kDraws.
#include <cstdint>

#include "cycles.h"
#include "rescue_cave.h"

namespace megazillo {
namespace rescue {

// What is asked of a level: the last one home between these steps, which leaves 4 to 11 s to the words of the end, and
// never long to wait between one who gets home and the next.
inline constexpr int kFirstEnd = 1380, kLastEnd = 1590;
inline constexpr int kLongestWait = 130;

inline constexpr int kEach = 16;  // levels in each place, a power of two
// Of these, those where somebody digs a shaft, and a ramp, at least; every level has a bridge, a tunnel and a bomb.
inline constexpr int kWithShaft = 9, kWithRamp = 9;

// In the order of the places: mine, garden, ice, works.
inline constexpr int kPlacesDrawn = 4;
inline constexpr uint16_t kDraws[kPlacesDrawn][kEach] = {
    {14, 27, 21, 7, 9, 11, 5, 22, 4, 10, 17, 15, 3, 8, 1, 26},
    {44, 42, 41, 30, 47, 40, 32, 62, 49, 50, 53, 46, 39, 60, 37, 34},
    {83, 67, 78, 75, 69, 77, 84, 64, 68, 73, 65, 72, 71, 76, 82, 66},
    {88, 91, 125, 100, 87, 92, 107, 126, 85, 97, 109, 95, 89, 96, 98, 103},
};

// The level of a number on a display: the places in turn, from anywhere, or always the one to stay in. The levels of a
// place follow each other with a stride that is odd: all of them are seen before one comes back.
struct Pick {
  int place;
  uint32_t draw;
};
inline Pick level_of(uint32_t seed, uint32_t number, int stay) {
  constexpr uint32_t kPlaces = uint32_t(kPlacesDrawn);
  const uint32_t turn = hash32(seed, 3) % kPlaces + number;
  const uint32_t place = stay < 0 ? turn % kPlaces : uint32_t(stay), rank = stay < 0 ? turn / kPlaces : number;
  const uint32_t start = hash32(seed, 1, place), stride = hash32(seed, 2, place) | 1;
  return {int(place), kDraws[place][(start + rank * stride) % uint32_t(kEach)]};
}

}  // namespace rescue
}  // namespace megazillo
