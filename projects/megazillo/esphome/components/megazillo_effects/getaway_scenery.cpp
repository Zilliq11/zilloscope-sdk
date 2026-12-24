#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "getaway_scenery.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace getaway {

namespace fx = zilloscope::fx;

namespace {

// The middle of a street is the middle of a pixel of the ground: its road goes to 10.5 on each side, its pavement to
// 15.5.
constexpr float kRoadEnd = kRoad - 0.5f, kPavementEnd = kEdge - 0.5f;
// Along a street, from the middle of the one it crosses: the crossing, where to stop, the line in the middle.
constexpr float kBandFrom = 12.5f, kBandTo = 16.5f, kStopFrom = 18.5f, kStopTo = 19.5f, kDashesFrom = 20.5f;

constexpr Rgb kWhiteLine(222, 222, 216), kYellowLine(236, 206, 96);
constexpr Rgb kGrass(72, 152, 56), kSand(206, 190, 140), kWater(58, 140, 206), kYardStone(120, 118, 116);
constexpr Rgb kLaneStone(96, 96, 102), kDriveStone(170, 164, 156), kPoolWater(70, 190, 230);
constexpr float kShadow = 0.62f;                     // what is left of the light in a shadow
constexpr float kShadowLong = 0.4f, kShadowSlope = 0.7f;  // for a pixel of height: across, and along for one across

constexpr float kFaces[4] = {0.62f, 0.95f, 0.78f, 1.08f};  // the light on the walls: north, south, west, east

// The walls: floors of 6 pixels above the shops, a window of 3 by 3 each 5 pixels.
constexpr float kSignLow = 4, kShopHigh = 6, kShopWide = 11, kFloor = 6, kWindowFrom = 1.6f, kWindowHigh = 3;
constexpr Rgb kGlassDark(66, 92, 122), kGlassBright(214, 236, 250), kShopGlass(130, 170, 190);
constexpr Rgb kHouseGlass(90, 130, 160), kHouseLit(255, 214, 120), kShopLit(255, 224, 160);
constexpr uint32_t kWindowLit[4] = {packed({255, 212, 110}), packed({255, 198, 104}), packed({255, 184, 100}),
                                    packed({255, 170, 96})};
constexpr uint32_t kDoorOpen = packed({16, 16, 22}), kDoorSlats = packed({135, 141, 151});

uint32_t scaled(Rgb c, float k) { return packed(pen::scaled(c, k)); }
// k: 256 for the whole of `to`.
inline uint32_t blended(uint32_t from, uint32_t to, uint32_t k) {
  const uint32_t left = 256 - k;
  const uint32_t red_blue = ((from & 0xFF00FF) * left + (to & 0xFF00FF) * k) >> 8 & 0xFF00FF;
  const uint32_t green = ((from & 0xFF00) * left + (to & 0xFF00) * k) >> 8 & 0xFF00;
  return red_blue | green;
}
inline uint32_t read(const uint8_t *q) { return uint32_t(q[0]) | uint32_t(q[1]) << 8 | uint32_t(q[2]) << 16; }
inline uint32_t dimmed(uint32_t c, uint32_t light) {  // light: a colour, 255 for all of it
  return ((c & 255) * (light & 255) >> 8) | ((c >> 8 & 255) * (light >> 8 & 255) & 0xFF00) |
         ((c >> 16) * (light >> 16) & 0xFF00) << 8;
}

// How much of something that comes back every `period`, `wide` long, there is from 0 to v.
inline float amount(float v, float period, float per, float wide) {
  const float turns = fx::floor(v * per);
  return turns * wide + std::min(v - turns * period, wide);
}
// How much of a pattern shows when it comes back every so many pixels: nothing of what is too thin for the display.
float sharpness(float pixels) { return std::clamp((pixels - 2) / 1.5f, 0.0f, 1.0f); }

}  // namespace

Scenery::Scenery() {
  for (int y = 0; y < kGrainHigh; y++)
    for (int x = 0; x < kGrainWide; x++)
      grain_[y][x] = uint8_t(hash32(17, uint32_t(x), uint32_t(y)) >> 13 & (kGrains - 1));
  for (int i = 0; i < 256; i++)
    dice_[i] = uint8_t(hash32(23, uint32_t(i)) >> 11);
  for (int i = 0; i < kMostHigh; i++)
    swell_[i] = Eye::kHigh / (Eye::kHigh - float(i));
  for (int i = 0; i < 32; i++)
    leaves_[i] = scaled(kLeaves, 0.48f + 0.028f * float(i));
}

// ======================= what is seen =======================

void Scenery::look(const City &city, const Eye &eye, float dark, const float (&ambient)[3]) {
  city_ = &city;
  eye_ = eye;
  dark_ = dark;
  ambient_ = packed(Rgb(fx::channel(ambient[0] * 255), fx::channel(ambient[1] * 255), fx::channel(ambient[2] * 255)));
  lit_ = 0;
  for (int i = 0; i < 16; i++)
    if (dark > 0.3f + float(i) * 0.035f)
      lit_ |= 1u << i;
  // What is thin fades as the eye goes up: another table for each 16th of the zoom.
  const int sharp = pen::round(std::min(eye.zoom, 2.0f) * 16);
  if (city.district() != mixed_district_ || sharp != mixed_sharp_)
    mix_colors_(city.district(), sharp);
  find_blocks_();
}

