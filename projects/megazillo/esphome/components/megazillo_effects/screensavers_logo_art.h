#pragma once
// The drawings of the logo that bounces, one of the screensavers (screensavers_logo.cpp). No code of the saver here: rows
// of letters, one letter per pixel: 'c' the colour of the moment, 'x' the dark ink, '.' transparent. To change a drawing,
// change its letters (or add and remove whole rows and columns: every row of a drawing has the same length). The build
// stops, and names the drawing, when something does not fit. The logo is an invented one: no real brand here.
#include "drawing.h"

namespace megazillo {
namespace logo {

inline constexpr Ink kInks[] = {
    {'c', {255, 255, 255}},  // the colour of the moment: the code gives it, this one is never seen
    {'x', {4, 4, 12}},       // as the darkest squares behind
};

// The name, ZILLO: the part that leaves echoes behind it.
inline constexpr const char *const kName[] = {
    "cccccccccc....cc....cc........cc..........cccccc..",
    "cccccccccc....cc....cc........cc..........cccccc..",
    "......cccc..........cc........cc........cccc..cccc",
    "......cccc..........cc........cc........cccc..cccc",
    "....cccc....cccc....cccc......cccc......cccc..cccc",
    "....cccc....cccc....cccc......cccc......cccc..cccc",
    "..cccc......cccc....cccc......cccc......cccc..cccc",
    "..cccc......cccc....cccc......cccc......cccc..cccc",
    "cccc........cccc....cccc......cccc......cccc..cccc",
    "cccc........cccc....cccc......cccc......cccc..cccc",
    "cccccccccccc..cccc..cccccccc..cccccccc....cccccc..",
    "cccccccccccc..cccc..cccccccc..cccccccc....cccccc..",
};
DRAWING_CHECK(kName, kInks);

// The disc under it, with the word SCREEN.
inline constexpr const char *const kDisc[] = {
    "...................ccccccccccccc...................",
    "........ccccccccccccccccccccccccccccccccccc........",
    "....cccccccccccxxccxxcxxccxxxcxxxcxxccccccccccc....",
    ".cccccccccccccxcccxcccxcxcxcccxcccxcxccccccccccccc.",
    "cccccccccccccccxccxcccxxccxxccxxccxcxcccccccccccccc",
    ".cccccccccccccccxcxcccxcxcxcccxcccxcxccccccccccccc.",
    "....ccccccccccxxcccxxcxcxcxxxcxxxcxcxcccccccccc....",
    "........ccccccccccccccccccccccccccccccccccc........",
    "...................ccccccccccccc...................",
};
DRAWING_CHECK(kDisc, kInks);

// Their places in the logo, and its size: what bounces on the edges.
inline constexpr int kNameX = 1, kNameY = 1, kDiscX = 1, kDiscY = 15, kWide = 52, kHigh = 24;

}  // namespace logo
}  // namespace megazillo
