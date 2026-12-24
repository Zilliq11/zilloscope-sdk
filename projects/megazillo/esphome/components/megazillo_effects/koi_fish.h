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

  int count() const { return school_.count; }
  Place nose(int carp, float t) const { return way_(carps_[carp], t); }
  Place meal(float t) const { return meals_[t < kRound ? 0 : 1]; }
  // How much the carps are at their meal, 0 to 1.
  float at_meal(float t) const;
  // The colour of a shadow under water.
  Rgb shade() const { return shade_; }

 private:
  friend class Swim;
  static constexpr int kAlong = 101, kAcross = 17;  // places of a coat
  static constexpr int kInks = 4;                   // the base, two colours of patches, the crown
  struct Ink {
    uint32_t red_blue, green;  // red_blue: 16 bits each
  };
  struct Carp {
    const Coat *coat;
    uint32_t pattern;
    float length;
    float a, b, c;      // its phases
    float u, v;         // its pace along and across the pond
    float turn, reach;  // its place around the meal
    Ink inks[kInks];    // under water, without the colour of the water itself
    Rgb rays[2];        // of its fins, light and dark
    uint8_t skin[kAlong * kAcross];  // the ink of each place, from the nose; across, from its left side
  };
  Place way_(const Carp &carp, float t) const;

  School school_{};
  bool day_{false};
  Rgb black_, shade_, eye_;  // under water
  Place meals_[2];
  Carp carps_[kMostCarps];
};

// The carps of a round at a time: worked out once a frame, then drawn band after band. Read and written all along a
// frame: less than 16 KB, for a place in the fast memory of the display (koi.h).
class Swim {
 public:
  void take(const Shoal &shoal, float t);
  void draw(Band &pen, const Shade &shade, const Waves &waves) const;

 private:
  using Carp = Shoal::Carp;
  using Ink = Shoal::Ink;
  static constexpr int kInks = Shoal::kInks, kAlong = Shoal::kAlong, kAcross = Shoal::kAcross;

  // The bones: where the middle of the body is, which way its side is (to its left), half its width.
  static constexpr int kBones = 26;
  struct Bone {
    float x, y, side_x, side_y, half;
  };

  // The pixels of a carp, each one once whatever the points that fall in it, in a box around it: also those that are
  // out of the display, their shadow may be inside. First in the order of the points, a word each: from the top, the row
  // and, in the lower half, the tone and the column. Then those of all the carps, row after row, that lower half only.
  // The longest carp is 46 pixels long and its box 94 pixels wide at most.
  static constexpr int kColumns = 128, kRows = 96;
  static constexpr int kMostOfACarp = 704, kMostPixels = 4096;
  // A tone: the ink of the coat and the light on it, or a ray of a fin in the place of the darkest lights.
  static constexpr int kLights = 128, kDarkest = 16;  // that light, in 128ths
  static constexpr uint32_t tone(uint32_t ink, uint32_t light) { return ink * kLights + light - kDarkest; }
  enum Fin : uint8_t { FRONT = 0, REAR = 2, TAIL = 4 };  // and the same + 1, for its dark rays
  static constexpr int kFins = 6;

  void take_bones_(const Shoal &shoal, const Carp &carp, float t);
  uint32_t *take_row_(int x, int y, int points, int step_x, int step_y);
  void take_body_(const Shoal &shoal, const Carp &carp);
  void take_fins_(const Shoal &shoal, const Carp &carp, float t);
  void sort_(int index);
  void draw_shade_(Band &pen, int index, const Shade &shade) const;
  void draw_carp_(Band &pen, int index, const Waves &waves) const;

  const Shoal *shoal_{nullptr};
  // The carp that is taken
  Bone bones_[kBones];
  int left_, top_, rows_;  // its box
  bool fits_;              // the box is no larger than the largest one
  static constexpr int kTakenWords = kColumns / 32;  // of a row: a bit for each pixel
  uint32_t taken_[kRows * kTakenWords];
  uint32_t fresh_[kMostOfACarp];
  uint32_t *fresh_end_;

  struct Shown {
    int16_t left, top, rows;   // its box on the display
    uint16_t from[kRows + 2];  // where each of its rows starts in pixels_, and the end of the last one
    int16_t eyes[2][2];
  };
  Shown shown_[kMostCarps];
  int count_{0};  // pixels of all of them
  uint16_t pixels_[kMostPixels];
};

}  // namespace koi
}  // namespace megazillo
