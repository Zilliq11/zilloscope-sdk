#pragma once
// The rounds of the lightbikes effect (lightbikes.cpp), chosen in advance: the riders play by themselves, and a draw
// taken at random may give a round that is over too soon, that lasts too long, or where all are out at once.
//
// AFTER A CHANGE OF THE RULES (lightbikes_round.h, lightbikes_round.cpp), CHOOSE THEM AGAIN: the same draws then give
// other rounds. tools/run_tests.py says so when it is to be done (lightbikes_round: "choose the rounds again"); then
//     build/native/zs_lightbikes_round_test choose
// writes the lines to put in kDraws.
#include <cstdint>

#include "cycles.h"
#include "lightbikes_round.h"

namespace megazillo {
namespace lightbikes {

// What is asked of a round, in steps: nobody out in the first 5 s of the race, some time from one who is out to the
// next, and an end that leaves the winner on the display for 4 to 8 s (BikeRound::kSlot).
inline constexpr int kNobodyOut = BikeRound::kStart + 152, kApart = 40;
inline constexpr int kFirstEnd = 500, kLastEnd = 610;

inline constexpr int kDrawCount = 64;  // a power of two; each colour wins a quarter of them
inline constexpr uint16_t kDraws[kDrawCount] = {
    130, 226, 152, 215, 129, 42, 67, 79, 202, 199, 78, 41, 75, 47, 245, 314,
    25, 9, 6, 187, 157, 56, 11, 182, 23, 24, 174, 251, 4, 235, 107, 29,
    142, 86, 260, 110, 201, 106, 302, 114, 168, 275, 109, 185, 162, 200, 180, 26,
    197, 154, 143, 357, 240, 339, 190, 169, 284, 28, 279, 173, 60, 66, 128, 34,
};

// The draw of the round of this number, on a display with this seed. The rounds follow each other through the list with
// a stride that is odd: all of them are seen before one comes back.
inline uint32_t draw_of(uint32_t seed, uint32_t number) {
  const uint32_t start = hash32(seed, 1), stride = hash32(seed, 2) | 1;
  return kDraws[(start + number * stride) % uint32_t(kDrawCount)];
}

}  // namespace lightbikes
}  // namespace megazillo
