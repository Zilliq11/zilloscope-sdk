#pragma once
// The llamas of the "llamas" effect (llamas.h): volumes (spheres that sweep a segment, ellipsoids) seen from any side,
// their coats, and the three ways of drawing them. A llama's own space: x = forward, y = down, z = its own side; a
// heading of 0 looks right, a quarter turn looks away from us, minus a quarter turn looks at us (radians).
#include <cstddef>
#include <cstdint>
#include <vector>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace llamas {

using zilloscope::Rgb;
using zilloscope::fx::Colorf;

constexpr float kPi = 3.14159265f;
// The sine and the cosine of an angle in radians, on the core's table.
inline float sine(float a) { return zilloscope::fx::wave(a * zilloscope::fx::kUnits); }
inline float cosine(float a) { return zilloscope::fx::wave(a * zilloscope::fx::kUnits + 64); }
inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
// A draw in [0, 1) from the seed and up to three numbers.
inline float draw(uint32_t seed, uint32_t a, uint32_t b = 0, uint32_t c = 0) {
  return float(hash32(seed, a, b, c) >> 8) / 16777216.0f;
}
// The grain of a place, in [0, 1).
inline float grain(int x, int y) { return float(hash_xy(uint32_t(x), uint32_t(y)) >> 8) / 16777216.0f; }

enum class Style : uint8_t { PIXEL, WOOL, WEAVING };

// PAPER: a llama made of rows of paper fringes, with sweets inside. INCA: a hat and a blanket. SHORN: just out of the
// shearer's hands. FRINGE: its hair over its eyes.
enum class Kind : uint8_t { PLAIN, INCA, PAPER, SHORN, FRINGE };
struct Coat {
  Rgb wool, face, leg, muzzle;
  Kind kind;
  bool spotted, fronted;  // `extra` is the colour of its spots, or of its neck and head
  Rgb extra;
  Rgb puff;  // the hair that stays on its head
};
constexpr int kPlainCoats = 8, kRareCoats = 4, kCoats = kPlainCoats + kRareCoats;
extern const Coat kCoatList[kCoats];  // the plain ones first
extern const Rgb kThreads[5];         // of the woven things
extern const Rgb kFringes[5];         // of the paper llama, and its sweets

enum class Role : uint8_t { NONE, WOOL, FACE, LEG, MUZZLE, PUFF, WOVEN, HAT, POMPOM, DARK, SHINE, PINK, GUM };

struct Point {
  float x, y, z;
};
struct Shape {
  Point a, b;      // the two ends of the segment; b = the three radii of an ellipsoid
  float r, r1;     // the radius at each end
  Role role;
  bool ellipsoid;
};

struct Model {
  static constexpr int kMost = 64;
  Shape shapes[kMost];
  int count{0};
  Point eyes[2];  // of a whole llama: a pixel each, drawn after the shapes
  int eye_count{0};
  Point eye_centre;

  void sweep(Point a, Point b, float r, Role role, float r1 = -1);
  void ball(Point at, Point radii, Role role);
};

// A whole llama, its feet at y = 13.
struct Pose {
  float graze = 0;     // its neck, from up (0) to the grass (1)
  float gait = 0, stride = 0;  // its walk: the phase of its legs (turns), how far they go
  float run = -1;      // its gallop: 0 to 1 through a stride, negative when it does not
  float look = 0;      // the turn of its head on its neck (radians)
  float pitch = 0;     // nose up (radians)
  float ear = 0;       // ears laid back
  float chew = 0;
  float dive = 0;      // the fall: nose to the ground, rump in the air
  float kick = 0;      // its hind legs, in the fall (radians)
};
void body(Model &model, const Coat &coat, const Pose &pose);

// The head alone, from near, looking along x.
struct Mood {
  float jaw = 0, chewing = 0;  // the turn of the jaw, how much it chews
  float puff = 0;              // full cheeks
  float back = 0;              // ears laid back
  float open = 0.7f;           // eyes
  float mouth = 0;
  float gum = 0;               // the radius of its bubble
  bool stuck = false;          // the gum on its nose, after
};
void head(Model &model, const Coat &coat, float heading, const Mood &mood);

constexpr int kHeadWide = 128, kHeadHigh = 80;  // the largest sprite

// A model drawn: its pixels around its origin, each with its colour and how much it covers.
class Sprite {
 public:
  void start(int most_wide, int most_high);  // the room it takes, once
  // Puts it on the display, its origin at (cx, cy), rounded to a pixel (to a stitch for the llamas of the weaving that
  // are drawn from near).
  void stamp(Pen &pen, float cx, float cy) const;

 private:
  friend class Painter;
  std::vector<uint8_t> pixels_;  // red, green, blue, cover in 255ths
  int most_wide_{0}, most_high_{0};
  int left_{0}, top_{0}, wide_{0}, high_{0};
  int step_{1};
};

// Draws a model into a sprite: the nearest surface of each pixel, found shape by shape within its own box, from the
// nearest shape to the farthest (what is behind is left at once), then the colour of the surfaces that are seen.
class Painter {
 public:
  void start();
  // s: its scale; near: the head from near; lowest: the last row that can be seen, from the origin.
  void draw(Sprite &sprite, const Model &model, const Coat &coat, Style style, float s, float heading, bool near = false,
            int lowest = 64);

 private:
  struct Cell {
    float z;
    int8_t nx, ny;  // the normal of a swept sphere, in 127ths (an ellipsoid's is worked out with its colour)
    uint8_t shape;  // kNothing outside
    uint8_t edge;   // outside: how far the nearest shape is, in 64ths of a pixel
  };
  static constexpr uint8_t kNothing = 255;
  static constexpr int kMostCells = kHeadWide * kHeadHigh;
  std::vector<Cell> cells_;
};

}  // namespace llamas
}  // namespace megazillo
