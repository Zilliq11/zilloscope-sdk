#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "crossing_round.h"

#include <algorithm>
#include <cstdlib>

#include "crossing_art.h"
#include "cycles.h"

namespace megazillo {

using namespace crossing;
using Round = CrossingRound;

namespace {

constexpr int kOne = Round::kOne;
constexpr int kLast = Round::kLanes - 1;

// How far apart things follow each other on a lane, in pixels.
constexpr int kLeastWater = 11, kMostWater = 23, kLeastRoad = 38, kMostRoad = 72;
constexpr int kFilled = Round::kSpan + 40;  // a loop goes on until then

// What is asked of the drawings: none wider than a lane, all of a length that a lane has room for, and enough of it.
constexpr int kShortestRide = 8, kLongestRide = 48, kLongestPad = 15;  // pixels
constexpr bool rides_fit() {
  for (const Drawing &ride : kRides)
    if (ride.h > Round::kWide || ride.w < kShortestRide || ride.w > kLongestRide)
      return false;
  return kRides[PAD].w <= kLongestPad;
}
static_assert(rides_fit(), "a vehicle or a float of crossing_art.h is too short, too long, or wider than a lane");
static_assert(kFilled - 1 + kLongestRide + kMostRoad < Round::Lane::kLongest, "room for the longest loop");
static_assert((kFilled / (2 * (kShortestRide + 1) + kLeastWater) + 1) * 3 <= Round::Lane::kMostThings,
              "room for beds of three water lilies");

// The train: its wagons, then its engine.
constexpr int kWagons = 4;
constexpr int kWagonLong = kRides[WAGON].w + 1, kEngineLong = kRides[ENGINE].w;
constexpr int kTrainLong = kWagons * kWagonLong + kEngineLong;
constexpr int kTrainSpeed = 1075;

// Around an animal, in pixels: how near a vehicle may come; how far it stands from the ends of what floats, but a water
// lily, which is small and holds it anywhere.
constexpr int kNear = 5, kFooting = 4;

int wrap(int v, int n) {
  v %= n;
  return v < 0 ? v + n : v;
}

// What a place is worth to an animal that looks ahead: a lane further is worth more than anything else, then the middle
// of the lane; a wait costs less than a detour. Home is worth all, the sooner the better.
constexpr int kNowhere = -1000000000;
constexpr int kHomeWorth = 1180000, kLaneWorth = 12000, kSpareMove = 5000;
constexpr int kWaitCost = 20, kDetourCost = 300;
constexpr int kDeep = 5;  // moves
constexpr int kWait = 5;  // steps: how long a wait is, for who looks ahead

// The most that can come of a place, `deep` moves from the end of the thoughts.
int hope(int lane, int t, int deep) {
  const int left = kLast - lane;
  return deep >= left ? kHomeWorth - (t + left * Round::kHop) + (deep - left) * kSpareMove : (lane + deep) * kLaneWorth;
}

}  // namespace

// ======================= the lanes =======================

void Round::begin(int place, int animals, uint32_t draw) {
  place_ = place;
  count_ = animals;
  at_ = end_ = homes_ = bumps_ = looks_ = 0;
  first_event_ = event_count_ = 0;
  rng_ = rng_of(draw, uint32_t(place), uint32_t(animals));
  lay_();
  // One after the other, further apart when they are few.
  const int apart = animals > 1 ? std::min(330, (420 + (animals - 1) / 2) / (animals - 1)) : 0;
  const int kind = int(rng_.below(uint32_t(kAnimalCount)));
  for (int i = 0; i < animals; i++) {
    animals_[i] = Animal{};
    animals_[i].kind = uint8_t((kind + i) % kAnimalCount);
    animals_[i].starts = int16_t(kStart + i * apart);
    animals_[i].at = (animals == 1 ? kSpan / 2 : (i % 3 + 1) * kSpan / 4) * kOne;
  }
}

// Soil on both sides, then groups of lanes with soil between them.
void Round::lay_() {
  using G = Ground;
  struct Group {
    G ground;
    int lanes;
  };
  constexpr Group kGroups[] = {{G::ROAD, 2}, {G::ROAD, 3}, {G::WATER, 2}, {G::WATER, 3},
                               {G::RAILS, 1}, {G::ROAD, 2}, {G::WATER, 3}};
  G plan[kLanes + 5];
  int n = 0;
  plan[n++] = G::SOIL;
  while (n < kLast) {
    const Group &group = kGroups[rng_.below(sizeof(kGroups) / sizeof(kGroups[0]))];
    for (int i = 0; i < group.lanes; i++)
      plan[n++] = group.ground;
    plan[n++] = G::SOIL;
    if (rng_.below(5) == 0)
      plan[n++] = G::SOIL;
  }
  if (plan[kLast - 1] != G::ROAD)  // the last one before home: a road or soil
    plan[kLast - 1] = G::SOIL;
  plan[kLast] = G::SOIL;

  int toward = int(rng_.below(2));
  for (int i = 0; i < kLanes; i++) {
    Lane &lane = lanes_[i];
    lane.ground = plan[i];
    lane.thing_count = lane.tree_count = 0;
    lane.speed = lane.before = lane.train = 0;
    lane.loop = 1;
    if (lane.ground == G::SOIL) {
      if (i > 0 && i < kLast)
        plant_(lane);
      continue;
    }
    // Most lanes go against the one before.
    if (rng_.below(4) != 0)
      toward ^= 1;
    if (lane.ground == G::RAILS)
      couple_(lane, toward ? 1 : -1);
    else
      fill_(lane, toward ? 1 : -1);
  }
}

// Trees at both ends of a lane, now and then a third one beside them: the way through is always there.
void Round::plant_(Lane &lane) {
  const int third = rng_.below(2) ? 18 : 42;
  const struct {
    int at;
    uint32_t chance;
  } spots[Lane::kMostTrees] = {{6, 60}, {54, 60}, {third, 25}};
  for (const auto &spot : spots)
    if (rng_.below(100) < spot.chance)
      lane.trees[lane.tree_count++] = uint8_t(spot.at);
}

// What drives or floats on a lane, one after the other until the loop is full.
void Round::fill_(Lane &lane, int toward) {
  const Place &place = kPlaces[place_];
  const bool wet = lane.ground == Ground::WATER;
  const Names &names = wet ? place.floats : place.cars;
  lane.speed = int16_t(toward * (wet ? rng_.range(72, 169) : rng_.range(128, 294)));
  const Ride often = names.of[rng_.below(uint32_t(names.count))];  // of what floats, two in three are the same
  int at = 0;
  const auto put = [&](Ride ride, int paint) {
    lane.things[lane.thing_count++] = {uint8_t(ride), uint8_t(paint), int16_t(at), kRides[ride].w};
  };
  while (at < kFilled || lane.thing_count < 2) {
    Ride ride = names.of[rng_.below(uint32_t(names.count))];
    if (wet && rng_.below(3) != 0)
      ride = often;
    if (ride == PAD) {
      for (int left = 2 + int(rng_.below(2)); left > 0; left--) {
        put(ride, 0);
        at += kRides[ride].w + 1;
      }
    } else {
      put(ride, ride == TAXI || ride == PLOUGH ? kYellow : int(rng_.below(uint32_t(kPaintCount))));
      at += kRides[ride].w;
    }
    at += wet ? rng_.range(kLeastWater, kMostWater) : rng_.range(kLeastRoad, kMostRoad);
  }
  lane.before = kLongestRide;
  lane.loop = int16_t(std::max(at, kSpan + kLongestRide));
  measure_(lane);
}

// A train, and a long time without it.
void Round::couple_(Lane &lane, int toward) {
  lane.speed = int16_t(toward * kTrainSpeed);
  lane.before = kTrainLong;
  lane.loop = int16_t(kSpan + kTrainLong + (kTrainSpeed * rng_.range(170, 259) >> 8));
  lane.train = int16_t(rng_.below(uint32_t(lane.loop)));
  const int paint = kPlaces[place_].train;
  const auto put = [&](Ride ride, int from, int length) {  // `from` the end of the train
    const int at = toward > 0 ? from : kTrainLong - from - length;
    lane.things[lane.thing_count++] = {uint8_t(ride), uint8_t(paint), int16_t((lane.train + at) % lane.loop),
                                       int16_t(length)};
  };
  for (int i = 0; i < kWagons; i++)
    put(WAGON, i * kWagonLong, kWagonLong);
  put(ENGINE, kWagons * kWagonLong, kEngineLong);
}

void Round::measure_(Lane &lane) {
  const bool wet = lane.ground == Ground::WATER;
  const int loop = lane.loop;
  std::fill_n(lane.room, loop, uint8_t(wet ? 0 : 1));
  for (int i = 0; i < lane.thing_count; i++) {
    const Thing &thing = lane.things[i];
    const int margin = !wet ? -kNear : thing.ride == PAD ? 0 : kFooting;
    for (int at = thing.at + margin; at < thing.at + thing.length - margin; at++)
      lane.room[wrap(at, loop)] = wet ? 1 : 0;
  }
  if (wet)
    return;
  // The vehicles move, the animal does not: along the loop, it goes the other way. Twice around, for the seam.
  const int by = lane.speed > 0 ? 1 : -1;
  int free = 0;
  for (int i = 0, at = 0; i < 2 * loop; i++, at = wrap(at + by, loop)) {
    free = lane.room[at] ? std::min(free + 1, 255) : 0;
    lane.room[at] = uint8_t(free);
  }
}

int Round::where(const Lane &lane, const Thing &thing, int t) {
  return wrap(thing.at + moved(lane, t), lane.loop) - lane.before;
}

int Round::train_comes_in(const Lane &lane, int t) {
  const int at = wrap(lane.train + moved(lane, t), lane.loop) - lane.before;  // its end nearest to the top
  if (at < kSpan)
    return 0;
  const int far = lane.speed > 0 ? lane.loop - lane.before - at : at - kSpan;
  return far * kOne / std::abs(lane.speed);
}

// ======================= where an animal may be =======================

// On the same spot from a step to another, both included, on a lane that is not water.
bool Round::stays_(const Lane &lane, int along, int from, int to) const {
  if (along < kEdge || along > kSpan * kOne - kEdge)
    return false;
  if (lane.ground == Ground::SOIL) {
    for (int i = 0; i < lane.tree_count; i++)
      if (std::abs(lane.trees[i] * kOne - along) < kWide * kOne * 4 / 5)
        return false;
    return true;
  }
  const int loop = lane.loop * kOne, passes = lane.speed * (to - from);
  if (lane.ground == Ground::RAILS) {  // from the end of the train nearest to the top, with what is too near
    const int at = wrap(along + (lane.before - lane.train + kNear) * kOne - lane.speed * from, loop);
    const int far = (kTrainLong + 2 * kNear) * kOne;
    return at >= far && at - passes >= far && at - passes < loop;
  }
  const int at = wrap(along + lane.before * kOne - lane.speed * from, loop), pixel = at >> 8, room = lane.room[pixel];
  if (!room)
    return false;
  return lane.speed > 0 ? at - passes >= (pixel - room + 1) * kOne : at - passes < (pixel + room) * kOne;
}

bool Round::carried_(const Lane &lane, int along, int t) const {
  if (along < kEdge || along > kSpan * kOne - kEdge)
    return false;
  return lane.room[wrap(along + lane.before * kOne - lane.speed * t, lane.loop * kOne) >> 8] != 0;
}

bool Round::fits(int lane, int along, int t) const {
  const Lane &here = lanes_[lane];
  return here.ground == Ground::WATER ? carried_(here, along, t) : stays_(here, along, t, t);
}

// ======================= what an animal thinks =======================

// Whether a move from there can be made, and where it leads: the lane, the place along it, the step.
bool Round::can_(Move move, int lane, int along, int t, int &to, int &there, int &then) const {
  const Lane &here = lanes_[lane];
  const bool afloat = here.ground == Ground::WATER;
  if (move == Move::WAIT) {
    to = lane;
    then = t + kWait;
    there = along + (afloat ? here.speed * kWait : 0);
    // What carries it goes on carrying it, as far as the edge of the display.
    return afloat ? there >= kEdge && there <= kSpan * kOne - kEdge : stays_(here, along, t + 1, then);
  }
  to = move == Move::FORWARD ? lane + 1 : move == Move::BACK ? lane - 1 : lane;
  if (to < 0)
    return false;
  then = t + kHop;
  there = along + (afloat ? here.speed * kTakeOff : 0) +
          (move == Move::LEFT ? -kWide * kOne : move == Move::RIGHT ? kWide * kOne : 0);
  if (!afloat && !stays_(here, along, t + 1, t + kTakeOff))
    return false;
  const Lane &next = lanes_[to];
  if (next.ground != Ground::WATER)
    return stays_(next, there, t + kTakeOff + 1, then);
  const int soon = there + next.speed * 2;  // not to be carried out of the display at once
  return carried_(next, there, then) && soon >= kEdge && soon <= kSpan * kOne - kEdge;
}

// The worth of a place at a step, `deep` moves from the end of the thoughts; only what is worth more than `beat` is
// looked for. first: the move to make.
int Round::look_(int lane, int along, int t, int deep, int beat, Move *first) {
  looks_++;
  if (lane == kLast)
    return kHomeWorth - t + deep * kSpareMove;
  if (!deep)
    return lane * kLaneWorth - (std::abs(along - kSpan * kOne / 2) * 30 >> 8);
  for (const Move move : {Move::FORWARD, Move::WAIT, Move::LEFT, Move::RIGHT, Move::BACK}) {
    const int cost = move == Move::FORWARD ? 0 : move == Move::WAIT ? kWaitCost : kDetourCost;
    const int next = lane + (move == Move::FORWARD) - (move == Move::BACK);
    if (hope(next, t + (move == Move::WAIT ? kWait : kHop), deep - 1) - cost <= beat)
      continue;
    int to, there, then;
    if (!can_(move, lane, along, t, to, there, then))
      continue;
    const int worth = look_(to, there, then, deep - 1, beat + cost, nullptr) - cost;
    if (worth > beat) {
      beat = worth;
      if (first)
        *first = move;
    }
  }
  return beat;
}

// ======================= what an animal does =======================

void Round::think_(Animal &animal, int t) {
  constexpr uint32_t kBold = 3;                  // in 100: it goes without looking
  constexpr int kPatience = 14, kAgain = 6;      // waits, before it goes aside for a change; those it then forgets
  const bool ashore = lanes_[animal.lane].ground == Ground::SOIL;
  Move move = Move::NONE;
  if (rng_.below(100) < kBold && ashore)
    move = Move::FORWARD;
  else
    look_(animal.lane, animal.at, t, kDeep, kNowhere, &move);
  if (move == Move::NONE || move == Move::WAIT) {
    if (++animal.waited > kPatience && ashore) {
      const bool right = rng_.below(2) != 0;
      if (fits(animal.lane, animal.at + (right ? kWide : -kWide) * kOne, t))
        move = right ? Move::RIGHT : Move::LEFT;
      animal.waited = kAgain;
    }
    if (move == Move::NONE || move == Move::WAIT) {
      animal.rests = 2;
      return;
    }
  }
  animal.hopped = int16_t(t);
  animal.to = int8_t(animal.lane + (move == Move::FORWARD) - (move == Move::BACK));
  animal.aside = int16_t(move == Move::LEFT ? -kWide : move == Move::RIGHT ? kWide : 0);
  if (animal.to != animal.lane)
    animal.turned = animal.to < animal.lane;
}

// In the air: over the lane it leaves, then over the one it goes to.
void Round::hop_(Animal &animal, int t) {
  const int since = t - animal.hopped;
  const bool leaving = since <= kTakeOff;
  if (leaving && lanes_[animal.lane].ground == Ground::WATER)
    animal.at += lanes_[animal.lane].speed;
  const Lane &under = lanes_[leaving ? animal.lane : animal.to];
  if ((under.ground == Ground::ROAD || under.ground == Ground::RAILS) &&
      !stays_(under, animal.at + (leaving ? 0 : animal.aside * kOne), t, t))
    bump_(animal, t, false);
  else if (since >= kHop)
    land_(animal, t);
}

void Round::land_(Animal &animal, int t) {
  constexpr uint32_t kCalm = 5;  // steps at most, before it looks at the next lane
  animal.lane = animal.to;
  animal.at += animal.aside * kOne;
  animal.hopped = animal.aside = animal.waited = 0;
  const Ground ground = lanes_[animal.lane].ground;
  animal.rests = ground == Ground::SOIL ? int16_t(1 + rng_.below(kCalm)) : int16_t(0);
  if (!fits(animal.lane, animal.at, t)) {
    bump_(animal, t, ground == Ground::WATER);
  } else if (animal.lane == kLast) {
    animal.home = int16_t(t);
    animal.homes++;
    homes_++;
    tell_(Kind::HOME, animal.lane, animal.at, t);
    if (homes_ == count_ * trips())
      end_ = t;
  } else {
    tell_(ground == Ground::WATER ? Kind::RIPPLE : Kind::DUST, animal.lane, animal.at, t);
  }
}

void Round::bump_(Animal &animal, int t, bool wet) {
  if (animal.hopped && t - animal.hopped > kTakeOff) {
    animal.lane = animal.to;
    animal.at += animal.aside * kOne;
  }
  animal.hopped = animal.aside = 0;
  animal.at = std::clamp(int(animal.at), 4 * kOne, (kSpan - 4) * kOne);
  animal.bumped = int16_t(t);
  animal.wet = wet;
  bumps_++;
  tell_(wet ? Kind::SPLASH : Kind::BUMP, animal.lane, animal.at, t);
}

void Round::tell_(Kind kind, int lane, int along, int t) {
  if (event_count_ == kMostEvents) {
    first_event_ = (first_event_ + 1) % kMostEvents;
    event_count_--;
  }
  events_[(first_event_ + event_count_++) % kMostEvents] = {kind, int8_t(lane), int16_t(t), along};
}

void Round::step() {
  constexpr int kStayHome = 44, kBreath = 10, kDizzy = 12;  // steps: one alone, before it goes again; after a flight
  const int t = at_++;
  looks_ = 0;
  for (int i = 0; i < count_; i++) {
    Animal &animal = animals_[i];
    if (animal.home) {
      if (animal.homes < trips() && t - animal.home > kStayHome) {
        animal.home = 0;
        animal.lane = 0;
        animal.at = int(1 + rng_.below(3)) * kSpan / 4 * kOne;
        animal.rests = kBreath;
      }
      continue;
    }
    if (t < animal.starts)
      continue;
    if (animal.bumped) {
      if (t - animal.bumped > kFlight) {
        animal.bumped = 0;
        animal.turned = false;
        animal.lane = 0;
        animal.at = std::clamp(int(animal.at), kWide * kOne, (kSpan - kWide) * kOne);
        animal.rests = kDizzy;
      }
      continue;
    }
    if (animal.hopped) {
      hop_(animal, t);
      if (animal.hopped || animal.home || animal.bumped)
        continue;
    } else if (lanes_[animal.lane].ground == Ground::WATER) {
      animal.at += lanes_[animal.lane].speed;
    }
    if (!fits(animal.lane, animal.at, t))
      bump_(animal, t, lanes_[animal.lane].ground == Ground::WATER);
    else if (animal.rests > 0)
      animal.rests--;
    else
      think_(animal, t);
  }
  while (event_count_ && t - event(0).at >= kRecent) {
    first_event_ = (first_event_ + 1) % kMostEvents;
    event_count_--;
  }
}

}  // namespace megazillo
