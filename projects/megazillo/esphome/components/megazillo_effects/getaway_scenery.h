#pragma once
// The city of the getaway (getaway_city.h) as the eye sees it: the ground, then the walls, the roofs and the trees that
// lean over it. There is no picture of the city, which would take 2 MB: it is drawn again at every frame.
//
// - The ground: streets go along the axes, so what a pixel shows follows from its column and its row. Both are looked
//   at once a frame (Slot), a line of kinds of ground is made for each kind of row, then a table gives the colour by
//   the kind, the grain and the shadow. What is thinner than a pixel (the lines on the road) keeps its part of the
//   pixel, in quarters: it does not blink as the zoom changes.
// - A wall is read line by line: along a line parallel to its foot, the height and the scale are the same. One division
//   a line, then whole numbers.
// - A roof is read by rows, whole spans of the same material.
#include <cstdint>

#include "getaway_city.h"
#include "getaway_view.h"

namespace megazillo {
namespace getaway {

class Scenery {
 public:
  Scenery();

  // What this frame shows. dark: from 0 (day) to 1 (night); ambient: the light that this leaves, 1 for the day's.
  void look(const City &city, const Eye &eye, float dark, const float (&ambient)[3]);
  // The ground, but what the roofs hide.
  void draw_ground(uint8_t *pixels);
  // What stands, from the farthest to the nearest; the lit windows are added to `shining`, what covers them taken out.
  // shut: the door of the paint shop.
  void draw_buildings(uint8_t *pixels, Mask &shining, bool shut);

  // The blocks that are seen, from the farthest to the nearest.
  int seen_count() const { return seen_count_; }
  const City::Block &seen(int i) const { return city_->block(seen_[i].column, seen_[i].row); }
  int seen_number(int i) const { return seen_[i].column * City::kRows + seen_[i].row; }
  // How much larger things are at this height.
  float swell(int height) const { return swell_[height]; }

 private:
  static constexpr int kGrains = 8, kGrainWide = 64, kGrainHigh = 32;  // a tile of grain
  static constexpr int kPart = 4;                                       // a pixel in quarters
  static constexpr int kMostHigh = 64;

  // The kinds of ground.
  enum Ground : uint8_t {
    ROAD,
    WHITE,                    // a line on the road, a quarter of the pixel, then more
    YELLOW = WHITE + kPart,   // the same
    WALK = YELLOW + kPart,    // the pavement
    KERB,                     // its edge, the same way
    JOINT = KERB + kPart,     // between two slabs
    LOT = JOINT + kPart,
    GRASS,
    PATH,
    WATER,
    YARD,                     // around the paint shop
    LANE,                     // its way in
    DRIVE,
    POOL,
    kGrounds
  };
  // The tones of a roof.
  enum Tone : uint8_t { PLAIN, LIGHT, DARK, RIB, FINE_RIB, SUNNY, SUNNY_TILE, DARK_TILE, kTones };
  // What there is on roofs.
  enum Material : uint8_t {
    PAD, PAD_RING, PAD_LETTER, FRAME, GLASS, PLANTS, GRAVEL, TILES, BASIN, PARASOL, METAL, METAL_LIGHT, METAL_DARK,
    SKYLIGHT, SHOP_EDGE, kMaterials
  };

  // A column of the display, or a row: where it is between the streets that cross it, and how much of it their lines
  // take, in quarters of a pixel.
  struct Slot {
    enum Zone : uint8_t { STREET, PAVEMENT, INSIDE };
    Zone zone;
    int8_t block;    // the one it is in, inside; -1 out of the city
    int8_t side;     // of the middle of its street, -1 or 1
    uint8_t stripes, middle;     // across a street: the crossings' stripes, the line in the middle
    uint8_t band, stop, dashes;  // along the other one: the crossings, where to stop, the parts of the middle line
    uint8_t kerb, joint;         // the pavement
    bool same(const Slot &o) const {
      return zone == o.zone && block == o.block && side == o.side && stripes == o.stripes && middle == o.middle &&
             band == o.band && stop == o.stop && dashes == o.dashes && kerb == o.kerb && joint == o.joint;
    }
  };
  struct Seen {
    int8_t column, row;
    float far;
  };

  void mix_colors_(int district, int sharp);
  void find_blocks_();
  static void read_axis_(const int16_t *streets, int count, float from, float step, int size, Slot *slots);
  void make_line_(const Slot &row);
  void add_yards_(int y, int row_block, uint8_t *line) const;
  void cover_(const Building &building);
  void cast_(float x0, float y0, float x1, float y1, float height);

  void draw_building_(const Building &building);
  template<bool kDown>
  void draw_wall_(const Building &building, int face, float edge, float low, float high, float top);
  void draw_roof_(const Building &building, float top);
  void draw_tree_(const Tree &tree);

  const City *city_{nullptr};
  Eye eye_;
  float dark_{0};
  uint32_t ambient_{0};  // packed, 255 for the light of the day
  uint8_t *pixels_{nullptr};
  Mask *shining_{nullptr};
  bool shut_{false};
  uint32_t lit_{0};  // a bit for each of 16 hours at which a window lights up

  static constexpr int kMostSeen = City::kBlocks;
  Seen seen_[kMostSeen];
  int seen_count_{0};

  Mask covered_, shaded_;
  Slot columns_[kWidth], rows_[kHeight];
  uint8_t line_[kWidth], grain_x_[kWidth];

  // The colours, three bytes in a word, for a district and a zoom.
  int mixed_district_{-1}, mixed_sharp_{-1};
  uint32_t ground_[kGrounds][2][kGrains];  // in the light, in the shadow
  uint32_t roofs_[City::kRoofs][kTones][kGrains];
  uint32_t materials_[kMaterials][kGrains];
  uint32_t walls_[City::kWalls][4];  // one for each side
  uint32_t leaves_[32];

  uint8_t grain_[kGrainHigh][kGrainWide];
  uint8_t dice_[256];
  float swell_[kMostHigh];
};

}  // namespace getaway
}  // namespace megazillo
