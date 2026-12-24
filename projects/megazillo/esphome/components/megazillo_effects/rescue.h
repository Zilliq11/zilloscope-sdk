#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "rescue_cave.h"

namespace megazillo {

class Pen;

// Twenty gnomes who go home through a cave on three floors, by themselves: they walk straight on and turn back at
// walls. The first who gets where the way is cut is given a job: a bridge, a tunnel, a shaft, a ramp, a bomb; another
// holds the others back. Everybody gets home. A level every 57 s. The rules are in rescue_cave.h, the levels shown one
// after the other in rescue_draws.h, the drawings and the colours in rescue_art.h.
// Options: place (tour, the four in turn, the default, or the one to stay in: mine, garden, ice, works); hud (on by
// default; false removes the number of those who are home and the brackets around who works or is ahead, never the name
// of the place nor the words of the end); speed.
class RescueEffect : public zilloscope::Effect {
 public:
  explicit RescueEffect(const zilloscope::Params &params);
  const char *type() const override { return "rescue"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  using Cave = RescueCave;
  static constexpr int kWidth = Cave::kWide, kHeight = Cave::kHigh;
  static constexpr int kWheelReach = 10;  // pixels from the middle of a wheel of the clockworks to its last tooth

  // A level and its picture, everything that does not move: for each pixel a place in the palette, painted again where
  // somebody digs or builds.
  struct Stage {
    bool begun{false};
    uint32_t number{0};
    int place{0};
    int painted{0};  // columns
    Cave cave;
    int aim_x{0}, aim_y{0};  // where the brackets are, in 256ths of a pixel
    std::vector<uint8_t> picture;
    zilloscope::Rgb palette[256];
  };

  void play_(uint64_t step);
  void prepare_(Stage &stage, uint32_t number) const;
  static void advance_(Stage &stage);
  static void follow_(Stage &stage);
  static void mix_colors_(Stage &stage);
  static void paint_(Stage &stage, int left, int top, int right, int bottom);
  void shake_();

  // Calls draw(pixel, u, v) for each pixel without rock at most `reach` from (x, y) of the picture, both ways.
  template<typename Draw> void behind_(Pen &pen, int x, int y, int reach, const Draw &draw) const;
  void draw_ground_(Pen &pen) const;
  void draw_lamps_(Pen &pen) const;
  void draw_clouds_(Pen &pen) const;
  void draw_glitter_(Pen &pen) const;
  void draw_wheels_(Pen &pen) const;
  void draw_water_(Pen &pen) const;
  void draw_trapdoor_(Pen &pen) const;
  void draw_house_(Pen &pen) const;
  void draw_bomb_(Pen &pen, const Cave::Bomb &bomb) const;
  void draw_gnome_(Pen &pen, int number) const;
  void draw_event_(Pen &pen, const Cave::Event &event) const;
  void draw_blast_(Pen &pen, const Cave::Event &blast, int age) const;
  void draw_hud_(Pen &pen) const;
  void draw_words_(Pen &pen) const;

  int stay_;  // in this place, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};

  Stage stages_[2];  // this level, and the next one: its picture is painted a few columns a step before it is shown
  int shown_{0};
  int at_{0};              // the step of the level that is drawn
  int left_{0}, top_{0};   // the corner of the picture in this frame: a blast shakes it

  // A wheel of the clockworks: the part of it that each pixel is in, and the angle there, 256 for a turn.
  enum Part : uint8_t { NOTHING, SPOKES, RIM, TEETH };
  uint8_t wheel_part_[2 * kWheelReach + 1][2 * kWheelReach + 1];
  uint8_t wheel_angle_[2 * kWheelReach + 1][2 * kWheelReach + 1];
};

// Adds the "rescue" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_rescue(zilloscope::Registry &registry);

}  // namespace megazillo
