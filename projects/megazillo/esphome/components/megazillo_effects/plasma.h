#pragma once
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"

namespace megazillo {

// The plasma, in three styles (the style option):
// - megazillo (the default): the classic sine plasma from a 256-entry lookup table, Megazillo's own;
// - lava: a lava lamp, thirteen blobs of wax rising and sinking in one wide tank (the Zillominee's lava lamp, redrawn
//   for 192 x 64);
// - neon: only the contour lines of a plasma field, magenta to blue (the Zillominee's neon, redrawn for 192 x 64).
// lava and neon work on tables: a blob is summed only within its reach, row by row, in integers (its squared distances
// per column and per row, a table of inverses), and the wax's colour read from a table; the neon's waves are tables
// per column, row and diagonal, and its rings one turn of a wave, computed once and read at the distance to a centre
// that moves by fractions of a pixel. Stateless: every frame is a function of the time (and, for lava, of the seed
// drawn at the start).
class PlasmaEffect : public zilloscope::Effect {
 public:
  explicit PlasmaEffect(const zilloscope::Params &params);
  const char *type() const override { return "plasma"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  enum class Style : uint8_t { MEGAZILLO, LAVA, NEON };
  struct Blob {
    uint32_t period;  // up and down the tank, ms
    float start;      // its place in that cycle at the start, 0..1
    uint32_t sway;    // its sideways sway, thousandths of a table step per second
    float column, amplitude;
    uint32_t square_radius;  // x 64
  };
  struct Wax {
    uint8_t r, g, b;
    uint16_t alpha;  // over the glass, 0..256
  };

  void megazillo_(zilloscope::Canvas &canvas, uint64_t now);
  void lava_(zilloscope::Canvas &canvas, uint64_t now);
  void neon_(zilloscope::Canvas &canvas, uint64_t now);

  Style style_ = Style::MEGAZILLO;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint8_t sine_[256];
  // lava
  std::vector<Blob> blobs_;
  std::vector<uint32_t> inverses_;  // 1 / (d^2 + 0.5) x 32768, d^2 in steps of 1/8 unit^2
  std::vector<uint32_t> columns_square_;  // a blob's dx^2 per column, in those steps
  std::vector<Wax> wax_;          // by field value, in steps of 1/64
  std::vector<uint16_t> field_;   // per pixel, x 1024
  // neon
  std::vector<float> columns_, rows_, diagonals_;
  std::vector<float> ring_;     // one turn of the rings' wave, in kRingSteps
  std::vector<float> squares_;  // per column: dx^2 to the rings' centre, dx in ring steps
  std::vector<zilloscope::Rgb> hues_;  // per 4 x 4 block
};

// Adds the "plasma" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_plasma(zilloscope::Registry &registry);

}  // namespace megazillo
