#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "toon.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "pen.h"

namespace megazillo {
namespace toon {

using namespace zilloscope;

namespace {

constexpr float kEdge = 1.05f;  // pixels of an outline of 1
constexpr float kLit = 0.62f, kShaded = -0.5f;  // an ellipse's tones, by how much a point of it faces up
constexpr uint8_t kInk = 1;     // the outline, in every palette

}  // namespace

// ======================= the description =======================

Toon &Toon::start(float scale) {
  // In points: the middle of the point i is at (i + 0.5) / kGrain pixels.
  const float k = scale * kGrain;
  matrix_ = {k, 0, 0, k, -0.5f, -0.5f};
  depth_ = shape_count_ = group_count_ = dot_count_ = corner_count_ = 0;
  palette_[0] = Rgb();
  palette_[kInk] = kOutline;
  color_count_ = 2;
  min_x_ = min_y_ = 1e6f;
  max_x_ = max_y_ = -1e6f;
  overflowed_ = false;
  return *this;
}

Toon &Toon::push(float x, float y, float turn, float stretch_x, float stretch_y) {
  if (depth_ == kDepth) {
    overflowed_ = true;
    return *this;
  }
  stack_[depth_++] = matrix_;
  const Matrix m = matrix_;
  const float co = fx::wave(turn + 64), si = fx::wave(turn);
  matrix_ = {(m.a * co + m.c * si) * stretch_x, (m.b * co + m.d * si) * stretch_x, (m.c * co - m.a * si) * stretch_y,
             (m.d * co - m.b * si) * stretch_y, m.a * x + m.c * y + m.e,           m.b * x + m.d * y + m.f};
  return *this;
}

Toon &Toon::pop() {
  if (depth_ > 0)
    matrix_ = stack_[--depth_];
  return *this;
}

Toon &Toon::group(float edge) {
  if (group_count_ == kGroups) {
    overflowed_ = true;
    return *this;
  }
  groups_[group_count_++] = {int16_t(shape_count_), int16_t(shape_count_), edge * kEdge * kGrain};
  return *this;
}

uint8_t Toon::color_(Rgb c) {
  for (int i = 1; i < color_count_; i++)
    if (palette_[i] == c)
      return uint8_t(i);
  if (color_count_ == kColors) {
    overflowed_ = true;
    return kInk;
  }
  palette_[color_count_] = c;
  return uint8_t(color_count_++);
}

Toon::Shape *Toon::add_(Kind kind, const Tones &tones) {
  if (shape_count_ == kShapes || group_count_ == 0) {
    overflowed_ = true;
    return nullptr;
  }
  Shape &shape = shapes_[shape_count_++];
  groups_[group_count_ - 1].end = int16_t(shape_count_);
  shape.kind = kind;
  shape.colors[0] = color_(tones.base);
  shape.colors[1] = color_(tones.light);
  shape.colors[2] = color_(tones.dark);
  shape.toned = shape.colors[0] != shape.colors[1] || shape.colors[0] != shape.colors[2];
  return &shape;
}

// Where a shape is, in points: its rows, and the frame of the picture.
void Toon::reach_(Shape &shape, float left, float right, float top, float bottom, float edge) {
  shape.top = int16_t(pen::ceil(top));
  shape.bottom = int16_t(pen::floor(bottom));
  shape.edge_top = int16_t(pen::ceil(top - edge));
  shape.edge_bottom = int16_t(pen::floor(bottom + edge));
  min_x_ = std::min(min_x_, left - edge);
  max_x_ = std::max(max_x_, right + edge);
  min_y_ = std::min(min_y_, top - edge);
  max_y_ = std::max(max_y_, bottom + edge);
}

// Of the ellipse whose half axes, turned and stretched, are the vectors u and v.
Toon::Oval Toon::oval_(Point u, Point v) {
  const float high2 = std::max(u.y * u.y + v.y * v.y, 1e-6f);
  return {(u.x * u.y + v.x * v.y) / high2, std::fabs(u.x * v.y - u.y * v.x) / high2, high2};
}

Toon &Toon::ellipse(float x, float y, float rx, float ry, const Tones &tones) {
  Shape *shape = add_(Kind::ELLIPSE, tones);
  if (shape == nullptr)
    return *this;
  const Matrix &m = matrix_;
  const float edge = groups_[group_count_ - 1].edge;
  const float grow = std::sqrt(std::fabs(m.a * m.d - m.b * m.c)), more = edge / grow;
  const Point u{m.a * rx, m.b * rx}, v{m.c * ry, m.d * ry};
  shape->from = m.at(x, y);
  shape->oval = oval_(u, v);
  shape->edge_oval = oval_({m.a * (rx + more), m.b * (rx + more)}, {m.c * (ry + more), m.d * (ry + more)});
  if (shape->toned) {
    const float inverse = 1 / (u.x * v.y - v.x * u.y);
    shape->tone_x = -(0.35f * v.y - 0.94f * u.y) * inverse;
    shape->tone_y = -(0.94f * u.x - 0.35f * v.x) * inverse;
  }
  const float wide = std::sqrt(u.x * u.x + v.x * v.x), high = std::sqrt(shape->oval.high2);
  reach_(*shape, shape->from.x - wide, shape->from.x + wide, shape->from.y - high, shape->from.y + high, edge);
  return *this;
}

Toon::Tube Toon::tube_(Point from, Point to, float r0, float r1) {
  Tube tube{};
  tube.r0 = r0;
  tube.r1 = r1;
  const float dx = to.x - from.x, dy = to.y - from.y, length = std::sqrt(dx * dx + dy * dy);
  if (!(length > 0.01f)) {  // a disc: no side
    for (Side &side : tube.sides)
      side = {1, 0, 0, 0};
    return tube;
  }
  const float nx = -dy / length, ny = dx / length;
  for (int i = 0; i < 2; i++) {
    const float k = i ? -1.0f : 1.0f;
    Point a{from.x + nx * r0 * k, from.y + ny * r0 * k}, b{to.x + nx * r1 * k, to.y + ny * r1 * k};
    if (a.y > b.y)
      std::swap(a, b);
    tube.sides[i] = {a.y, b.y, a.x, b.y - a.y > 1e-3f ? (b.x - a.x) / (b.y - a.y) : 0.0f};
  }
  return tube;
}

Toon &Toon::stroke(float x0, float y0, float x1, float y1, float r0, float r1, const Tones &tones) {
  Shape *shape = add_(Kind::STROKE, tones);
  if (shape == nullptr)
    return *this;
  const Matrix &m = matrix_;
  const float edge = groups_[group_count_ - 1].edge, turned = m.a * m.d - m.b * m.c, grow = std::sqrt(std::fabs(turned));
  const Point a = m.at(x0, y0), b = m.at(x1, y1);
  shape->from = a;
  shape->to = b;
  shape->tube = tube_(a, b, r0 * grow, r1 * grow);
  shape->edge_tube = tube_(a, b, r0 * grow + edge, r1 * grow + edge);
  if (shape->toned) {
    // Back to the figure's own directions, where the light comes from above.
    const float dx = x1 - x0, dy = y1 - y0, square = dx * dx + dy * dy, part = square > 0 ? 1 / square : 0;
    const float xx = m.d / turned, xy = -m.c / turned, yx = -m.b / turned, yy = m.a / turned;
    shape->along_x = (xx * dx + yx * dy) * part;
    shape->along_y = (xy * dx + yy * dy) * part;
    shape->low_x = yx;
    shape->low_y = yy;
    shape->fall = dy;
    shape->thick0 = r0 / 2;
    shape->thick1 = (r1 - r0) / 2;
  }
  const float ra = r0 * grow, rb = r1 * grow;
  reach_(*shape, std::min(a.x - ra, b.x - rb), std::max(a.x + ra, b.x + rb), std::min(a.y - ra, b.y - rb),
         std::max(a.y + ra, b.y + rb), edge);
  return *this;
}

Toon &Toon::polygon_(const Point *points, int count, const Tones &tones) {
  if (corner_count_ + count > kShapes) {
    overflowed_ = true;
    return *this;
  }
  Shape *shape = add_(Kind::POLYGON, tones);
  if (shape == nullptr)
    return *this;
  shape->toned = false;
  shape->first_corner = int16_t(corner_count_);
  shape->corners = int16_t(count);
  float left = 1e6f, right = -1e6f, top = 1e6f, bottom = -1e6f;
  for (int i = 0; i < count; i++) {
    const Point p = corners_[corner_count_++] = matrix_.at(points[i].x, points[i].y);
    left = std::min(left, p.x), right = std::max(right, p.x), top = std::min(top, p.y), bottom = std::max(bottom, p.y);
  }
  const float edge = groups_[group_count_ - 1].edge;
  for (int i = 0; i < count; i++) {
    const int corner = shape->first_corner + i, before = shape->first_corner + (i + count - 1) % count;
    rims_[corner] = tube_(corners_[before], corners_[corner], edge, edge);
  }
  reach_(*shape, left, right, top, bottom, edge);
  return *this;
}

Toon &Toon::dot(float x, float y, int w, int h, Rgb color) {
  if (dot_count_ == kDots) {
    overflowed_ = true;
    return *this;
  }
  const Point p = matrix_.at(x, y);
  dots_[dot_count_++] = {(p.x + 0.5f) / kGrain, (p.y + 0.5f) / kGrain, int16_t(w), int16_t(h), color_(color)};
  return *this;
}

// ======================= a row of points =======================

inline void Toon::fill_(uint8_t *row, float left, float right, uint8_t color) const {
  const int from = std::max(pen::ceil(left) - origin_x_, 0), to = std::min(pen::floor(right) - origin_x_, width_ - 1);
  for (int x = from; x <= to; x++)
    row[x] = color;
}

// Its columns on a row: from the disc of an end to that of the other, or to the sides between them.
inline bool Toon::tube_span_(const Tube &tube, Point from, Point to, float y, float &left, float &right) {
  left = 1e6f, right = -1e6f;
  const float dy0 = y - from.y, square0 = tube.r0 * tube.r0 - dy0 * dy0;
  if (square0 >= 0) {
    const float half = std::sqrt(square0);
    left = from.x - half, right = from.x + half;
  }
  const float dy1 = y - to.y, square1 = tube.r1 * tube.r1 - dy1 * dy1;
  if (square1 >= 0) {
    const float half = std::sqrt(square1);
    left = std::min(left, to.x - half), right = std::max(right, to.x + half);
  }
  for (const Side &side : tube.sides)
    if (y >= side.top && y <= side.bottom) {
      const float x = side.x + (y - side.top) * side.slope;
      left = std::min(left, x), right = std::max(right, x);
    }
  return left <= right;
}

void Toon::ink_(const Shape &shape, int row_y, uint8_t *row) const {
  const float y = float(row_y);
  if (shape.kind == Kind::ELLIPSE) {
    const float dy = y - shape.from.y, square = shape.edge_oval.high2 - dy * dy;
    if (square < 0)
      return;
    const float middle = shape.from.x + shape.edge_oval.slant * dy, half = shape.edge_oval.wide * std::sqrt(square);
    fill_(row, middle - half, middle + half, kInk);
    return;
  }
  float left, right;
  if (shape.kind == Kind::STROKE) {
    if (tube_span_(shape.edge_tube, shape.from, shape.to, y, left, right))
      fill_(row, left, right, kInk);
    return;
  }
  // A polygon: around each of its sides.
  const Point *corner = &corners_[shape.first_corner];
  const Tube *rim = &rims_[shape.first_corner];
  for (int i = 0, j = shape.corners - 1; i < shape.corners; j = i++)
    if (y >= std::min(corner[j].y, corner[i].y) - rim[i].r0 && y <= std::max(corner[j].y, corner[i].y) + rim[i].r0 &&
        tube_span_(rim[i], corner[j], corner[i], y, left, right))
      fill_(row, left, right, kInk);
}

void Toon::paint_(const Shape &shape, int row_y, uint8_t *row) const {
  const float y = float(row_y);
  if (shape.kind == Kind::POLYGON) {
    float cross[kCorners];
    int count = 0;
    const Point *corner = &corners_[shape.first_corner];
    for (int i = 0, j = shape.corners - 1; i < shape.corners; j = i++) {
      const Point a = corner[i], b = corner[j];
      if ((a.y > y) != (b.y > y))
        cross[count++] = (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x;
    }
    put_in_order(cross, count);
    for (int i = 0; i + 1 < count; i += 2)
      fill_(row, cross[i], cross[i + 1], shape.colors[0]);
    return;
  }
  if (shape.kind == Kind::ELLIPSE) {
    const float dy = y - shape.from.y, square = shape.oval.high2 - dy * dy;
    if (square < 0)
      return;
    const float middle = shape.from.x + shape.oval.slant * dy, half = shape.oval.wide * std::sqrt(square);
    const float left = middle - half, right = middle + half;
    fill_(row, left, right, shape.colors[0]);
    if (!shape.toned)
      return;
    // Along the row the light goes one way: a tone begins or ends at one column.
    const float lift = shape.tone_y * dy;
    if (std::fabs(shape.tone_x) < 1e-4f) {
      if (lift > kLit || lift < kShaded)
        fill_(row, left, right, shape.colors[lift > kLit ? 1 : 2]);
      return;
    }
    const float slope = 1 / shape.tone_x;
    const float lit = std::clamp(shape.from.x + (kLit - lift) * slope, left - 1, right + 1);
    const float shaded = std::clamp(shape.from.x + (kShaded - lift) * slope, left - 1, right + 1);
    if (slope > 0) {
      fill_(row, lit, right, shape.colors[1]);
      fill_(row, left, shaded, shape.colors[2]);
    } else {
      fill_(row, left, lit, shape.colors[1]);
      fill_(row, shaded, right, shape.colors[2]);
    }
    return;
  }
  float left, right;
  if (!tube_span_(shape.tube, shape.from, shape.to, y, left, right))
    return;
  if (!shape.toned) {
    fill_(row, left, right, shape.colors[0]);
    return;
  }
  const int from = std::max(pen::ceil(left) - origin_x_, 0), to = std::min(pen::floor(right) - origin_x_, width_ - 1);
  const float dx = float(from + origin_x_) - shape.from.x, dy = y - shape.from.y;
  float along = shape.along_x * dx + shape.along_y * dy, low = shape.low_x * dx + shape.low_y * dy;
  for (int x = from; x <= to; x++, along += shape.along_x, low += shape.low_x) {
    const float h = along < 0 ? 0.0f : along > 1 ? 1.0f : along;
    const float under = low - shape.fall * h, limit = shape.thick0 + shape.thick1 * h;
    row[x] = shape.colors[under < -limit ? 1 : under > limit ? 2 : 0];
  }
}

// ======================= the picture =======================

void Toon::bake(Picture &picture) {
  picture.whole = true;
  picture.colors = uint8_t(color_count_);
  std::copy(palette_, palette_ + color_count_, picture.palette);
  if (shape_count_ == 0 || !(min_x_ <= max_x_)) {
    picture.w = picture.h = 0;
    return;
  }
  const int left = pen::floor(pen::floor(min_x_) / float(kGrain)), top = pen::floor(pen::floor(min_y_) / float(kGrain));
  int w = pen::floor(pen::ceil(max_x_) / float(kGrain)) - left + 1;
  int h = pen::floor(pen::ceil(max_y_) / float(kGrain)) - top + 1;
  if (w > kWidest)
    w = kWidest, picture.whole = false;
  if (w * h > picture.room)
    h = picture.room / w, picture.whole = false;
  picture.w = int16_t(w), picture.h = int16_t(h), picture.left = int16_t(left), picture.top = int16_t(top);
  origin_x_ = left * kGrain;
  width_ = w * kGrain;

  uint8_t rows[kGrain][kWidest * kGrain];
  for (int j = 0; j < h; j++) {
    for (int g = 0; g < kGrain; g++) {
      uint8_t *row = rows[g];
      std::memset(row, 0, size_t(width_));
      const int y = (top + j) * kGrain + g;
      for (int i = 0; i < group_count_; i++) {
        const Group &group = groups_[i];
        if (group.edge > 0)
          for (int s = group.first; s < group.end; s++)
            if (y >= shapes_[s].edge_top && y <= shapes_[s].edge_bottom)
              ink_(shapes_[s], y, row);
        for (int s = group.first; s < group.end; s++)
          if (y >= shapes_[s].top && y <= shapes_[s].bottom)
            paint_(shapes_[s], y, row);
      }
    }
    // One colour a pixel: the outline from 4 points of 9, else the most seen, the first ones of the palette if equal.
    uint8_t *cell = picture.cells + j * w;
    const uint8_t *a = rows[0], *b = rows[1], *c = rows[2];
    for (int i = 0; i < w; i++, a += kGrain, b += kGrain, c += kGrain) {
      const uint8_t first = a[0];
      if (a[1] == first && a[2] == first && b[0] == first && b[1] == first && b[2] == first && c[0] == first &&
          c[1] == first && c[2] == first) {
        cell[i] = first;
        continue;
      }
      const uint8_t nine[9] = {a[0], a[1], a[2], b[0], b[1], b[2], c[0], c[1], c[2]};
      int inked = 0, best = 0, most = 0;
      for (const uint8_t v : nine)
        inked += v == kInk;
      if (inked >= 4) {
        cell[i] = kInk;
        continue;
      }
      for (const uint8_t v : nine) {
        int votes = 0;
        for (const uint8_t other : nine)
          votes += other == v;
        if (votes > most || (votes == most && v < best))
          most = votes, best = v;
      }
      cell[i] = uint8_t(best);
    }
  }
  for (int i = 0; i < dot_count_; i++) {
    const Dot &dot = dots_[i];
    const int x0 = fx::round_js(dot.x - float(dot.w) / 2) - left, y0 = fx::round_js(dot.y - float(dot.h) / 2) - top;
    for (int y = std::max(y0, 0); y < std::min(y0 + dot.h, h); y++)
      for (int x = std::max(x0, 0); x < std::min(x0 + dot.w, w); x++)
        picture.cells[y * w + x] = dot.color;
  }
}

}  // namespace toon
}  // namespace megazillo
