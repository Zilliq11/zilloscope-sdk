#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "blocks_game.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

using namespace zilloscope;

namespace {

using Shape = BlocksGame::Shape;

constexpr int kMove = 2;           // a piece goes a column aside, or turns, in as many steps
constexpr int kFall = 2;           // rows a step
constexpr int kFastFall = 3;       // from kHurry on
constexpr int kPause = 3;          // steps between a piece and the next
constexpr int kLongest = 90, kShortest = 22;  // steps between the grey lines that come to both, from kHurry on
constexpr int kSent[5] = {0, 0, 1, 1, 2};     // grey lines, for the lines that go at once
constexpr uint16_t kFullRow = (1u << BlocksGame::kColumns) - 1;

// ---- the seven pieces, in each of their turns, worked out from their pictures when this is built ----

constexpr Shape measured(Shape shape) {
  for (int x = 0; x < shape.w; x++) {
    shape.top[x] = -1;
    for (int y = 0; y < shape.h; y++)
      if (shape.rows[y] >> x & 1) {
        if (shape.top[x] < 0)
          shape.top[x] = int8_t(y);
        shape.foot[x] = int8_t(y);
      }
  }
  return shape;
}
constexpr Shape pictured(const char *upper, const char *lower) {
  Shape shape{0, lower ? 2 : 1, {}, {}, {}};
  for (; upper[shape.w]; shape.w++) {
    shape.rows[0] = uint16_t(shape.rows[0] | (upper[shape.w] == '#') << shape.w);
    if (lower)
      shape.rows[1] = uint16_t(shape.rows[1] | (lower[shape.w] == '#') << shape.w);
  }
  return measured(shape);
}
constexpr Shape turned(const Shape &from) {  // clockwise
  Shape shape{from.h, from.w, {}, {}, {}};
  for (int y = 0; y < shape.h; y++)
    for (int x = 0; x < shape.w; x++)
      shape.rows[y] = uint16_t(shape.rows[y] | (from.rows[from.h - 1 - x] >> y & 1) << x);
  return measured(shape);
}

struct Piece {
  int turns;  // that differ
  Shape shapes[4];
};
constexpr Piece piece(int turns, const char *upper, const char *lower = nullptr) {
  Piece piece{turns, {pictured(upper, lower)}};
  for (int turn = 1; turn < 4; turn++)
    piece.shapes[turn] = turned(piece.shapes[turn - 1]);
  return piece;
}
constexpr Piece kPiece[BlocksGame::kPieces] = {
    piece(2, "####"),
    piece(1, "##", "##"),
    piece(4, ".#.", "###"),
    piece(2, ".##", "##."),
    piece(2, "##.", ".##"),
    piece(4, "#..", "###"),
    piece(4, "..#", "###"),
};

}  // namespace

const Shape &BlocksGame::shape(int piece, int turn) { return kPiece[piece].shapes[turn]; }

void BlocksGame::begin(uint32_t draw) {
  at_ = over_ = winner_ = event_count_ = shot_count_ = 0;
  Rng rng = rng_of(draw, 5);
  for (int side = 0; side < kSides; side++) {
    Well &well = wells_[side];
    well = Well{};
    well.rng = rng_of(draw, 7, uint32_t(side));
    well.slips = 200 + fx::below(rng, 100) * 1000 / 70;
    well.next = draw_(well);
    bring_(well);
    well.wait = kStart;
  }
}

// ======================= a well =======================

// Whether a piece has room there; nothing is in its way above the well.
bool BlocksGame::fits_(const Well &well, const Shape &shape, int x, int y) {
  if (x < 0 || x + shape.w > kColumns || y + shape.h > kRows)
    return false;
  for (int j = std::max(0, -y); j < shape.h; j++)
    if (well.rows[y + j] & shape.rows[j] << x)
      return false;
  return true;
}

int BlocksGame::landing(const Well &well) {
  const Shape &shape = body(well);
  int y = well.y;
  while (fits_(well, shape, well.x, y + 1))
    y++;
  return y;
}

// The next piece of the bag: all seven come before one of them comes back.
int BlocksGame::draw_(Well &well) {
  if (!well.left) {
    well.left = kPieces;
    for (int i = 0; i < kPieces; i++)
      well.bag[i] = uint8_t(i);
    for (int i = kPieces - 1; i > 0; i--)
      std::swap(well.bag[i], well.bag[fx::below(well.rng, i + 1)]);
  }
  return well.bag[--well.left];
}

