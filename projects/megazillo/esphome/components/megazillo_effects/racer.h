#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "drawing.h"
#include "tour.h"

namespace megazillo {

class Pen;

// A stage of the racer, 45 s of road laid out from its seed and its number alone: the bends, the hills, what stands
// beside them, the other vehicles and the lanes that we take. Where everything is follows from the time: nothing is
// played, and a stage may be asked about any of its steps in any order.
// Lengths in metres. `t` is a time in steps of 33 ms since the stage began, fractions included; `z` a distance along
// the road since then; `x` a distance to the right of the middle of the road.
class RacerStage {
 public:
  enum Vehicle : int { CAR, MOTORBIKE, FORMULA };            // in the order of the option `vehicle`
  enum Place : int { COAST, DESERT, CITY, ALPS, CIRCUIT };   // in the order of `style` and of racer_art.h
  static constexpr int kPlaces = 4;                          // of the tour: all but the circuit
  static constexpr int kSlot = 1360;                         // steps
  static constexpr int kSlice = 4;                           // the road is made of slices of 4 m
  static constexpr int kSeen = 74;                           // slices ahead of us that are drawn
  static constexpr int kSlices = 768;                        // a stage at most, with what is seen past its end
  static constexpr float kLane = 3.4f, kHalf = 5.6f;         // a lane; the road, from its middle
  static constexpr int kIn = 64, kOut = 96;                  // the tunnels, at the beginning and at the end of a stage
  static constexpr int kLights = 96, kFinish = 1255;         // the grand prix: the start, the finish
  static constexpr int kCheckpoint = 600;                    // the arch of the other stages
  static constexpr float kAhead = 6.6f;                      // from the camera to the back of our vehicle

  // What the other vehicles are.
  enum Body : uint8_t { COUPE, VAN, TRUCK, RACING };
  struct Other {
    Body body;
    uint8_t paint;
    float x;
    int meet;       // the step when it is beside the camera
    float closing;  // the traffic: metres that we gain on it at each step
    float lead;     // the grand prix: metres between it and the camera on the grid
  };
  // Something beside the road: its number among what this place has, -1 for nothing; how far from the edge, 0 to 99.
  struct Thing {
    int8_t kind;
    uint8_t away;
  };
  static constexpr int kBendSign = 100;  // the kind of the sign of a bend, in every place

  explicit RacerStage(Vehicle vehicle);

  // stay: the place to stay in, or kTour; the grand prix has its circuit.
  void begin(uint32_t seed, uint32_t number, int stay = kTour);
  int place_in(uint32_t seed, uint32_t number, int stay) const;

  Vehicle vehicle() const { return vehicle_; }
  bool race() const { return vehicle_ == FORMULA; }
  int place() const { return place_; }
  uint32_t seed() const { return seed_; }
  int slices() const { return slices_; }        // of the stage itself
  int arch() const { return arch_; }            // the slice of the arch
  bool in_tunnel(float z) const { return !race() && (z < kIn || z > float(slices_ * kSlice - kOut)); }

  float distance(float t) const;                // z of the camera
  float x(float t) const;                       // of the lane we are in, or between two
  float drift(float t) const;                   // how fast we change, in metres per step
  float ours(float t) const;                    // x of our vehicle: a little ahead of the camera, that follows
  float width() const;                          // of our vehicle
  float length() const;
  float bend(int slice) const { return bend_[slice]; }
  float high(int slice) const { return high_[slice]; }
  float high_at(float z) const;
  float heading(float z) const;                 // all the bends until there
  Thing thing(int slice, int side) const { return things_[slice][side]; }  // side: 0 for the left, 1 for the right

  int other_count() const { return other_count_; }
  const Other &other(int i) const { return others_[i]; }
  float gap(const Other &other, float t) const;  // how far ahead of the camera it is
  int rank(float t) const;                       // ours in the grand prix, from 1

  static float width_of(Body body);
  static float length_of(Body body);

 private:
  static constexpr int kOthers = 60, kChanges = 34;
  struct Change {  // of lane
    float from, steps, x;
  };

