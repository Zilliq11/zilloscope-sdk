#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "dungeon_plan.h"

#include <algorithm>
#include <cstdlib>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace dungeon {

using namespace zilloscope;

namespace {

constexpr Kind kDwellers[4][2] = {{WRAITH, MUMMY}, {SLIME, WATCHER}, {MUMMY, GOLEM}, {GOLEM, WATCHER}};  // of a place
constexpr int kStart = Plan::cell(15, 15);
constexpr int kStraight = 62;  // percent: how often a corridor goes straight on when it can
constexpr int kApart = 3;      // cells between two things on the way

constexpr float kFirstMove = 30, kTurn = 12, kDoorHalt = 34, kBoxHalt = 66, kLeaves = 46;  // steps
constexpr float kDark = 6;                       // at the end of a level
constexpr float kFastest = 8, kSlowest = 20;     // steps for a cell
constexpr int kHeals = 30, kLeastLife = 12;

constexpr int step_to(int way) { return kDirections[way][1] * Plan::kSide + kDirections[way][0]; }

}  // namespace

void Plan::begin(uint32_t seed, uint32_t number, int place) {
  seed_ = seed;
  number_ = number;
  place_ = place;
  attempt_ = 0;
  stage_ = Stage::DIG;
}

void Plan::work() {
  switch (stage_) {
    case Stage::DIG:
      dig_();
      stage_ = Stage::WAY;
      break;
    case Stage::WAY:
      if (find_way_() && furnish_()) {
        stage_ = Stage::LIGHT;
      } else {  // about one maze in twenty: another one, until it fits
        attempt_++;
        stage_ = Stage::DIG;
      }
      break;
    case Stage::LIGHT:
      light_up_();
      stage_ = Stage::READY;
      break;
    default:
      break;
  }
}

// ======================= the maze =======================

// From the start, always on to a crossing not seen yet, straight on more often than not, and back when there is none.
void Plan::dig_() {
  rng_ = rng_of(seed_, number_, 11, uint32_t(attempt_));
  std::fill(std::begin(walls_), std::end(walls_), uint8_t(1));
  uint8_t path[(kSide / 2) * (kSide / 2)];  // the direction taken at each crossing, from the start
  int length = 0, x = kStart % kSide, y = kStart / kSide;
  walls_[kStart] = 0;
  for (;;) {
    const int before = length ? path[length - 1] : 0;
    int open[4], count = 0;
    bool ahead = false;
    for (int way = 0; way < 4; way++) {
      const int u = x + kDirections[way][0] * 2, v = y + kDirections[way][1] * 2;
      if (u > 0 && v > 0 && u < kSide && v < kSide && walls_[cell(u, v)]) {
        open[count++] = way;
        ahead |= way == before;
      }
    }
    if (count == 0) {
      if (length == 0)
        return;
      length--;
      x -= kDirections[before][0] * 2;
      y -= kDirections[before][1] * 2;
      continue;
    }
    int way = open[fx::below(rng_, count)];
    if (ahead && fx::below(rng_, 100) < kStraight)
      way = before;
    path[length++] = uint8_t(way);
    for (int i = 0; i < 2; i++) {
      x += kDirections[way][0];
      y += kDirections[way][1];
      walls_[cell(x, y)] = 0;
    }
  }
}

