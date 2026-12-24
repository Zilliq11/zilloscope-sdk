#pragma once
// The drawings of the rescue effect (rescue.cpp) and its colours: the gnomes in every pose, their hats, the house, the
// four places. No code of the levels here. To change a drawing, change its letters: one letter per pixel, '.'
// transparent, every row of a drawing of the same length. To change a colour, change it in the tables. The build stops,
// and names the drawing, when something does not fit. A gnome looks to the right, the code turns it; its feet are on
// the last row, its middle is the middle of the drawing. It may take another size, all the poses the same one. Nothing
// here changes how a level goes. The rock, the water, the trapdoor and the blasts are drawn by the code, in the colours
// below. All drawn for this display.
#include "drawing.h"

namespace megazillo {
namespace rescue {

using zilloscope::Rgb;

// ======================= the gnomes: their colours =======================

// The hats, from a gnome to the next: the cloth, and its light part, for the parachutes too.
struct Hat {
  Rgb cloth, light;
};
inline constexpr Hat kHats[] = {
    {{220, 40, 44}, {255, 110, 90}},    // red
    {{44, 170, 74}, {120, 232, 130}},   // green
    {{240, 170, 20}, {255, 224, 110}},  // yellow
    {{160, 70, 210}, {216, 150, 255}},  // purple
    {{250, 120, 30}, {255, 180, 100}},  // orange
};

struct GnomeInks {
  Ink table[10];
};
// The letters of the drawings.
constexpr GnomeInks with_hat(const Hat &hat) {
  return {{
      // the hat; h: its light part (the parachute)
      {'H', hat.cloth},
      {'h', hat.light},
      // the skin, the nose
      {'f', {255, 200, 160}},
      {'n', {255, 130, 110}},
      // the beard
      {'w', {226, 226, 236}},
      // the coat, the boots
      {'b', {48, 92, 190}},
      {'d', {90, 54, 30}},
      // the pick: its handle, its head
      {'s', {170, 116, 64}},
      {'t', {214, 220, 232}},
      // the cord of the parachute
      {'c', {230, 230, 240}},
  }};
}
inline constexpr GnomeInks kLetters = with_hat(kHats[0]);  // for the checks: every hat has the same letters

// ======================= the gnomes: their poses =======================

// On its way: two steps, one after the other.
inline constexpr const char *const kWalk0[] = {
    "..H.....",
    "..HH....",
    ".HHHH...",
    "..ffn...",
    "..wwf...",
    ".bwwb...",
    ".bbbbf..",
    "..bb....",
    ".d..d...",
};
DRAWING_CHECK(kWalk0, kLetters.table);
inline constexpr const char *const kWalk1[] = {
    "..H.....",
    "..HH....",
    ".HHHH...",
    "..ffn...",
    "..wwf...",
    "..wwb...",
    "..bfb...",
    "..bb....",
    "..dd....",
};
DRAWING_CHECK(kWalk1, kLetters.table);

// Its arms wide open: it holds the others back. At the end too, when they are all home.
inline constexpr const char *const kStand[] = {
    "..H.....",
    "..HH....",
    ".HHHH...",
    "..fff...",
    "f.www.f.",
    "bbwwwbb.",
    "..bbb...",
    "..bbb...",
    "..d.d...",
};
DRAWING_CHECK(kStand, kLetters.table);

// At work: the pick up, the pick down.
inline constexpr const char *const kWork0[] = {
    "..H..tt.",
    "..HH.st.",
    ".HHHHs..",
    "..ffsf..",
    "..wwb...",
    ".bwwb...",
    "..bbb...",
    "..bb....",
    ".d..d...",
};
DRAWING_CHECK(kWork0, kLetters.table);
inline constexpr const char *const kWork1[] = {
    "..H.....",
    "..HH....",
    ".HHHH...",
    "..ffn...",
    "..wwf...",
    ".bwwbfst",
    "..bbb.tt",
    "..bb....",
    ".d..d...",
};
DRAWING_CHECK(kWork1, kLetters.table);

// In the air.
inline constexpr const char *const kFall[] = {
    "..H.....",
    "..HH....",
    ".HHHH...",
    "f.ffn.f.",
    ".bwwfb..",
    "..wwb...",
    "..bbb...",
    "..b.b...",
    ".d...d..",
};
DRAWING_CHECK(kFall, kLetters.table);

// Home at last.
inline constexpr const char *const kJoy[] = {
    "f.H...f.",
    "b.HH..b.",
    ".HHHHb..",
    ".bffb...",
    "..wwf...",
    "..wwb...",
    "..bbb...",
    "..bb....",
    ".d..d...",
};
DRAWING_CHECK(kJoy, kLetters.table);

// Over who falls from high, in the colours of the next hat but one. Its last row is the first one of the gnome.
inline constexpr const char *const kParachute[] = {
    "..HhhhH..",
    "HHHhhhHHH",
    "HHHhchHHH",
    "....c....",
    "....c....",
    "....c....",
};
DRAWING_CHECK(kParachute, kLetters.table);

// ======================= the house, the bomb =======================

inline constexpr Ink kThingInks[] = {
    // the roof, light and dark
    {'R', {226, 70, 50}},
    {'r', {190, 46, 40}},
    // the walls, the windows, the light in the door and at its edge
    {'W', {150, 100, 60}},
    {'w', {130, 220, 255}},
    {'d', {255, 244, 190}},
    {'D', {255, 220, 130}},
    // the small house of the counter: its roof, its wall, its door
    {'1', {255, 120, 80}},
    {'2', {250, 230, 190}},
    {'3', {90, 50, 30}},
    // a bomb and its glint
    {'k', {30, 30, 44}},
    {'g', {150, 154, 176}},
};

// Where they all go. Its last row stands on the ground, the door in its middle.
inline constexpr const char *const kHouse[] = {
    ".......rrrr.......",
    "......RRRRRR......",
    "....rrrrrrrrrr....",
    "...RRRRRRRRRRRR...",
    ".rrrrrrrrrrrrrrrr.",
    "RRRRRRRRRRRRRRRRRR",
    "..WWWWWWWWWWWWWW..",
    "..WWWWDDDDDDWWWW..",
    "..WWwWDddddDWwWW..",
    "..WWwWDddddDWwWW..",
    "..WWWWDddddDWWWW..",
    "..WWWWDddddDWWWW..",
    "..WWWWDddddDWWWW..",
    "..WWWWDddddDWWWW..",
    "..WWWWDddddDWWWW..",
};
DRAWING_CHECK(kHouse, kThingInks);

// Beside the number of those who are home.
inline constexpr const char *const kSmallHouse[] = {
    "....1....",
    "...111...",
    "..11111..",
    ".1222221.",
    "112232211",
    "..22322..",
};
DRAWING_CHECK(kSmallHouse, kThingInks);

inline constexpr const char *const kBomb[] = {
    ".kkk.",
    "kgkkk",
    "kkkkk",
    ".kkk.",
};
DRAWING_CHECK(kBomb, kThingInks);

// ======================= the places =======================

// In the order of the option `place`: mine, garden, ice, works. The name is written over the first second and a half,
// in capitals.
struct Place {
  const char *name;
  Rgb rock[3];   // from dark to light; the last one is for its edges and the specks in it
  Rgb top[2];    // what lies on it or grows there: under its edge, its edge
  Rgb back[2];   // what is behind, far away: dark, light
  Rgb water[2];  // or worse; its edge
  int gem_count;
  Rgb gems[3];  // small things in the rock
};
inline constexpr Place kPlaces[] = {
    {"THE OLD MINE",
     {{70, 46, 40}, {104, 70, 52}, {138, 98, 66}},
     {{120, 96, 60}, {190, 154, 92}},
     {{26, 18, 34}, {48, 30, 40}},
     {{20, 90, 120}, {120, 230, 240}},
     3,
     {{90, 230, 255}, {255, 120, 220}, {255, 220, 90}}},
    {"UNDER THE GARDEN",
     {{78, 50, 30}, {112, 74, 42}, {146, 102, 60}},
     {{50, 130, 40}, {130, 220, 80}},
     {{38, 26, 24}, {58, 40, 30}},
     {{30, 80, 170}, {130, 200, 255}},
     2,
     {{226, 206, 170}, {240, 230, 210}}},
    {"THE ICE CAVES",
     {{56, 90, 150}, {90, 140, 200}, {140, 190, 236}},
     {{190, 224, 250}, {255, 255, 255}},
     {{10, 18, 50}, {22, 44, 90}},
     {{10, 40, 110}, {90, 170, 240}},
     1,
     {{220, 244, 255}}},
    {"THE CLOCKWORKS",
     {{60, 64, 78}, {92, 98, 116}, {130, 138, 158}},
     {{150, 120, 50}, {250, 206, 90}},
     {{18, 20, 30}, {34, 38, 54}},
     {{50, 130, 10}, {190, 255, 70}},
     0,
     {}},
};
inline constexpr int kPlaceCount = sizeof(kPlaces) / sizeof(kPlaces[0]);

// What only one of them has. The mine: its timbers, its lamps and their light. The garden: its sky from the top down,
// the clouds, the roots. The ice: the cracks in it, the pale ice behind, what glitters and the light around. The
// clockworks: the wheels behind.
inline constexpr Rgb kTimber(92, 62, 40), kLamp(255, 236, 160), kLampLight(255, 170, 70);
inline constexpr Rgb kSky[2] = {{90, 170, 240}, {214, 240, 255}}, kCloud(255, 255, 255), kRoot(92, 66, 44);
inline constexpr Rgb kCrack(255, 255, 255), kPaleIce(90, 150, 220);
inline constexpr Rgb kGlitter(255, 255, 255), kGlitterLight(160, 210, 255);
inline constexpr Rgb kWheel(150, 120, 60);

// ======================= what they use, what is written =======================

// The planks of a bridge, one in four darker. The trapdoor: its frame, the edge of it, its two leaves.
inline constexpr Rgb kPlank(222, 164, 88), kPlankDark(130, 84, 40);
inline constexpr Rgb kFrame(190, 130, 70), kFrameDark(120, 76, 40), kLeaf(160, 106, 56);
// The light of the house, and when somebody comes in. What who holds the others back has over the head.
inline constexpr Rgb kHouseLight(255, 200, 90), kWelcome(255, 255, 200), kStop(255, 90, 70);
// The fuse of a bomb, its spark that blinks. A blast: its first flash, the next one, its light; its clouds as they
// cool, each one from its edge to its middle.
inline constexpr Rgb kFuse(200, 180, 140), kSpark[2] = {{255, 120, 40}, {255, 220, 90}};
inline constexpr Rgb kFlash[2] = {{255, 255, 255}, {255, 250, 190}}, kBlastLight(255, 150, 50);
inline constexpr Rgb kSmoke[4][3] = {
    {{255, 190, 60}, {255, 236, 130}, {255, 255, 230}},
    {{226, 90, 30}, {255, 150, 40}, {255, 214, 90}},
    {{140, 46, 40}, {196, 74, 40}, {240, 130, 50}},
    {{70, 62, 70}, {104, 94, 98}, {136, 126, 128}},
};
// The dust under who lands.
inline constexpr Rgb kDust(240, 230, 220);
// The band behind the words, their edge, the words. The counter, and when they are all home. The brackets around who is
// ahead, and around who works.
inline constexpr Rgb kBand(8, 6, 20), kWordEdge(14, 10, 26), kTitle(255, 226, 130);
inline constexpr Rgb kCount(255, 255, 255), kCountAll(130, 255, 130);
inline constexpr Rgb kBracket(255, 255, 255), kBracketBusy(255, 230, 80);

}  // namespace rescue
}  // namespace megazillo
