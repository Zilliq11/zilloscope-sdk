#pragma once
// The rules of the blocks effect (blocks.h), without any drawing: two players who play falling blocks by themselves,
// each in a well of 10 x 15 cells. A full line goes; two lines or more at once send grey lines to the other well, which
// rise from its foot. Who has no room left has lost.
#include <cstdint>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {

// A game, played step by step from its draw alone, in integers. It lasts kSlot steps whatever happens in it, and always
// ends before: from kHurry on the pieces fall faster and grey lines come to both, more and more often; from kForce on
// the taller pile gets some without end. The games that are shown are chosen among all the draws (blocks_draws.h).
class BlocksGame {
 public:
  static constexpr int kColumns = 10, kRows = 15;  // cells
  static constexpr int kPieces = 7;
  static constexpr uint8_t kGrey = kPieces + 1;  // in a cell: a piece + 1, or this
  static constexpr int kSides = 2;
  static constexpr int kSlot = 1320;   // 43.6 s
  static constexpr int kStart = 62;    // the players look at their wells until then
  static constexpr int kHurry = 760, kForce = 1090;
  static constexpr int kFlash = 9;     // full lines shine for as long before they go
  static constexpr int kFour = 40;     // four lines at once are told for as long
  static constexpr int kFlight = 17;   // grey lines are on their way for as long
  static constexpr int kMostRise = 4;  // grey lines that rise at once

  // A piece turned one way. Row by row, a bit per column, the first one on the left; and in each column, its first and
  // its last cell.
  struct Shape {
    int w, h;
    uint16_t rows[4];
    int8_t top[4], foot[4];
    bool has(int x, int y) const { return rows[y] >> x & 1; }
  };
  static const Shape &shape(int piece, int turn);

  struct Well {
    uint8_t cells[kRows][kColumns];  // 0 for an empty one; the first row is the top one
    uint16_t rows[kRows];            // the same, a bit per column
    int height;                      // of the pile
    int piece, turn, x, y;           // the piece that falls, its top left corner: above the well before it enters
    int goal_turn, goal_x;           // where its player wants it
    int next;                        // the piece after it
    int clock;                       // steps since the piece came
    int wait;                        // steps before the piece moves
    int flash;                       // steps before the full lines go, 0 when there are none
    uint16_t full;                   // those lines, a bit per row
    int four;                        // steps left to tell the four lines
    int due;                         // grey lines that will rise when the piece has landed
    int shake;                       // steps
    int dead;                        // the step it lost at, 0 while it plays
    int slips;                       // how far from the best place its player may put a piece, in thousandths
    uint8_t bag[kPieces];            // the pieces to come, mixed seven by seven
    int left;                        // in the bag
    zilloscope::Rng rng{0};
  };
  // Lines that go, or grey lines that arrive in the well of this side.
  enum class Kind : uint8_t { LINES, HIT };
  struct Event {
    Kind kind;
    int at, side, lines;
    int row;  // the first of the lines that go
  };
  // Grey lines on their way to the other side.
  struct Shot {
    int at, from, lines;
    int height;  // of the pile they come from
  };

  void begin(uint32_t draw);
  void step();

  int at() const { return at_; }          // steps played
  int over() const { return over_; }      // the step it ended at, 0 before
  int winner() const { return winner_; }  // the side, once it is over
  const Well &well(int side) const { return wells_[side]; }
  // The piece of a well: whether it is on its way, whether its player has put it above its place, where it would land.
  bool falling(const Well &well) const { return !over_ && !well.flash && !well.wait && well.y > -body(well).h; }
  static bool aimed(const Well &well) { return well.turn == well.goal_turn && well.x == well.goal_x; }
  static int landing(const Well &well);
  static const Shape &body(const Well &well) { return shape(well.piece, well.turn); }
  // What happened in the last kRecent steps at least, the latest last.
  static constexpr int kRecent = 40;
  int event_count() const { return event_count_; }
  const Event &event(int i) const { return events_[i]; }
  int shot_count() const { return shot_count_; }
  const Shot &shot(int i) const { return shots_[i]; }
  // The grey lines that come to both wells at this step, whoever plays well.
  static bool rises_at(int step);

 private:
  static constexpr int kEvents = 16, kShots = 4;

  static bool fits_(const Well &well, const Shape &shape, int x, int y);
  int draw_(Well &well);
  void bring_(Well &well);
  void think_(Well &well);
  int play_(Well &well);
  int land_(Well &well);
  void clear_(Well &well);
  void rise_(Well &well);
  void measure_(Well &well);
  void tell_(Kind kind, int side, int lines, int row);

  int at_{0}, over_{0}, winner_{0}, event_count_{0}, shot_count_{0};
  Well wells_[kSides];
  Event events_[kEvents];
  Shot shots_[kShots];
};

}  // namespace megazillo
