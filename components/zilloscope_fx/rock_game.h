#pragma once
// A field of rocks and a ship that plays by itself: the rules and the autopilot only, for any size (each project
// gives its world and its drawing). Lengths are in units of the world, a large rock being 21 across and a ship 9
// long: a project draws a unit as the pixels it wants. The world wraps: what leaves by a side comes back by the other.
// A wave lasts kSlot steps of 33 ms, whatever happens in it, and is played from its seed alone: any of its frames is
// found again by replaying the wave from its first step, so a mirror that joins late needs nothing older than the
// wave on screen. The field is always clear in time: a ring of light takes the rocks left at kRing.
// No trigonometry: the sine table, dot and cross products, square roots (the same floats on every platform).
#include <cstdint>

#include "../zilloscope_gfx/rng.h"
#include "fx.h"

namespace zilloscope {
namespace fx {

class RockGame {
 public:
  static constexpr int kStepMs = 33;
  static constexpr int kSlot = 1364;           // steps of a wave: 45 s
  static constexpr int kIntro = 45;            // the ships fly in, the rocks come from the edges
  static constexpr int kRing = kSlot - 138;    // the ring of light leaves a ship
  static constexpr int kLastRock = kRing - 80;  // no new rock from there: the ring always finds some
  static constexpr int kOutro = kSlot - 72;    // the ships turn and leave for the next wave, without wrapping any more
  static constexpr int kMaxShips = 2, kMaxRocks = 30, kMaxShots = 24, kBursts = 44;
  static constexpr int kBurstLife = 50;        // steps a burst is kept for the drawing, at least
  static constexpr float kRadius[3] = {3.2f, 6.0f, 10.5f};  // of a small, a medium and a large rock

  struct Rules {
    int width, height;  // the world
    int view_width, view_height;  // what a camera behind the first ship shows of it, 0: the whole world, no camera
    int ships;
    int rocks;   // large ones, at the start
    int mass;    // a new large rock comes when fewer shots than this would clear the field
    float pace;  // of the rocks, 1 as designed
    bool bonus;  // a saucer shot down gives a triple shot
  };

  struct Rock {
    float x, y, vx, vy;
    float angle, spin;  // 256 per turn
    int pending;        // a shot on its way should have reached it by this step
    uint16_t id;
    uint8_t size;   // 0 small, 1 medium, 2 large
    uint8_t shape, tint;  // 0..3, 0..2: for the drawing
    bool entering;  // still over the edge it comes from: not seen at the other one
  };
  struct Ship {
    float x, y, vx, vy, home;
    int angle;  // 0..255, 0 to the right, 64 down
    bool alive, burning;
    bool jumped;      // away in hyperspace, not destroyed
    int back;         // the step it comes back at
    int safe;         // nothing harms it before this step
    int cool, cruise, triple;  // steps: the next shot, the next burn for the pleasure of it, the end of the triple shot
    int heading, burn;  // the manoeuvre under way: burn steps to go, 0 for none
    int target;         // the rock it aims at, 0 the saucer, -1 nothing
    int lives, jumps, score;
  };
  struct Shot {
    float x, y, vx, vy;
    int end, born;
    int8_t owner;  // a ship, -1 the saucer
  };
  struct Saucer {
    float x, y, vx, vy;
    int born, fire, pending;
    bool here;
  };
  enum class Kind : uint8_t { ROCK, SHIP, SAUCER, JUMP };
  struct Burst {  // something just gone
    Kind kind;
    uint8_t size;  // of the rock; the ship's angle; for a jump, 0 away and 1 back
    uint8_t tint;  // of the rock; the ship's number
    int16_t step;
    float x, y, vx, vy;
    uint32_t seed;
  };
  struct Ring {
    float x, y;
    int step;  // when it left, -1 before
  };

  // A new wave, then step() by step().
  void reset(const Rules &rules, uint32_t seed);
  void step();

  const Rules &rules() const { return rules_; }
  int steps() const { return step_; }
  int rock_count() const { return rock_count_; }
  const Rock &rock(int i) const { return rocks_[i]; }
  const Ship &ship(int i) const { return ships_[i]; }
  int shot_count() const { return shot_count_; }
  const Shot &shot(int i) const { return shots_[i]; }
  const Saucer &saucer() const { return saucer_; }
  const Ring &ring() const { return ring_; }
  float ring_radius() const { return float(step_ - ring_.step) * ring_speed_(); }
  // The bursts, the oldest first.
  int burst_count() const { return burst_count_ < kBursts ? burst_count_ : kBursts; }
  const Burst &burst(int i) const { return bursts_[(burst_count_ - burst_count() + i) % kBursts]; }
  // Where the camera looks: never wrapped, so that a background can slide at its own depth.
  float camera_x() const { return camera_[0]; }
  float camera_y() const { return camera_[1]; }
  // The shorter way from a coordinate to another in a wrapped world (both within it).
  float across(float d) const { return wrap_(d, float(rules_.width)); }
  float down(float d) const { return wrap_(d, float(rules_.height)); }

 private:
  static constexpr int kHorizon = 48, kEvery = 3, kLooks = kHorizon / kEvery;  // steps the autopilot looks ahead
  static constexpr int kMaxHazards = kMaxRocks + 1 + kMaxShots;
  struct Hazard {
    float reach;
    int rock;                  // its index, -1 for the saucer and its shots
    float x[kLooks], y[kLooks];  // where it will be
  };
  struct Look {
    float room;  // the closest it comes to anything
    int at, who;
  };
  struct Lead {
    float x, y, time, distance;
  };

  static float wrap_(float d, float n) { return d > n / 2 ? d - n : d < -n / 2 ? d + n : d; }
  bool camera_on_() const { return rules_.view_width > 0; }
  // From x to the saucer: without a camera it crosses the world once, from an edge to the other, and does not wrap.
  float to_saucer_(float x) const { return camera_on_() ? across(saucer_.x - x) : saucer_.x - x; }
  float ring_speed_() const { return camera_on_() ? 5.5f : 2.7f; }
  void add_rock_(int size, float x, float y, float vx, float vy, int tint, bool entering);
  void enter_(int side);
  int hits_left_() const;
  void burst_(Kind kind, float x, float y, float vx, float vy, int size, int tint);
  void smash_(int index, int owner, float kx, float ky, bool whole);
  void move_rocks_();
  void look_at_hazards_();
  Look look_ahead_(const Ship &ship, int heading, int burn, float enough) const;
  bool lead_(const Ship &ship, float x, float y, float vx, float vy, bool wrapped, Lead &out) const;
  static void turn_to_(Ship &ship, float x, float y);
  void think_(Ship &ship, int index);
  void pilot_(Ship &ship, int index);
  void fire_(const Ship &ship, int index, int bend);
  void place_(Ship &ship);
  void fly_(Ship &ship, int index);
  void kill_(Ship &ship, int index);
  void fly_saucer_();
  void end_saucer_(int owner);
  void move_shots_();
  bool hit_(Shot &shot);
  void move_ring_();
  void move_camera_();

  Rules rules_{};
  Rng rng_;
  int step_{0}, last_entry_{0}, visits_[2]{};
  uint16_t ids_{0};
  float camera_[2]{};
  Rock rocks_[kMaxRocks]{};
  Ship ships_[kMaxShips]{};
  Shot shots_[kMaxShots]{};
  Burst bursts_[kBursts]{};
  Hazard hazards_[kMaxHazards]{};
  Saucer saucer_{};
  Ring ring_{};
  int rock_count_{0}, shot_count_{0}, burst_count_{0}, hazard_count_{0};
};

}  // namespace fx
}  // namespace zilloscope
