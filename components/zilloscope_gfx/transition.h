#pragma once
// Transitions from one picture to the next (the tiles mode's, from one item to the next): the two pictures drawn on
// their canvases, composed by the time elapsed since the transition began. Without state and in integer arithmetic,
// so the device, the simulator and the mirrors compose the same pixels at the same step. Checked by
// tests/transitions/vectors.txt (tests/contracts_test.cpp), natively and in WebAssembly.
//
//   cut         the next picture at once
//   slide_left  the next picture pushes the previous one out to the left
//   slide_up    the same, upwards
//   fade        the previous picture blends into the next one
//   wipe        a curtain from left to right uncovers the next picture
//   dissolve    the pixels switch one by one, in an order drawn from `seed` (the same everywhere)
#include <cstdint>
#include <string>

#include "canvas.h"

namespace zilloscope {

enum class Transition : uint8_t { CUT, SLIDE_LEFT, SLIDE_UP, FADE, WIPE, DISSOLVE };

// "cut", "slide_left"...; false for another name.
bool transition_from_name(const std::string &name, Transition &transition);
const char *transition_name(Transition transition);

// `out` gets `from` at elapsed 0 and `to` from `duration_ms` on (the three canvases of the same size; `out` may be
// neither of the others).
void compose_transition(Canvas &out, const Canvas &from, const Canvas &to, Transition transition, uint32_t elapsed_ms,
                        uint32_t duration_ms, uint32_t seed);

// The hash that orders the dissolve's pixels (lowbias32): the same 32 bits on every platform.
inline uint32_t transition_hash(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352dU;
  x ^= x >> 15;
  x *= 0x846ca68bU;
  x ^= x >> 16;
  return x;
}

}  // namespace zilloscope
