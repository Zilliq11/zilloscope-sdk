#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "tour.h"

namespace megazillo {

// A level of the platform game: the hero's whole run, planned when the level starts, from the seed and the level's
// number alone. The planner walks the level from left to right: it moves the hero (he runs, jumps, falls, waits) and
// puts what he meets exactly where and when he meets it. A frame then only reads the plan at its time: no collision,
// no state, a mirror that joins late draws the same frame.
// Lengths in pixels, x along the level, y above the ground (the feet of a thing); times in seconds of the level.
class PlumberLevel {
 public:
  static constexpr uint32_t kMs = 48000;     // a level, its card and its iris included
  static constexpr float kCard = 1.8f;       // the card before the level
  static constexpr int kTile = 16;
  static constexpr float kGravity = 560;
  static constexpr float kNever = 1e9f;

  enum class World : uint8_t { DAY, CAVE, FOREST, CASTLE };
  enum class Move : uint8_t { STAND, RUN, UP, DOWN, RIDE, WIN };
  struct Segment {
    Move move;
    float t0, t1, x0, x1, y0, y1;
  };
  struct Place {
    Move move;
    float x, y;
  };
  struct Pit {
    float x0, x1;
  };
  struct Block {
    float x, y;  // its middle, its bottom
    bool question, gift, breaks;
    float hit;   // when the hero hits it
  };
  struct Coin {
    float x, y, t;  // t: when it is taken
  };
  struct Pipe {
    float x, h;
    bool plant;
    float t;  // when the hero lands on it: the plant is back inside before
  };
  enum class Kind : uint8_t { WALKER, TURTLE, BULLET };
  enum class End : uint8_t { SQUASHED, FLIPPED, SHELL };
  struct Foe {
    Kind kind;
    End end;
    float x, y, t, speed;           // where and when he meets the hero, walking to the left until then
    float kick, shell_speed, stop;  // End::SHELL: the shell kicked, then stopped by a pipe
  };
  struct Item {
    bool star;  // else a mushroom
    float x, y, hit, born, taken, speed;
  };
  struct Stone {
    float x, y;
    int tiles;
  };
  struct Bar {
    float x, y, t;
    int turn;  // 1 or -1
  };
  struct Raft {
    float x, t, speed, ride;
  };
  struct Spot {  // embers, debris
    float x, y, t;
  };
  struct Goal {
    bool on;
    float x, y, t;
  };
  struct Bridge {
    bool on;
    float x0, cut, axe;
    int tiles;
  };
  struct Boss {
    bool on;
    float x, t;
  };

  void plan(uint32_t seed, uint32_t index, int stay = kTour);  // stay: the world to stay in, if any
  Place at(float t) const;
  bool tall(float t) const { return t >= tall_at; }
  int hero_height(bool grown) const;  // when he hits a block

  uint32_t index{0};
  uint32_t seed{0};  // of the scenery
  World world{World::DAY};
  std::vector<Segment> segments;
  std::vector<Pit> pits;
  std::vector<Block> blocks;
  std::vector<Coin> coins;
  std::vector<Pipe> pipes;
  std::vector<Foe> foes;
  std::vector<Item> items;
  std::vector<Stone> stones;
  std::vector<Bar> bars;
  std::vector<Raft> rafts;
  std::vector<Spot> embers;
  std::vector<Spot> debris;
  std::vector<float> events;  // the times the coins' counter goes up
  Goal goal{};
  Bridge bridge{};
  Boss boss{};
  float tall_at{kNever};
  float star_from{kNever}, star_to{kNever};
  float done{0};   // the level is won
  float end_x{0};  // where the camera stops

 private:
  // The hero's moves.
  void add_(Move move, float seconds, float dx, float y1);
  float fall_(float height) const;  // the seconds of a fall
  void run_(float dx);
  void run_to_(float x) { run_(x - x_); }
  void wait_(float seconds) { add_(Move::STAND, seconds, 0, y_); }
  void up_(float apex);
  void down_(float to);
  void jump_(float apex, float to);
  void jump_to_(float x, float apex, float to);
  void free_(float tiles = 0.5f);  // past the ground the foes walk on
  void coin_(float x, float y, float t);
  void foe_(Kind kind, End end, float x, float y = 0);
  // What happens on the way.
  void stomps_(int n);
  void bullet_();
  void row_();
  void roof_();
  void gift_(bool star);
  void pit_();
  void raft_();
  void pipe_over_(float x, float h);  // a pipe at x, that he jumps on and leaves
  void pipes_(int n);
  void shell_();
  void stairs_(int steps);
  void bar_();
  void gate_();
  void castle_end_();

  zilloscope::Rng rng_;
  float x_{0}, y_{0}, t_{0};  // the hero, at the end of the plan so far
  float speed_{0};
  float clear_x_{0};
};

// A platform game that plays by itself, in the manner of the 16-bit consoles: a hero runs through levels drawn from
// the seed, a new one every 48 s, in four worlds in turn (day, cave, forest, castle). A mushroom makes him grow, a
// star lets him run through everything; a gate ends a level, a boss on a bridge the castle.
// Options: world (tour, the four in turn, the default, or the one to stay in); hud (the coins and the time, on by
// default); speed.
class PlumberEffect : public zilloscope::Effect {
 public:
  explicit PlumberEffect(const zilloscope::Params &params);
  const char *type() const override { return "plumber"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  static constexpr int kKeys = 128;

  int stay_;  // in this world, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  bool planned_{false};
  PlumberLevel level_;
  zilloscope::Rgb palettes_[4][kKeys];  // the drawings' colours, by key: as they are, then the star's three
};

// Adds the "plumber" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_plumber(zilloscope::Registry &registry);

}  // namespace megazillo
