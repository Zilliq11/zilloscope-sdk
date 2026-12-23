#pragma once
// The looks of the marble run (marble_run.cpp): its colours and its small drawings. No code of the machine here. To
// change a colour, change its three numbers (red, green, blue, 0 to 255). To change a drawing, change its letters, one
// letter per pixel, '.' transparent; every row of a drawing has the same length. The build stops, and names the
// drawing, when something does not fit. In the close up everything is twice as large: a letter is then 2 x 2 pixels.
#include "drawing.h"

namespace megazillo {
namespace marble_run {

using zilloscope::Rgb;

// ======================= the marbles =======================

// Each marble takes one of these eight, at random. The code adds the shadow and the shine.
inline constexpr Rgb kMarbles[8] = {
    {236, 60, 56},    // red
    {60, 140, 250},   // blue
    {250, 196, 50},   // yellow
    {70, 206, 100},   // green
    {220, 100, 240},  // pink
    {250, 140, 50},   // orange
    {90, 224, 230},   // turquoise
    {240, 240, 250},  // white
};

// ======================= the looks of the machine =======================
// Three looks of the same machine, with the same letters in each: these letters are also those of the drawings below.

// Style workshop: wood and steel in front of a dark wall.
inline constexpr Ink kWorkshop[] = {
    {'a', {42, 34, 44}},     // the bricks of the wall
    {'b', {36, 29, 39}},     // every other brick
    {'j', {36, 29, 38}},     // the joints between the bricks
    {'f', {24, 19, 28}},     // the floor, the last row
    {'r', {214, 160, 92}},   // the rails, the edge of the box at the foot of the lift
    {'u', {132, 86, 50}},    // under the rails, that box
    {'p', {74, 56, 58}},     // the posts under the rails, the legs of the wheel
    {'s', {170, 180, 200}},  // light metal: the see-saw, the gate, the rim of the wheel, the top of the bowl
    {'d', {92, 98, 120}},    // dark metal: the lift, the spokes, the bottom of the bowl
    {'l', {255, 214, 140}},  // the light of the lamps on the wall, the axles
    {'o', {255, 90, 60}},    // the ring of the jump
    {'y', {255, 210, 80}},   // the same, every other piece
    {'D', {200, 60, 60}},    // the skin of the drum
    {'g', {250, 200, 70}},   // the bell
    {'G', {255, 230, 130}},  // its lip
};

// Style close_up: a toy in the open air.
inline constexpr Ink kToy[] = {
    {'a', {126, 200, 240}},  // the sky, in place of the bricks
    {'b', {120, 194, 236}},  // every other brick
    {'j', {108, 172, 206}},  // the joints between them
    {'f', {96, 174, 220}},   // the floor
    {'r', {250, 250, 255}},  // the rails
    {'u', {240, 90, 90}},    // under the rails
    {'p', {96, 160, 206}},   // the posts
    {'s', {255, 210, 70}},   // light metal
    {'d', {230, 140, 40}},   // dark metal
    {'l', {255, 255, 255}},  // the light on the sky, the axles
    {'o', {255, 90, 60}},    // the ring of the jump
    {'y', {255, 210, 80}},   // the same, every other piece
    {'D', {200, 60, 60}},    // the skin of the drum
    {'g', {250, 200, 70}},   // the bell
    {'G', {255, 230, 130}},  // its lip
};

// neon: true, in both styles: lines of light in the dark.
inline constexpr Ink kNeon[] = {
    {'a', {7, 7, 20}},       // the dark
    {'b', {7, 7, 20}},       // not used in neon: there are no bricks
    {'j', {12, 12, 34}},     // the lines of the grid, in place of the joints
    {'f', {18, 18, 46}},     // the floor
    {'r', {60, 220, 255}},   // the rails
    {'u', {16, 60, 96}},     // under the rails
    {'p', {20, 22, 54}},     // the posts
    {'s', {255, 80, 190}},   // light metal
    {'d', {96, 30, 110}},    // dark metal
    {'l', {120, 160, 255}},  // the axles (there are no lamps)
    {'o', {255, 90, 60}},    // the ring of the jump
    {'y', {255, 210, 80}},   // the same, every other piece
    {'D', {200, 60, 60}},    // the skin of the drum
    {'g', {250, 200, 70}},   // the bell
    {'G', {255, 230, 130}},  // its lip
};

// How much of the lamps' colour ('l') they put on the wall under them: 0 for none, 0.3 at most.
inline constexpr float kLamps = 0.16f;

// The cups of the wheel take these in turn; the four bars are the first four, from left to right.
inline constexpr Rgb kPaints[6] = {
    {240, 70, 70},   // red
    {250, 150, 50},  // orange
    {250, 220, 70},  // yellow
    {90, 210, 100},  // green
    {70, 160, 250},  // blue
    {170, 100, 240},  // violet
};
// What a bar and the drum turn to when a marble touches them, for a moment.
inline constexpr Rgb kStruck = {255, 255, 255};
// The light around the bell when it rings.
inline constexpr Rgb kRinging = {255, 220, 120};

// ======================= the drawings =======================

// The box at the foot of the lift, where the marbles wait: in front of them, it hides them.
inline constexpr const char *kBox[] = {
    "rrrrrrrrrrrrrrr",
    "uuuuuuuuuuuuuuu",
    "uuuuuuuuuuuuuuu",
    "uupppppppppppuu",
    "uuuuuuuuuuuuuuu",
    "uupppppppppppuu",
    "uuuuuuuuuuuuuuu",
};

// A cup of the lift: a marble stands on it.
inline constexpr const char *kLiftCup[] = {
    "s.....s",
    "sssssss",
};

// A cup of the wheel. '*': the paint of the cup (kPaints).
inline constexpr const char *kWheelCup[] = {
    "*.....*",
    "*.....*",
    "*******",
};

// The drum before the jump: it goes down a little when a marble jumps from it, its skin ('D') lights up.
inline constexpr const char *kDrum[] = {
    "DDDDDDD",
    "DDDDDDD",
    ".ddddd.",
    ".ddddd.",
    ".ddddd.",
};

// The bell beside the wheel: it swings when a marble leaves its cup.
inline constexpr const char *kBell[] = {
    ".ggggg.",
    ".ggggg.",
    ".ggggg.",
    "GGGGGGG",
};

// What flies away from a bar that rings, never enlarged. '*': the paint of the bar.
inline constexpr const char *kNote[] = {
    ".*.",
    "***",
    ".*.",
};

// ---- the checks of the build ----

inline constexpr Ink kPainted[] = {{'*', {}}};
DRAWING_CHECK(kBox, kWorkshop);
DRAWING_CHECK(kLiftCup, kWorkshop);
DRAWING_CHECK(kWheelCup, kPainted);
DRAWING_CHECK(kDrum, kWorkshop);
DRAWING_CHECK(kBell, kWorkshop);
DRAWING_CHECK(kNote, kPainted);

template<size_t N, size_t M> constexpr bool same_letters(const Ink (&a)[N], const Ink (&b)[M]) {
  for (size_t i = 0; i < N && i < M; i++)
    if (a[i].key != b[i].key)
      return false;
  return N == M;
}
static_assert(same_letters(kWorkshop, kToy), "kToy: not the letters of kWorkshop, in the same order");
static_assert(same_letters(kWorkshop, kNeon), "kNeon: not the letters of kWorkshop, in the same order");

}  // namespace marble_run
}  // namespace megazillo
