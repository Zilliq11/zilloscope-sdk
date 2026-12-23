#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "gold_runner_game.h"
#include "tour.h"

namespace megazillo {

class Pen;

// The gold runner, who plays by himself: ladders, bars, bricks to dig, guards who fall in the holes, and a ladder that
// leads out once all the gold is taken. The rules are in gold_runner_game.h, the drawings and the colours in
// gold_runner_art.h; the levels, and the games shown one after the other (each one is won), in gold_runner_levels.h.
// Options: style modern (a painted world for each level, the default) or retro (flat colours on black, a line of
// score); close_up (twice as large, the picture goes with the runner; off by default: the whole level); world (tour,
// all of them in turn, the default, or the one to stay in: mine, temple, ice, castle); hud (on by default; false
// removes the gold counter and the small name of the level, or the line of score of retro, never the large words of
// modern at the start and at the end of a level); speed.
class GoldRunnerEffect : public zilloscope::Effect {
 public:
  explicit GoldRunnerEffect(const zilloscope::Params &params);
  const char *type() const override { return "gold_runner"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  static constexpr int kIntro = 44, kOutro = 58;  // the steps before a game, and after it

 private:
  using Game = GoldRunnerGame;
  static constexpr int kWide = Game::kColumns * Game::kCloseCell, kHigh = Game::kRows * Game::kCloseCell;
  static constexpr int kLamps = 5;
  struct Lamp {  // its cell
    int x, y;
  };

  void play_(uint64_t step);
  int slot_(int turn) const;

  void begin_scenery_();
  void paint_row_(int y);
  void show_scenery_(Pen &pen, int top, int bottom);

  void draw_modern_(Pen &pen);
  void draw_lamps_(Pen &pen) const;
  void draw_holes_(Pen &pen) const;
  void draw_way_out_(Pen &pen) const;
  void draw_gold_(Pen &pen) const;
  void draw_events_(Pen &pen) const;
  void draw_board_(Pen &pen) const;
  void draw_banner_(Pen &pen, const char *text, zilloscope::Rgb c, float open) const;
  void draw_iris_(Pen &pen, float cx, float cy, int radius) const;
  template<typename Tint> void draw_figure_(Pen &pen, const Game::Actor &actor, bool runner, const Tint &tint) const;
  void draw_retro_(Pen &pen);

  bool retro_;
  int cell_;  // pixels: 8, or 16 close up
  int unit_;  // pixels of the drawings' strokes: 1, or 2 close up
  int stay_;  // in this world, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;   // the speed option, in thousandths
  std::vector<uint8_t> turns_;  // the games shown in turn, places in kGames
  uint32_t round_{0};           // the steps they take, all of them
  int first_{0};                // the turn that begins

  Game game_;
  int turn_{-1};     // whose game it is
  int at_{0};        // steps since its turn began
  int end_{0};       // steps since the runner was out, 0 or less until then
  int left_{0}, top_{0};  // of the level, the pixel in the corner of the display

  // What does not move in the level, painted row by row when a row is first shown, and kept.
  std::vector<uint8_t> scenery_;
  int painted_level_{-1};
  bool painted_[kHigh];
  uint8_t ridge_[kWide];  // the snow of the glacier: its first row in each column
  Lamp lamps_[kLamps];
  int lamp_count_{0};
};

// Adds the "gold_runner" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_gold_runner(zilloscope::Registry &registry);

}  // namespace megazillo