void Scenery::mix_colors_(int district, int sharp) {
  const District &place = kDistricts[district];
  const float zoom = float(sharp) / 16, rough = std::min(zoom, 1.0f);
  const auto grains = [rough](uint32_t (&out)[kGrains], Rgb c, float k, float spread) {
    for (int g = 0; g < kGrains; g++)
      out[g] = scaled(c, k * (1 + (float(g) - 3.5f) / 3.5f * spread * rough));
  };
  const auto ground = [&](int kind, Rgb c, float k = 1) {
    grains(ground_[kind][0], c, k, 0.06f);
    grains(ground_[kind][1], c, k * kShadow, 0.06f);
  };
  ground(ROAD, place.road);
  for (int part = 1; part <= kPart; part++) {
    const float k = float(part) / kPart;
    ground(WHITE + part - 1, pen::mixed(place.road, kWhiteLine, k));
    ground(YELLOW + part - 1, pen::mixed(place.road, kYellowLine, k));
    ground(KERB + part - 1, place.walk, 1 + 0.14f * k);
    ground(JOINT + part - 1, place.walk, 1 - 0.14f * k);
  }
  ground(WALK, place.walk);
  ground(LOT, place.lot);
  ground(GRASS, kGrass);
  ground(PATH, kSand);
  ground(WATER, kWater);
  ground(YARD, kYardStone);
  ground(LANE, kLaneStone);
  ground(DRIVE, kDriveStone);
  ground(POOL, kPoolWater);

  const float fine = 1 - 0.12f * sharpness(zoom * 2.2f), tile = 1 - 0.1f * sharpness(zoom * 3.2f);
  const float tones[kTones] = {1, 1.3f, 0.8f, 0.88f, fine, 1.12f, 1.12f * tile, 0.8f * tile};
  for (int roof = 0; roof < City::kRoofs; roof++)
    for (int tone = 0; tone < kTones; tone++)
      grains(roofs_[roof][tone], City::roof_color(district, roof), tones[tone], 0.04f);
  static constexpr struct {
    Rgb color;
    float k, spread;
  } kMade[kMaterials] = {
      {{104, 108, 118}, 1, 0.04f},     // PAD
      {{240, 210, 70}, 1, 0.04f},      // PAD_RING
      {{240, 240, 236}, 1, 0.04f},     // PAD_LETTER
      {{224, 240, 248}, 1, 0.04f},     // FRAME
      {{112, 168, 206}, 1, 0.04f},     // GLASS
      {{84, 156, 66}, 1, 0.2f},        // PLANTS
      {{214, 196, 150}, 1, 0.06f},     // GRAVEL
      {{238, 234, 222}, 1, 0.04f},     // TILES
      {{60, 176, 226}, 1, 0.04f},      // BASIN
      {{244, 120, 90}, 1, 0.04f},      // PARASOL
      {{176, 180, 184}, 0.92f, 0.04f}, // METAL
      {{176, 180, 184}, 1.2f, 0.04f},  // METAL_LIGHT
      {{176, 180, 184}, 0.55f, 0.04f}, // METAL_DARK
      {{196, 220, 232}, 1, 0.04f},     // SKYLIGHT
      {kShopInk, 1, 0.02f},            // SHOP_EDGE
  };
  for (int i = 0; i < kMaterials; i++)
    grains(materials_[i], kMade[i].color, kMade[i].k, kMade[i].spread);
  if (district != mixed_district_)
    for (int wall = 0; wall < City::kWalls; wall++)
      for (int face = 0; face < 4; face++)
        walls_[wall][face] = scaled(City::wall_color(district, wall), kFaces[face]);
  mixed_district_ = district;
  mixed_sharp_ = sharp;
}

void Scenery::find_blocks_() {
  constexpr float kAround = kPavement + 3;  // the trees of the pavements
  const float wide = float(kWidth / 2) * eye_.per_pixel + kAround, high = float(kHeight / 2) * eye_.per_pixel + kAround;
  seen_count_ = 0;
  for (int column = 0; column < City::kColumns; column++) {
    const City::Block &top = city_->block(column, 0);
    const float dx = std::max({float(top.x0) - eye_.x, 0.0f, eye_.x - float(top.x1)});
    if (dx > wide)
      continue;
    for (int row = 0; row < City::kRows; row++) {
      const City::Block &block = city_->block(column, row);
      const float dy = std::max({float(block.y0) - eye_.y, 0.0f, eye_.y - float(block.y1)});
      if (dy > high)
        continue;
      const float far = dx * dx + dy * dy;
      int i = seen_count_++;
      for (; i > 0 && seen_[i - 1].far < far; i--)
        seen_[i] = seen_[i - 1];
      seen_[i] = {int8_t(column), int8_t(row), far};
    }
  }
}

// ======================= the ground =======================

