#pragma once
// The rules of the gold runner (gold_runner.h) and the mind that plays him; no drawing here. The levels, and the games
// chosen among those he wins, are in gold_runner_levels.h.
#include <cstdint>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {

// A game, played step by step from its level and its seed alone. The runner takes all the gold, then a ladder leads out
// through the top of the level. The guards run after him; he digs holes in the bricks, where they fall. A brick grows
// back in time: a guard still in the hole is lost, and comes back at the top. Times in steps of the game; a place is a
// cell of the level, counted row after row with a border around them.
class GoldRunnerGame {
 public:
  static constexpr int kColumns = 24, kRows = 8;
  // The steps that a cell takes: the runner, a guard, in a fall, a guard who falls.
  static constexpr int kRun = 5, kWalk = 8, kFall = 3, kTumble = 4;
  // To dig a hole, until its brick is back, how long a guard stays in it, how long he is gone when it shuts on him.
  static constexpr int kDig = 9, kOpen = 150, kHeld = 62, kAway = 45;
  static constexpr int kParts = 120;  // of a cell: every pace above divides it, so that all is in whole numbers
  static constexpr int kMostGuards = 4, kMostGold = 16, kMostHoles = 16, kMostEvents = 24;
  static constexpr int kRecent = 26;     // how long an event is kept
  static constexpr int kCloseCell = 16;  // pixels of a cell in the close view

  enum class Way : uint8_t { NONE, LEFT, RIGHT, UP, DOWN, DIG_LEFT, DIG_RIGHT, FALL };
  struct Actor {
    int x, y;          // the cell he is in, or leaves
    int to_x, to_y;    // the cell he goes to, the same at rest
    int walked, pace;  // the steps since he left, those that the way takes: 0 at rest
    int face;          // 1 to the right, -1 to the left
    int strides;       // the cells walked so far
    int held;          // a guard in a hole: the steps before he climbs out
    int away;          // a guard lost in a brick: the steps before he comes back
    Way way;
  };
  struct Spot {  // in kParts of a cell
    int x, y;
  };
  struct Gold {
    int x, y;
    int whim;  // how much farther it seems to him than it is: he does not always take the nearest one
    bool taken;
  };
  struct Hole {
    int x, y;
    int shuts;  // the step when its brick is back
  };
  enum class Kind : uint8_t { GOLD, CAUGHT, LOST, BACK };  // gold taken; a guard in a hole, in a brick, back
  struct Event {
    Kind kind;
    int x, y;
    int count;  // of the gold taken so far
    int at;
  };

  void begin(int level, uint32_t seed);
  void step();

  int level() const { return level_; }
  int at() const { return at_; }          // steps played
  int done() const { return done_; }      // when he left the level, 0 until then
  int dead() const { return dead_; }      // when he was caught, 0 as long as he runs: a game that is not to be shown
  int opened() const { return opened_; }  // when the way out opened, 0 until then
  int exit_column() const { return exit_x_; }
  int taken() const { return taken_; }            // gold
  int gold_count() const { return gold_count_; }  // all of it, taken or not
  const Gold &gold(int i) const { return gold_[i]; }
  int caught() const { return caught_; }  // guards fallen in a hole
  int lost() const { return lost_; }      // guards shut in a brick
  int waited() const { return waited_; }  // for how long the runner has not moved
  const Actor &runner() const { return runner_; }
  int digging() const { return dig_; }  // steps before the hole is there, 0 when he does not dig
  int dig_column() const { return dig_x_; }
  int guard_count() const { return guard_count_; }
  const Actor &guard(int i) const { return guards_[i]; }
  int hole_count() const { return hole_count_; }
  const Hole &hole(int i) const { return holes_[i]; }  // the oldest first
  int event_count() const { return event_count_; }
  const Event &event(int i) const { return events_[i]; }         // the oldest first
  char tile(int x, int y) const { return tile_[place_(x, y)]; }  // a letter of the levels, kDug for a hole
  static bool solid(char tile) { return tile == '#' || tile == '='; }
  static Spot spot(const Actor &actor);
  // The top left corner of what the close view shows, in pixels: it goes after the runner.
  float eye_x() const { return eye_x_; }
  float eye_y() const { return eye_y_; }
  int visited() const { return visited_; }  // the cells that the searches of the last step went through: what it cost

