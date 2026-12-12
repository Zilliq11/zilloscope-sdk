#pragma once
// RGB888 drawing surface owned by the shared logic. The ESPHome binding copies it to the hub75 display, the
// simulator sends it to the web page: both show exactly the same pixels.
#include <cstdint>
#include <vector>

#include "color.h"
#include "font.h"

namespace zilloscope {

enum class Align : uint8_t { LEFT, CENTER, RIGHT };

// Width of a text in pixels, as Canvas::text draws it (its UTF-8 rules, scale x scale font pixels).
int text_width(const Font &font, const char *text, int scale = 1);

// The glyphs Canvas::text draws a text with: each one's slot in the font (its ASCII stand-in, kDegreeSlot, '?') and
// its advance at scale 1. Checked by tests/glyphs/vectors.txt, natively and in WebAssembly.
struct TextGlyph {
  uint8_t code;
  uint8_t advance;
};
std::vector<TextGlyph> text_glyphs(const Font &font, const char *text);

class Canvas;
// One glyph of a text (a TextGlyph's slot), its pen at (x, y) as Canvas::text places it, only its pixels whose rows are
// in [clip_top, clip_bottom): a character rolling in a window (the tiles mode's change animations).
void draw_glyph(Canvas &canvas, const Font &font, uint8_t code, int x, int y, Rgb color, int scale, int clip_top,
                int clip_bottom);

class Canvas {
 public:
  Canvas(uint16_t width, uint16_t height);

  uint16_t width() const { return width_; }
  uint16_t height() const { return height_; }
  const uint8_t *data() const { return pixels_.data(); }
  uint8_t *data() { return pixels_.data(); }

  void clear(Rgb color = Rgb());
  // Outside the canvas: set does nothing, get gives black.
  void set(int x, int y, Rgb color) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_)
      return;
    uint8_t *p = &pixels_[(size_t(y) * width_ + x) * 3];
    p[0] = color.r;
    p[1] = color.g;
    p[2] = color.b;
  }
  Rgb get(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_)
      return Rgb();
    const uint8_t *p = &pixels_[(size_t(y) * width_ + x) * 3];
    return Rgb(p[0], p[1], p[2]);
  }

  void fill_rect(int x, int y, int w, int h, Rgb color);
  // `from` copied with its top left corner at (x, y), what falls outside cut off; only its top left w x h when given.
  void blit(const Canvas &from, int x, int y, int w = -1, int h = -1);
  void rect(int x, int y, int w, int h, Rgb color);
  void hline(int x, int y, int w, Rgb color);
  void vline(int x, int y, int h, Rgb color);
  void line(int x0, int y0, int x1, int y1, Rgb color);
  void circle(int cx, int cy, int r, Rgb color);
  void fill_circle(int cx, int cy, int r, Rgb color);

  // Text: y is the top of the line, scale enlarges each font pixel to scale x scale. UTF-8: "°", the Latin-1 and
  // Latin Extended-A letters without their accents, the signs of units (² ³ ¹ µ ·), and the typography of French
  // text (no-break spaces, « », dashes, quotes, ellipsis) as their ASCII stand-ins; the thin spaces (U+2009, U+200A,
  // U+202F: French thousands, before ; ! ?) as half a space; any other character as "?" (a font without "?": its
  // first glyph). Returns its width (text_width()).
  int text(int x, int y, const Font &font, const char *text, Rgb color, int scale = 1, Align align = Align::LEFT);

 private:
  void fill_span_(int x0, int x1, int y, Rgb color);  // x0..x1 excluded, already within the canvas

  uint16_t width_;
  uint16_t height_;
  std::vector<uint8_t> pixels_;
};

// A small picture written as rows of characters, '#' lit, any other character dark (kept as it is): each lit cell a
// `scale` x `scale` square, the first row's first cell at (x, y).
void draw_rows(Canvas &canvas, const char *const *rows, size_t count, int x, int y, Rgb color, int scale = 1);
template <size_t N>
void draw_rows(Canvas &canvas, const char *const (&rows)[N], int x, int y, Rgb color, int scale = 1) {
  draw_rows(canvas, rows, N, x, y, color, scale);
}

}  // namespace zilloscope
