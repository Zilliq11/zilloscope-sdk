#pragma once
// The drawings of the getaway (getaway.cpp) and its colours: the vehicles, the helicopter, the paints, the districts,
// the words of the pager, the people. No code here: this file is the one to retouch by hand. A drawing is rows of
// letters, one letter per point, '.' transparent: change its letters, or add and remove whole rows and columns (every
// row of a drawing has the same length). A colour, a word, a district's measure is a line of a table. The build stops,
// and names the drawing, when something does not fit. The buildings, the parks and the streets are drawn by the code,
// getaway_city.cpp, with the colours of the districts.
#include <iterator>

#include "drawing.h"

namespace megazillo {
namespace getaway {

using zilloscope::Rgb;

// ======================= the vehicles =======================

inline constexpr Ink kVehicleInks[] = {
    // the vehicle's own paint, from the shade to the light: a line of kPaints, whatever is written here
    {'P', {}},
    {'Q', {}},
    {'R', {}},
    // tyres; windows, dark, and their light side
    {'T', {18, 18, 22}},
    {'G', {26, 38, 58}},
    {'H', {120, 176, 214}},
    // white, and the same in the shade
    {'W', {246, 246, 240}},
    {'w', {196, 198, 200}},
    // black, the same
    {'K', {30, 32, 40}},
    {'k', {16, 18, 24}},
    // lamps, in front and behind
    {'Y', {255, 244, 170}},
    {'e', {220, 24, 20}},
    // the police: its blue, the same in the shade, the two halves of its beacon
    {'U', {44, 84, 206}},
    {'u', {26, 54, 150}},
    {'B', {40, 90, 255}},
    {'E', {255, 40, 40}},
    // the hatches of the bus
    {'g', {90, 94, 104}},
};

// Every vehicle looks to the right, seen from above, lit from the top. Only its upper half is drawn: the lower one is
// its mirror, where these letters take the place of others.
struct Shade {
  char upper, lower;
};
inline constexpr Shade kLowerHalf[] = {{'R', 'Q'}, {'Q', 'P'}, {'W', 'w'}, {'K', 'k'}, {'U', 'u'}, {'B', 'E'}};

inline constexpr const char *kSedan[] = {
    "....TTTT..........TTTT......",
    "..RRRRRRRRRRRRRRRRRRRRRRRR..",
    ".eRRRRRRRGGGGGGGGGRRRRRRRRY.",
    "eeRRRRRGGRRRRRRRRRHGRRRRRRYY",
    "RRRRRRGGRRRRRRRRRRRHGRRRRRRR",
    "RRRRRRGGRRRRRRRRRRRHGRRRRRRR",
    "RQRRRRGGRRRRRRRRRRRHGRRRRRQR",
};
DRAWING_CHECK(kSedan, kVehicleInks);

// The one that everybody runs after.
inline constexpr const char *kSports[] = {
    "...TTTTT..........TTTTT.....",
    ".RRRRRRRRRRRRRRRRRRRRRRRR...",
    "RRRRRRRRRRGGGGGGGRRRRRRRRRY.",
    "eRRRRRRRGGRRRRRRHHGRRRRRRRYY",
    "eRRQRQRGGRRRRRRRRHHGRRRRRRRR",
    "RRRQRQRGGRRRRRRRRHHGRRRRRRRR",
    "WWWWWWWGGWWWWWWWWHHGWWWWWWWW",
};
DRAWING_CHECK(kSports, kVehicleInks);

inline constexpr const char *kTaxi[] = {
    "....TTTT..........TTTT......",
    "..RRRRRRRRRRRRRRRRRRRRRRRR..",
    ".eRRRRRRRGGGGGGGGGRRRRRRRRY.",
    "eeRRRRRGGRRRRRRRRRHGRRRRRRYY",
    "RKRKRKGGRRRRWWWRRRRHGRKRKRKR",
    "RRRRRRGGRRRRWKWRRRRHGRRRRRRR",
    "RRRRRRGGRRRRWWWRRRRHGRRRRRRR",
};
DRAWING_CHECK(kTaxi, kVehicleInks);

inline constexpr const char *kPolice[] = {
    "....TTTT..........TTTT......",
    "..UUUUUUUWWWWWWWWWUUUUUUUU..",
    ".eUUUUUUWGGGGGGGGGWUUUUUUUY.",
    "eeUUUUUGGWWWWBBWWWHGUUUUUUYY",
    "UUUUUUGGWWWWWBBWWWWHGUUUUUUU",
    "UUUUUUGGWWWWWBBWWWWHGUUUWUUU",
    "UUUUUUGGWWWWWBBWWWWHGUUWWWUU",
};
DRAWING_CHECK(kPolice, kVehicleInks);

inline constexpr const char *kVan[] = {
    "....TTTT............TTTT......",
    "RRRRRRRRRRRRRRRRRRRRRRRRRRRR..",
    "eRRRRRRRRRRRRRRRRRRRGGGRRRRRY.",
    "eRQRRRRQRRRRQRRRRQRRRHGGRRRRYY",
    "RRQRRRRQRRRRQRRRRQRRRRHGRRRRRR",
    "RRQRRRRQRRRRQRRRRQRRRRHGRRRRRR",
    "RRQRRRRQRRRRQRRRRQRRRRHGRRRRRR",
};
DRAWING_CHECK(kVan, kVehicleInks);

inline constexpr const char *kBus[] = {
    "......TTTTT....................TTTTT........",
    "RRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRRR.",
    "eRGGGGRGGGGRGGGGRGGGGRGGGGRGGGGRGGGGRGGGRHGY",
    "eRWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWRHGY",
    "RRWWWWWggggWWWWWWWWWWWWWWWWWWggggWWWWWWWRHGR",
    "RRWWWWWggggWWWWWWWWWWWWWWWWWWggggWWWWWWWRHGR",
    "RRWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWRHGR",
};
DRAWING_CHECK(kBus, kVehicleInks);

enum VehicleKind : uint8_t { SEDAN, SPORTS, TAXI, POLICE, VAN, BUS, kVehicleKinds };
struct VehicleArt {
  Drawing half;
  float length;  // in the street, in pixels when the zoom is 1
};
inline constexpr VehicleArt kVehicles[kVehicleKinds] = {
    {drawing(kSedan), 15.0f},  {drawing(kSports), 15.5f}, {drawing(kTaxi), 15.0f},
    {drawing(kPolice), 15.5f}, {drawing(kVan), 17.0f},    {drawing(kBus), 25.0f},
};

// What the traffic is made of: a draw among these.
inline constexpr VehicleKind kTraffic[] = {SEDAN, SEDAN, SPORTS, TAXI, VAN, SEDAN, BUS};

// The colours of the vehicles, from the shade to the light. The car on the run takes one of them, then another one at
// the paint shop. The neon signs of the shops take the middle one.
struct Paint {
  Rgb shade, body, light;
};
inline constexpr Paint kPaints[] = {
    {{130, 12, 20}, {214, 30, 36}, {255, 92, 78}},       // red
    {{14, 44, 130}, {36, 92, 220}, {104, 164, 255}},     // blue
    {{20, 92, 52}, {34, 160, 88}, {110, 220, 140}},      // green
    {{110, 110, 120}, {176, 178, 188}, {232, 234, 240}}, // silver
    {{92, 40, 120}, {156, 74, 196}, {214, 140, 250}},    // purple
    {{140, 74, 14}, {226, 128, 28}, {255, 184, 84}},     // orange
    {{20, 104, 112}, {36, 172, 180}, {130, 232, 230}},   // turquoise
    {{56, 58, 70}, {92, 96, 112}, {146, 150, 168}},      // slate
};
inline constexpr int kPaintCount = int(std::size(kPaints));
inline constexpr Paint kTaxiPaint = {{176, 116, 0}, {246, 186, 20}, {255, 224, 90}};

// The helicopter, whole, without its blades: they turn, the code draws them. It is lit from the top.
inline constexpr Ink kCopterInks[] = {
    {'B', {44, 84, 190}},   {'b', {28, 54, 138}},    // its body, the shade
    {'W', {246, 246, 240}}, {'w', {186, 190, 200}},  // the white of the police
    {'I', {150, 212, 244}}, {'H', {104, 168, 210}},  // the windscreen
};
inline constexpr const char *kCopter[] = {
    "..............................BBBB..........",
    ".........................BBBBBBBBBBBBII.....",
    "WWW....................BBBBBBBBBBBBBBIIII...",
    "WWW...................BBBBBBBBBBBBBBBIIIII..",
    "WWW..................BBBBBBBBBBBBBBBBIIIIII.",
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWIIIIIII",
    "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWIIIIIII",
    "wwwwwwwwwwwwwwwwwwwwwWWWWWWWWWWWWWWWWHHHHHHH",
    "wwwwwwwwwwwwwwwwwwwwwWWWWWWWWWWWWWWWWHHHHHHH",
    "www..................bbbbbbbbbbbbbbbbHHHHHH.",
    "www...................bbbbbbbbbbbbbbbHHHHH..",
    "www....................bbbbbbbbbbbbbbHHHH...",
    ".........................bbbbbbbbbbbbHH.....",
    "..............................bbbb..........",
};
DRAWING_CHECK(kCopter, kCopterInks);
inline constexpr float kCopterLength = 22, kCopterHub = 5;  // pixels at the zoom 1; the blades, ahead of its middle
inline constexpr Rgb kCopterBlade(220, 224, 230);

// ======================= the districts =======================

// What stands on a block: towers wall to wall, houses with their gardens, or the sheds and the containers of a port.
enum class Blocks : uint8_t { TOWERS, HOUSES, DOCKS };

inline constexpr int kMostWalls = 6, kMostRoofs = 5;
struct District {
  const char *key;   // the value of the option `district`
  const char *name;  // capitals and digits
  Rgb ink;           // of its name and of JOB DONE
  Rgb road, walk, lot;
  int wall_count;
  Rgb walls[kMostWalls];
  int roof_count;
  Rgb roofs[kMostRoofs];
  int low, high;  // how tall it is built, in pixels: 60 at most, or nothing is left of the sky
  int lots;       // buildings side by side on a block, at most
  int park;       // blocks out of a hundred that are parks
  Blocks blocks;
};
inline constexpr District kDistricts[] = {
    {"downtown", "DOWNTOWN", {255, 210, 70},
     {74, 76, 86}, {168, 162, 150}, {138, 134, 128},
     6, {{196, 92, 60}, {92, 124, 168}, {212, 176, 120}, {120, 136, 144}, {170, 74, 74}, {224, 214, 196}},
     5, {{126, 116, 110}, {96, 102, 116}, {150, 134, 112}, {112, 82, 74}, {84, 92, 96}},
     16, 52, 3, 16, Blocks::TOWERS},
    {"suburbs", "THE SUBURBS", {130, 235, 110},
     {92, 92, 98}, {188, 180, 162}, {76, 146, 54},
     4, {{238, 224, 196}, {214, 190, 160}, {196, 214, 220}, {240, 206, 170}},
     4, {{178, 72, 48}, {150, 92, 60}, {96, 104, 120}, {190, 110, 60}},
     7, 11, 4, 20, Blocks::HOUSES},
    {"harbour", "THE HARBOUR", {110, 210, 255},
     {84, 84, 88}, {142, 138, 130}, {112, 110, 108},
     4, {{150, 158, 164}, {122, 96, 78}, {176, 128, 82}, {90, 122, 130}},
     4, {{124, 134, 142}, {134, 92, 70}, {94, 108, 116}, {158, 146, 122}},
     9, 22, 2, 0, Blocks::DOCKS},
};
inline constexpr int kDistrictCount = int(std::size(kDistricts));

inline constexpr Rgb kContainers[] = {{200, 60, 40}, {40, 110, 190}, {230, 160, 40},
                                      {60, 150, 90}, {220, 220, 214}, {150, 60, 140}};
inline constexpr int kContainerCount = int(std::size(kContainers));

// The paint shop: its walls, its roof, the word on it.
inline constexpr Rgb kShopWall(236, 96, 160), kShopRoof(70, 200, 214), kShopInk(250, 250, 244);
inline constexpr const char *kShopWord = "PAINT";

// The green of the trees, before its light and its shade; the pager.
inline constexpr Rgb kLeaves(58, 146, 50);
inline constexpr Rgb kPagerCase(26, 30, 26), kPagerScreen(96, 132, 60), kPagerInk(16, 34, 14);

// ======================= the people =======================

// The jobs, as the pager says them: 46 signs at most, capitals, digits and full stops.
inline constexpr const char *kJobs[] = {
    "THE CAR IN FRONT OF THE BANK. GET IT PAINTED.",
    "THE BOSS WANTS THIS ONE IN ANOTHER COLOUR.",
    "TAKE THE CAR TO THE PAINT SHOP. NO SCRATCH.",
    "DRIVE. DO NOT ASK WHAT IS IN THE BOOT.",
};
inline constexpr int kJobCount = int(std::size(kJobs));

// Their coats and their skins, a draw of each; the driver's own.
inline constexpr Rgb kCoats[] = {{220, 60, 60},   {60, 120, 220}, {240, 200, 60}, {90, 180, 110},
                                 {240, 240, 236}, {180, 90, 200}, {250, 140, 60}};
inline constexpr Rgb kSkins[] = {{250, 206, 164}, {214, 156, 110}, {140, 92, 62}, {96, 62, 44}};
inline constexpr Rgb kDriverCoat(250, 240, 80);

// A star of the police's attention.
inline constexpr const char *kStarRows[] = {
    "...S...",
    "..SSS..",
    "SSSSSSS",
    ".SSSSS.",
    ".SS.SS.",
    "S.....S",
};
inline constexpr Rgb kStarInk(255, 214, 40);

}  // namespace getaway
}  // namespace megazillo
