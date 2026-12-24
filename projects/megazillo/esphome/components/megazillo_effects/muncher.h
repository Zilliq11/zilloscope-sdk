#pragma once
#include <cstdint>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "drawing.h"
#include "muncher_level.h"
#include "muncher_scenery.h"

namespace megazillo {

class Pen;

// A hungry hero in a maze: he eats every crumb, four pursuers hunt him, each in its own way, and four large crumbs turn
// the hunt round for a while; everybody plays by itself. A level every 55.4 s, that ends with the hunt in large. The
// rules are in muncher_level.h, the levels shown one after the other (seven out of eight are won) in muncher_draws.h, the drawings
// and the colours in muncher_art.h, the maze and its floor in muncher_scenery.h.
// Options: style modern (hedges, coral, stone or tubes of light, the default) or retro (thin lines on black, flat
// colours; the same levels); world (tour, all of them in turn, the default, or the one to stay in: garden, reef, manor,
// factory); hud (on by default; false removes the lives on the left and the gauge of the crumbs on the right, never the
// large words nor the points of a pursuer caught); speed.
class MuncherEffect : public zilloscope::Effect {
 public:
  explicit MuncherEffect(const zilloscope::Params &params);
  const char *type() const override { return "muncher"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  using Level = MuncherLevel;
  struct Place {  // on the display, in pixels
    float x, y;
  };

  int world_of_(uint32_t number) const;
  void play_(uint64_t step);
  void paint_ahead_(uint32_t number, int rows);
  static Place place_(Level::Spot spot);

  void draw_maze_(Pen &pen) const;
  void draw_water_(Pen &pen) const;
  void draw_crumbs_(Pen &pen) const;
  void draw_pursuers_(Pen &pen) const;
  void draw_bubble_(Pen &pen, Place at) const;
  void draw_hero_(Pen &pen) const;
  void draw_last_turns_(Pen &pen, Place at) const;
  void draw_lamplight_(Pen &pen) const;
  void draw_events_(Pen &pen) const;
  void draw_board_(Pen &pen) const;
  void draw_words_(Pen &pen) const;
  void draw_interlude_(Pen &pen, int at) const;

  bool retro_;
  int stay_;  // in this world, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};

  Level level_;
  bool begun_{false};
  uint32_t number_{0};  // of the level
  int at_{0};           // the step of the level that is drawn
  int world_{0};
  Inks hero_inks_, pursuer_inks_[Level::kPursuers], fear_inks_, pale_inks_;  // the last ones when the fear ends

  // The maze and its floor. While the hunt is shown in large, those of the next level, a row a step.
  muncher::Scenery scenery_;
  uint32_t painted_number_{0};  // of the level it is for
};

// Adds the "muncher" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_muncher(zilloscope::Registry &registry);

}  // namespace megazillo
