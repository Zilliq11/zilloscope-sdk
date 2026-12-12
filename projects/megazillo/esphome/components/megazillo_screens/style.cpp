#include "style.h"

namespace megazillo {

using namespace zilloscope;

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
