#pragma once
// The small drawings of the beach, in letters (drawing.h): a crab, its two steps, and a sand castle.
#include "drawing.h"

namespace megazillo {
namespace beach {
namespace art {

constexpr const char *kCrabARows[] = {
    "r.......r",
    "rr.e.e.rr",
    ".rrrrrrr.",
    "..ooooo..",
    ".o.o.o.o.",
};
constexpr const char *kCrabBRows[] = {
    "rr.....rr",
    ".r.e.e.r.",
    ".rrrrrrr.",
    "..ooooo..",
    "o.o...o.o",
};
constexpr const char *kCastleRows[] = {
    "......f......",
    "......ff.....",
    "......p......",
    "l.l..lml..l.l",
    "lml..lmd..lmd",
    "lmd.llmdd.lmd",
    "lmdlmlmdmdlmd",
    "lmmmmmkmmmmdd",
    "lmkmmkkkmmkdd",
    "lmmmmkkkmmmdd",
};
constexpr Ink kInkTable[] = {
    {'r', {240, 84, 56}},    // the crab
    {'o', {196, 50, 44}},    // its belly and its legs
    {'e', {255, 255, 255}},  // its eyes
    {'f', {240, 60, 70}},    // the flag
    {'p', {120, 80, 60}},    // its pole
    {'l', {255, 230, 170}},  // sand in the light
    {'m', {232, 190, 120}},
    {'d', {190, 140, 88}},   // and in the shade
    {'k', {110, 72, 60}},    // the gate, the windows
};
DRAWING_CHECK(kCrabARows, kInkTable);
DRAWING_CHECK(kCrabBRows, kInkTable);
DRAWING_CHECK(kCastleRows, kInkTable);

constexpr Drawing kCrab[2] = {drawing(kCrabARows), drawing(kCrabBRows)};
constexpr Drawing kCastle = drawing(kCastleRows);
constexpr Inks kInks = make_inks(kInkTable);

}  // namespace art
}  // namespace beach
}  // namespace megazillo
