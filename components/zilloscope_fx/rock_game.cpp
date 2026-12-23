#include "hot.h"  // first: -O2 in a -Os firmware
#include "rock_game.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace zilloscope {
namespace fx {

namespace {

constexpr int kHits[3] = {1, 3, 7};  // shots a rock needs, its fragments included
constexpr int kPoints[3] = {100, 50, 20};
constexpr int kTurn = 8;  // of a ship per step, 256 per turn
constexpr float kThrust = 0.075f, kDrag = 0.991f, kTop = 1.7f;
constexpr float kShotSpeed = 3.3f;
constexpr int kShotLife = 34;
constexpr float kNever = 1e9f;

// From one angle to another by the shorter way, -128..127.
int turn_between(int from, int to) { return ((to - from + 128) & 255) - 128; }
// About how many steps a ship takes to turn from a direction to another, from their dot product: the chord between them.
float turn_time(float dot) { return std::sqrt(std::max(0.0f, 2 - 2 * dot)) * (46.0f / kTurn); }
float length(float x, float y) { return std::sqrt(x * x + y * y); }

}  // namespace

void RockGame::reset(const Rules &rules, uint32_t seed) {
  rules_ = rules;
  rules_.ships = std::clamp(rules.ships, 1, kMaxShips);
  rng_.seed(seed);
  step_ = last_entry_ = 0;
  ids_ = 0;
  rock_count_ = shot_count_ = burst_count_ = hazard_count_ = 0;
  saucer_ = Saucer{};
  ring_ = Ring{0, 0, -1};
  const float w = float(rules_.width), h = float(rules_.height);
  for (int i = 0; i < rules_.ships; i++) {
    Ship &ship = ships_[i];
    ship = Ship{};
    const bool alone = rules_.ships == 1;
    ship.x = ship.home = w * (alone ? 0.5f : 0.36f + 0.28f * float(i));
    ship.y = h * (alone ? 0.5f : 0.3f + 0.4f * float(i));
    ship.alive = true;
    ship.safe = kIntro + 30;
    ship.cruise = kIntro + 10;
    ship.target = -1;
    ship.lives = 3;
    ship.jumps = 1;
  }
  camera_[0] = ships_[0].x;
  camera_[1] = ships_[0].y;
  visits_[0] = 250 + below(rng_, 130);
  visits_[1] = 720 + below(rng_, 170);
  for (int i = 0; i < rules_.rocks; i++)
    enter_(i % 2 ? 1 : -1);
}

void RockGame::add_rock_(int size, float x, float y, float vx, float vy, int tint, bool entering) {
  if (rock_count_ >= kMaxRocks)
    return;
  Rock &rock = rocks_[rock_count_++];
  rock.x = x;
  rock.y = y;
  rock.vx = vx;
  rock.vy = vy;
  rock.shape = uint8_t(rng_.below(4));
  rock.angle = float(rng_.below(256));
  rock.spin = rangef(rng_, -1.6f, 1.6f) * (1.6f - float(size) * 0.4f);
  rock.pending = 0;
  rock.id = ++ids_;
  rock.size = uint8_t(size);
  rock.tint = uint8_t(tint);
  rock.entering = entering;
}

// A large rock from outside: over an edge of the world, or as far as it can be from a camera.
void RockGame::enter_(int side) {
  const float w = float(rules_.width), h = float(rules_.height), r = kRadius[2], s = float(side);
  const int along = below(rng_, 100);
  const float speed = rangef(rng_, 0.24f, 0.42f) * rules_.pace;
  const float slope = rangef(rng_, -0.75f, 0.75f);
  const int tint = below(rng_, 3);
  const float place = float(below(rng_, 100)) / 100;
  const float v = speed / std::sqrt(1 + slope * slope);
  last_entry_ = step_;
  if (camera_on_()) {
    const float ahead = step_ ? 10.0f : 20 + float(along) * 0.7f;
    add_rock_(2, wrapf(ships_[0].x + w / 2 + s * ahead, w), wrapf(ships_[0].y + (place - 0.5f) * h, h), s * v, slope * v,
              tint, false);
  } else if (along < 62) {  // from the left or the right
    add_rock_(2, side < 0 ? 3 - r : w + r - 3, h * (0.12f + 0.76f * place), -s * v, slope * v, tint, true);
  } else {  // from the top or the bottom, clear of the middle
    const float x = w * (0.06f + 0.24f * place);
    add_rock_(2, side < 0 ? x : w - x, side < 0 ? 3 - r : h + r - 3, slope * v, -s * v * 0.8f, tint, true);
  }
}

int RockGame::hits_left_() const {
  int n = 0;
  for (int i = 0; i < rock_count_; i++)
    n += kHits[rocks_[i].size];
  return n;
}

void RockGame::burst_(Kind kind, float x, float y, float vx, float vy, int size, int tint) {
  const uint32_t seed = rng_.next();
  bursts_[burst_count_++ % kBursts] = {kind, uint8_t(size), uint8_t(tint), int16_t(step_), x, y, vx, vy, seed};
}

// A rock breaks, pushed by (kx, ky): two fragments, or dust alone for a small one and for the ring (whole).
void RockGame::smash_(int index, int owner, float kx, float ky, bool whole) {
  const Rock rock = rocks_[index];
  std::copy(rocks_ + index + 1, rocks_ + rock_count_, rocks_ + index);
  rock_count_--;
  if (owner >= 0)
    ships_[owner].score += kPoints[rock.size];
  burst_(Kind::ROCK, rock.x, rock.y, rock.vx + kx * 0.1f, rock.vy + ky * 0.1f, rock.size, rock.tint);
  if (whole || rock.size == 0)
    return;
  const float quick = (rock.size == 1 ? 1.4f : 1.0f) * rules_.pace;
  const int angle = below(rng_, 256);
  const float one = rangef(rng_, 0.3f, 0.52f) * quick;
  const float two = rangef(rng_, 0.3f, 0.52f) * quick;
  const float c = icos(angle), s = isin(angle), off = kRadius[rock.size] * 0.45f;
  const float vx = rock.vx * 0.7f + kx * 0.03f, vy = rock.vy * 0.7f + ky * 0.03f;
  add_rock_(rock.size - 1, rock.x + c * off, rock.y + s * off, vx + c * one, vy + s * one, rock.tint, rock.entering);
  add_rock_(rock.size - 1, rock.x - c * off, rock.y - s * off, vx - c * two, vy - s * two, rock.tint, rock.entering);
}

void RockGame::move_rocks_() {
  const float w = float(rules_.width), h = float(rules_.height);
  for (int i = 0; i < rock_count_; i++) {
    Rock &rock = rocks_[i];
    rock.x += rock.vx;
    rock.y += rock.vy;
    rock.angle += rock.spin;
    const float r = kRadius[rock.size];
    if (rock.entering) {
      const bool inside = rock.x >= r && rock.x <= w - r && rock.y >= r && rock.y <= h - r;
      const bool missed = rock.x < -r - 2 || rock.x > w + r + 2 || rock.y < -r - 2 || rock.y > h + r + 2;
      if (!inside && !missed)
        continue;
      rock.entering = false;
    }
    rock.x = wrapf(rock.x, w);
    rock.y = wrapf(rock.y, h);
  }
}

// ---- the autopilot ----

// What a ship must not touch, and where it will be at each look.
void RockGame::look_at_hazards_() {
  const float w = float(rules_.width), h = float(rules_.height);
  hazard_count_ = 0;
  if (step_ >= kRing)
    return;  // nothing harms it any more
  const auto add = [&](float x, float y, float vx, float vy, float reach, int rock) {
    Hazard &hazard = hazards_[hazard_count_++];
    hazard.reach = reach;
    hazard.rock = rock;
    for (int k = 0; k < kLooks; k++) {
      const float t = float((k + 1) * kEvery);
      hazard.x[k] = wrapf(x + vx * t, w);
      hazard.y[k] = wrapf(y + vy * t, h);
    }
  };
  for (int i = 0; i < rock_count_; i++) {
    const Rock &rock = rocks_[i];
    add(rock.x, rock.y, rock.vx, rock.vy, kRadius[rock.size] * 0.9f + 2.4f, i);
  }
  if (saucer_.here)
    add(saucer_.x, saucer_.y, saucer_.vx, saucer_.vy, 7, -1);
  for (int i = 0; i < shot_count_; i++)
    if (shots_[i].owner < 0)
      add(shots_[i].x, shots_[i].y, shots_[i].vx, shots_[i].vy, 3, -1);
}

// A ship's path if it turns to `heading` then burns for `burn` steps (0: it coasts): the room it keeps around it, 14
// at most. Given up as soon as the room is under `enough`.
RockGame::Look RockGame::look_ahead_(const Ship &ship, int heading, int burn, float enough) const {
  const float w = float(rules_.width), h = float(rules_.height), tx = icos(heading) * kThrust, ty = isin(heading) * kThrust;
  float x = ship.x, y = ship.y, vx = ship.vx, vy = ship.vy;
  int angle = ship.angle;
  Look look = {14, kHorizon, -1};
  for (int k = 0; k < kLooks; k++) {
    for (int n = 0; n < kEvery; n++) {
      if (burn > 0) {
        const int d = turn_between(angle, heading);
        angle += std::clamp(d, -kTurn, kTurn);
        if (d > -kTurn && d < kTurn) {
          vx += tx;
          vy += ty;
          burn--;
        }
      }
      vx *= kDrag;
      vy *= kDrag;
      x += vx;
      y += vy;
    }
    const float px = wrapf(x, w), py = wrapf(y, h);
    for (int i = 0; i < hazard_count_; i++) {
      const Hazard &hazard = hazards_[i];
      const float near = hazard.reach + look.room;
      const float dy = wrap_(hazard.y[k] - py, h);
      if (dy > near || dy < -near)
        continue;
      const float dx = wrap_(hazard.x[k] - px, w), square = dx * dx + dy * dy;
      if (square >= near * near)
        continue;
      look = {std::sqrt(square) - hazard.reach, (k + 1) * kEvery, i};
      if (look.room < enough)
        return look;
    }
  }
  return look;
}

// Where to point to hit something that moves: a direction of length 1, the shot's flight time and distance.
bool RockGame::lead_(const Ship &ship, float x, float y, float vx, float vy, bool wrapped, Lead &out) const {
  const float dx = wrapped ? across(x - ship.x) : x - ship.x, dy = wrapped ? down(y - ship.y) : y - ship.y;
  const float wx = vx - ship.vx, wy = vy - ship.vy;
  const float a = kShotSpeed * kShotSpeed - wx * wx - wy * wy, b = dx * wx + dy * wy, c = dx * dx + dy * dy;
  if (a < 1)
    return false;
  out.time = (b + std::sqrt(b * b + a * c)) / a;
  const float ax = dx + wx * out.time, ay = dy + wy * out.time;
  out.distance = std::max(0.01f, length(ax, ay));
  out.x = ax / out.distance;
  out.y = ay / out.distance;
  return true;
}

// One step of turn towards a direction, without an arctangent.
void RockGame::turn_to_(Ship &ship, float x, float y) {
  const float c = icos(ship.angle), s = isin(ship.angle), side = c * y - s * x;
  const int by = c * x + s * y > 0 ? std::min(kTurn, round_js(std::fabs(side) * 41)) : kTurn;
  ship.angle = (ship.angle + (side > 0 ? by : -by)) & 255;
}

// Every fourth step: is the way clear? Else the manoeuvre that keeps the most room, or a small rock to shoot in time,
// or hyperspace. A ship that hardly moves any more takes a burn too: a still ship is dull.
void RockGame::think_(Ship &ship, int index) {
  const Look now = look_ahead_(ship, ship.heading, ship.burn, -9);
  const bool danger = now.room < 1.8f;
  bool fight = false;
  if (danger && !ship.burn && now.who >= 0 && hazards_[now.who].rock >= 0) {
    const Rock &rock = rocks_[hazards_[now.who].rock];
    Lead lead;
    if (rock.size == 0 && lead_(ship, rock.x, rock.y, rock.vx, rock.vy, !rock.entering, lead)) {
      const float dot = icos(ship.angle) * lead.x + isin(ship.angle) * lead.y;
      fight = turn_time(dot) + lead.time + 6 < float(now.at);
      if (fight)
        ship.target = rock.id;
    }
  }
  const bool cruise = !ship.burn && !danger && step_ >= ship.cruise && ship.vx * ship.vx + ship.vy * ship.vy < 0.16f;
  if ((!danger || fight) && !cruise)
    return;
  const int from = below(rng_, 16);
  float best = danger ? now.room + 1 : -kNever;
  for (int k = 0; k < 16; k++) {
    const int heading = (from + k * 5) % 16 * 16, burn = cruise ? 14 : k % 2 ? 9 : 16;
    const float turn = float(std::abs(turn_between(ship.angle, heading))) / 40;
    // Cruising: rather along the display, which is wide.
    const float liked = cruise ? std::fabs(icos(heading)) * 3 - turn : -turn;
    const Look look = look_ahead_(ship, heading, burn, best - liked);
    const float value = std::min(look.room, cruise ? 9.0f : 14.0f) + liked;
    if (value > best) {
      best = value;
      ship.heading = heading;
      ship.burn = burn;
    }
  }
  if (cruise)
    ship.cruise = step_ + 40 + below(rng_, 50);
  if (danger && best < -0.5f && now.at < 14 && ship.jumps > 0) {
    ship.jumps--;
    ship.alive = false;
    ship.jumped = true;
    ship.back = step_ + 16;
    ship.burn = 0;
    ship.target = -1;
    burst_(Kind::JUMP, ship.x, ship.y, 0, 0, 0, index);
  }
}

void RockGame::fire_(const Ship &ship, int index, int bend) {
  if (shot_count_ >= kMaxShots)
    return;
  const float c = icos(ship.angle + bend), s = isin(ship.angle + bend);
  shots_[shot_count_++] = {wrapf(ship.x + c * 5, float(rules_.width)), wrapf(ship.y + s * 5, float(rules_.height)),
                           ship.vx + c * kShotSpeed, ship.vy + s * kShotSpeed, step_ + kShotLife, step_, int8_t(index)};
}

void RockGame::pilot_(Ship &ship, int index) {
  ship.burning = false;
  if (step_ % 4 == index) {
    look_at_hazards_();
    think_(ship, index);
    if (!ship.alive)
      return;
  }
  // What to shoot: the quickest to turn to and to reach, with a preference for the last choice, and not what the
  // other ship aims at.
  const float c = icos(ship.angle), s = isin(ship.angle);
  const int other = rules_.ships > 1 ? ships_[1 - index].target : -1;
  float cost = kNever, soonest = kNever, aim_x = 0, aim_y = 0;
  int target = -1;
  int *in_sight = nullptr;
  const auto consider = [&](const Lead &lead, float radius, int id, float extra, int &pending) {
    if (lead.time > kShotLife + 26)
      return;
    const float dot = c * lead.x + s * lead.y, miss = std::fabs(c * lead.y - s * lead.x) * lead.distance;
    const bool waiting = step_ < pending;
    if (!waiting && dot > 0 && lead.time < kShotLife - 1 && miss < radius * 0.8f && lead.time < soonest) {
      soonest = lead.time;
      in_sight = &pending;
    }
    const float v = lead.time + turn_time(dot) + extra - (id == ship.target ? 5.0f : 0.0f) + (id == other ? 25.0f : 0.0f) +
                    (waiting ? 30.0f : 0.0f) + (lead.time > kShotLife ? 20.0f : 0.0f);
    if (v < cost) {
      cost = v;
      target = id;
      aim_x = lead.x;
      aim_y = lead.y;
    }
  };
  Lead lead;
  for (int i = 0; i < rock_count_; i++) {
    Rock &rock = rocks_[i];
    if (lead_(ship, rock.x, rock.y, rock.vx, rock.vy, !rock.entering, lead))
      consider(lead, kRadius[rock.size], rock.id, rock.entering ? 12 : 0, rock.pending);
  }
  if (saucer_.here && step_ - saucer_.born > 80 &&  // let it be seen first
      lead_(ship, saucer_.x, saucer_.y, saucer_.vx, saucer_.vy, camera_on_(), lead))
    consider(lead, 4.5f, 0, -4, saucer_.pending);
  if (ship.burn) {
    const int d = turn_between(ship.angle, ship.heading);
    ship.angle = (ship.angle + std::clamp(d, -kTurn, kTurn)) & 255;
    if (d > -kTurn && d < kTurn) {
      ship.burning = true;
      ship.vx += icos(ship.angle) * kThrust;
      ship.vy += isin(ship.angle) * kThrust;
      ship.burn--;
    }
  } else if (target >= 0) {
    ship.target = target;
    turn_to_(ship, aim_x, aim_y);
  }
  if (!in_sight || step_ < ship.cool)
    return;
  int flying = 0;
  for (int i = 0; i < shot_count_; i++)
    flying += shots_[i].owner == index;
  const bool triple = step_ < ship.triple;
  if (flying >= (triple ? 9 : 4))
    return;
  fire_(ship, index, 0);
  if (triple) {
    fire_(ship, index, 9);
    fire_(ship, index, -9);
  }
  ship.cool = step_ + 6;
  *in_sight = step_ + int(soonest) + 3;
}

// The clearest place on screen to appear at, rather near the middle.
void RockGame::place_(Ship &ship) {
  constexpr int kColumns = 10, kRows = 4;
  const float w = float(rules_.width), h = float(rules_.height);
  const float across_w = camera_on_() ? float(rules_.view_width) * 0.78f : w;
  const float down_h = camera_on_() ? float(rules_.view_height) * 0.78f : h;
  const float left = camera_on_() ? ship.x - across_w / 2 : 0.0f, top = camera_on_() ? ship.y - down_h / 2 : 0.0f;
  const float shift_x = (float(below(rng_, 12)) / 12 - 0.5f) * across_w / kColumns;
  const float shift_y = (float(below(rng_, 8)) / 8 - 0.5f) * down_h / kRows;
  float best = -kNever, best_x = ship.x, best_y = ship.y;
  for (int j = 0; j < kRows; j++)
    for (int i = 0; i < kColumns; i++) {
      const float x = wrapf(left + across_w * (float(i) + 0.5f) / kColumns + shift_x, w);
      const float y = wrapf(top + down_h * (float(j) + 0.5f) / kRows + shift_y, h);
      float room = 26;
      for (int k = 0; k < rock_count_; k++) {
        const Rock &rock = rocks_[k];
        for (int t = 0; t <= 30; t += 30) {
          const float dx = across(wrapf(rock.x + rock.vx * float(t), w) - x);
          const float dy = down(wrapf(rock.y + rock.vy * float(t), h) - y);
          room = std::min(room, length(dx, dy) - kRadius[rock.size]);
        }
      }
      room -= std::fabs(float(i) - 4.5f) * 0.8f;
      if (room > best) {
        best = room;
        best_x = x;
        best_y = y;
      }
    }
  ship.x = best_x;
  ship.y = best_y;
}

void RockGame::kill_(Ship &ship, int index) {
  burst_(Kind::SHIP, ship.x, ship.y, ship.vx, ship.vy, ship.angle, index);
  ship.alive = ship.jumped = ship.burning = false;
  ship.back = step_ + 48;
  ship.burn = ship.triple = 0;
  ship.target = -1;
  ship.lives--;
}

void RockGame::fly_(Ship &ship, int index) {
  const float w = float(rules_.width), h = float(rules_.height);
  if (step_ < kIntro) {  // in from the left, slowing down
    const float u = 1 - float(step_) / kIntro;
    ship.x = ship.home - u * u * std::min(130.0f, w / 2 + 20) * (index ? 1.3f : 1.0f);
    ship.vx = 0.2f;
    ship.burning = step_ < kIntro - 12;
    return;
  }
  if (!ship.alive) {
    ship.burning = false;
    if (step_ < ship.back || step_ >= kOutro + 30)
      return;
    place_(ship);
    ship.alive = true;
    ship.safe = step_ + (ship.jumped ? 14 : 55);
    ship.vx = ship.vy = 0;
    ship.cruise = step_ + 30;
    burst_(Kind::JUMP, ship.x, ship.y, 0, 0, 1, index);
    return;
  }
  if (step_ >= kOutro) {  // off to the next wave
    turn_to_(ship, 1, 0);
    ship.vy *= 0.94f;
    ship.burning = step_ >= kOutro + 14;
    if (ship.burning)
      ship.vx += 0.17f;
    ship.x += ship.vx;
    ship.y += ship.vy;
    if (!camera_on_())  // whole on screen, not astride an edge
      ship.y += (std::clamp(ship.y, 8.0f, h - 8) - ship.y) * 0.1f;
    return;
  }
  pilot_(ship, index);
  if (!ship.alive)
    return;
  const float v = length(ship.vx, ship.vy), slow = v > kTop ? kDrag * kTop / v : kDrag;
  ship.vx *= slow;
  ship.vy *= slow;
  ship.x = wrapf(ship.x + ship.vx, w);
  ship.y = wrapf(ship.y + ship.vy, h);
  if (step_ < ship.safe || step_ >= kRing)
    return;
  for (int i = rock_count_ - 1; i >= 0; i--) {
    const Rock &rock = rocks_[i];
    const float r = kRadius[rock.size] * 0.88f + 2.2f;
    const float dx = rock.entering ? rock.x - ship.x : across(rock.x - ship.x);
    const float dy = rock.entering ? rock.y - ship.y : down(rock.y - ship.y);
    if (dx * dx + dy * dy < r * r) {
      smash_(i, index, ship.vx, ship.vy, false);
      kill_(ship, index);
      return;
    }
  }
  if (saucer_.here && step_ - saucer_.born > 30) {
    const float dx = to_saucer_(ship.x), dy = down(saucer_.y - ship.y);
    if (dx * dx + dy * dy < 40) {
      end_saucer_(index);
      kill_(ship, index);
    }
  }
}

// ---- the saucer ----

void RockGame::end_saucer_(int owner) {
  burst_(Kind::SAUCER, saucer_.x, saucer_.y, saucer_.vx, saucer_.vy, 1, 0);
  if (owner >= 0) {
    ships_[owner].score += 200;
    if (rules_.bonus)
      ships_[owner].triple = step_ + 260;
  }
  saucer_.here = false;
}

void RockGame::fly_saucer_() {
  const float w = float(rules_.width), h = float(rules_.height);
  if (!saucer_.here) {
    if (step_ != visits_[0] && step_ != visits_[1])
      return;
    const bool right = rng_.below(2) != 0;
    const float place = float(below(rng_, 100)) / 100;
    saucer_ = Saucer{};
    saucer_.here = true;
    saucer_.born = step_;
    saucer_.fire = step_ + 45;
    saucer_.vx = right ? 0.72f : -0.72f;
    if (camera_on_()) {  // from beyond the view
      const float away = float(rules_.view_width) / 2 + 16;
      saucer_.x = wrapf(ships_[0].x + (right ? -away : away), w);
      saucer_.y = wrapf(ships_[0].y + (place - 0.5f) * float(rules_.view_height) * 0.7f, h);
    } else {
      saucer_.x = right ? -7 : w + 7;
      saucer_.y = 12 + place * (h - 24);
    }
    return;
  }
  const int age = step_ - saucer_.born;
  if (age % 22 == 21) {  // a zigzag, away from the rocks
    float best = -kNever, vy = 0;
    const int from = below(rng_, 3);
    for (int k = 0; k < 3; k++) {
      const float v = float((from + k) % 3 - 1) * 0.5f;
      float room = 12;
      for (int i = 0; i < rock_count_; i++) {
        const Rock &rock = rocks_[i];
        for (int n = 6; n <= 36; n += 6) {
          const float t = float(n);
          const float dx = across(wrapf(rock.x + (rock.vx - saucer_.vx) * t - saucer_.x, w));
          const float dy = down(wrapf(rock.y + (rock.vy - v) * t - saucer_.y, h));
          room = std::min(room, length(dx, dy) - kRadius[rock.size] - 5);
        }
      }
      if (room > best) {
        best = room;
        vy = v;
      }
    }
    saucer_.vy = vy;
  }
  saucer_.x += saucer_.vx;
  saucer_.y += saucer_.vy;
  if (camera_on_()) {
    saucer_.x = wrapf(saucer_.x, w);
    saucer_.y = wrapf(saucer_.y, h);
  } else if (saucer_.y < 7 || saucer_.y > h - 7) {
    saucer_.vy = saucer_.y < 7 ? 0.4f : -0.4f;
    saucer_.y = std::clamp(saucer_.y, 7.0f, h - 7);
  }
  if (step_ >= saucer_.fire) {
    saucer_.fire = step_ + 36;
    const Ship &ship = ships_[rng_.below(uint32_t(rules_.ships))];
    const float off = rangef(rng_, -0.3f, 0.3f);
    if (ship.alive && shot_count_ < kMaxShots) {
      const float dx = across(ship.x - saucer_.x), dy = down(ship.y - saucer_.y), n = std::max(0.01f, length(dx, dy));
      const float ux = (dx - off * dy) / n, uy = (dy + off * dx) / n;
      shots_[shot_count_++] = {wrapf(saucer_.x + ux * 5, w), wrapf(saucer_.y + uy * 5, h), ux * 1.7f, uy * 1.7f,
                               step_ + 48, step_, -1};
    }
  }
  if (camera_on_() ? age > 330 : saucer_.vx > 0 ? saucer_.x > w + 8 : saucer_.x < -8) {
    saucer_.here = false;
    return;
  }
  if (age < 90)
    return;  // it comes in over the rocks
  for (int i = rock_count_ - 1; i >= 0; i--) {
    const float dx = -to_saucer_(rocks_[i].x), dy = down(rocks_[i].y - saucer_.y), r = kRadius[rocks_[i].size] + 3;
    if (dx * dx + dy * dy < r * r) {
      smash_(i, -1, 0, 0, false);
      end_saucer_(-1);
      return;
    }
  }
}

// ---- the shots, the ring, the camera ----

bool RockGame::hit_(Shot &shot) {
  for (int i = rock_count_ - 1; i >= 0; i--) {
    const Rock &rock = rocks_[i];
    const float r = kRadius[rock.size] + 0.3f;
    const float dx = rock.entering ? rock.x - shot.x : across(rock.x - shot.x);
    const float dy = rock.entering ? rock.y - shot.y : down(rock.y - shot.y);
    if (dx * dx + dy * dy < r * r) {
      smash_(i, shot.owner, shot.vx, shot.vy, false);
      return true;
    }
  }
  if (shot.owner >= 0) {
    if (!saucer_.here || step_ - saucer_.born <= 50)
      return false;
    const float dx = to_saucer_(shot.x), dy = down(saucer_.y - shot.y);
    if (dx * dx >= 30 || dy * dy >= 12)
      return false;
    end_saucer_(shot.owner);
    return true;
  }
  for (int i = 0; i < rules_.ships; i++) {
    Ship &ship = ships_[i];
    const float dx = across(ship.x - shot.x), dy = down(ship.y - shot.y);
    if (ship.alive && step_ >= ship.safe && step_ < kRing && dx * dx + dy * dy < 9) {
      kill_(ship, i);
      return true;
    }
  }
  return false;
}

// By half steps: a small rock is hardly wider than a step.
void RockGame::move_shots_() {
  const float w = float(rules_.width), h = float(rules_.height);
  int kept = 0;
  for (int i = 0; i < shot_count_; i++) {
    Shot shot = shots_[i];
    bool gone = step_ >= shot.end;
    for (int half = 0; half < 2 && !gone; half++) {
      shot.x = wrapf(shot.x + shot.vx / 2, w);
      shot.y = wrapf(shot.y + shot.vy / 2, h);
      gone = hit_(shot);
    }
    if (!gone)
      shots_[kept++] = shot;
  }
  shot_count_ = kept;
}

void RockGame::move_ring_() {
  if (step_ >= kRing && ring_.step < 0) {
    for (int i = 0; i < rules_.ships && ring_.step < 0; i++)
      if (ships_[i].alive)
        ring_ = {ships_[i].x, ships_[i].y, step_};
    if (ring_.step < 0)
      ships_[0].back = step_;  // hit just before the end: back at once
  }
  if (ring_.step < 0)
    return;
  const float reach = ring_radius();
  for (int i = rock_count_ - 1; i >= 0; i--) {
    const float dx = across(wrapf(rocks_[i].x, float(rules_.width)) - ring_.x);
    const float dy = down(wrapf(rocks_[i].y, float(rules_.height)) - ring_.y);
    if (dx * dx + dy * dy < reach * reach)
      smash_(i, 0, dx * 0.05f, dy * 0.05f, true);
  }
  if (saucer_.here)
    end_saucer_(-1);
}

void RockGame::move_camera_() {
  if (!camera_on_())
    return;
  if (step_ >= kOutro) {
    camera_[0] += 0.6f;
    return;
  }
  const float w = float(rules_.width), h = float(rules_.height);
  const Ship &ship = ships_[0];
  camera_[0] += across(wrapf(ship.x + ship.vx * 14 - camera_[0], w)) * 0.07f;
  camera_[1] += down(wrapf(ship.y + ship.vy * 8 - camera_[1], h)) * 0.07f;
}

void RockGame::step() {
  if (step_ >= kSlot)
    return;
  if (step_ > kIntro && step_ < kLastRock && step_ - last_entry_ > 40 && hits_left_() < rules_.mass)
    enter_(rng_.below(2) ? 1 : -1);
  move_rocks_();
  if (step_ < kRing)
    fly_saucer_();
  for (int i = 0; i < rules_.ships; i++)
    fly_(ships_[i], i);
  move_shots_();
  move_ring_();
  move_camera_();
  step_++;
}

}  // namespace fx
}  // namespace zilloscope
