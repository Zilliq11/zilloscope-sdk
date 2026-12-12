#pragma once
// The tiles mode's view (the mock-up "C" of projects/zillominee/docs/mockups/tiles/, chosen on 2026-12-13): one value
// at a time. The 8 x 8 icon centred on top, the page dots down the right edge; the value centred under the icon, in
// HUD_5 when it fits the width, else in the 3 x 5 font, else scrolled; a one-pixel gauge under it for a gauge row; the
// line under it in the 3 x 5 font: the row's label (its unit when it has none) and its detail, the label cut to four
// letters when both do not fit, then scrolled. No colour line (the user's choice). An item of two rows shows them in
// turn, kRowMs each, from the time it came on screen. What it declares (screens' __init__.py, traits): icons of 8,
// 2 rows, the styles value and gauge, the change animations none, roll (the characters that change roll up, 600 ms),
// count (the mode's: the text counts, for the change_ms of 900 ms) and flash (from white, 900 ms).
#include "../zilloscope_gfx/scroll.h"
#include "../zilloscope_mode_tiles/tiles_mode.h"

namespace zillominee {

class TilesView : public zilloscope::TilesView {
 public:
  static constexpr uint32_t kRollMs = 600;
  static constexpr uint32_t kFlashMs = 900;  // the longest: the change_ms it declares
  static constexpr uint32_t kRowMs = 3000;   // each row of an item of two rows, in turn

  void render(zilloscope::Canvas &canvas, const zilloscope::TileItem &item,
              const zilloscope::ViewContext &ctx) override;

  // The row shown at `shown_ms` of an item of `rows` rows. For the tests.
  static size_t row_shown(uint64_t shown_ms, size_t rows);

 private:
  zilloscope::ScrolledText value_, below_;  // a value or a line too long for the width
};

// Its own registration (its sources compiled only when the device's YAML has a tiles mode: screens' __init__.py).
void register_tiles_view(zilloscope::Registry &registry);

}  // namespace zillominee
