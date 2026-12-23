#pragma once
// What the party of the dungeon effect sees: the walls with their torches, the floor and the ceiling in their light,
// the door, the monsters and what there is to find.
#include <cstdint>
#include <memory>

#include "dungeon_plan.h"
#include "dungeon_stones.h"

namespace megazillo {

class Pen;

namespace dungeon {

// The view of a level at a step, over the whole display. For each column, a ray goes from cell to cell to the first
// wall; the floor and the ceiling are then drawn row by row around the walls. Nothing is kept from one picture to the
// next but the stones of the places.
class View {
 public:
  static constexpr int kColumns = 192, kRows = 64;
  static constexpr int kBlock = 8;   // columns: the light of the torches on the floor is worked out at their edges
  static constexpr int kDecay = 44;  // the rows and the columns of the largest monster

  View();
  void draw(Pen &pen, const Plan &plan, int at);
  // Paints a few rows of the stones of the next place, when it is another one.
  void prepare(int place, int rows);

 private:
  static constexpr int kBlocks = kColumns / kBlock;

  struct Columns {
    float far[kColumns];                                // the wall
    float door[kColumns];                               // the door in front of it, 0 for none
    uint8_t door_texel[kColumns];                       // its column of the pattern
    uint8_t first[kColumns], tall[kColumns];            // the rows of the wall
    uint8_t roof_ends[kBlocks], floor_begins[kBlocks];  // the rows without any ceiling or floor are between them
    uint8_t decay[kDecay][kDecay];                      // when each pixel of a monster that falls goes, in percent
  };
  struct Light {  // on the red, the green and the blue of a stone, in 4096ths
    int r, g, b;
  };

  void look_(const Plan &plan, int at);
  float lamp_(float far) const;
  int torches_(int x, int y) const;
  Light light_(float lamp, float torches) const;
  void draw_walls_(Pen &pen);
  void draw_wall_(Pen &pen, int column, int cell, int way, float far, float top, float across);
  void light_torch_(uint32_t *lit, int column, int cell, const Light &light) const;
  void draw_glow_(Pen &pen, int column, float top, float high, float across) const;
  void draw_flats_(Pen &pen);
  void draw_things_(Pen &pen);
  void draw_door_(Pen &pen);
  void draw_thing_(Pen &pen, int index, float far, float side);
  void draw_smoke_(Pen &pen, float x, float foot, float wide, float tall, float fallen) const;
  void draw_riches_(Pen &pen, float x, float top, float tall) const;

  // Apart, so that each is small enough for the internal memory: they are read for each pixel or each column.
  std::unique_ptr<Stones> stones_;
  std::unique_ptr<Columns> columns_;
  Stones next_stones_;  // of the next place

  // The picture that is drawn
  const Plan *plan_{nullptr};
  int at_{0};
  float x_{0}, y_{0}, cos_{1}, sin_{0};  // the eye
  float middle_{0}, aside_{0};           // the row of the horizon; how far a strike shakes the columns
  float flicker_{1};
};

}  // namespace dungeon
}  // namespace megazillo
