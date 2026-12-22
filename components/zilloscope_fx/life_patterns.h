#pragma once
// The famous patterns of the Game of Life, for fx::Life::stamp.
#include "life.h"

namespace zilloscope {
namespace fx {
namespace life_patterns {

// A table of rows as a pattern.
template<int N> constexpr Life::Pattern pattern(const char *const (&rows)[N]) { return {rows, N}; }

inline constexpr const char *kGlider[] = {".#.", "..#", "###"};
inline constexpr const char *kRPentomino[] = {".##", "##.", ".#."};
inline constexpr const char *kLightShip[] = {".#..#", "#....", "#...#", "####."};  // the ships fly to the left
inline constexpr const char *kMiddleShip[] = {"...#..", ".#...#", "#.....", "#....#", "#####."};
inline constexpr const char *kHeavyShip[] = {"...##..", ".#....#", "#......", "#.....#", "######."};
inline constexpr const char *kGun[] = {  // Gosper's: a glider every 30 generations
    "........................#...........", "......................#.#...........",
    "............##......##............##", "...........#...#....##............##",
    "##........#.....#...##..............", "##........#...#.##....#.#...........",
    "..........#.....#.......#...........", "...........#...#....................",
    "............##......................"};
inline constexpr const char *kPulsar[] = {"..###...###..", ".............", "#....#.#....#", "#....#.#....#", "#....#.#....#",
                                   "..###...###..", ".............", "..###...###..", "#....#.#....#", "#....#.#....#",
                                   "#....#.#....#", ".............", "..###...###.."};
inline constexpr const char *kPentadecathlon[] = {"..#....#..", "##.####.##", "..#....#.."};
// The letters of the family's name, a cell per point: 27 x 7.
inline constexpr const char *kZillo[] = {"##### ### #     #      ### ", "    #  #  #     #     #   #", "   #   #  #     #     #   #",
                                  "  #    #  #     #     #   #", " #     #  #     #     #   #", "#      #  #     #     #   #",
                                  "##### ### ##### #####  ### "};

}  // namespace life_patterns
}  // namespace fx
}  // namespace zilloscope
