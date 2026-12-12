#include "style.h"

namespace megazillo {

using namespace zilloscope;

void draw_page_dots(Canvas &canvas, int x, int y, int count, int current, Align align) {
  if (count < 2)
    return;
  const int x0 = align == Align::CENTER ? x - (count * 4 - 2) / 2 : x;
  for (int i = 0; i < count; i++)
    canvas.fill_rect(x0 + i * 4, y, 2, 2, i == current ? kKhaki : kDimKhaki);
}

void draw_color_line(Canvas &canvas, int y, int height, uint64_t now_ms) {
  draw_color_line(canvas, 0, y, canvas.width(), height, now_ms);
}

void draw_color_line(Canvas &canvas, int x, int y, int width, int height, uint64_t now_ms) {
  constexpr int kPixelsPerColor = 8;
  const int offset = int(now_ms / 40 % (kPixelsPerColor * kPaletteSize));  // reduced first: int would overflow
  for (int i = x; i < x + width; i++) {
    const Rgb color = kPalette[((i + offset) / kPixelsPerColor) % kPaletteSize];
    canvas.vline(i, y, height, color);
  }
}

}  // namespace megazillo
