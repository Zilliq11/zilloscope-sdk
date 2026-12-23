#pragma once
// The tartans of the ludicrous jump (warp_ludicrous.cpp). No code of the jump here. A cloth has 48 threads, the same
// ones in both directions: a tartan gives the first half of them, from one edge, as [colour, how many of them side by
// side]; the other half is its mirror. To retouch a cloth, change its threads: a half always has 24, and the build
// stops, and names the tartan, when it does not. Far down the tunnel only one thread in four still counts: a line of a
// single thread shows on the near half of the walls.
#include <cstddef>

#include "../zilloscope_gfx/color.h"

namespace megazillo {
namespace ludicrous {

using zilloscope::Rgb;

// Some threads of one colour, side by side.
struct Threads {
  Rgb color;
  int count;
};

// Deep red, crossed by green and navy, a bright yellow line in the navy.
inline constexpr Threads kRed[] = {
    {{206, 18, 30}, 9},   // red, the ground of the cloth
    {{14, 70, 40}, 4},    // dark green
    {{206, 18, 30}, 2},   // red
    {{12, 24, 84}, 6},    // navy
    {{250, 214, 70}, 1},  // yellow, the bright line
    {{206, 18, 30}, 2},   // red, 4 with its mirror
};
// Forest green and midnight blue, a white line, red in the middle of the blue.
inline constexpr Threads kGreen[] = {
    {{16, 104, 52}, 8},    // green, the ground of the cloth
    {{10, 22, 60}, 6},     // midnight blue
    {{16, 104, 52}, 3},    // green
    {{240, 240, 230}, 1},  // white, the bright line
    {{10, 22, 60}, 4},     // midnight blue
    {{210, 40, 40}, 2},    // red, 4 with its mirror
};
// Royal blue on black, sky blue and white lines, purple in the middle.
inline constexpr Threads kBlue[] = {
    {{24, 60, 170}, 8},    // royal blue, the ground of the cloth
    {{8, 12, 40}, 5},      // almost black
    {{90, 190, 240}, 2},   // sky blue
    {{24, 60, 170}, 4},    // royal blue
    {{240, 240, 250}, 1},  // white, the bright line
    {{120, 30, 130}, 4},   // purple, 8 with its mirror
};
// Yellow and black, a red line, cream in the middle of the black.
inline constexpr Threads kGold[] = {
    {{240, 184, 30}, 8},   // gold, the ground of the cloth
    {{24, 20, 24}, 6},     // black
    {{240, 184, 30}, 3},   // gold
    {{220, 40, 30}, 1},    // red, a thin line
    {{24, 20, 24}, 3},     // black
    {{250, 240, 220}, 3},  // cream, 6 with its mirror
};

inline constexpr int kThreads = 48;  // of a cloth

struct Tartan {
  Rgb thread[kThreads];
};

template<size_t N> constexpr int threads_of(const Threads (&half)[N]) {
  int sum = 0;
  for (size_t i = 0; i < N; i++)
    sum += half[i].count;
  return sum;
}

template<size_t N> constexpr Tartan tartan(const Threads (&half)[N]) {
  Tartan cloth{};
  int at = 0;
  for (size_t i = 0; i < N; i++)
    for (int k = 0; k < half[i].count; k++, at++) {
      cloth.thread[at] = half[i].color;
      cloth.thread[kThreads - 1 - at] = half[i].color;
    }
  return cloth;
}

#define TARTAN_CHECK(half) \
  static_assert(threads_of(half) * 2 == kThreads, #half ": its counts do not add up to 24 threads")
TARTAN_CHECK(kRed);
TARTAN_CHECK(kGreen);
TARTAN_CHECK(kBlue);
TARTAN_CHECK(kGold);
#undef TARTAN_CHECK

// In the order of the tour, and of the option's names (warp.cpp).
inline constexpr Tartan kTartans[] = {tartan(kRed), tartan(kGreen), tartan(kBlue), tartan(kGold)};
inline constexpr int kTartanCount = int(sizeof(kTartans) / sizeof(kTartans[0]));

}  // namespace ludicrous
}  // namespace megazillo
