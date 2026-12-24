#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "getaway_chase.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace getaway {

namespace fx = zilloscope::fx;

namespace {

float cosine(float angle) { return fx::wave(angle + 64); }
float sine(float angle) { return fx::wave(angle); }
int sign(int v) { return (v > 0) - (v < 0); }

// ---- the drive ----
constexpr float kSpeeding = 0.055f, kBraking = 0.13f;  // more and less, in a step
constexpr float kCalm = 1.7f, kFast = 3, kInBend = 1.55f;
constexpr int kLatest = 1290;  // the step by which the car is in the shop
constexpr int kLongest = 3000, kShorter = 130;  // the length of a way; how much shorter when it was too long

// ---- the police ----
// When each car sets off, and from when on it may miss a corner (0: it does not).
constexpr struct {
  int from, misses;
} kSent[Plan::kPolice] = {{270, 610}, {430, 0}, {620, 0}, {900, 0}};
constexpr int kEntry = 230;  // how far away it comes from
constexpr float kLeftLane = -4.4f, kRightLane = 5.8f;

}  // namespace

// ======================= a way =======================

Way::Way(int most_nodes) {
  legs_.reserve(size_t(most_nodes) * 2);
  nodes_.reserve(size_t(most_nodes));
}

void Way::lay(const Node *nodes, int count) {
  legs_.clear();
  nodes_.clear();
  nodes_.push_back({0, false});
  length_ = 0;
  int angle = 0, begin = 0;  // begin: what the corner has taken of this leg
  for (int i = 0; i + 1 < count; i++) {
    const Node &from = nodes[i], &to = nodes[i + 1];
    const int dx = sign(to.x - from.x), dy = sign(to.y - from.y);
    const int far = std::abs(to.x - from.x) + std::abs(to.y - from.y);
    int turn = 0;
    if (i + 2 < count)
      turn = dx * sign(nodes[i + 2].y - to.y) - dy * sign(nodes[i + 2].x - to.x);
    if (i == 0)
      angle = dx ? (dx > 0 ? 0 : 128) : dy * 64;
    const int end = far - (turn ? kBend : 0);
    legs_.push_back({int16_t(length_), int16_t(from.x + dx * begin), int16_t(from.y + dy * begin), int16_t(angle),
                     int8_t(dx), int8_t(dy), 0});
    length_ += end - begin;
    begin = 0;
    if (!turn) {
      nodes_.push_back({int16_t(length_), false});
      continue;
    }
    nodes_.push_back({int16_t(length_ + kArc / 2), true});
    legs_.push_back({int16_t(length_), int16_t(to.x - (dx + dy * turn) * kBend),
                     int16_t(to.y - (dy - dx * turn) * kBend), int16_t(angle), 0, 0, int8_t(turn)});
    length_ += kArc;
    angle += turn * 64;
    begin = kBend;
  }
}

size_t Way::leg_at_(int s) const {
  size_t low = 0, high = legs_.size();
  while (high - low > 1) {
    const size_t middle = (low + high) / 2;
    if (legs_[middle].from <= s)
      low = middle;
    else
      high = middle;
  }
  return low;
}

Place Way::at(float s, float aside) const {
  s = std::clamp(s, 0.0f, float(length_ - 1));
  const Leg &leg = legs_[leg_at_(int(s))];
  const float along = s - float(leg.from);
  if (!leg.turn)
    return {float(leg.x) + float(leg.dx) * along - float(leg.dy) * aside,
            float(leg.y) + float(leg.dy) * along + float(leg.dx) * aside, float(leg.angle)};
  const float angle = float(leg.angle) + float(leg.turn) * along * (64.0f / kArc);
  const float r = float(leg.turn) * kBend - aside;
  return {float(leg.x) + sine(angle) * r, float(leg.y) - cosine(angle) * r, angle};
}

int Way::corner_ahead(int s, int most) const {
  for (size_t i = leg_at_(s); i < legs_.size() && legs_[i].from - s < most; i++)
    if (legs_[i].turn)
      return std::max(legs_[i].from - s, 0);
  return most;
}

// ======================= what is known in advance =======================

