#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/brick_game.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

namespace kit {
class Frame;
}

// A brick breaker that plays by itself, Megazillo's redrawn for 35 x 25: a new wall every 45 s, always cleared in
// time. The rules are the core's (zilloscope_fx/brick_game.h): level n is played from a hash of the seed and of n, and
// found again from its first step by a mirror that joins late; here are the walls and the drawing. The balls are 2 x 2
// LEDs and glide: a ball or the end of a paddle between two LEDs lights each by the part it covers.
// Options: style classic (a paddle at the bottom, 7 x 5 bricks, four walls in turn, the default), duel (two paddles at
// the sides, the wall between them, each one's bricks counted behind the game) or pictures (the wall is one large
// picture in bricks of 2 x 2 LEDs, eight in turn: a heart, an invader, a cat, a duck, a fish, a ghost, a rocket, a
// mushroom); speed.
class BricksEffect : public zilloscope::Effect {
 public:
  explicit BricksEffect(const zilloscope::Params &params);
  const char *type() const override { return "bricks"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  enum class Style : uint8_t { CLASSIC, DUEL, PICTURES };

  void begin_(uint32_t level);
  void draw_bricks_(kit::Frame &f) const;
  void draw_bursts_(kit::Frame &f) const;
  void draw_players_(kit::Frame &f) const;
  void draw_fireworks_(kit::Frame &f) const;

  Style style_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  uint32_t level_{0};
  bool begun_{false};
  zilloscope::fx::BrickGame game_;
  std::vector<float> light_;  // the frame
};

// Adds the "bricks" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_bricks(zilloscope::Registry &registry);

}  // namespace zillominee
