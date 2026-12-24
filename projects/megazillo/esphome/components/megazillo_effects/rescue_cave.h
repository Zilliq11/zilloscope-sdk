#pragma once
// A level of the rescue (rescue.h): the cave, and the gnomes who go through it by themselves; no drawing here. The
// levels that are shown are in rescue_draws.h: in those, everybody gets home in time.
#include <cstdint>
#include <cstring>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {

// A level, played step by step from its draw alone. Three floors, one above the other, walked to the right, then to the
// left, then to the right again. The gnomes fall in one by one at the top left; each walks straight on, climbs and goes
// down small steps, turns back at walls and at the edge of the water. Where the way is cut, the first who gets there is
// given a job: a bridge, a tunnel, a shaft, a ramp, a bomb; behind who builds a bridge or lays a bomb, another one
// holds the others back. Everything is in whole numbers: places in pixels, times in steps.
class RescueCave {
 public:
  static constexpr int kSlot = 1740;  // steps
  static constexpr int kWide = 192, kHigh = 64, kFloors = 3, kCrowd = 20;
  static constexpr int kHatch = 17;                   // the column where they fall in
  static constexpr int kFirst = 74, kEvery = 13;      // the step of the first one, then between two of them
  static constexpr int kFuse = 64;                    // how long a bomb burns
  static constexpr int kGlide = 12;                   // pixels: who falls from higher opens a parachute
  static constexpr int kDoorHalf = 8;                 // pixels of flat ground on each side of the door
  static constexpr int kMostJobs = 16, kMostPools = 6, kMostBombs = 4, kMostDug = 8;

  enum class Task : uint8_t { BRIDGE, TUNNEL, SHAFT, RAMP, BOMB, HOLD };
  struct Job {
    Task task;
    int8_t floor, dir;  // who comes along this floor, in this direction, gets it
    int16_t x;          // there
    int16_t length;     // a bridge: its pixels
    int16_t wall;       // a bomb: the middle of the wall it opens
    int8_t reach;       // a bomb: the radius of its blast
    int8_t with;        // to hold the others back: while that job is done
    int8_t who;         // the gnome, -1 before
    int16_t done;       // the step when it was, 0 before
  };
  struct Gnome {
    int16_t x, y;    // its middle, the ground under its feet
    int8_t dir;      // 1 to the right, -1 to the left
    int8_t floor;
    int8_t job;      // -1 without
    uint8_t pace;    // it walks two steps out of three
    bool falls;
    int16_t fallen;  // pixels, in this fall
    int16_t since;   // the step when it got its job
    int16_t made;    // what is done of it, in the unit of each
    int16_t walked;  // pixels
    int16_t home;    // the step when it got there, 0 on the way
  };
  struct Pool {
    int16_t x, y, w, h;
    int8_t floor;
  };
  struct Bomb {
    int16_t x, y, at;
    int8_t job;
    int16_t blown;  // the step when it blew up, 0 before
  };
  enum class Kind : uint8_t { CRUMBS, LANDING, BLAST };
  struct Event {
    Kind kind;
    int8_t size;  // how many crumbs; the reach of the blast
    int16_t at, x, y;
  };
  static constexpr int kRecent = 50;  // how long an event is kept
  struct Box {
    int16_t left, top, right, bottom;  // all included
  };

  void begin(uint32_t draw);
  void step();

  int at() const { return at_; }             // steps played
  int end() const { return end_; }           // when they were all home, 0 until then
  int home() const { return home_; }         // how many are
  uint32_t grain() const { return grain_; }  // of the noise that this cave is made of: its picture takes it too

  // What stops somebody: rock, a plank, the sides and the bottom of the display; not what is above it.
  bool solid(int x, int y) const { return x < 0 || x >= kWide || y >= kHigh || (y >= 0 && bit_(now_, x, y)); }
  // The same before anybody worked there. Solid now and not then: a plank of a bridge.
  bool was_solid(int x, int y) const { return x < 0 || x >= kWide || y >= kHigh || (y >= 0 && bit_(before_, x, y)); }
  // The first row of rock of a floor at the start, in this column.
  int ground(int floor, int x) const { return ground_[floor][x]; }

  int job_count() const { return job_count_; }
  const Job &job(int i) const { return jobs_[i]; }
  int gnome_count() const { return gnome_count_; }
  const Gnome &gnome(int i) const { return gnomes_[i]; }
  int pool_count() const { return pool_count_; }
  const Pool &pool(int i) const { return pools_[i]; }
  int bomb_count() const { return bomb_count_; }
  const Bomb &bomb(int i) const { return bombs_[i]; }
  int event_count() const { return event_count_; }
  const Event &event(int i) const { return events_[(first_event_ + i) % kMostEvents]; }  // the oldest first
  int door_x() const { return door_x_; }
  int door_y() const { return door_y_; }
  int busy() const { return busy_; }  // the last one who was given a job, as long as it works; or -1

  // Where the ground has changed in the last step.
  int dug_count() const { return dug_count_; }
  const Box &dug(int i) const { return dug_[i]; }

  // A noise of 0 to 1023: a draw for each point of a grid, and smooth between two points along x.
  static int noise(uint32_t grain, int x, int cell, int row);

 private:
  static constexpr int kMostEvents = 64, kWords = kWide / 32;
  using Rows = uint32_t[kHigh][kWords];  // a bit for each pixel

  static bool bit_(const Rows &rows, int x, int y) { return rows[y][x >> 5] >> (x & 31) & 1; }
  void set_(int x, int y, bool rock);
  bool clear_(int x, int y);  // whether there was something to take away

  void lay_floors_();
  int roof_(int floor, int x) const;
  int crust_(int floor, int x) const;
  void cut_(int floor, int n, Task task);
  void open_way_down_(int floor);
  void set_door_(int floor);
  void add_job_(Task task, int floor, int x);

  static int floor_of_(int y);
  bool take_job_(int who);
  void leave_job_(Gnome &gnome);
  void finish_(int job);
  void work_(int who);
  void build_(Gnome &gnome);
  void bore_(Gnome &gnome);
  void sink_(Gnome &gnome);
  void slope_(Gnome &gnome);
  void lay_bomb_(Gnome &gnome);
  void blow_up_(Bomb &bomb);
  void fall_(Gnome &gnome);
  bool stands_(Gnome &gnome) const;
  void walk_(int who);
  bool at_the_water_(int x, int y) const;
  bool held_back_(const Gnome &gnome) const;
  void tell_(Kind kind, int x, int y, int size);
  void changed_(int left, int top, int right, int bottom);

  zilloscope::Rng rng_;
  uint32_t grain_{0};
  int at_{0}, end_{0}, home_{0}, busy_{-1};
  int door_x_{0}, door_y_{0};
  Rows now_, before_;
  int8_t ground_[kFloors][kWide];
  Job jobs_[kMostJobs];
  Pool pools_[kMostPools];
  Bomb bombs_[kMostBombs];
  Gnome gnomes_[kCrowd];
  Event events_[kMostEvents];
  Box dug_[kMostDug];
  int job_count_{0}, pool_count_{0}, bomb_count_{0}, gnome_count_{0}, dug_count_{0};
  int first_event_{0}, event_count_{0};
};

}  // namespace megazillo
