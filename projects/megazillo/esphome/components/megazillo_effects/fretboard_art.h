#pragma once
// The drawings, the words and the colours of the fretboard effect (fretboard.cpp): the musicians, the places they play
// in, the songs and the bands. No code of the effect here. To change a drawing, change its letters: one letter per
// pixel, '.' transparent, every row of a drawing of the same length. To change a colour, change it in the tables. The
// build stops, and names the drawing, when something does not fit. All drawn for this display, all names made up.
#include <iterator>

#include "drawing.h"

namespace megazillo {
namespace fretboard {

using zilloscope::Rgb;

inline constexpr Rgb kWhite(255, 255, 255);

// ======================= the neck =======================

inline constexpr int kLanes = 5;
// A lane, its button and its notes.
inline constexpr Rgb kLaneColors[kLanes] = {
    {40, 214, 70}, {240, 44, 44}, {250, 214, 30}, {40, 120, 255}, {255, 136, 20}};
// What everything takes while the power is on, and the neck then.
inline constexpr Rgb kPower(90, 220, 255), kPowerNeck(20, 90, 150);
// A note that was missed, once it has gone by; what is left of it when it is a long one.
inline constexpr Rgb kMissed(90, 90, 96), kMissedLong(80, 80, 86);
// The flames of a note that is struck: at their foot, at their tip.
inline constexpr Rgb kFlameFoot(255, 246, 200), kFlameTip(255, 170, 60), kSpark(255, 236, 170);

// The neck in perspective: its board, its two edges, its strings, the line of a beat.
inline constexpr Rgb kBoard(24, 20, 30), kEdge(190, 194, 210), kLaneString(150, 150, 164), kBeatLine(150, 150, 170);
// A button that nobody presses.
inline constexpr Rgb kButtonHole(16, 14, 20);

// The neck along the display: its wood, its two edges, its strings, its frets (a beat, a bar), its inlays.
inline constexpr Rgb kWood(52, 28, 18), kWoodEdge(200, 190, 160), kString(170, 170, 180), kFret(120, 116, 110),
    kBarFret(220, 220, 226), kInlay(214, 206, 190);

// A note on it. c: the colour of its lane, w: white, d: darker, over some of the string, e: the same, over more of it.
inline constexpr const char *const kBead[] = {
    "...e...",
    ".dcccd.",
    ".ccwcc.",
    "ecwwwce",
    ".ccwcc.",
    ".dcccd.",
    "...e...",
};
inline constexpr Ink kBeadInks[] = {{'c', {}}, {'w', {}}, {'d', {}}, {'e', {}}};  // worked out for each lane
DRAWING_CHECK(kBead, kBeadInks);

// ======================= the band =======================
// h H hair, s S skin, j J jacket, g G instrument, n its neck, m M metal, p q trousers, b boots: the first of a pair is
// the plain one. k: what is black in a face or an instrument.

inline constexpr Ink kBandInks[] = {
    {'k', {14, 12, 18}},    {'s', {240, 190, 150}}, {'S', {200, 146, 110}}, {'w', {240, 240, 236}},
    {'n', {150, 96, 50}},   {'m', {180, 184, 196}}, {'M', {236, 240, 246}}, {'y', {250, 210, 70}},
    {'b', {40, 34, 44}},    {'p', {44, 52, 92}},    {'q', {32, 38, 70}},    {'x', {24, 24, 30}},
};

// Someone of the band: the first rows of the drawing nod on the beat, one pixel towards `nods`.
struct Musician {
  Drawing drawing;
  int head, nods;
  Inks inks;
};

// The one who plays the guitar.
inline constexpr const char *const kGuitarist[] = {
    "......hhhhhh........",
    ".....hhHHHHhh.......",
    "....hhHhssshhh......",
    "....hhhkskskhh......",
    "....hhsssssshh......",
    "...hhhhsSSshhh......",
    "...hh..sssS.hh....mm",
    "....jjjjwwjjjj...mnm",
    "...jjJjjwwjjJjj.mnm.",
    "..jjJjjjwwjjjJjsnm..",
    "..jjj.jjwwjj.jjss...",
    "..ss..jjwwjj.nnss...",
    "..ss..jjjjjnnn......",
    "...ss.gggnnnj.......",
    "...ssgGGGnjg........",
    "....sgGGkkGgg.......",
    "...ggGGkkGGg........",
    "..gGGGGGGgg.........",
    "..gGGyGGgpp.........",
    "...gggggpppp........",
    "....ppppqppp........",
    "....ppp..qppp.......",
    "...pppq...qppp......",
    "...ppp.....qpp......",
    "..pppq......ppp.....",
    "..ppp.......qpp.....",
    "..bbb.......bbb.....",
    ".bbbbb......bbbbb...",
};
inline constexpr Ink kGuitaristInks[] = {{'h', {196, 60, 30}}, {'H', {250, 110, 50}}, {'j', {36, 32, 42}},
                                         {'J', {84, 78, 96}},  {'g', {190, 20, 34}},  {'G', {255, 70, 70}}};

// The one who plays the bass, turned to the others.
inline constexpr const char *const kBassist[] = {
    ".......hhhhh........",
    "......hHHHHHh.......",
    "......xxxxxxh.......",
    ".......ssssss.......",
    ".......sSkkSs.......",
    "........ssss........",
    ".......jjJJjj.....mm",
    ".....jjjjJJjjj..nnm.",
    "....jjjjjJJjjjjnnm..",
    "...jjj.jjJJjjjnss...",
    "...ss..jjJJjjnnss...",
    "...ss..jjjjnnn......",
    "....ss.ggnnnj.......",
    ".....sgGGnnj........",
    "....ggGkkGgg........",
    "....gGGkkGGg........",
    "...ggGGGGgpp........",
    "....gggggpppp.......",
    "......pppqppp.......",
    "......ppq..pp.......",
    ".....pppq..ppp......",
    ".....ppp...ppp......",
    ".....ppp...ppp......",
    ".....bbb...bbb......",
    "....bbbb...bbbb.....",
};
inline constexpr Ink kBassistInks[] = {{'h', {30, 26, 34}},  {'H', {70, 62, 80}},   {'j', {40, 130, 140}},
                                       {'J', {90, 200, 210}}, {'g', {230, 150, 30}}, {'G', {255, 210, 90}},
                                       {'p', {30, 30, 36}},  {'q', {20, 20, 26}}};

// The one who sings, and the stand of the microphone.
inline constexpr const char *const kSinger[] = {
    ".....hhhhhh.....",
    "....hhHHHHhh....",
    "....hhsssshh....",
    "....hhksskhh....",
    "...hhhssxmmh....",
    "...hh.sSxmms....",
    "....jjjjj.mss...",
    "...jjJJJjjjss...",
    "...jjjJJjjj.....",
    "..jj.jjjj...m...",
    "..ss.jjjj...m...",
    "...ssjjjj...m...",
    ".....yyyy...m...",
    "....pppppp..m...",
    "....pppqpp..m...",
    "....pp..pp..m...",
    "...ppp..qpp.m...",
    "...pp....pp.m...",
    "...pp....pp.m...",
    "...bb....bb.m...",
    "..bbb....bbmmm..",
};
inline constexpr Ink kSingerInks[] = {{'h', {240, 220, 120}}, {'H', {255, 246, 190}}, {'j', {150, 40, 170}},
                                      {'J', {220, 100, 240}}, {'p', {20, 20, 26}},    {'q', {12, 12, 18}}};

// The drums and who plays them. The arms and the sticks are not here: they strike in turn (Stage::draw_drums). c C the
// cymbals, r R the drums, d their hoops.
inline constexpr const char *const kDrums[] = {
    "..............hhhhh...............",
    ".............hHHHHHh..............",
    ".............hssssshh.............",
    ".............skssksh..............",
    "..CCCCC......ssssss.......CCCCC...",
    ".ccccccc......sSSs.......ccccccc..",
    "....m.......jjjjjjjj........m.....",
    "....m......jjjjjjjjjj.......m.....",
    "....m......jj.jjjj.jj.......m.....",
    "....m.dddddd..jjjj..dddddd..m.....",
    "....m.rRRRRr..jjjj..rRRRRr..m.....",
    "....m.rRRRRrddddddddrRRRRr..m.....",
    "..dddddddr.dRRRRRRRRd.rddddddd....",
    "..rRRRRRr.dRRddddddRRd.rRRRRRr....",
    "..rRRRRRr.dRddddddddRd.rRRRRRr....",
    "..rRRRRRr.dRdddyydddRd.rRRRRRr....",
    "..rRRRRRr.dRddyyyyddRd.rRRRRRr....",
    "..rrrrrrr.dRdddyydddRd.rrrrrrr....",
    "..m.....m.dRRddddddRRd.m.....m....",
    "..m.....m..dRRRRRRRRd..m.....m....",
    ".mm.....mm..dddddddd..mm.....mm...",
};
inline constexpr Ink kDrumsInks[] = {{'h', {80, 50, 30}},   {'H', {140, 90, 50}},   {'j', {230, 230, 224}},
                                     {'r', {170, 24, 40}},  {'R', {236, 60, 70}},   {'c', {214, 176, 60}},
                                     {'C', {255, 230, 130}}, {'d', {240, 236, 224}}};
inline constexpr Rgb kDrummerArm(240, 190, 150), kStick(240, 226, 190), kCrash(255, 230, 150);

template<size_t N> constexpr Inks band_inks(const Ink (&own)[N]) { return change_inks(make_inks(kBandInks), own); }

inline constexpr Musician kGuitar = {drawing(kGuitarist), 7, 1, band_inks(kGuitaristInks)};
inline constexpr Musician kBass = {drawing(kBassist), 6, -1, band_inks(kBassistInks)};
inline constexpr Musician kVoice = {drawing(kSinger), 6, 1, band_inks(kSingerInks)};
inline constexpr Musician kDrummer = {drawing(kDrums), 0, 0, band_inks(kDrumsInks)};

// Every letter of a drawing is in the inks of the band or in its own.
template<size_t H, size_t N> constexpr bool rows_of_band(const char *const (&rows)[H], const Ink (&own)[N]) {
  Ink all[std::size(kBandInks) + N] = {};
  for (size_t i = 0; i < std::size(kBandInks); i++)
    all[i] = kBandInks[i];
  for (size_t i = 0; i < N; i++)
    all[std::size(kBandInks) + i] = own[i];
  return rows_even(rows) && rows_inked(rows, all);
}
static_assert(rows_of_band(kGuitarist, kGuitaristInks), "kGuitarist: uneven rows, or a letter without a colour");
static_assert(rows_of_band(kBassist, kBassistInks), "kBassist: uneven rows, or a letter without a colour");
static_assert(rows_of_band(kSinger, kSingerInks), "kSinger: uneven rows, or a letter without a colour");
static_assert(rows_of_band(kDrums, kDrumsInks), "kDrums: uneven rows, or a letter without a colour");

// The crowd: far, near, and what the stage lights on their heads.
inline constexpr Rgb kCrowdFar(58, 42, 82), kCrowdNear(22, 16, 34), kCrowdLight(255, 150, 110);
// The jets of fire on both sides of the stage while the power is on: at their foot, above.
inline constexpr Rgb kJetFoot(255, 240, 170), kJetTip(255, 130, 30);

// ======================= the places =======================

enum Place { CLUB, ARENA, FESTIVAL };
inline constexpr int kPlaces = 3;

struct PlaceArt {
  Rgb ink;       // the words
  Rgb lamps[3];  // the beams, in turn
};
inline constexpr PlaceArt kPlaceArt[kPlaces] = {
    {{255, 150, 60}, {{255, 120, 40}, {255, 60, 90}, {255, 200, 90}}},    // club
    {{120, 200, 255}, {{70, 130, 255}, {230, 60, 255}, {60, 240, 230}}},  // arena
    {{255, 210, 90}, {{255, 220, 120}, {255, 110, 160}, {120, 255, 170}}}, // festival
};
inline constexpr Rgb kLampHood(30, 30, 36);

// The club: bricks, a wooden floor, a neon sign.
inline constexpr Rgb kBrick(74, 34, 28), kMortar(26, 14, 14), kClubFloor(40, 24, 18), kClubJoint(26, 16, 12);
inline constexpr Rgb kNeon(255, 60, 120), kNeonHaze(255, 50, 110);
inline constexpr const char *const kNeonSign[] = {
    "...##",
    "..##.",
    ".####",
    "..##.",
    ".##..",
    ".#...",
};
inline constexpr Ink kNeonInks[] = {{'#', {90, 230, 255}}};
DRAWING_CHECK(kNeonSign, kNeonInks);

// The arena: a dark hall, its panels, its truss, the bars of light that go with the music (low, high, high with the
// power).
inline constexpr Rgb kHall(8, 8, 18), kPanel(30, 32, 46), kArenaFloor(26, 26, 38), kTruss(70, 74, 90);
inline constexpr Rgb kBarLow(40, 70, 200), kBarHigh(255, 60, 190), kBarPower(60, 240, 255);

// The festival: an evening sky from its top to its horizon (the row where a colour is whole), hills, the sun, stars.
struct SkyStop {
  int row;
  Rgb color;
};
inline constexpr SkyStop kSky[] = {{0, {44, 22, 90}}, {24, {214, 75, 108}}, {30, {255, 170, 80}}, {48, {255, 170, 80}}};
inline constexpr Rgb kHill(38, 22, 56), kField(54, 36, 30), kSun(255, 226, 150), kStar(220, 200, 255);
// The mast on each side of its stage, one over the other.
inline constexpr const char *const kMast[] = {
    "#..#",
    ".##.",
    ".##.",
    ".##.",
    ".##.",
    "#..#",
};
inline constexpr Ink kMastInks[] = {{'#', {60, 40, 60}}};
DRAWING_CHECK(kMast, kMastInks);

// ======================= the songs =======================
// Capitals, digits and ! + - : . , / %. A title of 23 letters at most, a band of 34.

struct Title {
  const char *song, *band;
};
inline constexpr Title kTitles[] = {
    {"SIX VOLT HEART", "THE BLOWN LAMPS"}, {"LOUD AS NOON", "VELVET OWLS"},   {"PAPER THUNDER", "TIN COMET"},
    {"BURNT SOLDER", "THE BLOWN LAMPS"},   {"COLD PIZZA BLUES", "BIG BASIN"}, {"MISSED MY TRAM", "VELVET OWLS"},
};
inline constexpr const char *kPlayedBy = "AS PLAYED BY ", *kCheer = "YOU ROCK";
inline constexpr const char *kStreak = " NOTES", *kBest = "%  BEST ";

// What is written: the score, a shadow around every word, the multiplier and the lamps of the streak, on and off.
inline constexpr Rgb kInk(255, 255, 255), kShadow(6, 6, 12), kLit(255, 200, 60), kUnlit(50, 46, 60);
inline constexpr Rgb kLine(236, 236, 240), kScore(130, 255, 140), kCall(255, 240, 150);
// The needle's dial, and the stars of the result.
inline constexpr Rgb kDial[3] = {{230, 40, 40}, {250, 210, 40}, {50, 220, 80}};
inline constexpr Rgb kStarOn(255, 214, 50), kStarOff(50, 50, 60);

}  // namespace fretboard
}  // namespace megazillo
