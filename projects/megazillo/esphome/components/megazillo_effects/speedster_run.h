#pragma once
// The runs of the speedster effect: the course and what the hare does on it. No drawing here (speedster.cpp).
#include <cstdint>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {
namespace speedster {

// A size of the hare, and how it moves then: lengths in pixels, speeds in pixels per step of 33 ms.
struct Build {
  int tall;
  float pace;    // at a run
  int loop;      // radius of the loops
  float jump;    // speed upwards when it jumps
  float fall;    // added downwards at each step
  int gap;       // the hole that a spring throws it over
  bool follows;  // the camera goes up and down the loops with it: they are taller than the display
};
inline constexpr Build kLargeBuild = {27, 6.2f, 33, 5.4f, 0.44f, 120, true};
inline constexpr Build kSmallBuild = {16, 5.6f, 23, 4.6f, 0.4f, 96, false};

// A run of the hare, from its seed, its number and the size of the hare alone. The ground is laid piece by piece while
// the hare runs on it (hills, loops, springs, machines to bounce on, a jump), then comes the gate. A run is worked out
// step by step, by as many calls of work() as one likes. A picture shows what is ahead of the hare, where only its own
// way tells the places of the rings and of the machines: the run has to be worked out further than that (shows()).
// x goes to the right from the start of the course, y downwards, in pixels; `at` counts the steps of the run.
class Run {
 public:
  static constexpr int kSlot = 1380;    // steps of a run, 45.5 s: a mirror that joins late replays the last 60 s
  static constexpr int kLong = 9216;    // columns of ground, for the longest runs (tests/speedster_run_test.cpp)
  static constexpr int kNever = 32767;  // a step that does not come

  enum class Pose : uint8_t { REST, RUN, DASH, BALL, LEAP, DONE };
  // The hare at a step, and the camera: small numbers, a run holds 1380 of them.
  struct Step {
    int16_t camera_x, camera_y;  // the top left corner of the display
    int16_t x, y;                // its feet, from that corner, in 64ths of a pixel
    int16_t turn;                // its slope, clockwise, in 64ths of a step of the sine table (256 a turn)
    Pose pose;
    uint8_t stride : 2;  // which of the four steps of its run
    bool fast : 1;       // it leaves a trail
    bool slow : 1;       // its scarf falls
  };
  struct Ring {
    float x, y;
    int at;  // when it is taken
  };
  struct Machine {
    float x, y;  // under it
    bool flies;
    int at;  // when the hare bounces on it
  };
  struct Loop {
    int x, y;  // its lowest point
  };
  struct Spring {
    int x, y;
    int at;  // when it throws the hare, kNever before it has
  };
  struct Puff {  // of dust, where it lands
    float x, y;
    int at;
  };

  // The run `number`; nothing is worked out yet.
  void begin(const Build &build, uint32_t seed, uint32_t number);
  // Its next steps, `steps` of them at most.
  void work(int steps);
  void finish() { work(kSlot); }
  int worked_out() const { return at_; }  // steps
  bool ready() const { return at_ == kSlot; }
  // Whether the display can be drawn at that step: no later step puts anything there.
  bool shows(int at) const {
    constexpr int kDisplay = 192, kBeyond = 60;  // columns; what stands beyond the edge and is seen in part
    constexpr int kBack = 100;                   // where the hare goes back to, in a loop, and more
    return ready() || (at < at_ && x_ > float(steps_[at].camera_x + kDisplay + kBeyond + kBack));
  }

  uint32_t seed() const { return seed_; }
  uint32_t number() const { return number_; }
  const Build &build() const { return build_; }
  const Step &step(int at) const { return steps_[at]; }

  int length() const { return length_; }  // columns of ground
  bool hole(int x) const { return ground_[inside_(x)] == kHole; }
  // The height of the ground: whole, or as it is; asked only where there is no hole.
  int ground(int x) const { return (ground_[inside_(x)] + kUnit / 2) >> kUnitBits; }
  float height(int x) const { return float(ground_[inside_(x)]) / kUnit; }

