#pragma once
// The ludicrous jump of the warp effect (its option ludicrous, warp.h). A cycle of 22.8 s: cruise, light speed,
// ridiculous speed, ludicrous speed, whose streaks take the colours of a tartan; then the tartan itself, a tunnel of
// four walls of cloth whose long threads go the way of the streaks; the brakes, a full stop, and off again. The tartans
// are in warp_ludicrous_art.h.
//
// A frame follows from the seed and the time only. The depth flown is a table of one cycle, summed once in whole parts
// of a depth, times the number of cycles: exact after years.
//
// The cloth covers the whole display for 5 s, so nothing is worked out per pixel. All that a pixel shows but its long
// thread depends on its distance down the tunnel, the same along a row of the floor and the ceiling, and along a column
// of the walls: for each of these rows and columns, a frame first works out the 48 colours that its pixels can have,
// one per long thread. A pixel then takes one of them, by a table made once for a quarter of the display (the walls
// mirror each other): its long thread. The quake moves the tables by whole pixels.
#include <cstdint>

#include "../zilloscope/types.h"
#include "../zilloscope_gfx/canvas.h"
#include "tour.h"
#include "warp_ludicrous_art.h"
#include "warp_stars.h"

namespace megazillo {

class Pen;

class LudicrousJump {
 public:
  static constexpr int kStepMs = int(zilloscope::kStepMs);
  static constexpr int kSlot = 690;      // steps of a cycle
  static constexpr int kStars = 240;
  static constexpr int kDepthBits = 20;  // the depth is in 2^-20

  // tartan: the one to keep, or kTour: another one at each jump. hud: the names of the speeds, the warp factor and its
  // gauge.
  LudicrousJump(int tartan, bool hud) : stay_(tartan), hud_(hud) {}
  void start(uint32_t seed);
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, const WarpStars &stars);

  // The depth flown since the start.
  uint64_t depth(uint64_t now_ms) const;
  // The tartan of a cycle, in kTartans.
  int tartan(uint64_t cycle) const;

 private:
  static constexpr int kQuake = 3;  // the farthest the centre moves, in pixels
  static constexpr int kColumns = 96 + kQuake, kRows = 32 + kQuake;  // the pixels on each side of the centre
  static constexpr int kLast = ludicrous::kThreads * 3;  // the bytes of a cloth's threads
  static constexpr int kLine = kLast + 3;  // the first thread again after the last one: the mirror reads backwards

  // A row of the floor or a column of the walls: what its pixels have in common. The weights are in 4096ths.
  struct Level {
    float distance;       // in pixels from the centre, a row's
    uint8_t across;       // the thread that crosses the long ones, before the flight
    uint16_t over, under;  // the weight of a thread that goes over the other one, or under
    uint16_t haze, glow;  // of the cloth as it blurs far away, of the light at the end of the tunnel
  };
  static Level level_(float distance, float light, int across);
  // The colours of a level's pixels by their long thread, `part` 256ths of them.
  void weave_(const Level &level, int run, int part, uint8_t *line) const;
  void draw_cloth_(zilloscope::Canvas &canvas, int at, uint64_t depth, int ox, int oy);
  void draw_stars_(zilloscope::Canvas &canvas, int at, uint64_t depth, float pace, float ox, float oy,
                   const WarpStars &stars) const;
  void draw_panel_(Pen &pen, int at, float pace) const;

  int stay_;  // this tartan, or kTour
  bool hud_;
  int first_{0};                   // the tour's first tartan
  uint32_t flown_[kSlot + 1];      // the depth at each step of a cycle
  uint8_t thread_[kRows][kColumns];  // the long thread of a pixel right of the centre or below it, x 3
  Level floor_[kRows], wall_[kColumns];

  // A frame's.
  const ludicrous::Tartan *cloth_{nullptr};
  uint16_t haze_[ludicrous::kThreads / 4][3];  // the blurred cloth, by four threads across
  uint8_t floor_lines_[kRows][kLine], wall_lines_[kColumns][kLine];
  uint16_t floor_keep_[kRows], wall_keep_[kColumns];  // what stays of the stars under a level, in 256ths
};

}  // namespace megazillo
