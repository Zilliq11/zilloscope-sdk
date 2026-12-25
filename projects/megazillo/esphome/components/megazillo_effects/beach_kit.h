#pragma once
// What the three scenes of the beach share: Nessie and her visits, the llama on holiday, palms, gulls, a sailing boat,
// clouds, the light on things, and the times of what goes by. The figures are shapes, baked into a picture (toon.h).
#include <algorithm>
#include <cstdint>
#include <vector>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "pen.h"
#include "toon.h"

namespace megazillo {
namespace beach {

using zilloscope::Rgb;
namespace fx = zilloscope::fx;

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr Rgb kWhite{255, 255, 255};

// ======================= times and numbers =======================

// -1 to 1, there and back every `period` ms; shift: in 256ths of a turn.
inline float swing(uint64_t now, uint32_t period, float shift = 0) {
  return fx::wave(float(uint32_t(now % period)) * 256 / float(period) + shift);
}
// Where something is that goes a pixel every `ms`, in a world of `span` pixels that loops; from: where it began.
inline float drift(uint64_t now, uint32_t ms, uint32_t span, float from = 0) {
  return fx::wrapf(float(uint32_t(now % (uint64_t(ms) * span))) / float(ms) + from, float(span));
}
inline int whole(float v) { return fx::round_js(v); }
using fx::lerp;
inline int part256(float k) { return int(fx::clamp01(k) * 256); }
using pen::mixed;

// The light on things: what is left of each channel, in 256ths.
struct Light {
  int r{256}, g{256}, b{256};
  Rgb of(Rgb c) const { return Rgb(uint8_t(c.r * r >> 8), uint8_t(c.g * g >> 8), uint8_t(c.b * b >> 8)); }
};

// ======================= Nessie's visits =======================

enum class Outfit : uint8_t { BERET, BABY, HOLIDAY, PLAIN, TINY };  // TINY: the baby itself

// One a minute, 5 to 19 s into it; the same times in the three scenes.
struct Visit {
  static constexpr uint32_t kSlot = 60000, kLength = 30000;  // ms
  bool there{false};
  uint32_t index{0};
  float u{0};         // 0 to 1, in time
  float way{0};       // 0 to 1, along her way: slower in the middle
  bool looks{false};  // at us
  bool right{false};
  Outfit outfit{Outfit::PLAIN};

  static uint32_t start_of(uint32_t seed, uint32_t index) { return 5000 + hash32(seed, index, 77) % 14000; }  // in its slot
  static Visit at(uint32_t seed, uint64_t now);
};

// ======================= figures =======================

// The water over a figure: from the row line[x], only `under` 256ths of it show. No line: no water.
struct Water {
  const int16_t *line{nullptr};
  int under{0};
  int over(int x, int y) const { return line == nullptr || x < 0 || x >= kWidth || y < line[x] ? 256 : under; }
};

// Baking a figure is what costs most here: it is done once in kHold steps, and its picture, a function of the time of
// its pose alone, serves in between, at the place of the moment. Each large figure has its turn, so that no two of them
// are baked in the same step.
constexpr uint32_t kHold = 4;  // steps
constexpr uint64_t kStep = 33;  // ms
// The start of the pose shown `elapsed` ms after the start of the effect, for the figures of this turn.
inline uint64_t pose_of(uint64_t elapsed, uint32_t turn) {
  const uint64_t step = elapsed / kStep, holds = (step + kHold - turn) / kHold;
  return holds == 0 ? 0 : ((holds - 1) * kHold + turn) * kStep;
}

// Shapes, then their picture.
class Figure {
 public:
  static constexpr int kRoom = 5200;  // cells
  // toon: where the shapes go, shared by the figures; cells: room for kRoom of them, not its own.
  void start(toon::Toon &toon, uint8_t *cells);
  // Is there another picture to describe and bake: for another time, or another look (what changes at once)?
  bool due(uint64_t then, uint32_t look = 0);
  toon::Toon &describe(float scale);  // a new figure
  void bake();
  // The picture, its (0, 0) at (x, y), mirrored if it goes to the left; edge: the colour of its outline.
  void stamp(Pen &pen, int x, int y, bool left, const Light &light, Rgb edge, const Water &water = Water()) const;
  // The same in colours of one's own, k 256ths of it over what is there.
  void stamp(Pen &pen, int x, int y, bool left, const Rgb *palette, int k, const Water &water = Water()) const;
  const toon::Picture &picture() const { return picture_; }
  // false once a figure had no room (the tests look at it).
  bool fits() const { return fits_; }

 private:
  toon::Toon *toon_{nullptr};
  toon::Picture picture_;
  uint64_t then_{0};
  uint32_t look_{0};
  bool baked_{false};
  bool fits_{true};
};

extern const toon::Tones kSkin, kWool, kFace, kStraw;
extern const Rgb kSkinEdge, kWoolEdge;

struct Nessie {
  float x, y;     // the middle of her back, at the level of the water
  bool right;
  float scale;
  bool looks;
  Outfit outfit;
  bool flippers;  // seen, under the water
};
// Her and her baby, each with the time of its pose.
struct Family {
  Figure &her, &baby;
  uint64_t then, baby_then;
};
void draw(Pen &pen, const Family &family, const Nessie &nessie, const Light &light, const Water &water);

// The llama's head, its ears and its straw hat, added to a figure at (x, y); toward: 1 to the right, -1 to the left. wow:
// it has seen her, and lifts its sunglasses. They are drawn apart, once the figure is on the display.
void add_head(toon::Toon &toon, float x, float y, float toward, bool wow, uint64_t now);
void draw_glasses(Pen &pen, float x, float y, int toward, bool wow, const Light &light);

// ======================= around them =======================

// From its foot (x0, y0) to its crown (x1, y1), leaves of `length` pixels, in the wind.
void palm(Pen &pen, float x0, int y0, float x1, int y1, int length, uint64_t now, float shift, const Light &light);
void gull(Pen &pen, float x, float y, uint64_t now, Rgb color, bool large);
// toward: 1 to the right, -1 to the left; lamp: its lantern, 0 to 1.
void sail(Pen &pen, float x, int y, int toward, const Light &light, float lamp);
// Four clouds with a flat bottom, that drift.
void clouds(Pen &pen, uint32_t seed, uint64_t now, uint32_t pace, Rgb top, Rgb under, int k, int bottom);
void crab(Pen &pen, int x, int y, uint64_t now, bool stands, const Light &light);
void castle(Pen &pen, int x, int y, const Light &light);

}  // namespace beach
}  // namespace megazillo
