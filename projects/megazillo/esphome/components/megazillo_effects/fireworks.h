#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

class Pen;

namespace fireworks {

constexpr int kShowSteps = 1360;  // a show, in steps of 33 ms: 45 s
constexpr int kRise = 30;         // steps a shell takes to go up

// A shell of a show.
struct Shell {
  int16_t at;     // the step of the show it goes up at; it opens kRise steps later
  uint8_t kind;   // in kKinds (fireworks_art.h)
  int first;      // of its sparks, in the effect's; -1 while it has none
  float from;     // the column it goes up from
  float x, y;     // where it opens
  float size;     // from its middle to its farthest sparks
  zilloscope::Rgb young, old;
  uint32_t seed;  // of its sparks
};

// The shells of a show, from the seed of the effect and the number of the show alone.
void write_show(std::vector<Shell> &show, uint32_t seed, uint32_t number, bool close_up, bool new_year);

// Where a spark of a shell goes, 1 for the size of the shell, before it falls.
struct Aim {
  float x, y;
};
Aim aim(int kind, uint32_t seed, int spark);

// `age` steps after its shell opened (at a speed the steps are not whole): how far a spark has come, 1 for all its way;
// and how far a heavy one has fallen, in pixels.
float way(float age);
float fall(float age);

// Whether a shell is open, `age` steps after it opened.
bool alive(int kind, float age);

}  // namespace fireworks

// Fireworks over a town and its river, a show of 45 s, another one each time: shells one by one, then in pairs, then
// with fountains, a volley, and five golden willows to end. The water mirrors the sky. The kinds of shells, their
// colours and the letters are in fireworks_art.h.
// Nothing is kept from one frame to the next but what the time gives back: a show depends on the seed and on its
// number alone, and a spark is at its aim, times the way made against the air, lower by its fall.
// Options: new_year (a countdown and wishes made of sparks open the show, the clock of the tower reaches midnight; off
// by default); close_up (no town, shells almost twice as large with longer trails; off by default); speed.
class FireworksEffect : public zilloscope::Effect {
 public:
  explicit FireworksEffect(const zilloscope::Params &params);
  const char *type() const override { return "fireworks"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // What the last frame cost, for the test: the points of light it drew, the sparks it keeps.
  int points() const { return points_; }
  int sparks() const { return int(sparks_.size()); }

 private:
  static constexpr int kStars = 60, kColumns = 192, kRows = 64, kWaterRows = 14;
  struct Spark {
    int16_t x, y;  // its aim, in 4096ths
    uint32_t hash;
  };
  struct Star {
    uint8_t x, y, rate, phase;
  };
  struct Window {
    uint8_t x, y, turn;
    bool cold;
  };
  struct Moment;  // the time of a frame

  void build_town_();
  void throw_sparks_(float t);
  void sky_(Pen &pen, const Moment &now, float (&light)[3]) const;
  void shells_(Pen &pen, const Moment &now);
  void rise_(Pen &pen, const fireworks::Shell &shell, float age);
  void burst_(Pen &pen, const fireworks::Shell &shell, float age);
  void words_(Pen &pen, const Moment &now);
  void word_(Pen &pen, const char *text, int middle, int row, int gap, float age, int hold, zilloscope::Rgb color,
             uint32_t seed);
  void town_(Pen &pen, const Moment &now, const float (&light)[3]);
  void fountains_(Pen &pen, const Moment &now);
  void water_(Pen &pen, const Moment &now) const;
  void point_(Pen &pen, float x, float y, zilloscope::Rgb color, float strength);

  bool new_year_, close_up_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  uint32_t number_{0};  // of the show in show_
  std::vector<fireworks::Shell> show_;  // empty: not written yet
  std::vector<Spark> sparks_;           // of the shells that are open, one shell after the other
  std::vector<uint8_t> open_;           // these shells, in the order of their sparks
  int points_{0};
  zilloscope::Rgb rows_[kRows];  // the sky
  Star stars_[kStars];
  uint8_t roofs_[kColumns];  // the top of the town
  std::vector<Window> windows_;
  int8_t waver_[kWaterRows][256];  // how far a row of the water moves its picture, by an angle of the sine table
};

// Adds the "fireworks" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_fireworks(zilloscope::Registry &registry);

}  // namespace megazillo
