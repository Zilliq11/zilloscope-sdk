#pragma once
#include <cstdint>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/brick_game.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

// A brick breaker that plays by itself: a wall falls into place, the paddle and its balls take it down, capsules give
// more balls, a wide paddle or a fire ball, lasers finish the last bricks, then a ring of light and fireworks until
// the next level, every 45 s. The rules are the core's (zilloscope_fx/brick_game.h): level n is played from a hash of
// the seed and of n, and found again from its first step by a mirror that joins late; here are the walls and the
// drawing, objects drawn only within their reach.
// Options: style classic (a paddle at the bottom, 16 x 6 bricks, four walls in turn, the default), duel (two paddles
// at the sides, the wall between them, each one's bricks counted behind the game) or pictures (the wall is a picture
// in small bricks: ZILLO, bugs, hearts, cats); speed.
class BricksEffect : public zilloscope::Effect {
 public:
  explicit BricksEffect(const zilloscope::Params &params);
  const char *type() const override { return "bricks"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  enum class Style : uint8_t { CLASSIC, DUEL, PICTURES };

  void begin_(uint32_t level);
  void draw_bricks_(zilloscope::fx::Fb &fb) const;
  void draw_bursts_(zilloscope::fx::Fb &fb) const;
  void draw_players_(zilloscope::fx::Fb &fb) const;
  void draw_fireworks_(zilloscope::fx::Fb &fb) const;

  Style style_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  uint32_t level_{0};
  bool begun_{false};
  zilloscope::fx::BrickGame game_;
  zilloscope::Rgb hues_[256];  // the ring's colours
};

// Adds the "bricks" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_bricks(zilloscope::Registry &registry);

}  // namespace megazillo