  int gate() const { return gate_; }        // where it is, kNever as long as nobody knows
  int gate_at() const { return gate_at_; }  // when the hare goes through it, or kNever
  int ring_count() const { return ring_count_; }
  const Ring &ring(int i) const { return rings_[i]; }  // in the order it takes them
  int machine_count() const { return machine_count_; }
  const Machine &machine(int i) const { return machines_[i]; }
  int loop_count() const { return loop_count_; }
  const Loop &loop(int i) const { return loops_[i]; }
  int strip_count() const { return strip_count_; }
  int strip(int i) const { return strips_[i]; }  // the first column of a strip that throws it forward
  int spring_count() const { return spring_count_; }
  const Spring &spring(int i) const { return springs_[i]; }
  int puff_count() const { return puff_count_; }
  const Puff &puff(int i) const { return puffs_[i]; }

  static constexpr int kRings = 224, kMachines = 24, kLoops = 24, kStrips = 16, kSprings = 12, kPuffs = 16;

 private:
  static constexpr int kUnitBits = 5, kUnit = 1 << kUnitBits;  // the ground's heights, in 32nds of a pixel
  static constexpr int16_t kHole = 32767;
  static constexpr int kEvents = 16;  // to come: those of two pieces at most

  enum class Piece : int { HILLS, LOOP, DOWN, UP, SPRING, MACHINES, JUMP, TWO_LOOPS };
  static constexpr int kPieces = 8;
  enum class Mode : uint8_t { GROUND, LOOP, AIR };
  enum class What : uint8_t { RINGS, STRIP, LOOP, SPRING, JUMP, MACHINES };
  struct Event {  // what happens when the hare reaches a place
    int x;
    What what;
    uint8_t count;  // of rings, of machines
    bool flies;     // one machine in two
  };

  int inside_(int x) const { return x < 0 ? 0 : x >= length_ ? length_ - 1 : x; }
  void lay_(float height);
  void flat_(int columns);
  void slope_(int columns, int down);
  void hole_(int columns);
  void loop_();
  void piece_(Piece piece);
  void lay_ahead_();
  void expect_(int x, What what, int count = 0, bool flies = false);
  void meet_(const Event &event);
  void on_ground_(float want, bool stopping);
  void in_loop_();
  void in_air_();
  void film_(float before);
  void advance_();

  Build build_{};
  uint32_t seed_{0}, number_{0};
  zilloscope::Rng rng_;
  int at_{0};
  // The course
  int length_{0};
  int level_{0};  // the height where the next piece begins
  int last_{-1};  // the last piece
  int gate_{kNever}, gate_at_{kNever};
  bool gated_{false};  // the course is whole, the gate at its end
  Event events_[kEvents];
  int event_first_{0}, event_count_{0};  // a ring buffer
  // The hare
  Mode mode_{Mode::GROUND};
  Pose pose_{Pose::REST};
  float x_{0}, y_{0}, speed_{0}, turn_{0}, rise_{0};  // rise_: its speed downwards, in the air
  float around_{0};                                   // a loop, in steps of the sine table
  int loop_x_{0};
  bool curled_{false}, flies_{false}, done_{false};
  int bounces_{0}, dash_{0}, row_{0};  // machines to bounce on, steps of a dash, rings of a row: what is left of them
  bool ring_{false};                   // it takes one at this step
  float camera_x_{0}, camera_y_{0}, lead_{0};

  int ring_count_{0}, machine_count_{0}, loop_count_{0}, strip_count_{0}, spring_count_{0}, puff_count_{0};
  Ring rings_[kRings];
  Machine machines_[kMachines];
  Loop loops_[kLoops];
  int strips_[kStrips];
  Spring springs_[kSprings];
  Puff puffs_[kPuffs];
  Step steps_[kSlot];
  int16_t ground_[kLong];
};

}  // namespace speedster
}  // namespace megazillo
