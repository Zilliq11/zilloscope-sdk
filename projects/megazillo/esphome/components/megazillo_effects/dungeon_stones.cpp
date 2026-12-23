#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "dungeon_stones.h"

#include <cmath>

#include "cycles.h"
#include "dungeon_art.h"
#include "pen.h"

namespace megazillo {
namespace dungeon {

using namespace zilloscope;

namespace {

constexpr int kSide = Stones::kSide;
constexpr Inks kColors = make_inks(kInks);
constexpr int kHung = 16;  // the side of what hangs on a wall

constexpr bool hangings_fit() {
  for (const PlaceColors &place : kPlaces)
    if (place.hung.w != kHung || place.hung.h != kHung)
      return false;
  return true;
}
static_assert(hangings_fit(), "what hangs on the walls: 16 x 16");

// A draw in [0, 1) for a place of a stone.
float grain(int x, int y, int what) {
  return float(hash32(77, uint32_t(x), uint32_t(y), uint32_t(what)) % 1000) / 1000;
}

// Rows of stones, every other one half a stone further; their edges in the light at the top and on the left.
Rgb wall(int place, int x, int y) {
  const PlaceColors &colors = kPlaces[place];
  const int row = y / colors.high, along = (x + (row & 1) * (colors.wide >> 1)) % kSide;
  const int stone = along / colors.wide, u = along % colors.wide, v = y % colors.high;
  if (v == colors.high - 1 || y == kSide - 1 || u == colors.wide - 1 || along == kSide - 1) {
    if (place != FORGE)
      return colors.gap;
    return pen::scaled(colors.gap, grain(stone, row, 5) < 0.5f ? 0.25f : 0.72f);  // embers behind some of the stones
  }
  const int edge = u == 0 || v == 0 ? 0 : v >= colors.high - 2 || u == colors.wide - 2 ? 2 : 1;
  const float wear = 0.86f + 0.24f * grain(stone, row, 1) + 0.1f * (grain(x, y, 2) - 0.5f);
  const Rgb worn = pen::scaled(colors.wall[edge], wear);
  return place == SEWERS && grain(x >> 1, y >> 2, 3) < 0.16f ? pen::mixed(worn, kMoss, 0.45f) : worn;
}

Rgb hung(int place, int x, int y) {
  constexpr int kFrom = (kSide - kHung) / 2, kTo = kFrom + kHung;
  if (x >= kFrom && x < kTo && y >= kFrom && y < kTo) {
    const char key = kPlaces[place].hung.rows[y - kFrom][x - kFrom];
    if (key != '.')
      return kColors.of[uint8_t(key)];
  }
  return place == SEWERS && y >= kTo && x >= 11 && x < 21 ? kSludge : wall(place, x, y);
}

// A doorway, and seven steps that go down in the dark.
Rgb stairs(int place, int x, int y) {
  const Rgb light = kPlaces[place].wall[0], dark = kPlaces[place].wall[2];
  if (x < 5 || x > 26 || y < 4)
    return x == 4 || x == 27 || y == 3 ? light : wall(place, x, y);
  constexpr int kSteps = 7, kEdges[kSteps] = {28, 24, 21, 19, 17, 16, 15};  // the first row of each step
  const float aside = std::fabs(float(x) - 15.5f);
  if (y < kEdges[kSteps - 1])
    return y > 6 && aside < 4 + float(y - 4) * 0.02f ? kDepths : pen::scaled(dark, 0.18f + (aside - 4) * 0.05f);
  int step = 0;
  while (y < kEdges[step])
    step++;
  if (aside > 10.5f - float(step) * 1.2f)
    return pen::scaled(dark, 0.75f - float(step) * 0.09f);
  return y == kEdges[step] ? pen::scaled(light, 1 - float(step) * 0.12f)
                           : pen::scaled(dark, 0.6f - float(step) * 0.12f);
}

Rgb floor(int place, int x, int y) {
  if (place == SEWERS && x > 12 && x < 20)
    return pen::mixed(kWater[0], kWater[1], grain(x, y >> 1, 6) * 0.5f);
  const Rgb *slabs = kPlaces[place].floor;
  const int slab = place == TEMPLE ? 16 : 32;
  if (x % slab == 0 || y % slab == 0)
    return pen::scaled(slabs[1], 0.55f);
  return pen::scaled(slabs[1 - ((x / 16 + y / 16) & 1)], 0.88f + 0.22f * grain(x, y, 7));
}

Rgb roof(int place, int x, int y) {
  return pen::scaled(kPlaces[place].roof, x % 16 == 0 || y % 16 == 0 ? 0.5f : 0.85f + 0.3f * grain(x, y, 8));
}

// Planks, two iron bars and a lock, in a frame of stone: its first three rows and columns, and the last ones.
Rgb door(int place, int x, int y) {
  if (x < 3 || x > 28 || y < 3)
    return kPlaces[place].wall[x == 2 || x == 29 || y == 2 ? 2 : 0];
  if (y == 9 || y == 10 || y == 23 || y == 24)
    return kBars[y & 1];
  if ((x == 24 || x == 25) && (y == 16 || y == 17))
    return kLock;
  const int across = (x - 3) % 5;
  return across == 4 ? kPlankGap : pen::scaled(kPlanks, across == 0 ? 1.2f : 0.8f + 0.3f * grain(x, y >> 2, 9));
}

Rgb stone(int place, int pattern, int x, int y) {
  switch (pattern) {
    case Stones::WALL:
      return wall(place, x, y);
    case Stones::HUNG:
      return hung(place, x, y);
    case Stones::STAIRS:
      return stairs(place, x, y);
    case Stones::FLOOR:
      return floor(place, x, y);
    case Stones::ROOF:
      return roof(place, x, y);
    default:
      return door(place, x, y);
  }
}

}  // namespace

void Stones::paint(int rows) { paint_rows_(rows, stone); }

}  // namespace dungeon
}  // namespace megazillo
