#pragma once
// An icon in memory, whatever its source (compiled into the firmware, or later read from a file or a download: the
// tiles mode's study, decision 26): frames of indexed pixels over a palette of RGB565 colours, index 0 transparent,
// each frame with its duration. Drawn without state: the frame shown is chosen from the time, so the device, the
// simulator and the mirrors draw the same one at the same step. Checked by tests/icon-drawing/vectors.txt
// (tests/contracts_test.cpp).
#include <cstdint>
#include <map>
#include <string>

#include "canvas.h"
#include "color.h"

namespace zilloscope {

struct IconFrame {
  uint32_t offset;       // its first byte in Icon::pixels
  uint16_t duration_ms;  // at least 10
};

struct Icon {
  const char *name;       // its file's name without extension, e.g. "youtube_views_48"
  uint16_t width;
  uint16_t height;
  uint8_t bits;           // 4 (two pixels a byte, the left one in the high half) or 8; each row starts a new byte
  uint8_t palette_size;   // up to 16 with 4 bits, up to 256 with 8
  const uint16_t *palette;  // RGB565; index 0 is transparent (its colour is not drawn)
  uint16_t frame_count;
  const IconFrame *frames;
  const uint8_t *pixels;
};

// RGB565 to RGB888, each channel's high bits repeated in its low ones (0x1F gives 0xFF).
constexpr Rgb rgb565(uint16_t color) {
  return Rgb(uint8_t((color >> 11 & 0x1F) << 3 | (color >> 13 & 0x07)),
             uint8_t((color >> 5 & 0x3F) << 2 | (color >> 9 & 0x03)),
             uint8_t((color & 0x1F) << 3 | (color >> 2 & 0x07)));
}

// The length of the icon's loop: the sum of its frames' durations.
uint32_t icon_loop_ms(const Icon &icon);
// The frame shown `elapsed_ms` after the icon started; the loop repeats.
uint16_t icon_frame_at(const Icon &icon, uint64_t elapsed_ms);
// The palette index of a pixel of a frame.
uint8_t icon_index(const Icon &icon, uint16_t frame, int x, int y);
// Draws the frame shown at `elapsed_ms`, its top left corner at (x, y): the transparent pixels leave the canvas as it
// is, the others are clipped at its edges.
void draw_icon(Canvas &canvas, int x, int y, const Icon &icon, uint64_t elapsed_ms);

// The icons a display knows, by name: the ones compiled in (registered by its generated configuration). Not owned.
class IconTable {
 public:
  // False if an icon of that name is already there: the first one stays.
  bool add(const Icon *icon) { return icon != nullptr && icons_.emplace(icon->name, icon).second; }
  // nullptr if unknown.
  const Icon *find(const std::string &name) const {
    auto it = icons_.find(name);
    return it == icons_.end() ? nullptr : it->second;
  }
  size_t size() const { return icons_.size(); }

 private:
  std::map<std::string, const Icon *> icons_;
};

}  // namespace zilloscope
