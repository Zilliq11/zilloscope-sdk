#pragma once
// The lands of the train effect (train.cpp): the small drawings of the scenery, the bridges, and what each land is
// made of; the trains are in train_art.h. Drawings are rows of letters, one letter per pixel, '.' transparent. To
// change one, change its letters (or add and remove whole rows and columns: every row of a drawing has the same length;
// a bridge keeps its size). The build stops, and names the drawing, when something does not fit.
// The colours are those of noon: the code gives them the light of the hour, and the haze of what is far. The trees, the
// houses and all that is seen at several distances are drawn by the code, to the size of their distance.
#include "drawing.h"

namespace megazillo {
namespace train {

using zilloscope::Rgb;

// ======================= in the fields and on the water =======================

inline constexpr Ink kSceneryInks[] = {
    {'w', {240, 240, 236}},  // wool, sails
    {'k', {30, 26, 30}},     // legs, patches
    {'y', {176, 124, 40}},   // straw
    {'Y', {250, 214, 110}},
    {'o', {226, 130, 50}},   // the shade of a sail, the heart of a bale
    {'b', {90, 60, 44}},     // a hull
};

inline constexpr const char *kCow[] = {
    "..kww.",
    "wkkwkk",
    "k..k..",
};
inline constexpr const char *kSheep[] = {
    "www.",
    "wwwk",
};
inline constexpr const char *kBale[] = {
    ".yyY.",
    "yYYYy",
    "yYoYy",
    "yyyyy",
    ".yyy.",
};
// A sailing boat, near then far.
inline constexpr const char *kNearBoat[] = {
    "....w....",
    "...ww....",
    "..www....",
    "..wwwo...",
    ".wwwwoo..",
    ".wwwwooo.",
    "....b....",
    ".bbbbbbb.",
    "..bbbbb..",
};
inline constexpr const char *kFarBoat[] = {
    "..w..",
    ".ww..",
    ".wwo.",
    "wwwoo",
    ".bbb.",
};

// ======================= the bridges =======================

// What carries the rails, from under the sleepers to the bottom of the display: a tile of 40 columns that repeats, and
// 15 rows. '.' is open: one sees the valley, or the land. a to d: its colours.
inline constexpr int kBridgeWidth = 40, kBridgeRows = 15;

// Arches of stone.
inline constexpr Ink kStoneInks[] = {
    {'a', {220, 206, 180}},
    {'b', {188, 168, 142}},
    {'c', {146, 128, 108}},
    {'d', {160, 142, 122}},
};
inline constexpr const char *kStone[] = {
    "cddbbbbbcbbbbbbbcbbbbbbbcbbbbbbbcbbbbbdd",
    "cccccccccccccccccccccccccccccccccccccccc",
    "cddbbbbbcbbbbbbbcbbbbbbbcbbbbbbbcbbbbbdd",
    "dddbcbbbbbbbcbbbbbbbcbbbbbbbcbbbbbbbcbdd",
    "dddbcbbbbbbbcbbb.........bbbcbbbbbbbcbdd",
    "cccccccccccccc.............ccccccccccccc",
    "dddbcbbbbbbbc...............cbbbbbbbcbdd",
    "cddbbbbbcbbb.................bbbcbbbbbdd",
    "cddbbbbbcbb...................bbcbbbbbdd",
    "cccccccccc.....................ccccccccc",
    "cddbbbbbc.......................cbbbbbdd",
    "dddbcbbb.........................bbbcbdd",
    "dddbcbb...........................bbcbdd",
    "cccccc.............................ccccc",
    "dddbcb.............................bcbdd",
};

// A viaduct of concrete.
inline constexpr Ink kConcreteInks[] = {
    {'a', {226, 228, 232}},
    {'b', {186, 190, 198}},
    {'c', {128, 134, 146}},
    {'d', {150, 156, 168}},
};
inline constexpr const char *kConcrete[] = {
    "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
    "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
    "cccccccccccccccccccccccccccccccccccccccc",
    "................bbbbddddd...............",
    ".................bbbdddd................",
    ".................bbbdddd................",
    "..................bbddd.................",
    "..................bbddd.................",
    "..................bbddd.................",
    "..................bbddd.................",
    "..................bbddd.................",
    "..................bbddd.................",
    "..................bbddd.................",
    "..................bbddd.................",
    "..................bbddd.................",
};

// A wooden trestle.
inline constexpr Ink kTrestleInks[] = {
    {'a', {196, 140, 88}},
    {'b', {146, 96, 58}},
    {'c', {102, 64, 42}},
};
inline constexpr const char *kTrestle[] = {
    "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
    "cccccccccccccccccccccccccccccccccccccccc",
    "bbc.................bbc.................",
    "bb..cc...........cc.bb..cc...........cc.",
    "bb....cc.......cc...bb....cc.......cc...",
    "bb......cc...cc.....bb......cc...cc.....",
    "bb.........c........bb.........c........",
    "bb......cc...cc.....bb......cc...cc.....",
    "bb....cc.......cc...bb....cc.......cc...",
    "bb..cc...........cc.bb..cc...........cc.",
    "bbaaaaaaaaaaaaaaaaaabbaaaaaaaaaaaaaaaaaa",
    "bbc.................bbc.................",
    "bb..cc...........cc.bb..cc...........cc.",
    "bb....cc.......cc...bb....cc.......cc...",
    "bb......cc...cc.....bb......cc...cc.....",
};

// Iron girders on stone piers.
inline constexpr Ink kGirderInks[] = {
    {'a', {196, 92, 70}},
    {'b', {150, 62, 50}},
    {'c', {104, 42, 40}},
    {'d', {150, 150, 156}},
};
inline constexpr const char *kGirder[] = {
    "bc.......cbc.......cbc.......cbc.......c",
    "b.c.....c.b.c.....c.b.c.....c.b.c.....c.",
    "b..c...c..b..c...c..b..c...c..b..c...c..",
    "b...c.c...b...c.c...b...c.c...b...c.c...",
    "b....c....b....c....b....c....b....c....",
    "b...c.c...b...c.c...b...c.c...b...c.c...",
    "b..c...c..b..c...c..b..c...c..b..c...c..",
    "b.c.....c.b.c.....c.b.c.....c.b.c.....c.",
    "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
    ".................ddddddd................",
    ".................ddddddd................",
    ".................ddddddd................",
    ".................ddddddd................",
    ".................ddddddd................",
    ".................ddddddd................",
};

struct Bridge {
  const char *const *rows;
  Inks inks;
};
inline constexpr Bridge kStoneBridge = {kStone, make_inks(kStoneInks)};
inline constexpr Bridge kConcreteBridge = {kConcrete, make_inks(kConcreteInks)};
inline constexpr Bridge kTrestleBridge = {kTrestle, make_inks(kTrestleInks)};
inline constexpr Bridge kGirderBridge = {kGirder, make_inks(kGirderInks)};

// ======================= the ground =======================

// What may stand on the ground.
enum class Thing : uint8_t {
  NOTHING, TREE, CHERRY, POPLARS, PINE, SNOW_PINE, HOUSE, CABIN, BARN, CHURCH, PAGODA, SILOS, TURBINE, PUMP,
  WATER_TOWER, LIGHTHOUSE, BOAT, COWS, SHEEP, BALES, CACTUS, BUSH, ROCK,
};
// Out of a hundred places, those up to this one have the thing.
struct Chance {
  int up_to;
  Thing thing;
};

// The kinds of ground, each a stretch of a land: plots (fields, with an edge and perhaps furrows), grain (small
// patches) or water (its colour, then the two of its shore).
enum class Cover : uint8_t { PLOTS, GRAIN, WATER };
inline constexpr Rgb kFlooded = {0, 0, 0};  // as the colour of a plot: a flooded one, that mirrors the sky
struct Kind {
  Cover cover;
  int size;      // of a plot or of a patch
  int furrows;   // how far apart, 0 for none
  Rgb edge;      // of a plot
  int colors;
  Rgb color[10];
  Chance things[8];  // the last one goes up to 100
};

inline constexpr Kind kFields = {
    Cover::PLOTS, 170, 7, {52, 92, 46}, 8,
    {{206, 176, 74}, {98, 150, 58}, {70, 124, 50}, {142, 104, 66}, {224, 200, 60}, {120, 168, 70}, {86, 140, 62},
     {176, 150, 84}},
    {{50, Thing::TREE}, {60, Thing::POPLARS}, {66, Thing::COWS}, {71, Thing::SHEEP}, {77, Thing::BALES},
     {94, Thing::NOTHING}, {100, Thing::TURBINE}}};
// The fields again, and two of lavender.
inline constexpr Kind kVillage = {
    Cover::PLOTS, 150, 7, {52, 92, 46}, 10,
    {{206, 176, 74}, {98, 150, 58}, {70, 124, 50}, {142, 104, 66}, {224, 200, 60}, {120, 168, 70}, {86, 140, 62},
     {176, 150, 84}, {140, 92, 170}, {150, 100, 180}},
    {{5, Thing::CHURCH}, {36, Thing::HOUSE}, {60, Thing::TREE}, {68, Thing::POPLARS}, {100, Thing::NOTHING}}};
inline constexpr Kind kForest = {
    Cover::GRAIN, 3, 0, {}, 4, {{78, 124, 58}, {68, 112, 54}, {86, 130, 60}, {62, 104, 52}},
    {{80, Thing::PINE}, {100, Thing::TREE}}};
inline constexpr Kind kSea = {
    Cover::WATER, 0, 0, {}, 3, {{26, 84, 120}, {226, 204, 150}, {200, 176, 120}},
    {{44, Thing::BOAT}, {90, Thing::NOTHING}, {100, Thing::LIGHTHOUSE}}};
inline constexpr Kind kPaddy = {
    Cover::PLOTS, 84, 6, {92, 112, 58}, 5, {kFlooded, {96, 158, 84}, kFlooded, {128, 176, 92}, {110, 164, 86}},
    {{34, Thing::CHERRY}, {46, Thing::HOUSE}, {50, Thing::PAGODA}, {60, Thing::TREE}, {100, Thing::NOTHING}}};
inline constexpr Kind kTea = {
    Cover::PLOTS, 230, 5, {140, 120, 84}, 3, {{60, 132, 66}, {72, 146, 68}, {52, 120, 62}},
    {{48, Thing::CHERRY}, {56, Thing::PAGODA}, {66, Thing::HOUSE}, {76, Thing::PINE}, {100, Thing::NOTHING}}};
inline constexpr Kind kWheat = {
    Cover::PLOTS, 420, 9, {160, 130, 66}, 5,
    {{226, 184, 78}, {238, 202, 98}, {206, 160, 64}, {190, 174, 92}, {132, 160, 72}},
    {{12, Thing::SILOS}, {20, Thing::BARN}, {34, Thing::TREE}, {46, Thing::BALES}, {60, Thing::TURBINE},
     {68, Thing::PUMP}, {100, Thing::NOTHING}}};
inline constexpr Kind kPrairie = {
    Cover::GRAIN, 5, 0, {}, 4, {{150, 162, 78}, {138, 152, 72}, {164, 170, 86}, {128, 144, 68}},
    {{24, Thing::COWS}, {38, Thing::PUMP}, {52, Thing::TURBINE}, {60, Thing::TREE}, {66, Thing::BARN},
     {100, Thing::NOTHING}}};
inline constexpr Kind kSnowfield = {
    Cover::PLOTS, 260, 0, {190, 206, 232}, 3, {{222, 232, 246}, {208, 222, 242}, {234, 241, 250}},
    {{60, Thing::SNOW_PINE}, {74, Thing::CABIN}, {100, Thing::NOTHING}}};
inline constexpr Kind kTaiga = {
    Cover::GRAIN, 6, 0, {}, 4, {{216, 228, 244}, {204, 218, 238}, {228, 236, 248}, {196, 212, 236}},
    {{90, Thing::SNOW_PINE}, {96, Thing::CABIN}, {100, Thing::NOTHING}}};
inline constexpr Kind kIce = {
    Cover::WATER, 0, 0, {}, 3, {{96, 140, 178}, {226, 234, 246}, {206, 220, 240}},
    {{8, Thing::CABIN}, {100, Thing::NOTHING}}};
inline constexpr Kind kSand = {
    Cover::GRAIN, 7, 0, {}, 4, {{216, 130, 72}, {206, 118, 62}, {226, 144, 82}, {198, 110, 60}},
    {{40, Thing::CACTUS}, {56, Thing::ROCK}, {84, Thing::BUSH}, {88, Thing::WATER_TOWER}, {100, Thing::NOTHING}}};
inline constexpr Kind kScrub = {
    Cover::GRAIN, 4, 0, {}, 4, {{208, 146, 84}, {196, 134, 76}, {182, 140, 80}, {216, 156, 92}},
    {{60, Thing::BUSH}, {72, Thing::CACTUS}, {80, Thing::COWS}, {88, Thing::ROCK}, {91, Thing::WATER_TOWER},
     {100, Thing::NOTHING}}};

// ======================= the lands =======================

// The horizon, from far to near, drawn by the code.
enum class Horizon : uint8_t { NONE, MOUNTAINS, PEAKS, HILLS, GREEN_HILLS, RIDGE, TAIGA, VOLCANO, MESAS };
enum class Air : uint8_t { CLEAR, PETALS, SNOW, STORM, RAIN };
struct Land {
  float dawn;                // where its day begins, 0 to 1: from 5 in the morning, the night from 0.75
  int kinds;
  const Kind *kind[4];       // the stretches of country, in turn
  Horizon horizon[2];
  Rgb ballast[2], bank[2];   // under the rails, then the bank down to the bottom of the display
  const Bridge *bridge;
  bool viaduct;              // the bridge never ends, the land shows under it
  Rgb valley[2];             // else what shows under it, with a river at the bottom unless it is dry
  bool dry;                  // no river, no cloud
  Rgb tuft;                  // the grass in front of the train
  Air air;
};
// In the order of the option `landscape`; the city is drawn apart, by the code.
inline constexpr Land kLands[] = {
    // country
    {0.2f, 4, {&kFields, &kVillage, &kSea, &kForest}, {Horizon::MOUNTAINS, Horizon::HILLS},
     {{120, 112, 104}, {92, 86, 82}}, {{76, 112, 50}, {104, 138, 60}}, &kStoneBridge, false,
     {{52, 88, 48}, {44, 76, 46}}, false, {64, 96, 42}, Air::CLEAR},
    // bay
    {0.3f, 4, {&kPaddy, &kSea, &kTea, &kPaddy}, {Horizon::VOLCANO, Horizon::GREEN_HILLS},
     {{190, 192, 196}, {170, 172, 178}}, {{84, 140, 66}, {104, 160, 74}}, &kConcreteBridge, true,
     {}, false, {70, 130, 60}, Air::PETALS},
    // plains
    {0.5f, 4, {&kWheat, &kPrairie, &kWheat, &kPrairie}, {Horizon::RIDGE, Horizon::NONE},
     {{126, 118, 108}, {98, 92, 86}}, {{170, 150, 74}, {196, 172, 86}}, &kGirderBridge, false,
     {{96, 112, 58}, {84, 100, 52}}, false, {190, 160, 70}, Air::STORM},
    // north
    {0.8f, 4, {&kSnowfield, &kTaiga, &kIce, &kTaiga}, {Horizon::PEAKS, Horizon::TAIGA},
     {{196, 204, 220}, {150, 156, 172}}, {{216, 226, 242}, {232, 240, 250}}, &kStoneBridge, false,
     {{150, 170, 200}, {132, 152, 186}}, false, {150, 140, 130}, Air::SNOW},
    // desert
    {0.44f, 2, {&kSand, &kScrub}, {Horizon::MESAS, Horizon::NONE},
     {{150, 118, 96}, {122, 92, 76}}, {{206, 122, 66}, {224, 144, 82}}, &kTrestleBridge, false,
     {{132, 62, 44}, {112, 50, 40}}, true, {150, 130, 60}, Air::CLEAR},
};

// ======================= checks =======================

DRAWING_CHECK(kCow, kSceneryInks);
DRAWING_CHECK(kSheep, kSceneryInks);
DRAWING_CHECK(kBale, kSceneryInks);
DRAWING_CHECK(kNearBoat, kSceneryInks);
DRAWING_CHECK(kFarBoat, kSceneryInks);
DRAWING_CHECK(kStone, kStoneInks);
DRAWING_CHECK(kConcrete, kConcreteInks);
DRAWING_CHECK(kTrestle, kTrestleInks);
DRAWING_CHECK(kGirder, kGirderInks);
#define BRIDGE_CHECK(rows) \
  static_assert(drawing(rows).w == kBridgeWidth && drawing(rows).h == kBridgeRows, #rows ": not 40 columns by 15 rows")
BRIDGE_CHECK(kStone);
BRIDGE_CHECK(kConcrete);
BRIDGE_CHECK(kTrestle);
BRIDGE_CHECK(kGirder);

}  // namespace train
}  // namespace megazillo
