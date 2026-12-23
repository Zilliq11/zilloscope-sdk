#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "artillery_battle.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

using namespace zilloscope;
using Battle = ArtilleryBattle;

namespace {

constexpr float kGravity = 0.05f, kStrength = 3.1f;         // pixels a step
constexpr float kMoonGravity = 0.6f, kMoonStrength = 0.8f;  // of those
constexpr float kPaw = 5;                                   // where a shot leaves from, above the feet and ahead
constexpr float kHeart = 4;                                 // the middle of a mole or of a barrel, above its feet
constexpr float kTall = 7;                                  // its height
constexpr float kWater = 62;                                // what goes under this row is gone
constexpr float kHurtsAt = 1.9f, kLightsAt = 1.7f;          // from the middle of a blast, in times its reach
constexpr int kFuse = 9;                                    // steps from a blast to that of a barrel
constexpr float kStep = 0.42f;                              // walked in a step, in pixels
constexpr float kFlyingSpeed = 2.6f, kFlyingRow = 5;        // the bomber
constexpr int kBombs = 5, kBombsApart = 7;                  // and what it drops, pixels apart
constexpr int kTurned = 16, kPulls = 20, kFires = 38;       // steps of an aim
constexpr float kCell = 1.0f / Battle::kFine;               // pixels

float smooth(float t) { return fx::smoothstep(std::clamp(t, 0.0f, 1.0f)); }

}  // namespace

const Battle::Power &Battle::power(Weapon weapon) {
  static constexpr Power kPowers[] = {{8, 56}, {9, 58}, {5, 20}, {0, 0}, {6, 30}, {7, 38}, {11, 48}};
  return kPowers[int(weapon)];
}

void Battle::begin(int place, uint32_t draw, const Shot *shots, int count) {
  at_ = over_ = since_ = turn_ = 0;
  winner_ = unit_ = -1;
  phase_ = Phase::READY;
  draw_ = draw;
  shots_ = shots;
  count_ = count;
  gravity_ = kGravity;
  strength_ = kStrength;
  if (place == kMoon) {
    gravity_ *= kMoonGravity;
    strength_ *= kMoonStrength;
  }
  shell_count_ = event_count_ = 0;
  wind_ = pull_ = from_ = 0;
  quake_ = -99;
  shot_ = Shot{};
  Rng rng = rng_of(draw, uint32_t(place), 17);
  raise_land_(rng);
  place_units_(rng);
  for (int team = 0; team < kTeams; team++) {
    last_[team] = -1;
    bombers_[team] = 1;
  }
  team_ = int(rng.below(kTeams));
}

// ======================= the land =======================

// Three swells, lower towards both edges until they are under water, a noise that makes overhangs, and most often an
// island in the air.
void Battle::raise_land_(Rng &rng) {
  constexpr int kAcross = 12 * kFine, kDown = 8 * kFine;  // cells between two points of the noise
  constexpr int kPoints = kRows / kDown + 1;
  constexpr float kRough = 17;  // pixels that the noise moves the ground, half of it up, half of it down
  std::memset(land_, 0, sizeof(land_));
  const uint32_t seed = rng.next();
  float high[3], often[3], shift[3];
  high[0] = float(6 + rng.below(6));
  high[1] = float(3 + rng.below(4));
  high[2] = float(2 + rng.below(3));
  often[0] = float(1 + rng.below(2));
  often[1] = float(2 + rng.below(3));
  often[2] = float(5 + rng.below(3));
  for (float &by : shift)
    by = float(rng.below(256));
  const float middle = float(36 + rng.below(5));
  const bool island = rng.below(3) > 0;
  const float island_x = float(50 + rng.below(92)), island_y = float(15 + rng.below(4));
  const float island_wide = 1 / float(15 + rng.below(9)), island_high = 1 / float(4 + rng.below(2));

  float ease[kDown];
  for (int i = 0; i < kDown; i++)
    ease[i] = fx::smoothstep(float(i) / kDown);
  float before[kPoints] = {}, after[kPoints], noise[kPoints];
  for (int b = 0; b < kPoints; b++)
    after[b] = fx::unit(seed, 0, uint32_t(b));
  for (int x = 0; x < kColumns; x++) {
    if (x % kAcross == 0)
      for (int b = 0; b < kPoints; b++) {
        before[b] = after[b];
        after[b] = fx::unit(seed, uint32_t(x / kAcross + 1), uint32_t(b));
      }
    const float across = fx::smoothstep(float(x % kAcross) / kAcross);
    for (int b = 0; b < kPoints; b++)
      noise[b] = before[b] + (after[b] - before[b]) * across - 0.5f;
    const auto noise_at = [&](int y) {
      const int b = y / kDown;
      return b + 1 < kPoints ? noise[b] + (noise[b + 1] - noise[b]) * ease[y % kDown] : noise[b];
    };
    const auto fill = [&](int y) { land_[y][x >> 5] |= 1u << (x & 31); };

    const float u = float(x) * kCell;
    float top = middle + 40 * smooth((std::fabs(u - 96) - 78) / 14);
    for (int i = 0; i < 3; i++)
      top += high[i] * fx::wave(u * often[i] * 1.333f + shift[i]);
    top = std::max(top, 17.0f);
    for (int y = std::max(0, int((top - kRough / 2) * kFine)); y < kRows; y++) {
      const float down = float(y) * kCell - top;
      if (down > kRough / 2 || down + noise_at(y) * kRough > 0)
        fill(y);
    }
    const float ex = (u - island_x) * island_wide;
    if (!island || ex * ex > 1.4f)
      continue;
    for (int y = int(island_y - 6) * kFine; y < int(island_y + 6) * kFine; y++) {
      const float ey = (float(y) * kCell - island_y) * island_high;
      if (ex * ex + ey * ey + noise_at(y) * 0.8f < 1)
        fill(y);
    }
  }
}

