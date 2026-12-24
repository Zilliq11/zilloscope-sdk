#pragma once
// The games of the demons effect (demons.cpp), chosen in advance: most draws give no map, and a map may take too long
// to play, or too little.
//
// AFTER A CHANGE OF THE MAPS OR OF THE RULES (demons_level.h, demons_game.h and their .cpp), CHOOSE THEM AGAIN: the
// same draws then give other games. tools/run_tests.py says so when it is to be done (demons_game: "choose the games
// again"); then
//     build/native/zs_demons_game_test choose
// writes the lines to put in kDraws, in a few minutes.
#include <cstdint>

#include "cycles.h"
#include "demons_game.h"

namespace megazillo {
namespace demons {

// What is asked of a game: the gate reached between these steps, which leaves the score on the display for 2.6 to 8 s;
// all the demons dead, all there is to find found, every weapon fired so many times, and some life left. More than a
// third of them are rough: his life goes down until its figure changes colour (one in 300 of the games that fit).
inline constexpr int kFirstEnd = 1130, kLastEnd = 1300;
inline constexpr int kRounds[3] = {2, 30, 2};
inline constexpr int kLeastLife = 20;
inline constexpr int kRough = 24;  // how many of the games shown
inline constexpr int kLongestHalt = 6;  // steps without a move nor a demon to aim at

inline constexpr int kDrawCount = 64;  // a power of two
inline constexpr uint32_t kDraws[kDrawCount] = {
    78, 241, 783059, 423, 487, 97841, 311, 525, 172, 44, 836541, 579763,
    133, 508035, 259566, 189201, 461, 125, 99, 222, 246, 293, 104014, 69,
    218, 653169, 160029, 328, 137, 136, 928096, 352, 524, 287, 58, 190,
    176, 48303, 167580, 421, 840757, 207, 97, 901578, 302356, 662845, 249, 541992,
    173, 724400, 816779, 211, 272, 533, 297, 477, 33, 502042, 104, 264,
    99102, 452, 742788, 447022,
};

// The draw of the game of this number, on a display with this seed. The games follow each other through the list with a
// stride that is odd: all of them are seen before one comes back.
inline uint32_t draw_of(uint32_t seed, uint32_t number) {
  const uint32_t start = hash32(seed, 1), stride = hash32(seed, 2) | 1;
  return kDraws[(start + number * stride) % uint32_t(kDrawCount)];
}

}  // namespace demons
}  // namespace megazillo
