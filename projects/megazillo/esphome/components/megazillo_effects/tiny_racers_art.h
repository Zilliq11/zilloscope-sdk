#pragma once
// The drawings of the tiny racers (tiny_racers.cpp), the colours of the drivers and of the places, and the roads. No
// code here: this file is the one to retouch by hand. A vehicle is rows of letters, one letter per pixel, '.'
// transparent: change its letters, or add and remove whole rows and columns (every row of a drawing has the same
// length). A road is a list of points, a colour a line of the tables. The build stops, and names the drawing or the
// road, when something does not fit. The things that lie on the tables are drawn by the code, tiny_racers_places.cpp.
// AFTER A CHANGE OF A ROAD, CHOOSE THE RACES AGAIN: see tiny_racers_draws.h. The other changes ask for nothing.
#include "drawing.h"

namespace megazillo {
namespace tiny_racers {

using zilloscope::Rgb;

// ======================= the drivers =======================

// Their names, as the end of a race writes them, in capitals; their colours: the letters P, Q and R of the vehicles,
// from the shade to the light. The points and the words take the light one.
struct Driver {
  const char *name;
  Rgb shade, body, light;
};
inline constexpr Driver kDrivers[] = {
    {"RED", {130, 12, 20}, {222, 30, 36}, {255, 96, 80}},
    {"BLUE", {12, 40, 130}, {30, 90, 230}, {90, 160, 255}},
    {"YELLOW", {150, 100, 0}, {244, 186, 20}, {255, 232, 90}},
    {"GREEN", {10, 84, 40}, {30, 170, 70}, {120, 236, 120}},
};

// ======================= the vehicles =======================

inline constexpr Ink kVehicleInks[] = {
    // the driver's own colours: those of kDrivers, whatever is written here
    {'P', {}},
    {'Q', {}},
    {'R', {}},
    // tyres and outlines, and their light side
    {'T', {16, 16, 20}},
    {'U', {74, 74, 86}},
    // holes; metal
    {'K', {18, 14, 24}},
    {'S', {150, 156, 170}},
    // windows, from the shade to the light
    {'G', {30, 44, 74}},
    {'H', {70, 110, 160}},
    {'I', {170, 214, 240}},
    // white, and the same in the shade
    {'W', {250, 250, 245}},
    {'n', {214, 204, 186}},
    // lamps, in front and behind
    {'Y', {255, 236, 130}},
    {'e', {255, 50, 40}},
    // the wood of the boat, from the shade to the light
    {'v', {120, 70, 34}},
    {'w', {170, 108, 56}},
    {'x', {212, 150, 88}},
};

// Every vehicle looks to the right, seen from above, lit from the top. It is shown smaller than drawn, 17 pixels for
// its whole width, turned as the road goes; large at the end of a race.

// The breakfast and the billiards: a coupe with two white stripes.
inline constexpr const char *kCoupe[] = {
    "....UUUUUT..........UUUUUT....",
    "....RRRRRRRRRRRRRRRRRRRRRR....",
    "..RRRRRRRRRRRRRRRRRRRRRRRRRR..",
    ".eRRRRRRRRRRGGGGGGRHRRRRRRRRY.",
    ".eRRRRRRHGRRRRRRRRRHHHHHRRRRY.",
    "RRRRRRRRHGRRRRRRRRRHHHHHRRRRRR",
    "QRQRQRQRHGRRRRRRRRRHHHHHQRQRQR",
    "WWWWWWWWHGRWWWWWWWWHHHHHWWWWWW",
    "WWWWWWWWHGRWWWWWWWWHGHGHWWWWWW",
    "QQQQQQQQHGRRRRRRRRRGHGHGQQQQQQ",
    "PQPQPQPQGGRRRRRRRRRHGHGHPQPQPQ",
    ".eQPQPQPGGRRRRRRRRRGGGGGQPQPY.",
    ".ePPPPPPPPQQGGGGGGQQQPPPPPPPY.",
    "..PPPPPPPPPPPPPPPPPPPPPPPPPP..",
    "....PPPPPPPPPPPPPPPPPPPPPP....",
    "....TTTTTT..........TTTTTT....",
};
DRAWING_CHECK(kCoupe, kVehicleInks);

// The desk: a racing car with open wheels.
inline constexpr const char *kOpenWheels[] = {
    "...UUUUUUT....................",
    "...UTTTTTT..........UUUUUUT...",
    "RRQUTTTTTT..........UTTTTTT...",
    "RQQTTTUTTT..........TTTUTTTRRQ",
    "RQP...URRRRRRRRR...........RQQ",
    "RQP..RQQQQQQQQQRQ..........RQP",
    "RQP..RQQQQQQQKKRRRRRRRR....RQP",
    "RQP..RWWWWWWKWYKRRRRRRRRRRRRRP",
    "RQP..RWWWWWWKYYKRRRRRRRRRRRRRP",
    "RQP..QQQQQQQQKKQRQRQRQ.....RQP",
    "QQP..RQQQQQQQQQQP..........RQP",
    "RQP...UPPPPPPPPP...........QQP",
    "QQPUUUUUUT..........UUUUUUTQPP",
    "QPPUTTTTTT..........UTTTTTT...",
    "...UTTTTTT..........TTTTTTT...",
    "...TTTTTTT....................",
};
DRAWING_CHECK(kOpenWheels, kVehicleInks);

// The workbench: a buggy, its cage and its spare wheel.
inline constexpr const char *kBuggy[] = {
    "..UUUUUUUT..........UUUUUUUT..",
    "..UUTUTUTU..........UUTUTUTU..",
    "..UTTTTTTT..........UTTTTTTT..",
    "..TTRRRRRRRRRRRRRRRRRRRRRRTT..",
    "...RRRRRRSGGGGGGGGSIIHRRRRRY..",
    "..RSSSSTRGSKKKKKKSKIHGRRRRRY..",
    "..RSTTTTRGKSSKKSSKKIHGRRRRRR..",
    "..RSTTTSRGKKKSSKKKKIHGRWWWRY..",
    "..QSTTTSQGKKKSSKKKKIHGQWWWQY..",
    "..QTTTTSQKKSSKKSSKKHHGQQQQQQ..",
    "..PTSSSSPGSKKKKKKSKIHGPQPQPY..",
    "...PPPPPPSKKKKKKKKSGGGPPPPPY..",
    "..UUPPPPPPPPPPPPPPPPPPPPPPUT..",
    "..UUTUTUTU..........UUTUTUTU..",
    "..UTTTTTTT..........UTTTTTTT..",
    "..TTTTTTTT..........TTTTTTTT..",
};
DRAWING_CHECK(kBuggy, kVehicleInks);

// The bath: a motorboat, its wooden deck and its two seats.
inline constexpr const char *kMotorboat[] = {
    "..............................",
    "................R.............",
    "........QRQRQRQRQRQR..........",
    "QQQQQQQQQQQQQQQHQQQQQQ........",
    "QQQQQQQQQQQQQQQHHHQQQQQQQ.....",
    "QQwwwwwwwwWwwwwHHHHQQQQQQQ....",
    "UTwnnWwwwWnnwwwHHHHQQQQQQQQQ..",
    "UTwnWWwwwWnnwwwHHHHWWWWWWWQQQ.",
    "UTwnWWwwwWnnwwwHHHHWWWWWWWQQQQ",
    "TTwWWWwvwnnnwvwGHGHQQQQQQQQQ..",
    "QQvwvwvwvwnwvwvHGHGQQQQQQQQ...",
    "QPQPQPQPQPQPQPQGHPQPQPQPQP....",
    "PQPQPQPQPQPQPQPQPQPQPQPQP.....",
    "QPQPQPQPQPQPQPQPQPQPQ.........",
    "..............................",
    "..............................",
};
DRAWING_CHECK(kMotorboat, kVehicleInks);

// The pond: an airboat, its large fan behind (the code makes it turn).
inline constexpr const char *kAirboat[] = {
    "..............................",
    ".T............................",
    "TTT...........................",
    "TUU.RRRRRRRRRRRRRRRRRRRR......",
    "TUTRRRRRRRRRRRRRRRRRRQQQR.....",
    "TUTRRRRRRRRRRRRRRRRRQQQQQQQ...",
    "TUTRRRRRRRTRRRRRRRRRQQQQQQQQQQ",
    "TUTUUTRRRTUTRRRRRRWRQQQQQQQQQQ",
    "TUTUTURRRTUTRRRRRWWnQQQWWWWWWQ",
    "TUTUTURRRTUTRRRRRWWnQQQWWWWWWQ",
    "TUTTUURRRTUTRRRRRRnQPQPQPQPQPQ",
    "TUTPQPQQQQTQQQQQQQQPQPQPQPQPQP",
    "UUTPPPPPPPPPPPPPPPPPPQPQPQP...",
    "TUTPPPPPPPPPPPPPPPPPQPQPP.....",
    "UUT.PPPPPPPPPPPPPPPPPPPP......",
    "TTT...........................",
    ".T............................",
    "..............................",
};
DRAWING_CHECK(kAirboat, kVehicleInks);

// The bedroom: a paper plane, one wing in the light and the other in the shade of the fold.
inline constexpr const char *kPaperPlane[] = {
    ".R............................",
    ".RRR..........................",
    ".RRRRRR.......................",
    "..RRRRRRR.....................",
    "..RRRRRRRRRR..................",
    "..RRRRRRRRRRRR................",
    "..RRRRRRRRRRRRRRR.............",
    "..RRRRRRRRRRRRRRRRR...........",
    "..RRRRRRRRRRRRRRRRRRR.........",
    "..WRRRRRRRRRRRRRRRRRRRRR......",
    "..WWWWWWWWWWWRRRRRRRRRRRRR....",
    "..WRWRWRWRWRWRWRWRWRWRWRRRRRR.",
    "..PPPPPPPPPPPPPPPPPPPPPPPPPPPP",
    "..PPPPPPPPPPPPPPQQQQQQQQQQQ...",
    "...QQQQQQQQQQQQQQQQQQPPQQ.....",
    "..QQQQQQQQQQQQQQQQPPPQ........",
    "..QQQQQQQQQQQQQPPPQQ..........",
    "..QQQQQQQQQPPPPQQ.............",
    "..QQQQQQPPPQQQQ...............",
    "..QQQPPPQQQQ..................",
    "..QPPQQQQQ....................",
    ".PQPQPQ.......................",
    ".QPQP.........................",
    "..............................",
};
DRAWING_CHECK(kPaperPlane, kVehicleInks);

// The garden: a plane with a propeller (the code makes it turn).
inline constexpr const char *kPropellerPlane[] = {
    "...............TRRRRT.........",
    "..............TRRRRRRT........",
    ".............TRRRWWWRRT.......",
    ".............TRRWWWWWRT.......",
    ".............TRRWeeeWRT.......",
    ".............TRRWeeeWRT.......",
    ".............TRRWWWWWRT.......",
    ".............TRRRWWWRRT.......",
    "..TTT........TRRRRQRRRT.......",
    ".TRRRT.......TRRRRQRRRT.......",
    "TRRRRRTTTTTTTTRRRRQRRRTTTT....",
    "TRRRRRRRRRRRRRRRRRRRRRRRRRT...",
    "TRRRRRRRRRRRIIIRRRRRRRRRRSRT..",
    "TRRRRRRRRRRIHHHGRRRRRRRRSTTRT.",
    "TRQWWWWWWWWIHHHGQRQRQRQRSTSYYT",
    "TQQWWWWWWWWIHHHGQQQQQQQQSTSYYT",
    "TQPQPQPQPQPIHHHGPQPQPQPQTTSQT.",
    "TPQPPPPPPPPPGGGPPPPPPPPPPSPT..",
    "TPPPPPPPPPPPPPPPPPPPPPPPPPT...",
    "TPPPPPTTTTTTTTQQRRQQQQTTTT....",
    ".TPPPT.......TPQRRQQPQT.......",
    "..TTT........TQPRWWWQPT.......",
    ".............TPQWWWWWQT.......",
    ".............TPPWeeeWPT.......",
    ".............TPPWeeeWPT.......",
    ".............TPPWWWWWPT.......",
    ".............TPPRWWWPPT.......",
    ".............TPPPQPPPPT.......",
    "..............TPPPPPPT........",
    "...............TPPPPT.........",
};
DRAWING_CHECK(kPropellerPlane, kVehicleInks);

// ======================= the roads =======================

// The points that a road goes through, on a table of 600 x 200 pixels, in the order of the race; it closes by itself,
// and starts at the first one. It is 42 pixels wide: keep the points 34 pixels from the sides of the table, and two
// parts of the road 55 pixels from each other, middle to middle. A race also shows it mirrored, or upside down.
struct RoadPoint {
  int16_t x, y;
};

inline constexpr RoadPoint kBreakfastRoad[] = {
    {110, 38}, {200, 34}, {270, 62}, {345, 40}, {450, 34}, {540, 48}, {566, 104}, {530, 160}, {440, 166}, {392, 132},
    {330, 134}, {270, 166}, {170, 164}, {132, 124}, {70, 138}, {34, 100}, {54, 54},
};
inline constexpr RoadPoint kDeskRoad[] = {
    {90, 164}, {38, 130}, {40, 64}, {100, 34}, {180, 44}, {226, 92}, {290, 104}, {330, 60}, {400, 34}, {520, 36},
    {566, 80}, {552, 146}, {480, 168}, {400, 148}, {330, 162}, {200, 166},
};
inline constexpr RoadPoint kWorkbenchRoad[] = {
    {120, 36}, {230, 38}, {300, 78}, {370, 82}, {430, 46}, {510, 36}, {566, 86}, {544, 150}, {470, 168}, {390, 144},
    {300, 142}, {230, 168}, {110, 166}, {40, 134}, {44, 64},
};
inline constexpr RoadPoint kBilliardsRoad[] = {
    {100, 44}, {300, 40}, {500, 44}, {552, 100}, {500, 156}, {410, 146}, {370, 100}, {300, 92}, {240, 118},
    {200, 156}, {100, 158}, {46, 100},
};
inline constexpr RoadPoint kBathRoad[] = {
    {130, 40}, {220, 60}, {300, 38}, {420, 40}, {520, 52}, {556, 104}, {500, 156}, {400, 150}, {320, 116}, {250, 128},
    {190, 160}, {90, 156}, {44, 98}, {70, 50},
};
inline constexpr RoadPoint kPondRoad[] = {
    {100, 40}, {190, 60}, {270, 38}, {380, 40}, {440, 84}, {520, 60}, {566, 104}, {520, 160}, {420, 164}, {350, 128},
    {270, 150}, {180, 166}, {80, 158}, {40, 100},
};
inline constexpr RoadPoint kBedroomRoad[] = {
    {110, 36}, {250, 48}, {340, 36}, {480, 38}, {560, 80}, {540, 150}, {450, 166}, {390, 112}, {310, 104}, {250, 158},
    {130, 164}, {44, 130}, {46, 66},
};
inline constexpr RoadPoint kGardenRoad[] = {
    {90, 50}, {180, 34}, {300, 44}, {380, 90}, {460, 60}, {540, 44}, {566, 110}, {510, 164}, {380, 164}, {290, 132},
    {200, 112}, {140, 160}, {60, 150}, {34, 96},
};

inline constexpr int kMostRoadPoints = 20;
template<size_t N> constexpr bool road_fits(const RoadPoint (&road)[N]) {
  for (size_t i = 0; i < N; i++)
    if (road[i].x < 34 || road[i].x > 566 || road[i].y < 34 || road[i].y > 168)
      return false;
  return N >= 5 && N <= size_t(kMostRoadPoints);
}
#define ROAD_CHECK(road) static_assert(road_fits(road), #road ": a point too near a side, or not 5 to 20 points")
ROAD_CHECK(kBreakfastRoad);
ROAD_CHECK(kDeskRoad);
ROAD_CHECK(kWorkbenchRoad);
ROAD_CHECK(kBilliardsRoad);
ROAD_CHECK(kBathRoad);
ROAD_CHECK(kPondRoad);
ROAD_CHECK(kBedroomRoad);
ROAD_CHECK(kGardenRoad);

// ======================= the places =======================

// The colours of each surface.

// A checked cloth: its three tones, and the white that the road is laid with.
inline constexpr struct {
  Rgb white, stripe, cross, road;
} kBreakfastColors = {{250, 246, 238}, {236, 150, 150}, {206, 60, 66}, {255, 252, 244}};

// A desk of dark wood; the road is squared paper with a kerb, red then white.
inline constexpr struct {
  Rgb wood, grain, paper, squares, kerb, kerb_white;
} kDeskColors = {{128, 74, 40}, {84, 44, 24}, {244, 246, 250}, {178, 206, 236}, {230, 50, 50}, {250, 250, 250}};

// Planks, the gap between two of them, their nails; the dashes painted along the road.
inline constexpr struct {
  Rgb wood, grain, gap, nail, paint;
} kWorkbenchColors = {{214, 166, 108}, {170, 120, 70}, {80, 54, 30}, {90, 90, 100}, {255, 226, 60}};

// The cloth, the chalk along the road; the sides of the table: their edge, their wood.
inline constexpr struct {
  Rgb cloth, chalk, cushion, wood, grain;
} kBilliardsColors = {{18, 122, 74}, {226, 240, 232}, {10, 80, 46}, {150, 76, 34}, {100, 44, 20}};

// The water, from the deep to the light, and lighter where the race goes; the side of the bath.
inline constexpr struct {
  Rgb deep, light, road, enamel;
} kBathColors = {{20, 120, 190}, {70, 190, 226}, {120, 220, 244}, {246, 250, 252}};

// The same for the pond, with its banks: the sand, the grass.
inline constexpr struct {
  Rgb deep, light, road, sand, grass, grass_light;
} kPondColors = {{18, 74, 84}, {50, 140, 124}, {90, 190, 160}, {196, 170, 110}, {60, 130, 50}, {110, 180, 70}};

// The floor, the gap between two boards; the rug: its stars, its two borders from the outside.
inline constexpr struct {
  Rgb wood, grain, gap, rug, star, border, inner_border;
} kBedroomColors = {{222, 170, 112}, {190, 136, 84},  {150, 100, 60}, {70, 84, 160},
                    {255, 226, 110}, {250, 240, 220}, {240, 130, 150}};

// The lawn, in two tones as it was mown; the daisies.
inline constexpr struct {
  Rgb grass, mown, petal, heart;
} kGardenColors = {{92, 172, 66}, {74, 150, 56}, {255, 255, 255}, {255, 210, 60}};

// What each place is called, in capitals, and the colour of its name; what is spilt on the road (a puddle that makes
// the vehicles spin: juice, ink, oil, chalk, foam, weeds, a cloud); the balls, buoys or cereals along the road, in turn
// (none: the road has its own edges).
struct PlaceColors {
  const char *name;
  Rgb ink, spill;
  Rgb marks[4];
  int mark_count;
};
inline constexpr PlaceColors kPlaceColors[] = {
    {"BREAKFAST", {255, 90, 80}, {255, 170, 40}, {{240, 170, 60}, {226, 110, 50}, {214, 150, 90}}, 3},
    {"THE DESK", {90, 190, 255}, {30, 40, 120}, {}, 0},
    {"THE WORKBENCH", {255, 200, 60}, {30, 26, 34}, {}, 0},
    {"BILLIARDS", {130, 255, 150}, {120, 190, 236}, {}, 0},
    {"THE BATH", {120, 236, 255}, {240, 250, 255}, {{250, 250, 250}, {250, 70, 60}}, 2},
    {"THE POND", {150, 240, 130}, {96, 170, 60}, {{250, 250, 240}, {255, 140, 30}}, 2},
    {"THE BEDROOM", {255, 160, 220}, {244, 248, 255},
     {{250, 70, 80}, {255, 210, 50}, {80, 160, 255}, {250, 130, 210}}, 4},
    {"THE GARDEN", {255, 230, 90}, {244, 248, 255},
     {{250, 70, 80}, {255, 210, 50}, {80, 160, 255}, {250, 130, 210}}, 4},
};

}  // namespace tiny_racers
}  // namespace megazillo
