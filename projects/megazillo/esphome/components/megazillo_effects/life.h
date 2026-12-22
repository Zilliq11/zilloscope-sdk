#pragma once
#include <cstdint>
#include <vector>

#include "../zilloscope/effect.h"
#include "../zilloscope/params.h"
#include "../zilloscope/registry.h"
#include "../zilloscope_fx/fx.h"
#include "../zilloscope_fx/life.h"

namespace megazillo {

// Conway's Game of Life, its births flashing and its dead leaving trails. A chapter lasts 22 s, then a ring of light
// clears the board for the next one; chapter n is played from a hash of the seed and of n, and found again from its
// first step by a mirror that joins late. The rules and the light are the core's (zilloscope_fx/life.h); here are the
// seeds and the drawing.
// Options: style colonies (five colours that grow, meet and take land from each other, a cell per pixel, the default),
// mandala (seeds with two mirrors that Life keeps, a kaleidoscope whose colours flow from the middle) or machines (the
// famous patterns, 2 x 2 pixels per cell, four scenes in turn: two glider guns, ZILLO dissolving, a fleet of
// spaceships, pulsars hit by gliders); speed.
class LifeEffect : public zilloscope::Effect {
 public:
  explicit LifeEffect(const zilloscope::Params &params);
  const char *type() const override { return "life"; }
  void start(zilloscope::Canvas &canvas, zilloscope::Rng &rng) override;
  void render(zilloscope::Canvas &canvas, uint64_t elapsed_ms, uint32_t dt_ms, zilloscope::Rng &rng) override;

 private:
  enum class Style : uint8_t { COLONIES, MANDALA, MACHINES };

  void begin_(uint32_t chapter);
  void begin_colonies_();
  void begin_mandala_();
  void begin_machines_();
  void mirror_(int x, int y);
  uint32_t scene_() const { return (chapter_ + seed_ % 4) % 4; }  // machines: in turn, from any of them
  void tick_();
  void visit_colonies_();
  void visit_mandala_();
  void visit_machines_();
  void tick_land_(bool fading);
  void draw_colonies_(uint8_t *out);
  void draw_mandala_(uint8_t *out);
  void draw_machines_(uint8_t *out);

  Style style_;
  zilloscope::fx::Pace pace_;  // the speed option, in thousandths
  uint32_t seed_{0};
  uint32_t chapter_{0};
  int step_{-1};  // the last step of the chapter played, -1 before the first
  bool begun_{false};
  zilloscope::fx::Life life_;
  zilloscope::fx::LifeLight light_;
  // colonies and mandala: the levels of colour and of white for each light, 1024 being the full one
  uint16_t bright_[256]{}, white_[256]{};
  // colonies: how much of its colony's colour the land of each cell keeps
  std::vector<uint8_t> land_;
  uint8_t land_wear_[256]{}, land_fade_[256]{};
  uint16_t dim_[256]{}, soil_[256]{}, tint_[256]{};
  uint8_t ground_[5][256][3]{};  // the colour of the land alone, by colony
  // mandala: the distance of each pixel to the middle, and the hue there at the chapter's start
  std::vector<uint8_t> distance_;
  int hue_{0};
  // machines: the colours of the light, by scene
  std::vector<uint8_t> palette_;
};

// Adds the "life" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_life(zilloscope::Registry &registry);

}  // namespace megazillo
