#pragma once
// The drawings of the flying sets, one of the screensavers (screensavers_flying.cpp), and their colours. No code of the
// saver here: rows of letters, one letter per pixel, '.' transparent. To change a drawing, change its letters (or add and
// remove whole rows and columns: every row of a drawing has the same length); to change a colour, change it in kInks. The
// build stops, and names the drawing, when something does not fit. Everything flies to the left.
#include "drawing.h"

namespace megazillo {
namespace flying {

// ======================= the colours =======================

inline constexpr Ink kInks[] = {
    // outline of the screen
    {'x', {26, 20, 34}},
    // wood of the set: front, light edge, dark side
    {'o', {176, 98, 48}},
    {'O', {216, 134, 70}},
    {'d', {122, 62, 38}},
    // metal of its aerial and its buttons, dark and light
    {'g', {120, 126, 146}},
    {'G', {190, 196, 212}},
    // feathers: white, their shade, their edge
    {'w', {255, 255, 255}},
    {'v', {206, 216, 240}},
    {'V', {150, 164, 204}},
    // icing of the doughnut: light, pink, its shade; its sprinkles
    {'P', {255, 196, 220}},
    {'p', {255, 150, 190}},
    {'q', {214, 96, 146}},
    {'y', {255, 214, 90}},
    {'c', {90, 220, 240}},
    {'r', {230, 60, 60}},
    // dough and bread: light, plain, crust
    {'B', {246, 206, 140}},
    {'b', {222, 170, 104}},
    {'n', {160, 104, 60}},
    // the picture on the screen: its place only, the programme is drawn by the code
    {'S', {10, 40, 24}},
};

// ======================= the drawings =======================

// A television set. The letters S are its screen: keep them in one rectangle, whose top left corner is said below.
inline constexpr const char *const kSet[] = {
    "..g......g........",
    "...g....g.........",
    "....g..g..........",
    ".....gg...........",
    ".OOOOOOOOOOOOOOO..",
    "OooooooooooooooodO",
    "OoxxxxxxxxxxooGodd",
    "OoxSSSSSSSSxoGGodd",
    "OoxSSSSSSSSxooGodd",
    "OoxSSSSSSSSxoooodd",
    "OoxSSSSSSSSxogogdd",
    "OoxSSSSSSSSxoooodd",
    "OoxSSSSSSSSxogogdd",
    "Ooxxxxxxxxxxoooodd",
    "ooooooooooooooood.",
    "..dd.........dd...",
};
inline constexpr int kScreenX = 3, kScreenY = 7, kScreenW = 8, kScreenH = 6;  // of the letters S in it
DRAWING_CHECK(kSet, kInks);

// The wing nearest to us, attached to the set at its lower right, from the highest to the lowest: a beat goes through the
// four and back. The far wing is the same, darker.
inline constexpr const char *const kWing0[] = {
    "..wv..........",
    ".wwwwv........",
    ".wwwwwwv......",
    ".vwwwwwwwv....",
    "..wwwwwwwwwv..",
    "..VvwwwwwwwwV.",
    "....VvvwwwwwV.",
    "......VVvvwwV.",
    ".........VVV..",
};
DRAWING_CHECK(kWing0, kInks);
inline constexpr const char *const kWing1[] = {
    "..............",
    "wwv...........",
    "wwwwwvv.......",
    "vwwwwwwwwwvv..",
    ".vwwwwwwwwwwV.",
    "..VvvwwwwwwwV.",
    "....VVvvvvwwV.",
    ".......VVVVV..",
};
DRAWING_CHECK(kWing1, kInks);
inline constexpr const char *const kWing2[] = {
    ".......vvwwwv.",
    "...vwwwwwwwwV.",
    ".vwwwwwwwwwwV.",
    "wwwwwwwwwvvV..",
    "vwwwwvvvVV....",
    ".VVVV.........",
};
DRAWING_CHECK(kWing2, kInks);
inline constexpr const char *const kWing3[] = {
    "........vwwwv.",
    "......vwwwwwV.",
    "....vwwwwwwwV.",
    "...vwwwwwwvV..",
    "..wwwwwwvV....",
    ".vwwwwvV......",
    ".wwwvV........",
    ".vVV..........",
};
DRAWING_CHECK(kWing3, kInks);
inline constexpr int kWingRows[] = {-3, -1, 5, 8};  // where the first row of each one is, from the top of the set

// A pink doughnut with sprinkles.
inline constexpr const char *const kDonut[] = {
    "...PPPPP...",
    ".PPpppppPP.",
    ".PpcppyppqP",
    "PpppqqqpppP",
    "Pypq...qrpq",
    "pppq...qppq",
    "bprpqqqppcq",
    "bbppppyppqn",
    ".bbqpqqqbn.",
    "..nbbbbbn..",
    "...nnnnn...",
};
DRAWING_CHECK(kDonut, kInks);

// A slice of toast, its butter melting.
inline constexpr const char *const kToast[] = {
    "..BBB.BBB..",
    ".BbbbBbbbB.",
    "nbbbbbbbbbn",
    "nbbyybbbbbn",
    ".nbyybbbbn.",
    ".nbbbbbbbn.",
    ".nbbbbbbbn.",
    ".nbbbbbbbn.",
    ".nbbbbbbbn.",
    "..nnnnnnn..",
};
DRAWING_CHECK(kToast, kInks);

}  // namespace flying
}  // namespace megazillo
