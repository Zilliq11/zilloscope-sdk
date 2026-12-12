#pragma once
// The Zillominee's digital rain, in three styles chosen by the option "style" (mock-up of 2026-11-27, the user kept
// three of its five proposals):
// - rain (default): Megazillo's rain (matrix.cpp) at one LED per character; each column falls at its own pace, two
//   streams mixed, white heads, trails fading from white-green to green, their characters twinkling;
// - glyphs: Megazillo's glyphs shrunk to 3 x 4 LED, 9 columns of 5 characters written in place, mutating under the
//   trail;
// - origin: the original DisplayMatrixEffect (display_effect.h), line for line: four rains of lines 8 to 32 rows long
//   on a dark green background.
//
// All three are stateless (kit.h): each frame is a function of the time since the effect started. The original
// already was; its integer maths are kept, in 64 bits where it would have overflowed after hours.
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/registry.h"
#include "../zilloscope/params.h"
#include "../zilloscope_fx/fx.h"

namespace zillominee {

class MatrixEffect : public zilloscope::Effect {
 public:
  enum class Style { RAIN, GLYPHS, ORIGIN };

  explicit MatrixEffect(const zilloscope::Params &params);
  const char *type() const override { return "matrix"; }
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  static constexpr int kGlyphs = 48;

  void rain_(zilloscope::Canvas &canvas, uint64_t now);
  void glyphs_(zilloscope::Canvas &canvas, uint64_t now);
  void origin_(zilloscope::Canvas &canvas, uint64_t now);

  Style style_;
  zilloscope::fx::Pace pace_;             // thousandths of the mock-up's pace (option "speed", 1 = 1000)
  std::vector<float> light_;  // the frame being drawn, RGB as floats (rounded once)
  uint16_t glyph_[kGlyphs];   // 3 x 4 glyphs, 12 bits read from the top left, drawn from a hash once for all
};

// Adds the "matrix" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_matrix(zilloscope::Registry &registry);

}  // namespace zillominee
