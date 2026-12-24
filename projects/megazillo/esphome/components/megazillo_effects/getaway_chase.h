#pragma once
// A job of the getaway (getaway.h): a car that is taken, a chase through the city, the paint shop, and out again in
// another colour. No drawing here.
//
// - Plan: what is known when the job begins. The way through the streets, how fast the car goes along it, where each
//   police car joins in, the road block. It follows from the seed and the number of the job, and is worked out a piece
//   at a time, so that the next job can be got ready while this one is shown.
// - Chase: what is played step by step from the job's first one. The traffic, how the car keeps out of its way, the
//   police behind it, the eye above it.
#include <cstdint>
#include <vector>

#include "../zilloscope_gfx/rng.h"
#include "getaway_art.h"
#include "getaway_city.h"

namespace megazillo {
namespace getaway {

// A job, in steps of 33 ms: 50 s. When the car leaves, when the alarm goes, when each star comes.
inline constexpr int kJob = 1515, kSetOff = 112, kAlarm = 300, kStars = 4, kStarAt[kStars] = {kAlarm, 450, 640, 850};
inline constexpr int kCopterAt = kStarAt[2] + 60;
// After the car is in the shop: its new colour, the way out, what is written.
inline constexpr int kShutAfter = 66, kPaintedAfter = 30, kOutAfter = 72, kSeenAfter = 78, kDoneAfter = 150;
inline constexpr int kLeap = 26;  // steps in the air

struct Point {
  float x, y;
};
// Somewhere on a way. angle: on the sine table, 0 to the right, 64 down.
struct Place {
  float x{0}, y{0}, angle{0};
};
struct Node {
  int16_t x, y;
};

// A way along the streets, its corners rounded. It is walked a pixel at a time: a distance s from its start.
class Way {
 public:
  static constexpr int kBend = 13, kArc = 20;  // the radius of a corner, its length

  explicit Way(int most_nodes);
  // Each node shares its column or its row with the one before.
  void lay(const Node *nodes, int count);
  int length() const { return length_; }
  // aside: to the right of the way.
  Place at(float s, float aside = 0) const;
  // How far the next corner starts, or 0 in a corner; at least `most` when there is none nearer.
  int corner_ahead(int s, int most) const;
  // Where a node is along the way: the middle of its corner when it has one.
  int node(int i) const { return nodes_[size_t(i)].at; }
  bool turns(int node) const { return nodes_[size_t(node)].corner; }
  // The place `far` pixels after a node, along the way.
  int after(int i, int far) const { return node(i) + far - (turns(i) ? kBend - kArc / 2 : 0); }

 private:
  struct Leg {
    int16_t from;      // along the way
    int16_t x, y;      // its start, or the middle of its circle
    int16_t angle;     // at its start
    int8_t dx, dy;     // straight on
    int8_t turn;       // 0: straight; 1: to the right, -1: to the left
  };
  struct Passed {
    int16_t at;
    bool corner;
  };
  size_t leg_at_(int s) const;

  std::vector<Leg> legs_;
  std::vector<Passed> nodes_;
  int length_{0};
};

class Plan {
 public:
  static constexpr int kPolice = 4, kMostNodes = 56;

  // Where a police car comes from: a side street, then the way of the car on the run, some way behind it. It may miss a
  // corner and end there.
  struct Route {
    Way entry{3};    // the side street, up to the next node of the way
    int joined{0};   // from there, on the way: s + shift
    int shift{0};
    int leaves{0};   // on the way: where it goes straight on instead of turning
    int stops{0};    // the same: where it ends its run, 0 when it does not
    int begins{0};   // the step at which it sets off
    float lane{0};   // to the right of the way: two by two, they never overlap
    Place at(const Way &way, float s, float aside) const;
  };

  void begin(uint32_t seed, uint32_t number, int district);
  // One piece more; false when there was none left.
  bool work();
  bool ready() const { return stage_ == READY; }

  uint32_t number() const { return number_; }
  uint32_t seed() const { return seed_; }
  int district() const { return district_; }
  const City &city() const { return city_; }

  const Way &way() const { return way_; }
  const Way &way_out() const { return way_out_; }  // from the shop
  // How far the car on the run is at a step, and by how much it goes on.
  float reached(int step) const { return reached_[step]; }
  float speed(int step) const { return step ? reached_[step] - reached_[step - 1] : 0; }
  int parked() const { return parked_; }  // the step at which it is in the shop
  int leaps() const { return leaps_; }    // the one at which it leaves the ground, -1 when there is no road block
  // The road block, along the way, 0 when there is none; the street it closes, and the one before it on the left.
  int block() const { return block_; }
  int block_row() const { return block_row_; }
  int block_column() const { return block_column_; }
  int block_toward() const;             // how the car comes to it: 1 going right, -1 going left
  static constexpr int kRampEnds = 17;  // before it
  const Route &route(int i) const { return routes_[i]; }

  int paint() const { return paint_; }
  int next_paint() const { return next_paint_; }
  const char *words() const { return kJobs[words_]; }

 private:
  enum Stage : uint8_t { WALK, DRIVE, BLOCK, POLICE, BUILD, READY };
  static constexpr int kDrive = 200;  // steps of the drive worked out at once

