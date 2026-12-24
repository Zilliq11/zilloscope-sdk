#pragma once
// The Sun, the planets and their moons, for the orrery effect (orrery.h): their colours, sizes and figures, the lands
// and the cities of the Earth, the bands of the large planets, the probe. No code of the effect here. To change a
// figure, change its text: capitals, digits and ! + - : / % . , of 3 x 5 pixels, 22 at most on a line. Sizes and
// distances are squeezed to fit the display; the figures written are the real ones. The build stops, and says what,
// when something does not fit.
#include <iterator>

#include "drawing.h"

namespace megazillo {
namespace orrery {

using zilloscope::Rgb;

// ======================= the bodies =======================

enum Body : uint8_t { SUN, MERCURY, VENUS, EARTH, MARS, JUPITER, SATURN, URANUS, NEPTUNE, PLUTO, MOON, kBodyCount };

// A moon of a planet that is looked at.
struct Moonlet {
  float far;     // from the middle of its planet, whose radius is 1
  float size;    // its radius, likewise; 0: no more moons
  int16_t turn;  // steps of 33 ms to go round; negative: the other way
  Rgb color;
};

// Rings around a planet whose radius is 1; none when `outer` is 0.
struct Ring {
  float inner, outer;
  float open;  // how much they are seen from above: 0 edge on, 1 from the pole
};

struct BodyArt {
  const char *key;         // the option planet
  const char *name;        // the title
  const char *figures[3];  // written under it
  Rgb tint;                // its colour from afar, that of its title and of its orbit
  Rgb air;                 // the light on its edge; black: no air
  float far, size;         // the radius of its orbit and its own, in pixels, with the whole system on the display
  float near;              // its own radius when it is looked at
  int16_t year;            // steps of 33 ms around the Sun
  int8_t lean;             // its axis, in 256ths of a turn
  int8_t day;              // how much it turns on itself in a step, in 10000ths of a turn
  Ring ring;
  Moonlet moons[4];
};

inline constexpr BodyArt kBodies[] = {
    {"sun", "THE SUN", {"AGE 4.6 BILLION YEARS", "SURFACE 5500 DEGREES", "109 EARTHS WIDE"},
     {255, 196, 70}, {0, 0, 0}, 0, 6, 27, 1, 5, 8, {}, {}},
    {"mercury", "MERCURY", {"YEAR 88 DAYS", "DAY 59 DAYS", "SUNLIGHT IN 3 MIN"},
     {190, 176, 160}, {0, 0, 0}, 15, 1.1f, 19, 420, 0, 6, {}, {}},
    {"venus", "VENUS", {"YEAR 225 DAYS", "DAY 243 DAYS", "SUNLIGHT IN 6 MIN"},
     {255, 220, 150}, {255, 226, 160}, 22, 1.7f, 23, 700, 2, -5, {}, {}},
    {"earth", "EARTH", {"YEAR 365 DAYS", "DAY 24 HOURS", "SUNLIGHT IN 8 MIN"},
     {90, 160, 255}, {110, 180, 255}, 31, 1.8f, 23, 950, 17, 22, {},
     {{2.0f, 0.26f, 620, {186, 184, 180}}}},
    {"mars", "MARS", {"YEAR 687 DAYS", "DAY 24.6 HOURS", "SUNLIGHT IN 13 MIN"},
     {240, 120, 70}, {255, 170, 130}, 41, 1.4f, 20, 1400, 18, 21, {},
     {{1.5f, 0.07f, 170, {170, 150, 136}}, {2.2f, 0.05f, 420, {150, 140, 130}}}},
    {"jupiter", "JUPITER", {"YEAR 12 YEARS", "DAY 9.9 HOURS", "SUNLIGHT IN 43 MIN"},
     {230, 180, 130}, {0, 0, 0}, 57, 3.8f, 28, 2800, 2, 46, {},
     {{1.35f, 0.07f, 240, {250, 226, 110}}, {1.75f, 0.065f, 380, {230, 224, 210}},
      {2.3f, 0.09f, 600, {180, 164, 146}}, {3.0f, 0.085f, 960, {130, 120, 112}}}},
    {"saturn", "SATURN", {"YEAR 29 YEARS", "DAY 10.6 HOURS", "SUNLIGHT IN 1 H 20"},
     {240, 210, 150}, {0, 0, 0}, 71, 3, 17, 4200, 14, 43, {1.28f, 2.3f, 0.33f},
     {{3.0f, 0.13f, 760, {240, 176, 90}}}},
    {"uranus", "URANUS", {"YEAR 84 YEARS", "DAY 17 HOURS", "SUNLIGHT IN 2 H 40"},
     {160, 232, 236}, {170, 240, 244}, 83, 2.3f, 21, 6200, 58, -28, {1.62f, 1.72f, 0.3f},
     {{2.2f, 0.06f, 500, {190, 190, 200}}}},
    {"neptune", "NEPTUNE", {"YEAR 165 YEARS", "DAY 16 HOURS", "SUNLIGHT IN 4 H 10"},
     {80, 120, 255}, {110, 160, 255}, 91, 2.2f, 22, 8000, 20, 30, {},
     {{1.9f, 0.11f, -520, {226, 206, 200}}}},
    {"pluto", "PLUTO", {"YEAR 248 YEARS", "DAY 6.4 DAYS", "A DWARF, STILL LOVED"},
     {214, 184, 150}, {150, 180, 230}, 97, 0.9f, 17, 9600, 40, 9, {},
     {{2.3f, 0.5f, 700, {150, 142, 140}}}},
    // Seen from a low orbit only
    {"moon", "THE MOON", {"", "", ""}, {220, 216, 206}, {0, 0, 0}, 0, 0, 0, 1, 0, 0, {}, {}},
};

// The worlds that the probe goes around, in the order of their tour; it starts at one of the first four.
inline constexpr Body kWorlds[] = {EARTH, MARS, JUPITER, MOON, SATURN, VENUS, NEPTUNE, PLUTO, MERCURY, URANUS};

// ======================= the grounds =======================

// From the darkest to the lightest colour, the red always growing: a place of the ground, a wall of a crater in the
// light or in the shade, takes the colour that has its red.
inline constexpr Rgb kMercuryGround[] = {{84, 76, 74}, {186, 172, 156}};
inline constexpr Rgb kMoonGround[] = {{92, 92, 100}, {200, 196, 188}, {255, 255, 250}};
// Dark stains, the usual ground, then the heart
inline constexpr Rgb kPlutoGround[] = {{86, 44, 34}, {140, 104, 80}, {222, 192, 156}, {232, 214, 190}, {255, 246, 230}};

struct Shades {
  Rgb dark, light;
};
inline constexpr Shades kVenusClouds = {{190, 122, 56}, {255, 238, 184}};
inline constexpr Shades kUranusClouds = {{120, 206, 214}, {186, 244, 242}};  // one pole, the other
inline constexpr Shades kNeptuneClouds = {{26, 50, 168}, {74, 130, 246}};
inline constexpr Rgb kNeptuneSpot = {10, 22, 96};

inline constexpr Shades kMarsGround = {{176, 72, 34}, {240, 154, 94}};
inline constexpr Rgb kMarsDark = {92, 46, 40}, kMarsLit = {255, 190, 140}, kMarsIce = {246, 240, 236};

inline constexpr Shades kSunFire = {{255, 120, 24}, {255, 244, 170}};
inline constexpr Rgb kSunSpot = {120, 40, 10}, kSunEdge = {220, 60, 10};

// The bands of the large planets, from the north pole (0) to the south pole (1).
struct Band {
  float at;
  Rgb color;
};
inline constexpr Band kJupiterBands[] = {
    {0, {120, 104, 96}},     {0.12f, {158, 134, 116}}, {0.2f, {214, 190, 160}},  {0.27f, {196, 150, 112}},
    {0.32f, {236, 218, 190}}, {0.38f, {172, 96, 60}},   {0.44f, {206, 134, 88}},  {0.47f, {246, 236, 214}},
    {0.54f, {250, 240, 220}}, {0.57f, {186, 108, 70}},  {0.64f, {160, 88, 58}},   {0.67f, {232, 206, 172}},
    {0.74f, {204, 168, 134}}, {0.8f, {222, 200, 172}},  {0.88f, {150, 126, 110}}, {1, {108, 96, 92}},
};
inline constexpr Shades kJupiterSpot = {{206, 74, 40}, {240, 130, 84}};
inline constexpr Rgb kJupiterSpotEdge = {255, 236, 210};
inline constexpr Band kSaturnBands[] = {
    {0, {150, 130, 96}},      {0.2f, {206, 180, 130}},  {0.34f, {232, 208, 156}},
    {0.42f, {214, 180, 124}}, {0.5f, {248, 230, 184}},  {0.6f, {222, 190, 136}},
    {0.72f, {236, 214, 164}}, {0.86f, {190, 164, 120}}, {1, {140, 122, 94}},
};
inline constexpr Shades kSaturnRings = {{170, 140, 100}, {250, 230, 190}};
inline constexpr Rgb kUranusRing = {200, 230, 236};

// ======================= the Earth =======================

inline constexpr Shades kSea = {{8, 34, 96}, {24, 84, 156}};
inline constexpr Rgb kIce = {236, 244, 252};
enum Land : uint8_t { TUNDRA, DESERT, JUNGLE, FOREST, FIELDS, kLandCount };
inline constexpr Shades kLandColors[kLandCount] = {
    {{170, 176, 160}, {240, 246, 252}},  // tundra, then snow, from the 60th parallel to the 74th
    {{196, 154, 92}, {236, 204, 140}},   // deserts
    {{22, 84, 34}, {60, 130, 50}},       // jungles, on both sides of the equator
    {{44, 84, 52}, {96, 120, 74}},       // the forests of the north
    {{62, 116, 48}, {150, 160, 86}},     // everywhere else
};
inline constexpr Rgb kCityLight = {255, 190, 90};

// Where the deserts are, in degrees: longitudes (east is positive), latitudes (north is positive).
struct Region {
  int16_t west, east, south, north;
};
inline constexpr Region kDeserts[] = {
    {-18, 60, 14, 34}, {60, 110, 34, 48}, {116, 143, -32, -18}, {-118, -103, 24, 40}, {12, 24, -90, -18}};
inline constexpr Region kSnows[] = {{-60, -18, 59, 90}, {-180, 180, 66, 90}};

// Outlines, point after point, each a longitude and a latitude.
struct Point {
  int16_t lon, lat;
};
inline constexpr Point kNorthAmerica[] = {
    {-168, 66}, {-156, 71}, {-128, 70}, {-110, 73}, {-95, 72}, {-82, 74},   {-72, 68},   {-65, 60},   {-56, 53},
    {-66, 45},  {-70, 42},  {-76, 35},  {-81, 31},  {-80, 25}, {-83, 29},   {-90, 30},   {-97, 27},   {-97, 20},
    {-90, 21},  {-87, 16},  {-83, 10},  {-78, 8},   {-86, 11}, {-95, 16},   {-105, 20},  {-110, 24},  {-113, 31},
    {-118, 34}, {-124, 40}, {-124, 48}, {-132, 55}, {-145, 60}, {-158, 57}, {-165, 60}};
inline constexpr Point kGreenland[] = {{-55, 82}, {-25, 82}, {-20, 73}, {-40, 65}, {-44, 60}, {-53, 66}, {-60, 76}};
inline constexpr Point kSouthAmerica[] = {
    {-78, 8},   {-72, 12},  {-60, 9},   {-50, 1},   {-35, -6},  {-39, -16}, {-48, -27}, {-57, -36},
    {-65, -42}, {-68, -54}, {-74, -50}, {-72, -35}, {-71, -18}, {-80, -5}};
inline constexpr Point kAfrica[] = {
    {-17, 15}, {-16, 22}, {-10, 31}, {-5, 36},  {10, 37},  {20, 31},  {32, 31},  {37, 20},  {43, 12}, {51, 12},
    {41, -2},  {40, -14}, {33, -27}, {26, -34}, {18, -34}, {12, -18}, {9, -1},   {8, 4},    {-8, 5}};
inline constexpr Point kEurasia[] = {
    {-9, 37},  {-9, 43},  {-1, 45},  {-4, 48},  {5, 53},   {9, 57},   {5, 60},   {14, 67},  {26, 71},  {45, 67},
    {70, 72},  {105, 78}, {140, 73}, {170, 69}, {180, 66}, {170, 60}, {162, 56}, {157, 51}, {155, 58}, {140, 58},
    {138, 47}, {130, 42}, {127, 35}, {122, 39}, {121, 31}, {117, 23}, {108, 20}, {108, 11}, {104, 9},  {100, 13},
    {103, 2},  {98, 8},   {97, 16},  {91, 22},  {82, 15},  {78, 8},   {73, 18},  {67, 25},  {57, 26},  {50, 30},
    {48, 29},  {52, 24},  {59, 22},  {52, 16},  {44, 13},  {38, 22},  {35, 29},  {36, 36},  {27, 37},  {24, 38},
    {20, 40},  {13, 45},  {18, 40},  {15, 38},  {9, 44},   {3, 42},   {-1, 37}};
inline constexpr Point kBritain[] = {{-5, 50}, {1, 51}, {-2, 56}, {-5, 58}};
inline constexpr Point kJapan[] = {{130, 32}, {140, 36}, {142, 44}, {138, 37}};
inline constexpr Point kSumatra[] = {{95, 5}, {105, -5}, {103, -1}};
inline constexpr Point kBorneo[] = {{109, 1}, {117, 6}, {116, -3}};
inline constexpr Point kNewGuinea[] = {{131, -1}, {147, -6}, {141, -9}};
inline constexpr Point kAustralia[] = {{114, -22}, {122, -18}, {130, -12}, {136, -12}, {142, -11}, {146, -19},
                                       {153, -27}, {150, -37}, {140, -38}, {131, -32}, {116, -35}};
inline constexpr Point kMadagascar[] = {{44, -20}, {49, -13}, {47, -25}};
inline constexpr Point kNewZealand[] = {{172, -43}, {178, -38}, {167, -46}};
inline constexpr Point kHudsonBay[] = {{-94, 60}, {-85, 64}, {-78, 60}, {-80, 52}, {-88, 56}};
inline constexpr Point kBlackSea[] = {{28, 45}, {41, 42}, {38, 47}};
inline constexpr Point kCaspianSea[] = {{48, 46}, {54, 45}, {54, 37}, {50, 38}};

struct Outline {
  const Point *points;
  int count;
};
template<size_t N> constexpr Outline outline(const Point (&points)[N]) { return {points, int(N)}; }
inline constexpr Outline kLands[] = {
    outline(kNorthAmerica), outline(kGreenland), outline(kSouthAmerica), outline(kAfrica),     outline(kEurasia),
    outline(kBritain),      outline(kJapan),     outline(kSumatra),      outline(kBorneo),     outline(kNewGuinea),
    outline(kAustralia),    outline(kMadagascar), outline(kNewZealand)};
inline constexpr Outline kWaters[] = {outline(kHudsonBay), outline(kBlackSea), outline(kCaspianSea)};  // in the lands
inline constexpr int kMostPoints = 64;  // of an outline

// The cities that light up at night.
inline constexpr Point kCities[] = {
    {2, 49},    {0, 51},    {13, 52},   {-4, 40},  {12, 42},   {30, 60},   {37, 56},   {29, 41},   {31, 30},
    {51, 36},   {77, 28},   {73, 19},   {88, 22},  {101, 14},  {104, 1},   {107, -6},  {114, 22},  {121, 31},
    {116, 40},  {127, 37},  {140, 36},  {135, 35}, {151, -34}, {145, -38}, {28, -26},  {3, 7},     {37, -1},
    {-47, -23}, {-58, -34}, {-77, -12}, {-74, 5},  {-99, 19},  {-118, 34}, {-122, 38}, {-87, 42},  {-74, 41},
    {-80, 26},  {-95, 30},  {-79, 44},  {-105, 40}, {-43, -22}, {18, -34}};

// ======================= the probe =======================

// It goes to the right; the other way, it is drawn as in a mirror.
inline constexpr Ink kProbeInks[] = {
    {'P', {46, 74, 160}},   {'Q', {34, 58, 140}},   {'R', {22, 40, 104}},    // the cells of its wings
    {'p', {120, 140, 190}}, {'q', {110, 130, 180}}, {'r', {70, 90, 140}},    // the frames between them
    {'o', {150, 120, 60}},  {'g', {214, 176, 90}},  {'w', {250, 246, 236}},  // its gilded body
    {'b', {50, 80, 170}},   {'B', {30, 50, 120}},                            // where the wings hold
    {'m', {190, 190, 200}}, {'n', {230, 230, 236}},                          // its mast
};
inline constexpr const char *kProbeRows[] = {
    "..............n.n..........",  //
    "...............m...........",  //
    "..............m............",  //
    "..............m............",  //
    ".............m.............",  //
    "............oo.............",  //
    "...........oggo............",  //
    "PPpPPpPP.bbgwwgbb..PPpPPpPP",  //
    "QQqQQqQQ.BBgwwgBB..QQqQQqQQ",  //
    "RRrRRrRR...oggo....RRrRRrRR",  //
    "............oo.............",  //
};
inline constexpr int kProbeColumn = 13, kProbeRow = 8;  // the middle of its body

// ======================= what the build checks =======================

DRAWING_CHECK(kProbeRows, kProbeInks);

static_assert(std::size(kBodies) == kBodyCount, "kBodies: a body for each name of Body, in the same order");
constexpr bool figures_fit() {
  for (const BodyArt &body : kBodies)
    for (const char *figure : body.figures)
      if (row_length(figure) > 22)
        return false;
  return true;
}
static_assert(figures_fit(), "kBodies: a figure longer than 22 letters");
template<size_t N> constexpr bool red_grows(const Rgb (&path)[N]) {
  for (size_t i = 1; i < N; i++)
    if (path[i].r <= path[i - 1].r)
      return false;
  return true;
}
static_assert(red_grows(kMercuryGround) && red_grows(kMoonGround) && red_grows(kPlutoGround),
              "a ground whose red does not grow from each colour to the next");
template<size_t N> constexpr bool bands_whole(const Band (&bands)[N]) {
  for (size_t i = 1; i < N; i++)
    if (!(bands[i].at > bands[i - 1].at))
      return false;
  return bands[0].at == 0 && bands[N - 1].at == 1;
}
static_assert(bands_whole(kJupiterBands) && bands_whole(kSaturnBands), "bands that do not go from 0 to 1, in order");
constexpr bool outlines_fit() {
  for (const Outline &land : kLands)
    if (land.count > kMostPoints)
      return false;
  for (const Outline &water : kWaters)
    if (water.count > kMostPoints)
      return false;
  return true;
}
static_assert(outlines_fit(), "an outline of more than kMostPoints points");

}  // namespace orrery
}  // namespace megazillo
