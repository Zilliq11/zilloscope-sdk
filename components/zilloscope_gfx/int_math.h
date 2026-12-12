#pragma once
// Integer arithmetic without state, the same on the device, natively and in WebAssembly: rounded divisions (to the
// nearest, down) and the integer square root. Used by the angles (angle.h), the flights mode (its contract, its radar kit) and the projects'
// views; a helper of this kind wanted twice goes here, once (ARCHITECTURE.md, "Where a new thing goes").
#include <cstdint>

namespace zilloscope {

// a / b rounded to the nearest, halves away from zero; b > 0.
inline int64_t div_round(int64_t a, int64_t b) { return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b); }

// a / b rounded down (toward -infinity); b > 0.
inline int64_t floor_div(int64_t a, int64_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// The integer square root, floor.
inline uint64_t isqrt(uint64_t value) {
  uint64_t root = 0, bit = uint64_t(1) << 62;
  while (bit > value)
    bit >>= 2;
  while (bit != 0) {
    if (value >= root + bit) {
      value -= root + bit;
      root = (root >> 1) + bit;
    } else {
      root >>= 1;
    }
    bit >>= 2;
  }
  return root;
}

}  // namespace zilloscope