void BlocksGame::bring_(Well &well) {
  well.piece = well.next;
  well.next = draw_(well);
  well.turn = 0;
  well.x = (kColumns - body(well).w) / 2;
  well.y = -body(well).h;
  well.clock = 0;
  think_(well);
}

// Tries every place of the piece, and takes the best one, or nearly: a low pile, no hole, an even top. As long as the
// pile is low, the last column is kept free for four lines at once. Worked out from the top of each column and from the
// rows as bits: a place changes little of what is known of the pile.
void BlocksGame::think_(Well &well) {
  int tops[kColumns], holes = 0, sum = 0, highest_floor = kRows;
  for (int x = 0; x < kColumns; x++) {
    int y = 0;
    while (y < kRows && !(well.rows[y] >> x & 1))
      y++;
    tops[x] = y;
    sum += kRows - y;
    highest_floor = std::min(highest_floor, y);
    for (; y < kRows; y++)
      holes += !(well.rows[y] >> x & 1);
  }
  const bool low = highest_floor > kRows * 42 / 100;
  constexpr int kLowWorth[5] = {0, -2600, -1400, 600, 12000};  // of the lines that go, as long as the pile is low
  constexpr int kNoRoom = -1000000;
  int best = INT32_MIN;
  for (int turn = 0; turn < kPiece[well.piece].turns; turn++) {
    const Shape &shape = kPiece[well.piece].shapes[turn];
    for (int x = 0; x + shape.w <= kColumns; x++) {
      int y = kRows;
      for (int i = 0; i < shape.w; i++)
        y = std::min(y, tops[x + i] - 1 - shape.foot[i]);
      int worth;
      if (y < 0) {
        worth = kNoRoom + y;
      } else {
        int full = 0, more = 0, covered = 0, after[kColumns];
        for (int j = 0; j < shape.h; j++)
          full += (well.rows[y + j] | shape.rows[j] << x) == kFullRow;
        std::copy(tops, tops + kColumns, after);
        for (int i = 0; i < shape.w; i++) {
          after[x + i] = y + shape.top[i];
          more += tops[x + i] - after[x + i];
          covered += tops[x + i] - 1 - (y + shape.foot[i]);
        }
        int uneven = 0;
        for (int i = 1; i < kColumns - 1; i++)  // not the last one
          uneven += std::abs(after[i] - after[i - 1]);
        worth = -510 * (sum + more - full * kColumns) - 1120 * (holes + covered) - 190 * uneven +
                (low ? kLowWorth[full] : 760 * full * full);
        if (low && x + shape.w == kColumns && full < 4)
          worth -= 3000;
        worth += fx::below(well.rng, 1000) * well.slips / 1000;
      }
      if (worth > best) {
        best = worth;
        well.goal_turn = turn;
        well.goal_x = x;
      }
    }
  }
}

// A step of a well; gives how many lines are full when its piece lands.
int BlocksGame::play_(Well &well) {
  if (well.flash) {
    if (--well.flash == 0) {
      clear_(well);
      rise_(well);
      if (!well.dead)
        bring_(well);
    }
    return 0;
  }
  if (well.wait) {
    well.wait--;
    return 0;
  }
  well.clock++;
  if (well.y == -body(well).h) {  // it enters
    if (!fits_(well, body(well), well.x, well.y + 1)) {
      well.dead = at_;
      return 0;
    }
    well.y++;
  }
  if (!aimed(well)) {
    if (well.clock % kMove)
      return 0;
    const bool turns = well.turn != well.goal_turn;
    const int turn = turns ? (well.turn + 1) % kPiece[well.piece].turns : well.turn;
    const Shape &shape = kPiece[well.piece].shapes[turn];
    const int x = turns ? std::min(well.x, kColumns - shape.w) : well.x + (well.goal_x > well.x ? 1 : -1);
    if (fits_(well, shape, x, well.y)) {
      well.turn = turn;
      well.x = x;
    } else {  // something is in the way: it falls from here
      well.goal_turn = well.turn;
      well.goal_x = well.x;
    }
    return 0;
  }
  for (int i = at_ > kHurry ? kFastFall : kFall; i > 0; i--) {
    if (!fits_(well, body(well), well.x, well.y + 1))
      return land_(well);
    well.y++;
  }
  return 0;
}

