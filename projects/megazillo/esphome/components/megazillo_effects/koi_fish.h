#pragma once
// The carps of the koi effect (koi.cpp). A carp follows a way that is a function of the time; its body lies along that
// way, walked back from its nose, and sways. Nothing is kept from a frame to the next: the way back goes by points at
// fixed times, a few steps apart, a dozen or two of them for a whole body, so that each frame works them out again.
#include <cstdint>
#include <vector>

#include "koi_water.h"

namespace megazillo {
namespace koi {

constexpr int kRound = 1300;  // steps of a round: 43 s. A day has two of them, each with its meal
static_assert(kDaySteps == 2 * kRound, "a day of two rounds");

// How the carps are in a style of the effect.
struct School {
  int count;
  float size;          // 1: a carp of about 32 pixels
  float length;        // in pixels, before each one's own
  float wide, high;    // how far they go from the middle of the pond
  float pace;
  float ring;          // around the meal
};
constexpr int kMostCarps = 8;

// The meal: crumbs that fall, the carps that come and turn around them, and go. The steps of a round.
constexpr int kCrumbs = 9;
constexpr int crumb_falls(int i) { return 606 + i * 5; }
constexpr int crumb_eaten(int i) { return 800 + i * 22; }
struct Place {
  float x, y;
};

// The shadow of a carp on the bed.
struct Shade {
  float x, y;   // how far from it
  float depth;  // 0 to 1
};

class Shoal {
 public:
  // The carps of a round. day: a round of two parts, with a meal in each.
  void begin(const School &school, uint32_t seed, uint32_t number, bool day, const Season &season);
  // The coat of a carp, before it is drawn: some of its rows at a time.
  static constexpr int kCoatPieces = kMostCarps * 17;
  void paint_coat(int piece);
  void draw(Pen &pen, float t, const Shade &shade, const Waves &waves);

  int count() const { return school_.count; }
  Place nose(int carp, float t) const { return way_(carps_[carp], t); }
  Place meal(float t) const { return meals_[t < kRound ? 0 : 1]; }
  // How much the carps are at their meal, 0 to 1.
  float at_meal(float t) const;

 private:
  static constexpr int kAlong = 101, kAcross = 17;  // places of a coat
  struct Carp {
    const Coat *coat;
    uint32_t pattern;
    float length;
    float a, b, c;      // its phases
    float u, v;         // its pace along and across the pond
    float turn, reach;  // its place around the meal
    uint8_t skin[kAlong * kAcross];  // the ink of each place, from the nose; across, from its left side
  };
  static constexpr int kInks = 4;  // the base, two colours of patches, the crown

  // The bones: where the middle of the body is, which way its side is (to its left), half its width.
  static constexpr int kBones = 26;
  struct Bone {
    float x, y, side_x, side_y, half;
  };
  // A row of points across the body, less than a pixel apart, and rows less than a pixel apart too.
  struct Rib {
    int32_t x, y, dx, dy;  // from the left edge, in 65536ths of a pixel
    int32_t step;          // across, from 1 to -1, in 65536ths
    int16_t slant;         // how much more light the right side has
    int16_t half;          // of the width, in 256ths of a pixel
    uint8_t points, along;  // along: its place on the coat
    int8_t scales;         // -1: no scale drawn here; else the half scale that they are shifted by
    bool ridge;            // the back fin
  };
  static constexpr int kMostRibs = 160;
  // The pixels of a carp, each one once whatever the points that fall in it, and some around the display: a carp that
  // is out of it may throw its shadow inside. A word each: x and y, from the corner of what is around the display; the
  // ink of the coat, or of a fin; the light on the body, in 128ths.
  static constexpr int kAroundX = 16, kAroundY = 12, kMostPixels = 1024;
  static constexpr uint32_t pixel_of(uint32_t x, uint32_t y, uint32_t ink, uint32_t light) {
    return x | y << 8 | ink << 16 | light << 24;
  }
  enum Fin : uint8_t { FRONT = kInks, REAR = kInks + 2, TAIL = kInks + 4 };  // then the same, for its dark rays

  Place way_(const Carp &carp, float t) const;
  void take_bones_(const Carp &carp, float t);
  void take_ribs_(const Carp &carp);
  template<typename Ink> int take_row_(int count, int x, int y, int points, int step_x, int step_y, const Ink &ink);
  void take_body_(const Carp &carp);
  void take_fins_(const Carp &carp, float t);
  void draw_shade_(Pen &pen, const Shade &shade) const;
  void draw_carp_(Pen &pen, const Carp &carp, const Waves &waves) const;

  School school_{};
  bool day_{false};
  const Season *season_{nullptr};
  Place meals_[2];
  Carp carps_[kMostCarps];

  // Of the carp that is drawn.
  Bone bones_[kBones];
  Rib ribs_[kMostRibs];
  int rib_count_{0};
  static constexpr int kTakenWords = (kWidth + 2 * kAroundX) / 32 + 1;  // of a row: a bit for each pixel
  uint32_t taken_[(kHeight + 2 * kAroundY) * kTakenWords];
  uint32_t pixels_[kMostPixels];
  int pixel_count_{0};
};

}  // namespace koi
}  // namespace megazillo