bool Battle::solid(float x, float y) const {
  if (!(x >= 0 && y >= 0 && x < kWide && y < kHigh))
    return false;
  return cell(int(x * kFine), int(y * kFine));
}

bool Battle::within(int column, int row, float dx, float dy, float reach) {
  const uint32_t pixel = uint32_t(row / kFine * kWide + column / kFine);
  const float rough = float(mix32(pixel + 0x9e3779b9u) & 1023) * (1.0f / 1023) - 0.5f;
  const float near = reach - rough;
  return dx * dx + dy * dy < near * near;
}

// ======================= who stands on it =======================

void Battle::place_units_(Rng &rng) {
  const int swap = int(rng.below(2));
  for (int i = 0; i < kUnits; i++) {
    Unit &unit = units_[i];
    unit = Unit{};
    unit.x = 96;
    for (int tries = 0; tries < 60; tries++) {  // on the ground or on what hangs above it, with room for a mole
      unit.x = 16 + (float(i) + 0.15f + float(rng.below(70)) * 0.01f) * (160.0f / kUnits);
      const float x = unit.x;
      int tops[48], count = 0;
      for (int row = 6; row < 54; row++) {
        const float y = float(row);
        if (solid(x, y) && !solid(x, y - 1) && !solid(x, y - 7) && !solid(x - 3, y - 5) && !solid(x + 3, y - 5))
          tops[count++] = row;
      }
      if (count) {
        unit.y = float(tops[rng.below(uint32_t(count))]);
        break;
      }
    }
    unit.team = (i + swap) & 1;
    unit.left = unit.x > 96;
  }
  keg_count_ = 0;
  for (int n = 0; n < kKegs; n++) {
    const float x = float(24 + rng.below(144));
    if (!std::all_of(units_, units_ + kUnits, [&](const Unit &unit) { return std::fabs(unit.x - x) > 7; }))
      continue;
    Keg &keg = kegs_[keg_count_++];
    keg = Keg{};
    keg.x = x;
    keg.y = 4;
  }
}

bool Battle::alive(int team) const {
  return std::any_of(units_, units_ + kUnits, [&](const Unit &unit) { return unit.team == team && !unit.dead; });
}

void Battle::hurt_(Unit &unit, int points) {
  unit.points = std::max(0, unit.points - points);
  unit.hit = at_;
}

