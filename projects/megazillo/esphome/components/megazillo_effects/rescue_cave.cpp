#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "rescue_cave.h"

#include <algorithm>
#include <cstdlib>

#include "cycles.h"

namespace megazillo {

using Cave = RescueCave;

namespace {

constexpr int kFloorY[Cave::kFloors] = {19, 38, 57};
constexpr int kLast = Cave::kFloors - 1;
constexpr int kSides = 4, kBottom = 2;  // pixels of rock that nobody digs, on both sides and under the lowest floor
constexpr int kRagged = 8;              // pixels of rock on both sides, at most
constexpr int kPeriod = 1024;           // of the noise
constexpr int kStep = 4;                // pixels: what they climb or go down on their feet

// The way a floor is walked, and the column that is `far` pixels from where one comes in.
constexpr int way_of(int floor) { return floor & 1 ? -1 : 1; }
constexpr int column(int floor, int far) { return floor & 1 ? Cave::kWide - 1 - far : far; }
// A noise as a whole number from 0 to `most`, rounded.
constexpr int part_of(int noise, int most) { return (noise * most + kPeriod / 2) / kPeriod; }

}  // namespace

// ======================= the cave =======================

int Cave::noise(uint32_t grain, int x, int cell, int row) {
  const int a = x / cell, u = x % cell;
  const int one = int(hash32(grain, uint32_t(a), uint32_t(row)) & (kPeriod - 1));
  const int other = int(hash32(grain, uint32_t(a + 1), uint32_t(row)) & (kPeriod - 1));
  const int ease = u * u * (3 * cell - 2 * u) * 256 / (cell * cell * cell);
  return one + ((other - one) * ease >> 8);
}

void Cave::set_(int x, int y, bool rock) {
  if (x < 0 || x >= kWide || y < 0 || y >= kHigh)
    return;
  const uint32_t bit = uint32_t(1) << (x & 31);
  if (rock)
    now_[y][x >> 5] |= bit;
  else
    now_[y][x >> 5] &= ~bit;
}

bool Cave::clear_(int x, int y) {
  if (x < kSides || x >= kWide - kSides || y < 0 || y >= kHigh - kBottom || !bit_(now_, x, y))
    return false;
  set_(x, y, false);
  return true;
}

void Cave::begin(uint32_t draw) {
  rng_ = rng_of(draw, 19);
  at_ = end_ = home_ = 0;
  busy_ = -1;
  job_count_ = pool_count_ = bomb_count_ = gnome_count_ = dug_count_ = first_event_ = event_count_ = 0;
  std::memset(now_, 0, sizeof(now_));
  grain_ = rng_.below(9999);
  lay_floors_();
  // What cuts the ways, one after the other in this order, from anywhere in it: never twice the same.
  constexpr Task kCuts[7] = {Task::BRIDGE, Task::TUNNEL, Task::BRIDGE, Task::BOMB,
                             Task::TUNNEL, Task::BRIDGE, Task::BOMB};
  uint32_t turn = rng_.below(7);
  for (int floor = 0; floor < kFloors; floor++) {
    for (int n = 0; n < 2; n++)
      cut_(floor, n, kCuts[turn++ % 7]);
    if (floor < kLast)
      open_way_down_(floor);
    else
      set_door_(floor);
  }
  std::memcpy(before_, now_, sizeof(now_));
}

// Three floors that are not quite flat, a ragged ceiling under each, and both sides.
void Cave::lay_floors_() {
  const uint32_t s = grain_;
  for (int floor = 0; floor < kFloors; floor++)
    for (int x = 0; x < kWide; x++) {
      const int swell = 24 * (noise(71 + s, x, 17, floor * 7) - kPeriod / 2) +
                        14 * (noise(71 + s, x, 6, floor * 9 + 3) - kPeriod / 2);
      const int top = kFloorY[floor] - (floor == kLast) + (swell + 10 * kPeriod * 8 + 5 * kPeriod) / (10 * kPeriod) - 8;
      ground_[floor][x] = int8_t(top);
      const int under = floor == kLast ? kHigh : top + 4 + part_of(noise(71 + s, x, 5, floor * 5 + 9), 3);
      for (int y = top; y < under; y++)
        set_(x, y, true);
    }
  for (int y = kFloorY[0] - 12; y < kHigh; y++) {
    const int thick = 5 + part_of(noise(72 + s, y, 4, 40), 3);
    for (int x = 0; x < thick; x++) {
      set_(x, y, true);
      set_(kWide - 1 - x, y, true);
    }
  }
}

void Cave::add_job_(Task task, int floor, int x) {
  jobs_[job_count_++] = {task, int8_t(floor), int8_t(way_of(floor)), int16_t(x), 0, 0, 0, -1, -1, 0};
}

// Where the rock over a floor starts: at the top of the display, under the ground of the floor above or its water.
int Cave::roof_(int floor, int x) const {
  if (!floor)
    return 0;
  for (int i = 0; i < pool_count_; i++)
    if (pools_[i].floor == floor - 1 && x >= pools_[i].x && x < pools_[i].x + pools_[i].w)
      return pools_[i].y + pools_[i].h;
  return ground_[floor - 1][x] + 1;
}

// The first row that may be dug over a floor: what they walk on above it, and its water, stay up.
int Cave::crust_(int floor, int x) const {
  constexpr int kThick = 2;  // pixels, beside the water too
  if (!floor)
    return 0;
  const int left = std::max(x - kThick, 0), right = std::min(x + kThick, kWide - 1);
  return std::max({roof_(floor, left), roof_(floor, std::clamp(x, 0, kWide - 1)), roof_(floor, right)}) + kThick;
}

// The nth thing in the way on a floor: water to go over, or a wall to go through; and the jobs to give there.
void Cave::cut_(int floor, int n, Task task) {
  const int dir = way_of(floor), share = n * 100 + 20 + int(rng_.below(30));  // of the way, in 200ths
  const int far = (floor ? 40 : 38) + (share * (kWide - 62) + 100) / 200;
  if (task == Task::BRIDGE) {
    const int length = 13 + int(rng_.below(4)), deep = floor == kLast ? 5 : 4, edge = column(floor, far);
    const int left = dir > 0 ? edge : edge - length + 1;
    int8_t *ground = ground_[floor];
    const int level = std::min(ground[left - 1], ground[left + length]);
    for (int x = left - 4; x < left + length + 4; x++) {
      const bool pit = x >= left && x < left + length;
      const int bottom = floor == kLast ? kHigh : level + deep + (pit ? 4 : 2), top = pit ? level + deep : level;
      for (int y = level - 3; y < bottom; y++)
        set_(x, y, y >= top);
      ground[x] = int8_t(level);
    }
    pools_[pool_count_++] = {int16_t(left), int16_t(level + 1), int16_t(length), int16_t(deep - 1), int8_t(floor)};
    add_job_(Task::BRIDGE, floor, edge - dir);
    jobs_[job_count_ - 1].length = int16_t(length + 2);
    add_job_(Task::HOLD, floor, edge - dir * 17);
    jobs_[job_count_ - 1].with = int8_t(job_count_ - 2);
    return;
  }
  const int thick = task == Task::BOMB ? 10 + int(rng_.below(4)) : 14 + int(rng_.below(10));
  for (int i = 0; i < thick; i++) {
    const int x = column(floor, far + i);
    for (int y = roof_(floor, x); y < ground_[floor][x]; y++)
      set_(x, y, true);
  }
  if (task == Task::TUNNEL) {
    add_job_(Task::TUNNEL, floor, column(floor, far - 3));
    jobs_[job_count_ - 1].length = int16_t(thick + 3);
    return;
  }
  add_job_(Task::BOMB, floor, column(floor, far - 4));
  jobs_[job_count_ - 1].wall = int16_t(column(floor, far + thick / 2));
  jobs_[job_count_ - 1].reach = int8_t(thick / 2 + 6);
  add_job_(Task::HOLD, floor, column(floor, far - 27));
  jobs_[job_count_ - 1].with = int8_t(job_count_ - 2);
}

// At the end of a floor: a hole that is there already, a shaft or a ramp to dig.
void Cave::open_way_down_(int floor) {
  const int way = int(rng_.below(3));
  if (way == 1)
    add_job_(Task::SHAFT, floor, column(floor, kWide - 15));
  else if (way == 2)
    add_job_(Task::RAMP, floor, column(floor, kWide - 28));
  else
    for (int i = 9; i < 24; i++) {
      const int x = column(floor, kWide - i), top = ground_[floor][x];
      for (int y = top - 2; y < top + 9; y++)
        set_(x, y, false);
    }
}

void Cave::set_door_(int floor) {
  door_x_ = column(floor, kWide - 22);
  door_y_ = ground_[floor][door_x_];
  for (int x = door_x_ - kDoorHalf; x <= door_x_ + kDoorHalf; x++)
    for (int y = door_y_ - 4; y < kHigh; y++)
      set_(x, y, y >= door_y_);
}

// ======================= the jobs =======================

int Cave::floor_of_(int y) {
  int floor = 0;
  while (floor < kLast && y > kFloorY[floor] + 5)
    floor++;
  return floor;
}

// Whether there is something to do here, for who comes first.
bool Cave::take_job_(int who) {
  Gnome &gnome = gnomes_[who];
  for (int i = 0; i < job_count_; i++) {
    Job &job = jobs_[i];
    if (job.who >= 0 || job.floor != gnome.floor || job.dir != gnome.dir || std::abs(gnome.x - job.x) > 1)
      continue;
    if (job.with >= 0 && (jobs_[job.with].who < 0 || jobs_[job.with].done))
      continue;
    job.who = int8_t(who);
    gnome.job = int8_t(i);
    gnome.since = int16_t(at_ - 1);
    gnome.made = 0;
    if (job.task != Task::HOLD)
      busy_ = who;
    return true;
  }
  return false;
}

void Cave::leave_job_(Gnome &gnome) {
  if (busy_ >= 0 && &gnomes_[busy_] == &gnome)
    busy_ = -1;
  gnome.job = -1;
}

// A job is done: who held the others back goes on too.
void Cave::finish_(int job) {
  jobs_[job].done = int16_t(at_ - 1);
  for (int i = 0; i < job_count_; i++)
    if (jobs_[i].task == Task::HOLD && jobs_[i].with == job && jobs_[i].who >= 0 && !jobs_[i].done) {
      jobs_[i].done = int16_t(at_ - 1);
      leave_job_(gnomes_[jobs_[i].who]);
    }
}

void Cave::work_(int who) {
  Gnome &gnome = gnomes_[who];
  const int since = at_ - 1 - gnome.since;
  switch (jobs_[gnome.job].task) {
    case Task::BRIDGE:
      if (since % 11 == 10)
        build_(gnome);
      break;
    case Task::TUNNEL:
      if (since % 3 == 0)
        bore_(gnome);
      break;
    case Task::SHAFT:
      if (since % 7 == 6)
        sink_(gnome);
      break;
    case Task::RAMP:
      if (since % 6 == 5)
        slope_(gnome);
      break;
    case Task::BOMB:
      if (since > 14)
        lay_bomb_(gnome);
      break;
    case Task::HOLD:
      break;
  }
}

// Three pixels of a bridge.
void Cave::build_(Gnome &gnome) {
  const int dir = gnome.dir, from = gnome.x + dir;
  for (int i = 0; i < 4; i++)
    if (!solid(from + dir * i, gnome.y))
      set_(from + dir * i, gnome.y, true);
  changed_(std::min(from, from + dir * 3), gnome.y, std::max(from, from + dir * 3), gnome.y);
  gnome.made = int16_t(gnome.made + 3);
  gnome.x = int16_t(gnome.x + dir * 3);
  while (solid(gnome.x, gnome.y - 1))
    gnome.y--;
  if (gnome.made >= jobs_[gnome.job].length) {
    finish_(gnome.job);
    leave_job_(gnome);
  }
}

// A pixel of a tunnel.
void Cave::bore_(Gnome &gnome) {
  const Job &job = jobs_[gnome.job];
  const int dir = gnome.dir, left_to_dig = job.length - (gnome.x - job.x) * dir, reach = std::min(5, left_to_dig);
  if (left_to_dig < 0) {
    finish_(gnome.job);
    leave_job_(gnome);
    return;
  }
  bool any = false;
  for (int i = 1; i <= reach; i++)
    for (int y = std::max(gnome.y - 11, crust_(job.floor, gnome.x + dir * i)); y < gnome.y; y++)
      any |= clear_(gnome.x + dir * i, y);
  if (any) {
    changed_(std::min(gnome.x + dir, gnome.x + dir * 5), gnome.y - 11, std::max(gnome.x + dir, gnome.x + dir * 5),
             gnome.y - 1);
    if ((at_ - 1 - gnome.since) % 6 == 0)
      tell_(Kind::CRUMBS, gnome.x + dir * 4, gnome.y - 4, 3);
  }
  gnome.x = int16_t(gnome.x + dir);
  while (solid(gnome.x, gnome.y - 1))
    gnome.y--;
  if (!stands_(gnome)) {
    finish_(gnome.job);
    leave_job_(gnome);
    gnome.falls = true;
  }
}

// A pixel of a shaft, straight down.
void Cave::sink_(Gnome &gnome) {
  for (int y = gnome.y - 3; y <= gnome.y; y++)
    for (int x = gnome.x - 4; x <= gnome.x + 4; x++)
      clear_(x, y);
  changed_(gnome.x - 4, gnome.y - 3, gnome.x + 4, gnome.y);
  tell_(Kind::CRUMBS, gnome.x, gnome.y, 4);
  gnome.y++;
  if (!solid(gnome.x, gnome.y) && !solid(gnome.x, gnome.y + 1)) {
    finish_(gnome.job);
    leave_job_(gnome);
    gnome.falls = true;
  }
}

// A pixel of a ramp.
void Cave::slope_(Gnome &gnome) {
  const int dir = gnome.dir, back = gnome.x - dir, front = gnome.x + dir * 6;
  for (int y = gnome.y - 8; y <= gnome.y; y++)
    for (int i = -1; i < 7; i++)
      clear_(gnome.x + dir * i, y);
  changed_(std::min(back, front), gnome.y - 8, std::max(back, front), gnome.y);
  tell_(Kind::CRUMBS, gnome.x + dir * 4, gnome.y - 2, 4);
  gnome.x = int16_t(gnome.x + dir);
  gnome.y++;
  if (gnome.made++ & 1)
    gnome.x = int16_t(gnome.x + dir);
  if (!solid(gnome.x, gnome.y) && !solid(gnome.x, gnome.y + 2)) {
    finish_(gnome.job);
    leave_job_(gnome);
    gnome.falls = true;
  }
}

void Cave::lay_bomb_(Gnome &gnome) {
  bombs_[bomb_count_++] = {int16_t(gnome.x + gnome.dir * 3), gnome.y, int16_t(at_ - 1), gnome.job, 0};
  leave_job_(gnome);
  gnome.dir = int8_t(-gnome.dir);
}

void Cave::blow_up_(Bomb &bomb) {
  const Job &job = jobs_[bomb.job];
  const int x = job.wall, y = bomb.y - 5, r = job.reach;
  for (int u = -r; u <= r; u++)
    for (int row = std::max(y - r, crust_(job.floor, x + u)); row < bomb.y; row++)
      if (u * u + (row - y) * (row - y) < r * r || row >= bomb.y - 10)
        clear_(x + u, row);
  changed_(x - r, y - r, x + r, bomb.y - 1);
  bomb.blown = int16_t(at_ - 1);
  tell_(Kind::BLAST, x, y, r + 2);
  finish_(bomb.job);
}

// ======================= the crowd =======================

void Cave::tell_(Kind kind, int x, int y, int size) {
  if (event_count_ == kMostEvents) {
    first_event_ = (first_event_ + 1) % kMostEvents;
    event_count_--;
  }
  events_[(first_event_ + event_count_++) % kMostEvents] = {kind, int8_t(size), int16_t(at_ - 1), int16_t(x),
                                                             int16_t(y)};
}

void Cave::changed_(int left, int top, int right, int bottom) {
  if (dug_count_ < kMostDug)
    dug_[dug_count_++] = {int16_t(left), int16_t(top), int16_t(right), int16_t(bottom)};
}

void Cave::fall_(Gnome &gnome) {
  for (int n = gnome.fallen > kGlide ? 1 : 2; n > 0; n--) {
    if (solid(gnome.x, gnome.y)) {
      if (gnome.fallen > 5)
        tell_(Kind::LANDING, gnome.x, gnome.y, 0);
      gnome.falls = false;
      gnome.fallen = 0;
      gnome.floor = int8_t(floor_of_(gnome.y));
      return;
    }
    gnome.y++;
    gnome.fallen++;
  }
}

// Down to the ground, when it is not far under its feet: somebody digs there, or it goes down. False when it is far.
bool Cave::stands_(Gnome &gnome) const {
  int down = 0;
  while (down < kStep && !solid(gnome.x, gnome.y + down))
    down++;
  if (down == kStep)
    return false;
  gnome.y = int16_t(gnome.y + down);
  return true;
}

// Water just there, without a bridge over it.
bool Cave::at_the_water_(int x, int y) const {
  for (int i = 0; i < pool_count_; i++) {
    const Pool &pool = pools_[i];
    if (x >= pool.x && x < pool.x + pool.w && y < pool.y + 3 && y > pool.y - 9 && !solid(x, pool.y - 1) &&
        !solid(x, pool.y))
      return true;
  }
  return false;
}

bool Cave::held_back_(const Gnome &gnome) const {
  for (int i = 0; i < job_count_; i++) {
    const Job &job = jobs_[i];
    if (job.task != Task::HOLD || job.who < 0 || job.done || job.floor != gnome.floor)
      continue;
    const int ahead = (gnomes_[job.who].x - gnome.x) * gnome.dir;
    if (ahead > 0 && ahead < 5)
      return true;
  }
  return false;
}

// A pixel further, or back.
void Cave::walk_(int who) {
  Gnome &gnome = gnomes_[who];
  if (!stands_(gnome)) {
    gnome.falls = true;
    gnome.fallen = 0;
    return;
  }
  if (gnome.floor == kLast && std::abs(gnome.x - door_x_) < 2) {
    gnome.home = int16_t(at_ - 1);
    if (++home_ == kCrowd)
      end_ = at_ - 1;
    return;
  }
  if (take_job_(who))
    return;
  gnome.pace = uint8_t((gnome.pace + 1) % 3);
  if (gnome.pace == 0)
    return;
  const int x = gnome.x + gnome.dir;
  gnome.walked++;
  gnome.floor = int8_t(floor_of_(gnome.y));
  int up = 0;
  while (up <= kStep && solid(x, gnome.y - 1 - up))
    up++;
  const bool side = gnome.dir < 0 ? x < kRagged : x >= kWide - kRagged;  // full of ledges, but not to be climbed
  if (up > (side ? 0 : kStep) || at_the_water_(x, gnome.y) || held_back_(gnome)) {
    gnome.dir = int8_t(-gnome.dir);
    return;
  }
  gnome.x = int16_t(x);
  gnome.y = int16_t(gnome.y - up);
  if (!stands_(gnome)) {
    gnome.falls = true;
    gnome.fallen = 0;
  }
}

void Cave::step() {
  const int t = at_++;
  dug_count_ = 0;
  while (event_count_ && t - event(0).at >= kRecent) {
    first_event_ = (first_event_ + 1) % kMostEvents;
    event_count_--;
  }
  if (t >= kFirst && (t - kFirst) % kEvery == 0 && gnome_count_ < kCrowd)
    gnomes_[gnome_count_++] = {kHatch, 2, 1, 0, -1, 0, true, 0, 0, 0, 0, 0};
  for (int i = 0; i < bomb_count_; i++)
    if (!bombs_[i].blown && t - bombs_[i].at >= kFuse)
      blow_up_(bombs_[i]);
  for (int i = 0; i < gnome_count_; i++) {
    Gnome &gnome = gnomes_[i];
    if (gnome.home)
      continue;
    if (gnome.falls)
      fall_(gnome);
    else if (gnome.job >= 0)
      work_(i);
    else
      walk_(i);
  }
}

}  // namespace megazillo
