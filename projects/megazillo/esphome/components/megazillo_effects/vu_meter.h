#pragma once
#include <cstdint>
#include <memory>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

class Pen;

// What every machine shows of the sound: a level that has the weight of a needle, a peak that holds, lamps that go down
// when the room is quiet. A step is 33 ms, a level goes from 0 (the quiet of the room) to 1 (a loud noise).
struct VuEar {
  static constexpr int kDim = 90, kStop = 100;  // steps of silence before the lamps go down, before a tape stops

  float needle{0}, speed{0};  // it goes past its mark, never off the scale: -0.02 to 1.04
  float peak{0};              // up at once, held, then back slowly: a second needle
  float high{0};              // the highest, held longer, then down at an even pace: the mark of a bar
  float glow{0};              // the level, smoothed
  float awake{1};             // the lamps: 1, down to 0.3 in the silence
  float needle_before{0}, peak_before{0};  // one step before: what a speed under 1 shows on the way
  uint8_t hold{0}, fall{0};   // steps that the peak still holds; steps since the highest
  uint8_t over{0};            // the red lamp: 10 while it is loud, then down to 0
  uint8_t quiet{0};           // steps of silence so far, counted up to 200

  // A level that is not a number counts as silence, one out of its range as the nearest end.
  void step(float level);
  void save(zilloscope::ByteWriter &out) const;
  // False if what it reads cannot be an ear.
  bool load(zilloscope::ByteReader &in);
};

// The grain of a front: a smooth noise from 0 to 1, read row by row. Its knots are drawn from a hash.
class VuGrain {
 public:
  static constexpr int kKnots = 28;
  // Row y of a grain (each `layer` is another one), for x from `first` on, over `count` knots.
  void row(int layer, float y, int first, int count);
  float at(float x) const;

 private:
  int first_{0};
  float knots_[kKnots];
};

// A machine: vu_meter_dials.h, vu_meter_deck.h.
class VuMachine {
 public:
  virtual ~VuMachine() = default;
  // Once: draws what it draws at random, and paints the front.
  virtual void start(zilloscope::Rng &rng) = 0;
  // After each step of the ear, `index` steps after the first one.
  virtual void step(const VuEar &ear, uint64_t index) = 0;
  // The whole picture. part: how far it is from the step before (0) to the last one (1).
  virtual void draw(Pen &pen, const VuEar &ear, float part) = 0;
  // What it remembers besides the ear. load: false, and nothing changed, if it cannot be read to its end.
  virtual void save(zilloscope::ByteWriter &out) const = 0;
  virtual bool load(zilloscope::ByteReader &in) = 0;
};

// What the microphone hears, on the front of an old machine. The display gives one level, not a left and a right: each
// machine shows it twice, as a level and as a peak. The mic capability is required, and live: a mirror follows the
// effect from a snapshot of what it remembers (a few numbers) and the levels sensed since. The colours, the scale and
// the tapes are in vu_meter_art.h.
// Options: style (dials: two needles and a red lamp, the default; cassette: a deck, its bars, its tape that stops when
// the room is quiet); finish (of the dials: random, drawn at the start, the default; or a name of vu::kFinishes);
// speed.
class VuMeterEffect : public zilloscope::Effect {
 public:
  explicit VuMeterEffect(const zilloscope::Params &params);
  const char *type() const override { return "vu_meter"; }
  zilloscope::EffectCapabilities capabilities() const override;
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void draw_step(zilloscope::Canvas &canvas, const zilloscope::EffectContext &ctx) override;
  bool saves_state() const override { return true; }
  void save_state(zilloscope::ByteWriter &out) const override;
  bool load_state(zilloscope::ByteReader &in) override;

 private:
  uint64_t steps_(uint64_t elapsed_ms) const;

  bool cassette_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  VuEar ear_;
  std::unique_ptr<VuMachine> machine_;
};

// Adds the "vu_meter" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_vu_meter(zilloscope::Registry &registry);

}  // namespace megazillo
