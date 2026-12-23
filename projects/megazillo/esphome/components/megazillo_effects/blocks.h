#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "blocks_game.h"

namespace megazillo {

class Pen;

// Two animals who play falling blocks against each other, by themselves: the lines that one clears go to the other as
// grey lines from below. A game every 43.6 s. The rules are in blocks_game.h, the games shown one after the other in
// blocks_draws.h, the drawings and the colours in blocks_art.h, the sceneries in blocks_scenery.h.
// Options: blocks (the look of the blocks: random, another one each game, the default; or gems, neon, candy, wood);
// scene (the scenery: random, the default, or one of the same four, drawn apart from the look); speed.
class BlocksEffect : public zilloscope::Effect {
 public:
  explicit BlocksEffect(const zilloscope::Params &params);
  const char *type() const override { return "blocks"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  // What a game of this number is drawn with, on a display with this seed: the test reads them too.
  struct Cast {
    int look, scenery;
    int animals[2];  // left, right: always two that differ
  };
  static Cast cast_of(uint32_t seed, uint32_t number);

 private:
  using Game = BlocksGame;
  static constexpr int kCell = 4, kSmallCell = 3;  // pixels: in a well, and of the piece to come
  static constexpr int kWellWide = Game::kColumns * kCell, kWellHigh = Game::kRows * kCell;
  enum class Mood : uint8_t { CALM, GLAD, HURT, OUT };

  Cast cast_(uint32_t number) const;
  void play_(uint64_t step);
  void begin_(uint32_t number);
  void make_blocks_();
  void paint_ahead_(int scenery, int rows);

  void draw_well_(Pen &pen, int side) const;
  void draw_cell_(Pen &pen, int kind, int x, int y, int white = 0, int bright = 256) const;
  void draw_piece_(Pen &pen, const Game::Well &well, int left) const;
  void draw_next_(Pen &pen, int side) const;
  Mood mood_(int side) const;
  void draw_animal_(Pen &pen, int side) const;
  void draw_events_(Pen &pen) const;
  void draw_shots_(Pen &pen) const;
  void draw_title_(Pen &pen) const;
  void draw_winner_(Pen &pen) const;

  int stay_look_, stay_scenery_;  // the ones the options name, or kTour: drawn for each game
  zilloscope::fx::Pace pace_;     // the speed option, in thousandths
  uint32_t seed_{0};

  Game game_;
  bool begun_{false};
  uint32_t number_{0};  // of the game
  int at_{0};           // the step of the game that is drawn
  Cast now_{};

  int made_look_{-1};  // what follows is made of
  uint8_t blocks_[Game::kPieces + 1][kCell][kCell * 3];
  uint8_t small_[Game::kPieces][kSmallCell][kSmallCell * 3];
  uint8_t inside_[2][kWellWide * 3];  // a row of an empty well, in a row of cells out of two

  // The scenery of this game, and that of the next one, painted a row a step before it is shown.
  std::vector<uint8_t> scenery_, coming_;
  int shown_scenery_{-1}, coming_scenery_{-1}, painted_{0};
};

// Adds the "blocks" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_blocks(zilloscope::Registry &registry);

}  // namespace megazillo