void Plan::begin(uint32_t seed, uint32_t number, int district) {
  seed_ = hash32(seed, number, 7);
  number_ = number;
  district_ = district;
  rng_ = rng_of(seed, number, 11);
  constexpr int kWide = 2 * kEdge + 56, kDeep = 2 * kEdge + 40;  // from a street to the next, at least
  streets_.x[kOuter] = 50;
  for (int i = kOuter + 1; i < kStreetsX - kOuter; i++)
    streets_.x[i] = int16_t(streets_.x[i - 1] + kWide + draw_(30));
  streets_.y[0] = 40;
  for (int i = 1; i < kStreetsY; i++)
    streets_.y[i] = int16_t(streets_.y[i - 1] + kDeep + draw_(14));
  for (int i = 0; i < kOuter; i++) {
    const int right = kStreetsX - kOuter + i, left = kOuter - 1 - i;
    streets_.x[left] = int16_t(streets_.x[left + 1] - kWide - int(hash32(seed_, 31, uint32_t(i)) % 30));
    streets_.x[right] = int16_t(streets_.x[right - 1] + kWide + int(hash32(seed_, 32, uint32_t(i)) % 30));
  }
  long_ = kLongest;
  stage_ = WALK;
}

bool Plan::work() {
  switch (stage_) {
    case WALK:
      walk_();
      piece_ = 0;
      speed_ = 0;
      parked_ = kJob;
      stage_ = DRIVE;
      return true;
    case DRIVE:
      drive_(std::min(piece_ + kDrive, kJob + 1));
      if (piece_ <= kJob)
        return true;
      if (parked_ >= kLatest) {  // too long: another way
        long_ -= kShorter;
        stage_ = WALK;
        return true;
      }
      paint_ = draw_(kPaintCount);
      next_paint_ = (paint_ + 1 + draw_(kPaintCount - 1)) % kPaintCount;
      words_ = draw_(kJobCount);
      stage_ = BLOCK;
      return true;
    case BLOCK:
      find_block_();
      piece_ = 0;
      stage_ = POLICE;
      return true;
    case POLICE:
      send_police_(piece_);
      if (++piece_ == kPolice) {
        city_.begin(district_, streets_, shop_, seed_, rng_);
        stage_ = BUILD;
      }
      return true;
    case BUILD:
      if (city_.build())
        return true;
      stage_ = READY;
      return false;
    default:
      return false;
  }
}

// From a crossing to the next, straight on more often than not, along the streets that go across rather than down, and
// rarely twice along the same one. Then into the shop, in the middle of a street that goes across.
void Plan::walk_() {
  struct Move {
    int dx, dy, chance;
  };
  uint8_t passed[2][kStreetsX][kStreetsY] = {};
  constexpr int kFirst = kOuter + 1, kLast = kStreetsX - kOuter - 2;  // the columns where it may turn
  int column = kOuter + 3 + draw_(3);
  int row = 2 + draw_(4);
  int dx = 1, dy = 0, gone = 0;
  node_count_ = 0;
  const auto go = [this](int x, int y) { nodes_[node_count_++] = {int16_t(x), int16_t(y)}; };
  go(streets_.x[column] + 34, streets_.y[row]);
  column++;
  crossings_[node_count_] = {int8_t(column), int8_t(row)};
  go(streets_.x[column], streets_.y[row]);
  for (;;) {
    const Move all[3] = {{dx, dy, 5}, {dy, dx, 4}, {-dy, -dx, 4}};
    Move moves[3];
    int count = 0, chances = 0;
    for (const Move &move : all) {
      const int u = column + move.dx, v = row + move.dy;
      if (u < kFirst || v < 1 || u > kLast || v > kStreetsY - 2)
        continue;
      const int times = passed[move.dx ? 1 : 0][std::min(column, u)][std::min(row, v)];
      moves[count] = {move.dx, move.dy, std::max(1, (move.chance + (move.dx ? 2 : 0)) * 3 - 9 * times)};
      chances += moves[count++].chance;
    }
    if (gone > long_ || node_count_ > kMostNodes - 4) {
      const Move *flat = std::find_if(moves, moves + count, [](const Move &move) { return move.dx != 0; });
      if (flat != moves + count) {
        const int next = column + flat->dx;
        shop_.x = int16_t((streets_.x[column] + streets_.x[next] + 1) >> 1);
        shop_.y = streets_.y[row];
        shop_.column = int8_t(std::min(column, next));
        shop_.row = int8_t(row - 1);
        last_ = node_count_ - 1;
        go(shop_.x, shop_.y);
        go(shop_.x, shop_.y - Shop::kInside);
        // Out again the same way, unless the city ends there
        const int far = shop_.x + flat->dx * 320;
        const bool room = far > streets_.x[kOuter] && far < streets_.x[kStreetsX - 1 - kOuter];
        shop_.side = int8_t(room ? flat->dx : -flat->dx);
        break;
      }
    }
    int pick = draw_(chances), chosen = 0;
    while (pick >= moves[chosen].chance)
      pick -= moves[chosen++].chance;
    dx = moves[chosen].dx;
    dy = moves[chosen].dy;
    passed[dx ? 1 : 0][std::min(column, column + dx)][std::min(row, row + dy)]++;
    const int x = streets_.x[column], y = streets_.y[row];
    column += dx;
    row += dy;
    gone += std::abs(streets_.x[column] - x) + std::abs(streets_.y[row] - y);
    crossings_[node_count_] = {int8_t(column), int8_t(row)};
    go(streets_.x[column], streets_.y[row]);
  }
  way_.lay(nodes_, node_count_);
  const Node out[3] = {{shop_.x, int16_t(shop_.y - Shop::kInside)},
                       {shop_.x, shop_.y},
                       {int16_t(shop_.x + shop_.side * 700), shop_.y}};
  way_out_.lay(out, 3);
}

