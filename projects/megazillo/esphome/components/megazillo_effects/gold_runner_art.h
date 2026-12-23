#pragma once
// The drawings of the gold runner (gold_runner.cpp) and its colours. No code of the game here: rows of letters, one
// letter per pixel, '.' transparent. To change a drawing, change its letters; to change a colour, change it in the
// tables below. A figure is drawn twice: 8 rows for the whole level, 16 for the close view, the height of a cell, and
// as wide as a cell at most; it looks to the right, the code turns it. The runner and the guards share the drawings,
// each with his own colours. The build stops, and names the drawing, when something does not fit. The bricks, the
// ladders, the bars and the walls behind are drawn by the code, in the colours of kWorlds. The levels:
// gold_runner_levels.h. All drawn for this display.
#include "drawing.h"

namespace megazillo {
namespace gold_runner {

using zilloscope::Rgb;

// ======================= the colours =======================

// The runner.
inline constexpr Ink kRunnerInks[] = {
    // hair
    {'h', {126, 66, 30}},
    // skin, its shadow
    {'s', {255, 208, 164}},
    {'S', {214, 150, 112}},
    // the shirt, its shadow
    {'w', {250, 250, 255}},
    {'W', {170, 190, 226}},
    // the trousers, their shadow
    {'b', {52, 120, 246}},
    {'B', {30, 70, 170}},
    // the eye, the shoes
    {'k', {24, 20, 34}},
    // the tool, and the sparks it makes
    {'y', {255, 220, 90}},
};
// The guards: the same letters.
inline constexpr Ink kGuardInks[] = {
    // the helmet
    {'h', {186, 196, 214}},
    // skin
    {'s', {240, 176, 136}},
    {'S', {190, 120, 96}},
    // the coat; the light one is also the ring around a guard who comes back
    {'w', {236, 56, 58}},
    {'W', {160, 26, 46}},
    // the trousers
    {'b', {96, 50, 130}},
    {'B', {60, 28, 90}},
    // the eye, the shoes
    {'k', {24, 16, 30}},
    // not used: a guard does not dig
    {'y', {255, 220, 90}},
};
// The gold: a glint, its light side, its dark side, the shadow. The light one also writes the last words of a game.
inline constexpr Ink kGoldInks[] = {
    {'w', {255, 252, 196}},
    {'y', {255, 206, 50}},
    {'o', {206, 128, 20}},
    {'k', {110, 60, 10}},
};
// What is written, what shines.
inline constexpr Rgb kWhiteHot(255, 255, 236);

// The worlds, in the order of World (gold_runner_levels.h).
struct WorldColors {
  Rgb sky[2];     // the wall behind, at the top of the level and at its foot
  Rgb brick[3];   // light, body, dark
  Rgb gap;        // between two bricks, or two stones
  Rgb stone[3];   // light, body, dark
  Rgb ladder[2];  // its left side, its right side
  Rgb bar;
  Rgb top;   // the edge of a floor, one walks on it; also the frame of the words
  Rgb lamp;  // and its light
  Rgb back[4];  // what is painted on the wall behind, see each world
};
inline constexpr WorldColors kWorlds[] = {
    // The mine; behind: lumps of rock, timber props, their light side, (not used)
    {{{14, 10, 20}, {36, 22, 26}},
     {{214, 128, 74}, {164, 84, 48}, {104, 50, 36}},
     {44, 22, 26},
     {{112, 104, 116}, {78, 72, 86}, {48, 44, 58}},
     {{236, 196, 120}, {160, 110, 60}},
     {206, 210, 220},
     {236, 160, 96},
     {255, 180, 80},
     {{70, 46, 44}, {70, 46, 36}, {110, 74, 50}, {0, 0, 0}}},
    // The temple; behind: columns, their flutes, vines, their leaves
    {{{6, 26, 30}, {14, 48, 42}},
     {{238, 204, 124}, {196, 152, 84}, {130, 94, 58}},
     {66, 46, 36},
     {{126, 140, 112}, {88, 104, 82}, {52, 66, 56}},
     {{170, 220, 110}, {84, 140, 60}},
     {150, 206, 96},
     {120, 206, 90},
     {255, 214, 120},
     {{30, 74, 64}, {16, 48, 44}, {46, 130, 62}, {70, 170, 76}}},
    // The glacier; behind: stars, the ridge of the snow, the snow, (not used)
    {{{6, 10, 40}, {22, 50, 96}},
     {{204, 240, 255}, {128, 192, 240}, {70, 122, 196}},
     {38, 66, 130},
     {{120, 150, 200}, {80, 106, 164}, {46, 64, 116}},
     {{255, 226, 170}, {180, 130, 90}},
     {230, 246, 255},
     {255, 255, 255},
     {150, 230, 255},
     {{200, 230, 255}, {150, 196, 236}, {52, 92, 158}, {0, 0, 0}}},
    // The castle; behind: the joints of the wall, some of its stones, the windows, their bar
    {{{16, 10, 30}, {40, 24, 56}},
     {{172, 170, 196}, {122, 120, 150}, {74, 70, 104}},
     {38, 34, 60},
     {{132, 96, 110}, {94, 66, 84}, {56, 38, 58}},
     {{222, 176, 116}, {140, 94, 60}},
     {214, 186, 110},
     {204, 204, 226},
     {255, 150, 60},
     {{10, 6, 22}, {84, 60, 104}, {96, 120, 190}, {20, 14, 36}}},
};

// The style retro: the bricks; the gold, the guards and the ground; the runner, the ladders and what is written.
inline constexpr Rgb kRetroBrick(24, 132, 255), kRetroOrange(255, 118, 24), kRetroWhite(240, 240, 240);

// ======================= the figures, 8 rows =======================

// He runs in four steps: one leg far in front,
inline constexpr const char *kSmallStride[] = {
    "..hhh...",
    "..hsk...",
    "...ss...",
    ".swww...",
    "..wwws..",
    "..bbb...",
    ".bb.bb..",
    ".k...k..",
};
// the legs together, an arm in front,
inline constexpr const char *kSmallPass[] = {
    "..hhh...",
    "..hsk...",
    "...ss...",
    "..www...",
    "..wsw...",
    "..bbb...",
    "...bb...",
    "...kk...",
};
// the other leg in front,
inline constexpr const char *kSmallStrideBack[] = {
    "..hhh...",
    "..hsk...",
    "...ss...",
    "..wwws..",
    ".swww...",
    "..bbb...",
    "..b.bb..",
    ".k...k..",
};
// the legs together again. The second one is his picture at rest too.
inline constexpr const char *kSmallPassBack[] = {
    "..hhh...",
    "..hsk...",
    "...ss...",
    "..www...",
    "..wws...",
    "..bbb...",
    "..bb....",
    "..kk....",
};
// On a ladder, from behind: the right arm up, then the left one.
inline constexpr const char *kSmallClimbRight[] = {
    "..hhh.s.",
    "..hhh.w.",
    "..hhhww.",
    ".wwwww..",
    ".wwww...",
    "s.bbb...",
    "..b.bb..",
    "..k..k..",
};
inline constexpr const char *kSmallClimbLeft[] = {
    ".s.hhh..",
    ".w.hhh..",
    ".wwhhh..",
    "..wwwww.",
    "...wwww.",
    "...bbb.s",
    "..bb.b..",
    "..k..k..",
};
// Hanging from a bar: the hands apart, then together.
inline constexpr const char *kSmallHangWide[] = {
    ".s....s.",
    ".w.hh.w.",
    ".wwhsww.",
    "..wwww..",
    "...ww...",
    "..bbb...",
    "..b.bb..",
    "..k..k..",
};
inline constexpr const char *kSmallHangClose[] = {
    "...ss...",
    "..whhw..",
    "..whsw..",
    "..wwww..",
    "...ww...",
    "...bbb..",
    "...bb.b.",
    "...k..k.",
};
// In a fall, or in a hole: the arms up.
inline constexpr const char *kSmallFall[] = {
    "s.....s.",
    "w.hhh.w.",
    ".whskw..",
    "..www...",
    "..www...",
    "..bbb...",
    ".bb.bb..",
    ".k...k..",
};
// Digging, the tool in front of him.
inline constexpr const char *kSmallDig[] = {
    "........",
    "..hhh...",
    "..hsk...",
    "...ss...",
    ".wwwwsyy",
    "..www..y",
    ".bbbb...",
    ".k..k...",
};

// ======================= the figures, 16 rows =======================

// He runs: one leg far in front,
inline constexpr const char *kLargeStride[] = {
    "....hhhhh.....",
    "...hhhhhhh....",
    "...hhhssss....",
    "...hhsskss....",
    "....hsssss....",
    ".....sssS.....",
    "..ssWwwww.....",
    "..sWwwwwwws...",
    "...Wwwwwwsss..",
    "....Wwww..s...",
    "....bbbbb.....",
    "...Bbbbbbb....",
    "..Bbb..bbbb...",
    ".Bbb.....bbb..",
    "kkk.......kkk.",
    "kk.........kk.",
};
// the legs together, an arm in front (at rest too),
inline constexpr const char *kLargePass[] = {
    "....hhhhh.....",
    "...hhhhhhh....",
    "...hhhssss....",
    "...hhsskss....",
    "....hsssss....",
    ".....sssS.....",
    "....Wwwww.....",
    "...Wwwwwww....",
    "...Wwsswww....",
    "....Wwssw.....",
    "....bbbbb.....",
    "....Bbbbb.....",
    "....Bbbbbb....",
    "....Bbb.bb....",
    "....kkk.kk....",
    "....kkkkk.....",
};
// the other leg in front,
inline constexpr const char *kLargeStrideBack[] = {
    "....hhhhh.....",
    "...hhhhhhh....",
    "...hhhssss....",
    "...hhsskss....",
    "....hsssss....",
    ".....sssS.....",
    "....Wwwwwss...",
    "...Wwwwwwwss..",
    ".ssWwwwww.....",
    "..ssWwww......",
    "....bbbbb.....",
    "...Bbbbbbb....",
    "...Bbb.bbbb...",
    "..Bbb....bbb..",
    ".kkk......kkk.",
    ".kk........kk.",
};
// the legs together again.
inline constexpr const char *kLargePassBack[] = {
    "....hhhhh.....",
    "...hhhhhhh....",
    "...hhhssss....",
    "...hhsskss....",
    "....hsssss....",
    ".....sssS.....",
    "....Wwwww.....",
    "...Wwwwwww....",
    "...Wwwwssw....",
    "....Wwwss.....",
    "....bbbbb.....",
    "....Bbbbb.....",
    "...Bbbbbb.....",
    "...Bbb.bb.....",
    "...kkk.kk.....",
    "....kkkkk.....",
};
// On a ladder, from behind.
inline constexpr const char *kLargeClimbRight[] = {
    "....hhhhh..ss.",
    "...hhhhhhh.ss.",
    "...hhhhhhh.ww.",
    "...hhhhhhh.ww.",
    "....hhhhh.Ww..",
    ".....sss.Www..",
    "..WwwwwwwWw...",
    ".WwwwwwwwW....",
    ".WwWwwwwW.....",
    ".ss.Wwwww.....",
    ".ss.bbbbb.....",
    "....Bbbbbb....",
    "...Bbb.bbb....",
    "...Bbb..bb....",
    "...kkk..bb....",
    "........kkk...",
};
inline constexpr const char *kLargeClimbLeft[] = {
    ".ss..hhhhh....",
    ".ss.hhhhhhh...",
    ".ww.hhhhhhh...",
    ".ww.hhhhhhh...",
    "..wW.hhhhh....",
    "..wwW.sss.....",
    "...wWwwwwwwW..",
    "....WwwwwwwwW.",
    ".....WwwwwWwW.",
    ".....wwwwW.ss.",
    ".....bbbbb.ss.",
    "....bbbbbB....",
    "....bbb.bbB...",
    "....bb..bbB...",
    "....bb..kkk...",
    "...kkk........",
};
// Hanging from a bar, its two first rows.
inline constexpr const char *kLargeHangWide[] = {
    "..ss......ss..",
    "..ss......ss..",
    "..ww.hhhh.ww..",
    "..wwhhhsssww..",
    "..Wwhhsskww...",
    "...Whhsssw....",
    "...Wwwwwww....",
    "....Wwwww.....",
    "....Wwwww.....",
    "....bbbbb.....",
    "...Bbbbbbb....",
    "...Bbb.bbb....",
    "..Bbb...bbb...",
    "..kkk....kk...",
    "..............",
    "..............",
};
inline constexpr const char *kLargeHangClose[] = {
    ".....ss.ss....",
    ".....ss.ss....",
    "....wwhhhww...",
    "....whhhssw...",
    "....whhssk....",
    ".....hhsss....",
    "....Wwwwww....",
    "....Wwwww.....",
    "....Wwwww.....",
    "....bbbbb.....",
    "....Bbbbb.....",
    "....Bbbbbb....",
    ".....Bb.bb....",
    ".....kk.kkk...",
    "..............",
    "..............",
};
// In a fall, or in a hole.
inline constexpr const char *kLargeFall[] = {
    ".ss.......ss..",
    ".ww.hhhhh.ww..",
    "..wwhhhsssw...",
    "..Wwhhsskw....",
    "...Whhsssw....",
    "...Wwssww.....",
    "...Wwwwwww....",
    "....Wwwww.....",
    "....Wwwww.....",
    "....bbbbb.....",
    "...Bbbbbbb....",
    "..Bbb...bbb...",
    "..Bb.....bb...",
    "..kk.....kk...",
    "..............",
    "..............",
};
// Digging.
inline constexpr const char *kLargeDig[] = {
    "..............",
    "....hhhhh.....",
    "...hhhhhhh....",
    "...hhhssss....",
    "...hhsskss....",
    "....hsssss....",
    "...WwwssS.....",
    "..Wwwwwwwssyy.",
    "..Wwwwwwwssyyy",
    "..Wwwwww....yy",
    "...bbbbbb....y",
    "..Bbbbbbbb....",
    "..Bbb..bbb....",
    "..Bbb..bbb....",
    "..kkkk.kkkk...",
    "..kkkk.kkkk...",
};

// ======================= the gold =======================

// Ingots in a pile: 8 x 8, then 16 x 16.
inline constexpr const char *kSmallGold[] = {
    "........",
    "........",
    "...wyo..",
    "..wyyyo.",
    "..yyyyo.",
    ".wyowyo.",
    "wyyowyyo",
    "yyyoyyyo",
};
inline constexpr const char *kLargeGold[] = {
    "................",
    "................",
    "................",
    "......wwwww.....",
    ".....wyyyyyo....",
    "....wyyyyyyoo...",
    "....yyyyyyyoo...",
    "....yyyyyyyok...",
    "....ooooooook...",
    "..wwwww.wwwww...",
    ".wyyyyyowyyyyyo.",
    "wyyyyyyoyyyyyyoo",
    "yyyyyyyoyyyyyyoo",
    "yyyyyyyoyyyyyyok",
    "ooooooookooooook",
    "................",
};
// The pile of the counter, then the signs that the letters of pen.h do not have, 3 x 5.
inline constexpr const char *kCounterGold[] = {
    "...yy...",
    "..wyyo..",
    "..yyyo..",
    ".wywyyo.",
    "wyyowyyo",
    "yyyoyyyo",
};
inline constexpr const char *kSlash[] = {
    "..w",
    "..w",
    ".w.",
    "w..",
    "w..",
};
inline constexpr const char *kPlus[] = {
    "...",
    ".w.",
    "www",
    ".w.",
    "...",
};

// ======================= what the build checks =======================

// A figure is as high as a cell, and not wider; a pile of gold fills it.
template<size_t H> constexpr bool fits_cell(const char *const (&rows)[H], int cell) {
  return int(H) == cell && row_length(rows[0]) <= cell;
}
#define FIGURE_CHECK(rows, cell) \
  DRAWING_CHECK(rows, kRunnerInks); \
  DRAWING_CHECK(rows, kGuardInks); \
  static_assert(fits_cell(rows, cell), #rows ": as many rows as a cell has, and not wider")

FIGURE_CHECK(kSmallStride, 8);
FIGURE_CHECK(kSmallPass, 8);
FIGURE_CHECK(kSmallStrideBack, 8);
FIGURE_CHECK(kSmallPassBack, 8);
FIGURE_CHECK(kSmallClimbRight, 8);
FIGURE_CHECK(kSmallClimbLeft, 8);
FIGURE_CHECK(kSmallHangWide, 8);
FIGURE_CHECK(kSmallHangClose, 8);
FIGURE_CHECK(kSmallFall, 8);
FIGURE_CHECK(kSmallDig, 8);
FIGURE_CHECK(kLargeStride, 16);
FIGURE_CHECK(kLargePass, 16);
FIGURE_CHECK(kLargeStrideBack, 16);
FIGURE_CHECK(kLargePassBack, 16);
FIGURE_CHECK(kLargeClimbRight, 16);
FIGURE_CHECK(kLargeClimbLeft, 16);
FIGURE_CHECK(kLargeHangWide, 16);
FIGURE_CHECK(kLargeHangClose, 16);
FIGURE_CHECK(kLargeFall, 16);
FIGURE_CHECK(kLargeDig, 16);
DRAWING_CHECK(kSmallGold, kGoldInks);
DRAWING_CHECK(kLargeGold, kGoldInks);
DRAWING_CHECK(kCounterGold, kGoldInks);
DRAWING_CHECK(kSlash, kGoldInks);
DRAWING_CHECK(kPlus, kGoldInks);
static_assert(fits_cell(kSmallGold, 8) && fits_cell(kLargeGold, 16), "a pile of gold in its cell");
static_assert(row_length(kCounterGold[0]) <= 8, "the pile of the counter: 8 letters wide at most");

}  // namespace gold_runner
}  // namespace megazillo
