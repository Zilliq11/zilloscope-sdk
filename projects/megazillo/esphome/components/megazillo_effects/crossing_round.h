#pragma once
// A round of the crossing (crossing.h): the lanes, what moves on them, and the animals who cross by themselves; no
// drawing here. The rounds that are shown are in crossing_draws.h: in those, everybody gets home in time.
#include <cstdint>

#include "../zilloscope_gfx/rng.h"

namespace megazillo {

// A round, played step by step from its place, the number of its animals and its draw alone. Sixteen lanes, crossed
// from left to right: grass or pavement, roads, rails, water. What moves on a lane follows from the step alone. An
// animal hops from lane to lane or along its own; it looks five moves ahead and takes the way that leads furthest. On
// water it goes with what carries it. Nobody is hurt: whoever is bumped, or falls in the water, flies off and starts
// again. Everything is in whole numbers: a length in 256ths of a pixel, a time in steps.
class CrossingRound {
 public:
  static constexpr int kSlot = 1000;                      // steps
  static constexpr int kLanes = 16, kWide = 12, kSpan = 64;  // pixels: a lane across, and along
  static constexpr int kMost = 10;                        // animals
  static constexpr int kOne = 256;                        // a pixel
  static constexpr int kHop = 7, kTakeOff = 3;            // the steps of a hop, those still over the lane it leaves
  static constexpr int kFlight = 44;                      // how long who is bumped flies
  static constexpr int kStart = 50;                       // when the first one goes

  enum class Ground : uint8_t { SOIL, ROAD, RAILS, WATER };
  // A vehicle, or what floats: `at` its back or its front, whichever is first along the lane, at step 0.
  struct Thing {
    uint8_t ride, paint;  // of crossing_art.h
    int16_t at, length;   // pixels
  };
  struct Lane {
    static constexpr int kMostThings = 12, kMostTrees = 3, kLongest = 224;
    Ground ground;
    uint8_t thing_count, tree_count;
    int16_t speed;   // a step, below 0 towards the top of the display
    int16_t loop;    // pixels: everything comes back after that
    int16_t before;  // of these, those above the display
    int16_t train;   // rails: where the train is at step 0; it is `before` pixels long
    Thing things[kMostThings];
    uint8_t trees[kMostTrees];  // pixels, their middle
    // Along the loop, pixel by pixel. Water: whether something carries there. Road: the pixels that an animal can let
    // pass before a vehicle is on it, itself included; 0 under a vehicle.
    uint8_t room[kLongest];
  };
  struct Animal {
    uint8_t kind;    // of crossing_art.h
    int16_t starts;  // the step when it sets out
    int8_t lane;
    int32_t at;      // along the lane, its middle
    int16_t hopped;  // the step when it left the ground, 0 on its feet
    int8_t to;       // the lane it hops to
    int16_t aside;   // pixels, along the lane, in this hop
    int16_t rests, waited;
    int16_t bumped;  // the step when it was, 0 when it does not fly
    bool wet;        // bumped: fallen in the water
    bool turned;     // it goes back
    int16_t home;    // the step when it got there, 0 on the way
    uint8_t homes;   // how many times
  };
  enum class Kind : uint8_t { DUST, RIPPLE, SPLASH, BUMP, HOME };
  struct Event {
    Kind kind;
    int8_t lane;
    int16_t at;
    int32_t along;
  };
  static constexpr int kRecent = 40;  // how long an event is kept

  void begin(int place, int animals, uint32_t draw);
  void step();

  int place() const { return place_; }
  int at() const { return at_; }    // steps played
  int end() const { return end_; }  // when they were all home, 0 until then
  int trips() const { return count_ == 1 ? 2 : 1; }  // one alone crosses twice
  int bumps() const { return bumps_; }
  int animal_count() const { return count_; }
  const Animal &animal(int i) const { return animals_[i]; }
  const Lane &lane(int i) const { return lanes_[i]; }
  int event_count() const { return event_count_; }
  const Event &event(int i) const { return events_[(first_event_ + i) % kMostEvents]; }  // the oldest first
  int looks() const { return looks_; }  // the places looked at in the last step: what thinking cost

  // How far a lane has moved at a step, in whole pixels, the same for all that is on it.
  static int moved(const Lane &lane, int t) { return (lane.speed * t + kOne / 2) >> 8; }
  // Where a thing is on the display, in pixels: from -before, off the display, on.
  static int where(const Lane &lane, const Thing &thing, int t);
  // The steps before the train is there, 0 while it goes by.
  static int train_comes_in(const Lane &lane, int t);
  // May an animal be there at that step? On water: only on something; elsewhere: under nothing.
  bool fits(int lane, int along, int t) const;

 private:
  static constexpr int kMostEvents = 64;
  static constexpr int kEdge = 1382;  // the middle of an animal stays that far from both ends of a lane
  enum class Move : uint8_t { NONE, FORWARD, WAIT, LEFT, RIGHT, BACK };

  void lay_();
  void plant_(Lane &lane);
  void fill_(Lane &lane, int toward);
  void couple_(Lane &lane, int toward);
  static void measure_(Lane &lane);

  bool stays_(const Lane &lane, int along, int from, int to) const;
  bool carried_(const Lane &lane, int along, int t) const;
  bool can_(Move move, int lane, int along, int t, int &to, int &there, int &then) const;
  int look_(int lane, int along, int t, int deep, int beat, Move *first);

  void think_(Animal &animal, int t);
  void hop_(Animal &animal, int t);
  void land_(Animal &animal, int t);
  void bump_(Animal &animal, int t, bool wet);
  void tell_(Kind kind, int lane, int along, int t);

  zilloscope::Rng rng_;
  int place_{0}, count_{0}, at_{0}, end_{0}, homes_{0}, bumps_{0}, looks_{0};
  Lane lanes_[kLanes];
  Animal animals_[kMost];
  Event events_[kMostEvents];
  int first_event_{0}, event_count_{0};
};

}  // namespace megazillo
