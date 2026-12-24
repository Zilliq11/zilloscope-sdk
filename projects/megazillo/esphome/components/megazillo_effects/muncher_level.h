#pragma once
// The rules of the muncher effect (muncher.h), without any drawing: a maze of 15 x 5 cells, a hero who eats every crumb
// of it, four pursuers, and the mind of each of them. Four large crumbs turn the hunt round for a while.
#include <cstdint>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {

// A maze without a dead end, the same on both sides. In the middle, the pen of the pursuers: three cells that no way
// leads to. A tunnel goes from one side of the display to the other.
class MuncherMaze {
 public:
  static constexpr int kColumns = 15, kRows = 5, kCells = kColumns * kRows;  // counted row after row
  static constexpr int kMiddle = kColumns / 2, kPenRow = 2;
  static constexpr int kPen = kPenRow * kColumns + kMiddle, kDoor = kPen - kColumns;  // its middle, the cell above
  enum Way : int { RIGHT, DOWN, LEFT, UP, kWays };
  static constexpr int kWayX[kWays] = {1, 0, -1, 0}, kWayY[kWays] = {0, 1, 0, -1};

  void make(zilloscope::Rng &rng);
  bool open(int cell, int way) const { return open_[cell] >> way & 1; }
  int ways(int cell) const;  // how many lead out of it
  int tunnel() const { return tunnel_; }  // its row
  // The cell next to this one, through the tunnel on the sides; only where a way is open.
  static int next(int cell, int way);
  static constexpr int back(int way) { return way ^ 2; }
  static constexpr bool pen(int cell) { return cell >= kPen - 1 && cell <= kPen + 1; }

 private:
  static bool half_(int x, int y);
  void join_(int x, int y, int way);
  void cut_(int x, int y, int way);

  uint8_t open_[kCells];  // a bit per way
  int tunnel_{0};
};

// A level, played step by step from its draw alone, in whole numbers. It lasts kSlot steps whatever happens in it: the
// levels that are shown, chosen among all the draws (muncher_draws.h), are won, or now and then lost, some time before
// the end, and its last kInterlude steps show something else.
class MuncherLevel {
 public:
  using Maze = MuncherMaze;
  static constexpr int kSlot = 1680;       // 55.4 s
  static constexpr int kInterlude = 196;   // the last steps
  static constexpr int kReady = 70, kAgain = 34;  // before anybody moves: at first, after a life lost
  static constexpr int kDies = 46;         // a life takes as long to go
  static constexpr int kAfraid = 160;      // the pursuers, after a large crumb
  static constexpr int kHolds = 10;        // everybody, when one of them is caught
  static constexpr int kSettles = 16;      // in the pen: to come in and be at its place, the same to go out
  static constexpr int kLives = 3, kPursuers = 4;
  // Paces, in parts of a cell a step. All of them divide a cell.
  static constexpr int kParts = 56;
  static constexpr int kEats = 8, kHunts = 7, kFlees = 4, kReturns = 14;

  enum class Mood : uint8_t { WAITS, HUNTS, FLEES, RETURNS };  // in the pen, after the hero, afraid, caught
  struct Actor {
    int cell, way;
    int walked;  // parts of the way to the next cell
    bool left;   // the side it looks to
  };
  struct Pursuer : Actor {
    Mood mood;
    int wait, waited;  // in the pen: the steps before it is out, those since it came
  };
  struct Spot {  // in parts of a cell, from the middle of the first one; past the sides in the tunnel
    int x, y;
  };
  enum class Kind : uint8_t { LARGE, CAUGHT };  // a large crumb eaten, a pursuer caught
  struct Event {
    Kind kind;
    int at;
    Spot spot;
    int points;
  };

  void begin(uint32_t draw);
  void step();
  static Maze maze_of(uint32_t draw);  // that of the level

  int at() const { return at_; }          // steps played
  int won() const { return won_; }        // the step when the last crumb was eaten, 0 before
  int beaten() const { return beaten_; }  // the step when the last life was lost, 0 before
  int over() const { return won_ ? won_ : beaten_; }  // the step when it was won or lost, 0 before
  int dying() const { return dying_; }    // the step when a pursuer took the hero, 0 when he runs
  bool ready() const { return wait_ == 0; }
  int lives() const { return lives_; }
  int score() const { return score_; }
  int afraid() const { return afraid_; }    // steps left to the hero to hunt his pursuers
  int crumbs() const { return crumbs_; }    // left
  int all_crumbs() const { return all_; }
  // The crumb in the middle of a cell: 0, 1, or 2 for a large one; and the one between a cell and the next, to the
  // right or down.
  int crumb(int cell) const { return crumb_[cell]; }
  bool crumb_after(int cell, int way) const { return after_[cell] >> way & 1; }
  const Maze &maze() const { return maze_; }
  const Actor &hero() const { return hero_; }
  const Pursuer &pursuer(int i) const { return pursuers_[i]; }
  static Spot spot(const Actor &actor);
  Spot pursuer_spot(int i) const;
  // What happened in the last kRecent steps, the latest last.
  static constexpr int kRecent = 40;
  int event_count() const { return event_count_; }
  const Event &event(int i) const { return events_[i]; }

 private:
  static constexpr int kRest = 50;       // in the pen, for one who was caught
  static constexpr int kTouch = 34;      // parts: nearer than that, one takes the other
  static constexpr int kMostEvents = 8;
  static constexpr uint16_t kFar = 9999;  // parts, from what cannot come

  struct Source {
    int cell, parts;  // parts: less than a cell
  };
  void spread_(Source *sources, int count, uint16_t *far) const;
  void place_(int wait);
  int think_();
  int run_away_(const uint16_t *danger);
  void turn_(int index);
  void go_home_(Pursuer &pursuer);
  void move_hero_();
  void move_pursuer_(int index);
  void meet_();
  void eat_(uint8_t &crumbs, int bits);
  void tell_(Kind kind, Spot spot, int points);

  zilloscope::Rng rng_;
  Maze maze_;
  uint8_t crumb_[Maze::kCells], after_[Maze::kCells];
  uint16_t home_[Maze::kCells];  // parts from each cell to the door of the pen
  int crumbs_{0}, all_{0}, score_{0}, lives_{0};
  int at_{0}, won_{0}, beaten_{0}, dying_{0}, wait_{0}, hold_{0}, afraid_{0}, chain_{0};
  Actor hero_{};
  Pursuer pursuers_[kPursuers]{};
  Event events_[kMostEvents];
  int event_count_{0};
};

}  // namespace megazillo
