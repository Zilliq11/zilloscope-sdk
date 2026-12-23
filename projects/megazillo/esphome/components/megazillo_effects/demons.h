#pragma once
#include <cstdint>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "demons_game.h"
#include "demons_view.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {

// A soldier alone against demons, who plays by himself, another map every 45 s, in four places in turn: a moon base, a
// citadel, a foundry, an inferno. Rooms of all heights, stairs, courtyards, pools, three weapons, barrels that blow up,
// a horned lord in the last room, then the gate. The maps are in demons_level.h, the game in demons_game.h, what he
// sees in demons_view.h, the games shown (chosen among those that end in time) in demons_draws.h, the drawings and the
// colours in demons_art.h.
// Options: place (tour, the four in turn, the default, or the one to stay in: base, citadel, foundry, inferno); hud
// (the bar under the view: shells, life, his face, armour, demons killed; on by default; false gives the whole height
// to the view, with the weapon alone; the name of the place and the score at the end stay); speed.
class DemonsEffect : public zilloscope::Effect {
 public:
  explicit DemonsEffect(const zilloscope::Params &params);
  const char *type() const override { return "demons"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  static constexpr int kSlot = 1380;  // steps of a map, 45.5 s
  static constexpr int kBarTop = 50, kBarRows = Pen::kHeight - kBarTop;  // the first row of the bar, its rows

  int place_of_game(uint32_t number) const;
  const demons::Game &game() const { return game_; }
  const demons::View &view() const { return view_; }

 private:
  void draw_weapon_(Pen &pen, int high) const;
  void draw_bar_(Pen &pen);
  void paint_bar_(Pen &pen) const;
  void draw_face_(Pen &pen, int x, int y) const;
  void draw_light_(Pen &pen, int high) const;
  void draw_title_(Pen &pen, uint32_t number, int place, int at) const;
  void draw_score_(Pen &pen, int place, int since) const;

  int stay_;  // in this place, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  int first_{0};  // place

  demons::Game game_;
  uint32_t number_{0};  // of the game
  bool begun_{false};
  demons::View view_;
  // What never changes in the bar, drawn once.
  uint8_t bar_[Pen::kWidth * kBarRows * 3];
  bool bar_ready_{false};
};

// Adds the "demons" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_demons(zilloscope::Registry &registry);

}  // namespace megazillo
