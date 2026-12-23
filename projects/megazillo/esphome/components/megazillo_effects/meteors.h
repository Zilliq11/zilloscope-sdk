#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "../zilloscope_fx/rock_game.h"

namespace megazillo {

// A ship in a field of rocks, that plays by itself: it aims ahead of what it shoots, gets out of the way, drifts,
// jumps to hyperspace when cornered and sometimes loses; two saucers cross each wave, and a ring of light ends it,
// every 45 s. The rules are the core's (zilloscope_fx/rock_game.h): wave n is played from a hash of the seed and of n,
// and found again from its first step by a mirror that joins late; here is the drawing, objects drawn only within
// their reach.
// Options: style arcade (bare lines of light, the default), neon (coloured tubes over a grid that every blast bends),
// relief (rocks in relief under one light, a planet behind) or deep (the same, the screen following the ship through a
// larger world, with a radar); ships (1 or 2, each with its score); hud (the scores and the ships left, on by
// default); speed.
class MeteorsEffect : public zilloscope::Effect {
 public:
  explicit MeteorsEffect(const zilloscope::Params &params);
  const char *type() const override { return "meteors"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  using Game = zilloscope::fx::RockGame;
  enum class Style : uint8_t { ARCADE, NEON, RELIEF, DEEP };
  static constexpr int kGridStep = 8, kColumns = 192 / kGridStep + 1, kRows = 64 / kGridStep + 1;
  static constexpr int kStars = 74, kFlung = 64;
  static constexpr int kPlanetRadius = 27, kPlanetWidth = 4 * kPlanetRadius + 1, kPlanetHeight = 2 * kPlanetRadius + 1;
  static constexpr int kRelief = 48;  // points across a rock's map
  struct Ground {      // a point of a rock's map
    int8_t x, y;       // its slope, x 64
    int8_t light;      // its light when flat, x 16 tones; kNoGround outside the rock
  };
  struct Star {
    float x, y;
  };

  void begin_(uint32_t wave);
  void carve_rocks_();
  void paint_planet_();
  // Calls draw(x, y) for each place where something of the world, of that radius, shows on screen.
  template<typename Draw> void places_(float x, float y, float radius, bool wraps, const Draw &draw) const;
  bool hidden_(const Game::Ship &ship) const;
  float flung_at_(int age) const { return flung_[age < kFlung ? age : kFlung - 1]; }

  void draw_arcade_(zilloscope::fx::Fb &fb) const;
  void draw_neon_(zilloscope::fx::Fb &fb);
  void draw_grid_(zilloscope::fx::Fb &fb);
  void draw_relief_(zilloscope::fx::Fb &fb) const;
  void draw_sky_(zilloscope::fx::Fb &fb) const;
  void draw_rock_(zilloscope::fx::Fb &fb, const Game::Rock &rock, float x, float y) const;
  void draw_blast_(zilloscope::fx::Fb &fb, const Game::Burst &burst) const;
  void draw_radar_(zilloscope::fx::Fb &fb) const;
  void draw_hud_(zilloscope::fx::Fb &fb, const zilloscope::Rgb (&colors)[2], int light) const;

  Style style_;
  int ships_;
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  uint32_t wave_{0};
  bool begun_{false};
  Game game_;
  float flung_[kFlung];  // how far a spark thrown at 1 pixel per step has gone after n steps
  // neon: the grid's knots, pushed by the blasts
  float grid_x_[kColumns * kRows], grid_y_[kColumns * kRows], grid_push_[kColumns * kRows];
  // relief and deep
  Star stars_[kStars];
  std::vector<Ground> ground_;    // four rocks
  std::vector<uint8_t> planet_;   // the wave's planet, one of the eight colours below per pixel, 0 for none
  zilloscope::Rgb planet_colors_[8];
  float planet_x_{0}, planet_y_{0};
};

// Adds the "meteors" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_meteors(zilloscope::Registry &registry);

}  // namespace megazillo
