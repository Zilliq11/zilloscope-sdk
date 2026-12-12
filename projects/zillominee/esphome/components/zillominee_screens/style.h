#pragma once
// The Zillominee's look in its screens and views: its palette (kit.h's, as the canvas's colours) and the colour line
// along the bottom edge.
#include <cstdint>

#include "../zilloscope_gfx/canvas.h"
#include "../zillominee_effects/kit.h"

namespace zillominee {
namespace style {

using zilloscope::Rgb;

constexpr Rgb kPalette[] = {Rgb::hex(kit::kPaletteHex[0]), Rgb::hex(kit::kPaletteHex[1]), Rgb::hex(kit::kPaletteHex[2]),
                            Rgb::hex(kit::kPaletteHex[3]), Rgb::hex(kit::kPaletteHex[4]), Rgb::hex(kit::kPaletteHex[5]),
                            Rgb::hex(kit::kPaletteHex[6])};
constexpr int kPaletteSize = kit::kPaletteSize;

// The colours its screens and views share (a view's own stay in it).
constexpr uint32_t kAmberHex = 0xffb030;  // also as the effects' kit::Color (waiting.cpp)
constexpr Rgb kAmber = Rgb::hex(kAmberHex);
constexpr Rgb kKhaki = Rgb::hex(0x9fbf6f);
constexpr Rgb kDimKhaki = Rgb::hex(0x4a5a32);
constexpr Rgb kWhite = Rgb::hex(0xffffff);

// The colour line on row `y`: 5 pixels per colour, moved one pixel every `ms_per_px` ms.
inline void color_line(zilloscope::Canvas &canvas, int y, uint64_t now_ms, uint32_t ms_per_px) {
  const int offset = int(now_ms / ms_per_px % (5 * kPaletteSize));  // reduced first: int would overflow
  for (int x = 0; x < canvas.width(); x++)
    canvas.set(x, y, kPalette[((x + offset) / 5) % kPaletteSize]);
}

}  // namespace style
}  // namespace zillominee