  int draw_(int n) { return int(rng_.below(uint32_t(n))); }
  void walk_();
  void drive_(int to);
  bool passes_(int column, int row, bool across, int but) const;
  void find_block_();
  void send_police_(int i);
  int step_at_(float s) const;  // the first one that has gone this far; kJob when none has

  uint32_t seed_{0}, number_{0};
  int district_{0};
  zilloscope::Rng rng_;
  Stage stage_{READY};
  int piece_{0}, long_{0};

  Streets streets_{};
  Shop shop_{};
  Node nodes_[kMostNodes];
  struct Crossing {
    int8_t column, row;
  } crossings_[kMostNodes];
  int node_count_{0}, last_{0};  // last: the node where the police goes past the shop

  Way way_{kMostNodes}, way_out_{3};
  float reached_[kJob + 1]{};
  float speed_{0};
  int parked_{0}, leaps_{-1}, block_{0}, block_row_{0}, block_column_{0};
  Route routes_[kPolice];
  bool swapped_{false};  // the first one keeps to the left
  int paint_{0}, next_paint_{0}, words_{0};
  City city_;
};

class Chase {
 public:
  static constexpr int kMostCars = 44, kPolice = Plan::kPolice, kMarks = 2 * 260, kMarkAge = 260;
  static constexpr int kMostPops = 6, kPopAge = 34;
  static constexpr float kPopRise = 0.3f;  // pixels of the display a step
  static constexpr int kWalkers = 6;  // around each block

  struct Car {
    float x, y, angle, speed;
    float dx, dy, spin;   // once it is bumped
    float lane;           // the middle of its lane, across its street
    int16_t bumped;       // the step at which it was, 0: it drives
    uint16_t sparks;      // a draw
    float spark_x, spark_y;
    bool across;          // along a street that goes across the display
    int8_t toward, street;
    VehicleKind kind;
    uint8_t paint;
  };
  struct Cruiser {
    bool here{false}, wreck{false};
    float s{-1}, speed{0};
    int since{0};       // steps since it ended its run
    float x{0}, y{0}, angle{0}, air{0};
  };
  struct Mark {
    int16_t x, y, step;  // 8ths of a pixel
  };
  struct Pop {  // what a feat brings
    float x, y;
    int step, money;
  };
  struct Walker {
    float x, y;
    bool down;  // on a side of its block that goes down
    bool hidden;  // gone inside: there is no room left for it
    uint32_t draw;
  };

  Chase();
  // zoom: as the option says, 0 for the one that follows the speed.
  void begin(const Plan &plan, float zoom);
  void step();
  int at() const { return at_; }  // steps played

  // All of this is at the last step played.
  const Plan &plan() const { return *plan_; }
  const std::vector<Car> &cars() const { return cars_; }
  const Cruiser &cruiser(int i) const { return police_[i]; }
  const Place &hero() const { return hero_; }
  float hero_speed() const { return hero_speed_; }
  bool inside() const;           // the car is in the shop, or its driver not in it yet
  float air() const { return air_; }  // how high the car on the run is, when it leaps over the road block
  float eye_x() const { return eye_x_; }
  float eye_y() const { return eye_y_; }
  float zoom() const { return zoom_; }
  float shake() const { return shake_; }
  int money() const { return money_; }
  const Mark *marks() const { return marks_.data(); }
  int mark_count() const { return mark_count_; }
  int first_mark() const { return (next_mark_ - mark_count_ + kMarks) % kMarks; }  // they are in a ring
  const Pop *pops() const { return pops_; }
  int pop_count() const { return pop_count_; }
  // Whether those who go across have the green light at a crossing.
  bool green(int column, int row, bool across, int step) const;
  // Someone on the pavement around a block, who keeps away from what does not go straight.
  Walker walker(const City::Block &block, int i) const;

  size_t bytes() const { return cars_.capacity() * sizeof(Car) + marks_.capacity() * sizeof(Mark); }

 private:
  struct Danger {
    float x, y, c, s;  // which way it looks
    float half;        // its length
  };

  Place hero_at_(int step) const;
  static float air_of_(float leap);
  void step_police_();
  bool closed_(int street, float x, float near) const;
  void enter_traffic_(int step);
  void drive_car_(Car &car, int step);
  void bump_(Car &car, int step);
  void step_eye_(int step);
  void add_pop_(float x, float y, int step, int money);
  void find_dangers_();

  const Plan *plan_{nullptr};
  zilloscope::Rng rng_;
  int at_{0};
  float base_zoom_{1};  // 0: follows the speed
  std::vector<Car> cars_;
  Cruiser police_[kPolice];
  std::vector<Mark> marks_;  // a ring
  int mark_count_{0}, next_mark_{0};
  Pop pops_[kMostPops];
  int pop_count_{0};
  static constexpr int kMostDangers = kMostCars + kPolice + 1;
  Danger dangers_[kMostDangers];
  int danger_count_{0}, near_count_{0};  // people keep away from the first ones, which do not go straight

  Place hero_;
  float hero_speed_{0}, air_{0};
  float aside_{0}, lean_{0};  // where it is across the street, how much it turns its nose
  float eye_x_{0}, eye_y_{0}, zoom_{1}, shake_{0};
  int money_{0};
};

}  // namespace getaway
}  // namespace megazillo