  static constexpr char kDug = 'o';

 private:
  // A border of stone around the cells: one column, shared by the end of a row and the start of the next one.
  static constexpr int kStride = kColumns + 1, kPlaces = kStride * (kRows + 2) + 1;
  static constexpr int16_t kNever = 30000;
  static constexpr int place_(int x, int y) { return (y + 1) * kStride + x + 1; }
  // The bits of ways_: what can be done from a cell, a bit for each Way from LEFT to DIG_RIGHT, in their order; then
  // whether one falls through the hole dug on each side, whether something holds him there, whether the cell is a hole,
  // whether the runner wants to go there.
  enum : uint16_t { kLeft = 1, kRight = 2, kUp = 4, kDown = 8, kDigLeft = 16, kDigRight = 32, kDropLeft = 64,
                    kDropRight = 128, kHolds = 256, kHole = 512, kGoal = 1024 };

  // How long it takes to go somewhere, from the nearest place on. The places to come wait in a ring of queues, one per
  // step of time: no move is as long as the ring, so that a queue never holds two times.
  class Search {
   public:
    void clear();
    void add(int place, int when, Way first);  // when it is sooner than what is known
    int next();                                // the nearest place not seen yet, -1 when there is none
    int when(int place) const { return when_[place]; }
    Way first(int place) const { return first_[place]; }  // the first move that leads there

   private:
    static constexpr int kRing = 32;
    static constexpr uint8_t kNone = 255;
    static_assert(kPlaces <= kNone, "a place in a byte");
    void take_(int place);  // out of its queue
    int16_t when_[kPlaces];
    Way first_[kPlaces];
    uint8_t before_[kPlaces], after_[kPlaces];  // in its queue
    uint8_t head_[kRing], tail_[kRing];
    int now_, waiting_;
  };

  uint16_t look_(int place) const;
  void refresh_(int x, int y);
  bool can_(int place, Way way) const { return ways_[place] >> (int(way) - 1) & 1; }
  template<typename Last>
  void spread_(Search &search, int pace, bool digs, const Search *guards, const Last &last);
  void foresee_();
  Way head_off_() const;
  int seek_(const Search *guards);
  Way flee_() const;
  Way think_();
  Way chase_(const Actor &guard);
  bool taken_by_other_(int x, int y, int self) const;
  static void go_(Actor &actor, Way way, int pace);
  static bool arrive_(Actor &actor);
  void shut_holes_();
  void take_gold_();
  void move_runner_();
  void move_guard_(int index);
  void come_back_(int index);
  float aim_x_(Spot spot) const;
  float aim_y_(Spot spot) const;
  void tell_(Kind kind, int x, int y);

  zilloscope::Rng rng_;
  int level_{0}, at_{0}, done_{0}, dead_{0}, opened_{0}, exit_x_{0}, exit_y_{0};
  char tile_[kPlaces];
  uint16_t ways_[kPlaces];  // what can be done from each cell, worked out again around what changes
  Gold gold_[kMostGold];
  int gold_count_{0}, taken_{0};
  Actor runner_{}, guards_[kMostGuards];
  int guard_count_{0}, caught_{0}, lost_{0}, waited_{0}, dig_{0}, dig_x_{0};
  Hole holes_[kMostHoles];
  int hole_count_{0};
  Event events_[kMostEvents];
  int event_count_{0};
  float eye_x_{0}, eye_y_{0};
  int visited_{0};
  Search danger_, search_;  // when the guards can be somewhere; the search of the one who thinks
};

}  // namespace megazillo
