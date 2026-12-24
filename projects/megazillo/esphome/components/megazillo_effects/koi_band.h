#pragma once
// The pen of the koi effect (koi.cpp): it draws on some rows of the display only. The pond is drawn band after band,
// from the bed to the mist: what a band reads and writes stays in the cache of the chip, when the whole display does
// not (../zilloscope_fx/PERFORMANCE.md).
#include "pen.h"

namespace megazillo {
namespace koi {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr int kBandRows = 16;
static_assert(kHeight % kBandRows == 0 && kBandRows % 2 == 0, "whole bands; the light of the lanterns goes by two rows");

class Band : private Pen {
 public:
  using Pen::blend;
  using Pen::centred;
  using Pen::row;
  using Pen::text_width;
  using Pen::write;

  // The rows from `top` to `bottom`, which is left out.
  Band(uint8_t *pixels, int top, int bottom) : Pen(pixels), top_(top), bottom_(bottom) {}
  int top() const { return top_; }
  int bottom() const { return bottom_; }
  bool has(int y) const { return y >= top_ && y < bottom_; }
  // Whether something that is no further than `reach` from a row has a part of it here.
  bool near(float y, float reach) const { return y + reach >= float(top_) && y - reach < float(bottom_); }

  uint8_t *at(int x, int y) { return uint32_t(x) < uint32_t(kWidth) && has(y) ? row(y) + x * 3 : nullptr; }
  void put(int x, int y, Rgb c) {
    if (uint8_t *q = at(x, y))
      write(q, c);
  }
  void add(int x, int y, Rgb c, int k) {
    if (uint8_t *q = at(x, y))
      light(q, c, k);
  }
  void veil(int x, int y, int w, int h, Rgb c, int k) {
    const int from = std::max(y, top_), to = std::min(y + h, bottom_);
    Pen::veil(x, from, w, to - from, c, k);
  }
  void glow(float x, float y, float r, Rgb c, float k) {
    Pen::glow(x, y, r, int(float(c.r) * k), int(float(c.g) * k), int(float(c.b) * k), top_, bottom_);
  }
  template<typename Draw> void rows_of_disc(float x, float y, float r, const Draw &draw) {
    Pen::rows_of_disc(x, y, r, draw, top_, bottom_);
  }
  // As Pen::letters().
  template<typename Draw> void letters(const Drawing &drawing, int x, int y, const Draw &draw) {
    Pen::letters(drawing, x, y, false, [&](uint8_t *q, uint8_t letter, int, int row) {
      if (has(row))
        draw(q, letter);
    });
  }

 private:
  int top_, bottom_;
};

}  // namespace koi
}  // namespace megazillo
