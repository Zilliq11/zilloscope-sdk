#pragma once
// The pixels of a line, a circle and a disc, once for every drawing kit (Canvas, fx::Pen, paint): each calls `put`
// with the coordinates and writes them its own way.
#include <climits>
#include <cstdlib>

namespace zilloscope {

// Bresenham, from (x0, y0) to (x1, y1) included; at most `limit` points.
template<typename Put> void for_line(int x0, int y0, int x1, int y1, Put put, int limit = INT_MAX) {
  const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (int n = 0; n < limit; n++) {
    put(x0, y0);
    if (x0 == x1 && y0 == y1)
      break;
    const int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y0 += sy;
    }
  }
}

// Midpoint circle of radius r: each point once.
template<typename Put> void for_circle(int cx, int cy, int r, Put put) {
  int x = r, y = 0, err = 1 - r;
  while (x >= y) {
    put(cx + x, cy + y);
    put(cx - x, cy + y);
    put(cx + x, cy - y);
    put(cx - x, cy - y);
    if (x != y) {
      put(cx + y, cy + x);
      put(cx - y, cy + x);
      put(cx + y, cy - x);
      put(cx - y, cy - x);
    }
    y++;
    if (err < 0) {
      err += 2 * y + 1;
    } else {
      x--;
      err += 2 * (y - x) + 1;
    }
  }
}

// Disc of radius r (the points with x² + y² <= r² + r), one row at a time, top to bottom: span(x0, x1, y), x1
// included.
template<typename Span> void for_disc(int cx, int cy, int r, Span span) {
  const int r2 = r * r + r;
  for (int dy = -r; dy <= r; dy++) {
    int dx = r;
    while (dx > 0 && dx * dx + dy * dy > r2)
      dx--;
    span(cx - dx, cx + dx, cy + dy);
  }
}

}  // namespace zilloscope
