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
  void tick_land_();
  void fade_land_();
  void draw_colonies_(uint8_t *out);
  // the colonies' drawing, four cells at a time: a row, then its groups with some light or with none, and a cell
  void draw_row_(uint8_t *out, const uint8_t *cells, const uint8_t *light, const uint8_t *land,
                 const uint8_t *halo) const;
  void draw_dark_(uint8_t *out, uint32_t kinds, uint32_t lands, uint32_t halos) const;
  void draw_lit_(uint8_t *out, uint32_t kinds, uint32_t lights, uint32_t lands, uint32_t halos) const;
  void draw_cell_(uint8_t *out, uint32_t tribe, uint32_t light, uint32_t land, uint32_t glow) const;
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
  // mandala: the levels of colour and of white for each light, 1024 being the full one
  uint16_t bright_[256]{}, white_[256]{};
  // colonies: how much of its colony's colour the land of each cell keeps
  std::vector<uint8_t> land_;
  uint8_t land_wear_[256]{}, land_fade_[256]{}, land_fade2_[256]{};  // after a step: worn, faded; after two
  int land_fades_{0};  // the steps of the end of a scene that the land has not taken yet
  // colonies, the drawing. Tables read together are kept together, their entries a power of two wide: the chip then
  // finds one with a shift and an addition, and a loop has few addresses to keep.
  struct ByLight {    // by the light of a cell
    uint16_t bright;  // its level of colour, 1024 being the full one
    uint16_t dim;     // what a trail adds
    uint16_t white;   // its level of white
    uint16_t soil;    // all ones while the tone of the land still shows under the light, else 0
  };
  struct ByLand {  // by the land of a cell
    uint16_t tint, soil;
  };
  ByLight by_light_[256]{};
  ByLand by_land_[256]{};
  uint8_t land_level_[256]{};  // the level of a land without light: its tint and its soil
  uint32_t tone_[5][4]{};      // the colour of a colony: red, green, blue
  uint32_t dark_[5 * 256]{};   // a cell without light, by colony then by level: its three bytes, as the canvas has them
  // mandala: the distance of each pixel to the middle, and the hue there at the chapter's start
  std::vector<uint8_t> distance_;
  int hue_{0};
  // machines: the colours of the light, by scene
  std::vector<uint8_t> palette_;
};

// Adds the "life" effect type to the registry (called by the generated configuration when the YAML uses it).
void register_life(zilloscope::Registry &registry);

}  // namespace megazillo
