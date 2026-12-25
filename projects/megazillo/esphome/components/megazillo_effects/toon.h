#pragma once
// Cartoon figures made of simple shapes: ellipses, strokes that taper, polygons, in flat colours with a dark outline. A
// figure is described once per pose (Toon: shapes one over the other, moved, turned and stretched together), then baked
// into a picture of whole pixels (Picture), a byte each, which is what the effect draws.
//
// The shapes of a group share one outline, drawn around all of them: the neck runs into the body without a line. A pixel
// is looked at in 3 x 3 points and takes the colour that most of them have, the outline first: neat edges, no blend. A
// row of points is made of the spans of the shapes, two or three square roots each, never of distances: a figure of 26 x 26
// pixels and 20 shapes is baked in the time of a few hundred pixels of floats. Its picture is a function of the pose alone.
#include <cstdint>

#include "../zilloscope_gfx/color.h"

namespace megazillo {
namespace toon {

using zilloscope::Rgb;

// A flat colour, lighter where the shape faces up, darker below.
struct Tones {
  Rgb base, light, dark;
  constexpr Tones() = default;
  constexpr Tones(Rgb b, Rgb l, Rgb d) : base(b), light(l), dark(d) {}
  constexpr Tones(Rgb c) : base(c), light(c), dark(c) {}  // one tone; from a plain colour, on purpose
};

constexpr Rgb kOutline{34, 16, 30};

constexpr int kColors = 40;  // of a picture

// A baked figure. Its own (0, 0) is at the column -left and the row -top of its cells.
struct Picture {
  int16_t w{0}, h{0}, left{0}, top{0};
  uint8_t colors{0};
  bool whole{true};           // false: its cells had no room for all of it (the tests look at it)
  Rgb palette[kColors];       // by cell; 0: nothing there
  uint8_t *cells{nullptr};    // not its own: where the caller has room for `room` of them
  int32_t room{0};
  uint8_t cell(int x, int y) const { return cells[y * w + x]; }
};

struct Point {
  float x, y;
};

// Puts the few columns where the sides of a polygon cross a row in order.
inline void put_in_order(float *values, int count) {
  for (int i = 1; i < count; i++) {
    const float v = values[i];
    int j = i;
    for (; j > 0 && values[j - 1] > v; j--)
      values[j] = values[j - 1];
    values[j] = v;
  }
}

class Toon {
 public:
  // A new figure, `scale` pixels a unit.
  Toon &start(float scale);
  // What follows is placed, turned (256ths of a turn) and stretched, until pop().
  Toon &push(float x, float y, float turn = 0, float stretch_x = 1, float stretch_y = 1);
  Toon &pop();
  // The shapes that follow are over the ones before, with an outline of `edge` pixels around them all; 0: without.
  Toon &group(float edge = 1);
  Toon &ellipse(float x, float y, float rx, float ry, const Tones &tones);
  Toon &stroke(float x0, float y0, float x1, float y1, float r0, float r1, const Tones &tones);
  template<int N> Toon &polygon(const Point (&points)[N], const Tones &tones) {
    static_assert(N <= kCorners, "Toon::polygon: too many corners");
    return polygon_(points, N, tones);
  }
  // w x h whole pixels around (x, y), over all the shapes.
  Toon &dot(float x, float y, int w, int h, Rgb color);
  // Into `picture`, whose cells and room the caller gave.
  void bake(Picture &picture);
  // A shape, a colour, a push had no room since start() (the tests look at it).
  bool overflowed() const { return overflowed_; }

 private:
  static constexpr int kGrain = 3;  // points a pixel, each way
  static constexpr int kShapes = 48, kGroups = 24, kDots = 6, kDepth = 6, kCorners = 9;
  static constexpr int kWidest = 128;  // pixels of a picture

  struct Matrix {
    float a, b, c, d, e, f;
    Point at(float x, float y) const { return {a * x + c * y + e, b * x + d * y + f}; }
  };
  // The span of an ellipse on a row at dy from its middle: slant * dy, plus or minus wide * sqrt(high2 - dy^2).
  struct Oval {
    float slant, wide, high2;
  };
  // A stroke: a disc at each end, and between them the two sides that touch them.
  struct Side {
    float top, bottom, x, slope;  // the rows it crosses; its column at `top`
  };
  struct Tube {
    float r0, r1;
    Side sides[2];
  };
  enum class Kind : uint8_t { ELLIPSE, STROKE, POLYGON };
  struct Shape {
    Kind kind;
    uint8_t colors[3];  // base, light, dark
    bool toned;
    int16_t top, bottom, edge_top, edge_bottom;  // rows of points, without and with the outline
    Point from, to;                              // an ellipse's middle; the ends of a stroke
    Oval oval, edge_oval;
    Tube tube, edge_tube;
    // The tone: of an ellipse, light = tone_x * dx + tone_y * dy; of a stroke, how far (0 to 1) along it, and how much
    // lower than its axis, both from dx and dy.
    float tone_x, tone_y;
    float along_x, along_y, low_x, low_y, fall, thick0, thick1;
    int16_t first_corner, corners;  // of a polygon; the rim_ of the same number goes from the corner before to this one
  };
  struct Group {
    int16_t first, end;
    float edge;
  };
  struct Dot {
    float x, y;
    int16_t w, h;
    uint8_t color;
  };

  Toon &polygon_(const Point *points, int count, const Tones &tones);
  uint8_t color_(Rgb c);
  Shape *add_(Kind kind, const Tones &tones);
  void reach_(Shape &shape, float left, float right, float top, float bottom, float edge);
  static Oval oval_(Point u, Point v);
  static Tube tube_(Point from, Point to, float r0, float r1);
  static bool tube_span_(const Tube &tube, Point from, Point to, float y, float &left, float &right);
  void ink_(const Shape &shape, int y, uint8_t *row) const;
  void paint_(const Shape &shape, int y, uint8_t *row) const;
  void fill_(uint8_t *row, float left, float right, uint8_t color) const;

  Matrix matrix_, stack_[kDepth];
  int depth_{0};
  Shape shapes_[kShapes];
  Group groups_[kGroups];
  Dot dots_[kDots];
  Point corners_[kShapes];
  Tube rims_[kShapes];
  int shape_count_{0}, group_count_{0}, dot_count_{0}, corner_count_{0};
  Rgb palette_[kColors];
  int color_count_{0};
  float min_x_, max_x_, min_y_, max_y_;  // of the points reached
  int origin_x_{0}, width_{0};           // in points, of the picture being baked
  bool overflowed_{false};
};

}  // namespace toon
}  // namespace megazillo