// A way as long as a level: to a crossing with a wall straight ahead, where the stairs are.
bool Plan::find_way_() {
  std::fill(std::begin(far_), std::end(far_), uint16_t(0xffff));
  far_[kStart] = 0;
  from_[kStart] = uint16_t(kStart);
  reached_[0] = uint16_t(kStart);
  reached_count_ = 1;
  for (int i = 0; i < reached_count_; i++) {
    const int here = reached_[i];
    for (int way = 0; way < 4; way++) {
      const int next = here + step_to(way);
      if (walls_[next] || far_[next] != 0xffff)
        continue;
      far_[next] = uint16_t(far_[here] + 1);
      from_[next] = uint16_t(here);
      reached_[reached_count_++] = uint16_t(next);
    }
  }
  const auto fits = [&](int cell) {
    return far_[cell] >= kShortest && far_[cell] <= kLongest && !(far_[cell] & 1) && walls_[2 * cell - from_[cell]];
  };
  int count = 0;
  for (int i = 0; i < reached_count_; i++)
    count += fits(reached_[i]);
  if (count == 0)
    return false;
  int chosen = fx::below(rng_, count), end = 0;
  for (int i = 0; i < reached_count_; i++)
    if (fits(reached_[i]) && chosen-- == 0) {
      end = reached_[i];
      break;
    }
  length_ = far_[end];
  for (int i = length_, here = end; i >= 0; i--, here = from_[here])
    way_[i] = uint16_t(here);
  for (int i = 0; i < length_; i++)
    for (int way = 0; way < 4; way++)
      if (way_[i + 1] - way_[i] == step_to(way))
        ways_[i] = uint8_t(way);
  ways_[length_] = ways_[length_ - 1];
  stairs_ = end + step_to(ways_[length_]);
  return true;
}

// ======================= what stands on the way =======================

// A cell of the way near this part of it, at the end of the longest corridor there is around: what stands in front of
// it is seen from afar. passage: only between two crossings. -1 when there is none, away from those that are taken.
int Plan::find_spot_(int percent, bool passage, int *taken, int &count) const {
  const int about = (length_ * percent + 50) / 100;
  int best = -1, most = 0;
  for (int i = std::max(1, about - 5); i <= std::min(length_ - 3, about + 6); i++) {
    if (passage && (i & 1))
      continue;
    if (std::any_of(taken, taken + count, [&](int other) { return std::abs(other - i) < kApart; }))
      continue;
    int straight = 0;
    while (straight < 4 && i - straight > 0 && ways_[i - straight - 1] == ways_[i])
      straight++;
    const int worth = 4 * straight - std::abs(i - about);
    if (best < 0 || worth > most) {
      best = i;
      most = worth;
    }
  }
  taken[count] = best;
  count += best >= 0;
  return best;
}

// Two monsters, a door, a chest, gold, a potion, and the time to go from one to the next.
bool Plan::furnish_() {
  int taken[kThings + 1], count = 0;
  stops_[BEASTS] = find_spot_(30, false, taken, count);
  stops_[BEASTS + 1] = find_spot_(82, false, taken, count);
  door_stop_ = find_spot_(50, true, taken, count);
  stops_[BOX] = find_spot_(64, false, taken, count);
  stops_[COINS] = find_spot_(12, false, taken, count);
  stops_[DRINK] = find_spot_(42, false, taken, count);
  if (count < kThings + 1)
    return false;
  const int first = fx::below(rng_, 2);
  const Kind kinds[kThings] = {GOLD, POTION, CHEST, kDwellers[place_][first], kDwellers[place_][1 - first]};
  for (int i = 0; i < kThings; i++) {
    const int where = way_[stops_[i] + 1];
    things_[i] = {kinds[i], float(where % kSide) + 0.5f, float(where / kSide) + 0.5f, 0};
  }
  door_ = {way_[door_stop_ + 1], (ways_[door_stop_] & 1) != 0, 0};
  // Without the time of the walk, then with what is left for it
  walk_ = (kSlot - kDark - move_(rng_, 0)) / float(length_);
  if (walk_ < kFastest || walk_ > kSlowest)
    return false;
  end_ = move_(rng_, walk_);
  share_strikes_();
  return true;
}

