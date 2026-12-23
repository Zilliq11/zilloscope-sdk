#pragma once
// The pipe of the speedster effect: the hare seen from behind in a half pipe that winds, rows of rings to take, bombs
// to avoid. A step of it follows from the seed, the number of the run and the time: nothing is played.
#include <cstdint>

#include "../zilloscope_gfx/color.h"

namespace megazillo {

class Pen;

namespace speedster {

// Lengths: 1 is the depth of the pipe, `z` a distance along it from its start, or from the eye. Angles in degrees from
// the bottom of the pipe, to the right: its rims are at -90 and 90.
class Pipe {
 public:
  static constexpr int kGroups = 24, kRow = 6, kBombs = 2;  // rows of rings, rings of a row, bombs beside each
  static constexpr float kPace = 0.158f;                    // of the hare, per step
  static constexpr float kAhead = 1.75f;                    // from the eye to the hare
  struct Thing {
    float z, angle;
  };
  struct Group {
    Thing rings[kRow], bombs[kBombs];
  };

  Pipe();
  // The rings and the bombs of the run `number`.
  void begin(uint32_t seed, uint32_t number);
  // The whole picture of a step of a run.
  void draw(Pen &pen, uint32_t seed, uint32_t number, int zone, int at, bool hud);

  const Group &group(int i) const { return groups_[i]; }
  // Where the hare is across the pipe at that distance: on each row of rings, and in between from one to the next.
  float hare(float z) const;

 private:
  static constexpr int kWidth = 192, kHeight = 64;
  // The walls are drawn from two numbers per pixel: its nearness (1 over its distance), in 1024ths, and its place
  // around the pipe, in 512ths from a rim to the other. Both change slowly from a pixel to the next, in a straight line
  // on the display for the first one: they are worked out every 2 or 4 pixels, and shared out in between.
  static constexpr int kNear = 1280, kFarthest = 41;  // the nearness of what is as near as can be; of the far end, z 25
  static constexpr int kAround = 512;
  static constexpr int kPoints = kWidth / 2 + 1;
  static constexpr int kBends = 161;  // nearnesses for which the bend is worked out, 128 per 1
  // What a distance gives to the walls at a step, one bit each.
  static constexpr int kSquare = 1, kStripe = 2, kHoop = 4, kKinds = 8;
  struct Row {
    int nearness[kPoints], around[kPoints];  // in 256ths
  };
  struct Spot {  // on the display
    float x, y, size;
  };

  void paint_(int zone);
  void look_(int at);
  void solve_(int y, int cell, Row &row) const;
  void draw_row_(Pen &pen, int y, int cell, const Row &row) const;
  void back_(Pen &pen) const;
  void walls_(Pen &pen);
  void things_(Pen &pen) const;
  void hare_(Pen &pen) const;
  void words_(Pen &pen, bool hud) const;
  float sway_x_(float z) const;
  float sway_y_(float z) const;
  Spot spot_(float z, float angle, float up) const;

  uint32_t seed_{0}, number_{0};
  bool begun_{false};
  Group groups_[kGroups];
  float from_[kGroups], to_[kGroups];  // the angles of the hare at both ends of each row
  int wind_x_{0}, wind_y_{0};          // where its bends begin

  uint16_t distance_[kNear];  // by nearness, in 1024ths
  uint8_t mist_[kNear];       // how much of the colours of the far end, in 256ths

  int zone_{-1};
  zilloscope::Rgb sky_[kHeight], hills_[17], end_;
  zilloscope::Rgb wall_[kKinds][kAround];

  // Of this step
  int at_{0};
  float z_{0};                            // of the eye
  float slope_x_{0}, slope_y_{0};         // of the pipe there
  float bend_x_[kBends], bend_y_[kBends];  // how far the pipe has turned away, seen from the eye, by nearness
  uint8_t kind_[kNear];
  Row rows_[2];
};

}  // namespace speedster
}  // namespace megazillo