void Scenery::read_axis_(const int16_t *streets, int count, float from, float step, int size, Slot *slots) {
  const float per = 1 / step, half = step / 2;
  const auto quarters = [per](float part) { return uint8_t(std::max(part, 0.0f) * per * kPart + 0.5f); };
  int near = 0;
  for (int i = 0; i < size; i++) {
    const float start = from + float(i) * step, end = start + step, at = start + half;
    while (near + 1 < count && float(streets[near + 1]) + 0.5f - at < at - (float(streets[near]) + 0.5f))
      near++;
    const float over = at - (float(streets[near]) + 0.5f), away = std::fabs(over);
    // What the pixel has of the places from a to b, away from the middle of the street
    const auto part = [&](float a, float b) {
      return quarters(std::min(away + half, b) - std::max(away - half, a));
    };
    Slot slot{};
    slot.side = over < 0 ? -1 : 1;
    slot.block = int8_t(over < 0 ? near - 1 : near);
    if (slot.block >= count - 1)
      slot.block = -1;
    if (away < kRoadEnd) {
      slot.zone = Slot::STREET;
      const float middle = float(streets[near]);
      slot.stripes = quarters(amount(end - middle + 64, 4, 0.25f, 2) - amount(start - middle + 64, 4, 0.25f, 2));
      slot.middle = quarters(std::min(end, middle + 1) - std::max(start, middle));
    } else {
      slot.zone = away < kPavementEnd ? Slot::PAVEMENT : Slot::INSIDE;
      slot.joint = quarters(amount(end, 6, 1 / 6.0f, 1) - amount(start, 6, 1 / 6.0f, 1));
      slot.kerb = part(kRoadEnd, kRoadEnd + 1);
      slot.band = part(kBandFrom, kBandTo);
      slot.stop = part(kStopFrom, kStopTo);
      if (away > kDashesFrom)
        slot.dashes = quarters(amount(end, 10, 0.1f, 6) - amount(start, 10, 0.1f, 6));
    }
    slots[i] = slot;
  }
}

// The kinds of ground along a row, without what lies on the blocks.
void Scenery::make_line_(const Slot &row) {
  const auto both = [](int a, int b) { return (a * b + 2) >> 2; };
  const auto road = [](int white, int yellow) {
    return uint8_t(white ? WHITE + white - 1 : yellow ? YELLOW + yellow - 1 : ROAD);
  };
  int block = -2;
  uint8_t inside = LOT;
  for (int x = 0; x < kWidth; x++) {
    const Slot &column = columns_[x];
    uint8_t kind;
    if (row.zone == Slot::STREET) {
      if (column.zone == Slot::STREET)
        kind = ROAD;
      else
        kind = road(std::max(both(column.band, row.stripes), column.side != row.side ? int(column.stop) : 0),
                    both(column.dashes, row.middle));
    } else if (column.zone == Slot::STREET) {
      kind = road(std::max(both(row.band, column.stripes), column.side == row.side ? int(row.stop) : 0),
                  both(row.dashes, column.middle));
    } else if (row.zone == Slot::PAVEMENT || column.zone == Slot::PAVEMENT) {
      const int kerb = row.zone == column.zone ? std::max(row.kerb, column.kerb)
                                               : row.zone == Slot::PAVEMENT ? row.kerb : column.kerb;
      const int joint = row.zone == Slot::PAVEMENT ? column.joint : row.joint;
      kind = uint8_t(kerb ? KERB + kerb - 1 : joint ? JOINT + joint - 1 : WALK);
    } else {
      if (column.block != block) {
        block = column.block;
        inside = LOT;
        if (block >= 0 && row.block >= 0) {
          const City::Block::Kind is = city_->block(block, row.block).kind;
          inside = is == City::Block::PARK ? GRASS : is == City::Block::SHOP ? YARD : LOT;
        }
      }
      kind = inside;
    }
    line_[x] = kind;
  }
}

// What lies on the blocks of this row: pools, ways to the garages, the pond of a park and its path.
void Scenery::add_yards_(int y, int row_block, uint8_t *line) const {
  static constexpr uint8_t kKinds[] = {DRIVE, POOL, LANE};  // in the order of Yard::Kind
  const float at = eye_.y + (float(y) + 0.5f - kHeight / 2) * eye_.per_pixel;
  const auto lay = [&](float x0, float x1, uint8_t kind) {
    const int from = first(eye_.across(x0), 0, kWidth), to = first(eye_.across(x1), 0, kWidth);
    if (from < to)
      std::memset(line + from, kind, size_t(to - from));
  };
  for (int i = 0; i < seen_count_; i++) {
    if (seen_[i].row != row_block)
      continue;
    const City::Block &block = city_->block(seen_[i].column, row_block);
    if (block.kind != City::Block::PARK) {
      for (const Yard &yard : city_->yards(block))
        if (at >= yard.y0 && at < yard.y1)
          lay(yard.x0, yard.x1, kKinds[yard.kind]);
      continue;
    }
    if (at < block.y0 || at >= block.y1)
      continue;
    const float wide = float(block.x1 - block.x0), deep = float(block.y1 - block.y0), per = 1 / deep;
    const float path = float(block.x0) + (at - float(block.y0)) * wide * per, half = std::max(90 * per, eye_.per_pixel);
    lay(std::max(path - half, float(block.x0)), std::min(path + half, float(block.x1)), PATH);
    const float middle = float(block.x0) + wide * 0.62f, dy = (at - float(block.y0) - deep / 2) / 8;
    if (dy * dy < 1.35f) {
      const float shore = 13 * std::sqrt(1.35f - dy * dy);
      lay(middle - shore, middle + shore, PATH);
    }
    if (dy * dy < 1) {
      const float water = 13 * std::sqrt(1 - dy * dy);
      lay(middle - water, middle + water, WATER);
    }
  }
}

