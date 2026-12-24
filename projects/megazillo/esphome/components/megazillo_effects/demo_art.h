#pragma once
// What the demo effect (demo.h) shows, apart from its code, to be changed by hand: its letters, its words, its colours.
// To change a letter, change its rows, X for its ink; to add a sign, add its seven rows: the scroller and the option
// `text` then know it. The build stops at a letter that is not 7 x 7 or that has another mark in it.
#include <cstdint>

#include "../zilloscope_gfx/color.h"

namespace megazillo {
namespace demo {

using zilloscope::Rgb;

// ======================= letters =======================

// 7 x 7, thick, smoothed when they are drawn larger. * is a star, < a heart, @ a face.
struct Letter {
  char sign;
  const char *rows[7];
};
inline constexpr Letter kLetters[] = {
    {'0',
     {".XXXXX.",
      "XX..XXX",
      "XX.X.XX",
      "XX.X.XX",
      "XX.X.XX",
      "XXX..XX",
      ".XXXXX."}},
    {'1',
     {"..XXX..",
      ".XXXX..",
      "..XXX..",
      "..XXX..",
      "..XXX..",
      "..XXX..",
      ".XXXXX."}},
    {'2',
     {".XXXXX.",
      "XX...XX",
      ".....XX",
      "..XXXX.",
      ".XX....",
      "XX.....",
      "XXXXXXX"}},
    {'3',
     {"XXXXXX.",
      ".....XX",
      ".....XX",
      "..XXXX.",
      ".....XX",
      ".....XX",
      "XXXXXX."}},
    {'4',
     {"...XXX.",
      "..XXXX.",
      ".XX.XX.",
      "XX..XX.",
      "XXXXXXX",
      "....XX.",
      "....XX."}},
    {'5',
     {"XXXXXXX",
      "XX.....",
      "XXXXXX.",
      ".....XX",
      ".....XX",
      "XX...XX",
      ".XXXXX."}},
    {'6',
     {".XXXXX.",
      "XX.....",
      "XXXXXX.",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      ".XXXXX."}},
    {'7',
     {"XXXXXXX",
      ".....XX",
      "....XX.",
      "...XX..",
      "..XX...",
      "..XX...",
      "..XX..."}},
    {'8',
     {".XXXXX.",
      "XX...XX",
      "XX...XX",
      ".XXXXX.",
      "XX...XX",
      "XX...XX",
      ".XXXXX."}},
    {'9',
     {".XXXXX.",
      "XX...XX",
      "XX...XX",
      ".XXXXXX",
      ".....XX",
      ".....XX",
      ".XXXXX."}},
    {'A',
     {".XXXXX.",
      "XX...XX",
      "XX...XX",
      "XXXXXXX",
      "XX...XX",
      "XX...XX",
      "XX...XX"}},
    {'B',
     {"XXXXXX.",
      "XX...XX",
      "XX...XX",
      "XXXXXX.",
      "XX...XX",
      "XX...XX",
      "XXXXXX."}},
    {'C',
     {".XXXXX.",
      "XX...XX",
      "XX.....",
      "XX.....",
      "XX.....",
      "XX...XX",
      ".XXXXX."}},
    {'D',
     {"XXXXX..",
      "XX..XX.",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      "XX..XX.",
      "XXXXX.."}},
    {'E',
     {"XXXXXXX",
      "XX.....",
      "XX.....",
      "XXXXXX.",
      "XX.....",
      "XX.....",
      "XXXXXXX"}},
    {'F',
     {"XXXXXXX",
      "XX.....",
      "XX.....",
      "XXXXXX.",
      "XX.....",
      "XX.....",
      "XX....."}},
    {'G',
     {".XXXXX.",
      "XX.....",
      "XX.....",
      "XX.XXXX",
      "XX...XX",
      "XX...XX",
      ".XXXXX."}},
    {'H',
     {"XX...XX",
      "XX...XX",
      "XX...XX",
      "XXXXXXX",
      "XX...XX",
      "XX...XX",
      "XX...XX"}},
    {'I',
     {".XXXXX.",
      "...XX..",
      "...XX..",
      "...XX..",
      "...XX..",
      "...XX..",
      ".XXXXX."}},
    {'J',
     {"...XXXX",
      ".....XX",
      ".....XX",
      ".....XX",
      "XX...XX",
      "XX...XX",
      ".XXXXX."}},
    {'K',
     {"XX...XX",
      "XX..XX.",
      "XX.XX..",
      "XXXX...",
      "XX.XX..",
      "XX..XX.",
      "XX...XX"}},
    {'L',
     {"XX.....",
      "XX.....",
      "XX.....",
      "XX.....",
      "XX.....",
      "XX.....",
      "XXXXXXX"}},
    {'M',
     {"XX...XX",
      "XXX.XXX",
      "XXXXXXX",
      "XX.X.XX",
      "XX...XX",
      "XX...XX",
      "XX...XX"}},
    {'N',
     {"XX...XX",
      "XXX..XX",
      "XXXX.XX",
      "XX.XXXX",
      "XX..XXX",
      "XX...XX",
      "XX...XX"}},
    {'O',
     {".XXXXX.",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      ".XXXXX."}},
    {'P',
     {"XXXXXX.",
      "XX...XX",
      "XX...XX",
      "XXXXXX.",
      "XX.....",
      "XX.....",
      "XX....."}},
    {'Q',
     {".XXXXX.",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      "XX.X.XX",
      "XX..XX.",
      ".XXX.XX"}},
    {'R',
     {"XXXXXX.",
      "XX...XX",
      "XX...XX",
      "XXXXXX.",
      "XX.XX..",
      "XX..XX.",
      "XX...XX"}},
    {'S',
     {".XXXXXX",
      "XX.....",
      "XX.....",
      ".XXXXX.",
      ".....XX",
      ".....XX",
      "XXXXXX."}},
    {'T',
     {"XXXXXXX",
      "..XXX..",
      "..XXX..",
      "..XXX..",
      "..XXX..",
      "..XXX..",
      "..XXX.."}},
    {'U',
     {"XX...XX",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      ".XXXXX."}},
    {'V',
     {"XX...XX",
      "XX...XX",
      "XX...XX",
      "XX...XX",
      ".XX.XX.",
      "..XXX..",
      "...X..."}},
    {'W',
     {"XX...XX",
      "XX...XX",
      "XX...XX",
      "XX.X.XX",
      "XXXXXXX",
      "XXX.XXX",
      "XX...XX"}},
    {'X',
     {"XX...XX",
      ".XX.XX.",
      "..XXX..",
      "..XXX..",
      "..XXX..",
      ".XX.XX.",
      "XX...XX"}},
    {'Y',
     {"XX...XX",
      "XX...XX",
      ".XX.XX.",
      "..XXX..",
      "..XXX..",
      "..XXX..",
      "..XXX.."}},
    {'Z',
     {"XXXXXXX",
      "....XXX",
      "...XXX.",
      "..XXX..",
      ".XXX...",
      "XXX....",
      "XXXXXXX"}},
    {'.',
     {".......",
      ".......",
      ".......",
      ".......",
      ".......",
      "..XX...",
      "..XX..."}},
    {'!',
     {"..XXX..",
      "..XXX..",
      "..XXX..",
      "..XXX..",
      "..XXX..",
      ".......",
      "..XXX.."}},
    {'?',
     {".XXXXX.",
      "XX...XX",
      ".....XX",
      "...XXX.",
      "...X...",
      ".......",
      "...X..."}},
    {'-',
     {".......",
      ".......",
      ".......",
      ".XXXXX.",
      ".......",
      ".......",
      "......."}},
    {'\'',
     {"..XX...",
      "..XX...",
      ".XX....",
      ".......",
      ".......",
      ".......",
      "......."}},
    {',',
     {".......",
      ".......",
      ".......",
      ".......",
      "..XX...",
      "..XX...",
      ".XX...."}},
    {':',
     {".......",
      "..XX...",
      "..XX...",
      ".......",
      "..XX...",
      "..XX...",
      "......."}},
    {'*',
     {"...X...",
      "...X...",
      "XXXXXXX",
      ".XXXXX.",
      "..XXX..",
      ".XX.XX.",
      "X.....X"}},
    {'<',
     {".XX.XX.",
      "XXXXXXX",
      "XXXXXXX",
      "XXXXXXX",
      ".XXXXX.",
      "..XXX..",
      "...X..."}},
    {'@',
     {".XXXXX.",
      "XXXXXXX",
      "X..X..X",
      "XXXXXXX",
      "X.XXX.X",
      "XX...XX",
      ".XXXXX."}},
};
inline constexpr int kLetterCount = int(sizeof(kLetters) / sizeof(kLetters[0]));

constexpr bool letters_whole() {
  for (const Letter &letter : kLetters)
    for (const char *row : letter.rows) {
      int n = 0;
      for (; row[n]; n++)
        if (row[n] != 'X' && row[n] != '.')
          return false;
      if (n != 7)
        return false;
    }
  return true;
}
static_assert(letters_whole(), "demo_art.h: a letter is seven rows of seven X or .");

// ======================= words =======================

// What the scrollers say when the option `text` is not given: the signs above, a blank for any other.
inline constexpr char kWords[] =
    "HELLO WORLD!  THIS IS MEGAZILLO, 12288 LEDS ON A WALL...  GREETINGS TO EVERYBODY WHO STILL WATCHES THE SCROLLER "
    "TO THE END  <";
// The logo of `copper` and the plate of `bump`: nine letters fill the display, no more.
inline constexpr char kName[] = "MEGAZILLO";
static_assert(sizeof(kName) <= 9 + 1, "demo_art.h: a name of nine letters at most");
// The four tiles of `rotozoom`: signs of the letters above.
inline constexpr char kTiles[] = "<@*Z";
static_assert(sizeof(kTiles) == 4 + 1, "demo_art.h: four tiles");

// ======================= colours =======================

// From the first one to the second one: down the display, or down a letter.
struct Shade {
  Rgb from, to;
};

// The letters. Chrome has a horizon: its two halves.
inline constexpr Shade kChromeSky = {{30, 60, 170}, {235, 248, 255}}, kChromeGround = {{110, 40, 60}, {255, 226, 140}};
inline constexpr Shade kFire = {{255, 250, 170}, {255, 60, 30}}, kSea = {{220, 255, 255}, {30, 90, 240}};
inline constexpr Rgb kLogoEdge{16, 8, 40}, kScrollerEdge{10, 6, 30};

// ---- the home computer ----

inline constexpr Rgb kStar{200, 210, 255};

inline constexpr Shade kCopperSky = {{4, 2, 24}, {30, 8, 60}};

inline constexpr Shade kSunsetSky = {{10, 6, 50}, {226, 70, 110}}, kSunsetSun = {{255, 240, 130}, {255, 90, 90}};
inline constexpr Rgb kSunsetHills{44, 18, 74}, kSunsetWater{20, 16, 80};

// The tiles, light and dark, another pair at each turn; what is drawn on the dark ones.
inline constexpr Shade kTileInks[3] = {
    {{250, 90, 120}, {60, 20, 90}}, {{60, 200, 230}, {20, 30, 90}}, {{255, 190, 40}, {130, 20, 60}}};
inline constexpr Rgb kTileMark{255, 250, 235};

inline constexpr Shade kSolidsSky = {{6, 10, 50}, {40, 90, 150}};
inline constexpr Rgb kSolidsWater{8, 14, 60}, kGlass{240, 240, 250};

// The room of the ball, another one at each turn: its wall, the lines on it.
struct Room {
  Rgb wall, lines;
};
inline constexpr Room kRooms[3] = {
    {{60, 54, 84}, {190, 70, 200}}, {{40, 66, 84}, {60, 200, 210}}, {{76, 50, 66}, {240, 150, 60}}};
inline constexpr Rgb kBallWhite{250, 250, 255}, kBallShadow{0, 0, 10};

inline constexpr Shade kBeadsSky = {{20, 6, 40}, {6, 30, 70}};
inline constexpr Rgb kBeadsLine{80, 60, 160};
inline constexpr int kBeadHues[4] = {95, 12, 35, 58};  // in hundredths of the circle of hues

inline constexpr Rgb kTwisterHoles{30, 20, 50};

// ---- the PC ----

// The bricks of the tunnel and the rings of light that go by, others at each turn.
struct Tunnel {
  Rgb bricks, ring;
};
inline constexpr Tunnel kTunnels[3] = {
    {{90, 170, 255}, {255, 120, 60}}, {{255, 150, 70}, {120, 120, 255}}, {{150, 255, 130}, {255, 90, 200}}};

// The sky over the land, others at each turn: high, and at the horizon, the colour of what is far.
inline constexpr Shade kLandSkies[3] = {
    {{70, 60, 150}, {250, 170, 120}}, {{40, 100, 200}, {150, 190, 230}}, {{16, 10, 50}, {120, 80, 150}}};
inline constexpr Rgb kLandSun{255, 250, 220};
// Its ground, from the lowest to the highest: water, sand, three of grass, two of rock, snow.
inline constexpr Rgb kGround[8] = {{24, 90, 170}, {226, 200, 130}, {57, 134, 49},   {51, 122, 47},
                               {45, 111, 46},  {115, 102, 82},  {125, 114, 105}, {240, 246, 255}};

// The knot, others at each turn: the light behind it, then what its metal mirrors, from the top to the bottom.
struct Metal {
  Rgb back, sky, haze, ground, floor;
};
inline constexpr Metal kMetals[3] = {
    {{40, 10, 70}, {255, 250, 230}, {240, 150, 60}, {110, 30, 60}, {255, 190, 110}},
    {{6, 40, 60}, {240, 255, 255}, {60, 150, 230}, {10, 30, 80}, {120, 230, 240}},
    {{60, 20, 20}, {255, 255, 230}, {90, 200, 90}, {10, 60, 50}, {200, 255, 130}}};

// The plate, and its letters.
inline constexpr Shade kPlateMetal = {{96, 96, 112}, {250, 226, 170}};

inline constexpr Shade kDotsSky = {{0, 0, 10}, {10, 6, 40}};

}  // namespace demo
}  // namespace megazillo
