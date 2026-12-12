#pragma once
// A line of text longer than its column: held at its start, then scrolled to the left in a loop (a gap, then the text
// again), counted from a time the caller gives (an item that came on screen, a title that changed). Without state
// between steps: the same pixels on the device, the simulator and the mirrors. Used by the views that show names
// (the flights' airlines and callsigns, a player's title): an airline name on Megazillo, a callsign on the Zillominee.
#include <cstdint>
#include <memory>
#include <string>

#include "canvas.h"
#include "font.h"

namespace zilloscope {

struct Scroll {
  int pixels_per_second{30};
  uint32_t hold_ms{1500};  // at its start, at each turn
  int gap{20};             // between the text's end and its next copy
};

// The shift to the left at `since_ms` of a text `text_width` wide: 0 while held, then up to its width and the gap.
int scroll_shift(int text_width, uint64_t since_ms, const Scroll &scroll);

// Draws a line in a column of `width` at (x, y): as is when it fits; otherwise scrolled, on a strip (on `background`)
// whose `width` x `height` is copied into the column, so that nothing spills out. Keeps its strip from one frame to
// the next, grown to the largest column it served: a view has one for every line it scrolls, never an allocation a
// frame.
class ScrolledText {
 public:
  void draw(Canvas &canvas, int x, int y, int width, int height, const Font &font, const std::string &text, Rgb color,
            Rgb background, uint64_t since_ms, const Scroll &scroll);

 private:
  std::unique_ptr<Canvas> strip_;
};

}  // namespace zilloscope