// Calm before the alarm, then as fast as the corners allow, and gently into the shop.
void Plan::drive_(int to) {
  constexpr int kLook = 30;
  const float end = float(way_.length() - 2);
  float s = piece_ ? reached_[piece_ - 1] : 0;
  for (; piece_ < to; piece_++) {
    if (piece_ > kSetOff) {
      const int ahead = (way_.corner_ahead(int(s), kLook) + 2) / 3 * 3;
      float top = piece_ <= kAlarm ? kCalm : kFast;
      if (ahead < kLook)
        top = std::min(top, kInBend + float(ahead) * 0.045f);
      top = std::min(top, 0.35f + (end - s) * 0.05f);
      speed_ += std::clamp(top - speed_, -kBraking, kSpeeding);
      s = std::min(end, s + std::max(0.0f, speed_));
      if (s >= end - 1 && parked_ == kJob)
        parked_ = piece_ - 1;
    }
    reached_[piece_] = s;
  }
}

int Plan::step_at_(float s) const {
  return int(std::lower_bound(std::begin(reached_), std::end(reached_), s) - reached_);
}

// Whether the car passes, at another time than from its crossing `but` to the next one, by the part of a street that
// goes from this crossing to the one on its right, or below.
bool Plan::passes_(int column, int row, bool across, int but) const {
  if (across && row == crossings_[1].row && column == crossings_[1].column - 1)  // where it was parked
    return true;
  if (across && row == shop_.row + 1 && (shop_.side > 0 ? column >= shop_.column : column <= shop_.column))
    return true;
  for (int i = 1; i < last_; i++) {
    const Crossing a = crossings_[i], b = crossings_[i + 1];
    if (i != but && (a.row == b.row) == across && std::min(a.column, b.column) == column &&
        std::min(a.row, b.row) == row)
      return true;
  }
  return false;
}

// The road block stands between two crossings, on a street that goes across, where the car comes in the last third of
// the chase, and only then: it goes straight on from the ramp to where it lands.
void Plan::find_block_() {
  constexpr int kBefore = 46, kAfter = 23, kLanding = 46;
  block_ = 0;
  leaps_ = -1;
  const int from = int(reached_[830]) + 1, to = int(reached_[1100]);
  for (int i = 1; i < last_ && !block_; i++) {
    const Crossing a = crossings_[i], b = crossings_[i + 1];
    if (a.row != b.row || passes_(std::min(a.column, b.column), a.row, true, i))
      continue;
    const int far = std::abs(nodes_[i + 1].x - nodes_[i].x);
    const int least = std::max(way_.after(i, kBefore), from);
    const int most = std::min(way_.after(i, far - (way_.turns(i + 1) ? Way::kBend + kLanding : kAfter)), to);
    if (least > most)
      continue;
    block_ = least;
    block_row_ = a.row;
    block_column_ = std::min(a.column, b.column);
    leaps_ = step_at_(float(block_ - kRampEnds - 5));
  }
}

// The angles of a way add up from corner to corner: going left is 128 as well as -128.
int Plan::block_toward() const { return cosine(way_.at(float(block_)).angle) < 0 ? -1 : 1; }

