#pragma once
#include <cstdint>

#include "screensaver.h"

namespace megazillo {

// The maze: a walk in a brick maze seen from inside, corridor after corridor to the way out, a door of light at the end of
// the last one, reached a little before the end of the chapter. The maze and the way through it are made from the seed at
// the start of the chapter, for its length; no other memory: the place at a step is found along the way. The pictures on
// the walls and the bricks are in screensavers_maze_art.h.
class MazeSaver : public ScreenSaver {
 public:
  static constexpr int kSide = 25;  // cells of the maze, walls included

  void begin(uint32_t seed, int length) override;
  void draw(Pen &pen, int at) override;

  // Where the walker is at a step, in cells, and the direction of the walk: its cosine and its sine.
  struct Eye {
    float x, y, cos, sin;
  };
  Eye eye(int at) const;
  int walk() const { return walk_; }        // steps from the start to the door, at the natural pace
  int arrival() const { return arrival_; }  // the step of the chapter when the walker is there
  bool wall(int x, int y) const { return walls_[y * kSide + x] != 0; }
  bool door(int x, int y) const { return y * kSide + x == door_; }

 private:
  static constexpr int kNodes = (kSide / 2) * (kSide / 2);  // the crossings, every other cell
  static constexpr int kHues = 256;

  int dig_(uint32_t seed, int number);
  float walked_(int at) const;
  void draw_walls_(Pen &pen, const Eye &eye, float middle, int at);
  void draw_flats_(Pen &pen, const Eye &eye, float middle) const;

  uint8_t walls_[kSide * kSide];
  uint8_t way_[kNodes];  // the direction from each crossing of the way to the next one
  int way_length_{0};
  int walk_{1}, arrival_{1};
  int door_{0};  // the cell of the wall where the way out is
  zilloscope::Rgb hues_[kHues];  // of the way out
  uint8_t top_[Pen::kWidth], tall_[Pen::kWidth];  // the rows of the wall in each column
};

}  // namespace megazillo
