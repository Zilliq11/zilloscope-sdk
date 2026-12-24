#pragma once
// The chapters of the PC (demo.h, style pc): tunnel, land, knot, bump, dots. The heavy half: each one covers the
// display or draws a thousand points, from tables made ahead over the chapter before, and in whole numbers.
#include <cstdint>
#include <memory>

#include "demo_kit.h"

namespace megazillo {
namespace demo {

class PcStyle : public Style {
 public:
  enum Chapter { TUNNEL, LAND, KNOT, BUMP, DOTS, kCount };

  PcStyle();
  void draw(Pen &pen, const Moment &moment) override;
  int pieces(int chapter) const override;
  int place(int chapter) const override { return chapter == TUNNEL || chapter == KNOT ? 1 : 0; }

 protected:
  void make(int chapter, int piece) override;

 private:
  // ---- the tables ----

  // The tunnel, for a quarter of what its centre can move over: the angle of a pixel, 64 to the quarter of a turn, in
  // 256ths, in the upper half; its depth in the lower one, a place in Work::Tunnel::levels.
  static constexpr int kHoleColumns = 158, kHoleRows = 56;
  struct Hole {
    uint32_t pixels[kHoleRows][kHoleColumns];
  };
  // Its bricks: a light per pixel. Read in no order: in the internal memory.
  static constexpr int kBrickSide = 64;
  struct Bricks {
    uint8_t light[kBrickSide * kBrickSide];
  };

  // The land, which comes again after 256 of its units. The heights every two units, in halves of a unit above the
  // water, the first row and the first column again after the last ones; the ground every unit: its kind (kGround) in
  // the three upper bits, its light in the others.
  static constexpr int kLandSide = 256, kHeights = kLandSide / 2;
  struct Land {
    uint8_t heights[(kHeights + 1) * (kHeights + 1)];
    uint8_t ground[kLandSide * kLandSide];
    float rows[2][kLandSide];  // the last two rows of heights, while it is made
  };

  // The knot: its corners, rings of kAround along it, and their normals, in 8192ths. Then the light behind it, a
  // quarter: the angle eight times, 256 to a turn, in the upper half, the light by the distance in the lower one.
  static constexpr int kRings = 96, kAround = 10, kCorners = kRings * kAround;
  static constexpr int kHaloColumns = 155, kHaloRows = 33;
  struct Knot {
    int16_t corners[kCorners][3], normals[kCorners][3];
    uint16_t halo[kHaloRows][kHaloColumns];
  };

  // The plate, a pixel after the other: how far its slope moves the light, across then down, in halves of a pixel, and
  // how much it is the metal of the letters, 0 to 81.
  struct Plate {
    uint32_t pixels[kHeight][kWidth];
    float rows[3][kWidth];  // the last three rows of heights, while it is made
  };

  struct Tables {
    union First {
      First() {}
      Land land;
      Plate plate;
    } first;
    union Second {
      Second() {}
      Hole hole;
      Knot knot;
    } second;
  };

  // ---- what a frame works with, or a chapter with one look ----

  static constexpr int kDepths = 1235, kDots = 1152, kReach = 900, kBuckets = 448;
  static constexpr int kEnv = 160;  // the colours that the metal of the knot mirrors
  union Work {
    Work() {}
    struct {
      uint32_t levels[kDepths];  // by the depth: see tunnel_()
      uint32_t tones[2][256];    // the bricks, the rings, by their light
    } tunnel;
    struct {
      struct {
        int16_t x, y, z;  // in 64ths of a pixel; in 8192ths
        int8_t nx, ny, nz;
      } corners[kCorners];
      int16_t first[kBuckets], next[kCorners];  // the faces, by depth
      uint32_t halo[256];
      uint8_t rays[256];
      Rgb env[kEnv];
    } knot;
    struct {
      uint32_t light[2][kReach];  // of each lamp, by the squared distance: ten bits a channel
      Rgb metal[82];
    } bump;
    struct {
      int16_t sine[1024];         // 16384 for 1
      int16_t width[kDots / 2];   // of the ball of dots, at the height of a dot
      Rgb hues[256];
    } dots;
    struct {
      uint32_t ground[256];  // by the byte of Land::ground
    } land;
  };

  void make_hole_(int row);
  void make_bricks_(int row);
  void make_land_(int row);
  void make_knot_(int ring);
  void make_halo_(int row);
  void make_plate_(int row);

  void tunnel_(Pen &pen, const Moment &now);
  void land_(Pen &pen, const Moment &now);
  void knot_(Pen &pen, const Moment &now);
  void bump_(Pen &pen, const Moment &now);
  void dots_(Pen &pen, const Moment &now);
  // Whether the chapter and its look are not those that work_ was prepared for; they are from now on.
  bool begins_(const Moment &now);

  std::unique_ptr<Tables> tables_;  // in PSRAM: read in the order of the display, or a little at a time
  std::unique_ptr<Bricks> bricks_;
  std::unique_ptr<Work> work_;
  int work_chapter_{-1}, work_look_{0};
};

}  // namespace demo
}  // namespace megazillo
