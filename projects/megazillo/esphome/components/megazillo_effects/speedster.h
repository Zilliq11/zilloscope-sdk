#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "drawing.h"
#include "speedster_pipe.h"
#include "speedster_run.h"
#include "tour.h"

namespace megazillo {

class Pen;

namespace speedster {

enum ZoneIndex : int { MEADOW, CANYON, NEON, GLACIER };  // in the order of kZones (speedster_art.h)

// What the run and the pipe both draw.

// The heights of the hills behind a zone over 192 columns, from the column `first` (0 or more) of their world: the
// layer 0 is the farthest.
void hills_of(int zone, int layer, int first, float *heights);
// A ring that spins, r pixels from its middle to its edge.
void draw_ring(Pen &pen, float x, float y, int r, int at);
// A drawing turned around a point of it (foot_x, foot_y) that stays at (x, y); turn: clockwise, in steps of the sine
// table (256 a turn). part: 256 for its whole colours.
void draw_turned(Pen &pen, const Drawing &what, float x, float y, float foot_x, float foot_y, float turn,
                 const Inks &inks, int part = 256);
// The pen's letters, and ':' and '/'.
void write_label(Pen &pen, const char *text, int x, int y, zilloscope::Rgb color);
// The colours of the drawings.
const Inks &drawing_inks();

}  // namespace speedster

// A hare who runs very fast, another run every 45 s, in four zones in turn: a meadow, a canyon, a harbour at night, a
// glacier. Hills, loops, springs, machines to bounce on, rings to take, then the gate. The runs are in speedster_run.h,
// the pipe in speedster_pipe.h, the drawings in speedster_art.h.
// Options: style run (the hare 27 pixels tall, the camera goes round the loops with it, the default), course (16
// pixels tall, whole loops on the display) or pipe (seen from behind in a pipe, rings to take and bombs to avoid); zone
// (tour, the four in turn, the default, or the one to stay in: meadow, canyon, neon, glacier); hud (the rings and the
// time, on by default); speed.
class SpeedsterEffect : public zilloscope::Effect {
 public:
  explicit SpeedsterEffect(const zilloscope::Params &params);
  const char *type() const override { return "speedster"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

  int zone_of(uint32_t number) const;  // of a run
  int worked() const { return worked_; }  // steps of the runs worked out for the last picture

 private:
  static constexpr int kWidth = 192, kHeight = 64;
  static constexpr int kFade = 23;     // rows under the top of a hill where its colour settles
  static constexpr int kDeepest = 40;  // the same, in the ground
  static constexpr int kStrata = 128;  // columns of the ground's pattern
  static constexpr int kLoopReach = 42;  // from the middle of the largest loop to its outer edge
  static constexpr int kFar = 0, kNear = 1;
  struct View;  // a step of a run, and the pen

  const speedster::Run &run_of_(uint32_t number, int at);
  void cut_loop_();
  void paint_(int zone);

  void draw_run_(const View &view);
  void survey_(const View &view);
  void sky_(const View &view) const;
  void hills_(const View &view) const;
  void loops_(const View &view) const;
  void decor_(const View &view) const;
  void ground_(const View &view) const;
  void devices_(const View &view) const;
  void gate_(const View &view) const;
  void rings_(const View &view) const;
  void machines_(const View &view) const;
  void puffs_(const View &view) const;
  void hare_(const View &view) const;
  void board_(const View &view) const;
  void cards_(const View &view) const;

  bool large_, piped_;
  int stay_;  // in this zone, or kTour
  bool hud_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  int first_{0};  // zone

  // The run drawn and the next one, which is worked out while the first one is drawn; none for the pipe.
  std::vector<speedster::Run> runs_;
  int playing_{0}, shown_{0};  // which one is drawn, its last step drawn
  bool begun_{false};
  int worked_{0};
  std::unique_ptr<speedster::Pipe> pipe_;

  // The colours of the zone: its sky per row, its hills by the depth under their top (plain, then darker), its ground
  // by the depth under its edge (the two tones of its pattern).
  int zone_{-1};
  zilloscope::Rgb sky_rows_[kHeight];
  zilloscope::Rgb hill_tones_[2][2][kFade], soil_[2][kDeepest + 1];
  // The pattern of the ground: per column, a tone per bit, row after row, `period_` of them.
  uint32_t strata_[kStrata];
  int period_{1};
  // A quarter of the ring of a loop: a tone per pixel, and the columns it covers in each row.
  std::vector<uint8_t> loop_;
  uint8_t loop_from_[kLoopReach + 1], loop_to_[kLoopReach + 1];
  // Of this picture, per column: the first row of the hills and of the ground, kHeight over a hole.
  int16_t hill_top_[2][kWidth], ground_top_[kWidth];
};

// Adds the "speedster" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_speedster(zilloscope::Registry &registry);

}  // namespace megazillo
