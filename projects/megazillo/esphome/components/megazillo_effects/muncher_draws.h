#pragma once
// The levels of the muncher effect (muncher.cpp), chosen in advance: everybody plays by itself, and most draws taken at
// random give a level that is lost with much left to eat, or won too soon or too late.
//
// AFTER A CHANGE OF THE RULES (muncher_level.h, muncher_level.cpp), CHOOSE THEM AGAIN: the same draws then give other
// levels. tools/run_tests.py says so when it is to be done (muncher_level: "choose the levels again"); then
//     build/native/zs_muncher_level_test choose
// writes the lines to put in kDraws and in kLostDraws.
#include <cstdint>

#include "cycles.h"
#include "muncher_level.h"

namespace megazillo {
namespace muncher {

// What is asked of a level: over between these two steps, which leaves the time to read the score, and some pursuers
// caught, for that many points at least.
inline constexpr int kFirstEnd = 1240, kLastEnd = MuncherLevel::kSlot - MuncherLevel::kInterlude - 90;
inline constexpr int kLeastCaught = 600;

// Those that are won.
inline constexpr int kDrawCount = 128;  // a power of two: two hours of levels
inline constexpr uint16_t kDraws[kDrawCount] = {
    13, 27, 31, 43, 47, 60, 64, 65, 71, 80, 101, 113, 121, 127, 129, 132,
    146, 165, 171, 181, 184, 195, 198, 204, 219, 262, 276, 277, 319, 321, 338, 380,
    382, 383, 386, 394, 413, 414, 431, 432, 434, 443, 457, 473, 478, 482, 498, 500,
    515, 524, 530, 532, 561, 569, 573, 608, 622, 624, 625, 628, 629, 636, 639, 655,
    663, 672, 692, 698, 711, 714, 718, 733, 738, 760, 783, 809, 811, 813, 824, 825,
    835, 850, 852, 856, 858, 867, 869, 875, 884, 925, 930, 944, 945, 947, 962, 978,
    989, 995, 1038, 1039, 1047, 1048, 1057, 1058, 1076, 1112, 1129, 1136, 1138, 1140, 1145, 1146,
    1149, 1154, 1160, 1173, 1175, 1187, 1212, 1216, 1220, 1227, 1236, 1265, 1285, 1318, 1320, 1324,
};

// Those that are lost, one out of kLostEvery, with that many crumbs left at most: it was close.
inline constexpr int kLostCount = 16, kLostEvery = 8, kMostLeft = 12;  // the first two: powers of two
inline constexpr uint16_t kLostDraws[kLostCount] = {
    122, 246, 356, 484, 603, 654, 689, 735, 901, 913, 1260, 1281, 1309, 1466, 1943, 1988,
};

// Whether the level of this number is a lost one. In every kLostEvery levels its place moves on by one, four places in
// turn: it is not always the same world that is lost, and never two levels in a row.
inline bool lost(uint32_t seed, uint32_t number) {
  return number % kLostEvery == 2 + (hash32(seed, 4) + number / kLostEvery) % 4;
}

// The draw of the level of this number, on a display with this seed. The levels follow each other through each of the
// two lists with a stride that is odd: all of them are seen before one comes back.
inline uint32_t draw_of(uint32_t seed, uint32_t number) {
  const uint32_t start = hash32(seed, 1), stride = hash32(seed, 2) | 1, round = number / kLostEvery;
  if (lost(seed, number))
    return kLostDraws[(start + round * stride) % uint32_t(kLostCount)];
  uint32_t before = round;  // the lost ones, until then
  for (uint32_t other = round * kLostEvery; other < number; other++)
    before += lost(seed, other);
  return kDraws[(start + (number - before) * stride) % uint32_t(kDrawCount)];
}

}  // namespace muncher
}  // namespace megazillo