// The moves, `walk` steps for each cell; when the last one ends.
float Plan::move_(Rng rng, float walk) {
  move_count_ = 0;
  float at = kFirstMove;
  int way = ways_[0], cell = way_[0];
  const auto add = [&](float steps, int turn, float go) {
    moves_[move_count_++] = {at,          steps, uint8_t(cell % kSide), uint8_t(cell / kSide), uint8_t(way),
                             int8_t(turn), go,    false,                 false,                 false};
    at += steps;
  };
  for (int i = 0; i < length_; i++) {
    cell = way_[i];
    if (ways_[i] != way) {
      add(kTurn, ((ways_[i] - way + 5) & 3) - 1, 0);
      way = ways_[i];
    }
    for (int k = 0; k < kFights; k++)
      if (i == stops_[BEASTS + k]) {
        fights_[k].kind = things_[BEASTS + k].kind;
        add(fight_(rng, fights_[k], at, k > 0), 0, 0);
        things_[BEASTS + k].gone = fights_[k].dead + 26;
      }
    if (i == door_stop_) {
      door_.from = at + 6;
      add(kDoorHalt, 0, 0);
    }
    if (i == stops_[BOX]) {
      box_opens_ = at + 14;
      things_[BOX].gone = at + 62;
      add(kBoxHalt, 0, 0);
    }
    add(walk, 0, 1);
    for (const int found : {COINS, DRINK})
      if (i == stops_[found])
        things_[found].gone = at - walk * 0.45f;
  }
  cell = way_[length_];
  add(kLeaves, 0, 0.7f);
  moves_[move_count_ - 1].last = true;
  std::fill(std::begin(seen_), std::end(seen_), uint16_t(0xffff));
  for (int i = 0; i < move_count_; i++) {
    Move &move = moves_[i];
    move.in = i == 0 || moves_[i - 1].go == 0;
    move.out = i + 1 == move_count_ || moves_[i + 1].go == 0 || moves_[i + 1].last;
    const uint16_t step = uint16_t(i ? pen::ceil(move.at) : 0);
    for (int y = move.y - 1; y <= move.y + 1; y++)
      for (int x = move.x - 1; x <= move.x + 1; x++) {
        uint16_t &seen = seen_[Plan::cell(x, y)];
        seen = std::min(seen, step);
      }
  }
  return at;
}

// Blow after blow, from step `at`, one of the four after the other, and the monster strikes back; how long it takes.
float Plan::fight_(Rng &rng, Fight &fight, float at, bool hard) {
  fight.at = at;
  fight.blow_count = hard ? kBlows : 8;
  fight.strike_count = fight.strength = 0;
  float next = at + 26, strikes = at + 44 + float(fx::below(rng, 14));
  int who = fx::below(rng, kParty);
  for (int i = 0; i < fight.blow_count; i++) {
    const int strength = 6 + fx::below(rng, hard ? 22 : 15);
    fight.blows[i] = {next, uint8_t(who), uint8_t(strength)};
    fight.strength += strength;
    who = (who + (fx::below(rng, 3) == 0 ? 2 : 1)) % kParty;
    next += float(12 + fx::below(rng, 5));
  }
  while (strikes < next - 14 && fight.strike_count < kStrikes) {
    const int whom = fx::below(rng, kParty);
    const int strength = 9 + fx::below(rng, hard ? 18 : 12);
    fight.strikes[fight.strike_count++] = {strikes, uint8_t(whom), uint8_t(strength)};
    strikes += float(34 + fx::below(rng, 16));
  }
  fight.dead = fight.blows[fight.blow_count - 1].at + 7;
  fight.end = fight.dead + 34;
  return fight.end - at;
}

// Nobody dies: a strike that would leave too little life to one of them goes to the next who can take it.
void Plan::share_strikes_() {
  for (Fight &fight : fights_)
    for (int i = 0; i < fight.strike_count; i++) {
      Blow &strike = fight.strikes[i];
      const int lands = pen::ceil(strike.at + kStrikeLands);
      for (int k = 0; k < kParty && life(strike.who, lands) < kLeastLife; k++)
        strike.who = uint8_t((strike.who + 1) % kParty);
    }
}