// The pixels that a roof hides: the ground is not drawn there.
void Scenery::cover_(const Building &building) {
  const float top = eye_.zoom * swell_[building.height];
  const float x0 = kWidth / 2 + (float(building.x0) / 16 - eye_.x) * top;
  const float x1 = kWidth / 2 + (float(building.x1) / 16 - eye_.x) * top;
  const int from = first(x0, 0, kWidth), to = first(x1, 0, kWidth);
  if (to - from < 8)
    return;
  const int bottom = first(kHeight / 2 + (float(building.y1) / 16 - eye_.y) * top, 0, kHeight);
  for (int y = first(kHeight / 2 + (float(building.y0) / 16 - eye_.y) * top, 0, kHeight); y < bottom; y++)
    covered_.fill(y, from, to);
}

// A shadow: the foot of what stands there slides to the lower right as it goes up.
void Scenery::cast_(float x0, float y0, float x1, float y1, float height) {
  const float along = height * kShadowLong * eye_.zoom;
  const float left = eye_.across(x0), right = eye_.across(x1), top = eye_.along(y0), bottom = eye_.along(y1);
  if (right + along < 0 || left > kWidth)
    return;
  const int to = first(bottom + along * kShadowSlope, 0, kHeight);
  for (int y = first(top, 0, kHeight); y < to; y++) {
    const float at = float(y) + 0.5f;
    const float least = std::max(0.0f, (at - bottom) * (1 / kShadowSlope));
    const float most = std::min(along, (at - top) * (1 / kShadowSlope));
    shaded_.fill(y, first(left + least, 0, kWidth), first(right + most, 0, kWidth));
  }
}

void Scenery::draw_ground(uint8_t *pixels) {
  covered_.clear();
  shaded_.clear();
  for (int i = 0; i < seen_count_; i++) {
    for (const Building &building : city_->buildings(seen(i))) {
      cover_(building);
      cast_(float(building.x0) / 16, float(building.y0) / 16, float(building.x1) / 16, float(building.y1) / 16,
            building.height);
    }
    for (const Tree &tree : city_->trees(seen(i))) {
      const float x = float(tree.x) / 16, y = float(tree.y) / 16, half = float(tree.radius) * (0.7f / 16);
      cast_(x - half, y - half, x + half, y + half, tree.height);
    }
  }
  const float left = eye_.x - float(kWidth / 2) * eye_.per_pixel, top = eye_.y - float(kHeight / 2) * eye_.per_pixel;
  read_axis_(city_->streets().x, kStreetsX, left, eye_.per_pixel, kWidth, columns_);
  read_axis_(city_->streets().y, kStreetsY, top, eye_.per_pixel, kHeight, rows_);
  for (int x = 0; x < kWidth; x++)
    grain_x_[x] = uint8_t(down(left + (float(x) + 0.5f) * eye_.per_pixel) & (kGrainWide - 1));

  uint8_t line[kWidth];
  for (int y = 0; y < kHeight; y++) {
    const Slot &row = rows_[y];
    if (y == 0 || !row.same(rows_[y - 1]))
      make_line_(row);
    const uint8_t *kinds = line_;
    if (row.zone != Slot::STREET && row.block >= 0) {
      std::memcpy(line, line_, sizeof(line));
      add_yards_(y, row.block, line);
      kinds = line;
    }
    const uint8_t *grain = grain_[down(top + (float(y) + 0.5f) * eye_.per_pixel) & (kGrainHigh - 1)];
    const uint8_t *across = grain_x_;
    uint8_t *q = pixels + y * kWidth * 3;
    const auto put = [&](uint32_t shade) {
      write(q, (&ground_[0][0][0])[(uint32_t(*kinds) * 2 + (shade & 1)) * kGrains + grain[*across]]);
    };
    for (int word = 0; word < Mask::kWords; word++) {
      uint32_t open = ~covered_.row(y)[word], shade = shaded_.row(y)[word];
      if (!open) {
        q += 32 * 3;
        kinds += 32;
        across += 32;
      } else if (open == ~0u) {
        for (int i = 0; i < 32; i++, q += 3, kinds++, across++, shade >>= 1)
          put(shade);
      } else {
        for (int i = 0; i < 32; i++, q += 3, kinds++, across++, shade >>= 1, open >>= 1)
          if (open & 1)
            put(shade);
      }
    }
  }
}

// ======================= what stands =======================

void Scenery::draw_buildings(uint8_t *pixels, Mask &shining, bool shut) {
  pixels_ = pixels;
  shining_ = &shining;
  shut_ = shut;
  constexpr int kMost = City::kMostBuildings + City::kMostTrees;
  struct Thing {
    float far;
    int8_t building, tree;  // one of them, -1 for the other
  } things[kMost];
  for (int i = 0; i < seen_count_; i++) {
    const auto buildings = city_->buildings(seen(i));
    const auto trees = city_->trees(seen(i));
    int count = 0;
    const auto add = [&](float far, int building, int tree) {
      int k = count++;
      for (; k > 0 && things[k - 1].far < far; k--)
        things[k] = things[k - 1];
      things[k] = {far, int8_t(building), int8_t(tree)};
    };
    for (const Building &b : buildings) {
      const float x0 = float(b.x0) / 16 - eye_.x, x1 = eye_.x - float(b.x1) / 16;
      const float y0 = float(b.y0) / 16 - eye_.y, y1 = eye_.y - float(b.y1) / 16;
      const float dx = std::max({x0, 0.0f, x1}), dy = std::max({y0, 0.0f, y1});
      if (dx * eye_.zoom < kWidth / 2 && dy * eye_.zoom < kHeight / 2)
        add(dx * dx + dy * dy, int(&b - buildings.from), -1);
    }
    for (const Tree &t : trees) {
      const float dx = float(t.x) / 16 - eye_.x, dy = float(t.y) / 16 - eye_.y;
      if (eye_.sees(float(t.x) / 16, float(t.y) / 16, float(t.radius) / 16 + 1))
        add(dx * dx + dy * dy, -1, int(&t - trees.from));
    }
    for (int k = 0; k < count; k++)
      if (things[k].tree < 0)
        draw_building_(buildings.from[things[k].building]);
      else
        draw_tree_(trees.from[things[k].tree]);
  }
}

