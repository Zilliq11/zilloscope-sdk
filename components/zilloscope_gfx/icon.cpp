#include "icon.h"

namespace zilloscope {

uint32_t icon_loop_ms(const Icon &icon) {
  uint32_t total = 0;
  for (uint16_t i = 0; i < icon.frame_count; i++)
    total += icon.frames[i].duration_ms;
  return total;
}

uint16_t icon_frame_at(const Icon &icon, uint64_t elapsed_ms) {
  const uint32_t loop = icon_loop_ms(icon);
  if (icon.frame_count <= 1 || loop == 0)
    return 0;
  uint32_t at = uint32_t(elapsed_ms % loop);
  for (uint16_t i = 0; i < icon.frame_count; i++) {
    if (at < icon.frames[i].duration_ms)
      return i;
    at -= icon.frames[i].duration_ms;
  }
  return uint16_t(icon.frame_count - 1);
}

uint8_t icon_index(const Icon &icon, uint16_t frame, int x, int y) {
  const uint32_t row_bytes = icon.bits == 4 ? (uint32_t(icon.width) + 1) / 2 : icon.width;
  const uint8_t *row = icon.pixels + icon.frames[frame].offset + uint32_t(y) * row_bytes;
  if (icon.bits == 4)
    return x % 2 == 0 ? row[x / 2] >> 4 : row[x / 2] & 0x0F;
  return row[x];
}

void draw_icon(Canvas &canvas, int x, int y, const Icon &icon, uint64_t elapsed_ms) {
  if (icon.frame_count == 0)
    return;
  const uint16_t frame = icon_frame_at(icon, elapsed_ms);
  for (int row = 0; row < icon.height; row++) {
    const int py = y + row;
    if (py < 0 || py >= canvas.height())
      continue;
    for (int col = 0; col < icon.width; col++) {
      const uint8_t index = icon_index(icon, frame, col, row);
      if (index != 0 && index < icon.palette_size)
        canvas.set(x + col, py, rgb565(icon.palette[index]));
    }
  }
}

}  // namespace zilloscope
