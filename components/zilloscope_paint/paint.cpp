#include "paint.h"

#include <algorithm>
#include <cstdlib>

#include "../zilloscope/bytes.h"
#include "../zilloscope_gfx/raster.h"

namespace zilloscope::paint {

namespace {

Rgb read_rgb(const uint8_t *p) { return Rgb(p[0], p[1], p[2]); }

// Pixels stamped by a line: one per step of its longer axis.
uint32_t line_pixels(int dx, int dy) { return uint32_t(std::max(std::abs(dx), std::abs(dy))) + 1; }

// Walks a batch: calls draw for each operation when canvas is set; its work, or -1.
int32_t walk(Canvas *canvas, const uint8_t *ops, size_t length) {
  uint32_t work = 0;
  size_t at = 0;
  while (at < length) {
    const uint8_t code = ops[at];
    const size_t left = length - at - 1;
    const uint8_t *p = ops + at + 1;
    switch (Op(code)) {
      case Op::CLEAR: {
        if (left < 3)
          return -1;
        work += kClearWork;
        if (work > kMaxWork)
          return -1;
        if (canvas != nullptr)
          canvas->clear(read_rgb(p));
        at += 1 + 3;
        break;
      }
      case Op::STROKE: {
        if (left < 9)
          return -1;
        const uint8_t size = p[0];
        const uint8_t n = p[8];
        if (size == 0 || size > kMaxBrush || n == 0 || left < 9 + size_t(n - 1) * 2)
          return -1;
        const Rgb color = read_rgb(p + 1);
        int x = int16_t(load_le16(p + 4)), y = int16_t(load_le16(p + 6));
        const uint32_t stamp_work = uint32_t(size) * size;
        if (n == 1) {
          work += stamp_work;
          if (canvas != nullptr)
            stamp(*canvas, x, y, size, color);
        }
        for (uint8_t i = 1; i < n; i++) {
          const int dx = int8_t(p[9 + (i - 1) * 2]), dy = int8_t(p[10 + (i - 1) * 2]);
          work += line_pixels(dx, dy) * stamp_work;
          if (work > kMaxWork)
            return -1;
          if (canvas != nullptr)
            line(*canvas, x, y, x + dx, y + dy, size, color);
          x += dx;
          y += dy;
        }
        at += 1 + 9 + size_t(n - 1) * 2;
        break;
      }
      case Op::SPAN: {
        if (left < 5)
          return -1;
        const uint8_t n = p[4];
        if (n == 0 || left < 5 + size_t(n) * 3)
          return -1;
        work += n;
        if (canvas != nullptr) {
          const int x = int16_t(load_le16(p)), y = int16_t(load_le16(p + 2));
          for (uint8_t i = 0; i < n; i++)
            canvas->set(x + i, y, read_rgb(p + 5 + i * 3));
        }
        at += 1 + 5 + size_t(n) * 3;
        break;
      }
      default:
        return -1;
    }
    if (work > kMaxWork)
      return -1;
  }
  return int32_t(work);
}

}  // namespace

int32_t measure(const uint8_t *ops, size_t length) { return walk(nullptr, ops, length); }

bool apply(Canvas &canvas, const uint8_t *ops, size_t length) {
  if (measure(ops, length) < 0)
    return false;
  walk(&canvas, ops, length);
  return true;
}

void stamp(Canvas &canvas, int x, int y, uint8_t size, Rgb color) {
  // Offsets from -(size - 1) / 2; u is twice the distance to the brush's centre, kept when u.x² + u.y² <= size² - size.
  const int low = -((size - 1) / 2);
  const int limit = int(size) * size - size;
  for (int j = 0; j < size; j++) {
    const int uy = 2 * j - (size - 1);
    for (int i = 0; i < size; i++) {
      const int ux = 2 * i - (size - 1);
      if (ux * ux + uy * uy <= limit)
        canvas.set(x + low + i, y + low + j, color);
    }
  }
}

void line(Canvas &canvas, int x0, int y0, int x1, int y1, uint8_t size, Rgb color) {
  for_line(x0, y0, x1, y1, [&](int x, int y) { stamp(canvas, x, y, size, color); });
}

void Writer::i16_(int value) {
  ByteWriter(this->bytes_).u16(uint16_t(value));
}

void Writer::rgb_(Rgb color) {
  this->bytes_.push_back(color.r);
  this->bytes_.push_back(color.g);
  this->bytes_.push_back(color.b);
}

void Writer::clear(Rgb color) {
  this->bytes_.push_back(uint8_t(Op::CLEAR));
  this->rgb_(color);
}

void Writer::stroke(uint8_t size, Rgb color, const std::vector<Point> &points) {
  if (points.empty())
    return;
  size_t start = 0;
  while (true) {
    // Points of this operation: from start, while the deltas fit in an i8 and there are at most 255 of them.
    size_t end = start + 1;
    while (end < points.size() && end - start < 255) {
      const int dx = points[end].first - points[end - 1].first, dy = points[end].second - points[end - 1].second;
      if (dx < -128 || dx > 127 || dy < -128 || dy > 127)
        break;
      end++;
    }
    if (end < points.size() && end - start == 1) {
      // The next point is too far for one delta: a point between them, on the line, closes the gap.
      const Point &a = points[start], &b = points[end];
      const int steps = std::max(std::abs(b.first - a.first), std::abs(b.second - a.second)) / 127 + 1;
      std::vector<Point> rest(points.begin() + start, points.end());
      std::vector<Point> refined = {a};
      for (int k = 1; k < steps; k++)
        refined.push_back({a.first + (b.first - a.first) * k / steps, a.second + (b.second - a.second) * k / steps});
      refined.insert(refined.end(), rest.begin() + 1, rest.end());
      this->stroke(size, color, refined);
      return;
    }
    this->bytes_.push_back(uint8_t(Op::STROKE));
    this->bytes_.push_back(size);
    this->rgb_(color);
    this->i16_(points[start].first);
    this->i16_(points[start].second);
    this->bytes_.push_back(uint8_t(end - start));
    for (size_t i = start + 1; i < end; i++) {
      this->bytes_.push_back(uint8_t(int8_t(points[i].first - points[i - 1].first)));
      this->bytes_.push_back(uint8_t(int8_t(points[i].second - points[i - 1].second)));
    }
    if (end >= points.size())
      return;
    start = end - 1;  // the next operation starts where this one ended
  }
}

void Writer::span(int x, int y, const std::vector<Rgb> &colors) {
  for (size_t start = 0; start < colors.size(); start += 255) {
    const size_t n = std::min<size_t>(255, colors.size() - start);
    this->bytes_.push_back(uint8_t(Op::SPAN));
    this->i16_(x + int(start));
    this->i16_(y);
    this->bytes_.push_back(uint8_t(n));
    for (size_t i = 0; i < n; i++)
      this->rgb_(colors[start + i]);
  }
}

}  // namespace zilloscope::paint
