#pragma once
// The tiles mode's view (the mock-up "A — 48 pixel icon" of projects/megazillo/docs/mockups/tiles/, as the weather
// view): the 48 x 48 icon centred in the left 64 pixels, the page dots under it; one row: its value centred on the
// right, as large as it fits, its label or unit and the item's label under it; two rows: the item's label on top,
// then for each row its label, its value, its gauge to the edge and its detail under the gauge; the colour line.
// What it declares (screens' __init__.py, traits): icons of 48, 2 rows, the styles value and gauge, the change
// animations none, roll (the characters that change roll up, 600 ms) and flash (from white, 900 ms).
#include "../zilloscope_mode_tiles/tiles_mode.h"

namespace megazillo {

class TilesView : public zilloscope::TilesView {
 public:
  static constexpr uint32_t kRollMs = 600;
  static constexpr uint32_t kFlashMs = 900;

  void render(zilloscope::Canvas &canvas, const zilloscope::TileItem &item,
              const zilloscope::ViewContext &ctx) override;
};

// Its own registration (its sources compiled only when the device's YAML has a tiles mode: screens' __init__.py).
void register_tiles_view(zilloscope::Registry &registry);

}  // namespace megazillo
