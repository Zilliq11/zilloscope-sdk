#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "speedster_run.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {
namespace speedster {

using namespace zilloscope;

namespace {

constexpr int kStart = 36;    // steps at rest before the hare runs
constexpr int kAhead = 150;   // columns laid ahead of the hare, at least: what its camera and its feet look at
constexpr int kLastPiece = Run::kSlot - 250;  // no new piece from then on: the gate comes
constexpr int kEnd = 620;                     // columns, around the gate
constexpr int kLongest = 600;                 // columns, more than the longest piece and a flight
constexpr int kLowest = 110;  // the course goes no lower, nor as much higher, but for the holes
constexpr int kMostSpeed = 11;  // columns in a step, never reached: 1.65 times the large hare's pace

// Smooth functions of the ground
float smooth(float t) { return fx::smoothstep(t); }

// The slope of the ground, `rise` over 10 columns, as an angle in steps of the sine table; exact to a sixth of a step
// up to 45 degrees, no steeper beyond.
float angle_of(float rise) {
  const float s = std::clamp(rise * 0.1f, -1.0f, 1.0f);
  return s * (32 + (1 - std::fabs(s)) * 11.1f);
}

}  // namespace

// ======================= the course =======================

void Run::lay_(float height) {
  if (length_ < kLong)
    ground_[length_++] = int16_t(fx::round_js(height * kUnit));
}
void Run::flat_(int columns) {
  for (int i = 0; i < columns; i++)
    lay_(float(level_));
}
void Run::slope_(int columns, int down) {
  for (int i = 0; i < columns; i++)
    lay_(float(level_) + float(down) * smooth(float(i) / float(columns)));
  level_ += down;
}
void Run::hole_(int columns) {
  for (int i = 0; i < columns && length_ < kLong; i++)
    ground_[length_++] = kHole;
}
// A loop, then the room to come out of it.
void Run::loop_() {
  expect_(length_, What::LOOP);
  if (loop_count_ < kLoops)
    loops_[loop_count_++] = {length_, level_};
  flat_(build_.loop * 2 + 46);
}

void Run::expect_(int x, What what, int count, bool flies) {
  if (event_count_ < kEvents)
    events_[(event_first_ + event_count_++) % kEvents] = {x, what, uint8_t(count), flies};
}

// Lays a piece at the end of the course; what happens on it, in the order of the places.
void Run::piece_(Piece piece) {
  const int x = length_;
  switch (piece) {
    case Piece::HILLS:
      expect_(x + 40, What::RINGS, 8);
      for (int i = 0; i < 300; i++)
        lay_(float(level_) - 15 * (0.5f - 0.5f * fx::wave(float(i) * 512 / 300 + 64)));
      break;
    case Piece::LOOP:
    case Piece::TWO_LOOPS:
      expect_(x + 30, What::STRIP);
      if (strip_count_ < kStrips)
        strips_[strip_count_++] = x + 30;
      flat_(90 + build_.loop);
      loop_();
      if (piece == Piece::TWO_LOOPS)
        loop_();
      flat_(60);
      break;
    case Piece::DOWN:
      expect_(x + 20, What::RINGS, 7);
      slope_(170, 54);
      flat_(50);
      break;
    case Piece::UP:
      expect_(x + 60, What::RINGS, 5);
      slope_(190, -50);
      flat_(40);
      break;
    case Piece::SPRING:
      expect_(x + 60, What::SPRING);
      if (spring_count_ < kSprings)
        springs_[spring_count_++] = {x + 60, level_, kNever};
      flat_(120);
      hole_(build_.gap);
      level_ += rng_.below(2) ? -22 : 14;
      flat_(360 - build_.gap);
      break;
    case Piece::MACHINES: {
      const int count = 2 + fx::below(rng_, 2);
      const bool flies = rng_.below(2);
      expect_(x + 40, What::MACHINES, count, flies);
      flat_(430);
      break;
    }
    case Piece::JUMP:  // the ground rises, then there is none
      for (int i = 0; i < 110; i++) {
        const float t = float(i) / 110;
        lay_(float(level_) - 38 * t * t);
      }
      expect_(length_ - kMostSpeed, What::JUMP);
      hole_(70);
      level_ += 26;
      flat_(270);
      break;
  }
}

// The ground ahead of the hare. A piece begins only once the hare has its feet on the ground: it meets what is on it
// from its beginning. While it flies, the ground under it goes on, flat.
void Run::lay_ahead_() {
  while (!gated_ && x_ >= float(length_ - kAhead)) {
    if (mode_ == Mode::AIR) {
      flat_(16);
    } else if (at_ < kLastPiece && length_ < kLong - kLongest - kEnd) {
      int piece = fx::below(rng_, kPieces);
      if (piece == last_ || (piece == int(Piece::UP) && level_ < -kLowest) ||
          (piece == int(Piece::DOWN) && level_ > kLowest))
        piece = (piece + 1) % kPieces;
      last_ = piece;
      piece_(Piece(piece));
    } else {
      flat_(kEnd);
      const int here = fx::round_js(x_);
      gate_ = here + 260;
      gated_ = true;
      expect_(here + 20, What::RINGS, 6);
    }
  }
}

// ======================= the hare =======================

void Run::meet_(const Event &event) {
  switch (event.what) {
    case What::RINGS:
      row_ = event.count;
      break;
    case What::STRIP:
      dash_ = 26;
      speed_ = build_.pace * 1.5f;
      break;
    case What::LOOP:
      mode_ = Mode::LOOP;
      loop_x_ = event.x;
      around_ = (x_ - float(event.x)) / float(build_.loop) * fx::kUnits;
      speed_ = std::max(speed_, build_.pace * 1.25f);
      break;
    case What::SPRING:
      mode_ = Mode::AIR;
      rise_ = -build_.jump * 1.45f;
      curled_ = false;
      speed_ = std::max(speed_, build_.pace);
      for (int i = 0; i < spring_count_; i++)
        if (springs_[i].x == event.x)
          springs_[i].at = at_;
      break;
    case What::JUMP:
      mode_ = Mode::AIR;
      rise_ = -build_.jump * 1.05f;
      curled_ = true;
      break;
    case What::MACHINES:
      mode_ = Mode::AIR;
      rise_ = -build_.jump;
      curled_ = true;
      bounces_ = event.count;
      flies_ = event.flies;
      break;
  }
}

void Run::on_ground_(float want, bool stopping) {
  const int here = fx::round_js(x_);
  if (!hole(here - 5) && !hole(here + 5))
    turn_ = angle_of(height(here + 5) - height(here - 5));
  const float pace = build_.pace;
  speed_ += fx::wave(turn_) * 0.32f + (want - speed_) * (stopping ? 0.075f : want > 0 ? 0.045f : 0.2f) +
            (dash_ > 0 ? 0.22f : 0.0f);
  speed_ = std::clamp(speed_, stopping ? 0.0f : std::min(want, speed_ + 1) * 0.72f, pace * 1.65f);
  if (stopping && speed_ < 0.5f) {
    speed_ = 0;
    done_ = true;
  }
  x_ += speed_ * fx::wave(turn_ + 64);
  y_ = height(fx::round_js(x_));
  if (dash_ > 0)
    dash_--;
  pose_ = done_ ? Pose::DONE : speed_ < 0.3f ? Pose::REST : speed_ > pace * 1.18f ? Pose::DASH : Pose::RUN;
  while (mode_ == Mode::GROUND && event_count_ > 0 && x_ >= float(events_[event_first_].x)) {
    const Event event = events_[event_first_];
    event_first_ = (event_first_ + 1) % kEvents;
    event_count_--;
    meet_(event);
  }
  if (row_ > 0 && at_ % 4 == 0) {
    ring_ = true;
    row_--;
  }
}

void Run::in_loop_() {
  const float radius = float(build_.loop);
  around_ += speed_ / radius * fx::kUnits * (0.82f + 0.18f * fx::wave(around_ + 64));  // slower at the top
  if (around_ >= 256) {
    mode_ = Mode::GROUND;
    x_ = float(loop_x_) + (around_ - 256) / fx::kUnits * radius;
    y_ = height(fx::round_js(x_));
    turn_ = 0;
  } else {
    x_ = float(loop_x_) + radius * fx::wave(around_);
    y_ = height(loop_x_) - radius + radius * fx::wave(around_ + 64);
    turn_ = -around_;
  }
  pose_ = Pose::DASH;
  ring_ = at_ % 5 == 0;
}

void Run::in_air_() {
  rise_ += build_.fall;
  x_ += speed_;
  y_ += rise_;
  turn_ *= 0.8f;
  pose_ = curled_ || rise_ >= 1 ? Pose::BALL : Pose::LEAP;
  ring_ = at_ % 4 == 0;
  const int here = fx::round_js(x_);
  if (rise_ <= 0 || hole(here))
    return;
  const float low = height(here);
  if (bounces_ > 0) {
    const bool flying = flies_ && bounces_ % 2 == 0;
    const float up = flying ? 30 : 13;  // where the back of the machine is, over the ground
    if (y_ < low - up)
      return;
    if (machine_count_ < kMachines)
      machines_[machine_count_++] = {x_ + 4, low - (up - 13), flying, at_};
    rise_ = -build_.jump * 0.82f;
    bounces_--;
    ring_ = false;
  } else if (y_ >= low) {
    mode_ = Mode::GROUND;
    y_ = low;
    speed_ = std::max(speed_, build_.pace);
    if (puff_count_ < kPuffs)
      puffs_[puff_count_++] = {x_, low, at_};
  }
}

// The camera goes at the pace of the hare, waits at a loop, looks at the ground ahead; then the step is kept. before:
// where the hare was.
void Run::film_(float before) {
  const float tall = float(build_.tall);
  const bool looping = mode_ == Mode::LOOP;
  lead_ += ((speed_ > build_.pace * 1.2f ? 54 : 70) - lead_) * 0.05f;
  const float to_x = looping ? float(loop_x_ - 88) : x_ - lead_;
  float to_y;
  if (looping) {
    const float low = height(loop_x_);
    to_y = build_.follows ? y_ * 0.75f + low * 0.25f - 46 : low - 57;
  } else if (mode_ == Mode::AIR) {
    to_y = std::min(y_ - 40, camera_y_ + 3);
  } else {
    const int ahead = fx::round_js(x_ + 60);
    to_y = (y_ + (hole(ahead) ? y_ + 40 : std::min(height(ahead), y_ + 40))) / 2 - 49;
  }
  camera_x_ += (looping ? 0.0f : std::clamp(x_ - before, 0.0f, 12.0f)) + (to_x - camera_x_) * 0.1f;
  camera_y_ += (to_y - camera_y_) * 0.17f;
  camera_y_ = std::clamp(camera_y_, y_ - 60, y_ - tall);

  Step &step = steps_[at_];
  const int left = fx::round_js(camera_x_), top = fx::round_js(camera_y_);
  step.camera_x = int16_t(left);
  step.camera_y = int16_t(top);
  step.x = int16_t(fx::round_js((x_ - float(left)) * 64));
  step.y = int16_t(fx::round_js((y_ - float(top)) * 64));
  step.turn = int16_t(fx::round_js(turn_ * 64));
  step.pose = pose_;
  step.stride = uint8_t(int(x_ / (tall * 0.62f)) & 3);
  step.fast = speed_ > build_.pace * 1.18f;
  step.slow = speed_ < 2;
}

void Run::advance_() {
  if (at_ >= kStart)
    lay_ahead_();
  const float before = x_;
  const bool stopping = gated_ && x_ > float(gate_ - 30);
  ring_ = false;
  switch (mode_) {
    case Mode::GROUND:
      on_ground_(at_ < kStart || stopping ? 0 : build_.pace, stopping);
      break;
    case Mode::LOOP:
      in_loop_();
      break;
    case Mode::AIR:
      in_air_();
      break;
  }
  if (gated_ && gate_at_ == kNever && x_ > float(gate_))
    gate_at_ = at_;
  if (ring_ && ring_count_ < kRings) {
    const float high = float(build_.tall) * 0.45f;  // in the middle of its body
    rings_[ring_count_++] = {x_ + fx::wave(turn_) * high, y_ - fx::wave(turn_ + 64) * high, at_};
  }
  film_(before);
  at_++;
}

void Run::begin(const Build &build, uint32_t seed, uint32_t number) {
  build_ = build;
  seed_ = seed;
  number_ = number;
  rng_ = rng_of(seed, number, 5);
  at_ = length_ = level_ = 0;
  last_ = -1;
  gate_ = gate_at_ = kNever;
  gated_ = curled_ = flies_ = done_ = false;
  event_first_ = event_count_ = 0;
  mode_ = Mode::GROUND;
  x_ = 96;
  y_ = speed_ = turn_ = rise_ = around_ = 0;
  loop_x_ = bounces_ = dash_ = row_ = 0;
  camera_x_ = 30;
  camera_y_ = -46;
  lead_ = 66;
  ring_count_ = machine_count_ = loop_count_ = strip_count_ = spring_count_ = puff_count_ = 0;
  flat_(330);
}

void Run::work(int steps) {
  for (; steps > 0 && at_ < kSlot; steps--)
    advance_();
}

}  // namespace speedster
}  // namespace megazillo