void Scenery::draw_tree_(const Tree &tree) {
  const float top = eye_.zoom * swell_[tree.height], r = float(tree.radius) / 16 * eye_.zoom * 1.12f;
  const float x = kWidth / 2 + (float(tree.x) / 16 - eye_.x) * top;
  const float y = kHeight / 2 + (float(tree.y) / 16 - eye_.y) * top;
  // Between the shade and the light, in 16ths of the 32 greens: the grain of the leaves, and a slope to the lower right
  const int slope = int(0.16f / 0.028f * 16 / r), column = pen::round(x) - int(tree.id * 7 & 31), row = pen::round(y);
  Pen::rows_of_disc(x, y, r, [&](int j, int left, int right) {
    const uint8_t *grain = grain_[(j - row) & (kGrainHigh - 1)];
    uint8_t *q = pixels_ + (j * kWidth + left) * 3;
    int light = int((8.6f * 16) + (x - float(left) + y - float(j)) * float(slope));
    for (int i = left; i <= right; i++, q += 3, light -= slope)
      write(q, leaves_[(light + grain[(i - column) & (kGrainWide - 1)] * 29) >> 4 & 31]);
    shining_->erase(j, left, right + 1);
  });
}

void Scenery::draw_building_(const Building &building) {
  const float top = eye_.zoom * swell_[building.height];
  const float west = float(building.x0) / 16 - eye_.x, east = float(building.x1) / 16 - eye_.x;
  const float north = float(building.y0) / 16 - eye_.y, south = float(building.y1) / 16 - eye_.y;
  if (north > 0)
    draw_wall_<false>(building, 0, north, west, east, top);
  if (south < 0)
    draw_wall_<false>(building, 1, south, west, east, top);
  if (west > 0)
    draw_wall_<true>(building, 2, west, north, south, top);
  if (east < 0)
    draw_wall_<true>(building, 3, east, north, south, top);
  draw_roof_(building, top);
}

