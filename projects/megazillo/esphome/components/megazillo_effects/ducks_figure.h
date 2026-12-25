#pragma once
// The ducks, apart from the scenes: their plumages, their costumes and their poses, from the side or from the front,
// described in the shapes of toon.h. A scene keeps a picture for each of its ducks (Flock), baked again only when the
// pose changes.
#include <cstdint>
#include <vector>

#include "toon.h"

namespace megazillo {
namespace ducks {

// The plumages, then the inks of the screen prints.
enum Plumage : int16_t { YELLOW, WHITE_DUCK, MALLARD, PINK, BLUE, PRINT };
constexpr int kPlumages = PRINT, kPrints = 6;
enum Hat : int16_t { PARTY, CROWN, TOP_HAT, PIRATE, CAP, PROPELLER, VIKING, SANTA, BOW, SHADES, BARE };
constexpr int kHats = BARE;
enum Eye : int16_t { OPEN, SHUT, WIDE, UP, BACK };
enum Extra : int16_t { NOTHING, SCARF, WOOL, FISH };

// The paper of a print, and its dots.
struct Paper {
  zilloscope::Rgb plain, dots;
};
extern const Paper kPapers[kPrints];

// What a duck does; whole numbers only, so that two poses compare byte by byte. Of a duck from the side, (0, 0) is under
// its body and it looks to the right; from the front, it stands on (0, 0).
struct Pose {
  int16_t scale{100};  // hundredths: at 100, a duck is about 26 x 26 pixels
  int16_t plumage{YELLOW}, hat{BARE};
  int16_t beak{0};     // 0 shut to 3 wide open
  int16_t eye{OPEN};
  int16_t tilt{0};     // 256ths of a turn; from the front too
  int16_t squash{0};   // -2 stretched to 2 flat
  int16_t frame{0};    // of the propeller, or of the feet of a diver
  // From the side.
  int16_t wing{0};     // 0 folded, 1 to 8 the beat
  int16_t flies{0}, dives{0}, baby{0}, legs{0};  // yes or no
  int16_t extra{NOTHING};
  // From the front.
  int16_t front{0};    // yes or no
  int16_t left_wing{12}, right_wing{12};  // 0 hanging, 64 out, 128 up
  int16_t leg{0};      // the raised one: -1 left, 1 right
  int16_t look{0};     // -1 to 1
  int16_t back{0};     // seen from behind

  bool operator==(const Pose &other) const;
};

// A picture for each duck of a scene, and those that never change (clouds).
class Flock {
 public:
  // Room for `count` ducks of at most `scale` hundredths, and for `more` cells.
  void start(int count, int scale, int more = 0);
  // The picture of the duck `index` in this pose, until the next one of the same index.
  const toon::Picture &pose(int index, const Pose &pose);
  // The figure described since pen().start(), kept until start().
  toon::Picture keep();
  toon::Toon &pen() { return toon_; }
  bool whole() const { return whole_; }  // every picture so far had the room it needed (the tests look at it)

 private:
  struct Duck {
    Pose pose;
    toon::Picture picture;
    bool drawn{false};
  };
  std::vector<Duck> ducks_;
  std::vector<uint8_t> cells_;  // of all the pictures, in one block: it goes to the PSRAM
  size_t kept_{0};
  toon::Toon toon_;
  bool whole_{true};
};

}  // namespace ducks
}  // namespace megazillo
