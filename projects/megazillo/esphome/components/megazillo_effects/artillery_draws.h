#pragma once
// The battles of the artillery (artillery.cpp), chosen in advance: most draws taken at random give a battle that is
// over too soon or too late, or a land in crumbs. For each of them, its draw and what its moles fire, turn after turn:
// the display only plays them again, it does not search.
//
// AFTER A CHANGE OF THE RULES (artillery_battle.h, artillery_battle.cpp), CHOOSE THEM AGAIN: the same shots then fall
// elsewhere. tools/run_tests.py says so when it is to be done (artillery_battle: "choose the battles again"); then
//     build/native/zs_artillery_battle_test choose
// writes the lines to put in kBattles. The mind that aims is in the test (tests/artillery_battle_test.cpp).
#include <cstdint>

#include "artillery_battle.h"
#include "cycles.h"

namespace megazillo {
namespace artillery {

// What is asked of a battle: an end that leaves the winner 4 to 16 s on the display, at least three kinds of weapons,
// and a land without crumbs, where the six moles land unhurt and apart from each other.
inline constexpr int kFirstEnd = 1180, kLastEnd = 1570, kMostTurns = 12;
inline constexpr int kLeastPiece = 600;  // cells of the land that hold together
inline constexpr float kApart = 11;      // pixels between two moles at the start

struct Battle {
  uint16_t draw;
  uint8_t turns;
  ArtilleryBattle::Shot shots[kMostTurns];
};

inline constexpr int kEach = 16;  // battles in each place, a power of two; each team wins half of them
inline constexpr int kWithBomber = 10, kWithCluster = 8;  // of them, where these are seen; at least

namespace chosen {
using Weapon = ArtilleryBattle::Weapon;
inline constexpr Weapon R = Weapon::ROCKET, G = Weapon::GRENADE, C = Weapon::CLUSTER, B = Weapon::BOMBER;

// In the order of the places: meadow, canyon, snow, moon.
inline constexpr Battle kBattles[ArtilleryBattle::kPlaces][kEach] = {
    {
        {147, 8, {{G, -117, 55}, {G, 18, 92}, {B, 1, 141}, {R, -55, 46}, {R, -111, 46}, {C, 80, 79}, {R, -68, 54},
          {G, 107, 71}}},
        {51, 8, {{R, 37, 61}, {R, 17, 44}, {G, 110, 57}, {R, 13, 44}, {R, 13, 84}, {B, 1, 103}, {G, -90, 83},
          {R, 48, 68}}},
        {124, 7, {{B, 1, 163}, {G, 85, 45}, {R, -114, 53}, {B, -1, 38}, {C, -96, 48}, {R, 19, 66}, {R, -34, 77}}},
        {41, 9, {{R, 75, 50}, {R, 66, 87}, {R, 65, 86}, {G, 45, 89}, {R, -71, 72}, {B, 1, 132}, {R, 113, 88},
          {R, 44, 47}, {R, -76, 53}}},
        {2, 7, {{R, 47, 84}, {G, 66, 40}, {R, 29, 59}, {R, -86, 58}, {G, -111, 44}, {B, 1, 72}, {B, -1, 33}}},
        {61, 7, {{R, 113, 91}, {G, 112, 44}, {B, 1, 105}, {G, 90, 56}, {R, -112, 94}, {B, -1, 22}, {R, 51, 89}}},
        {20, 8, {{B, 1, 166}, {R, 34, 44}, {R, 54, 75}, {R, 109, 78}, {G, 87, 53}, {G, 30, 89}, {G, 38, 52},
          {B, -1, 31}}},
        {32, 8, {{B, 1, 160}, {R, 17, 73}, {R, 101, 83}, {R, 59, 54}, {G, 95, 68}, {C, -52, 62}, {R, 46, 64},
          {R, -66, 48}}},
        {56, 7, {{B, 1, 88}, {R, 26, 100}, {R, 42, 47}, {G, 107, 41}, {G, 106, 80}, {B, 1, 88}, {R, -60, 90}}},
        {123, 8, {{R, 78, 67}, {R, -48, 91}, {B, 1, 164}, {R, -111, 53}, {G, -65, 46}, {G, -83, 94}, {R, 78, 47},
          {C, -13, 94}}},
        {22, 6, {{G, 43, 52}, {G, 110, 44}, {B, 1, 70}, {R, 80, 40}, {R, -105, 54}, {R, -21, 99}}},
        {10, 7, {{G, 34, 45}, {R, 105, 97}, {C, -16, 46}, {R, 90, 49}, {R, -112, 82}, {B, 1, 73}, {R, -43, 86}}},
        {68, 6, {{R, 108, 79}, {R, 29, 72}, {C, -88, 79}, {G, -41, 61}, {B, 1, 168}, {B, 1, 119}}},
        {45, 8, {{B, 1, 170}, {G, 109, 62}, {R, 38, 98}, {R, -58, 71}, {R, 39, 98}, {R, -33, 71}, {R, 34, 72},
          {R, -117, 96}}},
        {160, 7, {{B, -1, 34}, {R, 45, 45}, {R, 54, 91}, {R, 89, 77}, {R, 98, 77}, {R, 32, 89}, {C, 116, 50}}},
        {111, 6, {{R, 54, 61}, {B, 1, 69}, {C, 44, 43}, {G, -27, 43}, {B, 1, 122}, {R, -115, 52}}},
    },
    {
        {51, 6, {{B, 1, 167}, {R, 25, 89}, {R, -107, 79}, {B, 1, 133}, {G, 90, 49}, {R, -64, 51}}},
        {58, 7, {{G, -14, 79}, {G, 90, 72}, {R, 12, 65}, {G, -15, 65}, {R, -96, 43}, {R, 89, 54}, {B, -1, 44}}},
        {104, 7, {{R, 89, 61}, {C, 47, 88}, {R, -25, 61}, {G, -90, 45}, {C, -16, 44}, {B, 1, 153}, {R, -45, 87}}},
        {2, 7, {{R, 77, 43}, {R, 113, 49}, {R, -88, 81}, {R, 13, 66}, {G, -79, 51}, {B, 1, 109}, {R, -96, 66}}},
        {32, 7, {{G, 71, 85}, {R, 63, 41}, {R, -52, 74}, {G, -27, 60}, {G, -96, 50}, {C, -109, 42}, {B, 1, 172}}},
        {9, 8, {{R, 19, 86}, {B, -1, 34}, {G, 32, 79}, {R, -53, 40}, {R, 118, 58}, {G, -105, 47}, {G, -52, 44},
          {R, 118, 42}}},
        {56, 7, {{G, 24, 95}, {G, 116, 57}, {R, -84, 59}, {G, 89, 61}, {R, -90, 46}, {C, -87, 75}, {R, -27, 47}}},
        {12, 7, {{B, 1, 105}, {R, -29, 45}, {R, -19, 59}, {B, -1, 136}, {C, 110, 71}, {R, 116, 55}, {R, 64, 77}}},
        {59, 7, {{R, 13, 61}, {R, 64, 56}, {G, -72, 56}, {G, 20, 98}, {R, 105, 55}, {B, 1, 149}, {B, 1, 63}}},
        {109, 8, {{R, 18, 100}, {B, -1, 26}, {R, 61, 89}, {R, -12, 63}, {C, 53, 61}, {R, -15, 77}, {G, -28, 47},
          {G, -35, 90}}},
        {64, 7, {{R, 31, 95}, {G, -102, 74}, {R, 87, 50}, {B, -1, 29}, {B, -1, 104}, {C, 71, 41}, {G, 68, 45}}},
        {68, 7, {{R, 32, 66}, {R, 78, 77}, {R, -88, 75}, {R, -38, 57}, {G, -78, 77}, {B, 1, 101}, {B, -1, 35}}},
        {46, 8, {{R, 38, 43}, {G, 110, 53}, {R, 110, 56}, {R, 51, 82}, {G, -20, 42}, {R, -38, 45}, {B, 1, 165},
          {B, 1, 76}}},
        {139, 9, {{R, -90, 96}, {R, 80, 46}, {R, -75, 51}, {B, 1, 168}, {G, 26, 82}, {R, 108, 94}, {C, -67, 75},
          {R, -56, 82}, {R, -37, 100}}},
        {111, 7, {{R, 54, 47}, {G, -58, 41}, {B, 1, 154}, {R, -37, 46}, {C, -112, 71}, {G, -113, 50}, {C, 64, 76}}},
        {33, 7, {{G, 116, 46}, {G, 112, 53}, {R, 49, 63}, {G, -97, 86}, {B, 1, 155}, {R, -94, 77}, {R, 75, 51}}},
    },
    {
        {124, 8, {{R, 29, 82}, {G, 88, 96}, {R, -91, 99}, {R, -66, 81}, {C, -91, 99}, {G, 52, 40}, {R, -116, 72},
          {R, 18, 86}}},
        {83, 9, {{R, 40, 60}, {R, -51, 58}, {R, 91, 65}, {G, 115, 75}, {R, -43, 59}, {R, 42, 73}, {R, -117, 63},
          {R, 107, 72}, {C, -69, 56}}},
        {19, 9, {{R, 50, 55}, {G, 103, 100}, {C, 14, 73}, {R, 43, 57}, {R, 111, 94}, {C, -13, 44}, {R, -99, 50},
          {G, 36, 68}, {R, -100, 40}}},
        {47, 6, {{R, 78, 99}, {G, -82, 62}, {C, 53, 41}, {G, -43, 79}, {R, 38, 62}, {R, -117, 58}}},
        {32, 7, {{R, 71, 60}, {B, 1, 101}, {G, 100, 40}, {R, -57, 65}, {B, -1, 140}, {R, 20, 76}, {R, 47, 80}}},
        {23, 7, {{B, 1, 65}, {B, -1, 26}, {R, 18, 47}, {R, -16, 44}, {R, 31, 67}, {G, -106, 45}, {R, 12, 41}}},
        {123, 7, {{G, 13, 56}, {G, 82, 64}, {R, 46, 71}, {C, -83, 86}, {B, 1, 168}, {R, 71, 53}, {G, -59, 89}}},
        {126, 9, {{R, 89, 63}, {R, -29, 77}, {B, 1, 168}, {R, 31, 45}, {R, 96, 53}, {R, 17, 100}, {R, -16, 88},
          {R, -94, 42}, {C, -36, 41}}},
        {62, 7, {{G, 87, 75}, {B, 1, 114}, {R, -92, 81}, {R, -80, 42}, {G, -22, 64}, {R, -31, 73}, {R, 74, 73}}},
        {15, 6, {{B, 1, 134}, {G, 89, 44}, {G, -48, 50}, {G, 22, 92}, {G, 111, 60}, {R, -57, 63}}},
        {55, 7, {{G, 17, 67}, {B, 1, 128}, {R, 71, 57}, {R, -32, 55}, {G, 109, 44}, {R, -83, 40}, {R, 12, 54}}},
        {45, 7, {{G, 104, 80}, {R, 40, 80}, {R, -57, 91}, {R, 36, 94}, {R, -40, 64}, {G, 76, 75}, {B, -1, 82}}},
        {76, 8, {{B, 1, 61}, {R, 108, 44}, {R, 21, 67}, {G, -83, 50}, {R, 113, 53}, {R, -53, 96}, {R, 104, 54},
          {G, 45, 94}}},
        {53, 7, {{R, 83, 43}, {R, 20, 87}, {G, -13, 51}, {R, -87, 84}, {R, -45, 77}, {B, 1, 122}, {G, -17, 77}}},
        {153, 10, {{C, 41, 81}, {R, 112, 54}, {R, -51, 87}, {R, 43, 65}, {B, 1, 166}, {G, 104, 46}, {R, 35, 96},
          {R, -34, 75}, {G, 68, 46}, {G, 49, 83}}},
        {34, 8, {{G, 50, 56}, {R, -33, 77}, {R, 104, 47}, {B, -1, 114}, {C, 57, 76}, {R, 39, 48}, {R, -115, 59},
          {R, 97, 43}}},
    },
    {
        {80, 7, {{R, 49, 65}, {R, 32, 68}, {B, -1, 66}, {R, -87, 79}, {G, 22, 78}, {R, -86, 82}, {R, 25, 95}}},
        {78, 7, {{R, 27, 60}, {B, -1, 38}, {G, 108, 48}, {R, -81, 62}, {R, -104, 54}, {G, -116, 52}, {B, 1, 152}}},
        {198, 7, {{R, 38, 96}, {R, -47, 99}, {R, 17, 73}, {G, -81, 60}, {G, -14, 63}, {C, 103, 44}, {R, -91, 59}}},
        {47, 6, {{G, 40, 80}, {R, -82, 53}, {C, 43, 77}, {R, -53, 61}, {B, 1, 160}, {G, 22, 49}}},
        {56, 6, {{G, 111, 43}, {R, 17, 97}, {R, -63, 80}, {R, -23, 75}, {R, -14, 85}, {B, 1, 170}}},
        {23, 6, {{R, 82, 74}, {R, 50, 95}, {B, 1, 150}, {B, -1, 31}, {G, 103, 40}, {R, -33, 86}}},
        {24, 6, {{R, 49, 95}, {G, 27, 40}, {R, 80, 78}, {G, -100, 46}, {R, -20, 83}, {B, -1, 23}}},
        {18, 6, {{R, 61, 42}, {G, 101, 51}, {R, 107, 91}, {B, 1, 143}, {R, 56, 94}, {C, 111, 42}}},
        {85, 7, {{R, 32, 51}, {G, -12, 61}, {B, 1, 103}, {R, -38, 78}, {R, 71, 51}, {R, -67, 60}, {G, -50, 82}}},
        {8, 6, {{G, 34, 55}, {G, 83, 68}, {R, 84, 47}, {G, 111, 40}, {R, -102, 71}, {B, 1, 151}}},
        {64, 7, {{R, 29, 98}, {G, 21, 63}, {G, -82, 61}, {C, 95, 81}, {R, -75, 76}, {R, 29, 40}, {R, 30, 67}}},
        {1, 6, {{G, 14, 40}, {G, 74, 49}, {R, -101, 51}, {G, -114, 49}, {G, 116, 56}, {B, -1, 37}}},
        {65, 8, {{R, 29, 77}, {R, 25, 93}, {B, 1, 156}, {G, -113, 46}, {C, 46, 43}, {C, 14, 52}, {R, 109, 41},
          {R, -44, 54}}},
        {149, 7, {{R, -40, 76}, {R, 58, 89}, {B, -1, 139}, {G, -113, 42}, {R, 14, 58}, {C, -79, 58}, {R, 26, 42}}},
        {113, 5, {{R, 17, 61}, {G, 37, 59}, {R, -24, 96}, {G, -18, 51}, {C, 62, 61}}},
        {276, 7, {{R, 12, 52}, {R, 72, 55}, {R, -18, 57}, {B, 1, 164}, {C, -15, 53}, {G, 58, 57}, {B, -1, 28}}},
    },
};
}  // namespace chosen
using chosen::kBattles;

// The battle of this number, on a display with this seed: the four places in turn, or only `stay` when it is not less
// than 0. Those of a place follow each other through its list with a stride that is odd: all of them are seen before
// one comes back.
struct Pick {
  int place, battle;
};
inline Pick battle_of(uint32_t seed, uint32_t number, int stay) {
  constexpr uint32_t kPlaces = uint32_t(ArtilleryBattle::kPlaces);
  const uint32_t turn = hash32(seed, 3) % kPlaces + number;
  const uint32_t place = stay < 0 ? turn % kPlaces : uint32_t(stay), rank = stay < 0 ? turn / kPlaces : number;
  const uint32_t start = hash32(seed, 1, place), stride = hash32(seed, 2, place) | 1;
  return {int(place), int((start + rank * stride) % uint32_t(kEach))};
}

}  // namespace artillery
}  // namespace megazillo