// A wall that the eye sees, from its foot to the roof. kDown: a wall to the west or to the east, whose lines are
// columns of the display. edge: how far it is from under the eye, across its lines; low and high: its two ends, along
// them.
template<bool kDown>
void Scenery::draw_wall_(const Building &building, int face, float edge, float low, float high, float top) {
  constexpr int kLines = kDown ? kWidth : kHeight, kLong = kDown ? kHeight : kWidth;
  constexpr float kMiddle = kLines / 2, kAlong = kLong / 2;
  const float foot = kMiddle + edge * eye_.zoom, head = kMiddle + edge * top;
  const int from = first(std::min(foot, head), 0, kLines), to = first(std::max(foot, head), 0, kLines);
  if (from >= to)
    return;
  const float per_edge = 1 / edge, thick_at = Eye::kHigh * eye_.zoom * std::fabs(per_edge);
  const uint32_t plain = walls_[building.wall][face];
  const uint32_t in_the_dark = dimmed(plain, ambient_);
  const int foot_low = first(kAlong + low * eye_.zoom), foot_high = first(kAlong + high * eye_.zoom);
  const float k = kFaces[face];

  for (int line = from; line < to; line++) {
    const float scale = (float(line) + 0.5f - kMiddle) * per_edge, per = 1 / scale;
    const float height = Eye::kHigh * (1 - eye_.zoom * per);
    int start = first(kAlong + low * scale), end = first(kAlong + high * scale);
    if (!kDown) {  // a pixel under the wall that it meets in the corner: nothing shows between them
      if (low > 0)
        start = std::max(start - 1, std::min(start, foot_low));
      if (high < 0)
        end = std::min(end + 1, std::max(end, foot_high));
    }
    start = std::max(start, 0);
    end = std::min(end, kLong);
    if (start >= end)
      continue;
    const float u = std::max((float(start) + 0.5f - kAlong) * per - low, 0.0f);  // from the end of the wall
    // What of the wall this line shows, and how much of it is between two heights: nothing comes and goes that is
    // thinner
    const float thick = std::max(thick_at * per * per, 0.01f), per_thick = 1 / thick;
    const float down_to = height - thick / 2, up_to = down_to + thick;
    const auto part = [&](float a, float b) {
      return uint32_t(std::clamp((std::min(up_to, b) - std::max(down_to, a)) * per_thick, 0.0f, 1.0f) * 256);
    };

    // Each pixel of the line, in turn: draw(pixel, its word of `shining`, its bit)
    const auto each = [&](const auto &draw) {
      uint8_t *q = pixels_ + (kDown ? start * kWidth + line : line * kWidth + start) * 3;
      uint32_t *word = shining_->row(kDown ? start : line) + ((kDown ? line : start) >> 5);
      uint32_t bit = 1u << ((kDown ? line : start) & 31);
      for (int i = start; i < end; i++) {
        draw(q, *word, bit);
        if (kDown) {
          q += kWidth * 3;
          word += Mask::kWords;
        } else {
          q += 3;
          bit <<= 1;
          if (!bit) {
            bit = 1;
            word++;
          }
        }
      }
    };
    const auto fill = [&](uint32_t c) {
      each([c](uint8_t *q, uint32_t &word, uint32_t bit) {
        write(q, c);
        word &= ~bit;
      });
    };
    // A pattern that comes back every `period` pixels: something from `a`, `wide` long. pick(number, colour) gives its
    // colour, and whether it shines.
    const auto cells = [&](float period, float a, float wide, uint32_t around, const auto &pick) {
      const float per_period = 65536 / period;
      uint32_t at = uint32_t(u * per_period);
      const uint32_t step = uint32_t(per * per_period);
      const uint32_t begin = uint32_t(a * per_period), size = uint32_t(wide * per_period);
      uint32_t last = ~0u, color = 0;
      bool lit = false;
      each([&](uint8_t *q, uint32_t &word, uint32_t bit) {
        const bool in = (at & 0xFFFF) - begin < size;
        if (in && at >> 16 != last) {
          last = at >> 16;
          lit = pick(last, color);
        }
        at += step;
        write(q, in ? color : around);
        if (in && lit)
          word |= bit;
        else
          word &= ~bit;
      });
    };

    switch (building.kind) {
      case Building::HOUSE: {
        const uint32_t glass = part(2, 5);
        if (glass < 16) {
          fill(plain);
          break;
        }
        const bool lit = dark_ > 0.3f + float(building.id & 7) * 0.05f;
        const uint32_t color =
            lit ? blended(in_the_dark, packed(kHouseLit), glass) : blended(plain, scaled(kHouseGlass, k), glass);
        cells(6, 2, 3, plain, [&](uint32_t, uint32_t &c) {
          c = color;
          return lit;
        });
        break;
      }
      case Building::STACK: {  // a dark line under each container
        const float storey = kFloor * fx::floor(height * (1 / kFloor) + 0.5f);
        const uint32_t base = blended(plain, 0, part(storey, storey + 0.8f) * 102 >> 8);
        const uint32_t rib = blended(base, 0, uint32_t(41 * sharpness(2 * scale)));
        cells(2, 1, 1, base, [&](uint32_t, uint32_t &c) {
          c = rib;
          return false;
        });
        break;
      }
      case Building::SHED: {
        const uint32_t rib = blended(plain, 0, uint32_t(26 * sharpness(4 * scale)));
        cells(4, 2, 2, plain, [&](uint32_t, uint32_t &c) {
          c = rib;
          return false;
        });
        break;
      }
      case Building::SHOP: {  // on its lower side, the door that the car goes through
        const uint32_t open = face == 1 ? part(0, 7) : 0;
        if (open < 16) {
          fill(plain);
          break;
        }
        const uint32_t door = blended(plain, shut_ ? kDoorSlats : kDoorOpen, open);
        cells(high - low, (high - low) / 2 - 7, 14, plain, [&](uint32_t, uint32_t &c) {
          c = door;
          return false;
        });
        break;
      }
      default: {
        const uint32_t own = uint32_t(building.id) * 8 + uint32_t(face);
        const uint32_t sign = part(kSignLow, kShopHigh), shop = part(0, kSignLow);
        if (shop >= 16) {
          const uint32_t between = blended(plain, 0, shop * 77 >> 8);
          cells(kShopWide, 1.4f, kShopWide - 1.4f, between, [&](uint32_t number, uint32_t &c) {
            const bool lit = dark_ > 0.25f + float(hash32(own, number) >> 8 & 7) * 0.04f;
            c = lit ? blended(in_the_dark, packed(kShopLit), shop) : blended(plain, scaled(kShopGlass, k), shop);
            return lit;
          });
        } else if (sign < 160) {
          // The windows of a floor. A line of the display may see several of them, and then has its part of glass
          const auto glass_under = [](float z) {
            const float floors = fx::floor(z * (1 / kFloor));
            return floors * kWindowHigh + std::clamp(z - floors * kFloor - kWindowFrom, 0.0f, kWindowHigh);
          };
          const float under = glass_under(std::max(down_to - kShopHigh, 0.0f));
          const float over = glass_under(std::max(up_to - kShopHigh, 0.0f));
          const uint32_t glass = uint32_t(std::clamp((over - under) * per_thick, 0.0f, 1.0f) * 256);
          if (glass < 16) {
            fill(plain);
          } else {
            const float bright = 0.7f + 0.3f * k;
            const uint32_t dark_glass = blended(plain, scaled(kGlassDark, bright), glass);
            const uint32_t bright_glass = blended(plain, scaled(kGlassBright, bright), glass);
            const uint32_t floor = uint32_t(std::max(int((height - kShopHigh) * (1 / kFloor)), 0));
            const uint32_t row = dice_[(own * 5 + floor * 37) & 255];
            cells(5, 1, kWindowHigh, plain, [&](uint32_t number, uint32_t &c) {
              const uint32_t draw = dice_[(row + number * 3) & 255];
              if (draw < 102 && lit_ >> (draw & 15) & 1) {
                c = blended(in_the_dark, kWindowLit[draw >> 4 & 3], glass);
                return true;
              }
              c = draw > 218 ? bright_glass : dark_glass;
              return false;
            });
          }
        } else {
          fill(plain);
        }
        if (sign < 16)
          break;
        // A neon sign above each shop, over what this line has already
        uint32_t at = uint32_t(u * (65536 / kShopWide)), last = ~0u, color = 0;
        const uint32_t step = uint32_t(per * (65536 / kShopWide));
        bool lit = false;
        each([&](uint8_t *q, uint32_t &word, uint32_t bit) {
          if (at >> 16 != last) {
            last = at >> 16;
            const uint32_t draw = hash32(own, last);
            lit = dark_ > 0.25f + float(draw >> 8 & 7) * 0.04f;
            color = scaled(kPaints[draw % uint32_t(kPaintCount)].body, lit ? 1 : k);
          }
          at += step;
          const uint32_t under = read(q);
          write(q, blended(lit && !(word & bit) ? dimmed(under, ambient_) : under, color, sign));
          if (lit)
            word |= bit;
        });
      }
    }
  }
}

