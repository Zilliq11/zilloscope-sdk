#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "getaway_city.h"

#include <algorithm>

#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace getaway {

static_assert(kDistrictCount == 3, "a district for each name of the option");

Rgb City::wall_color(int district, int wall) {
  if (wall < kMostWalls)
    return kDistricts[district].walls[wall];
  return wall < kMostWalls + kContainerCount ? kContainers[wall - kMostWalls] : kShopWall;
}
Rgb City::roof_color(int district, int roof) {
  if (roof < kMostRoofs)
    return kDistricts[district].roofs[roof];
  return roof < kMostRoofs + kContainerCount ? kContainers[roof - kMostRoofs] : kShopRoof;
}

void City::begin(int district, const Streets &streets, const Shop &shop, uint32_t seed, zilloscope::Rng rng) {
  district_ = district;
  streets_ = streets;
  shop_ = shop;
  seed_ = seed;
  rng_ = rng;
  made_ = 0;
  buildings_.clear();
  trees_.clear();
  yards_.clear();
}

void City::add_building_(Building::Kind kind, float x0, float y0, float x1, float y1, int height, int wall, int roof) {
  const District &district = kDistricts[district_];
  const int drawn_wall = draw_(district.wall_count);
  const int drawn_roof = draw_(district.roof_count);
  Building building;
  building.x0 = int16_t(pen::round(x0 * 16));
  building.y0 = int16_t(pen::round(y0 * 16));
  building.x1 = int16_t(pen::round(x1 * 16));
  building.y1 = int16_t(pen::round(y1 * 16));
  building.height = uint8_t(height);
  building.kind = kind;
  building.wall = uint8_t(wall < 0 ? drawn_wall : wall);
  building.roof = uint8_t(roof < 0 ? drawn_roof : roof);
  building.id = uint16_t(buildings_.size() + 1);
  const uint32_t look = hash32(building.id, 9);
  const int wide = int(x1 - x0), deep = int(y1 - y0);
  building.duct_x = uint8_t(4 + int(look & 31) % std::max(1, wide - 16));
  building.duct_y = uint8_t(4 + int(look >> 5 & 31) % std::max(1, deep - 14));
  building.top = Building::DUCTS;
  if (height > 38 && wide > 20)
    building.top = Building::HELIPAD;
  else if (look % 5 == 1)
    building.top = Building::SKYLIGHTS;
  else if (look % 5 == 2)
    building.top = Building::GARDEN;
  else if (look % 5 == 3 && wide > 16 && deep > 15)
    building.top = Building::POOL;
  buildings_.add(building);
}

void City::add_tree_(float x, float y, float radius) {
  Tree tree;
  tree.x = int16_t(pen::round(x * 16));
  tree.y = int16_t(pen::round(y * 16));
  tree.radius = uint8_t(radius * 16);
  tree.height = uint8_t(5 + radius);
  tree.id = uint16_t(trees_.size());
  trees_.add(tree);
}

void City::add_yard_(Yard::Kind kind, float x0, float y0, float x1, float y1) {
  yards_.add({int16_t(pen::round(x0)), int16_t(pen::round(y0)), int16_t(pen::ceil(x1)), int16_t(pen::ceil(y1)), kind});
}

bool City::build() {
  if (built())
    return false;
  // The outer columns last
  const int turn = (made_ / kRows + kOuter) % kColumns, row = made_ % kRows;
  const int column = turn < kColumns - kOuter ? turn : (turn + kOuter) % kColumns;
  Block &block = blocks_[column * kRows + row];
  block.x0 = int16_t(streets_.x[column] + kEdge);
  block.y0 = int16_t(streets_.y[row] + kEdge);
  block.x1 = int16_t(streets_.x[column + 1] - kEdge);
  block.y1 = int16_t(streets_.y[row + 1] - kEdge);
  block.buildings = uint16_t(buildings_.size());
  block.trees = uint16_t(trees_.size());
  block.yards = uint16_t(yards_.size());
  const District &district = kDistricts[district_];
  if (shop_.column == column && shop_.row == row) {
    block.kind = Block::SHOP;
    build_shop_(block);
  } else if (draw_(100) < district.park) {
    block.kind = Block::PARK;
    build_park_(block);
  } else {
    block.kind = Block::BUILT;
    switch (district.blocks) {
      case Blocks::TOWERS:
        build_towers_(block);
        break;
      case Blocks::HOUSES:
        build_houses_(block);
        break;
      default:
        build_docks_(block);
    }
    if (district.blocks != Blocks::DOCKS)  // trees on the pavements
      for (int x = block.x0 + 8; x < block.x1 - 6; x += 21) {
        if (draw_(3))
          add_tree_(float(x), float(block.y0) - 2.5f, 2.6f);
        if (draw_(3))
          add_tree_(float(x + 9), float(block.y1) + 2.5f, 2.6f);
      }
  }
  block.building_count = uint8_t(buildings_.size() - block.buildings);
  block.tree_count = uint8_t(trees_.size() - block.trees);
  block.yard_count = uint8_t(yards_.size() - block.yards);
  block.draw = hash32(seed_, uint32_t(column - kOuter), uint32_t(row));
  made_++;
  return true;
}

