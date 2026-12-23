#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "demons_game.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {
namespace demons {

using namespace zilloscope;

namespace {

constexpr int kSide = Level::kSide;
constexpr int kNeighbours[] = {1, kSide, -1, -kSide};

constexpr float kHalf = 0.22f;       // of the width of a body
constexpr float kTurnMost = 5.3f;    // of an angle, in a step
constexpr float kAimed = 3.67f;      // close enough to fire
constexpr int kSwap = 20;            // steps to change weapons
constexpr float kRocket = 0.34f, kFire = 0.11f;  // cells a step
constexpr int kShotLasts = 200;
// A room is to take so many steps, after those of the start: he presses on when he is late.
constexpr int kStart = 120, kRoomTakes = 262;

float length(float x, float y) { return std::sqrt(x * x + y * y); }
float square(float x, float y) { return x * x + y * y; }

// An angle brought back between -128 and 128.
float around(float angle) { return angle - 256 * fx::floor(angle / 256 + 0.5f); }

// A place within `wide`, around its middle, from one draw.
float scatter(Rng &rng, float wide) { return (float(fx::below(rng, 100)) / 100 - 0.5f) * wide; }

}  // namespace

float direction(float x, float y) {
  const float ax = std::fabs(x), ay = std::fabs(y), high = std::max(ax, ay);
  if (high == 0)
    return 0;
  const float t = std::min(ax, ay) / high, q = t * t;
  float a = t * (0.995354f + q * (-0.288679f + q * 0.079331f)) * fx::kUnits;
  if (ay > ax)
    a = 64 - a;
  if (x < 0)
    a = 128 - a;
  return y < 0 ? -a : a;
}

bool Game::begin(uint32_t draw) {
  if (!level_.build(rng_of(draw, 1)))
    return false;
  rng_ = rng_of(draw, 2);
  at_ = done_ = saw_ = kills_ = searches_ = 0;
  stuck_ = pushed_ = swap_ = shot_count_ = event_count_ = 0;
  rounds_[SHOTGUN] = rounds_[CHAINGUN] = rounds_[LAUNCHER] = 0;
  fired_ = hurt_ = pleased_ = kLongAgo;
  walked_ = turning_ = 0;
  target_ = -1;
  alone_ = true;
  gun_ = next_gun_ = SHOTGUN;
  side_ = 1;
  side_left_ = loading_ = 30;
  life_ = 100;
  shield_ = 50;
  shells_ = 48;
  goal_ = 1;
  for (int i = 0; i < level_.foe_count(); i++) {
    const Level::Foe &foe = level_.foe(i);
    foes_[i] = {foe.x,    foe.y,    foe.kind, foe.room, false, kNatures[foe.kind].strength, foe.wait,
                kLongAgo, kLongAgo, 0,        0};
  }
  for (int i = 0; i < level_.find_count(); i++)
    finds_[i] = {level_.find(i).x, level_.find(i).y, level_.find(i).room, 0};
  for (int i = 0; i < level_.keg_count(); i++)
    kegs_[i] = {level_.keg(i).x, level_.keg(i).y, 0};
  const Level::Stop &from = level_.stop(0), &to = level_.stop(1);
  x_ = float(from.x) + 0.5f;
  y_ = float(from.y) + 0.5f;
  eye_ = ground(x_, y_) + kEye;
  angle_ = direction(float(to.x) - float(from.x), float(to.y) - float(from.y));
  cos_ = fx::wave(angle_ + 64);
  sin_ = fx::wave(angle_);
  find_way_();
  return true;
}

// Whether nothing stands between the soldier and a place, looked at every fifth of a cell.
bool Game::sees_(float x, float y) const {
  constexpr float kOne = 65536;
  const float dx = x - x_, dy = y - y_;
  const int count = int(length(dx, dy) * 5) + 1;
  const int step_x = int(dx * kOne / float(count)), step_y = int(dy * kOne / float(count));
  int at_x = int(x_ * kOne), at_y = int(y_ * kOne);
  const Level::Cell *cells = level_.cells();
  for (int i = 1; i < count; i++) {
    at_x += step_x;
    at_y += step_y;
    if (cells[Level::cell(at_x >> 16, at_y >> 16)].flats == Level::kSolid)
      return false;
  }
  return true;
}

// How far each cell of the way is from the next stop: worked out when he has reached one.
void Game::find_way_() {
  constexpr int kMostFree = Level::kRooms * Level::kWidest * Level::kWidest + 4 * Level::kPassage;
  uint16_t queue[kMostFree];
  std::memset(away_, kNoWay, sizeof(away_));
  const Level::Stop &stop = level_.stop(goal_);
  int count = 0;
  queue[count++] = uint16_t(Level::cell(stop.x, stop.y));
  away_[queue[0]] = 0;
  for (int i = 0; i < count; i++)
    for (const int step : kNeighbours) {
      const int next = queue[i] + step;
      if (away_[next] == kNoWay && level_.free(next)) {
        away_[next] = uint8_t(away_[queue[i]] + 1);
        queue[count++] = uint16_t(next);
      }
    }
  searches_++;
}

// A move along x, then along y, each one only when there is room for the four corners of the body; whether it went.
template<typename Open> bool Game::move_(float &x, float &y, float dx, float dy, const Open &open) {
  const auto fits = [&](float u, float v) {
    return open(u - kHalf, v - kHalf) && open(u + kHalf, v - kHalf) && open(u - kHalf, v + kHalf) &&
           open(u + kHalf, v + kHalf);
  };
  bool went = false;
  if (fits(x + dx, y)) {
    x += dx;
    went = std::fabs(dx) > 0.004f;
  }
  if (fits(x, y + dy)) {
    y += dy;
    went |= std::fabs(dy) > 0.004f;
  }
  return went;
}

void Game::tell_(What what, float x, float y, float z, float size) {
  if (event_count_ == kMostEvents) {  // the oldest one makes room
    std::copy(events_ + 1, events_ + event_count_, events_);
    event_count_--;
  }
  events_[event_count_++] = {what, x, y, z, size, at_};
}

void Game::shoot_(const Shot &shot) {
  if (shot_count_ < kMostShots)
    shots_[shot_count_++] = shot;
}

// A barrel next to a demon that dies blows up, and takes the others with it.
void Game::wound_(Foe &foe, float strength) {
  if (foe.dead)
    return;
  foe.strength -= strength;
  foe.hit = at_;
  if (foe.strength > 0)
    return;
  foe.dead = at_;
  kills_++;
  for (int i = 0; i < keg_count(); i++) {
    Keg &keg = kegs_[i];
    if (keg.gone || square(keg.x - foe.x, keg.y - foe.y) >= 1.7f * 1.7f)
      continue;
    keg.gone = at_;
    tell_(What::BLAST, keg.x, keg.y, ground(keg.x, keg.y) + 0.4f, 1.5f);
    for (int j = 0; j < foe_count(); j++)
      if (square(keg.x - foes_[j].x, keg.y - foes_[j].y) < 2.2f * 2.2f)
        wound_(foes_[j], 90);
  }
}

void Game::suffer_(int strength) {
  hurt_ = at_;
  const int held = std::min(shield_, strength >> 1);
  shield_ -= held;
  life_ = std::max(9, life_ - (strength - held));
}

// The eyes: on the demon that is the nearest and asks for the least turn, else on the way.
void Game::look_around_(int room_ahead) {
  const bool inside = room() == room_ahead;
  float least = 1e9f;
  alone_ = true;
  target_ = -1;
  for (int i = 0; i < foe_count(); i++) {
    Foe &foe = foes_[i];
    foe.seen = false;
    if (foe.dead || foe.room != room_ahead)
      continue;
    foe.seen = sees_(foe.x, foe.y);
    alone_ &= !inside && !foe.seen;
    if (!foe.seen)
      continue;
    const float dx = foe.x - x_, dy = foe.y - y_;
    const float far = length(dx, dy), bearing = direction(dx, dy);
    const float score = far + std::fabs(around(bearing - angle_)) * (1.5f / fx::kUnits);
    if (score < least) {
      least = score;
      target_ = i;
      bearing_ = bearing;
      distance_ = far;
    }
  }
  if (target_ >= 0) {
    saw_ = at_;
  } else {
    const Level::Stop *stop = &level_.stop(goal_);
    if (square(float(stop->x) + 0.5f - x_, float(stop->y) + 0.5f - y_) <= 0.9f * 0.9f && goal_ + 1 < Level::kStops)
      stop++;
    bearing_ = direction(float(stop->x) + 0.5f - x_, float(stop->y) + 0.5f - y_);
  }
  turning_ = around(bearing_ - angle_);
  angle_ = around(angle_ + std::clamp(turning_ * 0.2f, -kTurnMost, kTurnMost));
  cos_ = fx::wave(angle_ + 64);
  sin_ = fx::wave(angle_);
}

// The feet: from cell to cell on the way, slower in a fight, where he steps aside and keeps his distance.
void Game::walk_(float late) {
  const int here = here_();
  int next = here;
  for (const int step : kNeighbours)
    if (away_[here + step] < away_[next])
      next = here + step;
  const float to_x = float(next % kSide) + 0.5f - x_, to_y = float(next / kSide) + 0.5f - y_;
  const float leg = length(to_x, to_y);
  const Level::Stop &stop = level_.stop(goal_);
  const bool there = square(float(stop.x) + 0.5f - x_, float(stop.y) + 0.5f - y_) < 0.35f * 0.35f;
  const bool busy = !alone_ && at_ - saw_ < 45;
  const float pace = 0.062f + 0.012f * std::min(2.0f, late);
  float dx = 0, dy = 0;
  if (leg > 0.02f && !(busy && goal_ % 4 == 3)) {  // he does not leave a room before its demons
    const float part = std::min(leg, busy ? pace * 0.5f : pace) / leg;
    dx = to_x * part;
    dy = to_y * part;
  }
  if (target_ >= 0) {
    if (--side_left_ < 0) {
      side_ = -side_;
      side_left_ = 24 + fx::below(rng_, 30);
    }
    dx -= sin_ * 0.03f * float(side_);
    dy += cos_ * 0.03f * float(side_);
    if (distance_ < 1.8f) {
      dx -= cos_ * 0.04f;
      dy -= sin_ * 0.04f;
    }
  }
  const bool went = move_(x_, y_, dx, dy, [&](float x, float y) { return level_.free(cell_(x, y)); });
  if (went)
    walked_ += length(dx, dy);
  stuck_ = went || target_ >= 0 ? 0 : stuck_ + 1;
  if (stuck_ > 12) {  // held by a corner
    x_ += std::clamp(to_x, -0.05f, 0.05f);
    y_ += std::clamp(to_y, -0.05f, 0.05f);
    pushed_++;
  }
  if (there && !(busy && goal_ % 4 >= 1)) {
    if (goal_ == Level::kStops - 1) {
      done_ = at_;
    } else {
      goal_++;
      find_way_();
    }
  }
  eye_ += (ground(x_, y_) + kEye - eye_) * 0.25f;
}

void Game::pick_up_() {
  for (int i = 0; i < find_count(); i++) {
    Find &find = finds_[i];
    if (find.taken || square(find.x - x_, find.y - y_) >= 0.6f * 0.6f)
      continue;
    find.taken = pleased_ = at_;
    if (find.room == 1)
      life_ = std::min(100, life_ + 45);
    else if (find.room == 2)
      shells_ = std::min(99, shells_ + 40);
    else
      shield_ = 100;
    next_gun_ = find.room == 2 ? LAUNCHER : CHAINGUN;  // each one comes with a weapon
    if (next_gun_ != gun_)
      swap_ = kSwap;
  }
  if (swap_ > 0 && --swap_ == kSwap / 2)
    gun_ = next_gun_;
  if (loading_ > 0)
    loading_--;
}

void Game::fire_(float late) {
  if (target_ < 0 || loading_ > 0 || swap_ > 0 || std::fabs(turning_) >= kAimed)
    return;
  Foe &foe = foes_[target_];
  const float dx = foe.x - x_, dy = foe.y - y_, far = length(dx, dy), force = 1 + late * 0.7f;
  const float under = ground(foe.x, foe.y);
  const auto puff = [&](float wide, float low) {
    const float x = foe.x + scatter(rng_, wide);
    const float y = foe.y + scatter(rng_, wide);
    const float z = under + low + float(fx::below(rng_, 50)) / 100;
    tell_(What::PUFF, x, y, z);
  };
  fired_ = at_;
  rounds_[gun_]++;
  shells_ = std::max(1, shells_ - 1);
  switch (gun_) {
    case SHOTGUN:
      loading_ = 25;
      for (int i = 0; i < 5; i++)
        puff(0.5f, 0.35f);
      wound_(foe, float(62 + fx::below(rng_, 30)) * force * (far > 5 ? 0.7f : 1.0f));
      break;
    case CHAINGUN:
      loading_ = 3;
      puff(0.4f, 0.3f);
      wound_(foe, float(11 + fx::below(rng_, 8)) * force);
      break;
    case LAUNCHER: {
      loading_ = 30;
      const float half = kRocket / 2 / std::max(far, 0.1f);
      shoot_({x_ + cos_ * 0.4f, y_ + sin_ * 0.4f, eye_ - 0.16f, dx * half, dy * half, force, at_, true});
      break;
    }
  }
}

// What flies, half a step at a time: rockets, and the fire of the demons.
void Game::fly_() {
  int left = 0;
  for (int i = 0; i < shot_count_; i++) {
    Shot shot = shots_[i];
    bool gone = false;
    for (int half = 0; half < 2 && !gone; half++) {
      shot.x += shot.go_x;
      shot.y += shot.go_y;
      const bool wall = level_.solid(cell_(shot.x, shot.y));
      const float speed = (shot.ours ? kRocket : kFire) / 2;
      const float back = 0.2f / speed;  // out of the wall it met
      if (shot.ours) {
        gone = wall;
        for (int j = 0; j < foe_count() && !gone; j++)
          gone = !foes_[j].dead && square(foes_[j].x - shot.x, foes_[j].y - shot.y) < 0.45f * 0.45f;
        if (!gone)
          continue;
        tell_(What::BLAST, shot.x - shot.go_x * back, shot.y - shot.go_y * back, shot.z, 1.2f);
        for (int j = 0; j < foe_count(); j++) {
          const float far = square(foes_[j].x - shot.x, foes_[j].y - shot.y);
          if (!foes_[j].dead && far < 1.8f * 1.8f)
            wound_(foes_[j], (120 - std::sqrt(far) * 40) * shot.force);
        }
      } else if (square(shot.x - x_, shot.y - y_) < 0.3f * 0.3f) {
        gone = true;
        suffer_(8 + fx::below(rng_, 9));
      } else if (wall) {
        gone = true;
        tell_(What::SPARK, shot.x - shot.go_x * back, shot.y - shot.go_y * back, shot.z);
      }
    }
    if (!gone && at_ - shot.at < kShotLasts)
      shots_[left++] = shot;
  }
  shot_count_ = left;
  int old = 0;
  while (old < event_count_ && at_ - events_[old].at >= kRemembered)
    old++;
  std::copy(events_ + old, events_ + event_count_, events_);
  event_count_ -= old;
}

// A demon that is awake: it strikes, or comes nearer.
void Game::act_(Foe &foe) {
  const Nature &nature = kNatures[foe.kind];
  const float dx = x_ - foe.x, dy = y_ - foe.y, far = std::max(length(dx, dy), 0.05f);
  const float ahead_x = dx / far, ahead_y = dy / far;
  const int striking = at_ - foe.struck;
  if (striking < kStrike) {
    if (striking != 9)
      return;
    if (nature.fires == 0) {
      if (far < 1.7f)
        suffer_(7 + fx::below(rng_, 8));
      return;
    }
    for (int i = 0; i < nature.fires; i++) {
      constexpr float kSpread = 0.24f * fx::kUnits;
      const float turn = (float(i) - float(nature.fires - 1) / 2) * kSpread;
      const float c = fx::wave(turn + 64) * kFire / 2, s = fx::wave(turn) * kFire / 2;
      shoot_({foe.x + ahead_x * 0.4f, foe.y + ahead_y * 0.4f, ground(foe.x, foe.y) + 0.6f, ahead_x * c - ahead_y * s,
              ahead_y * c + ahead_x * s, 0, at_, false});
    }
    return;
  }
  if (at_ - foe.hit < 3 && foe.kind != LORD)
    return;
  if (--foe.wait < 0 && foe.seen && far < (nature.fires ? 11.0f : 1.5f)) {
    foe.struck = at_;
    foe.wait = nature.rest + fx::below(rng_, 40);
    return;
  }
  if (far <= nature.near)
    return;
  const int here = cell_(foe.x, foe.y);
  const float under = level_.floor(here).height;
  const bool flies = nature.height > 0;
  const auto open = [&](float x, float y) {
    const int there = cell_(x, y);
    if (there == here)
      return true;
    if (level_.solid(there))
      return false;
    const Level::Flat &floor = level_.floor(there);
    return flies || (std::fabs(floor.height - under) < 0.42f && floor.ground != Level::Ground::POOL);
  };
  const float sway =
      flies ? 0.03f * fx::wave(float(at_ * 5) + foe.x * 90) : 0.012f * fx::wave(float(at_ * 2) + foe.y * 70);
  move_(foe.x, foe.y, ahead_x * nature.pace - ahead_y * sway, ahead_y * nature.pace + ahead_x * sway, open);
  foe.walked++;
}

void Game::step() {
  if (!done_) {
    const int room_ahead = level_.stop(goal_).room;
    const float late = float(std::max(0, at_ - (kStart + kRoomTakes * room_ahead))) / 90;
    look_around_(room_ahead);
    walk_(late);
    pick_up_();
    fire_(late);
    fly_();
    for (int i = 0; i < foe_count(); i++)
      if (!alone_ && !foes_[i].dead && foes_[i].room == room_ahead)
        act_(foes_[i]);
  }
  at_++;
}

}  // namespace demons
}  // namespace megazillo
