#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "tour.h"

namespace megazillo {

class Pen;

// A round of the bombers, played step by step from the seed and its number alone: four players in a maze of walls and
// crates, who play by themselves. They break crates, pick up what these hide, trap each other and run from the flames.
// From kFall on, blocks fall in a spiral that closes on one cell, so that a round always ends, and with one winner: the
// last one standing cannot be hurt. A round lasts kSlot steps whatever happens in it. Times in steps of the round;
// places are cells, counted row after row.
class BomberRound {
 public:
  static constexpr int kSlot = 1500;  // 49 s: a mirror that joins late replays the round it joins, no more
  // The players go, the blocks begin to fall, one player is left at the latest.
  static constexpr int kStart = 60, kFall = 720, kStop = 1290;
  static constexpr int kFuse = 74, kFlame = 17;  // from a bomb laid to its blast, then how long the flames burn
  static constexpr int kColumns = 23, kRows = 7, kCells = kColumns * kRows;
  static constexpr int kPlayers = 4;
  static constexpr int kMostBombs = 4, kLongest = 7;  // the bombs of a player at once, the reach of their flames
  static constexpr int kBombs = kPlayers * kMostBombs, kSparks = 16;

  enum class Block : uint8_t { NONE, WALL, CRATE };
  enum class Item : uint8_t { NONE, FLAME, BOMB, BOOTS };
  enum Way : uint8_t { RIGHT, DOWN, LEFT, UP };
  // How the flames burn in a cell: arms that cross, along a row, along a column, the end of an arm (one per way).
  enum class Blaze : uint8_t { CROSS, ROW, COLUMN, END };

  struct Player {
    int cell, to;    // where he is, where he goes; the same at rest
    int left;        // steps before he is there, 0 at rest
    int pace;        // steps that a cell takes him
    int way;         // where he looks
    int reach;       // of his flames, in cells
    int bombs, out;  // how many he may lay, how many are laid
    int wait;        // steps before he thinks again
    int ready;       // no other bomb before then
    int brave;       // how easily he lays one
    int hearts;
    int safe;        // the flames spare him until then
    int hurt, dead;  // when he last lost a heart; when he died, 0 while he lives
    bool flat;       // under a block
  };
  struct Bomb {
    int cell, reach, owner;
    int born, until;
    bool gone;
  };
  struct Spark {  // something picked up
    int cell, at;
  };
  struct Point {
    float x, y;
  };

  void begin(uint32_t seed, uint32_t number);
  void step();

  int at() const { return at_; }  // steps played
  uint32_t number() const { return number_; }
  Block block(int cell) const { return block_[cell]; }
  Item item(int cell) const { return item_[cell]; }              // under a crate until it breaks
  int burning(int cell) const { return burns_[cell] - at_; }     // steps the flames have left there, 0 or less for none
  int blaze(int cell) const { return blaze_[cell]; }             // a Blaze, plus the way for an end
  int broken(int cell) const { return at_ - broken_[cell]; }     // steps since its crate broke
  int falling(int cell) const;                                   // steps before a block lands there, 0 or less: landed
  const Player &player(int i) const { return players_[i]; }
  int suit(int i) const { return (i + shift_) % kPlayers; }  // the colour of a player: drawn for each round
  static int stands(const Player &player) {                  // the cell under his feet
    return player.left * 2 < player.pace ? player.to : player.cell;
  }
  static Point place(const Player &player);  // in cells
  int bomb_count() const { return bomb_count_; }
  const Bomb &bomb(int i) const { return bombs_[i]; }
  int spark_count() const { return spark_count_; }
  const Spark &spark(int i) const { return sparks_[i]; }
  int over() const { return over_; }      // since when, 0 while they play
  int winner() const { return winner_; }  // -1 until then
  float shake() const { return shake_; }

 private:
  // What a player foresees: when each cell burns or is crushed, and when he can be there.
  struct Search {
    int16_t danger[kCells], when[kCells];
    uint8_t from[kCells], queue[kCells];
    int count;  // cells he can go to, in the queue, the nearest first
  };

  template<typename Burn> void spread_(int cell, int reach, bool through, const Burn &burn) const;
  void foresee_(Search &search, const Bomb *more) const;
  void explore_(Search &search, const Player &player) const;
  static int refuge_(const Search &search);
  int crates_around_(int cell) const;
  int alive_() const;
  int think_(int index);
  void walk_(int index);
  void blast_(Bomb &bomb);
  void land_(int cell);
  void lose_heart_(Player &player, bool crushed);
  void sweep_bombs_();

  zilloscope::Rng rng_;
  uint32_t number_{0};
  int at_{0}, over_{0}, winner_{-1}, shift_{0};
  float shake_{0};
  Block block_[kCells];
  Item item_[kCells];
  uint8_t blaze_[kCells];
  int16_t burns_[kCells], broken_[kCells];
  Player players_[kPlayers];
  Bomb bombs_[kBombs];
  Spark sparks_[kSparks];
  int bomb_count_{0}, spark_count_{0};
  uint8_t laid_[kCells];       // the bombs in each cell
  Search search_, with_bomb_;  // as things are, and with the bomb he thinks of
};

// Four players in a maze who play by themselves, a round every 49 s; blocks fall in the end, one of them wins. The
// drawings are in bombers_art.h.
// Options: style classic (the default) or dark (the same rounds in a dark maze, lit by the players' lamps, the fuses and
// the flames); arena (tour, the four in turn, the default, or the one to stay in: garden, ice, factory, beach); speed.
class BombersEffect : public zilloscope::Effect {
 public:
  explicit BombersEffect(const zilloscope::Params &params);
  const char *type() const override { return "bombers"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  static constexpr int kCell = 8;  // pixels
  static constexpr int kTileBytes = kCell * kCell * 3, kTiles = 16;
  // The light of the style dark: a node every two pixels, and one more past the edges.
  static constexpr int kNodeColumns = 97, kNodeRows = 33;
  static constexpr int kGlowRadius = 11, kGlowWidth = 2 * kGlowRadius + 1;  // of a flame's light, in nodes

  void begin_(uint32_t number);
  void paint_tiles_();
  void draw_maze_(Pen &pen) const;
  void draw_bombs_(Pen &pen) const;
  void draw_flames_(Pen &pen) const;
  void draw_player_(Pen &pen, int index) const;
  void draw_players_(Pen &pen) const;
  void draw_blocks_(Pen &pen) const;
  void draw_winner_(Pen &pen) const;
  void draw_ready_(Pen &pen) const;
  void draw_curtain_(Pen &pen) const;
  void shake_rows_(Pen &pen) const;
  void lamp_(float cx, float cy, float r, zilloscope::Rgb c, int k);
  void light_up_();
  void shine_(Pen &pen) const;

  bool dark_;
  int stay_;                   // in this arena, or kTour
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  bool begun_{false};
  int arena_{0};
  BomberRound round_;
  uint8_t floor_[BomberRound::kCells];          // which floor each cell has
  alignas(4) uint8_t tiles_[kTiles][kTileBytes];  // of the arena, in its colours
  // Dark: the light of each node, red, green and blue, 256 for the plain colours; that of the flames, before its colour;
  // and the light of one flame.
  std::vector<uint16_t> light_, fire_;
  std::vector<uint8_t> glow_;
};

// Adds the "bombers" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_bombers(zilloscope::Registry &registry);

}  // namespace megazillo