// One step of what stands or falls; unit: the same one when it is a mole, else nullptr.
void Battle::fall_(Body &body, Unit *unit) {
  if (!body.air) {
    const float under = body.y + kCell * 0.5f;
    body.air = !solid(body.x, under) && !solid(body.x - 1.4f, under) && !solid(body.x + 1.4f, under);
    return;
  }
  constexpr int kParts = 3;
  constexpr float kPart = 1.0f / kParts;
  body.vy += gravity_;
  for (int part = 0; part < kParts; part++) {
    float x = body.x + body.vx * kPart, y = body.y + body.vy * kPart;
    if (solid(x, body.y - 5) || solid(x, body.y - 3)) {  // a wall
      body.vx *= -0.4f;
      x = body.x;
    }
    if (body.vy < 0 && solid(x, y - kTall)) {  // a ceiling
      body.vy = 0;
      y = body.y;
    }
    if (body.vy <= 0 || !solid(x, y)) {
      body.x = x;
      body.y = y;
      continue;
    }
    float up = 0;  // to the top of the ground
    while (up < 4 && solid(x, y - up))
      up += kCell;
    if (up >= 4) {  // too steep: as a wall
      body.vx *= -0.4f;
      continue;
    }
    body.x = x;
    body.y = (fx::floor((y - up) * kFine) + 1) * kCell;
    if (body.vy > 1.3f) {
      if (unit && !unit->dead)
        hurt_(*unit, fx::round_js((body.vy - 1.1f) * 9));
      body.vy *= -0.3f;
      body.vx *= 0.5f;
    } else if (std::fabs(body.vx) < 0.35f) {
      body.vx = body.vy = 0;
      body.air = false;
      return;
    } else {
      body.vx *= 0.7f;
      body.vy = -0.2f;
    }
  }
  if (body.y > kWater)
    drown_(body);
}

void Battle::drown_(Body &body) {
  body.air = false;
  body.sunk = at_;
  tell_(Kind::SPLASH, body.x, kWater - 2, 0);
}

// ======================= what flies =======================

Battle::Shell Battle::launch(const Unit &unit, const Shot &shot) const {
  const float turn = std::fabs(float(shot.angle)) * 0.5f;  // steps of the sine table
  const float across = fx::wave(turn + 64) * (shot.angle < 0 ? -1.0f : 1.0f), up = fx::wave(turn);
  const float speed = strength_ * float(shot.force) * 0.01f;
  return {shot.weapon, unit.x + across * kPaw, unit.y - kPaw - up * kPaw, across * speed, -up * speed};
}

bool Battle::fly(Shell &shell) const {
  constexpr int kHalves = 2;
  const bool grenade = shell.weapon == Weapon::GRENADE;
  for (int half = 0; half < kHalves; half++) {
    shell.vy += gravity_ * 0.5f;
    if (!grenade)
      shell.vx += wind_ * 0.5f;
    const float x = shell.x + shell.vx * 0.5f, y = shell.y + shell.vy * 0.5f;
    if (!solid(x, y)) {
      shell.x = x;
      shell.y = y;
    } else if (!grenade) {
      shell.x = x;
      shell.y = y;
      return true;
    } else {  // it bounces, away from the ground around it
      int nx = 0, ny = 0;
      for (int j = -2; j <= 2; j++)
        for (int i = -2; i <= 2; i++)
          if (solid(x + float(i), y + float(j))) {
            nx -= i;
            ny -= j;
          }
      if (nx || ny) {
        const float square = float(nx * nx + ny * ny);
        const float into = (shell.vx * float(nx) + shell.vy * float(ny)) / square;
        if (into < 0) {
          shell.vx -= 1.55f * into * float(nx);
          shell.vy -= 1.55f * into * float(ny);
        }
      }
      shell.vx *= 0.86f;
      shell.vy *= 0.92f;
    }
    if (shell.age > 6 && !grenade)
      for (const Unit &unit : units_)
        if (!unit.dead && std::fabs(unit.x - shell.x) < 3.4f && std::fabs(unit.y - kHeart - shell.y) < 4.6f)
          return true;
  }
  return ++shell.age > (grenade ? 84 : 400) || shell.y > kWater || shell.x < -60 || shell.x > kWide + 60;
}

void Battle::add_shell_(const Shell &shell) {
  if (shell_count_ < kShells)
    shells_[shell_count_++] = shell;
}

