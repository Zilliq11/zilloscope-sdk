#pragma once
// The races of the tiny racers (tiny_racers.cpp), chosen in advance: the drivers play by themselves, and a draw taken
// at random may give a race that nobody wins by three points before its time is up, or that is over too soon.
//
// AFTER A CHANGE OF THE RULES (tiny_racers_race.h, tiny_racers_race.cpp), OF A ROAD (tiny_racers_art.h) OR OF WHAT LIES
// ON THE TABLES (tiny_racers_places.cpp), CHOOSE THEM AGAIN: the same draws then give other races. tools/run_tests.py
// says so when it is to be done (tiny_racers: "choose the races again"); then
//     build/native/zs_tiny_racers_test choose
// writes the lines to put in kDraws.
#include <cstdint>

#include "cycles.h"
#include "tiny_racers_race.h"

namespace megazillo {
namespace tiny_racers {

// What is asked of a race, in steps: the third point of the winner is scored between these two, which leaves them on
// the display for 5 to 12 s (Race::kSlot); and the first one is never farther from the middle of the picture than this,
// in pixels up or down, so that all of them is in it.
inline constexpr int kFirstEnd = 980, kLastEnd = 1180;
inline constexpr float kFirstOne = 24;

inline constexpr int kDrawCount = 16;  // for each place, a power of two; each driver wins a quarter of them
inline constexpr uint16_t kDraws[kPlaceCount][kDrawCount] = {
    {116, 52, 102, 337, 13, 23, 223, 110, 136, 77, 36, 73, 89, 76, 252, 128},  // breakfast
    {152, 129, 104, 41, 47, 145, 32, 11, 203, 1, 218, 71, 82, 231, 276, 37},  // desk
    {14, 63, 35, 150, 6, 5, 23, 48, 29, 86, 85, 72, 46, 82, 165, 103},  // workbench
    {88, 41, 140, 2, 32, 94, 151, 29, 136, 161, 3, 64, 55, 26, 148, 16},  // billiards
    {67, 116, 140, 286, 69, 194, 260, 18, 220, 210, 143, 71, 46, 16, 39, 252},  // bath
    {14, 184, 19, 164, 102, 283, 150, 327, 69, 411, 180, 270, 206, 378, 167, 113},  // pond
    {158, 215, 14, 63, 41, 102, 150, 6, 23, 133, 251, 142, 207, 38, 298, 34},  // bedroom
    {44, 21, 47, 140, 9, 56, 59, 69, 86, 77, 114, 3, 162, 26, 16, 113},  // garden
};

// The draw of the race that comes to a place for the `visit`th time, on a display with this seed. The races follow each
// other through the list with a stride that is odd: all of them are seen before one comes back.
inline uint32_t draw_of(uint32_t seed, Place place, uint32_t visit) {
  const uint32_t start = hash32(seed, 1, place), stride = hash32(seed, 2, place) | 1;
  return kDraws[place][(start + visit * stride) % uint32_t(kDrawCount)];
}

}  // namespace tiny_racers
}  // namespace megazillo
