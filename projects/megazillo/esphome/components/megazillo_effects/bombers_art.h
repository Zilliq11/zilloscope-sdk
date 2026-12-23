#pragma once
// The drawings of the bombers effect (bombers.cpp) and its colours. No code of the game here: rows of letters, one letter
// per pixel, '.' transparent. To change a drawing, change its letters; to change a colour, change it in kInks, in the
// players' suits or in an arena's own colours below them. A player, a bomb or a heart may take another size (every row
// of a drawing has the same length); the tiles stay 8 x 8, the size of a cell of the maze. The build stops, and names
// the drawing, when something does not fit. All drawn for this display.
#include "drawing.h"

namespace megazillo {
namespace bombers {

using zilloscope::Rgb;

// ======================= the colours =======================

inline constexpr Ink kInks[] = {
    // outline, shoes
    {'x', {14, 12, 22}},
    {'k', {24, 20, 34}},
    // skin, its shadow
    {'s', {255, 214, 176}},
    {'S', {226, 160, 124}},
    // white: gloves, a glint
    {'w', {250, 250, 250}},
    // steel: the fuse
    {'g', {150, 156, 176}},
    // the bobble on the helmet
    {'a', {255, 120, 170}},
    // yellow: a buckle, a spark
    {'y', {255, 220, 80}},
    // orange, red
    {'o', {255, 150, 40}},
    {'r', {230, 60, 50}},
    // blue: a belt, what the crates hide
    {'b', {70, 130, 240}},
    {'B', {34, 60, 150}},
    // the bomb, its light side
    {'n', {40, 42, 60}},
    {'N', {92, 98, 130}},
    // the heart that a player loses
    {'h', {255, 70, 90}},
    // the player's own colour, light and dark: each takes his from kSuits
    {'C', {245, 245, 250}},
    {'c', {150, 160, 196}},
};

// The four players: white, red, blue, green. The light colour also writes the winner's name.
inline constexpr Ink kSuits[4][2] = {
    {{'C', {245, 245, 250}}, {'c', {150, 160, 196}}},
    {{'C', {240, 70, 70}}, {'c', {150, 26, 44}}},
    {{'C', {70, 150, 255}}, {'c', {26, 66, 170}}},
    {{'C', {80, 220, 110}}, {'c', {20, 130, 70}}},
};

// The arenas, in turn: garden, ice, factory, beach. The letters of the tiles:
//   f F      the floor, one cell out of two; + - its grit, lighter and darker
//   1 2 3    a wall: light, body, dark
//   4 5 6 7  a crate: light, body, dark, joints
//   e        the border around the maze
inline constexpr Ink kArenas[4][12] = {
    // garden
    {{'f', {60, 132, 62}}, {'F', {52, 118, 56}}, {'+', {71, 156, 73}}, {'-', {49, 108, 51}},
     {'1', {214, 218, 226}}, {'2', {150, 156, 172}}, {'3', {86, 90, 110}},
     {'4', {226, 160, 98}}, {'5', {180, 110, 62}}, {'6', {118, 66, 40}}, {'7', {84, 44, 30}},
     {'e', {96, 104, 122}}},
    // ice
    {{'f', {128, 176, 214}}, {'F', {112, 160, 204}}, {'+', {151, 208, 253}}, {'-', {105, 144, 175}},
     {'1', {240, 252, 255}}, {'2', {150, 206, 240}}, {'3', {70, 122, 180}},
     {'4', {255, 255, 255}}, {'5', {214, 230, 244}}, {'6', {150, 176, 210}}, {'7', {112, 140, 184}},
     {'e', {60, 96, 150}}},
    // factory
    {{'f', {58, 52, 66}}, {'F', {50, 44, 58}}, {'+', {68, 61, 78}}, {'-', {48, 43, 54}},
     {'1', {250, 206, 90}}, {'2', {196, 138, 40}}, {'3', {110, 68, 24}},
     {'4', {170, 90, 74}}, {'5', {124, 58, 54}}, {'6', {80, 34, 40}}, {'7', {46, 20, 28}},
     {'e', {90, 70, 60}}},
    // beach
    {{'f', {232, 204, 146}}, {'F', {222, 192, 132}}, {'+', {255, 241, 172}}, {'-', {190, 167, 120}},
     {'1', {250, 176, 150}}, {'2', {220, 110, 100}}, {'3', {140, 54, 70}},
     {'4', {120, 214, 160}}, {'5', {56, 164, 120}}, {'6', {24, 104, 88}}, {'7', {14, 70, 66}},
     {'e', {70, 160, 190}}},
};

// The flames, from their heart outwards.
inline constexpr Rgb kFlames[5] = {{255, 255, 240}, {255, 240, 150}, {255, 180, 50}, {240, 90, 20}, {150, 30, 20}};
// The light at the end of a fuse, and the red a bomb takes when it is about to blow.
inline constexpr Rgb kFuse(255, 210, 90), kHot(255, 90, 60);
// The confetti around the winner.
inline constexpr Rgb kConfetti[8] = {{245, 245, 250}, {240, 70, 70},   {70, 150, 255}, {80, 220, 110},
                                     {255, 206, 60},  {220, 110, 255}, {90, 230, 230}, {255, 150, 70}};

// The style dark: the light of a player's lamp is his colour, this much of it white (256 for all of it); then the light
// of the fuses, of the flames, of what the crates hid, and the daylight before and after the dark (255 for the plain
// colours).
inline constexpr int kLampWhite = 115;
inline constexpr Rgb kFuseLight(255, 158, 64), kFlameLight(255, 168, 87), kItemLight(128, 179, 255),
    kDaylight(204, 217, 255);

// ======================= the players =======================

// A player seen from the front: standing, then his two steps. His feet stand in his cell, his head goes above it.
inline constexpr const char *kFrontStill[] = {
    "....a....",
    "....x....",
    "..CCCCC..",
    ".CCCCCCc.",
    ".CsssssC.",
    ".CsksksC.",
    ".CsssSsc.",
    "..ccccc..",
    ".wCCCCCw.",
    "..CbybC..",
    "..cc.cc..",
    "..kk.kk..",
};
inline constexpr const char *kFrontLeft[] = {
    "....a....",
    "....x....",
    "..CCCCC..",
    ".CCCCCCc.",
    ".CsssssC.",
    ".CsksksC.",
    ".CsssSsc.",
    ".wccccc..",
    "..CCCCCw.",
    "..CbybC..",
    "..cc.kk..",
    "..kk.....",
};
inline constexpr const char *kFrontRight[] = {
    "....a....",
    "....x....",
    "..CCCCC..",
    ".CCCCCCc.",
    ".CsssssC.",
    ".CsksksC.",
    ".CsssSsc.",
    "..cccccw.",
    ".wCCCCC..",
    "..CbybC..",
    "..kk.cc..",
    ".....kk..",
};
// From behind.
inline constexpr const char *kBackStill[] = {
    "....a....",
    "....x....",
    "..CCCCC..",
    ".CCCCCCc.",
    ".CCCCCCc.",
    ".CCCCCcc.",
    ".CCCCccc.",
    "..ccccc..",
    ".wCCCCCw.",
    "..CbbbC..",
    "..cc.cc..",
    "..kk.kk..",
};
inline constexpr const char *kBackLeft[] = {
    "....a....",
    "....x....",
    "..CCCCC..",
    ".CCCCCCc.",
    ".CCCCCCc.",
    ".CCCCCcc.",
    ".CCCCccc.",
    ".wccccc..",
    "..CCCCCw.",
    "..CbbbC..",
    "..cc.kk..",
    "..kk.....",
};
inline constexpr const char *kBackRight[] = {
    "....a....",
    "....x....",
    "..CCCCC..",
    ".CCCCCCc.",
    ".CCCCCCc.",
    ".CCCCCcc.",
    ".CCCCccc.",
    "..cccccw.",
    ".wCCCCC..",
    "..CbbbC..",
    "..kk.cc..",
    ".....kk..",
};
// From the side, looking to the right; the code turns it over for the left.
inline constexpr const char *kSideStill[] = {
    "...a.....",
    "...x.....",
    "..CCCCC..",
    ".CCCCCCC.",
    ".CCCCsss.",
    ".CCCsskk.",
    ".cCCssss.",
    "..ccccc..",
    "..CCCCC..",
    "..CwCbb..",
    "...cc....",
    "...kkk...",
};
inline constexpr const char *kSideWide[] = {
    "..a......",
    "...x.....",
    "..CCCCC..",
    ".CCCCCCC.",
    ".CCCCsss.",
    ".CCCsskk.",
    ".cCCssss.",
    "..ccccc..",
    "..CCCCw..",
    "..CCCbb..",
    "..cc.cc..",
    ".kk...kk.",
};
inline constexpr const char *kSideClose[] = {
    "..a......",
    "...x.....",
    "..CCCCC..",
    ".CCCCCCC.",
    ".CCCCsss.",
    ".CCCsskk.",
    ".cCCssss.",
    "..ccccc..",
    ".wCCCCC..",
    "..CCCbb..",
    "...ccc...",
    "...kkc...",
};
// The winner, arms up; also drawn three times larger at the end of a round.
inline constexpr const char *kCheer[] = {
    "....a....",
    "....x....",
    "..CCCCC..",
    ".CCCCCCc.",
    ".CsssssC.",
    ".CskskkC.",
    ".CssrSsc.",
    "w.ccccc.w",
    ".CCCCCCC.",
    "..CbybC..",
    "..cc.cc..",
    "..kk.kk..",
};
// The heart that leaves a player who is hit.
inline constexpr const char *kHeart[] = {
    "hh.hh",
    "hhhhh",
    ".hhh.",
    "..h..",
};

// The three pictures of a walk: standing, a step, the other.
inline constexpr Drawing kFront[3] = {drawing(kFrontStill), drawing(kFrontLeft), drawing(kFrontRight)};
inline constexpr Drawing kBack[3] = {drawing(kBackStill), drawing(kBackLeft), drawing(kBackRight)};
inline constexpr Drawing kSide[3] = {drawing(kSideStill), drawing(kSideWide), drawing(kSideClose)};

// ======================= the bomb =======================

// At rest, then swollen. The code adds the light of the spark, at the end of the fuse: this column of the first row.
inline constexpr int kFuseColumn = 4;
inline constexpr const char *kBombSmall[] = {
    "....o...",
    "...g....",
    "..nnnn..",
    ".nNwnnn.",
    ".nNNnnn.",
    ".nnnnnn.",
    "..nnnn..",
    "........",
};
inline constexpr const char *kBombLarge[] = {
    "....o...",
    "...gg...",
    ".nnnnnn.",
    "nNwwnnnn",
    "nNNnnnnn",
    "nnnnnnnn",
    "nnnnnnnn",
    ".nnnnnn.",
};

// ======================= the tiles, 8 x 8 =======================

// A wall: the pillars of the maze, and the blocks that fall at the end.
inline constexpr const char *kWall[] = {
    "11111111",
    "12222223",
    "12111223",
    "12111223",
    "12222223",
    "12222223",
    "33333333",
    "33333333",
};
// A crate, that the flames break.
inline constexpr const char *kCrate[] = {
    "44444446",
    "55575556",
    "55575556",
    "77777776",
    "44444476",
    "55555576",
    "55555576",
    "77777777",
};
// The floor, bare or with some grit.
inline constexpr const char *kFloorBare[] = {
    "ffffffff",
    "ffffffff",
    "ffffffff",
    "ffffffff",
    "ffffffff",
    "ffffffff",
    "ffffffff",
    "ffffffff",
};
inline constexpr const char *kFloorGrit[] = {
    "ffffffff",
    "ffffffff",
    "ffffffff",
    "fffff-ff",
    "ffffffff",
    "ff+fffff",
    "ffffffff",
    "ffffffff",
};
// What the crates hide: a longer flame, one more bomb, quicker boots.
inline constexpr const char *kFlameItem[] = {
    "BBBBBBBB",
    "BbbbobbB",
    "BbbrobbB",
    "BbroyobB",
    "BboyyobB",
    "BbryyrbB",
    "BbbrrbbB",
    "BBBBBBBB",
};
inline constexpr const char *kBombItem[] = {
    "BBBBBBBB",
    "BbbbboyB",
    "BbbbgbbB",
    "BbnnnbbB",
    "BnNnnnbB",
    "BnnnnnbB",
    "BbnnnbbB",
    "BBBBBBBB",
};
inline constexpr const char *kBootsItem[] = {
    "BBBBBBBB",
    "BbrrbbbB",
    "BbrrbbbB",
    "BbrrbbbB",
    "BbrrrrbB",
    "BbrrrrrB",
    "BbwwwwwB",
    "BBBBBBBB",
};

// ======================= what the build checks =======================

DRAWING_CHECK(kFrontStill, kInks);
DRAWING_CHECK(kFrontLeft, kInks);
DRAWING_CHECK(kFrontRight, kInks);
DRAWING_CHECK(kBackStill, kInks);
DRAWING_CHECK(kBackLeft, kInks);
DRAWING_CHECK(kBackRight, kInks);
DRAWING_CHECK(kSideStill, kInks);
DRAWING_CHECK(kSideWide, kInks);
DRAWING_CHECK(kSideClose, kInks);
DRAWING_CHECK(kCheer, kInks);
DRAWING_CHECK(kHeart, kInks);
DRAWING_CHECK(kBombSmall, kInks);
DRAWING_CHECK(kBombLarge, kInks);
DRAWING_CHECK(kWall, kArenas[0]);
DRAWING_CHECK(kCrate, kArenas[0]);
DRAWING_CHECK(kFloorBare, kArenas[0]);
DRAWING_CHECK(kFloorGrit, kArenas[0]);
DRAWING_CHECK(kFlameItem, kInks);
DRAWING_CHECK(kBombItem, kInks);
DRAWING_CHECK(kBootsItem, kInks);

// A tile fills its cell: 8 x 8, nothing transparent.
template<size_t H> constexpr bool is_tile(const char *const (&rows)[H]) {
  for (size_t y = 0; y < H; y++)
    for (const char *key = rows[y]; *key; key++)
      if (*key == '.')
        return false;
  return H == 8 && row_length(rows[0]) == 8;
}
static_assert(is_tile(kWall) && is_tile(kCrate) && is_tile(kFloorBare) && is_tile(kFloorGrit) && is_tile(kFlameItem) &&
                  is_tile(kBombItem) && is_tile(kBootsItem),
              "a tile is 8 x 8, without a '.'");

}  // namespace bombers
}  // namespace megazillo
