#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "pen.h"
#include "war_room_film.h"
#include "war_room_kit.h"

namespace megazillo {

// The end of the world, in three styles, the first one drawn here and the two others by a Film (war_room_film.h):
// - phosphor (the default): seen from a war room, on a green phosphor screen, a round every 42 s, in three acts: the alert
//   (a radar that fills up, DEFCON 5 to 1), the launches (missiles over the map of the world, more and more of them, a
//   count of the impacts), the explosion (a flash, a mushroom cloud that rolls), then GAME OVER;
// - cinema: a red alert and its countdown, the launch of a missile by night, its fall on a city, 43.5 s;
// - archive: the same launch and the same fall on an old brown reel, after its leader, 34.5 s.
// Other launches, another city each round. The drawings and the colours are in war_room_art.h.
// A frame depends on the seed and on the time alone: nothing is kept from one to the next.
// Options: style, speed.
class WarRoomEffect : public zilloscope::Effect {
 public:
  // The acts of the phosphor screen, in ms.
  static constexpr uint32_t kAlert = 12000, kLaunches = 15000, kBlast = 15000;
  static constexpr uint32_t kRound = kAlert + kLaunches + kBlast;
  static constexpr int kMissiles = 46;

  explicit WarRoomEffect(const zilloscope::Params &params);
  const char *type() const override { return "war_room"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // A missile of a round: when it leaves (ms into the act), from where and to where, how high its way rises. The test
  // reads it too.
  static constexpr uint32_t kFlight = 2600;  // ms
  struct Missile {
    uint32_t leaves;
    int from_x, from_y, to_x, to_y;
    float top;
  };
  static Missile missile_of(uint32_t seed, int index);
  static bool land(int x, int y);

 private:
  static constexpr int kRadar = 28;  // its radius
  static constexpr int kSide = 2 * kRadar + 1;

  void alert_(Pen &pen, zilloscope::fx::Fb &fb, uint32_t t, uint32_t seed) const;
  void launches_(Pen &pen, zilloscope::fx::Fb &fb, uint32_t t, uint32_t seed) const;
  void blast_(Pen &pen, zilloscope::fx::Fb &fb, uint32_t t, uint32_t seed);

  zilloscope::fx::Pace pace_;
  uint32_t seed_{0};
  // Of each pixel of the radar's square: its angle (256 a turn), and 0 outside, 1 inside, 2 on a line.
  std::vector<uint8_t> angles_, kinds_;
  zilloscope::Rgb heat_[256];  // the cloud on the phosphor, from cold to hot
  war_room::Cloud cloud_;
  std::unique_ptr<war_room::Film> film_;  // of the two other styles
};

// Adds the "war_room" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_war_room(zilloscope::Registry &registry);

}  // namespace megazillo
