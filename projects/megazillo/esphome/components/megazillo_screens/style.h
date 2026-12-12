#pragma once
// Megazillo's look, shared by its screens and views: its colours and the scrolling colour line (the Zillominee palette).
#include <cstdint>

#include "../zilloscope_gfx/canvas.h"
#include "../megazillo_effects/palette.h"

namespace megazillo {

// kLegacy (palette.h, the effects' one) as the canvas's colours.
constexpr zilloscope::Rgb legacy_rgb(int i) { return zilloscope::Rgb(kLegacy[i][0], kLegacy[i][1], kLegacy[i][2]); }
constexpr zilloscope::Rgb kPalette[] = {legacy_rgb(0), legacy_rgb(1), legacy_rgb(2), legacy_rgb(3),
                                        legacy_rgb(4), legacy_rgb(5), legacy_rgb(6)};
constexpr int kPaletteSize = sizeof(kPalette) / sizeof(kPalette[0]);
constexpr zilloscope::Rgb kAmber = zilloscope::Rgb::hex(0xffb000);
constexpr zilloscope::Rgb kKhaki = zilloscope::Rgb::hex(0x9fbf6f);
constexpr zilloscope::Rgb kDimKhaki = zilloscope::Rgb::hex(0x4a5a32);

// The colour line, full width, `height` rows from `y`, scrolling.
void draw_color_line(zilloscope::Canvas &canvas, int y, int height, uint64_t now_ms);
// The same over the columns x to x + width - 1 only (its colours where the full line has them).
void draw_color_line(zilloscope::Canvas &canvas, int x, int y, int width, int height, uint64_t now_ms);

}  // namespace megazillo
