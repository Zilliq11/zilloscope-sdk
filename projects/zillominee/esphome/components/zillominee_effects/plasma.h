#pragma once
// The Zillominee's plasma, in four styles chosen by the option "style" (mock-up of 2026-11-27, the user kept four of
// its five proposals):
// - megazillo (default): Megazillo's plasma (plasma.cpp) as it is, three waves on an 8-bit sine table, a turning
//   rainbow;
// - rainbow: the classic plasma, slower and softer, four waves, one of them rings around a wandering centre;
// - lava: a lava lamp, six wax blobs rising, sinking and merging in a dark red glass, warmer at the bottom;
// - neon: only the plasma's contour lines, thin and bright, from magenta to cyan, on black.
//
// All four are stateless (kit.h): each frame is a function of the time since the effect started; angles are whole
// thousandths of a sine table step, so the waves never lose precision, even after days.
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/params.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

class PlasmaEffect : public zilloscope::Effect {
 public:
  enum class Style { MEGAZILLO, RAINBOW, LAVA, NEON };

  explicit PlasmaEffect(const zilloscope::Params &params);
  const char *type() const override { return "plasma"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  void megazillo_(zilloscope::Canvas &canvas, uint64_t now);
  void rainbow_(zilloscope::Canvas &canvas, uint64_t now);
  void lava_(zilloscope::Canvas &canvas, uint64_t now);
  void neon_(zilloscope::Canvas &canvas, uint64_t now);

  Style style_;
  zilloscope::fx::Pace pace_;             // thousandths of the mock-up's pace (option "speed", 1 = 1000)
  std::vector<float> light_;  // the frame being drawn, RGB as floats (rounded once)
  // The neon style's terms of the field, per sample column and row: a wave and a squared distance to the centre; and
  // per sum x + y (buffers kept to avoid allocations).
  struct Term {
    float wave, square;
  };
  std::vector<Term> columns_, rows_;
  std::vector<float> diagonals_;
};

// Adds the "plasma" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_plasma(zilloscope::Registry &registry);

}  // namespace zillominee
