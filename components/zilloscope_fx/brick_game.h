#pragma once
// A brick breaker that plays by itself: the rules only, for any size (each project gives its walls of bricks, its
// paddles and its drawing). A level lasts kSlot steps of 33 ms, whatever happens in it, and is played from its seed
// alone: any of its frames is found again by replaying the level from its first step, so a mirror that joins late needs
// nothing older than the level on screen. The wall is always cleared in time: the pace and the capsules follow the
// level's clock, the paddles fire lasers from kLasers, and from kSweep the last bricks go off by themselves.
// No trigonometry: a direction is a slope, normalised by a square root (the same floats on every platform).
#include <cstdint>
#include <vector>

#include "../zilloscope_gfx/color.h"
#include "../zilloscope_gfx/rng.h"

namespace zilloscope {
namespace fx {

class BrickGame {
 public:
  static constexpr int kStepMs = 33;
  static constexpr int kSlot = 1364;           // steps of a level: 45 s
  static constexpr int kIntro = 48;            // the bricks fall into place; then the balls are served
  static constexpr int kLasers = kSlot - 270;  // the paddles fire, the balls go through the bricks
  static constexpr int kSweep = kSlot - 110;   // the bricks left go off one after the other
  static constexpr int kSweepEnd = 45;         // the wall is down this many steps before the next level, at the latest
  static constexpr int kMaxBalls = 6, kMaxTrail = 32, kMaxPads = 2, kMaxDrops = 2, kMaxBolts = 48, kBursts = 40;
  static constexpr int kMaxBricks = 254;  // their numbers fit in a byte of the map

  enum class Side : uint8_t { BOTTOM, LEFT, RIGHT };
  enum class Power : uint8_t { BALLS, WIDE, FIRE };  // what a capsule gives: more balls, a wide paddle, a fire ball

  struct PadRule {
    Side side;
    int line;  // the row or column of the paddle's face
  };
  struct Rules {
    int width, height;
    int wall;      // thickness of the walls at the display's edges, 0 for none (the balls then bounce off the edges)
    int gap;       // between two bricks: part of the brick before it, so that no ball slips between them
    int ball;      // a ball's side, in pixels
    float paddle;  // a paddle's length
    float speed;   // of a ball, in pixels per step, when the level is on time
    int drops;     // chances in 100 that a broken brick frees a capsule, when the level is on time
    int balls;     // at most, at once
    int serve;     // balls served by each paddle
    int trail;     // positions kept behind a ball
    bool twin;     // the lasers fire from both ends of the paddle, or from its middle
    int pads;
    PadRule pad[kMaxPads];
  };

  struct Brick {
    int16_t x, y;
    uint8_t w, h;
    Rgb color;
    uint8_t hits;  // still needed to break it, 0 once broken
    int16_t hit_step;
  };
  struct Pad {
    int line;
    int normal;   // the axis the paddle faces (0: x, 1: y); it moves along the other
    int out;      // the way out of the display behind it, -1 or 1
    float pos;    // its middle
    float len;
    int wide_until, flash_step, score;
  };
  struct Ball {
    float p[2], v[2];  // its middle; its direction, of length 1
    float aim;         // where on the paddle it will be sent from, -1..1
    bool aimed, alive;
    uint8_t owner;  // the last paddle that hit it
    uint8_t trail_count, trail_head;
    float trail[kMaxTrail][2];
    // The i-th last position, 0 the most recent.
    const float *behind(int i) const { return trail[(trail_head + kMaxTrail - 1 - i) % kMaxTrail]; }
  };
  struct Drop {
    float p[2];
    Power power;
    uint8_t pad;
    bool gone;
  };
  struct Bolt {
    int16_t p[2];
    uint8_t pad;
    bool gone;
  };
  struct Burst {  // a brick just broken
    uint8_t brick;
    int16_t step;
    uint32_t seed;
  };

  // A new level: no brick yet (add_brick), then step() by step().
  void reset(const Rules &rules, uint32_t seed);
  void add_brick(int x, int y, int w, int h, Rgb color, int hits = 1);
  void step();

  const Rules &rules() const { return rules_; }
  uint32_t seed() const { return seed_; }
  int steps() const { return step_; }
  int left() const { return left_; }
  // The step at which the last brick broke, 0 before; and where it was.
  int cleared() const { return cleared_; }
  const float *last_brick() const { return last_; }
  // Balls that go through the bricks at this step.
  bool fire() const { return step_ < fire_until_ || step_ >= kLasers; }
  bool serving() const { return ball_count_ == 0 && step_ < serve_step_; }
  const std::vector<Brick> &bricks() const { return bricks_; }
  const Pad &pad(int i) const { return pads_[i]; }
  int ball_count() const { return ball_count_; }
  const Ball &ball(int i) const { return balls_[i]; }
  int drop_count() const { return drop_count_; }
  const Drop &drop(int i) const { return drops_[i]; }
  int bolt_count() const { return bolt_count_; }
  const Bolt &bolt(int i) const { return bolts_[i]; }
  int burst_count() const { return burst_count_ < kBursts ? burst_count_ : kBursts; }
  const Burst &burst(int i) const { return bursts_[i]; }

 private:
  static constexpr uint8_t kNoBrick = 255;

  float late_() const;
  float speed_() const;
  void mark_(const Brick &brick, uint8_t value);
  uint8_t brick_at_(int x, int y) const;  // kNoBrick outside
  int pick_();
  void smash_(int brick, int owner);
  void launch_(int pad, float slope);
  void shoot_(Ball &ball, const Pad &pad, float slope);
  void aim_(Ball &ball, const Pad &pad, float land);
  void steer_(int index);
  bool move_(Ball &ball, float distance);
  void move_drops_();
  void fire_lasers_();

  Rules rules_{};
  uint32_t seed_{0};
  Rng rng_;
  int step_{0}, total_{0}, left_{0}, cleared_{0}, serve_step_{0}, fire_until_{0};
  float radius_{0}, low_[2]{}, high_[2]{}, last_[2]{};
  std::vector<Brick> bricks_;
  std::vector<uint8_t> map_;  // the brick at each pixel
  Pad pads_[kMaxPads]{};
  Ball balls_[kMaxBalls]{};
  Drop drops_[kMaxDrops]{};
  Bolt bolts_[kMaxBolts]{};
  Burst bursts_[kBursts]{};
  int ball_count_{0}, drop_count_{0}, bolt_count_{0}, burst_count_{0};
};

}  // namespace fx
}  // namespace zilloscope