// What comes out of a shell flies from this step on: the list grows while it is read.
void Battle::move_shells_() {
  for (int i = 0; i < shell_count_; i++) {
    Shell &shell = shells_[i];
    if (shell.weapon == Weapon::BOMBER) {
      const int way = shell.vx > 0 ? 1 : -1;
      shell.x += shell.vx;
      const float next = shell.goal - float(way * (shell.load - (kBombs + 1) / 2) * kBombsApart);
      if (shell.load && std::fabs(shell.x - next) < 2) {
        shell.load--;
        add_shell_({Weapon::BOMB, shell.x, shell.y + 4, shell.vx * 0.25f, 0.4f});
      }
      shell.done = shell.x < -30 || shell.x > kWide + 30;
      continue;
    }
    if (!fly(shell)) {
      if (shell.weapon != Weapon::CLUSTER || shell.vy <= 0.25f || shell.age <= 16)
        continue;
      shell.done = true;  // it opens on its way down
      for (int k = -2; k <= 2; k++)
        add_shell_({Weapon::BIT, shell.x, shell.y, shell.vx + float(k) * 0.24f,
                    shell.vy - 0.7f + float(k < 0 ? -k : k) * 0.1f});
      continue;
    }
    shell.done = true;
    if (shell.y >= kWater)
      tell_(Kind::SPLASH, shell.x, kWater - 2, 0);
    else if (shell.x > -20 && shell.x < kWide + 20)
      blow_(shell.x, shell.y, shell.weapon);
  }
  shell_count_ = int(std::remove_if(shells_, shells_ + shell_count_, [](const Shell &shell) { return shell.done; }) -
                     shells_);
}

void Battle::tell_(Kind kind, float x, float y, float reach) {
  if (event_count_ == kEvents)
    std::move(events_ + 1, events_ + event_count_--, events_);
  events_[event_count_++] = {kind, x, y, reach, at_};
}

void Battle::blow_(float x, float y, Weapon weapon) {
  const Power &blast = power(weapon);
  tell_(Kind::BLAST, x, y, blast.reach);
  quake_ = at_;
  // the hole
  const float edge = blast.reach + 1;
  const int left = std::max(0, int((x - edge) * kFine)), right = std::min(kColumns - 1, int((x + edge) * kFine));
  const int bottom = std::min(kRows - 1, int((y + edge) * kFine));
  for (int row = std::max(0, int((y - edge) * kFine)); row <= bottom; row++) {
    const float dy = (float(row) + 0.5f) * kCell - y;
    for (int column = left; column <= right; column++)
      if (within(column, row, (float(column) + 0.5f) * kCell - x, dy, blast.reach))
        land_[row][column >> 5] &= ~(1u << (column & 31));
  }
  // the moles, and the graves
  const float far = blast.reach * kHurtsAt;
  for (Unit &unit : units_) {
    const float dx = unit.x - x, dy = unit.y - kHeart - y, square = dx * dx + dy * dy;
    if (unit.sunk || square >= far * far)
      continue;
    const float away = std::sqrt(square), part = 1 - away / far;
    if (!unit.dead)
      hurt_(unit, fx::round_js(part * blast.hurt));
    unit.vx += dx / (away + 1) * 2.4f * part;
    unit.vy += std::min(-0.5f, dy / (away + 1)) * 2.2f * part;
    unit.air = true;
  }
  const float near = blast.reach * kLightsAt;
  for (int i = 0; i < keg_count_; i++) {
    Keg &keg = kegs_[i];
    const float dx = keg.x - x, dy = keg.y - kHeart - y;
    if (!keg.gone && !keg.fuse && dx * dx + dy * dy < near * near)
      keg.fuse = at_ + kFuse;
  }
}

// ======================= the turns =======================

void Battle::enter_(Phase phase) {
  phase_ = phase;
  since_ = at_;
}

void Battle::step() {
  at_++;
  int old = 0;
  while (old < event_count_ && at_ - events_[old].at >= kRecent)
    old++;
  if (old) {
    std::move(events_ + old, events_ + event_count_, events_);
    event_count_ -= old;
  }
  for (Unit &unit : units_) {
    if (unit.sunk)
      continue;
    fall_(unit, &unit);
    if (unit.sunk && !unit.dead) {
      unit.points = 0;
      unit.dead = at_;
    }
  }
  for (int i = 0; i < keg_count_; i++) {
    Keg &keg = kegs_[i];
    if (keg.gone)
      continue;
    fall_(keg, nullptr);
    if (!keg.sunk && !(keg.fuse && at_ >= keg.fuse))
      continue;
    keg.gone = at_;
    if (!keg.sunk)
      blow_(keg.x, keg.y - kHeart, Weapon::BARREL);
  }
  move_shells_();
  if (phase_ == Phase::NEXT)
    for (Unit &unit : units_)
      unit.shown = std::max(unit.points, unit.shown - 3);
  if (over_)
    return;
  switch (phase_) {
    case Phase::READY:
      if (since() > kReady)
        enter_(Phase::NEXT);
      break;
    case Phase::NEXT:
      if (since() >= 16 && settled_())
        next_();
      break;
    case Phase::LOOK:
      if (since() > 12)
        enter_(Phase::WALK);
      break;
    case Phase::WALK:
      walk_(units_[unit_]);
      break;
    case Phase::THINK:
      shot_ = turn_ < count_ ? shots_[turn_] : Shot{Weapon::ROCKET, 64, 70};
      turn_++;
      from_ = units_[unit_].angle;
      units_[unit_].left = shot_.angle < 0;
      enter_(Phase::AIM);
      break;
    case Phase::AIM:
      aim_(units_[unit_]);
      break;
    case Phase::FLY:
      if (!shell_count_ && at_ - quake_ > 14 && since() > 14)
        enter_(Phase::NEXT);
      break;
  }
}

