#include "scroll.h"

namespace zilloscope {

int scroll_shift(int text_width, uint64_t since_ms, const Scroll &scroll) {
  const int travel = text_width + scroll.gap;
  const uint64_t cycle = scroll.hold_ms + uint64_t(travel) * 1000 / uint64_t(scroll.pixels_per_second);
  const uint64_t t = since_ms % cycle;
  return t < scroll.hold_ms ? 0 : int((t - scroll.hold_ms) * uint64_t(scroll.pixels_per_second) / 1000);
}

void ScrolledText::draw(Canvas &canvas, int x, int y, int width, int height, const Font &font, const std::string &text,
                        Rgb color, Rgb background, uint64_t since_ms, const Scroll &scroll) {
  const int text_w = text_width(font, text.c_str());
  if (text_w <= width) {
    canvas.text(x, y, font, text.c_str(), color);
    return;
  }
  if (!strip_ || strip_->width() < width || strip_->height() < height)  // grows only: one allocation for every line
    strip_.reset(new Canvas(uint16_t(strip_ && strip_->width() > width ? strip_->width() : width),
                            uint16_t(strip_ && strip_->height() > height ? strip_->height() : height)));
  strip_->clear(background);
  const int travel = text_w + scroll.gap;
  const int shift = scroll_shift(text_w, since_ms, scroll);
  strip_->text(-shift, 0, font, text.c_str(), color);
  if (travel - shift < width)
    strip_->text(travel - shift, 0, font, text.c_str(), color);
  canvas.blit(*strip_, x, y, width, height);
}

}  // namespace zilloscope