// The shop in the middle, a low building on each side.
void City::build_shop_(const Block &block) {
  const float middle = shop_.x, bottom = block.y1;
  add_yard_(Yard::LANE, middle - 8, bottom - 2, middle + 8, bottom + kPavement);
  add_building_(Building::SHOP, middle - 15, bottom - 27, middle + 15, bottom, 9, kWalls - 1, kRoofs - 1);
  const int left = 11 + draw_(8);
  add_building_(Building::TOWER, block.x0 + 1, block.y0 + 1, middle - 19, bottom - 2, left);
  const int right = 11 + draw_(8);
  add_building_(Building::TOWER, middle + 19, block.y0 + 1, block.x1 - 1, bottom - 2, right);
}

// Trees, none in the pond (the pond and the path: getaway_scenery.cpp).
void City::build_park_(const Block &block) {
  const int wide = block.x1 - block.x0, deep = block.y1 - block.y0;
  const float pond_x = float(block.x0) + float(wide) * 0.62f, pond_y = float(block.y0) + float(deep) / 2;
  for (int i = 0; i < 12; i++) {
    const int x = block.x0 + 4 + draw_(wide - 8);
    const int y = block.y0 + 4 + draw_(deep - 8);
    const float dx = (float(x) - pond_x) / 16, dy = (float(y) - pond_y) / 11;
    if (dx * dx + dy * dy > 1.2f)
      add_tree_(float(x), float(y), float(3 + draw_(3)));
  }
}

// One to three lots side by side, one out of three cut in two, one out of four much taller.
void City::build_towers_(const Block &block) {
  const District &district = kDistricts[district_];
  const int wide = block.x1 - block.x0, deep = block.y1 - block.y0, count = 1 + draw_(district.lots);
  int cuts[9] = {0};
  for (int i = 1; i < count; i++)
    cuts[i] = pen::round(float(wide * i) / float(count) + float(rng_.range(-5, 5)));
  cuts[count] = wide;
  for (int i = 0; i < count; i++) {
    const float x0 = float(block.x0 + cuts[i]) + 0.5f, x1 = float(block.x0 + cuts[i + 1]) - 0.5f;
    const float y0 = block.y0, y1 = block.y1;
    const bool tall = draw_(4) == 0;
    const int height = tall ? district.high - draw_(12) : district.low + draw_(18);
    if (draw_(3) == 0) {
      const float half = float((deep + 1) / 2);
      add_building_(Building::TOWER, x0, y0, x1, y0 + half, height);
      const int behind = district.low + draw_(14);
      add_building_(Building::TOWER, x0, y0 + half + 1, x1, y1, behind);
    } else {
      add_building_(Building::TOWER, x0, y0, x1, y1, height);
    }
  }
}

// Two rows of houses, their back to each other: a way to the garage, a pool or a tree.
void City::build_houses_(const Block &block) {
  const District &district = kDistricts[district_];
  const int wide = block.x1 - block.x0, count = std::max(1, wide / 25);
  const float each = float(wide) / float(count);
  for (int row = 0; row < 2; row++)
    for (int i = 0; i < count; i++) {
      const bool lower = row == 1;
      const float x = float(block.x0) + each * float(i) + 3 + float(draw_(3));
      const float y = float(lower ? block.y1 - 16 - draw_(3) : block.y0 + 2 + draw_(3));
      const float drive = x + 17;
      add_yard_(Yard::DRIVE, drive, lower ? y : float(block.y0 - kPavement), drive + 4,
                lower ? float(block.y1 + kPavement) : y + 12);
      const int height = district.low + draw_(district.high - district.low);
      add_building_(Building::HOUSE, x, y, x + 15, y + 13, height);
      const int garden = draw_(4);
      const float behind = lower ? y - 5 : y + 17;
      if (garden == 0) {
        add_yard_(Yard::POOL, x + 1, behind - 2, x + 10, behind + 3);
      } else if (garden < 3) {
        const float along = float(5 + draw_(8));
        add_tree_(x + along, behind, float(3 + draw_(2)));
      }
    }
}

// Two sheds, or rows of containers, up to three on top of each other.
void City::build_docks_(const Block &block) {
  const District &district = kDistricts[district_];
  if (draw_(5) < 3) {
    const int cut = pen::round(float((block.x1 - block.x0) * (40 + draw_(20))) / 100);
    const int one = district.low + draw_(district.high - district.low);
    add_building_(Building::SHED, block.x0 + 1, block.y0 + 1, block.x0 + cut, block.y1 - 1, one);
    const int other = district.low + draw_(8);
    add_building_(Building::SHED, block.x0 + cut + 6, block.y0 + 1, block.x1 - 1, block.y1 - 1, other);
    return;
  }
  for (int y = block.y0 + 2; y + 7 < block.y1; y += 11)
    for (int x = block.x0 + 2; x + 17 < block.x1; x += 20)
      if (const int high = draw_(4)) {
        const int wall = kMostWalls + draw_(kContainerCount);
        const int roof = kMostRoofs + draw_(kContainerCount);
        add_building_(Building::STACK, float(x), float(y), float(x + 17), float(y + 7), high * 6, wall, roof);
      }
}

}  // namespace getaway
}  // namespace megazillo
