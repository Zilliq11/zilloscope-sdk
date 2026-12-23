#pragma once
// The levels of the gold runner (gold_runner.cpp), and the games played in them. No code of the game here: 8 rows of 24
// letters a level, one letter per cell.
//   (blank)  nothing: one falls
//   #        a brick: one walks on it, the runner digs holes in it
//   =        stone: nobody digs it; the last row is all stone, the ground
//   H        a ladder
//   -        a bar: one goes along it hand over hand
//   $        gold
//   @        the runner, one a level
//   x        a guard, 4 a level at most
//   S        the way out, one a level, in the first row: a ladder that comes once all the gold is taken; it leads out
//            through the top, so that something under it must lead to it
// To change a level, change its letters; to add one, write its rows, its LEVEL_CHECK and its line in kLevels. The build
// stops, and names the level, when something does not fit.
//
// THEN CHOOSE ITS GAMES AGAIN. The runner plays by himself and does not win every time: kGames, under the levels, lists
// games that he wins, and a level that changes has other games. tools/run_tests.py says so when it is to be done
// (gold_runner: "choose the games again"); then
//     build/native/zs_gold_runner_test choose
// plays thousands of games and writes the lines to put in kGames.
#include <cstddef>
#include <cstdint>

namespace megazillo {
namespace gold_runner {

// The worlds, in the order of kWorlds (gold_runner_art.h); a level belongs to one of them, and each has one at least.
enum World : int { MINE, TEMPLE, ICE, CASTLE };
inline constexpr int kWorldCount = 4;

// ======================= the levels =======================

inline constexpr const char *kMine[] = {
    "   $      S     $    x  ",
    "#H#######H###H#######H##",
    " H  $    H   H   $   H  ",
    " H###H---H   H####---H##",
    " H   H       H    $  H $",
    "##H###H####H######H#####",
    "@ H   H $  H   x  H   $ ",
    "========================",
};
// Bars low between the ladders, a guard at the top.
inline constexpr const char *kTemple[] = {
    " $   S   x  $      $    ",
    "#####H##  ####H###H#####",
    "     H $      H   H  $  ",
    "H#####H####--##H##H####H",
    "H     H  $     H  $  x H",
    "H##H#####H###--H####H##H",
    "H  H  @  H     H  $ H  H",
    "========================",
};
inline constexpr const char *kGlacier[] = {
    "  x   $      S     $    ",
    "H#####---H######H---###H",
    "H   $    H  $   H     $H",
    "##H####--H###H###--##H##",
    "  H      $   H      $H x",
    "H###H####H###H##H####H#H",
    "H $ H    H   H@ H    H H",
    "========================",
};
inline constexpr const char *kCastle[] = {
    "$     S     x   $      $",
    "###H######--#####H######",
    "   H  $          H  $   ",
    "H#####H######H####---##H",
    "H  $  H      H   $     H",
    "####H####H######H####H##",
    " @  H $  H  x   H  $ H  ",
    "========================",
};

// The name of a level, shown when it begins (capitals, digits, blanks), its world, its rows.
struct Level {
  const char *name;
  World world;
  const char *const *rows;
};
inline constexpr Level kLevels[] = {
    {"THE MINE", MINE, kMine},
    {"THE TEMPLE", TEMPLE, kTemple},
    {"THE GLACIER", ICE, kGlacier},
    {"THE CASTLE", CASTLE, kCastle},
};
inline constexpr int kLevelCount = sizeof(kLevels) / sizeof(kLevels[0]);

// ======================= the games =======================

// The games shown, one after the other: the level (counted from 0), the seed that decides it all, the steps until the
// runner is out (30 a second).
struct ChosenGame {
  uint8_t level;
  uint16_t seed, steps;
};
inline constexpr ChosenGame kGames[] = {
    {0, 3412, 725},  // 4 guards caught, 2 of them lost
    {1, 4175, 687},  // 5 guards caught, 2 of them lost
    {2, 6705, 566},  // 3 guards caught, 2 of them lost
    {3, 111, 749},  // 8 guards caught, 4 of them lost
    {0, 3808, 650},  // 6 guards caught, 1 of them lost
    {1, 3346, 646},  // 4 guards caught, 1 of them lost
    {2, 4042, 546},  // 4 guards caught, 2 of them lost
    {3, 587, 751},  // 6 guards caught, 3 of them lost
    {0, 5863, 546},  // 5 guards caught, 1 of them lost
    {1, 3547, 646},  // 2 guards caught, 0 of them lost
    {2, 5859, 562},  // 4 guards caught, 1 of them lost
    {3, 4722, 758},  // 6 guards caught, 3 of them lost
    {0, 7655, 758},  // 5 guards caught, 0 of them lost
    {1, 7076, 673},  // 5 guards caught, 2 of them lost
    {2, 5022, 633},  // 3 guards caught, 1 of them lost
    {3, 6662, 747},  // 5 guards caught, 2 of them lost
};
inline constexpr int kGameCount = sizeof(kGames) / sizeof(kGames[0]);

// ======================= what the build checks =======================

constexpr int kLevelColumns = 24, kLevelRows = 8, kGoldAtMost = 16, kGuardsAtMost = 4;

constexpr int count_letters(const char *const *rows, char letter) {
  int count = 0;
  for (int y = 0; y < kLevelRows; y++)
    for (int x = 0; x < kLevelColumns; x++)
      count += rows[y][x] == letter;
  return count;
}
template<size_t H> constexpr bool level_sized(const char *const (&rows)[H]) {
  if (H != kLevelRows)
    return false;
  for (size_t y = 0; y < H; y++) {
    int length = 0;
    while (rows[y][length])
      length++;
    if (length != kLevelColumns)
      return false;
  }
  return true;
}
constexpr bool level_known(const char *const *rows) {
  int known = 0;
  for (const char *letter = " #=H-$@xS"; *letter; letter++)
    known += count_letters(rows, *letter);
  return known == kLevelRows * kLevelColumns;
}
constexpr bool level_grounded(const char *const *rows) {
  for (int x = 0; x < kLevelColumns; x++)
    if (rows[kLevelRows - 1][x] != '=')
      return false;
  return true;
}
constexpr bool level_open(const char *const *rows) {  // the way out, in the first row
  int count = 0;
  for (int x = 0; x < kLevelColumns; x++)
    count += rows[0][x] == 'S';
  return count == 1 && count_letters(rows, 'S') == 1;
}

#define LEVEL_CHECK(rows) \
  static_assert(level_sized(rows), #rows ": 8 rows of 24 letters"); \
  static_assert(level_known(rows), #rows ": a letter that is not in the list at the top of this file"); \
  static_assert(count_letters(rows, '@') == 1, #rows ": one runner, '@'"); \
  static_assert(level_open(rows), #rows ": one way out, 'S', in the first row"); \
  static_assert(count_letters(rows, '$') >= 1 && count_letters(rows, '$') <= kGoldAtMost, \
                #rows ": 1 to 16 gold, '$'"); \
  static_assert(count_letters(rows, 'x') <= kGuardsAtMost, #rows ": 4 guards at most, 'x'"); \
  static_assert(level_grounded(rows), #rows ": the last row is all stone, '='")

LEVEL_CHECK(kMine);
LEVEL_CHECK(kTemple);
LEVEL_CHECK(kGlacier);
LEVEL_CHECK(kCastle);

constexpr bool worlds_served() {
  for (int world = 0; world < kWorldCount; world++) {
    int count = 0;
    for (const Level &level : kLevels)
      count += level.world == world;
    if (!count)
      return false;
  }
  return true;
}
static_assert(worlds_served(), "kLevels: a level at least in each world");
constexpr bool games_placed() {
  for (const ChosenGame &game : kGames)
    if (game.level >= kLevelCount)
      return false;
  return true;
}
static_assert(games_placed(), "kGames: a level that does not exist");

}  // namespace gold_runner
}  // namespace megazillo
