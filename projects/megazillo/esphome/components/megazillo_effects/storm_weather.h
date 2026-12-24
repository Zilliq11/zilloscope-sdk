#pragma once
// What the three places of the storm share (storm.h): a smooth noise, the lightning, the light it throws on the clouds,
// the rain. Everything follows from the seed, the number of the round and the step in it.
#include <cstdint>

#include "../zilloscope_gfx/color.h"
#include "../zilloscope_gfx/rng.h"

namespace megazillo {

class Pen;

namespace storm {

constexpr int kWidth = 192, kHeight = 64;
constexpr int kRound = 1200;  // steps of 33 ms: 40 s

constexpr int part(float k) { return int(k * 256); }  // of a colour, in 256ths

// ======================= a smooth noise =======================

// Random bytes on a lattice, 0 to 255, joined smoothly. It comes back after 64 points, farther than any of its uses
// goes. `kind`: another noise for each number, all from the same lattice.
int noise(int kind, float x, float y);

// The same for all the columns of the display at once, row by row: where each column falls between two points is worked
// out here, once.
class NoiseColumns {
 public:
  // The column x is at x / wide + from. `wide` is 3 at least.
  explicit NoiseColumns(float wide, float from = 0);
  // The noise of each column, at the row y of the lattice.
  void row(uint8_t *out, int kind, float y) const;

 private:
  static constexpr int kPoints = kWidth / 3 + 3;
  int first_;                // the point of the lattice on the left of the column 0
  uint8_t point_[kWidth];    // from that one, the one on the left of each column
  uint8_t part_[kWidth];     // and how much of the next one it takes, in 256ths
};

// ======================= the lightning =======================

struct Strike {
  int16_t at;     // the step of the round
  int16_t x;      // the column it falls from
  bool bolt;      // seen; or the light alone, from behind the clouds
  float force;    // up to 1
  uint32_t id;    // of its shape
};

// The strikes of a round.
struct Lightning {
  static constexpr int kMost = 48;  // one every 22 steps at the most
  Strike strikes[kMost];
  int count{0};

  void draw(uint32_t seed, uint32_t number);
};

// What a step gets of them.
struct Flash {
  float light{0};  // 0 to 1; it flickers for half a second
  int age{0};      // steps since its strike
  Strike strike{};

  Flash(const Lightning &lightning, int at);
  bool bolt() const { return light > 0 && strike.bolt; }
};

// The bolt, from the top of the display down to the row `bottom`. tops: for each column, the first row that hides it,
// or nullptr when nothing does.
void draw_bolt(Pen &pen, const Flash &flash, int bottom, const uint8_t *tops);

// The clouds lit from inside, the most where the strike is.
class Glare {
 public:
  static constexpr zilloscope::Rgb kColor{150, 150, 235};

  // How the light falls. far: what every column gets, near: how much more the strike's own; reach: in columns; soft:
  // it falls as the square. dark, bright: from the thick of a cloud to its thinnest. height: the rows it fades over, 0:
  // it does not.
  struct Look {
    float far, near;
    int reach;
    bool soft;
    float dark, bright;
    int height;
  };
  Glare(const Flash &flash, const Look &look, float cloud);
  // The light that each column of a row gets, in 256ths of kColor.
  void row(uint8_t *light, int y) const;

 private:
  NoiseColumns columns_;
  uint8_t light_[kWidth];
  int dark_, bright_, height_;
  float cloud_;
};

// ======================= the rain =======================

// lean: columns a drop goes to the left over five rows. strength: up to 1.
void draw_rain(Pen &pen, int at, float lean, float strength);

}  // namespace storm
}  // namespace megazillo
