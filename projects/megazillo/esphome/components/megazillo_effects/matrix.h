#pragma once
#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

// Glyph rain: 48 columns x 11 rows of 3x5 glyphs generated from the seed, each column with its own speed, trail
// fade and depth; white heads, green fading trails, glyphs changing under the trail now and then. Ported from the
// animation lab (MatrixAnim). Each column falls once per period of its own, its speed, fade and depth drawn for that
// fall (cycles.h): a cell's brightness is the time since the head last passed it, so that a mirror joining late draws
// the same rain.
// Options: style megazillo (this rain, the default) or origin (the Zillominee's original effect, its integer noise: lines
// falling over a dark green background, scaled to 64 rows: 20 to 80 rows long, the longer falling faster; per column
// the lines are found first, a few hashes, then only their pixels drawn); speed.
class MatrixEffect : public zilloscope::Effect {
 public:
  explicit MatrixEffect(const zilloscope::Params &params);
  const char *type() const override { return "matrix"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  // One fall of a column: where its head starts (rows, above the top), its speed (rows/s), its fade (brightness
  // units/ms) and its depth.
  struct Fall {
    float head0, speed, rate;
    int dim;
  };
  Fall fall_(int c, uint32_t cycle) const;
  void origin_(zilloscope::Canvas &canvas, uint64_t now);

  bool origin_on_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint8_t line_[4][80][2]{};  // origin: a line's red and green, per length (20, 40, 60, 80) and distance

  static constexpr int kCols = 48, kRows = 11, kGlyphs = 48;
  static constexpr uint32_t kGlyphChangeMs = 20000;  // a lit cell changes its glyph about this often
  uint16_t glyph_[kGlyphs]{};
  uint32_t seed_{0};
  uint32_t period_[kCols]{}, offset_[kCols]{};  // ms: each column falls once per period
};

// Adds the "matrix" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_matrix(zilloscope::Registry &registry);

}  // namespace megazillo
