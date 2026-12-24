#pragma once
// The city of a job of the getaway (getaway.h): its streets, and what stands on its blocks. No drawing here: that is
// getaway_scenery.h. A city follows from its draws alone. It is made one block at a time, so that the next one can be
// got ready while this one is shown.
//
// Distances are in pixels of the display when the zoom is 1. Every street goes along an axis: from its middle, 11
// pixels of road on each side, then 5 of pavement.
#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "../zilloscope_gfx/rng.h"
#include "getaway_art.h"

namespace megazillo {
namespace getaway {

inline constexpr int kRoad = 11, kPavement = 5, kEdge = kRoad + kPavement;  // from the middle of a street
inline constexpr float kLane = 5.5f;                                        // the middle of a lane
inline constexpr int kStreetsX = 14, kStreetsY = 8;                         // those that go down, those that go across
inline constexpr int kOuter = 2;  // of those that go down, on each side: only seen from high above, nobody turns there

struct Streets {
  int16_t x[kStreetsX], y[kStreetsY];  // their middles
};

// The paint shop, on the upper side of a street.
struct Shop {
  int16_t x{0}, y{0};           // its door, on the middle of the street
  int8_t column{0}, row{0};     // its block
  int8_t side{1};               // where the car goes when it comes out: 1 for the right
  static constexpr int kInside = 29;  // from the middle of the street to where the car stops
};

// Something with a roof. Its sides in 16ths of a pixel.
struct Building {
  enum Kind : uint8_t { TOWER, HOUSE, SHED, STACK, SHOP };
  enum Top : uint8_t { DUCTS, SKYLIGHTS, GARDEN, POOL, BARE, HELIPAD };  // of a tower
  int16_t x0, y0, x1, y1;
  uint8_t height;
  Kind kind;
  uint8_t wall, roof;  // a colour of the district, then a container's, then the shop's: wall_color, roof_color
  Top top;
  uint8_t duct_x, duct_y;  // from its corner
  uint16_t id;
};

struct Tree {
  int16_t x, y;  // 16ths of a pixel
  uint8_t radius;  // the same
  uint8_t height;
  uint16_t id;
};

// Something flat on the ground: a pool, the way of a garage.
struct Yard {
  enum Kind : uint8_t { DRIVE, POOL, LANE };
  int16_t x0, y0, x1, y1;
  Kind kind;
};

// A list inside what holds it, as long as it may ever be: a plan is one block of memory, large enough for the PSRAM.
// What comes after the last place is left out.
template<typename Thing, int kMost> class List {
 public:
  void clear() { count_ = 0; }
  void add(const Thing &thing) {
    if (count_ < kMost)
      things_[count_++] = thing;
  }
  int size() const { return count_; }
  const Thing *data() const { return things_; }

 private:
  int count_{0};
  Thing things_[size_t(kMost)];
};

class City {
 public:
  static constexpr int kColumns = kStreetsX - 1, kRows = kStreetsY - 1, kBlocks = kColumns * kRows;
  static constexpr int kMostBuildings = 16, kMostTrees = 14, kMostYards = 12;  // on a block

  struct Block {
    enum Kind : uint8_t { BUILT, PARK, SHOP };
    int16_t x0, y0, x1, y1;            // between the pavements
    uint16_t buildings, trees, yards;  // the first of each
    uint8_t building_count, tree_count, yard_count;
    Kind kind;
    uint32_t draw;  // for who walks around it
  };

  // Its streets, without anything between them.
  void begin(int district, const Streets &streets, const Shop &shop, uint32_t seed, zilloscope::Rng rng);
  // One block more; false when there was none left.
  bool build();
  bool built() const { return made_ == kBlocks; }

  int district() const { return district_; }
  uint32_t seed() const { return seed_; }
  const Streets &streets() const { return streets_; }
  const Shop &shop() const { return shop_; }
  const Block &block(int column, int row) const { return blocks_[column * kRows + row]; }

  template<typename Thing> struct Range {
    const Thing *from, *to;
    const Thing *begin() const { return from; }
    const Thing *end() const { return to; }
  };
  Range<Building> buildings(const Block &b) const { return range_(buildings_, b.buildings, b.building_count); }
  Range<Tree> trees(const Block &b) const { return range_(trees_, b.trees, b.tree_count); }
  Range<Yard> yards(const Block &b) const { return range_(yards_, b.yards, b.yard_count); }

  // The colours of the walls and of the roofs, by their numbers.
  static constexpr int kWalls = kMostWalls + kContainerCount + 1, kRoofs = kMostRoofs + kContainerCount + 1;
  static Rgb wall_color(int district, int wall);
  static Rgb roof_color(int district, int roof);

 private:
  template<typename Thing, int kMost>
  static Range<Thing> range_(const List<Thing, kMost> &things, int from, int count) {
    return {things.data() + from, things.data() + from + count};
  }
  // The draws of a building's look are its own: x0 to y1 in pixels.
  void add_building_(Building::Kind kind, float x0, float y0, float x1, float y1, int height, int wall = -1,
                     int roof = -1);
  void add_tree_(float x, float y, float radius);
  void add_yard_(Yard::Kind kind, float x0, float y0, float x1, float y1);
  void build_shop_(const Block &block);
  void build_park_(const Block &block);
  void build_towers_(const Block &block);
  void build_houses_(const Block &block);
  void build_docks_(const Block &block);
  int draw_(int n) { return int(rng_.below(uint32_t(n))); }

  int district_{0};
  uint32_t seed_{0};
  Streets streets_{};
  Shop shop_{};
  zilloscope::Rng rng_;
  int made_{0};
  Block blocks_[kBlocks]{};
  List<Building, kBlocks * kMostBuildings> buildings_;
  List<Tree, kBlocks * kMostTrees> trees_;
  List<Yard, kBlocks * kMostYards> yards_;
};

}  // namespace getaway
}  // namespace megazillo
