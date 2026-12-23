#pragma once
// The four sceneries of the blocks effect (blocks.cpp), painted by the code in the colours of blocks_art.h.
#include <cstdint>

namespace megazillo {
namespace blocks {

constexpr int kSceneryCount = 4;  // gems (a cave), neon (a town at night), candy (hills of cream), wood (a nursery)

// Paints a row of the display, 192 pixels of three bytes. The rows depend on nothing but the scenery: they may be
// painted at any time, a few at once.
void paint_scenery(int scenery, int y, uint8_t *row);

}  // namespace blocks
}  // namespace megazillo
