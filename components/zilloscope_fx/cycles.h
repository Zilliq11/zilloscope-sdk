#pragma once
// Randomness that depends on the time only, for the effects of any project. A mirror joins an effect at any time but
// replays only its last minute (Controller::kMaxCatchUpSteps): an effect whose state comes from all its past (a random
// draw at each step, a position summed since the start, the next event drawn when the last one ends) would show it
// another scene for as long as it runs. So each effect takes one seed at its start, and draws what it needs from a hash of
// that seed and of a number the time gives: the step of its simulation, or the cycle of one of its particles, each
// particle coming back on a period of its own.
#include <cstdint>

#include "../zilloscope/hash.h"
#include "../zilloscope_gfx/rng.h"

namespace zilloscope {
namespace fx {

// A hash of the seed and of up to three numbers (a particle, its cycle, a draw).
inline uint32_t hash32(uint32_t seed, uint32_t a, uint32_t b = 0, uint32_t c = 0) {
  return mix32(mix32(mix32(seed ^ mix32(a + 0x9e3779b9u)) ^ (b * 0x85ebca6bu + 1)) ^ (c * 0xc2b2ae35u + 2));
}

// A hash of a place (a pixel, a cell), without a seed: the grain of a ground, of a texture.
inline uint32_t hash_xy(uint32_t x, uint32_t y) {
  uint32_t h = x * 374761393u + y * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}

// A hash as a number in [0, 1), exact in a float.
inline float unit_of(uint32_t hash) { return float(hash >> 8) / 16777216.0f; }
// A draw in [0, 1) from the seed and up to three numbers (a particle, what is drawn for it).
inline float unit(uint32_t seed, uint32_t a, uint32_t b = 0, uint32_t c = 0) { return unit_of(hash32(seed, a, b, c)); }
// The one of a place, without a seed.
inline float unit_xy(int x, int y) { return unit_of(hash_xy(uint32_t(x), uint32_t(y))); }

// A generator for the draws of one particle in one cycle (or of one step).
inline Rng rng_of(uint32_t seed, uint32_t a, uint32_t b = 0, uint32_t c = 0) {
  return Rng(hash32(seed, a, b, c) | 1);
}

// Where `now` is in a slot repeating every `period` ms, shifted by `offset`: the cycle's number and the time into it.
struct CycleAt {
  uint32_t index;
  uint32_t at;
};
inline CycleAt cycle_at(uint64_t now_ms, uint32_t period, uint32_t offset) {
  const uint64_t t = uint64_t(now_ms) + offset;
  return {uint32_t(t / period), uint32_t(t % period)};
}

}  // namespace fx
}  // namespace zilloscope
