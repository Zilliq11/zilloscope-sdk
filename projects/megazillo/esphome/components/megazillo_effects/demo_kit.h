#pragma once
// What the chapters of the demo effect share (demo.h): the moment they draw, the two places their tables are made in
// ahead of time, colours, a turn in space, the rows of a polygon, the letters at any size.
#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

#include "../zilloscope_fx/fx.h"
#include "demo_art.h"
#include "pen.h"

namespace megazillo {
namespace demo {

using zilloscope::fx::wave;

constexpr int kSteps = 300;  // of a chapter, 33 ms each
constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr float kQuarter = 64;  // of a turn, on the sine table

// What a chapter draws: a frame depends on this alone.
struct Moment {
  int chapter;    // of its style
  int step;       // of the chapter, from 0 to kSteps - 1
  int look;       // its colours and what it changes at each turn: from the seed, one more each time it comes back
  uint64_t past;  // the steps it has played before, the other times since the start: the scrollers go on
  const std::string &words;  // the scrollers', prepared by words_of()
};

// The chapters of a style, each one a function of its moment. Some need tables, made in pieces of about the same work:
// those of the next chapter over the current one, a few pieces a step, so that nothing is left to do when it begins.
// They have two places in memory: a chapter and the next one never share theirs.
class Style {
 public:
  virtual ~Style() = default;
  virtual void draw(Pen &pen, const Moment &moment) = 0;
  // The pieces of a chapter's tables, 0 when it has none, and its place, 0 or 1.
  virtual int pieces(int chapter) const = 0;
  virtual int place(int chapter) const = 0;

  // Makes what is missing of the tables of a chapter: all of them, or up to a step of the chapter before it.
  void prepare(int chapter, int before = kSteps);

 protected:
  virtual void make(int chapter, int piece) = 0;

 private:
  struct Made {
    int chapter, pieces;
  };
  Made made_[2]{{-1, 0}, {-1, 0}};
};

// ======================= colours =======================

inline uint32_t word(Rgb c) { return uint32_t(c.r) | uint32_t(c.g) << 8 | uint32_t(c.b) << 16; }
inline void write(uint8_t *q, uint32_t c) {
  q[0] = uint8_t(c);
  q[1] = uint8_t(c >> 8);
  q[2] = uint8_t(c >> 16);
}
// Hue in turns, saturation and value from 0 to 1.
Rgb hue(float h, float s, float v = 1);
// The hue of a look: `step` hundredths of a turn further each time, exact whatever the look.
inline float drift(int look, int step) { return float(look * step % 100) / 100; }

inline float cosine(float a) { return wave(a + kQuarter); }
// The smooth step from 0 to 1, 0 before and 1 after.
inline float ease(float t) { return zilloscope::fx::smoothstep(std::clamp(t, 0.0f, 1.0f)); }

// Rows `top` to `bottom` (not included) in a shade, from one side of the display to the other.
void fill_shade(Pen &pen, const Shade &shade, int top, int bottom);

// ======================= space =======================

struct Point {
  float x, y, z;
};
// Turned about the upright axis, then the one across, then the one of sight: x to the right, y down, z to the viewer.
class Turn {
 public:
  Turn(float upright, float across, float sight);
  Point operator()(const Point &p) const {
    return {row_[0].x * p.x + row_[0].y * p.y + row_[0].z * p.z, row_[1].x * p.x + row_[1].y * p.y + row_[1].z * p.z,
            row_[2].x * p.x + row_[2].y * p.y + row_[2].z * p.z};
  }
  const Point &row(int i) const { return row_[i]; }

