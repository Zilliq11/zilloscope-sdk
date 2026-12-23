#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "artillery_battle.h"

namespace megazillo {

class Pen;

// Two teams of moles on a land that every shell digs, who play by themselves: they walk a little, aim against the wind,
// and fire rockets, grenades and clusters, or call a bomber. A battle every 55 s. The rules are in artillery_battle.h,
// the battles shown one after the other, with their shots, in artillery_draws.h, the drawings and the colours in
// artillery_art.h.
// Options: close_up (twice as large, the picture goes from who fires to the shell and to what it hits; off by default:
// the whole field); place (tour, the four in turn, the default, or the one to stay in: meadow, canyon, snow, moon,
// where all falls more slowly); hud (on by default; false removes the bars of the teams, the wind and the points over
// the moles, never the name of the place nor the winner); speed.
class ArtilleryEffect : public zilloscope::Effect {
 public:
  explicit ArtilleryEffect(const zilloscope::Params &params);
  const char *type() const override { return "artillery"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // The battle as far as it was last drawn: for the test.
  const ArtilleryBattle &battle() const { return battle_; }

 private:
  using Battle = ArtilleryBattle;
  static constexpr int kWidth = Battle::kWide, kHeight = Battle::kHigh;
  static constexpr int kStrip = 8;   // columns of the ground painted at once
  static constexpr int kRamp = 31;   // rows under the ridge of a hill where its colour changes
  static constexpr int kPlanet = 9;  // the radius of the one over the moon

  void play_(uint64_t step);
  void begin_(uint32_t number);
  void advance_();
  void follow_();
  void look_();

  void mix_colors_();
  void paint_strip_(int strip);
  void paint_shown_();
  void paint_rest_(int strips);
  void scorch_(const Battle::Event &blast);

  // A place of the field on the display, in pixels.
  float across_(float x) const { return x * float(zoom_) - float(left_); }
  float down_(float y) const { return y * float(zoom_) - float(top_); }

  void draw_sky_(Pen &pen) const;
  void draw_hills_(Pen &pen) const;
  void draw_clouds_(Pen &pen) const;
  void draw_ground_(Pen &pen) const;
  void draw_kegs_(Pen &pen) const;
  void draw_unit_(Pen &pen, int number) const;
  void draw_weapon_(Pen &pen, const Battle::Unit &unit, float x, float y) const;
  void draw_aim_(Pen &pen, const Battle::Unit &unit, float x, float y) const;
  void draw_grenade_(Pen &pen, float x, float y, bool lit) const;
  void draw_shell_(Pen &pen, const Battle::Shell &shell) const;
  void draw_event_(Pen &pen, const Battle::Event &event) const;
  void draw_blast_(Pen &pen, const Battle::Event &blast, int age) const;
  void draw_sea_(Pen &pen) const;
  void draw_hud_(Pen &pen) const;
  void draw_words_(Pen &pen) const;

  int zoom_;  // pixels of the display for one of the field: 1, or 2 close up
  int stay_;  // in this place, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};

  Battle battle_;
  bool begun_{false};
  uint32_t number_{0};  // of the battle
  int place_{0};
  float eye_x_{0}, eye_y_{0};   // where the picture goes close up: its top left corner, in pixels of the display
  int left_{0}, top_{0};        // the same in this frame, with what a blast shakes
  float breeze_{0}, drift_{0};  // the wind as the clouds feel it, and how far it has taken them

  // The ground as it is drawn: for each of its pixels a place in the palette, 0 for none. Painted strip by strip, the
  // one that is shown first, all of it before the first hole.
  std::vector<uint8_t> ground_;
  uint64_t painted_{0};  // a bit per strip
  zilloscope::Rgb palette_[256];
  zilloscope::Rgb ramps_[2][kRamp];   // the hills far away and near, from their ridge down
  uint32_t planet_[2 * kPlanet + 1];  // its lands, a bit per column
};

// Adds the "artillery" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_artillery(zilloscope::Registry &registry);

}  // namespace megazillo