// Each police car comes out of a side street at a crossing that the car on the run is about to pass.
void Plan::send_police_(int i) {
  Route &route = routes_[i];
  int node = 1;
  while (node <= last_ && !(reached_[kSent[i].from] < float(way_.node(node)) && node + 3 < node_count_))
    node++;
  if (node > last_)
    node = std::max(node_count_ - 5, 1);
  const Node &here = nodes_[node];
  constexpr int kSides[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
  int side = 0;
  for (; side < 3; side++) {
    bool free = true;
    for (const int other : {node - 1, node + 1})
      free &= sign(nodes_[other].x - here.x) != kSides[side][0] || sign(nodes_[other].y - here.y) != kSides[side][1];
    if (free)
      break;
  }
  const Node entry[3] = {{int16_t(here.x + kSides[side][0] * kEntry), int16_t(here.y + kSides[side][1] * kEntry)},
                         here,
                         nodes_[node + 1]};
  route.entry.lay(entry, 3);
  route.joined = route.entry.after(1, Way::kBend);
  route.shift = way_.after(node, Way::kBend) - route.joined;
  route.leaves = way_.node(last_ + 1) - Way::kArc / 2;  // past the shop
  route.stops = 0;
  if (kSent[i].misses) {
    swapped_ = false;
    for (int j = node + 2; j + 3 < node_count_; j++) {
      const int dx = sign(nodes_[j].x - nodes_[j - 1].x), dy = sign(nodes_[j].y - nodes_[j - 1].y);
      const Crossing at = crossings_[j];
      if (way_.turns(j) && float(way_.node(j)) > reached_[kSent[i].misses] &&
          !passes_(at.column - (dx < 0), at.row - (dy < 0), dx != 0, -1)) {  // nobody comes back by where it ends
        route.leaves = way_.node(j) - Way::kArc / 2;
        route.stops = route.leaves + Way::kBend + 25;
        // On the outer side of that corner: the others turn beside it
        swapped_ = dx * (nodes_[j + 1].y - nodes_[j].y) - dy * (nodes_[j + 1].x - nodes_[j].x) > 0;
        break;
      }
    }
  }
  route.lane = (i % 2 != 0) != swapped_ ? kLeftLane : kRightLane;
  route.begins = step_at_(float(way_.node(node) - 110));
}

Place Plan::Route::at(const Way &way, float s, float aside) const {
  if (s < float(joined))
    return entry.at(s, aside);
  const float there = s + float(shift);
  if (there <= float(leaves))
    return way.at(there, aside);
  Place place = way.at(float(leaves), aside);
  const float on = there - float(leaves);
  place.x += cosine(place.angle) * on;
  place.y += sine(place.angle) * on;
  return place;
}

// ======================= what is played =======================

Chase::Chase() : marks_(size_t(kMarks)) { cars_.reserve(kMostCars); }

void Chase::begin(const Plan &plan, float zoom) {
  plan_ = &plan;
  rng_ = rng_of(plan.seed(), 5);
  at_ = 0;
  base_zoom_ = zoom;
  cars_.clear();
  for (Cruiser &cruiser : police_)
    cruiser = Cruiser{};
  mark_count_ = next_mark_ = pop_count_ = danger_count_ = money_ = 0;
  aside_ = kLane + 2.4f;  // by the pavement
  lean_ = air_ = shake_ = 0;
  const Place start = plan.way().at(0, kLane);
  eye_x_ = start.x + 20;
  eye_y_ = start.y;
  zoom_ = zoom > 0 ? zoom * 1.2f : 1.5f;
  hero_ = hero_at_(0);
  hero_speed_ = 0;
}

Place Chase::hero_at_(int step) const {
  const int out = step - plan_->parked() - kOutAfter;
  if (out > 0) {
    const float s = std::min(float(out) * 0.02f, 1.0f) * float(out) * 1.15f;
    return plan_->way_out().at(s, kLane * std::min(s / 30, 1.0f));
  }
  const float s = plan_->reached(step), left = float(plan_->way().length() - 2) - s;
  Place place = plan_->way().at(s, aside_ * std::clamp(left / 26, 0.0f, 1.0f));
  place.angle += lean_;
  return place;
}

bool Chase::inside() const {
  const int step = at_ - 1, parked = plan_->parked();
  return step > parked - 6 && step < parked + kSeenAfter;
}

// The height of a leap, `leap` going from 0 to 1.
float Chase::air_of_(float leap) { return leap > 0 && leap < 1 ? 44 * leap * (1 - leap) : 0; }

bool Chase::green(int column, int row, bool across, int step) const {
  const uint32_t draw = hash32(plan_->seed(), uint32_t(column - kOuter), uint32_t(row));
  const int at = (step + int(draw & 127)) % 260;
  return across ? at < 110 : at >= 130 && at < 240;
}

// Those that it would be written over are added to it.
void Chase::add_pop_(float x, float y, int step, int money) {
  const auto covered = [&](const Pop &pop) {
    const float dx = (pop.x - x) * zoom_, dy = (pop.y - y) * zoom_ - float(step - pop.step) * kPopRise;
    return dx > -17 && dx < 17 && dy > -7 && dy < 7;
  };
  int kept = 0;
  for (int i = 0; i < pop_count_; i++)
    if (covered(pops_[i]))
      money += pops_[i].money;
    else
      pops_[kept++] = pops_[i];
  pop_count_ = kept;
  if (pop_count_ == kMostPops) {
    std::copy(pops_ + 1, pops_ + kMostPops, pops_);
    pop_count_--;
  }
  pops_[pop_count_++] = {x, y, step, money};
}

// A police car comes back to its place behind the car on the run, which it never reaches. Two by two, each in its lane.
void Chase::step_police_() {
  const int step = at_;
  for (int i = 0; i < kPolice; i++) {
    Cruiser &car = police_[i];
    const Plan::Route &route = plan_->route(i);
    if (step < route.begins)
      continue;
    const float late = std::max(0.0f, 1 - float(step - route.begins) / 110);
    const float gap = float(24 + i * 10) + 70 * late + 2 * fx::wave(float(step) * 1.7f + float(i * 70));
    const float to = plan_->reached(step) - float(route.shift) - gap;
    if (car.s < 0) {
      car.s = to;
      car.speed = 0;
    } else {
      if (step > plan_->parked() - 4)  // it has lost sight of it
        car.speed += (2.7f - car.speed) * 0.1f;
      else
        car.speed = std::clamp(to - car.s, 0.0f, 3.7f);
      car.s += car.speed;
    }
    const float along = car.s + float(route.shift);
    if (route.stops && along > float(route.stops)) {
      car.s = float(route.stops - route.shift);
      car.wreck = true;
    }
    car.since = car.wreck ? car.since + 1 : 0;
    car.here = car.s >= 0 && along < float(route.leaves + 420);
    if (!car.here)
      continue;
    float aside = route.lane + fx::wave(float(step) * 1.3f + float(i * 90));
    car.air = 0;
    if (car.wreck) {  // it turns round, half on the pavement
      const float left = 1 - std::min(float(car.since) / 16, 1.0f), done = 1 - left * left;
      aside += ((route.lane > 0 ? 8.5f : -8.5f) - aside) * done;
      const Place place = route.at(plan_->way(), car.s, aside);
      car.x = place.x;
      car.y = place.y;
      car.angle = place.angle + 150 * done;
      car.speed = 0;
      continue;
    }
    const Place place = route.at(plan_->way(), car.s, aside);
    car.x = place.x;
    car.y = place.y;
    car.angle = place.angle + (route.at(plan_->way(), car.s + 12, 0).angle - place.angle) * 0.8f;
    if (plan_->block())  // over the road block, as the other one
      car.air = air_of_((along - float(plan_->block() - Plan::kRampEnds - 5)) / 78);
  }
}

// Whether this place of a street that goes across is on the part that the road block closes, or less than `near` from
// it.
bool Chase::closed_(int street, float x, float near) const {
  if (!plan_->block() || street != plan_->block_row())
    return false;
  const Streets &streets = plan_->city().streets();
  return x > float(streets.x[plan_->block_column()]) - near && x < float(streets.x[plan_->block_column() + 1]) + near;
}

// New cars come in at the edges, on both sides of a street that is seen; at the start they are there already.
void Chase::enter_traffic_(int step) {
  const float wide = 96 / zoom_ + 26, high = 32 / zoom_ + 26, scale = base_zoom_ > 0 ? base_zoom_ : zoom_;
  const int most = std::min(kMostCars, pen::round(18 / (scale * std::sqrt(scale))));
  const Streets &streets = plan_->city().streets();
  const bool starts = step < 2;
  for (int tries = starts ? 20 : 3; tries > 0 && int(cars_.size()) < most; tries--) {
    Car car{};
    car.across = rng_.below(3) > 0;
    car.toward = rng_.below(2) ? 1 : -1;
    car.street = int8_t(car.across ? int(rng_.below(kStreetsY)) : kOuter + int(rng_.below(kStreetsX - 2 * kOuter)));
    car.kind = kTraffic[rng_.below(uint32_t(std::size(kTraffic)))];
    const int axis = car.across ? streets.y[car.street] : streets.x[car.street];
    car.lane = float(axis) + float(car.across ? car.toward : -car.toward) * kLane;
    float along;
    if (starts)
      along = float(rng_.range(-int(wide), int(wide)));
    else
      along = float(rng_.below(4) ? -car.toward : car.toward) * (car.across ? wide : high);
    car.x = car.across ? eye_x_ + along : car.lane;
    car.y = car.across ? car.lane : eye_y_ + along;
    const auto near = [&car](float x, float y, float far) {
      const float dx = x - car.x, dy = y - car.y;
      return dx * dx + dy * dy < far * far;
    };
    if (car.across ? std::fabs(car.y - eye_y_) > high : std::fabs(car.x - eye_x_) > wide)
      continue;
    if (near(hero_.x, hero_.y, 40) || (car.across && closed_(car.street, car.x, 40)) ||
        std::any_of(cars_.begin(), cars_.end(), [&](const Car &other) { return near(other.x, other.y, 34); }) ||
        std::any_of(police_, police_ + kPolice, [&](const Cruiser &o) { return o.here && near(o.x, o.y, 34); }))
      continue;
    car.paint = car.kind == TAXI ? 0 : uint8_t(rng_.below(kPaintCount));
    car.angle = float(car.across ? (car.toward > 0 ? 0 : 128) : car.toward * 64);
    car.speed = 1;
    cars_.push_back(car);
  }
}

// Bumped by the car on the run or by the police, it slides away, turning.
void Chase::bump_(Car &car, int step) {
  const float reach = 6 + kVehicles[car.kind].length * 0.225f;
  const auto hit = [&](float x, float y, float dx, float dy) {
    const float from_x = car.x - x, from_y = car.y - y;
    if (from_x * from_x + from_y * from_y >= reach * reach || dx * dx + dy * dy <= 0.64f)
      return false;
    car.dx = dx * 0.75f + from_x * 0.09f;
    car.dy = dy * 0.75f + from_y * 0.09f;
    const float way = rng_.below(2) ? 1.0f : -1.0f;
    car.spin = way * float(3 + rng_.below(6));
    if (car.bumped)
      return true;
    car.bumped = int16_t(step);
    car.sparks = uint16_t(rng_.next() >> 16);
    car.spark_x = (car.x + x) / 2;
    car.spark_y = (car.y + y) / 2;
    return true;
  };
  const bool again = car.bumped != 0;
  if (again && step - car.bumped < 9)
    return;
  if (step < plan_->parked() && air_ <= 0 &&
      hit(hero_.x, hero_.y, cosine(hero_.angle) * hero_speed_, sine(hero_.angle) * hero_speed_)) {
    if (!again) {
      money_ += 50;
      add_pop_(car.x, car.y, step, 50);
      shake_ = 6;
    }
    return;
  }
  for (const Cruiser &police : police_)
    if (police.here && !police.wreck && police.air <= 0 &&
        hit(police.x, police.y, cosine(police.angle) * 2.4f, sine(police.angle) * 2.4f))
      return;
}

// Straight on along its street. It stops at a red light, behind another car, before a wreck; it makes way for the
// sirens.
void Chase::drive_car_(Car &car, int step) {
  if (car.bumped) {
    car.x += car.dx;
    car.y += car.dy;
    car.dx *= 0.9f;
    car.dy *= 0.9f;
    car.angle += car.spin;
    car.spin *= 0.9f;
    bump_(car, step);
    return;
  }
  const Streets &streets = plan_->city().streets();
  const float half = kVehicles[car.kind].length / 2, toward = car.toward, at = car.across ? car.x : car.y;
  float top = car.kind == BUS ? 0.75f : 1.05f;
  const auto slow = [&top](float to) { top = std::min(top, std::max(0.0f, to)); };
  // How far something is ahead, and how far from its lane
  const auto ahead = [&](float x, float y) { return ((car.across ? x : y) - at) * toward; };
  const auto off = [&](float x, float y) { return std::fabs(car.across ? y - car.y : x - car.x); };

  const int count = car.across ? kStreetsX : kStreetsY;
  for (int i = 0; i < count; i++) {
    const float left = (float(car.across ? streets.x[i] : streets.y[i]) - at) * toward - kEdge - 3 - half;
    if (left <= -3 || left >= 16)
      continue;
    const int column = car.across ? i : car.street, row = car.across ? car.street : i;
    const bool shut = car.across && closed_(row, float(streets.x[i]) + toward * 20, 0);
    if (shut || !green(column, row, car.across, step))
      slow(left * 0.09f);
  }
  for (const Car &other : cars_) {
    const float u = ahead(other.x, other.y);
    if (u > 0 && u < half + 24 && off(other.x, other.y) < 8)
      slow((u - half - kVehicles[other.kind].length / 2 - 4) * 0.12f);
  }
  for (const Cruiser &police : police_)
    if (police.here && police.wreck) {
      const float u = ahead(police.x, police.y);
      if (u > 0 && u < half + 26 && off(police.x, police.y) < 11)
        slow((u - half - 13) * 0.12f);
    }
  // In front of the paint shop: nobody passes while the car comes out
  const Shop &shop = plan_->city().shop();
  const int parked = plan_->parked();
  if (car.across && step > parked && car.street == shop.row + 1 && car.toward == shop.side) {
    if ((car.x - float(shop.x)) * toward > -14)
      top = 2.6f;
    else
      slow(step < parked + 200 ? 0.0f : 1.0f);
  }
  const float u = ahead(hero_.x, hero_.y);
  if (step < parked && u > 0 && u < 34 && off(hero_.x, hero_.y) < 9)
    slow((u - 20) * 0.1f);
  car.speed += std::clamp(top - car.speed, -0.12f, 0.03f);
  (car.across ? car.x : car.y) += car.speed * toward;

  const float dx = car.x - hero_.x, dy = car.y - hero_.y;
  const bool gives_way = step > kAlarm && step < parked && dx * dx + dy * dy < 3600;
  const float lane = car.lane + (gives_way ? (car.across ? toward : -toward) * 3 : 0.0f);
  float &side = car.across ? car.y : car.x;
  side += std::clamp(lane - side, -0.25f, 0.25f);
  bump_(car, step);
}

// Above the car, ahead of it when it goes fast, and higher.
void Chase::step_eye_(int step) {
  const float v = plan_->speed(step);
  if (step >= kSetOff) {
    eye_x_ += (hero_.x + cosine(hero_.angle) * v * 13 - eye_x_) * 0.09f;
    eye_y_ += (hero_.y + sine(hero_.angle) * v * 4 - eye_y_) * 0.12f;
  } else {
    eye_x_ += (hero_.x - eye_x_) * 0.09f;
    eye_y_ += (hero_.y - eye_y_) * 0.12f;
  }
  if (base_zoom_ > 0) {
    zoom_ += (base_zoom_ * (1.22f - 0.1f * v - air_ * 0.012f) - zoom_) * 0.05f;
  } else {  // close when it stands (1.5), high at full speed (0.57)
    const float to = 1.5f - 0.31f * (step < plan_->parked() ? v : hero_speed_) - air_ * 0.01f;
    zoom_ += (to - zoom_) * (v > 1 ? 0.03f : 0.045f);
  }
  shake_ = std::max(0.0f, shake_ - 1);
}

void Chase::step() {
  const int step = at_, parked = plan_->parked();
  const float s = plan_->reached(step), v = plan_->speed(step);
  hero_ = hero_at_(step);
  hero_speed_ = step > parked + kOutAfter ? 1.2f : v;
  air_ = plan_->leaps() > 0 ? air_of_(float(step - plan_->leaps()) / kLeap) : 0;
  const float c = cosine(hero_.angle), n = sine(hero_.angle);
  step_police_();

  // The traffic: away with who is far from the display
  const float wide = 96 / zoom_ + 66, high = 32 / zoom_ + 86;
  cars_.erase(std::remove_if(cars_.begin(), cars_.end(),
                             [&](const Car &car) {
                               return std::fabs(car.x - eye_x_) >= wide || std::fabs(car.y - eye_y_) >= high;
                             }),
              cars_.end());
  enter_traffic_(step);
  for (Car &car : cars_)
    drive_car_(car, step);

  // The driver keeps to the lane, or takes the other side of what is ahead
  if (step >= kSetOff) {
    float to = kLane, best = 58;
    const auto avoid = [&](float x, float y) {
      const float dx = x - hero_.x, dy = y - hero_.y, u = dx * c + dy * n, w = -dx * n + dy * c;
      if (u > 4 && u < best && std::fabs(w) < 17) {
        best = u;
        to = w + aside_ > 0 ? -kLane + 0.5f : kLane + 1.5f;
      }
    };
    for (const Car &car : cars_)
      avoid(car.x, car.y);
    if (plan_->block() && std::fabs(s - float(plan_->block()) + 20) < 50)
      to = kLane;
    aside_ += std::clamp((to - aside_) * 0.09f, -0.75f, 0.75f);
  }
  const float bend = plan_->way().at(s + 5 * v).angle - plan_->way().at(s).angle;
  lean_ += (bend * 0.9f - lean_) * 0.22f;
  while (mark_count_ && step - marks_[size_t(first_mark())].step >= kMarkAge)
    mark_count_--;
  if (v > 1.2f && std::fabs(lean_) > 9 && air_ <= 0)
    for (const float wheel : {-3.0f, 3.0f}) {
      marks_[size_t(next_mark_)] = {int16_t(pen::round((hero_.x - c * 5 - n * wheel) * 8)),
                                    int16_t(pen::round((hero_.y - n * 5 + c * wheel) * 8)), int16_t(step)};
      next_mark_ = (next_mark_ + 1) % kMarks;
      mark_count_ = std::min(mark_count_ + 1, kMarks);
    }
  if (plan_->leaps() > 0 && step == plan_->leaps() + kLeap) {
    money_ += 500;
    add_pop_(hero_.x, hero_.y - 6, step, 500);
    shake_ = 9;
  }
  if (step == parked + kDoneAfter)
    money_ += 4000;
  step_eye_(step);
  while (pop_count_ && step - pops_[0].step >= kPopAge) {
    std::copy(pops_ + 1, pops_ + pop_count_, pops_);
    pop_count_--;
  }
  hero_ = hero_at_(step);
  at_++;
  find_dangers_();
}

// ======================= the people =======================

void Chase::find_dangers_() {
  danger_count_ = 0;
  const auto add = [this](float x, float y, float angle, float length) {
    if (danger_count_ < kMostDangers)
      dangers_[danger_count_++] = {x, y, cosine(angle), sine(angle), length / 2};
  };
  const bool drives = !inside() && air_ <= 0, fast = hero_speed_ > 0.5f;
  if (drives && fast)
    add(hero_.x, hero_.y, hero_.angle, kVehicles[SPORTS].length);
  for (const Cruiser &police : police_)
    if (police.here && police.air <= 0)
      add(police.x, police.y, police.angle, kVehicles[POLICE].length);
  for (const Car &car : cars_)
    if (car.bumped)
      add(car.x, car.y, car.angle, kVehicles[car.kind].length);
  near_count_ = danger_count_;
  if (drives && !fast)
    add(hero_.x, hero_.y, hero_.angle, kVehicles[SPORTS].length);
  for (const Car &car : cars_)
    if (!car.bumped)
      add(car.x, car.y, car.angle, kVehicles[car.kind].length);
}

Chase::Walker Chase::walker(const City::Block &block, int i) const {
  constexpr float kAway = 13;
  Walker walker{};
  walker.draw = hash32(block.draw, uint32_t(i));
  const uint32_t own = walker.draw;
  const float x0 = float(block.x0) - 2.5f, y0 = float(block.y0) - 2.5f;
  const float wide = float(block.x1) + 2.5f - x0, deep = float(block.y1) + 2.5f - y0, round = 2 * (wide + deep);
  const float pace = (own & 1 ? 1 : -1) * (0.22f + float(own >> 4 & 7) * 0.025f);
  float u = fx::wrapf(float(own >> 8 & 1023) + pace * float(at_ - 1), round);
  if (u < wide) {
    walker.x = x0 + u;
    walker.y = y0;
  } else if ((u -= wide) < deep) {
    walker.x = x0 + wide;
    walker.y = y0 + u;
    walker.down = true;
  } else if ((u -= deep) < wide) {
    walker.x = x0 + wide - u;
    walker.y = y0 + deep;
  } else {
    walker.x = x0;
    walker.y = y0 + deep - (u - wide);
    walker.down = true;
  }
  bool moved = false;
  for (int k = 0; k < near_count_; k++) {
    const Danger &danger = dangers_[k];
    const float dx = walker.x - danger.x, dy = walker.y - danger.y, square = dx * dx + dy * dy;
    if (square >= kAway * kAway)
      continue;
    const float far = std::max(std::sqrt(square), 0.1f), more = (kAway - far) / far;
    walker.x += dx * more;
    walker.y += dy * more;
    moved = true;
  }
  for (int k = 0; k < danger_count_ && moved; k++) {
    const Danger &danger = dangers_[k];
    const float dx = walker.x - danger.x, dy = walker.y - danger.y;
    if (std::fabs(dx * danger.c + dy * danger.s) < danger.half + 1.5f &&
        std::fabs(dy * danger.c - dx * danger.s) < 5.5f)
      walker.hidden = true;
  }
  return walker;
}

}  // namespace getaway
}  // namespace megazillo