 private:
  Point row_[3];
};

// The angle of a point seen from the origin, on the sine table's scale, for x >= 0: from -64, straight up, to 64. An
// arc tangent by a polynomial, for what is made ahead.
float angle_of(float y, float x);

// ======================= polygons =======================

// A corner in 256ths of a pixel.
struct Corner {
  int x, y;
};
// Calls draw(y, left, right) for each row of a convex polygon, its columns on the display, both included: the pixels
// whose middle is inside. An edge is less than 128 pixels long. A division per edge, then additions.
template<int kCorners, typename Draw>
inline void rows_of_polygon(const Corner (&corners)[kCorners], int count, const Draw &draw) {
  int top = corners[0].y, bottom = top;
  for (int i = 1; i < count; i++) {
    top = std::min(top, corners[i].y);
    bottom = std::max(bottom, corners[i].y);
  }
  top = std::max(0, (top + 127) >> 8);
  bottom = std::min(kHeight, (bottom + 127) >> 8);
  if (top >= bottom)
    return;
  int left[kHeight], right[kHeight];  // in 65536ths
  for (int y = top; y < bottom; y++) {
    left[y] = INT32_MAX;
    right[y] = INT32_MIN;
  }
  for (int i = 0; i < count; i++) {
    const Corner *a = &corners[i], *b = &corners[i + 1 < count ? i + 1 : 0];
    if (a->y > b->y)
      std::swap(a, b);
    const int first = std::max(top, (a->y + 127) >> 8), last = std::min(bottom, (b->y + 127) >> 8);
    if (first >= last)
      continue;
    const int slope = (b->x - a->x) * 65536 / (b->y - a->y);
    int x = a->x * 256 + ((first * 256 + 128 - a->y) * slope >> 8);  // no farther than its other end: 32 bits do
    for (int y = first; y < last; y++, x += slope) {
      left[y] = std::min(left[y], x);
      right[y] = std::max(right[y], x);
    }
  }
  for (int y = top; y < bottom; y++) {
    const int from = std::max(0, (left[y] + 32767) >> 16), to = std::min(kWidth, (right[y] + 32767) >> 16) - 1;
    if (from <= to)
      draw(y, from, to);
  }
}

// ======================= letters =======================

// The letters smoothed once, 14 x 14, a bit per pixel, the left one the highest of 14.
constexpr int kFine = 14;
struct Fine {
  uint16_t rows[kFine];
};
// The number of a sign in the letters, or -1 for a blank.
int letter_of(char sign);
const Fine &fine_letter(int letter);

// The words of a scroller as it draws them: capitals, a blank for any sign without a letter (one for each sign of a
// text in UTF-8, not for each byte), then a gap before they come again.
std::string words_of(const std::string &text);

// Letters stretched to a size: which row and which column of the fine letter each pixel reads.
class Size {
 public:
  static constexpr int kMostWide = 30, kMostHigh = 36;
  constexpr Size(int width, int height) : w(width), h(height), column{}, row{} {
    for (int i = 0; i < w; i++)
      column[i] = uint8_t((2 * i + 1) * kFine / (2 * w));
    for (int j = 0; j < h; j++)
      row[j] = uint8_t((2 * j + 1) * kFine / (2 * h));
  }
  int w, h;
  uint8_t column[kMostWide], row[kMostHigh];
};

// Draws a letter with its top left corner at (x, y), and an edge one pixel around it; ink(x, j) is the colour of its
// pixel in the column x of the display, in its row j.
template<typename Ink>
void draw_letter(Pen &pen, int letter, const Size &size, int x, int y, const Ink &ink, Rgb edge) {
  if (letter < 0 || x > kWidth || x + size.w < 0)
    return;
  const Fine &fine = fine_letter(letter);
  // The pixels of a row, one bit each, the column before the letter the lowest.
  uint32_t above = 0, here = 0, below = 0;
  const auto stretch = [&](int j) {
    uint32_t bits = 0;
    if (j < size.h) {
      const uint32_t row = fine.rows[size.row[j]];
      for (int i = 0; i < size.w; i++)
        bits |= (row >> (kFine - 1 - size.column[i]) & 1) << (i + 1);
    }
    return bits;
  };
  // The columns on the display.
  const int first = std::max(0, 1 - x), last = std::min(size.w + 1, kWidth - x);
  for (int j = -1; j <= size.h; j++) {
    above = here;
    here = below;
    below = stretch(j + 1);
    if (y + j < 0 || y + j >= kHeight)
      continue;
    const uint32_t around = (here << 1 | here >> 1 | above | below | above << 1) & ~here;
    uint8_t *q = pen.row(y + j) + (x - 1 + first) * 3;
    for (int i = first; i <= last; i++, q += 3) {
      if (here >> i & 1)
        Pen::write(q, ink(x - 1 + i, j));
      else if (around >> i & 1)
        Pen::write(q, edge);
    }
  }
}

}  // namespace demo
}  // namespace megazillo
