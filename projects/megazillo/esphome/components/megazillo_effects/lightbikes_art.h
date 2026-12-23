#pragma once
// The drawings of the lightbikes effect (lightbikes.cpp) and the colours of its riders. No code here: rows of letters,
// one letter per pixel, '.' transparent. To change a drawing, change its letters (or add and remove whole rows and
// columns: every row of a drawing has the same length); to change a colour, change it in kTeams or in kInks. The build
// stops, and names the drawing, when something does not fit.
#include "drawing.h"

namespace megazillo {
namespace lightbikes {

using zilloscope::Rgb;

// ======================= the colours =======================

// The riders: their names, as the end of a round writes them, in capitals; their colours.
struct Team {
  const char *name;
  Rgb color, shade;  // the walls and the lights; the letters c and d of the machines seen from above and in the arena
  Rgb bright, dark;  // the letters c and d of the machines of the view behind a rider, that are all light
};
inline constexpr Team kTeams[] = {
    {"CYAN", {60, 230, 255}, {33, 127, 140}, {83, 233, 255}, {30, 115, 128}},
    {"ORANGE", {255, 150, 40}, {140, 83, 22}, {255, 163, 66}, {128, 75, 20}},
    {"PINK", {255, 70, 170}, {140, 39, 94}, {255, 92, 180}, {128, 35, 85}},
    {"GREEN", {130, 255, 90}, {72, 140, 50}, {145, 255, 110}, {65, 128, 45}},
};

inline constexpr Ink kInks[] = {
    // the rider's own colour and its shade: those of kTeams, whatever is written here
    {'c', {}},
    {'d', {}},
    // outlines, tyres, holes
    {'k', {10, 10, 22}},
    // the motor, seen from above
    {'m', {20, 20, 40}},
    // the machine of the arena: dark metal, light metal
    {'n', {54, 58, 84}},
    {'N', {90, 96, 128}},
    // its rider, all in white
    {'w', {214, 224, 240}},
    {'W', {255, 255, 255}},
    // its tail light
    {'L', {255, 70, 60}},
    // the shell of the low machine
    {'g', {84, 90, 122}},
};

// ======================= seen from above =======================

// A machine that goes to the right, its lamp in front. The others are this one, turned; the middle of its cell is
// between the 4th and the 5th column, and between the 2nd and the 3rd row.
inline constexpr const char *kAbove[] = {
    "dddcccddd",
    "mmcWWWccW",
    "mmcWWWccW",
    "dddcccddd",
};

// ======================= in the arena =======================

// A rider on their machine, going to the right.
inline constexpr const char *kBikeSide[] = {
    "........kkkkk.......",
    "......kkwwwWWk......",
    "....kkcwwwwwwckk....",
    "..kkcccccwwccccckk..",
    ".kkkkcccccccccckkkk.",
    "knNNkkccddddcckkNNnk",
    "kNccNkkddddddkkNccNk",
    "kNccNk.kkkkkk.kNccNk",
    "knNNnk........knNNnk",
    ".kkkk..........kkkk.",
};
// Going away.
inline constexpr const char *kBikeBack[] = {
    ".....kkk.....",
    "....kwwwk....",
    "....kwWwk....",
    "....kwwwk....",
    "..kkkkkkkkk..",
    ".kcccwcwccck.",
    "kccdcccccdcck",
    "kcdkccccckdck",
    "kkk.kdddk.kkk",
    "...kkLLLkk...",
    "...kNLLLNk...",
    "...kNnnnNk...",
    "...kNcccNk...",
    "...kNcccNk...",
    "...kNnnnNk...",
    "....kkkkk....",
};
// Coming.
inline constexpr const char *kBikeFront[] = {
    ".....kkk.....",
    "....kwwwk....",
    "....kWWWk....",
    "....kwwwk....",
    "..kkkccckkk..",
    ".kccccwcccck.",
    "kccdcccccdcck",
    "kcdkccccckdck",
    "kkk.kccck.kkk",
    "...kNWWWNk...",
    "...kNWWWNk...",
    "...kNnnnNk...",
    "...kNcccNk...",
    "...kNcccNk...",
    "...kNnnnNk...",
    "....kkkkk....",
};

// ======================= behind a rider =======================

// The low machine that is all light, no rider to be seen: from behind or in front, then from the side.
inline constexpr const char *kCycleBack[] = {
    ".....ggggg.....",
    "....gkkkkkg....",
    "....gkWWWkg....",
    "...cgkkkkkgc...",
    "..ccgggggggcc..",
    ".cc.ddddddd.cc.",
    ".c.ddcccccdd.c.",
    "...dcccccccd...",
    "...dckkkkkcd...",
    "...dckWWWkcd...",
    "....ckWWWkc....",
    ".....kWWWk.....",
    ".....kkkkk.....",
    "......kkk......",
};
inline constexpr const char *kCycleSide[] = {
    ".......ggggg.......",
    ".....ggkWWWkgg.....",
    "...ddccgkkkgccdd...",
    "..cccddcccccddccc..",
    ".ckkkcdcccccdckkkc.",
    "ckkWkkcdddddckkWkkc",
    "ckWWWkckkkkkckWWWkc",
    "ckkWkkc.....ckkWkkc",
    ".ckkkc.......ckkkc.",
    "..ccc.........ccc..",
};

// ======================= the checks =======================

DRAWING_CHECK(kAbove, kInks);
DRAWING_CHECK(kBikeSide, kInks);
DRAWING_CHECK(kBikeBack, kInks);
DRAWING_CHECK(kBikeFront, kInks);
DRAWING_CHECK(kCycleBack, kInks);
DRAWING_CHECK(kCycleSide, kInks);

}  // namespace lightbikes
}  // namespace megazillo