void Scenery::draw_roof_(const Building &building, float top) {
  const float x0 = kWidth / 2 + (float(building.x0) / 16 - eye_.x) * top;
  const float x1 = kWidth / 2 + (float(building.x1) / 16 - eye_.x) * top;
  const float y0 = kHeight / 2 + (float(building.y0) / 16 - eye_.y) * top;
  const float y1 = kHeight / 2 + (float(building.y1) / 16 - eye_.y) * top;
  const int left = first(x0, 0, kWidth), right = first(x1, 0, kWidth);
  const int above = first(y0, 0, kHeight), below = first(y1, 0, kHeight);
  if (left >= right || above >= below)
    return;
  const float per = 1 / top, wide = float(building.x1 - building.x0) / 16, deep = float(building.y1 - building.y0) / 16;
  const uint32_t(&tones)[kTones][kGrains] = roofs_[building.roof];
  const int32_t step = int32_t(per * 65536);
  const uint32_t offset = building.id * 11u;
  const float middle = wide / 2, thin = std::max(1.3f, per);  // the least that is a whole pixel

  for (int y = above; y < below; y++) {
    const float v = (float(y) + 0.5f - y0) * per;
    const uint8_t *grain = grain_[(uint32_t(int(v)) + offset) & (kGrainHigh - 1)];
    uint8_t *row = pixels_ + y * kWidth * 3;
    shining_->erase(y, left, right);
    // The whole row: one tone, then another, each `half` pixels long
    const auto whole = [&](Tone tone) {
      uint8_t *q = row + left * 3;
      uint32_t u = uint32_t(int32_t((float(left) + 0.5f - x0) * per * 65536)) + (offset << 16);
      for (int x = left; x < right; x++, q += 3, u += uint32_t(step))
        write(q, tones[tone][grain[u >> 16 & (kGrainWide - 1)]]);
    };
    const auto ribs = [&](uint32_t half, Tone tone) {
      uint8_t *q = row + left * 3;
      uint32_t u = uint32_t(int32_t((float(left) + 0.5f - x0) * per * 65536));
      for (int x = left; x < right; x++, q += 3, u += uint32_t(step)) {
        const uint32_t at = u >> 16;
        write(q, tones[at / half & 1 ? tone : PLAIN][grain[(at + offset) & (kGrainWide - 1)]]);
      }
    };
    // How much of this row is between two places of the roof, in 256ths.
    const auto part = [&](float a, float b) {
      return int(std::clamp((std::min(v + per / 2, b) - std::max(v - per / 2, a)) * top, 0.0f, 1.0f) * 256);
    };
    // From a to b, of one material, over what is there. Its two ends take their part of a pixel, and the whole of it
    // `k` 256ths: nothing thin blinks as the zoom changes.
    const auto lay = [&](float a, float b, const uint32_t *shades, int k = 256) {
      const float start = std::max(x0 + a * top, float(left)), end = std::min(x0 + b * top, float(right));
      if (k <= 0 || start >= end)
        return;
      const int from = int(start), to = int(end);
      const auto shade = [&](int x) {
        const int at = int((float(x) + 0.5f - x0) * per);
        return shades[grain[(uint32_t(at) + offset) & (kGrainWide - 1)]];
      };
      const auto some = [&](int x, float cover) {
        uint8_t *q = row + x * 3;
        write(q, blended(read(q), shade(x), uint32_t(cover * float(k))));
      };
      if (from == to)
        return some(from, end - start);
      some(from, float(from + 1) - start);
      uint8_t *q = row + (from + 1) * 3;
      uint32_t u = uint32_t(int32_t((float(from) + 1.5f - x0) * per * 65536)) + (offset << 16);
      for (int x = from + 1; x < to; x++, q += 3, u += uint32_t(step)) {
        const uint32_t c = shades[grain[u >> 16 & (kGrainWide - 1)]];
        write(q, k >= 256 ? c : blended(read(q), c, uint32_t(k)));
      }
      if (to < right)
        some(to, end - float(to));
    };

    switch (building.kind) {
      case Building::HOUSE: {
        const bool tile = int(v) % 3 == 0, sunny = v < deep / 2;
        whole(sunny ? (tile ? SUNNY_TILE : SUNNY) : tile ? DARK_TILE : DARK);
        lay(0, wide, tones[LIGHT], part((deep - thin) / 2, (deep + thin) / 2));
        continue;
      }
      case Building::STACK:
        ribs(1, FINE_RIB);
        continue;
      case Building::SHED:
        ribs(4, RIB);
        if (const int k = part(deep / 2 - 2, deep / 2 + 2))
          for (float u = 0; u < wide; u += 14)
            lay(u, u + 7, materials_[SKYLIGHT], k);
        continue;
      case Building::SHOP: {
        const float edge = std::max(1.5f, per);
        whole(PLAIN);
        lay(0, edge, materials_[SHOP_EDGE]);
        lay(wide - edge, wide, materials_[SHOP_EDGE]);
        lay(0, wide, materials_[SHOP_EDGE], part(0, edge));
        lay(0, wide, materials_[SHOP_EDGE], part(deep - edge, deep));
        continue;
      }
      default:
        break;
    }

    // A tower: what is on it, then a low wall around, light on two sides
    whole(PLAIN);
    const float across = std::fabs(v - deep / 2);
    // Between two places on both sides of the middle
    const auto both = [&](float a, float b) {
      return a > 0 ? part(deep / 2 - b, deep / 2 - a) + part(deep / 2 + a, deep / 2 + b)
                   : part(deep / 2 - b, deep / 2 + b);
    };
    switch (building.top) {
      case Building::HELIPAD: {
        if (across >= 8)
          break;
        const float ring = 8 - std::max(1.4f, per), half = std::sqrt(64 - across * across);
        lay(middle - half, middle + half, materials_[PAD_RING]);
        if (across < ring) {
          const float inner = std::sqrt(ring * ring - across * across);
          lay(middle - inner, middle + inner, materials_[PAD]);
        }
        const float stroke = std::max(1.2f, per);
        if (const int k = both(0, 3)) {
          lay(middle - 1.2f - stroke, middle - 1.2f, materials_[PAD_LETTER], k);
          lay(middle + 1.2f, middle + 1.2f + stroke, materials_[PAD_LETTER], k);
          lay(middle - 1.2f, middle + 1.2f, materials_[PAD_LETTER], both(0, stroke / 2));
        }
        break;
      }
      case Building::SKYLIGHTS:
        if (const int k = both(0, 3)) {
          const float frame = std::max(1.0f, per);
          const int glass = part(deep / 2 - 3 + frame, deep / 2 + 3);
          for (float u = 4; u < wide - 4; u += 9) {
            const float end = std::min(u + 6, wide - 4);
            lay(u, end, materials_[FRAME], k);
            lay(u + frame, end, materials_[GLASS], glass);
          }
        }
        break;
      case Building::GARDEN:
        if (const int k = part(3, deep - 3)) {
          lay(3, wide - 3, materials_[PLANTS], k);
          lay(middle - 1.5f, middle + 1.5f, materials_[GRAVEL], k);
          lay(3, wide - 3, materials_[GRAVEL], both(0, 1.5f));
        }
        break;
      case Building::POOL: {
        const float half = std::min(9.0f, middle - 4), frame = std::max(1.2f, per);
        lay(middle - half, middle + half, materials_[TILES], both(0, 5));
        lay(middle - half + frame, middle + half - frame, materials_[BASIN], both(0, 5 - frame));
        if (const int k = both(6, 7.5f))
          for (float u = 5; u + 2 < wide - 2; u += 5)
            lay(u, u + 2, materials_[PARASOL], k);
        break;
      }
      case Building::DUCTS: {
        const float x = building.duct_x, z = building.duct_y;
        if (x + 9 < wide)
          lay(x + 7, x + 9, tones[DARK], part(z + 1, z + 7));
        const int k = part(z, z + 6);
        if (!k || x + 7 >= wide)
          break;
        lay(x, x + 7, materials_[METAL], k);
        lay(x, x + 1, materials_[METAL_LIGHT], k);
        lay(x, x + 7, materials_[METAL_LIGHT], part(z, z + 1));
        const float blade = std::fabs(v - z - 3);
        if (blade < 2) {
          const float half = std::sqrt(4 - blade * blade);
          lay(x + 3.5f - half, x + 3.5f + half, materials_[METAL_DARK]);
        }
        break;
      }
      default:
        break;
    }
    lay(wide - thin, wide, tones[DARK]);
    lay(0, wide, tones[DARK], part(deep - thin, deep));
    lay(0, thin, tones[LIGHT]);
    lay(0, wide, tones[LIGHT], part(0, thin));
  }

  if (building.kind == Building::SHOP) {  // its word, in whole pixels; its first letter from high above
    Pen pen(pixels_);
    const float across = (x0 + x1) / 2, along = (y0 + y1) / 2;
    const int scale = (x1 - x0) > float(Pen::text_width(kShopWord, 2) + 6) ? 2 : 1;
    const bool fits = (x1 - x0) > float(Pen::text_width(kShopWord) + 4);
    const char letter[2] = {kShopWord[0], 0};
    const char *word = fits ? kShopWord : letter;
    pen.text(word, first(across - float(Pen::text_width(word, scale)) / 2), first(along - 2.5f * float(scale)),
             kShopInk, scale);
  }
}

}  // namespace getaway
}  // namespace megazillo