// A torch on one wall in six, and what it gives to the cells around; things that hang on some of the others.
void Plan::light_up_() {
  std::fill(std::begin(faces_), std::end(faces_), uint8_t(0));
  std::fill(std::begin(light_), std::end(light_), uint8_t(0));
  constexpr int kReach = 2, kMost = kLightOne * 11 / 10;
  constexpr int kGiven[] = {kLightOne * 85 / 100, kLightOne * 51 / 100, kLightOne * 17 / 100, 0, 0};
  for (int i = 0; i < reached_count_; i++) {
    const int here = reached_[i], x = here % kSide, y = here / kSide;
    for (int way = 0; way < 4; way++) {
      const int side = here + step_to(way);
      if (!walls_[side] || side == stairs_ || here == door_.cell)  // the door has no room for them
        continue;
      if (hash32(seed_, number_, uint32_t(side), uint32_t(way)) % 6) {
        if (hash32(seed_, number_, uint32_t(side), uint32_t(way + 4)) % 7 == 0)
          faces_[side] |= uint8_t(int(Face::HUNG) << (2 * way));
        continue;
      }
      faces_[side] |= uint8_t(int(Face::TORCH) << (2 * way));
      for (int v = std::max(0, y - kReach); v <= std::min(kSide - 1, y + kReach); v++)
        for (int u = std::max(0, x - kReach); u <= std::min(kSide - 1, x + kReach); u++) {
          uint8_t &light = light_[cell(u, v)];
          light = uint8_t(std::min(kMost, light + kGiven[std::abs(u - x) + std::abs(v - y)]));
        }
    }
  }
  faces_[stairs_] = uint8_t(int(Face::STAIRS) << (2 * ways_[length_]));
}

// ======================= at a step =======================

Plan::Pose Plan::pose(int at) const {
  const float now = float(at);
  int i = 0;
  while (i + 1 < move_count_ && moves_[i + 1].at <= now)
    i++;
  const Move &move = moves_[i];
  const float u = std::clamp((now - move.at) / move.steps, 0.0f, 1.0f);
  Pose pose{float(move.x) + 0.5f, float(move.y) + 0.5f, float(move.way * 64), 0, 0};
  if (move.turn)
    pose.angle += float(move.turn * 64) * fx::smoothstep(u);
  if (move.go == 0)
    return pose;
  const float gone = move.last               ? u * u
                     : move.in && move.out ? fx::smoothstep(u)
                     : move.in             ? u * u * (2 - u)
                     : move.out            ? 1 - (1 - u) * (1 - u) * (1 + u)
                                           : u;
  pose.x += float(kDirections[move.way][0]) * gone * move.go;
  pose.y += float(kDirections[move.way][1]) * gone * move.go;
  pose.stride = float(move.x + move.y) + gone;
  pose.leaving = move.last ? u : 0;
  return pose;
}

int Plan::life(int member, int at) const {
  const float now = float(at), healed = things_[DRINK].gone;
  int life = 100;
  bool drunk = false;
  const auto drink = [&] {
    if (!drunk)
      life = std::min(100, life + kHeals);
    drunk = true;
  };
  for (const Fight &fight : fights_)
    for (int i = 0; i < fight.strike_count; i++) {
      const Blow &strike = fight.strikes[i];
      const float lands = strike.at + kStrikeLands;
      if (now < lands)
        break;
      if (healed < lands)
        drink();
      if (strike.who == member)
        life -= strike.strength;
    }
  if (now > healed)
    drink();
  return life;
}

float Plan::door_up(int at) const { return std::clamp((float(at) - door_.from) / kDoorRises, 0.0f, 1.0f); }

// The last thing that happened, for a while.
Plan::Saying Plan::saying(int at) const {
  constexpr float kSaid = 44;
  const float now = float(at);
  Saying last{Event::NONE, 0, 0};
  float since = 0;
  const auto consider = [&](float when, Event what, int who = 0, int amount = 0) {
    if (when > now || when <= now - kSaid || when < since)
      return;
    since = when;
    last = {what, uint8_t(who), uint8_t(amount)};
  };
  for (const Fight &fight : fights_) {
    consider(fight.at, Event::MEETS, fight.kind);
    for (int i = 0; i < fight.blow_count; i++)
      consider(fight.blows[i].at + kLands, Event::HITS, fight.blows[i].who, fight.blows[i].strength);
    for (int i = 0; i < fight.strike_count; i++)
      consider(fight.strikes[i].at + kStrikeLands, Event::LOSES, fight.strikes[i].who, fight.strikes[i].strength);
    consider(fight.dead, Event::FALLS, fight.kind);
  }
  consider(door_.from, Event::DOOR);
  consider(things_[COINS].gone, Event::GOLD);
  consider(things_[DRINK].gone, Event::POTION);
  consider(box_opens_ + 10, Event::CHEST);
  consider(end_ - kLeaves, Event::STAIRS);
  return last;
}

}  // namespace dungeon
}  // namespace megazillo
