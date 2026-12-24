#pragma once
// What the pond of the koi effect is made of (koi.cpp): the coats of the carps, the seasons, the hours of the day, the
// small drawings. No code here: change a number, a colour or a letter, and build. The build stops, and says why, when
// something does not fit. Times are in steps of 33 ms (30 steps: a second), sizes in pixels.
#include "drawing.h"

namespace megazillo {
namespace koi {

using zilloscope::Rgb;

// ======================= the coats =======================

// Patches of a colour on a coat.
struct Patches {
  Rgb color;
  float share;  // of the body that they cover, 0 to 1
  float count;  // along the body: small patches when it is large
};
struct Coat {
  Rgb base;
  int patch_count;     // of the two that follow, the second over the first
  Patches patches[2];
  bool crowned;        // a mark on the head,
  Rgb crown;           // of this colour
  bool scaled;         // its scales are drawn
};

inline constexpr Coat kCoats[] = {
    // kohaku: white, red patches
    {{252, 246, 238}, 1, {{{232, 60, 30}, 0.46f, 5}, {}}, false, {}, false},
    // sanke: white, red patches, a few black ones
    {{250, 246, 240}, 2, {{{226, 66, 34}, 0.4f, 5}, {{34, 32, 44}, 0.2f, 9}}, false, {}, false},
    // showa: black, red and white patches
    {{40, 36, 50}, 2, {{{236, 80, 40}, 0.4f, 5}, {{246, 240, 236}, 0.32f, 6}}, false, {}, false},
    // ogon: gold all over
    {{250, 186, 50}, 1, {{{255, 216, 110}, 0.4f, 6}, {}}, false, {}, true},
    // tancho: white, a red crown
    {{252, 250, 250}, 0, {}, true, {226, 36, 40}, false},
    // asagi: blue grey, a little orange
    {{110, 140, 180}, 1, {{{226, 110, 60}, 0.2f, 5}, {}}, false, {}, true},
    // chagoi: brown
    {{170, 110, 60}, 1, {{{200, 144, 86}, 0.4f, 6}, {}}, false, {}, true},
};
inline constexpr int kCoatCount = int(sizeof(kCoats) / sizeof(kCoats[0]));

inline constexpr Rgb kEye(16, 12, 22);

// ======================= the small drawings =======================

// What floats: L where it catches the light, D elsewhere, each piece in one of the inks of its season. The grey of a
// letter says how much of that ink: 128 is the ink itself.
inline constexpr Ink kPieceInks[] = {{'L', {141, 141, 141}}, {'D', {120, 120, 120}}};

inline constexpr const char *kPetal[] = {
    ".L",
    "DD",
};
inline constexpr const char *kLeaf[] = {
    "L...L",
    ".DDD.",
    "DDDDD",
    ".DDD.",
    "D.D.D",
};
inline constexpr const char *kMapleLeaf[] = {
    "..L..",
    "D.D.D",
    "DDDDD",
    ".DDD.",
    "D.D.D",
};
DRAWING_CHECK(kPetal, kPieceInks);
DRAWING_CHECK(kLeaf, kPieceInks);
DRAWING_CHECK(kMapleLeaf, kPieceInks);

// A lantern seen from above, its light on.
inline constexpr Ink kLanternInks[] = {
    {'W', {150, 70, 30}},    // the wood of its edge
    {'P', {250, 160, 70}},   // paper
    {'Q', {255, 218, 140}},  // paper near the flame
    {'R', {255, 230, 170}},  // nearer
    {'F', {220, 120, 50}},   // the frame, two bars that cross
    {'O', {255, 255, 235}},  // the flame
};
inline constexpr const char *kLantern[] = {
    "WWWWFWWWW",
    "WPPPFPPPW",
    "WPQRFRQPW",
    "WPROOORPW",
    "FFFOOOFFF",
    "WPROOORPW",
    "WPQRFRQPW",
    "WPPPFPPPW",
    "WWWWFWWWW",
};
DRAWING_CHECK(kLantern, kLanternInks);

// ======================= the seasons =======================

struct Season {
  const char *name;
  Rgb water;       // the colour that the bed takes under it
  Rgb stones[4];
  Rgb moss;        // on some of the stones
  // What floats: how many pieces, which are of these two drawings in turn, in these inks.
  int pieces;
  Drawing drawings[2];
  int ink_count;
  Rgb inks[4];
  int pads, lilies;  // leaves of water lilies, 8 at most, and how many of them have a flower
  bool rain;         // a shower
  bool dragonfly;
  bool ice;          // on the banks, and snow
};

inline constexpr int kSeasonCount = 4;
inline constexpr Season kSeasons[kSeasonCount] = {
    {"SPRING", {30, 96, 92}, {{136, 128, 112}, {112, 116, 106}, {160, 148, 126}, {96, 104, 98}}, {84, 150, 60},
     26, {drawing(kPetal), drawing(kPetal)}, 3, {{255, 190, 214}, {255, 220, 234}, {250, 160, 194}},
     3, 0, false, false, false},
    {"SUMMER", {16, 92, 104}, {{120, 124, 118}, {98, 110, 108}, {146, 140, 124}, {84, 96, 96}}, {60, 134, 52},
     0, {}, 0, {},
     7, 3, true, true, false},
    {"AUTUMN", {48, 82, 74}, {{140, 116, 90}, {116, 102, 84}, {160, 136, 104}, {98, 88, 78}}, {130, 120, 44},
     17, {drawing(kLeaf), drawing(kMapleLeaf)}, 4, {{226, 60, 24}, {246, 140, 30}, {250, 200, 60}, {170, 40, 30}},
     2, 0, false, false, false},
    {"WINTER", {22, 66, 104}, {{104, 116, 134}, {88, 100, 120}, {130, 142, 160}, {76, 88, 108}}, {70, 100, 110},
     0, {}, 0, {},
     0, 0, false, false, true},
};
inline constexpr int kMostPads = 8;

// The leaves of the water lilies: three greens, and what lightens their edge and their veins.
inline constexpr Rgb kPads[3] = {{62, 150, 60}, {84, 166, 56}, {48, 130, 72}};
inline constexpr Rgb kPadEdge(200, 230, 120), kPadVein(170, 214, 110);
// Their flowers: three rings of petals, from the outer one, and the heart.
struct Petals {
  int count;
  float length;  // 1: the whole flower
  Rgb color;
};
inline constexpr Petals kLily[3] = {
    {8, 1.0f, {240, 130, 176}},
    {7, 0.72f, {250, 176, 208}},
    {5, 0.44f, {255, 220, 234}},
};
inline constexpr Rgb kLilyHeart(255, 214, 70);

inline constexpr Rgb kDragonflyHead(60, 200, 190), kDragonflyBody[2] = {{30, 90, 170}, {40, 130, 220}},
                     kDragonflyWing(226, 246, 255);
inline constexpr Rgb kCrumb(214, 150, 80);       // of the meals
inline constexpr Rgb kFirefly(240, 255, 190), kFireflyGlow(180, 255, 90);
inline constexpr Rgb kRipple(236, 252, 255), kRippleShade(0, 20, 40);
inline constexpr Rgb kWaveLight(190, 240, 230);  // the lines of light that the waves throw on the bed
inline constexpr Rgb kUnderShade(4, 16, 22);     // a shadow on the bed
inline constexpr Rgb kPieceShade(0, 16, 24);     // under what floats
inline constexpr Rgb kDrop(255, 255, 255), kFlake(255, 255, 255);
inline constexpr Rgb kRainShade(20, 40, 60);     // the sky during the shower
inline constexpr Rgb kSnow(236, 243, 255), kSnowEdge(206, 224, 246), kIce(190, 226, 250);
inline constexpr Rgb kTitle(255, 240, 200), kTitleShade(4, 14, 24);

// ======================= the hours =======================

// The light over the pond: how much of each colour stays (1: as painted), and between two hours, on the way from one to
// the other. The first hour is step 0, the last one the end of the day, with the same light: 2600 steps, 86 s. The
// green also says how much day there is: from 0.19, night, to 0.86, full day.
struct Hour {
  int at;
  float red, green, blue;
};
inline constexpr int kDaySteps = 2600;
inline constexpr Hour kHours[] = {
    {0, 0.95f, 0.74f, 0.7f},      // dawn, in the mist
    {210, 1.06f, 0.93f, 0.78f},   // morning
    {400, 1, 1, 1},               // day
    {1000, 1, 1, 1},
    {1180, 1.12f, 0.86f, 0.6f},   // the golden hour
    {1320, 0.88f, 0.5f, 0.46f},   // sunset
    {1440, 0.42f, 0.28f, 0.5f},   // dusk
    {1570, 0.13f, 0.19f, 0.42f},  // night
    {2270, 0.13f, 0.19f, 0.42f},
    {2410, 0.33f, 0.31f, 0.52f},  // before dawn
    {2520, 0.78f, 0.56f, 0.62f},
    {kDaySteps, 0.95f, 0.74f, 0.7f},
};
inline constexpr int kHourCount = int(sizeof(kHours) / sizeof(kHours[0]));
inline constexpr float kNightGreen = 0.19f, kDayGreen = 0.86f;
// Those of the styles where the hour does not move.
inline constexpr Hour kNoon = {0, 1, 1, 1}, kMidnight = {0, 0.13f, 0.19f, 0.42f};

constexpr bool hours_fit() {
  const Hour &first = kHours[0], &last = kHours[kHourCount - 1];
  if (first.at != 0 || last.at != kDaySteps || first.red != last.red || first.green != last.green ||
      first.blue != last.blue)
    return false;
  for (int i = 1; i < kHourCount; i++)
    if (kHours[i].at <= kHours[i - 1].at)
      return false;
  return true;
}
static_assert(hours_fit(), "kHours: from 0 to kDaySteps, one after the other, the last light the same as the first");

// What comes little by little at some hour: from the first step to the second.
struct Turn {
  int from, to;
};
inline constexpr Turn kMistGoes = {0, 170}, kMistComes = {2410, 2600};  // whole at both ends of the day
inline constexpr Turn kLiliesOpen = {160, 360}, kLiliesClose = {1180, 1400};
inline constexpr Turn kSunSets = {1420, 1500}, kMoonRises = {1500, 1580};  // the shadows of one, then of the other
inline constexpr Turn kMoonSets = {2370, 2450}, kSunRises = {2450, 2530};
inline constexpr Turn kFlyTime = {380, 1060};  // of the dragonfly
inline constexpr Turn kShower = {150, 230}, kShowerEnds = {520, 600};  // at any hour: the steps of a round too
static_assert(kMistGoes.from == 0 && kMistComes.to == kDaySteps, "the season changes behind the mist");

inline constexpr Rgb kMist[2] = {{112, 92, 118}, {214, 176, 168}};  // where it is thin, where it is thick

// The light of the lanterns: what it adds to each colour, for a pond that is in the dark.
inline constexpr float kLanternRed = 1.15f, kLanternGreen = 0.82f, kLanternBlue = 0.42f;
inline constexpr Rgb kLanternGlow(255, 150, 50);

// The sun low over the water, or the moon: seen in it, in bands that move with the waves.
struct Orb {
  int from, to, fade;  // when, and the steps that it takes to come and to go
  float x, y;          // where it comes, the middle of it
  float to_x, to_y;    // how far it goes in a step
  float rise;          // how much higher it goes on the way
  int radius;
  Rgb color;
  float strength;
  Rgb glow;            // around it; black for none
};
inline constexpr Orb kOrbs[] = {
    {60, 380, 90, 12, 40, 0.09f, -0.05f, 0, 8, {255, 206, 130}, 0.6f, {255, 150, 70}},     // the morning sun
    {1060, 1400, 90, 150, 16, 0.11f, 0.09f, 0, 9, {255, 170, 80}, 0.66f, {255, 96, 40}},   // the evening sun
    {1480, 2400, 120, 26, 14, 0.165f, 0, 5, 9, {240, 244, 255}, 0.62f, {}},                // the moon
};

}  // namespace koi
}  // namespace megazillo