// Whether nothing moves any more.
bool Battle::settled_() const {
  if (shell_count_)
    return false;
  for (const Unit &unit : units_)
    if (!unit.sunk && (unit.air || unit.shown > unit.points))
      return false;
  for (int i = 0; i < keg_count_; i++)
    if (kegs_[i].fuse && !kegs_[i].gone)
      return false;
  return true;
}

// A mole that has no point left goes; when there is none, the other team plays, its moles in turn.
void Battle::next_() {
  for (Unit &unit : units_)
    if (!unit.dead && !unit.points) {
      unit.dead = at_;
      tell_(Kind::PUFF, unit.x, unit.y - kHeart, 0);
      enter_(Phase::NEXT);
      return;
    }
  const bool one = alive(0), other = alive(1);
  if (!one || !other) {
    over_ = at_;
    winner_ = one ? 0 : other ? 1 : -1;
    return;
  }
  team_ ^= 1;
  int first = -1, after = -1;
  for (int i = kUnits - 1; i >= 0; i--)
    if (units_[i].team == team_ && !units_[i].dead) {
      first = i;
      if (i > last_[team_])
        after = i;
    }
  unit_ = last_[team_] = after < 0 ? first : after;
  Rng rng = rng_of(draw_, uint32_t(turn_), 3);
  wind_ = float(int(rng.below(200)) - 100) * 0.01f * kStrongest;
  const bool walks = rng.below(3) > 0;
  stroll_ = walks ? int(rng.below(26)) : 0;
  way_ = rng.below(2) ? 1 : -1;
  const float x = units_[unit_].x;
  if (x < 30)
    way_ = 1;
  else if (x > kWide - 30)
    way_ = -1;
  enter_(Phase::LOOK);
}

// It stops at a wall, at a hole, near the water and before a barrel.
void Battle::walk_(Unit &unit) {
  if (unit.air)
    return;
  if (stroll_-- > 0) {
    const float x = unit.x + float(way_) * kStep;
    float y = unit.y;
    while (solid(x, y) && unit.y - y < 3)
      y -= kCell;
    float down = y;
    while (!solid(x, down + kCell) && down - y < 5)
      down += kCell;
    bool stops = solid(x, y) || solid(x, y - 6) || down - y >= 5 || down > 57;
    for (int i = 0; i < keg_count_; i++)
      stops |= !kegs_[i].gone && std::fabs(kegs_[i].x - x) < 6;
    unit.left = way_ < 0;
    if (!stops) {
      unit.x = x;
      unit.y = down + kCell;
      unit.walk++;
      return;
    }
  }
  unit.walk = 0;
  enter_(Phase::THINK);
}

void Battle::aim_(Unit &unit) {
  const int since = this->since();
  if (shot_.weapon != Weapon::BOMBER)
    unit.angle = from_ + (std::fabs(float(shot_.angle)) * 0.5f - from_) * smooth(float(since) / kTurned);
  pull_ = std::clamp(float(since - kPulls) / float(kFires - kPulls), 0.0f, 1.0f) * float(shot_.force) * 0.01f;
  if (since <= kFires)
    return;
  pull_ = 0;
  if (shot_.weapon == Weapon::BOMBER) {
    bombers_[unit.team] = 0;
    const bool right = shot_.angle < 0;
    Shell bomber{Weapon::BOMBER, right ? -28.0f : kWide + 28.0f, kFlyingRow, right ? kFlyingSpeed : -kFlyingSpeed, 0};
    bomber.team = unit.team;
    bomber.load = kBombs;
    bomber.goal = float(shot_.force);
    add_shell_(bomber);
  } else {
    add_shell_(launch(unit, shot_));
  }
  enter_(Phase::FLY);
}

}  // namespace megazillo