  void lay_route_();
  void lay_road_(zilloscope::Rng &rng);
  void lay_things_();
  void lay_traffic_(zilloscope::Rng &rng);
  void lay_grid_(zilloscope::Rng &rng);
  void change_(float from, float steps, float x);
  // The step when it is no more than `ahead` metres from the camera.
  float when_(const Other &other, float ahead) const;

  Vehicle vehicle_;
  int place_{0};
  uint32_t seed_{0};
  int slices_{0}, arch_{0};
  float cruise_{0};                // our pace without its breathing, metres per step
  float route_[kSlot + 1];         // z of each step, the same for every stage
  float bend_[kSlices], high_[kSlices], heading_[kSlices + 1];
  Thing things_[kSlices][2];
  Other others_[kOthers];
  Change changes_[kChanges];
  int other_count_{0}, change_count_{0};
};

// A road race seen from behind, that plays by itself: bends, hills and traffic to overtake, a stage every 45 s, the
// places one after the other (the coast, the desert, the city at night, the mountains), a tunnel between two of them.
// The drawings are in racer_art.h.
// Options: vehicle car (an open car, the default), motorbike (it leans in the bends) or formula (the grand prix: the
// lights, seven cars to overtake, the finish, on a circuit of its own); style (tour, the four places in turn, the
// default, or the one to stay in: coast, desert, city, alps; not for the grand prix); hud (the time or the position,
// the speed, the name of the stage, on by default); speed.
class RacerEffect : public zilloscope::Effect {
 public:
  explicit RacerEffect(const zilloscope::Params &params);
  const char *type() const override { return "racer"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  static constexpr int kHeight = 64;
  static constexpr int kLoop = 520, kBackRows = 36;  // the scenery in the distance: a strip that comes round again
  static constexpr int kHazes = 16;                  // shades of what is far, from its own colours to those of the haze
  struct Tones {  // the colour of each letter, by its 6 low bits
    zilloscope::Rgb of[64];
  };
  struct Edge {  // a line across the road: the middle of the road on the display, pixels per metre
    float x, y, scale;
  };
  struct Slice {
    int number;
    float away;        // from the camera to its near edge
    Edge near, far;
    float x, x_far;    // of the middle of the road, in metres from where we look
    int cut;           // what stands there shows above this row only: the road in front hides the rest
  };
  struct Row {  // of the display, below the horizon
    float away, middle, scale;
  };
  struct Moment;  // the time and the place of a frame

  void begin_(uint32_t number);
  void paint_back_(uint32_t number);
  Moment look_(float t) const;
  int lay_out_(const Moment &now);

  void back_(Pen &pen, const Moment &now, int rows) const;
  void ground_(Pen &pen, const Moment &now, int top) const;
  void scene_(Pen &pen, const Moment &now) const;
  void beside_(Pen &pen, const Moment &now, const Slice &slice) const;
  void other_(Pen &pen, const Moment &now, const Slice &slice, const RacerStage::Other &other, float gap) const;
  void mouth_(Pen &pen, const Slice &slice) const;
  void tunnel_(Pen &pen, const Moment &now, const Slice &slice) const;
  void stand_(Pen &pen, const Drawing &drawing, const Tones &tones, float x, float y, float scale, int cut,
              bool mirrored = false) const;
  void ours_(Pen &pen, const Moment &now) const;
  void open_car_(Pen &pen, int x, int shake, float steer, int step) const;
  void motorbike_(Pen &pen, float x, int shake, float lean) const;
  void smoke_(Pen &pen, float x, int step) const;
  void snow_(Pen &pen, const Moment &now) const;
  void hud_(Pen &pen, const Moment &now) const;
  const Tones &hazed_(float away, float part = 1) const;

  int stay_;  // in this place, or kTour
  bool hud_on_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0}, number_{0};
  bool begun_{false};
  zilloscope::Rgb glare_[2];   // the light at the end of the tunnel: of this stage, of the next one
  RacerStage stage_;
  Tones tones_[kHazes + 1];
  std::vector<uint8_t> strip_;  // the distance: a tone per pixel, whose colour depends on the row
  Slice slices_[RacerStage::kSeen];
  Row rows_[kHeight];
};

// Adds the "racer" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_racer(zilloscope::Registry &registry);

}  // namespace megazillo
