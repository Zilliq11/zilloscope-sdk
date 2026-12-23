#pragma once
// The drawings of the shooter effect (shooter.cpp), but its bosses (shooter_bosses.h), and its colours. No code of the
// game here: rows of letters, one letter per pixel, '.' transparent. To change a drawing, change its letters (or add
// and remove whole rows and columns: every row of a drawing has the same length); to change a colour, change it in
// kInks, or in a world's own colours below it. The build stops, and names the drawing, when something does not fit.
// All drawn for this display; everything that comes from the right looks to the left.
#include "../zilloscope_fx/fx.h"
#include "drawing.h"

namespace megazillo {
namespace shooter {

using zilloscope::Rgb;
using zilloscope::fx::Stop;

// ======================= the colours =======================

inline constexpr Ink kInks[] = {
    // outline, holes
    {'x', {10, 10, 20}},
    // steel, dark to light
    {'1', {34, 38, 56}},
    {'2', {66, 74, 100}},
    {'3', {112, 122, 150}},
    {'4', {170, 180, 204}},
    {'5', {232, 238, 250}},
    // red
    {'6', {96, 14, 30}},
    {'7', {168, 26, 40}},
    {'8', {232, 56, 50}},
    {'9', {255, 134, 96}},
    // bone
    {'a', {70, 40, 66}},
    {'b', {124, 78, 92}},
    {'c', {176, 124, 116}},
    {'d', {222, 178, 146}},
    {'e', {252, 230, 190}},
    // lamps
    {'l', {150, 96, 20}},
    {'L', {240, 180, 60}},
    {'m', {255, 240, 170}},
    // fire
    {'f', {200, 60, 10}},
    {'F', {255, 150, 30}},
    // green
    {'g', {20, 90, 60}},
    {'G', {50, 190, 100}},
    {'h', {170, 255, 150}},
    // blue, glass
    {'p', {40, 60, 160}},
    {'P', {70, 130, 240}},
    {'q', {170, 225, 255}},
    // violet
    {'v', {70, 24, 110}},
    {'V', {150, 60, 210}},
    {'y', {236, 160, 255}},
    // white
    {'w', {255, 255, 255}},
};

// The worlds, in turn: the belt (rocks and a planet with rings), the hive, the clouds, the foundry. Each paints the
// enemies, the capsule and the lids of the bosses' eyes its own way: the letters it changes. The belt changes none.
inline constexpr Ink kHiveInks[] = {
    // flesh in place of steel
    {'1', {40, 20, 44}},
    {'2', {84, 44, 84}},
    {'3', {136, 84, 120}},
    {'4', {196, 146, 160}},
    {'5', {246, 220, 210}},
    // violet in place of green
    {'g', {70, 24, 96}},
    {'G', {150, 60, 190}},
    {'h', {240, 170, 255}},
};
inline constexpr Ink kCloudsInks[] = {
    // brass in place of steel
    {'1', {58, 34, 30}},
    {'2', {112, 72, 50}},
    {'3', {168, 118, 76}},
    {'4', {216, 174, 116}},
    {'5', {250, 230, 180}},
    // orange in place of green
    {'g', {130, 60, 20}},
    {'G', {230, 130, 40}},
    {'h', {255, 224, 130}},
};
inline constexpr Ink kFoundryInks[] = {
    // rust in place of steel
    {'1', {36, 28, 34}},
    {'2', {78, 60, 64}},
    {'3', {128, 104, 100}},
    {'4', {184, 158, 144}},
    {'5', {240, 222, 200}},
    // embers in place of green
    {'g', {96, 30, 20}},
    {'G', {200, 80, 30}},
    {'h', {255, 190, 90}},
};

// The style console, per world: its sky from top (0) to bottom (1), then its ground, from the edge inwards.
inline constexpr Stop kSkies[4][4] = {
    {{0, 4, 4, 18}, {0.55f, 14, 12, 42}, {1, 40, 22, 66}, {1, 40, 22, 66}},
    {{0, 34, 6, 34}, {0.5f, 14, 2, 20}, {1, 44, 8, 34}, {1, 44, 8, 34}},
    {{0, 38, 34, 96}, {0.45f, 150, 66, 110}, {0.75f, 240, 130, 84}, {1, 255, 190, 110}},
    {{0, 12, 8, 14}, {0.6f, 34, 14, 16}, {1, 110, 38, 12}, {1, 110, 38, 12}},
};
inline constexpr Rgb kGrounds[4][5] = {
    {{128, 142, 176}, {84, 94, 128}, {58, 66, 98}, {38, 44, 70}, {24, 28, 48}},
    {{250, 130, 150}, {180, 60, 96}, {126, 34, 74}, {84, 20, 58}, {52, 12, 42}},
    {{255, 236, 214}, {244, 190, 170}, {208, 140, 150}, {150, 96, 132}, {100, 66, 112}},
    {{190, 160, 130}, {104, 86, 84}, {72, 58, 62}, {50, 40, 46}, {32, 26, 32}},
};

// The style shadows, per world: the sky from top to bottom, the disc of light and its radius, the colour of everything
// seen against it.
struct Dusk {
  Stop sky[3];
  Rgb light;
  int radius;
  Rgb shade;
};
inline constexpr Dusk kDusks[4] = {
    {{{0, 30, 40, 120}, {0.5f, 150, 90, 170}, {1, 255, 160, 130}}, {255, 240, 200}, 15, {14, 8, 30}},
    {{{0, 10, 60, 74}, {0.5f, 20, 130, 120}, {1, 170, 230, 150}}, {230, 255, 210}, 19, {2, 18, 22}},
    {{{0, 110, 24, 40}, {0.5f, 226, 80, 40}, {1, 255, 200, 80}}, {255, 246, 190}, 22, {24, 4, 12}},
    {{{0, 14, 16, 50}, {0.55f, 50, 70, 140}, {1, 150, 190, 220}}, {236, 244, 255}, 13, {4, 6, 18}},
};

// ======================= the ship =======================

// The ship, its nose to the right, flying level.
inline constexpr const char *kShipLevel[] = {
    "..88....................",
    "..898...................",
    "..8998..................",
    "..x5998444..............",
    ".2445555554444..........",
    "1234555555555qqqP.......",
    "x1234455555qqwqPPP55....",
    ".x122334444PPPPp555555..",
    "..x112233333333444444455",
    "...7721112222233331x....",
    "..7888x..1233x..........",
    ".7889....x12x...........",
};
// Climbing.
inline constexpr const char *kShipClimbing[] = {
    "........................",
    "..888...................",
    "..89998.................",
    ".2x55999844.............",
    "123455555555444.........",
    "x12345555555qqqqP.......",
    ".x1234455555qwqPPP555...",
    "..x12233444444PPp5555555",
    "...711122233333344444...",
    "..77888112223331........",
    "..78899988x.............",
    "...7888.................",
};
// Diving.
inline constexpr const char *kShipDiving[] = {
    "..8......................",
    "..88.....................",
    "..898....................",
    "..x994...................",
    ".244455444...............",
    "12345555555qqqP..........",
    "x12345555qqwqPPP444......",
    ".x1223344PPPPPp5555555...",
    "..x1122333333344444444455",
    "...x112222333333331x.....",
    "...778x123322x...........",
    "...78...x12x.............",
};
inline constexpr Drawing kShip[] = {drawing(kShipLevel), drawing(kShipClimbing), drawing(kShipDiving)};
// What the game attaches to the ship: its shots leave from the end of the gun's row, on the right; the pod waits there
// too. The flame of the engine comes out on the left of the flame's row. Rows counted from 0.
inline constexpr int kShipGunRow = 8, kShipFlameRow = 7;

// The pod in front of the ship, three images of its turn. The shots of its weapon leave from its right.
inline constexpr const char *kPod1[] = {
    "..xLLx..",
    ".xm55Lx.",
    "x885wm9x",
    "L88559mL",
    "LF8899FL",
    "x6F88F7x",
    ".x6777x.",
    "..xllx..",
};
inline constexpr const char *kPod2[] = {
    "..x55x..",
    ".x5mL9x.",
    "xm5L998x",
    "L5L988FL",
    "LL988F7L",
    "x988F77x",
    ".xFF77x.",
    "..xllx..",
};
inline constexpr const char *kPod3[] = {
    "..xLLx..",
    ".x99Lmx.",
    "x98855mx",
    "L8F85wLL",
    "L7F885LL",
    "x77F889x",
    ".x7779x.",
    "..xllx..",
};
inline constexpr Drawing kPod[] = {drawing(kPod1), drawing(kPod2), drawing(kPod3)};

// One of the two small drones that follow the ship, above and below, once it has the second capsule.
inline constexpr const char *kDrone[] = {
    ".xxx...",
    "x455x..",
    "34qq5xx",
    "234Pq44",
    ".x233x.",
    "..xx...",
};

// The capsule a carrier leaves.
inline constexpr const char *kCapsule[] = {
    "..xxxxxx..",
    ".x455554x.",
    "x4L8888L4x",
    "x3L8ww8L3x",
    "x3L8888L3x",
    "x2L6666L2x",
    ".x222222x.",
    "..xxxxxx..",
};

// ======================= the enemies =======================
// Each is hit within its drawing.

// The wasp, a quick fighter, two images. It shoots from its left.
inline constexpr const char *kWasp1[] = {
    ".......xx.....",
    "......x99x....",
    "..xxxx789xx...",
    ".x44458889xx..",
    "x4qq55588892xL",
    "x3PP4447777x1L",
    ".x3333x667xx..",
    "..xxxx.x67x...",
    "........xx....",
};
inline constexpr const char *kWasp2[] = {
    "..............",
    ".......xxx....",
    "..xxxxx899x...",
    ".x44458899xxx.",
    "x4qq55588892xF",
    "x3PP4447777x1F",
    ".x3333x6777xx.",
    "..xxxx.xxx....",
    "..............",
};
inline constexpr Drawing kWasp[] = {drawing(kWasp1), drawing(kWasp2)};

// The disc, a spinning blade, three images.
inline constexpr const char *kDisc1[] = {
    "....xx.....",
    "...x45x..x.",
    "...x35xxx4x",
    ".xxx2x3445x",
    "x4432L8x3x.",
    "x54x8wLx...",
    ".x3xL82344x",
    "x5443x2xxx.",
    "x4xxx53x...",
    ".x..x54x...",
    ".....xx....",
};
inline constexpr const char *kDisc2[] = {
    "..xx.......",
    ".x54x..xx..",
    ".x453xx45x.",
    "..x32x345x.",
    ".xxx8L23xx.",
    "x34Lw8L43x.",
    ".xx32L8xxx.",
    ".x543x23x..",
    ".x54xx354x.",
    "..xx..x45x.",
    ".......xx..",
};
inline constexpr const char *kDisc3[] = {
    ".....xx....",
    ".x..x54x...",
    "x4xxx53x...",
    "x5443x2xxx.",
    ".x3xL82344x",
    "x54x8wLx...",
    "x4432L8x3x.",
    ".xxx2x3445x",
    "...x35xxx4x",
    "...x45x..x.",
    "....xx.....",
};
inline constexpr Drawing kDisc[] = {drawing(kDisc1), drawing(kDisc2), drawing(kDisc3)};

// The head of a chain. It shoots from its left.
inline constexpr const char *kHead[] = {
    "..xxxxxx...",
    ".xGGhhGGx..",
    "xGhhhhGGGx.",
    "xGqwhGGGgx.",
    "xhqqGGGGggx",
    "xGGGGGGgggx",
    "x9x9xGGggx.",
    ".x.x.xggx..",
    "......xx...",
};

// And the seven rings of its body.
inline constexpr const char *kRing[] = {
    "..xxxxx..",
    ".xGhhGGx.",
    "xGhhGGGgx",
    "xGhGLGGgx",
    "xGGLmLggx",
    "xGGGLgggx",
    "xgGGgggGx",
    ".xggggGx.",
    "..xxxxx..",
};

// The turret, on the ground; upside down when it hangs from the roof. Its barrel is not drawn here: the game draws it
// from the middle, turned towards the ship.
inline constexpr const char *kTurret[] = {
    "....xxxxx....",
    "..xx45554xx..",
    ".x455qqP443x.",
    "x3455PPp4432x",
    "x23444444332x",
    "x12233333221x",
    ".xxxxxxxxxxx.",
};

// The mine. Its middle blinks, by a glow the game adds.
inline constexpr const char *kMine[] = {
    ".....9.....",
    "..9.x6x.9..",
    "...x788x...",
    "..x78998x..",
    ".x7898898x.",
    "968899mm879",
    ".x7898998x.",
    "..x77887x..",
    "...x677x...",
    "..9.x6x.9..",
    ".....9.....",
};

// The carrier, slow and strong, that leaves a capsule. It shoots from its left.
inline constexpr const char *kCarrier[] = {
    "...........xxxxxx...........",
    ".......xxxx445544xxxx.......",
    "....xxx45555555555544xxx....",
    "..xx444555LL555LL5554443xx..",
    ".x34444555LL555LL55544433x..",
    "x2333444444444444444333322xF",
    "x18988222222222222222288921m",
    "x18988211111111111112288921m",
    "x1222223333333333333322221xF",
    ".x112222222222222222221111x.",
    "..xxx11xxx1111111xxx11xxx...",
    ".....xx...xxxxxxx...xx......",
};

// ======================= the eyes of the bosses =======================

// Closed, half open, open. Put over the dark hole of a boss's body, by the middle, at the place of its eye
// (shooter_bosses.h).
inline constexpr const char *kEyeClosed[] = {
    "..x22222x..",
    ".x3333333x.",
    "x444444444x",
    "33333333333",
    "22222222222",
    "xxxxxxxxxxx",
    "22222222222",
    "33333333333",
    "x222222222x",
    ".x1111111x.",
    "..xxxxxxx..",
};
inline constexpr const char *kEyeHalf[] = {
    "..x33333x..",
    ".x4444444x.",
    "x333333333x",
    "xxxxxxxxxxx",
    "x788888887x",
    "x89LmmmL98x",
    "x788888887x",
    "xxxxxxxxxxx",
    "x222222222x",
    ".x1111111x.",
    "..xxxxxxx..",
};
inline constexpr const char *kEyeOpen[] = {
    "..x44444x..",
    ".xxxxxxxxx.",
    "x778888877x",
    "x7899L9987x",
    "x89LmmmL98x",
    "x89mwwwm98x",
    "x89LmmmL98x",
    "x7899L9987x",
    "x778888877x",
    ".xxxxxxxxx.",
    "..x22222x..",
};
inline constexpr Drawing kEyes[] = {drawing(kEyeClosed), drawing(kEyeHalf), drawing(kEyeOpen)};

// ======================= checked at each build =======================

DRAWING_CHECK(kShipLevel, kInks);
DRAWING_CHECK(kShipClimbing, kInks);
DRAWING_CHECK(kShipDiving, kInks);
DRAWING_CHECK(kPod1, kInks);
DRAWING_CHECK(kPod2, kInks);
DRAWING_CHECK(kPod3, kInks);
DRAWING_CHECK(kDrone, kInks);
DRAWING_CHECK(kCapsule, kInks);
DRAWING_CHECK(kWasp1, kInks);
DRAWING_CHECK(kWasp2, kInks);
DRAWING_CHECK(kDisc1, kInks);
DRAWING_CHECK(kDisc2, kInks);
DRAWING_CHECK(kDisc3, kInks);
DRAWING_CHECK(kHead, kInks);
DRAWING_CHECK(kRing, kInks);
DRAWING_CHECK(kTurret, kInks);
DRAWING_CHECK(kMine, kInks);
DRAWING_CHECK(kCarrier, kInks);
DRAWING_CHECK(kEyeClosed, kInks);
DRAWING_CHECK(kEyeHalf, kInks);
DRAWING_CHECK(kEyeOpen, kInks);
static_assert(kShipGunRow < kShip[0].h && kShipFlameRow < kShip[0].h, "kShipGunRow, kShipFlameRow: rows of the ship");

}  // namespace shooter
}  // namespace megazillo
