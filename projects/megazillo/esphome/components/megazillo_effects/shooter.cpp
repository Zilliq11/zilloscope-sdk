#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "shooter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../zilloscope/types.h"
#include "cycles.h"
#include "pen.h"
#include "shooter_art.h"
#include "shooter_bosses.h"

namespace megazillo {

using namespace zilloscope;
using namespace shooter;
using Raid = ShooterRaid;
using Kind = Raid::Kind;
using Gift = Raid::Gift;
using Bolt = Raid::Bolt;
using Blast = Raid::Blast;
using BossBody = shooter::Boss;

namespace {

constexpr int kWidth = Pen::kWidth, kRows = Pen::kHeight;

// ---- what the drawings say ----

constexpr Drawing kDroneBody = drawing(kDrone), kCapsuleBody = drawing(kCapsule), kHeadBody = drawing(kHead),
                  kRingBody = drawing(kRing), kTurretBody = drawing(kTurret), kMineBody = drawing(kMine),
                  kCarrierBody = drawing(kCarrier);
// From the middle of the ship: the row of its gun, its nose, then the pod's left and right.
constexpr float kGunY = float(kShipGunRow - kShip[0].h / 2);
constexpr float kNose = float(kShip[0].w / 2), kPodLeft = kNose + 2, kPodRight = kPodLeft + float(kPod[0].w);
constexpr float kPodX = (kPodLeft + kPodRight) / 2;

// Half the size of an enemy, its strength, its points.
struct Nature {
  float w, h, strength;
  int points;
};
constexpr Nature nature(const Drawing &body, float strength, int points, int trim = 0) {
  return {float(body.w / 2 - trim), float(body.h / 2), strength, points};
}
constexpr Nature kNatures[] = {  // in the order of Kind
    nature(kWasp[0], 1, 100, 1),  // but the tip of its flame
    nature(kDisc[0], 2, 150),  nature(kHeadBody, 3, 300),    nature(kRingBody, 1, 50), nature(kTurretBody, 3, 200),
    nature(kMineBody, 2, 120), nature(kCarrierBody, 9, 500), {4, 2, 1, 50},  // the missile, drawn by the code
};
const Nature &nature_of(Kind kind) { return kNatures[int(kind)]; }

}  // namespace

// ======================= a raid =======================

void Raid::begin(uint32_t seed, uint32_t number, int world) {
  rng_ = rng_of(seed, number, 11);
  number_ = number;
  world_ = world != kTour ? world : int((number + hash32(seed, 5) % 4) % 4);
  at_ = 0;
  raise_(floor_, 2);
  raise_(roof_, roofed() ? 1 : -99);
  ship_ = {-30, 32, 0, 60, 0};
  boss_ = {};
  lost_ = score_ = pod_ = drones_ = shots_fired_ = 0;
  charge_ = shake_ = 0;
  foe_count_ = shot_count_ = ball_count_ = burst_count_ = drop_count_ = 0;
  weapon_ = fx::below(rng_, 3);
  write_();
}

// Heights in pixels, smooth between 16 draws.
void Raid::raise_(uint8_t *heights, int low) {
  int knots[16];
  for (int &knot : knots)
    knot = low + fx::below(rng_, 6);
  for (int x = 0; x < kGround; x++) {
    const int from = knots[x >> 4], to = knots[((x >> 4) + 1) & 15];
    const float t = fx::smoothstep(float(x & 15) / 16);
    heights[x] = uint8_t(std::max(0, fx::round_js(float(from) + float(to - from) * t)));
  }
}

// Keeps the events in the order of their times, those of a same time in the order they are written.
void Raid::write_(const Event &event) {
  if (event_count_ == kEvents)
    return;
  int i = event_count_++;
  for (; i > 0 && events_[i - 1].at > event.at; i--)
    events_[i] = events_[i - 1];
  events_[i] = event;
}

// A wave of enemies from `at`; returns the steps until the next one.
int Raid::wave_(int kind, int at) {
  switch (kind) {
    case 0: {  // wasps in line
      const int y0 = rng_.range(20, 44);
      const int wide = rng_.range(6, 15);
      const int phase = fx::below(rng_, 256);
      for (int i = 0; i < 6; i++)
        write_({at + i * 8, Kind::WASP, Gift::NONE, false, float(y0), float(wide), float(phase)});
      break;
    }
    case 1:  // two lines of them, above and below
      for (int i = 0; i < 4; i++) {
        write_({at + i * 9, Kind::WASP, Gift::NONE, false, 14, 4, 0});
        write_({at + i * 9 + 4, Kind::WASP, Gift::NONE, false, 49, 4, 128});
      }
      break;
    case 2:
      for (int i = 0; i < 5; i++)
        write_({at + i * 13, Kind::DISC, Gift::NONE, false, 32, 16, float(i * 60)});
      break;
    case 3: {  // a chain
      const int wide = rng_.range(12, 18);
      const int phase = fx::below(rng_, 256);
      for (int i = 0; i < 8; i++)
        write_({at + i * 5, i ? Kind::RING : Kind::HEAD, Gift::NONE, false, 32, float(wide), float(phase)});
      break;
    }
    case 4:
      for (int i = 0; i < 6; i++) {
        const int y0 = 13 + (i * 23 + fx::below(rng_, 9)) % 40;
        const int phase = fx::below(rng_, 256);
        write_({at + i * 12, Kind::MINE, Gift::NONE, false, float(y0), 3, float(phase)});
      }
      break;
    default:
      for (int i = 0; i < 4; i++)
        write_({at + i * 22, Kind::TURRET, Gift::NONE, (i & 1) && roofed(), 0, 0, 0});
      return 46;
  }
  return 68 + fx::below(rng_, 18);
}

void Raid::write_() {
  event_count_ = next_ = 0;
  write_({kWaves + 10, Kind::CARRIER, Gift::POD, false, 30, 4, 0});
  write_({kWaves + 330, Kind::CARRIER, Gift::DRONES, false, 28, 4, 0});
  int last = -1;
  for (int at = kWaves + 55; at < kWarning - 105;) {
    int kind = fx::below(rng_, 6);
    if (kind == last)
      kind = (kind + 1) % 6;
    last = kind;
    at += wave_(kind, at);
  }
}

Raid::Point Raid::drone_(int i, int flown) const {
  const Point &then = trail_[std::max(0, flown + 1 - kTrail) % kTrail];
  return {then.x - 6, i ? std::clamp(then.y + 15, 6.0f, 59.0f) : std::clamp(then.y - 13, 5.0f, 58.0f)};
}

Raid::Point Raid::aim(float x, float y) const {
  const float dx = ship_.x - x, dy = ship_.y - y, d = std::sqrt(dx * dx + dy * dy);
  return d > 0 ? Point{dx / d, dy / d} : Point{0, 0};
}

void Raid::burst_(float x, float y, float size, Blast kind) {
  if (burst_count_ == kBursts) {  // the oldest makes room
    std::copy(bursts_ + 1, bursts_ + kBursts, bursts_);
    burst_count_--;
  }
  bursts_[burst_count_++] = {x, y, size, kind, at_, rng_.next()};
}

void Raid::shoot_(float x, float y, float vx, float vy, Bolt kind, float hurt) {
  if (shot_count_ < kShots)
    shots_[shot_count_++] = {kind, false, x, y, vx, vy, y, hurt, at_, ++shots_fired_};
}

void Raid::ball_(float x, float y, float angle, float speed, bool heavy) {
  if (ball_count_ < kBalls)
    balls_[ball_count_++] = {x, y, fx::wave(angle + 64) * speed, fx::wave(angle) * speed, heavy, false};
}

void Raid::aimed_ball_(float x, float y, float speed) {
  const Point way = aim(x, y);
  if (ball_count_ < kBalls)
    balls_[ball_count_++] = {x, y, way.x * speed, way.y * speed, false, false};
}

void Raid::missile_(float x, float y) {
  if (foe_count_ < kFoes)
    foes_[foe_count_++] = {Kind::MISSILE, Gift::NONE, false, false, x, y, 0, 0, nature_of(Kind::MISSILE).strength,
                           0, 0, 0, at_, -9, 0, 0, -99};
}

void Raid::hurt_(Foe &foe, float much) {
  foe.hp -= much;
  foe.hit = at_;
  if (foe.hp > 0)
    return;
  foe.gone = true;
  score_ += nature_of(foe.kind).points;
  burst_(foe.x, foe.y, foe.kind == Kind::CARRIER ? 13 : foe.kind == Kind::RING ? 5 : 7);
  if (foe.gift != Gift::NONE && drop_count_ < kDrops)
    drops_[drop_count_++] = {foe.x, foe.y, foe.gift, false};
}

bool Raid::touches_(float x, float y, float w, float h) const {
  return !ship_.dead && at_ > ship_.safe && at_ < kKill && std::fabs(x - ship_.x) < w &&
         std::fabs(y - ship_.y - 1) < h;
}

void Raid::crash_() {
  if (ship_.dead || at_ < ship_.safe)
    return;
  ship_.dead = at_;
  lost_++;
  burst_(ship_.x, ship_.y, 15);
  shake_ = 3;
  ball_count_ = 0;
}

// Tries five ways to go for the next 24 steps, and takes the safest of those that bring the ship in line with a target.
void Raid::pilot_() {
  constexpr int kWays = 5, kReach = 24;
  constexpr float kFar = 13;  // nothing farther to the left or to the right matters
  const Ship &s = ship_;
  float goal = 32, seen = 1e9f;
  for (int i = 0; i < foe_count_; i++) {
    const Foe &foe = foes_[i];
    if (foe.x <= s.x + 14 || foe.x >= 188)
      continue;
    const float away = foe.x + std::fabs(foe.y - s.y) * 0.8f - (foe.gift != Gift::NONE ? 40.0f : 0.0f);
    if (away < seen) {
      seen = away;
      goal = foe.y;
    }
  }
  for (int i = 0; i < drop_count_; i++)
    if (drops_[i].x < 130)
      goal = drops_[i].y;
  if (boss_.here)
    goal = boss_.eye_y;

  float speeds[kWays], costs[kWays], places[kReach / 2 + 1][kWays], weights[kReach / 2 + 1];
  for (int i = 0; i < kWays; i++) {
    const float v = speeds[i] = float(i - 2) * 1.35f;
    costs[i] = std::fabs(std::clamp(s.y + v * 9, 10.0f, 54.0f) - goal) * 0.5f + std::fabs(v - s.vy) * 0.6f;
    for (int k = 1; k <= kReach / 2; k++)
      places[k][i] = std::clamp(s.y + v * float(std::min(k * 2, 12)), 9.0f, 55.0f);
  }
  for (int k = 1; k <= kReach / 2; k++)
    weights[k] = 30 / float(k * 2 + 4);
  // What is in the way: at each instant it is near the ship's column, what it costs each way.
  const auto avoid = [&](float x, float y, float vx, float vy, float w, float reach, float fear) {
    const float near = kFar + w, first = x - s.x, last = first + vx * float(kReach);
    if ((first >= near && last >= near) || (first <= -near && last <= -near))
      return;
    for (int k = 1; k <= kReach / 2; k++) {
      if (std::fabs(first + vx * float(k * 2)) >= near)
        continue;
      const float then = y + vy * float(k * 2);
      for (int i = 0; i < kWays; i++) {
        const float off = std::fabs(then - places[k][i]);
        if (off < reach)
          costs[i] += weights[k] * (fear - off);
      }
    }
  };
  for (int i = 0; i < ball_count_; i++)
    avoid(balls_[i].x, balls_[i].y, balls_[i].vx, balls_[i].vy, 0, 8, 10);
  for (int i = 0; i < foe_count_; i++) {
    const Foe &foe = foes_[i];
    const Nature &nature = nature_of(foe.kind);
    avoid(foe.x, foe.y, foe.vx, foe.vy, nature.w, nature.h + 6, nature.h + 9);
  }
  float best = 1e9f, to = 0;
  for (int i = 0; i < kWays; i++) {
    if (boss_.here && boss_.beams)
      for (const float beam : boss_.beam_y) {
        const float off = std::fabs(places[kReach / 2][i] - beam);
        if (off < 11)
          costs[i] += (12 - off) * 14;
      }
    const float y = s.y + speeds[i] * 9;
    if (y < 11)
      costs[i] += (11 - y) * 5;
    if (y > 53)
      costs[i] += (y - 53) * 5;
    if (costs[i] < best) {
      best = costs[i];
      to = speeds[i];
    }
  }
  if (at_ > kLast && boss_.here)  // the last shot: straight to the eye
    to = std::clamp((boss_.eye_y - s.y) * 0.3f, -2.7f, 2.7f);
  ship_.vy += (to - ship_.vy) * 0.38f;
  ship_.y = std::clamp(ship_.y + ship_.vy, 9.0f, 55.0f);
}

void Raid::fly_() {
  Ship &s = ship_;
  if (s.dead) {
    if (at_ - s.dead == 42)
      s = {-18, 32, 0, at_ + 80, 0};
    return;
  }
  const float rest = boss_.here ? 20.0f : 34 + fx::wave(float(at_) * 0.9f) * 9;
  if (at_ < kGone + 6)
    s.x += std::clamp(rest - s.x, -0.8f, 2.6f);
  else
    s.x += float(at_ - kGone) * 0.16f;
  if (at_ < kGone)
    pilot_();
  else
    s.y += (32 - s.y) * 0.05f;
}

void Raid::fire_() {
  const Ship &s = ship_;
  const float y = s.y + kGunY;
  const bool free = !s.dead && s.x > 8 && at_ < kGone;
  charge_ = 0;
  if (at_ >= kLast) {  // the last shot
    if (at_ < kKill - 6)
      charge_ = float(at_ - kLast) / float(kKill - 6 - kLast);
    return;
  }
  if (!free)
    return;
  const int beat = at_ % 150;
  if (beat == 149)
    shoot_(s.x + kPodRight, y, 6.5f, 0, Bolt::BIG, 7);
  else if (beat > 96)
    charge_ = float(beat - 96) / 53;
  else if (at_ % 6 == 0)
    shoot_(s.x + kNose, y, 6.5f, 0, Bolt::SHOT, 1);
  if (pod_ && at_ % 11 == 0) {
    if (weapon_ == 0) {
      shoot_(s.x + kPodRight, y, 4.6f, 0, Bolt::RING, 2);
    } else if (weapon_ == 1) {
      shoot_(s.x + kPodRight - 2, y, 4.8f, 1, Bolt::WAVE, 1);
      shoot_(s.x + kPodRight - 2, y, 4.8f, -1, Bolt::WAVE, 1);
    } else {
      for (const float v : {-1.5f, 0.0f, 1.5f})
        shoot_(s.x + kPodRight - 2, y, 5, v, Bolt::FAN, 1);
    }
  }
  if (drones_ && at_ % 8 == 4)
    for (int i = 0; i < 2; i++) {
      const Point place = drone_(i, at_);
      shoot_(place.x + 4, place.y, 6.5f, 0, Bolt::DOT, 0.5f);
    }
}

void Raid::move_shots_() {
  for (int i = 0; i < shot_count_; i++) {
    Shot &shot = shots_[i];
    shot.x += shot.vx;
    if (shot.kind == Bolt::WAVE)
      shot.y = shot.y0 + fx::isin((at_ - shot.born) * 14) * 11 * shot.vy;
    else
      shot.y += shot.vy;
    if (shot.x > 200 || shot.y < 2 || shot.y > 62) {
      shot.gone = true;
      continue;
    }
    const bool big = shot.kind == Bolt::BIG, through = big || shot.kind == Bolt::RING;
    const float w = big ? 13 : 4, h = big ? 5 : through ? 4 : 1;
    for (int j = 0; j < foe_count_ && !shot.gone; j++) {
      Foe &foe = foes_[j];
      if (foe.gone || foe.x > 194)
        continue;
      const Nature &nature = nature_of(foe.kind);
      if (std::fabs(foe.x - shot.x) > nature.w + w || std::fabs(foe.y - shot.y) > nature.h + h)
        continue;
      if (through) {
        if (foe.by == shot.number && at_ - foe.by_at < 4)
          continue;
        foe.by = shot.number;
        foe.by_at = at_;
      } else {
        shot.gone = true;
      }
      hurt_(foe, shot.hurt);
      if (foe.hp > 0)
        burst_(shot.x + 2, shot.y, 1.5f, Blast::SPARK);
    }
    if (!boss_.here || boss_.dead || shot.gone)
      continue;
    const float dx = shot.x - boss_.eye_x, dy = shot.y - boss_.eye_y;
    if (std::fabs(dx) < 7 && std::fabs(dy) < 8) {
      const bool open = boss_.open > 0.5f;
      if (open) {
        boss_.hp = std::max(0.08f, boss_.hp - shot.hurt * 0.02f);  // the last shot is for the end
        boss_.hit = at_;
        score_ += 10;
      }
      shot.gone = true;
      burst_(shot.x, shot.y, open ? 3 : 1.5f, open ? Blast::FIRE : Blast::SPARK);
    } else if (dx > 4) {  // on its armour
      shot.gone = true;
      burst_(shot.x, shot.y, 1.5f, Blast::SPARK);
    }
  }
}

void Raid::move_foes_() {
  for (int i = 0; i < foe_count_; i++) {
    Foe &foe = foes_[i];
    const int age = at_ - foe.born;
    const float a = float(age), x = foe.x, y = foe.y;
    switch (foe.kind) {
      case Kind::WASP:
        foe.x = 200 - a * 2.1f;
        foe.y = foe.y0 + fx::wave(a * 6 + foe.phase) * foe.wide;
        break;
      case Kind::DISC:
        foe.x = 200 - a * 1.5f;
        foe.y = foe.y0 + fx::wave(a * 2.4f + foe.phase) * foe.wide;
        break;
      case Kind::HEAD:
      case Kind::RING:
        foe.x = 200 - a * 1.35f + fx::wave(a * 1.9f) * 9;
        foe.y = foe.y0 + fx::wave(a * 2.9f + foe.phase) * foe.wide;
        break;
      case Kind::MINE:
        foe.x = 200 - a * 0.95f;
        foe.y = foe.y0 + fx::wave(a * 2 + foe.phase) * foe.wide;
        break;
      case Kind::CARRIER:
        foe.x = age < 60 ? 206 - 0.9f * a : 152 - (a - 60) * 0.45f;
        foe.y = foe.y0 + fx::wave(a * 1.7f) * foe.wide;
        break;
      case Kind::TURRET: {  // it goes with the ground
        foe.x = 200 - a * kScroll;
        const int column = fx::round_js(200 + float(foe.born) * kScroll);
        foe.y = foe.up ? float(roof_height(column) + 3) : float(kRows - floor_height(column) - 4);
        break;
      }
      case Kind::MISSILE:
        foe.y += std::clamp(aim(foe.x, foe.y).y, -0.6f, 0.6f);
        foe.x -= 1.4f + a * 0.03f;
        break;
    }
    if (age > 0) {
      foe.vx = foe.x - x;
      foe.vy = foe.y - y;
    }
    if (foe.x < -16)
      foe.gone = true;
    if (foe.x > 70 && foe.x < 185 && !ship_.dead) {
      if (foe.kind == Kind::TURRET && (age + foe.lag) % 52 == 0)
        aimed_ball_(foe.x, foe.y + (foe.up ? 3.0f : -3.0f), 1.9f);
      if ((foe.kind == Kind::WASP || foe.kind == Kind::HEAD) && (age + foe.lag) % 74 == 0)
        aimed_ball_(foe.x - 6, foe.y, 1.9f);
      if (foe.kind == Kind::CARRIER && age % 60 == 40)
        for (const float v : {-16.0f, 0.0f, 16.0f})
          ball_(foe.x - 12, foe.y, 128 + v, 1.6f);
    }
    const Nature &nature = nature_of(foe.kind);
    if (!foe.gone && touches_(foe.x, foe.y, nature.w + 7, nature.h + 2)) {
      hurt_(foe, 5);
      crash_();
    }
  }
}

void Raid::move_boss_() {
  if (at_ < kBossComes)
    return;
  if (at_ >= kGone) {
    boss_.here = false;
    return;
  }
  const BossBody &body = kBosses[world_];
  Raid::Boss &b = boss_;
  if (!b.here) {
    b = {};
    b.here = true;
    b.hp = 1;
    b.hit = -9;
  }
  if (at_ < kKill) {
    const float come = fx::smoothstep(float(kBossComes), float(kReady), float(at_));
    const float rest = float(kWidth + body.beyond - body.body.w);
    b.x = rest + (1 - come) * (float(kWidth) - rest + 6);
    b.y = float(body.top) + fx::wave(float(at_ - kBossComes) * 1.3f) * float(body.way) * come;
  } else {  // it sinks
    b.x += 0.12f;
    b.y += 0.13f;
    b.dead = true;
  }
  b.eye_x = b.x + float(body.eye.x);
  b.eye_y = b.y + float(body.eye.y);
  const int beat = at_ < kReady ? 0 : (at_ - kReady) % 118;
  b.open = at_ < kReady  ? 0.0f
           : at_ > kLast ? 1.0f
                         : std::clamp(float(beat < 70 ? beat : 78 - beat) / 8, 0.0f, 1.0f);
  if (b.dead) {
    if (at_ == kKill) {
      shake_ = 7;
      burst_(b.eye_x, b.eye_y, 24, Blast::WAVE);
      ball_count_ = 0;
      for (int i = 0; i < foe_count_; i++) {
        foes_[i].gone = true;
        burst_(foes_[i].x, foes_[i].y, 7);
      }
      b.hp = 0;
      score_ += 10000;
    }
    if (at_ % 3 == 0 && at_ < kGone - 14) {
      const int x = 4 + fx::below(rng_, 60);
      const int y = fx::below(rng_, 48);
      const int size = 6 + fx::below(rng_, 9);
      burst_(b.x + float(x), b.y + float(y), float(size));
      shake_ = std::max(shake_, 2.5f);
    }
    if (at_ == kGone - 14) {
      burst_(b.x + 34, 32, 40, Blast::WAVE);
      for (int i = 0; i < 7; i++) {
        const int x = 6 + fx::below(rng_, 56);
        const int y = 8 + fx::below(rng_, 48);
        burst_(b.x + float(x), float(y), 14);
      }
      shake_ = 8;
    }
    return;
  }
  if (at_ < kReady || at_ > kLast - 16) {
    b.beams = 0;
    return;
  }
  const Point gun = {b.x + float(body.gun.x), b.y + float(body.gun.y)};
  const Point gun2 = {b.x + float(body.gun2.x), b.y + float(body.gun2.y)};
  switch (world_) {
    case BELT:
      if (beat == 80)
        b.beams = at_ + 26;
      if (beat < 70 && beat % 34 == 20)
        for (const float v : {-26.0f, -9.0f, 9.0f, 26.0f})
          ball_(b.eye_x - 5, b.eye_y, 128 + v, 1.7f);
      break;
    case HIVE:
      if (beat % 40 == 12)
        for (const int v : {-20, 0, 20}) {
          const int angle = 128 + v + fx::below(rng_, 9) - 4;
          ball_(gun.x, gun.y, float(angle), 1.8f);
        }
      if (beat == 84 || beat == 96)
        missile_(gun2.x, gun2.y);
      break;
    case CLOUDS:
      if (beat % 36 == 10)
        aimed_ball_(gun.x, gun.y, 2.1f);
      if (beat % 59 == 30)
        for (const float v : {-10.0f, 10.0f})
          missile_(gun2.x + 8, gun2.y + v);
      break;
    default: {
      const float quick = (at_ - kReady) / 118 % 2 ? 2.4f : 2.1f;
      if (beat > 78 && beat % 5 == 0) {
        const int angle = 124 + fx::below(rng_, 40);
        ball_(gun.x, gun.y, float(angle), quick, true);
      }
      if (beat < 70 && beat % 30 == 16)
        for (const float v : {-14.0f, 14.0f})
          ball_(b.eye_x - 5, b.eye_y, 128 + v, 1.8f);
      break;
    }
  }
  if (b.beams && at_ > b.beams + 14)
    b.beams = 0;
  if (!b.beams)
    return;
  b.beam_y[0] = gun.y;
  b.beam_y[1] = gun2.y;
  if (at_ > b.beams)
    for (const float y : b.beam_y)
      if (std::fabs(ship_.y + 1 - y) < 4 && !ship_.dead && at_ > ship_.safe)
        crash_();
}

void Raid::move_balls_() {
  for (int i = 0; i < ball_count_; i++) {  // none left after a crash
    Ball &ball = balls_[i];
    ball.x += ball.vx;
    ball.y += ball.vy;
    if (ball.heavy)
      ball.vy += 0.055f;
    if (ball.x < -4 || ball.x > 200 || ball.y < -8 || ball.y > 66)
      ball.gone = true;
    if (pod_ && !ship_.dead && std::fabs(ball.x - ship_.x - kPodX) < 6 && std::fabs(ball.y - ship_.y - kGunY) < 6) {
      ball.gone = true;  // the pod is a shield
      burst_(ball.x, ball.y, 1.5f, Blast::SPARK);
    } else if (touches_(ball.x, ball.y, 8, 3.4f)) {
      crash_();
    }
  }
}

void Raid::move_drops_() {
  for (int i = 0; i < drop_count_; i++) {
    Drop &drop = drops_[i];
    drop.x -= 0.9f;
    if (drop.x < -8)
      drop.gone = true;
    if (ship_.dead || std::fabs(drop.x - ship_.x) >= 17 || std::fabs(drop.y - ship_.y) >= 9)
      continue;
    drop.gone = true;
    (drop.gift == Gift::POD ? pod_ : drones_) = at_;
    score_ += 1000;
    burst_(ship_.x + 4, ship_.y, 14, Blast::GIFT);
  }
}

namespace {

template<typename T> void sweep(T *things, int &count) {
  count = int(std::remove_if(things, things + count, [](const T &thing) { return thing.gone; }) - things);
}

}  // namespace

void Raid::step() {
  for (; next_ < event_count_ && events_[next_].at <= at_; next_++) {
    const Event &e = events_[next_];
    const int lag = fx::below(rng_, 40);
    if (foe_count_ < kFoes)
      foes_[foe_count_++] = {e.kind, e.gift, e.up, false, 210, e.y0, 0, 0, nature_of(e.kind).strength,
                             e.y0, e.wide, e.phase, e.at, -9, lag, 0, -99};
  }
  fly_();
  trail_[at_ % kTrail] = {ship_.x, ship_.y};
  fire_();
  move_shots_();
  move_foes_();
  move_boss_();
  move_balls_();
  move_drops_();
  if (at_ == kWarning - 60 && !pod_)  // never without its pod in front of a boss
    pod_ = at_;
  sweep(shots_, shot_count_);
  sweep(foes_, foe_count_);
  sweep(balls_, ball_count_);
  sweep(drops_, drop_count_);
  const int now = at_;
  burst_count_ = int(std::remove_if(bursts_, bursts_ + burst_count_, [now](const Burst &b) { return now - b.at >= 46; }) -
                     bursts_);
  shake_ *= 0.86f;
  at_++;
}

// ======================= the drawing =======================

namespace {

constexpr Rgb kWhite(255, 255, 255);
constexpr Rgb kFire[6] = {{255, 255, 235}, {255, 232, 120}, {255, 164, 40}, {226, 78, 18}, {120, 34, 16}, {44, 24, 24}};

// ---- the colours of the letters ----

constexpr Inks kPlain = make_inks(kInks);
constexpr Inks kWorldInks[Raid::kWorlds] = {kPlain, change_inks(kPlain, kHiveInks), change_inks(kPlain, kCloudsInks),
                                            change_inks(kPlain, kFoundryInks)};
constexpr Inks kQueenPlain = change_inks(kPlain, kQueenInks);

// In shadows, what gives light keeps its colour (lamps, fire, embers); of the rest, the lightest is a little less dark.
enum class Tone : uint8_t { DARK, PALE, LIT };
constexpr Tone tone_of(Rgb c) {
  return c.r > 225 && c.b < 175 && c.g < 245 ? Tone::LIT : c.r + c.g + c.b > 550 ? Tone::PALE : Tone::DARK;
}
struct Tones {
  Tone of[128];
};
constexpr Tones make_tones(const Inks &inks) {
  Tones tones{};
  for (int i = 0; i < 128; i++)
    tones.of[i] = tone_of(inks.of[i]);
  return tones;
}
constexpr Tones kTones = make_tones(kPlain);

}  // namespace

struct ShooterEffect::Look {
  const Inks *ship, *enemies, *boss;
  const Rgb *dark, *pale;  // shadows: per row; nullptr in the style console