int BlocksGame::land_(Well &well) {
  const Shape &shape = body(well);
  int lines = 0;
  well.full = 0;
  for (int j = std::max(0, -well.y); j < shape.h; j++) {
    const int y = well.y + j;
    for (int i = 0; i < shape.w; i++)
      if (shape.has(i, j))
        well.cells[y][well.x + i] = uint8_t(well.piece + 1);
    well.rows[y] = uint16_t(well.rows[y] | shape.rows[j] << well.x);
    if (well.rows[y] == kFullRow) {
      well.full = uint16_t(well.full | 1u << y);
      lines++;
    }
  }
  measure_(well);
  if (well.y < 0) {  // no room for the whole of it
    well.dead = at_;
    return 0;
  }
  if (lines) {
    well.flash = kFlash;
    if (lines == 4)
      well.four = kFour;
    return lines;
  }
  rise_(well);
  if (!well.dead) {
    bring_(well);
    well.wait = kPause;
  }
  return 0;
}

// The full lines go, what was above them comes down.
void BlocksGame::clear_(Well &well) {
  int to = kRows - 1;
  for (int from = kRows - 1; from >= 0; from--) {
    if (well.full >> from & 1)
      continue;
    if (to != from) {
      std::memcpy(well.cells[to], well.cells[from], kColumns);
      well.rows[to] = well.rows[from];
    }
    to--;
  }
  for (; to >= 0; to--) {
    std::memset(well.cells[to], 0, kColumns);
    well.rows[to] = 0;
  }
  well.full = 0;
  measure_(well);
}

// Grey lines that were due come from below, all with the same hole; a pile that goes over the top has lost.
void BlocksGame::rise_(Well &well) {
  const int lines = std::min(kMostRise, well.due);
  if (!lines)
    return;
  well.due -= lines;
  if (well.height > kRows - lines)
    well.dead = at_;
  const int hole = fx::below(well.rng, kColumns);
  std::memmove(well.cells[0], well.cells[lines], size_t(kRows - lines) * kColumns);
  std::memmove(well.rows, well.rows + lines, size_t(kRows - lines) * sizeof(well.rows[0]));
  for (int y = kRows - lines; y < kRows; y++) {
    std::memset(well.cells[y], kGrey, kColumns);
    well.cells[y][hole] = 0;
    well.rows[y] = uint16_t(kFullRow & ~(1u << hole));
  }
  well.shake = 8;
  measure_(well);
}

void BlocksGame::measure_(Well &well) {
  int y = 0;
  while (y < kRows && !well.rows[y])
    y++;
  well.height = kRows - y;
}

// ======================= the game =======================

bool BlocksGame::rises_at(int step) {
  const int late = step - kHurry;
  return late > 0 && late % std::max(kShortest, kLongest - late / 8) == 0;
}

void BlocksGame::tell_(Kind kind, int side, int lines, int row) {
  int kept = 0;
  for (int i = 0; i < event_count_; i++)
    if (at_ - events_[i].at < kRecent)
      events_[kept++] = events_[i];
  event_count_ = std::min(kept, kEvents - 1);
  events_[event_count_++] = {kind, at_, side, lines, row};
}

void BlocksGame::step() {
  for (Well &well : wells_) {
    well.shake = std::max(0, well.shake - 1);
    well.four = std::max(0, well.four - 1);
  }
  if (over_) {  // the winner's last lines go
    Well &well = wells_[winner_];
    if (well.flash && --well.flash == 0)
      clear_(well);
    at_++;
    return;
  }
  const int first = at_ & 1;  // each in turn: nobody is always the first
  if (rises_at(at_))
    for (Well &well : wells_)
      well.due++;
  if (at_ > kForce)
    wells_[wells_[first ^ 1].height > wells_[first].height ? first ^ 1 : first].due += kMostRise;
  int flying = 0;
  for (int i = 0; i < shot_count_; i++) {
    const Shot shot = shots_[i];
    if (at_ - shot.at < kFlight) {
      shots_[flying++] = shot;
      continue;
    }
    Well &well = wells_[shot.from ^ 1];
    well.due += shot.lines;
    well.shake = 5;
    tell_(Kind::HIT, shot.from ^ 1, shot.lines, 0);
  }
  shot_count_ = flying;
  for (int i = 0; i < kSides && !over_; i++) {
    const int side = first ^ i;
    Well &well = wells_[side];
    const int lines = play_(well);
    if (well.dead) {
      over_ = at_;
      winner_ = side ^ 1;
    }
    if (!lines)
      continue;
    int row = 0;
    while (!(well.full >> row & 1))
      row++;
    tell_(Kind::LINES, side, lines, row);
    const int kept = std::min(kSent[lines], well.due);  // they first make up for those that were to come
    well.due -= kept;
    if (kSent[lines] > kept && shot_count_ < kShots)
      shots_[shot_count_++] = {at_, side, kSent[lines] - kept, well.height};
  }
  at_++;
}

}  // namespace megazillo
