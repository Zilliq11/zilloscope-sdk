#pragma once
// The pictures on the walls of the maze, one of the screensavers (screensavers_maze.cpp), its bricks and their colours. No
// code of the saver here: rows of letters, one letter per cell. To change a picture, change its letters (or add and remove
// whole rows and columns, 16 rows at most: a picture is stretched to its frame, whatever its size); to add one, write it
// and name it in kPictures. The build stops, and names the drawing, when something does not fit.
#include "drawing.h"

namespace megazillo {
namespace maze {

using zilloscope::Rgb;

// ======================= the colours =======================

inline constexpr Rgb kMortar(190, 176, 164), kFrame(220, 180, 90);
inline constexpr Rgb kBricks[] = {{186, 74, 52}, {170, 62, 46}, {200, 88, 60}};
inline constexpr Rgb kFloors[] = {{112, 82, 56}, {150, 116, 76}};     // the two tiles of the floor
inline constexpr Rgb kCeilings[] = {{150, 154, 172}, {96, 100, 120}};  // the slabs, and the joints between them

inline constexpr Ink kInks[] = {
    // the chequered one
    {'y', {250, 200, 60}},
    {'r', {200, 50, 60}},
    // the landscape: sky, sun, grass
    {'b', {90, 160, 230}},
    {'s', {255, 230, 120}},
    {'g', {60, 140, 80}},
    // the portrait: background, face, eyes and mouth
    {'n', {40, 60, 120}},
    {'f', {255, 214, 70}},
    {'x', {30, 20, 30}},
};

// ======================= the wall =======================

// Which of kBricks each brick of a wall is: 8 rows of 4 bricks. The odd rows are shifted by half a brick: their first one
// goes on in the next stretch of wall.
inline constexpr const char *const kWall[] = {
    "0012",
    "0021",
    "1200",
    "0001",
    "0220",
    "1221",
    "1122",
    "0011",
};

// ======================= the pictures =======================

inline constexpr const char *const kChequers[] = {
    "ryryryryry",
    "yryryryryr",
    "ryryryryry",
    "yryryryryr",
    "ryryryryry",
    "yryryryryr",
    "ryryryryry",
    "yryryryryr",
};
DRAWING_CHECK(kChequers, kInks);

inline constexpr const char *const kLandscape[] = {
    "bbbbbbbbbb",
    "bbbbbsssbb",
    "bbbbbsssbb",
    "bbbbbsssbb",
    "bbbbbbbbbb",
    "gggggggggg",
    "gggggggggg",
    "gggggggggg",
};
DRAWING_CHECK(kLandscape, kInks);

inline constexpr const char *const kPortrait[] = {
    "nnnnffnnnn",
    "nnffffffnn",
    "nnfxffxfnn",
    "nffffffffn",
    "nffffffffn",
    "nnfxxxxfnn",
    "nnffffffnn",
    "nnnnffnnnn",
};
DRAWING_CHECK(kPortrait, kInks);

inline constexpr Drawing kPictures[] = {drawing(kChequers), drawing(kLandscape), drawing(kPortrait)};

}  // namespace maze
}  // namespace megazillo