  Rgb shaded(Rgb c, int y) const {  // a colour the code draws with
    if (!dark || tone_of(c) == Tone::LIT)
      return c;
    return (tone_of(c) == Tone::PALE ? pale : dark)[y < 0 ? 0 : y < kRows ? y : kRows - 1];
  }
};

namespace {

// A drawing with its top left corner at (x, y), in its own colours.
void paint(Pen &pen, const Drawing &body, const Inks &inks, float x, float y) {
  pen.letters(body, pen::round(x), pen::round(y), false, [&](uint8_t *q, int key, int, int) { Pen::write(q, inks.of[key]); });
}
// The same by its middle, as the style shows it; `flash`: white, just hit.
template<typename Look>
void show(Pen &pen, const Drawing &body, const Inks &inks, const Look &look, float cx, float cy, bool flash = false,
          bool upside_down = false) {
  const int x = pen::round(cx - float(body.w) * 0.5f), y = pen::round(cy - float(body.h) * 0.5f);
  if (flash)
    pen.letters(body, x, y, upside_down, [](uint8_t *q, int, int, int) { Pen::write(q, kWhite); });
  else if (!look.dark)
    pen.letters(body, x, y, upside_down, [&](uint8_t *q, int key, int, int) { Pen::write(q, inks.of[key]); });
  else
    pen.letters(body, x, y, upside_down, [&](uint8_t *q, int key, int, int row) {
      const Tone tone = kTones.of[key];
      Pen::write(q, tone == Tone::LIT ? kPlain.of[key] : tone == Tone::PALE ? look.pale[row] : look.dark[row]);
    });
}

// A number for each thing of a place, for its details: cheap, and always the same.
uint32_t grain_of(int a, int b) { return lowbias32(uint32_t(a) * 0x9e3779b9u + uint32_t(b) * 0x85ebca6bu + 1); }
float part(uint32_t draw, int shift) { return float((draw >> shift) & 1023) / 1024; }  // ten bits of it, in [0, 1)

// Things along a layer that slides: draw(its column, its number), one every `period` pixels.
template<typename Draw> void layer(float off, int period, const Draw &draw) {
  for (int k = pen::floor(off / float(period)) - 1; float(k * period) - off < float(kWidth + period); k++)
    draw(pen::round(float(k * period) - off), k);
}

// How far the stars are drawn out, when the ship arrives and when it leaves.
float rush_of(int at) {
  const float in = float(std::max(0, 50 - at)), out = float(std::max(0, at - Raid::kGone));
  return in * in * 0.35f + out * out * 0.5f;
}

// The planet of the belt: its bands in the light, then in the half-light, its night, its two rings.
constexpr Rgb kPlanetTones[] = {{},           {196, 128, 92}, {172, 98, 78},   {140, 80, 76},  {112, 58, 66},
                                {56, 28, 48}, {22, 14, 32},   {170, 138, 120}, {120, 96, 100}};
constexpr int kPlanetX = 150, kPlanetY = 22;  // its middle when a raid begins

// The gears of the foundry: a turn in 1024 steps, and the part of the wheel a pixel is in.
enum Part : uint16_t { kHole = 0, kIron = 1 << 10, kTooth = 2 << 10, kSpoke = 3 << 10 };
constexpr int kSunGlow = 34, kSunRadius = 11, kSunY = 40;  // of the clouds
constexpr int kLightY = 30;                                // of the shadows
constexpr int kRoofAt = 8;                                 // the roof's rows in the ground's map

void set_sky(Rgb *sky, const std::vector<uint8_t> &gradient) {
  for (int y = 0; y < kRows; y++)
    sky[y] = Rgb(gradient[size_t(y) * 3], gradient[size_t(y) * 3 + 1], gradient[size_t(y) * 3 + 2]);
}

}  // namespace

ShooterEffect::ShooterEffect(const Params &params)
    : shadows_style_(param_text(params, "style", "console") == "shadows"),
      stay_(place_of(params, "world", {"belt", "hive", "clouds", "foundry"})), hud_(param_bool(params, "hud", true)),
      pace_(params) {}

void ShooterEffect::start(Canvas &, Rng &rng) {
  seed_ = rng.next();
  scenery_ = rng.next();
  begun_ = false;
  float speed = 22 * 0.07f, gone = 0;
  for (float &v : flung_) {
    v = gone;
    gone += speed;
    speed *= 0.93f;
  }
  back_.assign(size_t(kWidth) * kRows * 3, 0);
  if (shadows_style_) {
    hills_.assign(size_t(kHills) * kHillRows * kHillRows, Rgb());
    return;
  }
  ground_.assign(size_t(Raid::kGround) * kEdge, 0);
  paint_planet_();
  cut_gear_();
}

void ShooterEffect::begin_(uint32_t number) {
  begun_ = true;
  raid_.begin(seed_, number, stay_);
  back_sun_ = -1;
  const int world = raid_.world();
  if (!shadows_style_) {
    const Stop *s = kSkies[world];
    set_sky(sky_, fx::gradient({s[0], s[1], s[2], s[3]}, kRows));
    paint_ground_();
    return;
  }
  const Dusk &dusk = kDusks[world];
  set_sky(sky_, fx::gradient({dusk.sky[0], dusk.sky[1], dusk.sky[2]}, kRows));
  for (int y = 0; y < kRows; y++) {
    dark_[y] = pen::mixed(dusk.shade, sky_[y], 0.04f);
    pale_[y] = pen::mixed(dusk.shade, sky_[y], 0.42f);
  }
  for (int l = 0; l < kHills; l++) {  // paler when farther, and towards their feet
    const Rgb top = pen::mixed(sky_[40], dusk.shade, 0.25f + float(l) * 0.22f);
    for (int depth = 0; depth < kHillRows; depth++)
      for (int row = 0; row < kHillRows; row++)
        hills_[size_t((l * kHillRows + depth) * kHillRows + row)] =
            pen::mixed(top, sky_[kRows - kHillRows + row], float(depth) / 60);
  }
  for (int u = 0; u < Raid::kGround; u++) {  // blades of grass, and what hangs from the roof
    const uint32_t draw = grain_of(u, 3);
    floor_top_[u] = uint8_t(raid_.floor_height(u) + (draw % 5 == 0 ? 1 + int(draw >> 8 & 1) : 0));
    roof_top_[u] = uint8_t(raid_.roof_height(u) + ((draw >> 16) % 7 == 0 ? 2 : 0));
  }
}

// The planet and its rings, in a picture that slides whole.
void ShooterEffect::paint_planet_() {
  constexpr int kX = kPlanetWidth / 2, kY = kPlanetHeight / 2, kR2 = kPlanetRadius * kPlanetRadius;
  planet_.assign(size_t(kPlanetWidth) * kPlanetHeight, 0);
  for (int dy = -kPlanetRadius; dy <= kPlanetRadius; dy++)
    for (int dx = -kPlanetRadius; dx <= kPlanetRadius; dx++) {
      const int q = dx * dx + dy * dy;
      if (q > kR2)
        continue;
      const float round = std::sqrt(1 - float(q) / float(kR2));
      const float light = -float(dx + dy) * 0.6f / float(kPlanetRadius) + 0.4f * round + ((dx + dy) & 1 ? 0.06f : -0.06f);
      const bool band = fx::isin(int(float((kPlanetY + dy) * 17) + 10 * fx::isin((kPlanetX + dx) * 4))) > 0.3f;
      planet_[size_t((kY + dy) * kPlanetWidth + kX + dx)] =
          light > 0.35f ? (band ? 1 : 2) : light > 0 ? (band ? 3 : 4) : light > -0.4f ? 5 : 6;
    }
  for (int a = 0; a < 512; a++) {
    const float c = fx::wave(float(a) / 2 + 64), v = fx::wave(float(a) / 2);
    for (const int r : {25, 26, 28, 29}) {
      const float dx = c * float(r), dy = v * float(r) * 0.24f - c * 5;
      if (v > 0 || dx * dx + dy * dy > float(kR2))  // in front of the planet, or beside it
        planet_[size_t((kY + pen::round(dy)) * kPlanetWidth + kX + pen::round(dx))] = r > 27 ? 8 : 7;
    }
  }
}

// A gear: for each pixel its angle, 1024 to a turn, and the part of the wheel it is in.
void ShooterEffect::cut_gear_() {
  gear_.assign(size_t(kGearWidth) * kGearWidth, kHole);
  for (int dy = -kGearRadius; dy <= kGearRadius; dy++)
    for (int dx = -kGearRadius; dx <= kGearRadius; dx++) {
      const int q = dx * dx + dy * dy;
      if (q <= 4 || q >= kGearRadius * kGearRadius)
        continue;
      const Part part = q >= 15 * 15 ? kTooth : q > 10 * 10 || q < 5 * 5 ? kIron : kSpoke;
      // The angle in its quarter, by halves: on which side of each the pixel is
      int angle = 0;
      for (int bit = 128; bit; bit >>= 1) {
        const float a = float(angle + bit) / 4;
        if (float(std::abs(dy)) * fx::wave(a + 64) >= float(std::abs(dx)) * fx::wave(a))
          angle += bit;
      }
      if (dx < 0)
        angle = 512 - angle;
      if (dy < 0)
        angle = 1024 - angle;
      gear_[size_t((dy + kGearRadius) * kGearWidth + dx + kGearRadius)] = uint16_t((angle & 1023) | part);
    }
}

// The tones of the ground, from the edge inwards: each world has its grain.
void ShooterEffect::paint_ground_() {
  const int world = raid_.world();
  const auto grain = [world](int u, int k) -> float {
    switch (world) {
      case Raid::BELT: return float(int(grain_of(u >> 1, k >> 1) & 3) - 1);
      case Raid::HIVE: return fx::isin(u * 12 + k * 20) * 1.3f;
      case Raid::CLOUDS: return float(grain_of(u >> 2, k) & 1);
      default: return (u & 15) == 0 ? 5.0f : (u & 15) == 1 ? -2.0f : k == 2 ? 3.0f : 0.0f;  // plates
    }
  };
  for (int u = 0; u < Raid::kGround; u++)
    for (int k = 0; k < kRoofAt; k++) {
      uint8_t *column = &ground_[size_t(u) * kEdge];
      column[k] = uint8_t(k ? std::clamp(1 + pen::floor((float(k) + grain(u, k)) * 0.45f), 0, 4) : 0);
      column[kRoofAt + k] = uint8_t(std::clamp(2 + pen::floor((float(k) + grain(u, k + 40)) * 0.45f), 0, 4));
    }
}

// The sky with its sun at that column: painted again when the sun has moved, a pixel every second or two.
void ShooterEffect::paint_back_(int sun) {
  if (sun == back_sun_)
    return;
  back_sun_ = sun;
  Pen pen(back_.data());
  for (int y = 0; y < kRows; y++)
    pen.span(0, kWidth - 1, y, sky_[y]);
  if (shadows_style_) {
    const Dusk &dusk = kDusks[raid_.world()];
    pen.glow(float(sun), kLightY, float(dusk.radius) * 2.6f, dusk.light, 0.45f);
    pen.disc(float(sun), kLightY, float(dusk.radius), dusk.light);
  } else {
    pen.glow(float(sun), kSunY, kSunGlow, Rgb(255, 170, 90), 0.55f);
    pen.disc(float(sun), kSunY, kSunRadius, Rgb(255, 236, 190));
  }
}

// ---- the style console: four painted worlds ----

// Stars, a planet with its rings, rocks that slide.
void ShooterEffect::belt_(Pen &pen) const {
  constexpr Rgb kStars[3] = {{52, 60, 104}, {104, 112, 150}, {206, 214, 240}};
  constexpr float kDepths[3] = {0.12f, 0.3f, 0.6f};
  const int at = raid_.at();
  const float off = float(at) * Raid::kScroll, rush = rush_of(at);
  for (int i = 0; i < 70; i++) {
    const int near = i % 3;
    const uint32_t draw = hash32(scenery_ + raid_.number(), uint32_t(i), 7);
    const float x = fx::wrapf(float(draw % 1000) * 0.22f - off * kDepths[near] - rush * float(1 + near), 220) - 14;
    const float tail = std::min(30.0f, rush * 0.06f * float(1 + near));
    const int y = int(draw >> 10 & 63), left = pen::round(x);
    if (tail < 1) {
      pen.put(left, y, kStars[near]);
      continue;
    }
    for (int j = left, right = pen::round(x + tail); j <= right; j++)
      pen.add(j, y, kStars[near], 180);
  }
  const int x = pen::round(float(kPlanetX) - off * 0.03f) - kPlanetWidth / 2, y = kPlanetY - kPlanetHeight / 2;
  for (int j = 0; j < kPlanetHeight; j++) {
    const uint8_t *from = &planet_[size_t(j) * kPlanetWidth];
    uint8_t *q = pen.row(y + j) + x * 3;
    for (int i = 0; i < kPlanetWidth; i++, q += 3)
      if (from[i])
        Pen::write(q, kPlanetTones[from[i]]);
  }
  layer(off * 0.45f, 46, [&](int left, int k) {
    const uint32_t draw = hash32(scenery_, uint32_t(k), 3);
    const int cy = 8 + int(draw % 46), r = 2 + int(draw >> 8 & 3);
    Pen::rows_of_disc(float(left + int((draw >> 12) % 30)), float(cy), float(r), [&](int row, int from, int to) {
      pen.span(from, to, row, float(row) < float(cy) - float(r) * 0.3f ? Rgb(70, 74, 108) : Rgb(38, 40, 68));
    });
  });
}

// Ribs that breathe, cells that beat.
void ShooterEffect::hive_(Pen &pen) const {
  const int at = raid_.at();
  const float off = float(at) * Raid::kScroll;
  int ribs[8], count = 0;
  layer(off * 0.35f, 38, [&](int x, int) {
    if (count < 8)
      ribs[count++] = x;
  });
  for (int y = 0; y < kRows; y++) {
    const float light = 0.6f + 0.4f * fx::isin(y * 4 + at);
    const auto lit = [&](float k) {
      const Rgb c = pen::scaled(Rgb(70, 18, 52), k * light);
      return Rgb(uint8_t(sky_[y].r + c.r), uint8_t(sky_[y].g + c.g), uint8_t(sky_[y].b + c.b));
    };
    const Rgb front = lit(0.9f), side = lit(0.4f);
    const int bend = pen::round(12 * fx::isin(y * 2));
    for (int i = 0; i < count; i++) {
      pen.span(ribs[i] + bend, ribs[i] + bend + 2, y, front);
      pen.span(ribs[i] + bend + 3, ribs[i] + bend + 6, y, side);
    }
  }
  layer(off * 0.6f, 57, [&](int x, int k) {
    const int y = 14 + int(hash32(scenery_, uint32_t(k), 4) % 34), r = 4 + int(hash32(scenery_, uint32_t(k), 5) % 4);
    const float beat = 0.6f + 0.4f * fx::isin(at * 5 + k * 50);
    pen.glow(float(x), float(y), float(r) * 2.2f, Rgb(120, 30, 90), 0.7f * beat);
    const int slope = 256 / (r * r);
    Pen::rows_of_disc(float(x), float(y), float(r), [&](int row, int from, int to) {
      uint8_t *q = pen.row(row) + from * 3;
      for (int i = from; i <= to; i++, q += 3) {  // darker towards its edge
        const int far = ((i - x) * (i - x) + (row - y) * (row - y)) * slope;
        q[0] = uint8_t(210 - (120 * far >> 8));
        q[1] = uint8_t(90 - (70 * far >> 8));
        q[2] = uint8_t(130 - (60 * far >> 8));
      }
    });
    pen.put(x - 1, y - 2, Rgb(255, 210, 220));
  });
}

// Two banks of clouds in front of the sun (paint_back_).
void ShooterEffect::clouds_(Pen &pen) const {
  struct Bank {
    float rate;
    int base, bottom, gap;  // bottom: where the nearer bank hides it
    float size;
    Rgb shade, light;
  };
  constexpr Bank kBanks[2] = {{0.15f, 47, 56, 23, 6, {226, 120, 110}, {255, 176, 136}},
                              {0.4f, 54, kRows, 29, 8, {196, 104, 126}, {255, 192, 158}}};
  const float off = float(raid_.at()) * Raid::kScroll;
  for (const Bank &bank : kBanks) {
    layer(off * bank.rate, bank.gap, [&](int x, int k) {
      for (int i = 0; i < 4; i++) {
        const uint32_t draw = hash32(scenery_, uint32_t(k * 5 + i), uint32_t(bank.base));
        const float cx = float(x + i * 7), r = bank.size * (0.6f + float(draw % 100) / 170);
        const float cy = float(bank.base + int(draw >> 8 & 3)) - r * 0.4f;
        const int lit = pen::ceil(cx + r * 0.5f) - 1;  // the last column in the sun
        Pen::rows_of_disc(cx, cy, r, [&](int row, int from, int to) {
          if (row > bank.base + 1)
            return;
          if (float(row) < cy - r * 0.25f) {
            pen.span(from, std::min(to, lit), row, bank.light);
            from = std::max(from, lit + 1);
          }
          pen.span(from, to, row, bank.shade);
        });
      }
    });
    for (int y = bank.base + 2; y < bank.bottom; y++)
      pen.span(0, kWidth - 1, y,
               pen::mixed(bank.shade, Rgb(120, 70, 124), float(y - bank.base - 1) / float(kRows - bank.base) * 0.9f));
  }
}

// Gears, posts, embers.
void ShooterEffect::foundry_(Pen &pen) const {
  constexpr Rgb kGear(48, 24, 24);
  const int at = raid_.at();
  const float off = float(at) * Raid::kScroll;
  layer(off * 0.3f, 64, [&](int x, int k) {
    const int turned = at * 16 / 5 * (k & 1 ? 1 : -1);
    const int left = x + 30 - kGearRadius, top = 26 + int(hash32(scenery_, uint32_t(k), 6) % 18) - kGearRadius;
    const int first = std::max(0, -left), last = std::min(kGearWidth, kWidth - left);
    for (int j = std::max(0, -top); j < std::min(kGearWidth, kRows - top) && first < last; j++) {
      const uint16_t *from = &gear_[size_t(j) * kGearWidth];
      uint8_t *q = pen.row(top + j) + (left + first) * 3;
      for (int i = first; i < last; i++, q += 3) {
        const int part = from[i] & (3 << 10);
        if (part == kHole)
          continue;
        const int angle = from[i] + turned;
        if (part == kTooth && ((angle * 10) & 1023) - 1u >= 511u)
          continue;
        if (part == kSpoke && ((angle * 2 + 39) & 511) > 78)  // four of them
          continue;
        Pen::write(q, kGear);
      }
    }
  });
  layer(off * 0.55f, 41, [&](int x, int k) {
    const int y = hash32(scenery_, uint32_t(k), 8) % 2 ? 0 : 20;
    pen.rect(x, y, 5, 44, Rgb(30, 18, 22));
    pen.rect(x + 1, y, 1, 44, Rgb(92, 48, 36));
    pen.rect(x - 1, y + 12, 7, 3, Rgb(66, 38, 34));
  });
  for (int i = 0; i < 26; i++) {
    const uint32_t draw = hash32(scenery_, uint32_t(i), 9);
    const float up = fx::wrapf(float(at) * (0.5f + float(draw % 5) * 0.12f) + float(draw % 97), 60);
    const float x = fx::wrapf(float(draw % 200) - off * 0.7f + fx::isin(at * 2 + i * 30) * 4, 200);
    pen.add(pen::round(x), pen::round(60 - up), Rgb(255, 130, 30), int((1 - up / 60) * 256));
  }
}

void ShooterEffect::draw_ground_(Pen &pen) const {
  constexpr int kStride = kWidth * 3;
  const Rgb *tones = kGrounds[raid_.world()];
  const int off = int(float(raid_.at()) * Raid::kScroll);
  for (int x = 0; x < kWidth; x++) {
    const int u = (x + off) & (Raid::kGround - 1), floor = raid_.floor_height(u), roof = raid_.roof_height(u);
    const uint8_t *column = &ground_[size_t(u) * kEdge];
    uint8_t *q = pen.row(kRows - floor) + x * 3;
    for (int k = 0; k < floor; k++, q += kStride)
      Pen::write(q, tones[column[k]]);
    q = pen.row(0) + x * 3;
    for (int k = roof - 1; k >= 0; k--, q += kStride)
      Pen::write(q, tones[column[kRoofAt + k]]);
  }
  if (raid_.world() != Raid::FOUNDRY)
    return;
  const int at = raid_.at();
  for (int x = 0; x < kWidth; x++) {  // molten metal
    const float deep = 2 + fx::isin(x * 5 + at * 3) * 0.8f;
    for (int y = 0; float(y) < deep; y++)
      pen.put(x, kRows - 1 - y, float(y) > deep - 1.2f ? Rgb(255, 220, 110) : Rgb(240, 110, 20));
    pen.add(x, kRows - 4, Rgb(200, 70, 10), 128);
  }
}

void ShooterEffect::console_(Pen &pen) {
  const int at = raid_.at(), world = raid_.world();
  if (world == Raid::CLOUDS) {
    paint_back_(pen::round(60 - float(at) * Raid::kScroll * 0.02f));
    std::memcpy(pen.row(0), back_.data(), back_.size());
  } else {
    for (int y = 0; y < kRows; y++)
      pen.span(0, kWidth - 1, y, sky_[y]);
  }
  switch (world) {
    case Raid::BELT: belt_(pen); break;
    case Raid::HIVE: hive_(pen); break;
    case Raid::CLOUDS: clouds_(pen); break;
    default: foundry_(pen); break;
  }
  draw_ground_(pen);
  actors_(pen, {&kPlain, &kWorldInks[world], world == Raid::HIVE ? &kQueenPlain : &kPlain, nullptr, nullptr});
  overlay_(pen, Rgb(225, 232, 246));
  const int shift = pen::round(fx::isin(at * 97) * raid_.shake() * 0.5f);
  for (int y = 0; shift && y < kRows; y++) {  // the whole picture shakes, its edge drawn out
    uint8_t *row = pen.row(y);
    const int moved = std::abs(shift), kept = (kWidth - moved) * 3;
    const uint8_t *edge = shift > 0 ? row + (kWidth - 1) * 3 : row;
    const Rgb c(edge[0], edge[1], edge[2]);
    std::memmove(shift > 0 ? row : row + moved * 3, shift > 0 ? row + moved * 3 : row, size_t(kept));
    pen.span(shift > 0 ? kWidth - moved : 0, shift > 0 ? kWidth - 1 : moved - 1, y, c);
  }
}

// ---- the style shadows: everything against the light ----

// Three rows of hills, with towers in two worlds, then the ground: each column from its top, what is hidden left out.
void ShooterEffect::draw_hills_(Pen &pen) const {
  constexpr float kRates[kHills] = {0.12f, 0.28f, 0.55f}, kLong[kHills] = {1.6f, 2.3f, 3.4f},
                  kShort[kHills] = {4.1f, 6.3f, 8.2f};
  constexpr int kFirst = kRows - kHillRows, kStride = kWidth * 3;
  const int world = raid_.world();
  const float off = float(raid_.at()) * Raid::kScroll;
  const int ground = int(off);
  const Rgb shade = kDusks[world].shade;
  int towers[kHills], ends[kHills];  // per row of hills, the height of the tower here, 0 for none, and its last column
  for (int &end : ends)
    end = -1;
  for (int x = 0; x < kWidth; x++) {
    const int u = (x + ground) & (Raid::kGround - 1);
    int hidden = kRows - floor_top_[u];
    uint8_t *q = pen.row(hidden) + x * 3;
    for (int y = hidden; y < kRows; y++, q += kStride)
      Pen::write(q, shade);
    for (int l = kHills - 1; l >= 0; l--) {
      const float along = float(x) + off * kRates[l] + float(l * 77);
      float height = float(15 - l * 3) + fx::wave(along * kLong[l]) * 5 + fx::wave(along * kShort[l]) * 2.4f;
      if (world % 2) {
        if (x > ends[l]) {
          const int wide = 13 - l, number = pen::floor(along / float(wide));
          const uint32_t draw = hash32(scenery_ + uint32_t(world), uint32_t(number), uint32_t(l));
          towers[l] = draw % 3 == 0 ? 16 - l * 2 + int(draw % 11) : 0;
          ends[l] = x + pen::ceil(float((number + 1) * wide) - along) - 1;
        }
        height = std::max(height, float(towers[l]));
      }
      const int top = std::max(kFirst, pen::round(float(kRows) - height));
      const Rgb *tones = &hills_[size_t(l) * kHillRows * kHillRows + size_t(top - kFirst)];
      q = pen.row(top) + x * 3;
      for (int y = top; y < hidden; y++, q += kStride, tones += kHillRows + 1)  // one deeper, one row lower
        Pen::write(q, *tones);
      hidden = std::min(hidden, top);
    }
    q = pen.row(0) + x * 3;
    for (int y = 0; y < roof_top_[u]; y++, q += kStride)
      Pen::write(q, shade);
  }
}

void ShooterEffect::shadows_(Pen &pen) {
  paint_back_(pen::round(118 - float(raid_.at()) * Raid::kScroll * 0.03f));
  std::memcpy(pen.row(0), back_.data(), back_.size());
  draw_hills_(pen);
  actors_(pen, {&kPlain, &kPlain, &kPlain, dark_, pale_});
  overlay_(pen, Rgb(235, 240, 255));
}

// ---- what moves, in both styles ----

void ShooterEffect::boss_(Pen &pen, const Look &look) const {
  const Raid::Boss &b = raid_.boss();
  const int at = raid_.at(), world = raid_.world();
  const Drawing &body = kBosses[world].body;
  const Inks &inks = *look.boss;
  const int left = pen::round(b.x), top = pen::round(b.y);
  const bool hit = at - b.hit < 2;
  if (b.dead || hit) {
    // Destroyed, it goes away pixel by pixel
    const float burnt = float(at - Raid::kKill) / float(Raid::kGone - Raid::kKill);
    const int holes = b.dead ? int((burnt * 1.15f - 0.15f) * 65536) : 0;
    pen.letters(body, left, top, false, [&](uint8_t *q, int key, int x, int y) {
      if (holes > 0 && int(grain_of(x, y) >> 16) < holes)
        return;
      Pen::write(q, hit ? pen::mixed(inks.of[key], kWhite, 0.5f) : look.shaded(inks.of[key], y));
    });
  } else {
    show(pen, body, inks, look, float(left) + float(body.w) * 0.5f, float(top) + float(body.h) * 0.5f);
  }
  if (!b.dead) {
    const Drawing &eye = kEyes[b.open > 0.8f ? 2 : b.open > 0.2f ? 1 : 0];
    const float x = b.eye_x - float(eye.w / 2), y = b.eye_y - float(eye.h / 2);
    if (hit)
      pen.letters(eye, pen::round(x), pen::round(y), false, [](uint8_t *q, int, int, int) { Pen::write(q, kWhite); });
    else
      paint(pen, eye, *look.enemies, x, y);
    if (b.open > 0.5f)
      pen.glow(b.eye_x, b.eye_y, 12, Rgb(255, 90, 40), 0.35f + 0.15f * fx::isin(at * 12));
  }
  if (world == Raid::FOUNDRY) {
    for (int i = 0; i < 26 && !b.dead; i++) {  // smoke; in shadows, it darkens the sky
      const float up = fx::wrapf(float(at) * 1.3f + float(i * 9), 44), k = 0.5f * (1 - up / 44);
      const float x = b.x + float(kIdolChimney.x + i % 3 * kIdolChimneyStep) + fx::isin(at * 3 + i * 40) * up * 0.08f - up * 0.5f;
      const float y = b.y + float(kIdolChimney.y) - up * 0.4f;
      if (look.dark)
        pen.glow(x, y, 2 + up * 0.08f, int(-60 * k), int(-60 * k), int(-60 * k));
      else
        pen.glow(x, y, 2 + up * 0.08f, Rgb(60, 50, 56), k);
    }
    for (int i = 0; i < 14; i++) {
      const uint32_t draw = grain_of(i, at >> 2);
      pen.add(pen::round(b.x + float(kIdolFurnace.x) + part(draw, 0) * float(kIdolFurnaceSize.x)),
              pen::round(b.y + float(kIdolFurnace.y) + part(draw, 10) * float(kIdolFurnaceSize.y)), Rgb(255, 220, 90), 180);
    }
  }
  if (!b.beams)
    return;
  const int end = left - 1;
  for (const float beam : b.beam_y) {
    const int y = pen::round(beam);
    if (at < b.beams) {  // it aims
      for (int x = 0; at % 4 < 2 && x <= end; x++)
        pen.add(x, y, Rgb(200, 30, 30), 128);
      pen.glow(float(end), beam, float(3 + at % 3), Rgb(255, 120, 90), 0.9f);
      continue;
    }
    for (int x = 0; x < end; x++) {
      pen.add(x, y - 2, Rgb(160, 20, 40), 180);
      pen.add(x, y + 2, Rgb(160, 20, 40), 180);
    }
    pen.span(0, end - 1, y - 1, Rgb(255, 90, 70));
    pen.span(0, end - 1, y, Rgb(255, 240, 220));
    pen.span(0, end - 1, y + 1, Rgb(255, 90, 70));
  }
}

void ShooterEffect::foe_(Pen &pen, const Look &look, const Raid::Foe &foe) const {
  const int at = raid_.at(), age = at - foe.born;
  const auto body = [&](const Drawing &drawing) {
    show(pen, drawing, *look.enemies, look, foe.x, foe.y, at - foe.hit < 3, foe.up);
  };
  switch (foe.kind) {
    case Kind::WASP: body(kWasp[age >> 2 & 1]); break;
    case Kind::DISC: body(kDisc[(age >> 1) % 3]); break;
    case Kind::HEAD: body(kHeadBody); break;
    case Kind::RING: body(kRingBody); break;
    case Kind::CARRIER: body(kCarrierBody); break;
    case Kind::MINE:
      body(kMineBody);
      if ((age + foe.lag) % 30 < 5)
        pen.glow(foe.x, foe.y, 6, Rgb(255, 120, 60), 0.6f);
      break;
    case Kind::TURRET: {
      const Raid::Point way = raid_.aim(foe.x, foe.y);
      const float y = foe.y + (foe.up ? 1.0f : -1.0f);
      const Rgb steel = look.shaded(Rgb(150, 160, 186), pen::round(y));
      for (int k = 3; k < 8; k++)
        pen.put(pen::round(foe.x + way.x * float(k)), pen::round(y + way.y * float(k)), steel);
      body(kTurretBody);
      break;
    }
    case Kind::MISSILE: {
      const int x = pen::round(foe.x), y = pen::round(foe.y);
      pen.rect(x - 4, y - 1, 7, 2, look.shaded(Rgb(200, 210, 226), y));
      pen.rect(x - 5, y - 1, 2, 2, Rgb(240, 60, 50));
      pen.glow(foe.x + float(5 + age % 3), foe.y, 4, Rgb(255, 150, 40), 1);
      break;
    }
  }
}

void ShooterEffect::shot_(Pen &pen, const Raid::Shot &shot) const {
  const int at = raid_.at(), age = at - shot.born, x = pen::round(shot.x), y = pen::round(shot.y);
  switch (shot.kind) {
    case Bolt::SHOT:
      pen.span(x - 4, x + 2, y, Rgb(255, 250, 200));
      pen.span(x - 6, x - 5, y, Rgb(255, 160, 40));
      pen.veil(x - 3, y - 1, 5, 1, Rgb(255, 190, 70), 115);
      pen.veil(x - 3, y + 1, 5, 1, Rgb(255, 190, 70), 115);
      break;
    case Bolt::DOT: pen.span(x - 2, x + 1, y, Rgb(150, 220, 255)); break;
    case Bolt::FAN:
      pen.rect(x - 1, y - 1, 3, 2, Rgb(255, 210, 90));
      pen.put(x - 2, pen::round(float(y) - shot.vy * 0.4f), Rgb(230, 100, 30));
      break;
    case Bolt::RING: {
      const float r = 2 + std::min(3.0f, float(age) * 0.3f);
      for (int a = 0; a < 256; a += 20) {
        const float c = fx::icos(a);
        pen.put(pen::round(shot.x + c * r * 0.6f), pen::round(shot.y + fx::isin(a) * r),
                c > 0 ? Rgb(210, 245, 255) : Rgb(60, 140, 255));
      }
      break;
    }
    case Bolt::WAVE:
      for (int k = 0; k < 4; k++) {
        const int row = pen::round(shot.y0 + fx::wave((float(age) - float(k) * 0.6f) * 14) * 11 * shot.vy);
        pen.span(x - k * 2 - 1, x - k * 2, row, pen::scaled(Rgb(120, 255, 170), 1 - float(k) * 0.22f));
      }
      break;
    case Bolt::BIG:
      for (int i = -14; i < 13; i++) {  // a drop of light, its nose to the right
        const float t = std::min(1.0f, float(i + 14) / 27 * 1.3f), nose = i > 8 ? 1 - float(i - 8) / 7 : 1.0f;
        const int h = pen::round(4.6f * std::sqrt(t) * nose + fx::isin(at * 40 + i * 30) * 0.5f);
        for (int j = -h; j <= h; j++) {
          const int e = std::abs(j) * 5;
          pen.put(x + i, y + j, e < 2 * h || !h ? kWhite : e < 4 * h ? Rgb(130, 220, 255) : Rgb(40, 110, 240));
        }
      }
      pen.glow(float(x + 4), float(y), 13, Rgb(60, 130, 255), 0.5f);
      break;
  }
}

void ShooterEffect::ship_(Pen &pen, const Look &look) const {
  const Raid::Ship &s = raid_.ship();
  const int at = raid_.at();
  if (s.dead || (at < s.safe && at > 60 && at % 4 < 2))
    return;
  const float gun = s.y + kGunY;
  const Drawing &body = kShip[s.vy < -0.9f ? 1 : s.vy > 0.9f ? 2 : 0];
  const float left = s.x - float(body.w) * 0.5f, top = s.y - float(body.h) * 0.5f;
  const int more = at > Raid::kGone ? 9 : 0, row = pen::round(top) + kShipFlameRow;
  for (int i = 0; i < 6 + at % 3 + more; i++) {
    const Rgb c = i < 3 ? Rgb(230, 250, 255) : i < 6 ? Rgb(90, 180, 255) : Rgb(40, 70, 200);
    const int x = pen::round(left - 1 - float(i));
    pen.put(x, row, c);
    if (i < 4 + more) {
      pen.add(x, row - 1, c, 154);
      pen.add(x, row + 1, c, 154);
    }
  }
  show(pen, body, *look.ship, look, s.x, s.y);
  if (raid_.pod()) {  // it comes from the right
    const float far = float(std::max(0, 40 - (at - raid_.pod())) * 2);
    const Drawing &pod = kPod[(at >> 2) % 3];
    pen.glow(s.x + kPodX + far, gun, 8, Rgb(255, 140, 40), 0.4f);
    paint(pen, pod, *look.ship, s.x + kPodLeft + far, gun - float(pod.h / 2));
  }
  for (int i = 0; raid_.drones() && i < 2; i++) {
    const Raid::Point place = raid_.drone(i);
    show(pen, kDroneBody, *look.ship, look, place.x, place.y);
  }
  if (const float charge = raid_.charge(); charge > 0) {
    const float x = s.x + (raid_.pod() ? kPodRight : kNose) + 3, r = 2 + charge * (at > Raid::kLast ? 9.0f : 5.0f);
    pen.glow(x, gun, r * 1.6f, Rgb(70, 150, 255), charge);
    pen.disc(x, gun, r * 0.45f, Rgb(220, 245, 255));
    for (int i = 0; i < 7; i++) {  // drawn in
      const float in = (1 - fx::wrapf(float(at) * 0.07f + float(i) / 7, 1)) * 15;
      const int a = i * 37 + at;
      pen.put(pen::round(x + fx::icos(a) * in), pen::round(gun + fx::isin(a) * in), Rgb(140, 210, 255));
    }
  }
  if (at < Raid::kKill - 6 || at >= Raid::kKill + 34 || !raid_.boss().here)
    return;
  // The last shot: a beam to the boss's eye, and through it
  const int since = at - Raid::kKill;
  const float thick = std::min(7.0f, float(since + 7) * 1.4f) * (since > 20 ? float(34 - since) / 14 : 1.0f);
  const int from = pen::round(s.x + kPodRight + 2);
  const float to = std::min(float(kWidth), raid_.boss().eye_x + 4 + float(std::max(0, since) * 4));
  for (int x = from; float(x) < to; x++) {
    const float h = std::max(0.05f, thick + fx::isin(at * 30 + x * 9) * 0.8f);
    for (int j = -pen::ceil(h) - 2; float(j) <= h + 2; j++) {
      const float e = std::fabs(float(j)) / h;
      const int y = pen::round(gun + float(j));
      if (e < 1)
        pen.put(x, y, e < 0.5f ? kWhite : Rgb(130, 220, 255));
      else
        pen.add(x, y, Rgb(30, 90, 230), 154);
    }
  }
}

void ShooterEffect::burst_(Pen &pen, const Raid::Burst &burst) const {
  const int age = raid_.at() - burst.at;
  const float t = float(age), size = burst.size;
  switch (burst.kind) {
    case Blast::SPARK:
      for (int i = 0; age < 5 && i < 4; i++) {
        const uint32_t draw = grain_of(int(burst.seed), i);
        pen.put(pen::round(burst.x - t * part(draw, 0) * 2), pen::round(burst.y + (part(draw, 10) - 0.5f) * t * 2.4f),
                age < 2 ? Rgb(255, 255, 220) : Rgb(255, 170, 60));
      }
      return;
    case Blast::GIFT:
      if (age < 18)
        pen.ring(burst.x, burst.y, 3 + t * 1.6f, 2, Rgb(110, 190, 255), 1 - t / 18);
      return;
    case Blast::WAVE:
      if (age < 34)
        pen.ring(burst.x, burst.y, t * size * 0.16f, 3.5f, Rgb(255, 220, 170), (1 - t / 34) * 1.1f);
      if (age < 5)
        pen.glow(burst.x, burst.y, size * 1.5f, kWhite, 1 - t / 5);
      return;
    case Blast::FIRE: break;
  }
  if (age < 26)
    for (int i = 0; float(i) < 4 + size; i++) {
      const uint32_t draw = grain_of(int(burst.seed), i);
      const float away = flung_[age] * (0.3f + part(draw, 8)) * size / 11;
      const int angle = int(draw >> 18 & 255);
      pen.put(pen::round(burst.x + fx::icos(angle) * away), pen::round(burst.y + fx::isin(angle) * away),
              kFire[std::min(5, 1 + (age >> 3) + i % 2)]);
    }
  const float life = 11 + size * 1.3f;
  if (t >= life)
    return;
  for (int i = 0; float(i) < 2 + size * 0.55f; i++) {  // puffs, each a little later
    const float late = float(i) * 1.2f, u = (t - late) / (life - late);
    if (u < 0 || u >= 1)
      continue;
    const uint32_t draw = grain_of(int(burst.seed), i + 64);
    const float away = size * 0.6f * part(draw, 8) + u * 2;
    const float r = (1.4f + size * 0.38f) * (u < 0.25f ? 0.5f + u * 2 : 1.33f * (1 - u) + 0.05f);
    const int tone = std::min(5, int(u * 6.4f)), angle = int(draw >> 18 & 255);
    const float x = burst.x + fx::icos(angle) * away, y = burst.y + fx::isin(angle) * away;
    pen.disc(x, y, r, kFire[tone]);
    if (tone < 4 && r > 1.6f)
      pen.disc(x - 0.4f, y - 0.4f, r * 0.55f, kFire[std::max(0, tone - 1)]);
  }
}

void ShooterEffect::actors_(Pen &pen, const Look &look) const {
  const int at = raid_.at();
  if (raid_.boss().here)
    boss_(pen, look);
  for (int i = 0; i < raid_.foe_count(); i++)
    foe_(pen, look, raid_.foe(i));
  for (int i = 0; i < raid_.drop_count(); i++) {
    const Raid::Drop &drop = raid_.drop(i);
    pen.glow(drop.x, drop.y, 9, Rgb(255, 120, 60), 0.4f + 0.2f * fx::isin(at * 10));
    paint(pen, kCapsuleBody, *look.enemies, drop.x - float(kCapsuleBody.w) * 0.5f, drop.y - float(kCapsuleBody.h) * 0.5f);
  }
  for (int i = 0; i < raid_.shot_count(); i++)
    shot_(pen, raid_.shot(i));
  for (int i = 0; i < raid_.ball_count(); i++) {
    const Raid::Ball &ball = raid_.ball(i);
    pen.glow(ball.x, ball.y, 4.5f, ball.heavy ? Rgb(255, 110, 20) : Rgb(255, 60, 110), 0.6f);
    pen.disc(ball.x, ball.y, 1.6f, ball.heavy ? Rgb(255, 190, 70) : Rgb(255, 130, 170));
    pen.put(pen::round(ball.x), pen::round(ball.y), kWhite);
  }
  ship_(pen, look);
  for (int i = 0; i < raid_.burst_count(); i++)
    burst_(pen, raid_.burst(i));
}

// The warning, the score, the strength of the boss or the charge, then the dark between two raids.
void ShooterEffect::overlay_(Pen &pen, Rgb ink) const {
  const int at = raid_.at();
  if (at > Raid::kWarning && at < Raid::kBossComes + 24 && (at - Raid::kWarning) % 22 < 14) {
    pen.veil(0, 25, kWidth, 14, Rgb(120, 0, 10), 128);
    for (int x = 0; x < kWidth; x++) {
      const Rgb c = (x + at) % 8 < 4 ? Rgb(255, 190, 0) : Rgb(20, 10, 0);
      pen.put(x, 24, c);
      pen.put(x, 39, c);
    }
    pen.text("WARNING", (kWidth - Pen::text_width("WARNING", 2)) / 2, 27, Rgb(255, 60, 40), 2);
  }
  if (hud_) {
    char score[12];
    std::snprintf(score, sizeof(score), "%06d", raid_.score());
    pen.text(score, 2, 1, ink);
    const Raid::Boss &b = raid_.boss();
    if (b.here && !b.dead && at > Raid::kReady - 20) {
      constexpr int kWide = 60;
      const float full = std::min(1.0f, float(at - Raid::kReady + 20) / 20);
      pen.rect(kWidth - kWide - 4, 1, kWide + 2, 4, Rgb(20, 8, 12));
      pen.rect(kWidth - kWide - 3, 2, pen::round(float(kWide) * std::min(1.0f, b.hp) * full), 2, Rgb(240, 60, 50));
    } else if (raid_.charge() > 0) {
      pen.rect(33, 2, 32, 3, Rgb(10, 14, 34));
      pen.rect(33, 3, pen::round(32 * raid_.charge()), 1, Rgb(120, 210, 255));
    }
  }
  const int light = at < 14 ? at * 256 / 14 : (Raid::kSlot - at) * 256 / 16;
  if (light < 256)
    for (uint8_t *q = pen.row(0), *end = q + kWidth * kRows * 3; q < end; q++)
      *q = uint8_t(*q * light >> 8);
}

void ShooterEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t step = pace_.at(elapsed_ms) / kStepMs;
  const uint32_t number = uint32_t(step / Raid::kSlot);
  const int at = int(step % Raid::kSlot) + 1;
  if (!begun_ || number != raid_.number() || at < raid_.at())
    begin_(number);
  while (raid_.at() < at)  // one step, or the raid so far for a mirror that joins
    raid_.step();
  Pen pen(canvas.data());
  if (shadows_style_)
    shadows_(pen);
  else
    console_(pen);
}

void register_shooter(Registry &registry) { registry.effects().add<ShooterEffect>("shooter"); }

}  // namespace megazillo
