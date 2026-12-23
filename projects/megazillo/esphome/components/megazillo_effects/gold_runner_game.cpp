#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "gold_runner_game.h"

#include <algorithm>
#include <cstdlib>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "gold_runner_levels.h"

namespace megazillo {

using namespace zilloscope;
using Game = GoldRunnerGame;
using Way = Game::Way;

namespace {

static_assert(Game::kColumns == gold_runner::kLevelColumns && Game::kRows == gold_runner::kLevelRows &&
                  Game::kMostGold == gold_runner::kGoldAtMost && Game::kMostGuards == gold_runner::kGuardsAtMost,
              "a level fits the game");
static_assert(Game::kParts % Game::kRun == 0 && Game::kParts % Game::kWalk == 0 && Game::kParts % Game::kFall == 0 &&
                  Game::kParts % Game::kTumble == 0,
              "a whole number of parts a step");

constexpr int kStepX[] = {0, -1, 1, 0, 0, 0, 0, 0}, kStepY[] = {0, 0, 0, -1, 1, 0, 0, 1};  // in the order of Way

constexpr int kTouch = Game::kParts * 6 / 10;    // a guard nearer than that catches the runner
constexpr int kAhead = 7;                        // the runner passes a place that long before a guard, at least
constexpr int kPatience = 9;                     // he waits that long, then takes a risk
constexpr int kCalm = 26, kRisk = 20;            // a guard that far does not worry him; that far, when he takes a risk
constexpr int kNearest = 2, kFarthest = 5;       // he digs a hole in front of a guard who comes, at that many cells
constexpr int kHorizon = 90;                     // when he flees, he looks no farther

}  // namespace

// ======================= the searches =======================

void Game::Search::clear() {
  std::fill(when_, when_ + kPlaces, kNever);
  std::fill(when_, when_ + kStride, int16_t(-1));  // nobody looks for his way above the level
  std::fill(first_, first_ + kPlaces, Way::NONE);
  std::fill(head_, head_ + kRing, kNone);
  now_ = waiting_ = 0;
}

void Game::Search::take_(int place) {
  const int queue = when_[place] % kRing;
  const uint8_t before = before_[place], after = after_[place];
  (before == kNone ? head_[queue] : after_[before]) = after;
  (after == kNone ? tail_[queue] : before_[after]) = before;
  waiting_--;
}

void Game::Search::add(int place, int when, Way first) {
  if (when >= when_[place])
    return;
  if (when_[place] != kNever)
    take_(place);
  when_[place] = int16_t(when);
  first_[place] = first;
  const int queue = when % kRing;
  const uint8_t last = head_[queue] == kNone ? kNone : tail_[queue];
  before_[place] = last;
  after_[place] = kNone;
  (last == kNone ? head_[queue] : after_[last]) = uint8_t(place);
  tail_[queue] = uint8_t(place);
  waiting_++;
}

int Game::Search::next() {
  if (!waiting_)
    return -1;
  while (head_[now_ % kRing] == kNone)
    now_++;
  const int place = head_[now_ % kRing];
  take_(place);
  return place;
}

// Goes from place to place, the nearest first, until last(place, when) says so. digs: he digs his way down when he has
// to (the runner), else a hole keeps him (a guard). guards: he goes nowhere that they reach before him, or just after.
template<typename Last>
void Game::spread_(Search &search, int pace, bool digs, const Search *guards, const Last &last) {
  for (int place; (place = search.next()) >= 0;) {
    visited_++;
    const int when = search.when(place);
    if (last(place, when))
      return;
    const int ways = ways_[place];
    if (!digs && (ways & kHole))
      continue;
    const Way first = search.first(place);
    const auto go = [&](int to, int cost, Way way) {
      const int then = when + cost;
      if (!guards || then + kAhead < guards->when(to))
        search.add(to, then, first == Way::NONE ? way : first);
    };
    if (!(ways & kHolds)) {
      if (ways & kDown)
        go(place + kStride, kFall, Way::DOWN);
      continue;
    }
    if (ways & kLeft)
      go(place - 1, pace, Way::LEFT);
    if (ways & kRight)
      go(place + 1, pace, Way::RIGHT);
    if (ways & kUp)
      go(place - kStride, pace, Way::UP);
    if (ways & kDown)
      go(place + kStride, pace, Way::DOWN);
    if (!digs)
      continue;
    if (ways & kDropLeft)
      go(place - 1 + kStride, kDig + pace + kFall, Way::DIG_LEFT);
    if (ways & kDropRight)
      go(place + 1 + kStride, kDig + pace + kFall, Way::DIG_RIGHT);
  }
}

// ======================= the level =======================

void Game::begin(int level, uint32_t seed) {
  rng_ = rng_of(seed, uint32_t(level), 7);
  level_ = level;
  at_ = done_ = dead_ = opened_ = 0;
  gold_count_ = taken_ = guard_count_ = caught_ = lost_ = waited_ = dig_ = dig_x_ = 0;
  hole_count_ = event_count_ = visited_ = 0;
  const int mood = fx::below(rng_, 1000);
  std::fill(tile_, tile_ + kPlaces, '=');
  for (int y = 0; y < kRows; y++)
    for (int x = 0; x < kColumns; x++) {
      const char key = gold_runner::kLevels[level].rows[y][x];
      const Actor actor{x, y, x, y, 0, 0, 1, 0, 0, 0, Way::NONE};
      const bool thing = key == '$' || key == 'S' || key == '@' || key == 'x';
      tile_[place_(x, y)] = thing ? ' ' : key;
      if (key == '$' && gold_count_ < kMostGold) {
        gold_[gold_count_++] = {x, y, ((y * kColumns + x) * 7919 + level * 31 + mood) % 60, false};
      } else if (key == 'S') {
        exit_x_ = x;
        exit_y_ = y;
      } else if (key == '@') {
        runner_ = actor;
      } else if (key == 'x' && guard_count_ < kMostGuards) {
        guards_[guard_count_++] = actor;
      }
    }
  std::fill(ways_, ways_ + kPlaces, uint16_t(0));
  for (int y = 0; y < kRows; y++)
    for (int x = 0; x < kColumns; x++)
      ways_[place_(x, y)] = look_(place_(x, y));
  const Spot spot = Game::spot(runner_);
  eye_x_ = aim_x_(spot);
  eye_y_ = aim_y_(spot);
}

// What can be done from a cell, as things are. Kept out of the loops of refresh_: when it is inlined there, GCC 13 at
// -O3 plays other games, which nobody wins (its pass on the variables of loops: right with -fno-ivopts).
__attribute__((noinline)) uint16_t Game::look_(int place) const {
  const char here = tile_[place], below = tile_[place + kStride];
  int ways = 0;
  if (!solid(tile_[place - 1]))
    ways |= kLeft;
  if (!solid(tile_[place + 1]))
    ways |= kRight;
  if (here == 'H' && !solid(tile_[place - kStride]))
    ways |= kUp;
  if (!solid(below))
    ways |= kDown;
  if (here == 'H' || here == '-' || below == 'H' || solid(below))
    ways |= kHolds;
  if (here == kDug)
    ways |= kHole;
  for (int i = 0; i < guard_count_; i++)  // one walks on the head of a guard who is in a hole
    if (guards_[i].held && place_(guards_[i].x, guards_[i].y) == place + kStride)
      ways |= kHolds;
  if (opened_ && place == place_(exit_x_, exit_y_))
    ways |= kGoal;
  // A hole, on each side: in a brick, under a cell with nothing in it.
  bool left = tile_[place - 1 + kStride] == '#' && (tile_[place - 1] == ' ' || tile_[place - 1] == kDug);
  bool right = tile_[place + 1 + kStride] == '#' && (tile_[place + 1] == ' ' || tile_[place + 1] == kDug);
  for (int i = 0; i < gold_count_; i++) {
    if (gold_[i].taken)
      continue;
    const int gold = place_(gold_[i].x, gold_[i].y);
    if (gold == place)
      ways |= kGoal;
    left &= gold != place - 1;
    right &= gold != place + 1;
  }
  if (left)
    ways |= solid(tile_[place - 1 + 2 * kStride]) ? kDigLeft : kDigLeft | kDropLeft;
  if (right)
    ways |= solid(tile_[place + 1 + 2 * kStride]) ? kDigRight : kDigRight | kDropRight;
  return uint16_t(ways);
}

// Something has changed in a cell: so has what can be done from those around it.
void Game::refresh_(int x, int y) {
  for (int v = std::max(0, y - 2); v <= std::min(kRows - 1, y + 1); v++)
    for (int u = std::max(0, x - 1); u <= std::min(kColumns - 1, x + 1); u++)
      ways_[place_(u, v)] = look_(place_(u, v));
}

void Game::tell_(Kind kind, int x, int y) {
  if (event_count_ < kMostEvents)
    events_[event_count_++] = {kind, x, y, taken_, at_};
}

void Game::shut_holes_() {
  while (hole_count_ && holes_[0].shuts <= at_) {
    const Hole hole = holes_[0];
    std::copy(holes_ + 1, holes_ + hole_count_, holes_);
    hole_count_--;
    tile_[place_(hole.x, hole.y)] = '#';
    if (runner_.x == hole.x && runner_.y == hole.y)
      dead_ = at_;
    for (int i = 0; i < guard_count_; i++) {
      Actor &guard = guards_[i];
      if (guard.away || guard.x != hole.x || guard.y != hole.y)
        continue;
      guard.away = kAway;
      guard.held = 0;
      lost_++;
      tell_(Kind::LOST, hole.x, hole.y);
    }
    refresh_(hole.x, hole.y);
  }
}

// ======================= the runner =======================

// When the guards can be in each cell, at the soonest.
void Game::foresee_() {
  danger_.clear();
  for (int i = 0; i < guard_count_; i++)
    if (const Actor &guard = guards_[i]; !guard.away && !guard.held)
      danger_.add(place_(guard.to_x, guard.to_y), guard.pace - guard.walked, Way::NONE);
  spread_(danger_, kWalk, false, nullptr, [](int, int) { return false; });
  for (int i = 0; i < guard_count_; i++)  // nowhere else before he climbs out
    if (guards_[i].held)
      danger_.add(place_(guards_[i].x, guards_[i].y), guards_[i].held + kWalk, Way::NONE);
}

// A guard comes along the same floor: a hole between the two.
Way Game::head_off_() const {
  const int here = place_(runner_.x, runner_.y);
  if (!(ways_[here] & kHolds) || tile_[here] == '-')
    return Way::NONE;
  for (const int side : {-1, 1}) {
    const Way dig = side < 0 ? Way::DIG_LEFT : Way::DIG_RIGHT;
    if (!can_(here, dig))
      continue;
    for (int i = 0; i < guard_count_; i++) {
      const Actor &guard = guards_[i];
      const int far = (guard.to_x - runner_.x) * side;
      if (guard.held || guard.away || guard.y != runner_.y || guard.to_y != runner_.y)
        continue;
      if (far < kNearest || far > kFarthest)
        continue;
      bool clear = true;
      for (int k = 1; k <= far; k++) {
        const int place = here + side * k;
        clear &= !solid(tile_[place]) && (ways_[place] & kHolds) && tile_[place + kStride] != kDug;
      }
      if (clear)
        return dig;
    }
  }
  return Way::NONE;
}

// The place he goes for: some gold, or the way out once there is none left; -1 when he cannot be there before the
// guards. Without them: the nearest one, whatever happens.
int Game::seek_(const Search *guards) {
  int bound = kNever;  // what the best one costs so far: the search goes no farther
  const auto cost = [&](const Gold &gold) {
    return search_.when(place_(gold.x, gold.y)) + (guards ? gold.whim : 0);
  };
  search_.clear();
  search_.add(place_(runner_.x, runner_.y), 0, Way::NONE);
  spread_(search_, kRun, true, guards, [&](int place, int when) {
    if (when > bound)
      return true;
    if (ways_[place] & kGoal) {
      if (opened_)
        return true;
      for (int i = 0; i < gold_count_; i++)
        if (place_(gold_[i].x, gold_[i].y) == place)
          bound = std::min(bound, cost(gold_[i]));
    }
    return false;
  });
  if (opened_)
    return search_.when(place_(exit_x_, exit_y_)) < kNever ? place_(exit_x_, exit_y_) : -1;
  int best = kNever, goal = -1;
  for (int i = 0; i < gold_count_; i++)
    if (!gold_[i].taken && cost(gold_[i]) < best) {
      best = cost(gold_[i]);
      goal = place_(gold_[i].x, gold_[i].y);
    }
  return goal;
}

// The first move to the place where the guards leave him the most time, not too far; none when he has time here. After
// seek_ has found nothing.
Way Game::flee_() const {
  const int here = place_(runner_.x, runner_.y);
  if (danger_.when(here) > kCalm)
    return Way::NONE;
  int best = -kNever, goal = here;
  for (int place = place_(0, 0); place < place_(0, kRows); place++) {
    const int when = search_.when(place);
    if (when >= kHorizon)
      continue;
    const int worth = std::min(200, danger_.when(place) - when) * 5 - when;
    if (worth > best) {
      best = worth;
      goal = place;
    }
  }
  return search_.first(goal);
}

Way Game::think_() {
  if (const Way dig = head_off_(); dig != Way::NONE)
    return dig;
  const int here = place_(runner_.x, runner_.y);
  foresee_();
  int goal = seek_(&danger_);
  if (goal >= 0)
    return goal == here ? Way::UP : search_.first(goal);
  const Way away = flee_();
  if (waited_ > kPatience) {  // towards the gold all the same, one safe cell at a time: the guards come near a hole
    goal = seek_(nullptr);
    const Way way = goal < 0 ? Way::NONE : goal == here ? Way::UP : search_.first(goal);
    if (way == Way::DIG_LEFT || way == Way::DIG_RIGHT)
      return way;
    if (way != Way::NONE && can_(here, way)) {
      const int place = here + kStepX[int(way)] + kStepY[int(way)] * kStride;
      if (place < kStride || danger_.when(place) > kRisk)
        return way;
    }
  }
  return away;
}

void Game::take_gold_() {
  for (int i = 0; i < gold_count_; i++) {
    Gold &gold = gold_[i];
    if (gold.taken || gold.x != runner_.x || gold.y != runner_.y)
      continue;
    gold.taken = true;
    taken_++;
    tell_(Kind::GOLD, gold.x, gold.y);
    refresh_(gold.x, gold.y);
    if (taken_ == gold_count_) {  // the ladder of the way out
      opened_ = at_;
      tile_[place_(exit_x_, exit_y_)] = tile_[place_(exit_x_, exit_y_ - 1)] = 'H';
      refresh_(exit_x_, exit_y_);
    }
  }
}

void Game::move_runner_() {
  if (dig_) {
    if (--dig_ == 0 && hole_count_ < kMostHoles) {
      const Hole hole{dig_x_, runner_.y + 1, at_ + kOpen};
      holes_[hole_count_++] = hole;
      tile_[place_(hole.x, hole.y)] = kDug;
      refresh_(hole.x, hole.y);
    }
  } else {
    if (arrive_(runner_)) {
      if (runner_.y < 0) {
        done_ = at_;
        return;
      }
      take_gold_();
    }
    if (!runner_.pace) {
      const int here = place_(runner_.x, runner_.y);
      if (!(ways_[here] & kHolds)) {
        go_(runner_, Way::FALL, kFall);
      } else {
        const Way way = think_();
        if (way == Way::DIG_LEFT || way == Way::DIG_RIGHT) {
          runner_.way = way;
          runner_.face = way == Way::DIG_LEFT ? -1 : 1;
          dig_ = kDig;
          dig_x_ = runner_.x + runner_.face;
        } else if (way != Way::NONE && can_(here, way)) {
          go_(runner_, way, kRun);
        } else {
          runner_.way = Way::NONE;
        }
      }
    }
  }
  waited_ = runner_.pace || dig_ ? 0 : waited_ + 1;
}

// ======================= the guards =======================

// The first move towards the runner.
Way Game::chase_(const Actor &guard) {
  int goal = place_(runner_.to_x, std::max(0, runner_.to_y));
  search_.clear();
  search_.add(place_(guard.x, guard.y), 0, Way::NONE);
  spread_(search_, kWalk, false, nullptr, [&](int place, int) { return place == goal; });
  if (search_.when(goal) == kNever)
    goal = place_(runner_.x, std::max(0, runner_.y));
  return search_.first(goal);
}

bool Game::taken_by_other_(int x, int y, int self) const {
  for (int i = 0; i < guard_count_; i++) {
    const Actor &guard = guards_[i];
    if (i != self && !guard.away && ((guard.x == x && guard.y == y) || (guard.to_x == x && guard.to_y == y)))
      return true;
  }
  return false;
}

void Game::come_back_(int index) {
  Actor &guard = guards_[index];
  int x = 0;
  for (int k = 0; k < 40; k++) {  // on the top row, away from the runner
    x = fx::below(rng_, kColumns);
    if (!solid(tile(x, 0)) && (ways_[place_(x, 0)] & kHolds) && std::abs(x - runner_.x) > 5 &&
        !taken_by_other_(x, 0, index))
      break;
  }
  guard = {x, 0, x, 0, 0, 0, guard.face, guard.strides, 0, 0, Way::NONE};
  tell_(Kind::BACK, x, 0);
}

void Game::move_guard_(int index) {
  Actor &guard = guards_[index];
  if (guard.away) {
    if (--guard.away == 0)
      come_back_(index);
    return;
  }
  if (guard.held) {
    if (--guard.held == 0) {
      if (solid(tile(guard.x, guard.y - 1)))
        guard.held = 10;
      else
        go_(guard, Way::UP, kWalk);
      refresh_(guard.x, guard.y);
    }
    return;
  }
  if (arrive_(guard) && guard.way == Way::FALL && tile(guard.x, guard.y) == kDug) {
    guard.held = kHeld;
    caught_++;
    tell_(Kind::CAUGHT, guard.x, guard.y);
    refresh_(guard.x, guard.y);
  }
  if (guard.pace || guard.held)
    return;
  const int here = place_(guard.x, guard.y);
  const bool climbed_out = guard.way == Way::UP && tile_[here + kStride] == kDug;
  if (!(ways_[here] & kHolds) && !climbed_out) {
    go_(guard, Way::FALL, kTumble);
    return;
  }
  Way way = chase_(guard);
  if (way == Way::NONE && guard.way == Way::UP)
    way = runner_.x < guard.x ? Way::LEFT : Way::RIGHT;
  if (rng_.below(9) == 0)  // now and then, anywhere
    way = Way(int(Way::LEFT) + fx::below(rng_, 4));
  const int x = guard.x + kStepX[int(way)], y = guard.y + kStepY[int(way)];
  if (way != Way::NONE && can_(here, way) && y >= 0 && !taken_by_other_(x, y, index))
    go_(guard, way, kWalk);
  else
    guard.way = Way::NONE;
}

// ======================= a step =======================

Game::Spot Game::spot(const Actor &actor) {
  const int part = actor.pace ? actor.walked * kParts / actor.pace : 0;
  return {actor.x * kParts + (actor.to_x - actor.x) * part, actor.y * kParts + (actor.to_y - actor.y) * part};
}

void Game::go_(Actor &actor, Way way, int pace) {
  actor.way = way;
  actor.to_x = actor.x + kStepX[int(way)];
  actor.to_y = actor.y + kStepY[int(way)];
  actor.walked = 0;
  actor.pace = pace;
  if (kStepX[int(way)])
    actor.face = kStepX[int(way)];
}

// One step more on his way; true when he gets there.
bool Game::arrive_(Actor &actor) {
  if (!actor.pace || ++actor.walked < actor.pace)
    return false;
  actor.x = actor.to_x;
  actor.y = actor.to_y;
  actor.walked = actor.pace = 0;
  actor.strides++;
  return true;
}

float Game::aim_x_(Spot spot) const {
  return std::clamp(float(spot.x * kCloseCell) / kParts + float(runner_.face * 22 - 88), 0.0f,
                    float(kColumns * kCloseCell - 192));
}

float Game::aim_y_(Spot spot) const {
  return std::clamp(float(spot.y * kCloseCell) / kParts - 24, 0.0f, float(kRows * kCloseCell - 64));
}

void Game::step() {
  at_++;
  visited_ = 0;
  const Spot before = spot(runner_);
  eye_x_ += std::clamp((aim_x_(before) - eye_x_) * 0.09f, -4.0f, 4.0f);
  eye_y_ += (aim_y_(before) - eye_y_) * 0.12f;
  int old = 0;
  while (old < event_count_ && at_ - events_[old].at >= kRecent)
    old++;
  std::copy(events_ + old, events_ + event_count_, events_);
  event_count_ -= old;
  if (done_ || dead_)
    return;
  shut_holes_();
  if (dead_)
    return;
  move_runner_();
  if (done_)
    return;
  for (int i = 0; i < guard_count_; i++) {
    move_guard_(i);
    if (guards_[i].held || guards_[i].away)
      continue;
    const Spot a = spot(runner_), b = spot(guards_[i]);
    if (std::abs(a.x - b.x) < kTouch && std::abs(a.y - b.y) < kTouch) {
      dead_ = at_;
      return;
    }
  }
}

}  // namespace megazillo
