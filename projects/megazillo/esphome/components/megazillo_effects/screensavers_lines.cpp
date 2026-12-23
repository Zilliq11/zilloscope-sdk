#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "screensavers_lines.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {

using namespace zilloscope;

namespace {

struct Point {
  float x, y;
};

// A place that goes to and fro between 0 and n.
float bounce(float v, float n) {
  v = fx::wrapf(v, 2 * n);
  return v < n ? v : 2 * n - v;
}

// The brighter of the colour, `k` 256ths of it, and what is there.
inline void brighten(uint8_t *q, Rgb c, int k) {
  const int r = c.r * k >> 8, g = c.g * k >> 8, b = c.b * k >> 8;
  if (r > q[0])
    q[0] = uint8_t(r);
  if (g > q[1])
    q[1] = uint8_t(g);
  if (b > q[2])
    q[2] = uint8_t(b);
}

// A smooth line between two points of the display: along its longer side, each step shared by the two pixels it passes
// between.
void smooth_line(Pen &pen, Point a, Point b, Rgb c) {
  const bool steep = std::fabs(b.y - a.y) > std::fabs(b.x - a.x);
  if (steep) {
    std::swap(a.x, a.y);
    std::swap(b.x, b.y);
  }
  if (a.x > b.x)
    std::swap(a, b);
  const float slope = b.x - a.x < 0.01f ? 0.0f : (b.y - a.y) / (b.x - a.x);
  const int first = std::max(0, pen::ceil(a.x)), last = std::min((steep ? Pen::kHeight : Pen::kWidth) - 1, pen::floor(b.x));
  const int limit = steep ? Pen::kWidth : Pen::kHeight;
  const int along = steep ? Pen::kWidth * 3 : 3, across = steep ? 3 : Pen::kWidth * 3;
  int side = int((a.y + slope * (float(first) - a.x)) * 65536);  // in 65536ths of a pixel
  const int lean = int(slope * 65536);
  uint8_t *row = pen.row(0) + first * along;
  for (int i = first; i <= last; i++, row += along, side += lean) {
    const int near = side >> 16, part = side >> 8 & 255;
    if (near >= 0 && near < limit)
      brighten(row + near * across, c, 256 - part);
    if (part && near + 1 >= 0 && near + 1 < limit)
      brighten(row + (near + 1) * across, c, part);
  }
}

}  // namespace

void LinesSaver::begin(uint32_t seed, int) {
  for (int s = 0; s < kShapes; s++)
    for (int i = 0; i < kCorners; i++) {
      const uint32_t h = hash32(seed, uint32_t(s), uint32_t(i), 1), g = hash32(seed, uint32_t(s), uint32_t(i), 2);
      corners_[s][i] = {float(h % 380), float(g % 126), 0.8f + float((h >> 12) % 100) / 70,
                        0.45f + float((g >> 12) % 100) / 110};
    }
}

void LinesSaver::draw(Pen &pen, int at) {
  std::memset(pen.row(0), 0, size_t(Pen::kWidth) * Pen::kHeight * 3);
  for (int s = 0; s < kShapes; s++)
    for (int echo = kEchoes; echo >= 0; echo--) {
      const float t = float(at) - float(echo) * 4.5f;
      Point points[kCorners];
      for (int i = 0; i < kCorners; i++) {
        const Corner &corner = corners_[s][i];
        points[i] = {bounce(corner.x + t * corner.vx, Pen::kWidth - 1), bounce(corner.y + t * corner.vy, Pen::kHeight - 1)};
      }
      const float hue = t / 900 + float(s) * 0.42f + float(echo) * 0.012f;
      const Rgb c = pen::scaled(hsv(uint8_t(pen::floor(hue * 256) & 255), 217, 255),
                                echo ? 0.72f * (1 - float(echo) / 10) : 1.0f);
      for (int i = 0; i < kCorners; i++)
        smooth_line(pen, points[i], points[(i + 1) % kCorners], c);
    }
}

}  // namespace megazillo
