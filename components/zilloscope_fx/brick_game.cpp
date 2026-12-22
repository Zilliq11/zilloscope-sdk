#include "hot.h"  // first: -O2 in a -Os firmware
#include "brick_game.h"

#include <algorithm>
#include <cmath>

#include "fx.h"

namespace zilloscope {
namespace fx {

namespace {

constexpr float kMaxSlope = 1.6f;  // sideways per pixel forward, from the end of a paddle
constexpr float kMinSlope = 0.12f;

// Where a position is after its bounces between two walls.
float fold(float v, float low, float high) {
  const float span = high - low, m = wrapf(v - low, 2 * span);
  return low + (m < span ? m : 2 * span - m);
}

}  // namespace

void BrickGame::reset(const Rules &rules, uint32_t seed) {
  rules_ = rules;
  seed_ = seed;
  rng_.seed(seed);
  step_ = total_ = left_ = cleared_ = fire_until_ = 0;
  ball_count_ = drop_count_ = bolt_count_ = burst_count_ = 0;
  serve_step_ = kIntro;
  radius_ = float(rules.ball) / 2;
  low_[0] = low_[1] = float(rules.wall);
  high_[0] = float(rules.width - rules.wall);
  high_[1] = float(rules.height - rules.wall);
  bricks_.clear();
  map_.assign(size_t(rules.width) * rules.height, kNoBrick);
  for (int i = 0; i < rules.pads; i++) {
    Pad &pad = pads_[i];
    pad.line = rules.pad[i].line;
    pad.normal = rules.pad[i].side == Side::BOTTOM ? 1 : 0;
    pad.out = rules.pad[i].side == Side::LEFT ? -1 : 1;
    pad.pos = float(pad.normal ? rules.width : rules.height) / 2;
    pad.len = rules.paddle;
    pad.wide_until = pad.score = 0;
    pad.flash_step = -100;
  }
}

void BrickGame::add_brick(int x, int y, int w, int h, Rgb color, int hits) {
  if (bricks_.size() >= size_t(kMaxBricks) || x < 0 || y < 0 || w < 1 || h < 1 || x + w > rules_.width ||
      y + h > rules_.height)
    return;
  bricks_.push_back({int16_t(x), int16_t(y), uint8_t(w), uint8_t(h), color, uint8_t(hits), -100});
  mark_(bricks_.back(), uint8_t(bricks_.size() - 1));
  total_ = ++left_;
}

void BrickGame::mark_(const Brick &brick, uint8_t value) {
  const int x1 = std::min(rules_.width, brick.x + brick.w + rules_.gap);
  const int y1 = std::min(rules_.height, brick.y + brick.h + rules_.gap);
  for (int y = brick.y; y < y1; y++)
    std::fill(&map_[size_t(y) * rules_.width] + brick.x, &map_[size_t(y) * rules_.width] + x1, value);
}

uint8_t BrickGame::brick_at_(int x, int y) const {
  if (x < 0 || y < 0 || x >= rules_.width || y >= rules_.height)
    return kNoBrick;
  return map_[size_t(y) * rules_.width + x];
}

// How far behind the level's clock: 1 on time, more when too many bricks are left, less when ahead.
float BrickGame::late_() const {
  const float u = std::clamp(float(step_ - kIntro) / float(kLasers - kIntro), 0.0f, 1.0f);
  return float(left_ + 2) / (float(total_) * (1 - u) + 2);
}

float BrickGame::speed_() const { return rules_.speed * std::clamp(0.5f + 0.5f * late_(), 0.7f, 1.4f); }

// A brick still standing (there is one).
int BrickGame::pick_() {
  int n = below(rng_, left_);
  for (size_t i = 0; i < bricks_.size(); i++)
    if (bricks_[i].hits && n-- == 0)
      return int(i);
  return 0;
}

void BrickGame::smash_(int index, int owner) {
  Brick &brick = bricks_[size_t(index)];
  brick.hit_step = int16_t(step_);
  if (--brick.hits)
    return;
  mark_(brick, kNoBrick);
  left_--;
  pads_[owner].score++;
  const uint32_t seed = rng_.next();
  bursts_[burst_count_++ % kBursts] = {uint8_t(index), int16_t(step_), seed};
  const float x = float(brick.x) + float(brick.w) / 2, y = float(brick.y) + float(brick.h) / 2;
  if (left_ == 0) {
    cleared_ = step_;
    last_[0] = x;
    last_[1] = y;
    drop_count_ = bolt_count_ = 0;
    return;
  }
  const float chance = float(rules_.drops) * std::clamp(late_() * 2 - 1.2f, 0.0f, 3.0f);
  if (step_ < kLasers && drop_count_ < kMaxDrops && float(seed % 100) < chance) {
    const uint32_t kind = (seed >> 8) % 100;
    drops_[drop_count_++] = {{x, y}, kind < 50 ? Power::BALLS : kind < 75 ? Power::WIDE : Power::FIRE, uint8_t(owner),
                             false};
  }
}

void BrickGame::shoot_(Ball &ball, const Pad &pad, float slope) {
  const float q = 1 / std::sqrt(1 + slope * slope);
  ball.v[pad.normal] = float(-pad.out) * q;
  ball.v[1 - pad.normal] = slope * q;
  ball.aimed = false;
}

void BrickGame::launch_(int index, float slope) {
  if (ball_count_ >= std::min(rules_.balls, kMaxBalls))
    return;
  const Pad &pad = pads_[index];
  Ball &ball = balls_[ball_count_++];
  ball.p[pad.normal] = float(pad.line) - float(pad.out) * (radius_ + 0.5f);
  ball.p[1 - pad.normal] = pad.pos;
  ball.alive = true;
  ball.owner = uint8_t(index);
  ball.trail_count = ball.trail_head = 0;
  shoot_(ball, pad, slope);
}

// Which brick a ball about to reach a paddle at `land` goes to next: straight at it, or off a side wall.
void BrickGame::aim_(Ball &ball, const Pad &pad, float land) {
  const int along = 1 - pad.normal;
  const Brick &brick = bricks_[size_t(pick_())];
  const float c[2] = {float(brick.x) + float(brick.w) / 2, float(brick.y) + float(brick.h) / 2};
  const float far = std::max(1.0f, std::fabs(c[pad.normal] - float(pad.line)));
  const bool bank = rng_.below(3) == 0;
  const bool low = rng_.below(2) == 0;
  const float to = bank ? 2 * (low ? low_[along] : high_[along]) - c[along] : c[along];
  float slope = (to - land) / far;
  if (std::fabs(slope) > kMaxSlope)
    slope = std::clamp((c[along] - land) / far, -kMaxSlope, kMaxSlope);
  if (std::fabs(slope) < kMinSlope)
    slope = low ? kMinSlope : -kMinSlope;
  ball.aim = slope / kMaxSlope;
  ball.aimed = true;
}

void BrickGame::steer_(int index) {
  constexpr float kNever = 1e9f;
  Pad &pad = pads_[index];
  const int along = 1 - pad.normal;
  pad.len += ((step_ < pad.wide_until ? rules_.paddle * 1.6f : rules_.paddle) - pad.len) * 0.2f;
  const float speed = speed_(), face = float(pad.line) - float(pad.out) * radius_;
  // The ball that reaches this paddle first, and where.
  bool wanted = false;
  float want = 0, soonest = kNever;
  for (int i = 0; i < ball_count_; i++) {
    Ball &ball = balls_[i];
    if (ball.v[pad.normal] * float(pad.out) <= 0)
      continue;
    const float time = (face - ball.p[pad.normal]) / (ball.v[pad.normal] * speed);
    if (!(time >= 0 && time < soonest))
      continue;
    const float land =
        fold(ball.p[along] + ball.v[along] * speed * time, low_[along] + radius_, high_[along] - radius_);
    if (!ball.aimed)
      aim_(ball, pad, land);
    want = land - ball.aim * (pad.len / 2);
    wanted = true;
    soonest = time;
  }
  if (step_ >= kLasers && soonest > 8) {  // the nearest brick in the lasers' way
    float best = kNever;
    for (const Brick &brick : bricks_) {
      if (!brick.hits)
        continue;
      const float c = pad.normal ? float(brick.x) + float(brick.w) / 2 : float(brick.y) + float(brick.h) / 2;
      if (std::fabs(c - pad.pos) < best) {
        best = std::fabs(c - pad.pos);
        want = c;
        wanted = true;
      }
    }
  } else if (soonest > 14) {  // time to spare: fetch a capsule, or drift under the ball
    int drop = 0;
    while (drop < drop_count_ && drops_[drop].pad != index)
      drop++;
    if (drop < drop_count_) {
      want = drops_[drop].p[along];
      wanted = true;
    } else if (!wanted && ball_count_) {
      want = pad.pos + (balls_[0].p[along] - pad.pos) * 0.3f;
      wanted = true;
    }
  }
  if (!wanted)
    want = (low_[along] + high_[along]) / 2;
  want = std::clamp(want, low_[along] + pad.len / 2, high_[along] - pad.len / 2);
  const float d = want - pad.pos;
  const float need = soonest < kNever ? std::fabs(d) / std::max(1.0f, soonest - 1) : 0.0f;  // never too late
  const float top = std::max(rules_.speed * 1.1f, need);
  pad.pos = std::clamp(pad.pos + std::clamp(d * 0.35f, -top, top), low_[along] + pad.len / 2,
                       high_[along] - pad.len / 2);  // a paddle that widens stays between the walls
}

// One ball over a distance of a pixel at most, an axis after the other; false once it is lost.
bool BrickGame::move_(Ball &ball, float distance) {
  for (int a = 0; a < 2; a++) {
    const float before = ball.p[a];
    ball.p[a] += ball.v[a] * distance;
    const int sign = ball.v[a] > 0 ? 1 : -1;
    const float s = float(sign), edge = ball.p[a] + s * radius_;
    int index = 0;
    while (index < rules_.pads && !(pads_[index].normal == a && pads_[index].out == sign))
      index++;
    if (index < rules_.pads) {  // an open side, its paddle in front
      Pad &pad = pads_[index];
      const float line = float(pad.line);
      if ((before + s * radius_ - line) * s <= 0 && (edge - line) * s >= 0) {
        const float off = (ball.p[1 - a] - pad.pos) / (pad.len / 2);
        if (std::fabs(off) <= 1 + 2 * radius_ / pad.len) {
          ball.p[a] = line - s * (radius_ + 0.01f);
          ball.owner = uint8_t(index);
          pad.flash_step = step_;
          shoot_(ball, pad, std::clamp(off, -1.0f, 1.0f) * kMaxSlope);
          return true;
        }
      }
      if (edge < -4 || edge > float(a ? rules_.height : rules_.width) + 4)
        return false;
    } else if (sign > 0 ? edge >= high_[a] : edge <= low_[a]) {
      ball.p[a] = before;
      ball.v[a] = -ball.v[a];
      continue;
    }
    float c[2] = {ball.p[0], ball.p[1]};
    c[a] += s * (radius_ - 0.01f);
    const uint8_t hit = brick_at_(int(floor(c[0])), int(floor(c[1])));
    if (hit == kNoBrick)
      continue;
    smash_(hit, ball.owner);
    if (cleared_)
      return true;
    if (!fire() || bricks_[hit].hits) {
      ball.p[a] = before;
      ball.v[a] = -ball.v[a];
      ball.aimed = false;
    }
  }
  return true;
}

void BrickGame::move_drops_() {
  for (int i = 0; i < drop_count_; i++) {
    Drop &drop = drops_[i];
    Pad &pad = pads_[drop.pad];
    drop.p[pad.normal] += float(pad.out) * rules_.speed * 0.3f;
    const float past = (drop.p[pad.normal] - float(pad.line)) * float(pad.out);
    if (past >= 0 && past < 2 && std::fabs(drop.p[1 - pad.normal] - pad.pos) < pad.len / 2 + 2) {
      drop.gone = true;
      pad.flash_step = step_;
      if (drop.power == Power::BALLS) {
        launch_(drop.pad, -0.7f);
        launch_(drop.pad, 0.7f);
      } else if (drop.power == Power::WIDE) {
        pad.wide_until = step_ + 300;
      } else {
        fire_until_ = step_ + 110;
      }
    } else if (past > 6) {
      drop.gone = true;
    }
  }
  drop_count_ = int(std::remove_if(drops_, drops_ + drop_count_, [](const Drop &d) { return d.gone; }) - drops_);
}

void BrickGame::fire_lasers_() {
  if (step_ >= kLasers && step_ % 5 == 0)
    for (int i = 0; i < rules_.pads; i++)
      for (int end = rules_.twin ? -1 : 0; end <= 1; end += 2) {
        if (bolt_count_ >= kMaxBolts)
          break;
        const Pad &pad = pads_[i];
        Bolt &bolt = bolts_[bolt_count_++];
        bolt.p[pad.normal] = int16_t(pad.line);
        bolt.p[1 - pad.normal] = int16_t(floor(pad.pos + float(end) * (pad.len / 2 - 1.5f)));
        bolt.pad = uint8_t(i);
        bolt.gone = false;
      }
  for (int i = 0; i < bolt_count_; i++) {
    Bolt &bolt = bolts_[i];
    const Pad &pad = pads_[bolt.pad];
    for (int n = 0; n < 4 && !bolt.gone; n++) {
      bolt.p[pad.normal] = int16_t(bolt.p[pad.normal] - pad.out);
      if (bolt.p[0] < 0 || bolt.p[1] < 0 || bolt.p[0] >= rules_.width || bolt.p[1] >= rules_.height) {
        bolt.gone = true;
        break;
      }
      const uint8_t hit = brick_at_(bolt.p[0], bolt.p[1]);
      if (hit == kNoBrick)
        continue;
      bolt.gone = true;
      smash_(hit, bolt.pad);
      if (cleared_)
        return;
    }
  }
  bolt_count_ = int(std::remove_if(bolts_, bolts_ + bolt_count_, [](const Bolt &b) { return b.gone; }) - bolts_);
}

void BrickGame::step() {
  step_++;
  if (cleared_ || step_ < kIntro || left_ == 0)
    return;
  for (int i = 0; i < rules_.pads; i++)
    steer_(i);
  if (ball_count_ == 0 && step_ >= serve_step_)
    for (int i = 0; i < rules_.pads; i++)
      for (int n = 0; n < rules_.serve; n++) {
        const float slope = 0.3f + float(rng_.below(60)) / 100;
        const bool right = rng_.below(2) != 0;
        launch_(i, right ? slope : -slope);
      }
  const float speed = speed_();
  const int parts = int(speed) + 1;
  for (int i = 0; i < ball_count_; i++) {
    Ball &ball = balls_[i];
    for (int n = 0; n < parts && ball.alive; n++) {
      ball.trail[ball.trail_head][0] = ball.p[0];
      ball.trail[ball.trail_head][1] = ball.p[1];
      ball.trail_head = uint8_t((ball.trail_head + 1) % kMaxTrail);
      ball.trail_count = uint8_t(std::min(int(ball.trail_count) + 1, std::min(rules_.trail, kMaxTrail)));
      ball.alive = move_(ball, speed / float(parts));
      if (cleared_)
        return;
    }
  }
  if (step_ >= kSweep) {  // enough at each step for the wall to be down kSweepEnd steps before the next level
    for (int n = left_ / std::max(1, kSlot - kSweepEnd - step_) + 1; n > 0; n--) {
      const int index = pick_();
      bricks_[size_t(index)].hits = 1;
      smash_(index, 0);
      if (cleared_)
        return;
    }
  }
  const int had = ball_count_;
  ball_count_ = int(std::remove_if(balls_, balls_ + ball_count_, [](const Ball &b) { return !b.alive; }) - balls_);
  if (had && !ball_count_)
    serve_step_ = step_ + 25;  // the last ball is lost: another one, after a breath
  move_drops_();
  fire_lasers_();
}

}  // namespace fx
}  // namespace zilloscope
