#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "muncher_level.h"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "cycles.h"

namespace megazillo {

using namespace zilloscope;
using Maze = MuncherMaze;

namespace {

struct Neighbours {
  uint8_t of[Maze::kCells][Maze::kWays];
};
constexpr Neighbours make_neighbours() {
  Neighbours next{};
  for (int cell = 0; cell < Maze::kCells; cell++)
    for (int way = 0; way < Maze::kWays; way++) {
      const int x = (cell % Maze::kColumns + Maze::kWayX[way] + Maze::kColumns) % Maze::kColumns;
      const int y = (cell / Maze::kColumns + Maze::kWayY[way] + Maze::kRows) % Maze::kRows;  // never used past the edge
      next.of[cell][way] = uint8_t(y * Maze::kColumns + x);
    }
  return next;
}
constexpr Neighbours kNext = make_neighbours();

constexpr int parts(float cells) { return int(cells * MuncherLevel::kParts); }

}  // namespace

// ======================= the maze =======================

int MuncherMaze::next(int cell, int way) { return kNext.of[cell][way]; }

int MuncherMaze::ways(int cell) const {
  const int open = open_[cell];
  return (open & 1) + (open >> 1 & 1) + (open >> 2 & 1) + (open >> 3 & 1);
}

// The half that is drawn: the other one is its reflection, and they share the column in the middle.
bool MuncherMaze::half_(int x, int y) {
  return x >= 0 && x <= kMiddle && y >= 0 && y < kRows && !pen(y * kColumns + x);
}

void MuncherMaze::join_(int x, int y, int way) {
  const int cell = y * kColumns + x;
  open_[cell] = uint8_t(open_[cell] | 1 << way);
  open_[next(cell, way)] = uint8_t(open_[next(cell, way)] | 1 << back(way));
}

// Opens a way, on both sides.
void MuncherMaze::cut_(int x, int y, int way) {
  join_(x, y, way);
  join_(kColumns - 1 - x, y, way == RIGHT || way == LEFT ? back(way) : way);
}

void MuncherMaze::make(Rng &rng) {
  std::fill(std::begin(open_), std::end(open_), uint8_t(0));
  const auto closed = [&](int x, int y, int way) {  // a wall that can go
    return half_(x + kWayX[way], y + kWayY[way]) && !open(y * kColumns + x, way);
  };

  // Every cell is reached once: on from the last one as long as it leads somewhere new, else back
  struct Visit {
    int8_t x, y, tried;
    uint8_t ways[kWays];
  };
  constexpr int kHalf = (kMiddle + 1) * kRows - 2;
  Visit visits[kHalf];
  bool seen[kCells] = {};
  int depth = 0;
  const auto enter = [&](int x, int y) {
    Visit &visit = visits[depth++];
    visit = {int8_t(x), int8_t(y), 0, {RIGHT, DOWN, LEFT, UP}};
    for (int i = kWays - 1; i > 0; i--)
      std::swap(visit.ways[i], visit.ways[rng.below(uint32_t(i + 1))]);
    seen[y * kColumns + x] = true;
  };
  enter(0, int(rng.below(kRows)));
  while (depth) {
    Visit &visit = visits[depth - 1];
    if (visit.tried == kWays) {
      depth--;
      continue;
    }
    const int way = visit.ways[visit.tried++], x = visit.x + kWayX[way], y = visit.y + kWayY[way];
    if (half_(x, y) && !seen[y * kColumns + x]) {
      cut_(visit.x, visit.y, way);
      enter(x, y);
    }
  }

  // No dead end: every cell has two neighbours at least in its half
  for (int y = 0; y < kRows; y++)
    for (int x = 0; x <= kMiddle; x++)
      while (half_(x, y) && ways(y * kColumns + x) < 2)
        if (const int way = int(rng.below(kWays)); closed(x, y, way))
          cut_(x, y, way);
  for (int k = 0; k < 3; k++) {
    const int x = int(rng.below(kMiddle));
    const int y = int(rng.below(kRows));
    const int way = int(rng.below(2));
    if (half_(x, y) && half_(x + kWayX[way], y + kWayY[way]))
      cut_(x, y, way);
  }
  tunnel_ = rng.below(2) ? 0 : kRows - 1;
  if (rng.below(2))
    tunnel_ = kRows / 2;
  join_(0, tunnel_, LEFT);
}

// ======================= the level =======================

namespace {
Rng rng_of_level(uint32_t draw) { return fx::rng_of(draw, 0, 13); }  // the maze first, then the moves
}  // namespace

MuncherMaze MuncherLevel::maze_of(uint32_t draw) {
  Rng rng = rng_of_level(draw);
  Maze maze;
  maze.make(rng);
  return maze;
}

void MuncherLevel::begin(uint32_t draw) {
  rng_ = rng_of_level(draw);
  maze_.make(rng_);
  crumbs_ = 0;
  for (int cell = 0; cell < Maze::kCells; cell++) {
    crumb_[cell] = !Maze::pen(cell);
    after_[cell] = 0;
    for (const int way : {Maze::RIGHT, Maze::DOWN})
      if (maze_.open(cell, way) && !(way == Maze::RIGHT && cell % Maze::kColumns == Maze::kColumns - 1))
        after_[cell] = uint8_t(after_[cell] | 1 << way);  // none in the tunnel
    crumbs_ += crumb_[cell] + (after_[cell] & 1) + (after_[cell] >> 1 & 1);
  }
  for (const int row : {0, Maze::kRows - 1})
    for (const int column : {1, Maze::kColumns - 2})
      crumb_[row * Maze::kColumns + column] = 2;
  all_ = crumbs_;
  Source door{Maze::kDoor, 0};
  spread_(&door, 1, home_);
  score_ = at_ = won_ = beaten_ = hold_ = chain_ = event_count_ = 0;
  lives_ = kLives;
  place_(kReady);
}

// Everybody at the start: the first pursuer is out, the others come one after the other.
void MuncherLevel::place_(int wait) {
  wait_ = wait;
  afraid_ = dying_ = 0;
  const int start = (Maze::kRows - 1) * Maze::kColumns + Maze::kMiddle;
  hero_ = {start, maze_.open(start, Maze::RIGHT) ? Maze::RIGHT : Maze::UP, 0, false};
  for (int i = 0; i < kPursuers; i++) {
    Pursuer &pursuer = pursuers_[i];
    static_cast<Actor &>(pursuer) = {i ? Maze::kPen : Maze::kDoor, i & 1 ? Maze::RIGHT : Maze::LEFT, 0, (i & 1) != 0};
    pursuer.mood = i ? Mood::WAITS : Mood::HUNTS;
    pursuer.wait = i ? 40 + i * 60 : 0;
    pursuer.waited = kSettles;
  }
}

void MuncherLevel::tell_(Kind kind, Spot spot, int points) {
  if (event_count_ == kMostEvents)
    std::copy(events_ + 1, events_ + event_count_--, events_);
  events_[event_count_++] = {kind, at_ - 1, spot, points};
}

MuncherLevel::Spot MuncherLevel::spot(const Actor &actor) {
  return {actor.cell % Maze::kColumns * kParts + Maze::kWayX[actor.way] * actor.walked,
          actor.cell / Maze::kColumns * kParts + Maze::kWayY[actor.way] * actor.walked};
}

// In the pen, a pursuer comes down from the door, goes to its place, and does the same backwards to go out.
MuncherLevel::Spot MuncherLevel::pursuer_spot(int i) const {
  const Pursuer &pursuer = pursuers_[i];
  if (pursuer.mood != Mood::WAITS)
    return spot(pursuer);
  constexpr int kHalf = kSettles / 2;
  static_assert(kHalf * kHunts == kParts, "in the pen, they go as fast as in the maze");
  const int gone = std::min({pursuer.wait, pursuer.waited, kSettles});  // steps from the door
  const int down = std::min(gone, kHalf), aside = gone - down;
  const int place = i % 2 ? i - 2 : 0;  // the second one on the left, the fourth one on the right
  return {Maze::kMiddle * kParts + place * aside * kHunts, (Maze::kPenRow - 1) * kParts + down * kHunts};
}

// How far every cell is from the nearest source, in parts. From the nearest source on, a cell a move: no cell is seen
// twice.
void MuncherLevel::spread_(Source *sources, int count, uint16_t *far) const {
  for (int i = 1; i < count; i++)  // the nearest first
    for (int j = i; j > 0 && sources[j].parts < sources[j - 1].parts; j--)
      std::swap(sources[j], sources[j - 1]);
  std::fill(far, far + Maze::kCells, kFar);
  uint8_t queue[Maze::kCells];
  int waiting = 0;
  for (int i = 0; i < count; i++)
    if (far[sources[i].cell] == kFar) {
      far[sources[i].cell] = uint16_t(sources[i].parts);
      queue[waiting++] = uint8_t(sources[i].cell);
    }
  for (int i = 0; i < waiting; i++) {
    const int cell = queue[i];
    for (int way = 0; way < Maze::kWays; way++) {
      if (!maze_.open(cell, way))
        continue;
      const int next = Maze::next(cell, way);
      if (far[next] == kFar) {
        far[next] = uint16_t(far[cell] + kParts);
        queue[waiting++] = uint8_t(next);
      }
    }
  }
}

// ======================= the hero =======================

// Where to go from a cell: to the crumb that costs the least, on a way where no pursuer can be first. It costs the way
// there, more where a pursuer is near; a large crumb is kept for when one comes.
int MuncherLevel::think_() {
  Source sources[2 * kPursuers];
  int count = 0;
  bool prey[Maze::kCells] = {};
  for (const Pursuer &pursuer : pursuers_) {
    if (pursuer.mood == Mood::HUNTS) {
      sources[count++] = {pursuer.cell, pursuer.walked};
      if (pursuer.walked)
        sources[count++] = {Maze::next(pursuer.cell, pursuer.way), kParts - pursuer.walked};
    } else if (pursuer.mood == Mood::FLEES && afraid_ > 40) {
      prey[pursuer.cell] = true;
    }
  }
  uint16_t danger[Maze::kCells];
  spread_(sources, count, danger);
  const bool near = danger[hero_.cell] < parts(4.5f);

  constexpr uint8_t kNever = 255;
  uint8_t moves[Maze::kCells], first[Maze::kCells], queue[Maze::kCells];  // moves to a cell, and the first of them
  std::fill(std::begin(moves), std::end(moves), kNever);
  moves[hero_.cell] = 0;
  queue[0] = uint8_t(hero_.cell);
  int waiting = 1, best = -1, least = 0;
  for (int i = 0; i < waiting; i++) {
    const int cell = queue[i], move = moves[cell] + 1, far = move * kParts;
    for (int way = 0; way < Maze::kWays; way++) {
      if (!maze_.open(cell, way))
        continue;
      const int next = Maze::next(cell, way);
      if (move >= moves[next] || (far + parts(1.3f)) * 100 >= danger[next] * 112)
        continue;
      moves[next] = uint8_t(move);
      first[next] = uint8_t(i ? first[cell] : way);
      queue[waiting++] = uint8_t(next);
      const bool between = way < Maze::LEFT ? crumb_after(cell, way) : crumb_after(next, Maze::back(way));
      if (!between && !crumb_[next] && !prey[next])
        continue;
      int cost = between ? far : crumb_[next] ? far + parts(0.5f) : far - parts(3);
      if (crumb_[next] == 2)
        cost = near ? far - parts(9) : afraid_ > 20 ? far + parts(12) : crumbs_ < 30 ? far : far + parts(5);
      if (prey[next])
        cost = std::min(cost, far - parts(3));
      if (danger[next] < parts(4))
        cost += (parts(4) - danger[next]) * 22 / 10;
      if (!i && way == Maze::back(hero_.way))
        cost += parts(0.8f);
      if (best < 0 || cost < least) {
        least = cost;
        best = first[next];
      }
    }
  }
  return best >= 0 ? best : run_away_(danger);
}

// Nothing can be reached: to the cell next to him that is the farthest from the pursuers, rather a crossing.
int MuncherLevel::run_away_(const uint16_t *danger) {
  int best = 0, most = -1;
  for (int way = 0; way < Maze::kWays; way++) {
    if (!maze_.open(hero_.cell, way))
      continue;
    const int next = Maze::next(hero_.cell, way), whim = int(rng_.below(kParts / 2));
    const int worth = danger[next] * 4 + maze_.ways(next) * kParts + whim;
    if (worth > most) {
      most = worth;
      best = way;
    }
  }
  return best;
}

// Takes some of the crumbs of a cell.
void MuncherLevel::eat_(uint8_t &crumbs, int bits) {
  if (!(crumbs & bits))
    return;
  crumbs = uint8_t(crumbs & ~bits);
  crumbs_--;
  score_ += 10;
}

void MuncherLevel::move_hero_() {
  if (!hero_.walked) {
    hero_.way = think_();
    if (hero_.way == Maze::RIGHT || hero_.way == Maze::LEFT)
      hero_.left = hero_.way == Maze::LEFT;
  }
  const int before = hero_.walked, next = Maze::next(hero_.cell, hero_.way);
  hero_.walked += kEats;
  if (before < kParts / 2 && hero_.walked >= kParts / 2) {
    if (hero_.way < Maze::LEFT)
      eat_(after_[hero_.cell], 1 << hero_.way);
    else
      eat_(after_[next], 1 << Maze::back(hero_.way));
  }
  if (hero_.walked < kParts)
    return;
  hero_.cell = next;
  hero_.walked = 0;
  if (crumb_[next] == 2) {
    afraid_ = kAfraid;
    chain_ = 0;
    for (Pursuer &pursuer : pursuers_)
      if (pursuer.mood == Mood::HUNTS)
        pursuer.mood = Mood::FLEES;
    tell_(Kind::LARGE, spot(hero_), 0);
  }
  eat_(crumb_[next], crumb_[next]);
}

// ======================= the pursuers =======================

// The way of a pursuer from a cell: never back, and to what it is after, each in its own way.
void MuncherLevel::turn_(int index) {
  constexpr int kColumns = Maze::kColumns, kRows = Maze::kRows;
  constexpr int kPeriod = 620, kCalm = 90;  // steps: they go to their corners for a while, now and then
  Pursuer &pursuer = pursuers_[index];
  int ways[Maze::kWays], count = 0;
  for (int way = 0; way < Maze::kWays; way++)
    if (maze_.open(pursuer.cell, way) && way != Maze::back(pursuer.way))
      ways[count++] = way;
  if (count <= 1) {  // no choice
    pursuer.way = count ? ways[0] : Maze::back(pursuer.way);
    return;
  }
  if (pursuer.mood == Mood::FLEES) {
    pursuer.way = ways[rng_.below(uint32_t(count))];
    return;
  }
  const int hero_x = hero_.cell % kColumns, hero_y = hero_.cell / kColumns;
  int x = hero_x, y = hero_y;  // the first one runs after him
  if (at_ % kPeriod < kCalm) {
    x = index & 1 ? 0 : kColumns - 1;
    y = index & 2 ? kRows - 1 : 0;
  } else if (index == 1) {  // where he will be
    x += Maze::kWayX[hero_.way] * 3;
    y += Maze::kWayY[hero_.way] * 3;
  } else if (index == 2) {  // on the other side of him from the first one
    x += hero_x - pursuers_[0].cell % kColumns;
    y += hero_y - pursuers_[0].cell / kColumns;
  } else if (index == 3) {  // after him from afar, but not when it is near
    const int dx = hero_x - pursuer.cell % kColumns, dy = hero_y - pursuer.cell / kColumns;
    if (dx * dx + dy * dy <= 16) {
      x = 0;
      y = kRows - 1;
    }
  }
  int nearest = 0;
  for (int i = 0; i < count; i++) {
    const int next = Maze::next(pursuer.cell, ways[i]);
    const int dx = next % kColumns - x, dy = next / kColumns - y, square = dx * dx + dy * dy;
    if (!i || square < nearest) {
      nearest = square;
      pursuer.way = ways[i];
    }
  }
}

// One who was caught goes back to the pen by the shortest way.
void MuncherLevel::go_home_(Pursuer &pursuer) {
  if (pursuer.cell == Maze::kDoor) {
    pursuer.cell = Maze::kPen;
    pursuer.mood = Mood::WAITS;
    pursuer.wait = kRest;
    pursuer.waited = 0;
    return;
  }
  for (int way = 0; way < Maze::kWays; way++)
    if (maze_.open(pursuer.cell, way) && home_[Maze::next(pursuer.cell, way)] < home_[pursuer.cell]) {
      pursuer.way = way;
      return;
    }
}

void MuncherLevel::move_pursuer_(int index) {
  Pursuer &pursuer = pursuers_[index];
  if (pursuer.mood == Mood::WAITS) {
    pursuer.waited++;
    if (--pursuer.wait == 0) {
      pursuer.cell = Maze::kDoor;
      pursuer.mood = Mood::HUNTS;
      pursuer.way = index & 1 ? Maze::RIGHT : Maze::LEFT;
      turn_(index);
    }
    return;
  }
  if (!pursuer.walked) {
    if (pursuer.mood == Mood::RETURNS)
      go_home_(pursuer);
    else
      turn_(index);
    if (pursuer.mood == Mood::WAITS)
      return;
    if (pursuer.way == Maze::RIGHT || pursuer.way == Maze::LEFT)
      pursuer.left = pursuer.way == Maze::LEFT;
  }
  pursuer.walked += pursuer.mood == Mood::FLEES ? kFlees : pursuer.mood == Mood::RETURNS ? kReturns : kHunts;
  if (pursuer.walked >= kParts) {
    pursuer.cell = Maze::next(pursuer.cell, pursuer.way);
    pursuer.walked = 0;
  }
}

// Who touches the hero takes him, or is caught.
void MuncherLevel::meet_() {
  const Spot hero = spot(hero_);
  for (Pursuer &pursuer : pursuers_) {
    if (pursuer.mood != Mood::HUNTS && pursuer.mood != Mood::FLEES)
      continue;
    const Spot at = spot(pursuer);
    if (std::abs(at.x - hero.x) + std::abs(at.y - hero.y) > kTouch)
      continue;
    if (pursuer.mood == Mood::HUNTS) {
      dying_ = at_ - 1;
      return;
    }
    pursuer.mood = Mood::RETURNS;
    hold_ = kHolds;
    const int points = 100 << ++chain_;
    score_ += points;
    tell_(Kind::CAUGHT, at, points);
  }
}

void MuncherLevel::step() {
  const int now = at_++;
  int old = 0;
  while (old < event_count_ && now - events_[old].at >= kRecent)
    old++;
  if (old) {
    std::copy(events_ + old, events_ + event_count_, events_);
    event_count_ -= old;
  }
  if (won_ || beaten_)
    return;
  if (dying_) {
    if (now - dying_ <= kDies)
      return;
    if (--lives_)
      place_(kAgain);
    else
      beaten_ = now;
    return;
  }
  if (wait_) {
    wait_--;
    return;
  }
  if (hold_) {
    hold_--;
    return;
  }
  if (afraid_ && !--afraid_)
    for (Pursuer &pursuer : pursuers_)
      if (pursuer.mood == Mood::FLEES)
        pursuer.mood = Mood::HUNTS;
  move_hero_();
  for (int i = 0; i < kPursuers; i++)
    move_pursuer_(i);
  meet_();
  if (!crumbs_ && !dying_)
    won_ = now;
}

}  // namespace megazillo
