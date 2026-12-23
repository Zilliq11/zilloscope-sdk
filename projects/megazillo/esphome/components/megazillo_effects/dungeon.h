#pragma once
#include <cstdint>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "dungeon_plan.h"
#include "dungeon_view.h"
#include "pen.h"
#include "tour.h"

namespace megazillo {

// Four adventurers in a dungeon, seen through their eyes, who play by themselves, another level every 45 s, in four
// places in turn: a crypt, sewers, a temple, a forge. Corridors with torches, gold, a potion, a door that goes up, a
// chest, two monsters to fight blow by blow, then the stairs to the next level. The level is worked out before it is
// played (dungeon_plan.h) and what they see is in dungeon_view.h; a frame depends on its step alone. The drawings and
// the colours are in dungeon_art.h.
// Options: place (tour, the four in turn, the default, or the one to stay in: crypt, sewers, temple, forge); hud (the
// four faces and their life, the map that fills in, the line of text; on by default; the name of the place at the start
// and what flies in a fight stay without it); speed.
class DungeonEffect : public zilloscope::Effect {
 public:
  explicit DungeonEffect(const zilloscope::Params &params);
  const char *type() const override { return "dungeon"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  static constexpr int kSlot = dungeon::Plan::kSlot;  // steps of a level

  int place_of_level(uint32_t number) const;
  const dungeon::Plan &plan() const { return plans_[current_]; }  // of the last frame
  const dungeon::Plan &next_plan() const { return plans_[1 - current_]; }

 private:
  void take_plan_(uint32_t number);
  void draw_fight_(Pen &pen, const dungeon::Plan::Fight &fight, int at) const;
  void draw_blow_(Pen &pen, const dungeon::Plan::Blow &blow, bool from_right, float since) const;
  void draw_strike_(Pen &pen, float since) const;
  void draw_strength_(Pen &pen, const dungeon::Plan::Fight &fight, float at) const;
  void draw_title_(Pen &pen, int at) const;
  void draw_line_(Pen &pen, int at) const;
  void draw_faces_(Pen &pen, int at) const;
  void draw_map_(Pen &pen, int at) const;

  int stay_;  // in this place, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  int first_{0};  // place

  dungeon::Plan plans_[2];  // of the level that is played, and of the next one, made ahead a part a step
  int current_{0};
  dungeon::View view_;
};

// Adds the "dungeon" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_dungeon(zilloscope::Registry &registry);

}  // namespace megazillo
