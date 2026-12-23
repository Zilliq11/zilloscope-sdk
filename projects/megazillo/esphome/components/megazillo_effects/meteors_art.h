#pragma once
// What the meteors effect draws with: outlines, sprites and palettes. All made for it.
#include <cstdint>

#include "../zilloscope_gfx/color.h"

namespace megazillo {
namespace meteors {

using zilloscope::Rgb;

// ---- lines ----

struct Corner {
  uint8_t angle;  // 256 per turn
  float radius;   // of the rock's
};
struct Outline {
  int count;
  Corner corners[11];
};
// Four medium and large rocks, each with a deep notch.
inline constexpr Outline kOutlines[4] = {
    {11, {{0, 0.95f}, {26, 1}, {44, 0.6f}, {66, 1}, {92, 0.9f}, {118, 1}, {140, 0.52f}, {166, 1}, {196, 0.94f}, {222, 1},
          {240, 0.78f}}},
    {10, {{8, 1}, {34, 0.86f}, {58, 1}, {84, 0.98f}, {100, 0.48f}, {124, 1}, {152, 0.9f}, {178, 1}, {204, 0.62f},
          {230, 1}}},
    {11, {{0, 0.7f}, {18, 1}, {48, 0.96f}, {70, 0.8f}, {90, 1}, {122, 1}, {148, 0.84f}, {172, 1}, {190, 0.5f},
          {214, 0.98f}, {238, 1}}},
    {10, {{12, 1}, {40, 1}, {62, 0.54f}, {82, 0.98f}, {112, 0.9f}, {134, 1}, {160, 1}, {184, 0.64f}, {206, 1},
          {236, 0.88f}}},
};
// The small ones: fewer corners, more marked.
inline constexpr Outline kPebbles[4] = {
    {6, {{4, 1.1f}, {52, 0.85f}, {84, 1.15f}, {128, 0.8f}, {168, 1.15f}, {214, 0.95f}}},
    {5, {{20, 1.15f}, {70, 1}, {118, 1.15f}, {160, 0.7f}, {206, 1.1f}}},
    {6, {{0, 0.8f}, {40, 1.15f}, {98, 0.95f}, {140, 1.15f}, {190, 1.05f}, {228, 0.9f}}},
    {5, {{30, 1.1f}, {84, 1.1f}, {134, 0.9f}, {176, 1.2f}, {232, 0.85f}}},
};

struct Point {
  float x, y;
};
inline constexpr Point kShip[4] = {{5.4f, 0}, {-4, 3.5f}, {-2.4f, 0}, {-4, -3.5f}};  // its nose to the right
inline constexpr Point kSaucerBody[6] = {{-6.5f, 0.5f}, {-2.5f, -2}, {2.5f, -2}, {6.5f, 0.5f}, {2.8f, 3}, {-2.8f, 3}};
inline constexpr Point kSaucerDome[4] = {{-2.5f, -2}, {-1.4f, -4.4f}, {1.4f, -4.4f}, {2.5f, -2}};
inline constexpr Point kSaucerBelt[2] = {{-6.5f, 0.5f}, {6.5f, 0.5f}};

// ---- relief ----

inline constexpr int kTones = 7;
// Three kinds of rock, dark to light.
inline constexpr Rgb kRockTones[3][kTones] = {
    {{14, 9, 12}, {40, 26, 26}, {74, 50, 42}, {112, 80, 62}, {152, 116, 88}, {196, 160, 122}, {240, 212, 172}},
    {{8, 11, 20}, {22, 32, 52}, {42, 58, 86}, {68, 90, 122}, {102, 128, 160}, {148, 176, 204}, {206, 228, 246}},
    {{16, 6, 8}, {50, 16, 14}, {94, 32, 20}, {140, 54, 28}, {186, 84, 42}, {224, 128, 72}, {252, 184, 124}},
};
inline constexpr Rgb kFire[6] = {{255, 255, 235}, {255, 232, 120}, {255, 164, 40},
                                 {226, 78, 18},   {120, 34, 16},   {44, 24, 24}};

// The ship, its nose to the right, two cells per pixel. w, s: the hull, lit and in the shade; r: the fins; g, d: the
// engine; c, C: the glass.
inline constexpr int kHullWidth = 22, kHullHeight = 15;
inline constexpr const char *kHull[kHullHeight] = {
    "......ww..............", ".....rwww.............", ".....rrwwww...........", "......rrwwwww.........",
    "..ggggwwwwwwwww.......", "..gddgwwwwccccwwww....", "...ddgwwwcCCCCcwwwwww.", "...ddgwwwcCCCCcwwwwwww",
    "...ddgsssccccccssssss.", "..gddgsssssccccssss...", "..ggggsssssssss.......", "......rrsssss.........",
    ".....rrssss...........", ".....rsss.............", "......ss..............",
};
struct HullColors {
  Rgb w, s, r, g, d, c, glass;
};
inline constexpr HullColors kHullColors[2] = {
    {{232, 236, 246}, {146, 154, 180}, {236, 44, 40}, {96, 100, 118}, {50, 52, 66}, {30, 104, 190}, {110, 214, 255}},
    {{255, 206, 70}, {196, 130, 34}, {50, 90, 220}, {96, 100, 118}, {50, 52, 66}, {20, 120, 90}, {120, 255, 190}},
};

// The saucer: c, C its dome, g, w, s, d its body, l its lamps.
inline constexpr int kSaucerWidth = 11, kSaucerHeight = 7;
inline constexpr const char *kSaucer[kSaucerHeight] = {
    "....ccc....", "...cCCcc...", "..ggggggg..", ".wwwwwwwwww", "lsslsslssls", ".ddddddddd.", "...ddddd...",
};

struct Planet {
  Rgb light, middle, dark, band, ring;
  bool ringed;
};
inline constexpr Planet kPlanets[4] = {
    {{116, 74, 40}, {82, 46, 28}, {40, 20, 18}, {128, 92, 56}, {104, 86, 62}, true},
    {{36, 84, 124}, {22, 54, 94}, {10, 22, 48}, {60, 112, 138}, {}, false},
    {{92, 44, 104}, {62, 28, 80}, {26, 12, 42}, {122, 62, 108}, {82, 62, 104}, true},
    {{52, 92, 58}, {32, 64, 46}, {12, 28, 26}, {84, 116, 62}, {}, false},
};

// ---- texts: 3 x 5 pixels, a W on 5 ----

inline constexpr uint16_t kDigits[10] = {0b111101101101111, 0b010110010010111, 0b111001111100111, 0b111001011001111,
                                         0b101101111001001, 0b111100111001111, 0b111100111101111, 0b111001001010010,
                                         0b111101111101111, 0b111101111001111};
inline constexpr uint16_t kLetterA = 0b010101111101101, kLetterV = 0b101101101101010, kLetterE = 0b111100110100111;
inline constexpr uint16_t kLife = 0b010010111101000;  // a small ship
inline constexpr const char *kLetterW[5] = {"#...#", "#...#", "#.#.#", "#.#.#", ".#.#."};

}  // namespace meteors
}  // namespace megazillo
