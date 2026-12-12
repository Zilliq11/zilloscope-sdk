#include "canvas.h"

#include <algorithm>
#include <cstring>

#include "raster.h"

namespace zilloscope {

namespace {
// The ASCII stand-in of U+2000..U+203F (UTF-8 E2 80 xx, given its last byte), 0 for none: the spaces of French
// typography (narrow no-break space before ; ! ? and between thousands), dashes, quotes, the ellipsis.
uint8_t typographic(uint8_t last) {
  if ((last & 0xC0) != 0x80)  // not a continuation byte (the text's end, a truncated sequence)
    return 0;
  if (last <= 0x8A || last == 0xAF)  // U+2000..U+200A, U+202F
    return ' ';
  switch (last) {
    case 0x93:  // – —
    case 0x94:
      return '-';
    case 0x98:  // ‘ ’
    case 0x99:
      return '\'';
    case 0x9C:  // “ ”
    case 0x9D:
      return '"';
    case 0xA6:  // …
      return '.';
    default:
      return 0;
  }
}
}  // namespace

Rgb hsv(uint8_t hue, uint8_t saturation, uint8_t value) {
  if (saturation == 0)
    return Rgb(value, value, value);
  const uint8_t region = hue / 43;
  const uint8_t remainder = (hue - region * 43) * 6;
  const uint8_t p = (value * (255 - saturation)) >> 8;
  const uint8_t q = (value * (255 - ((saturation * remainder) >> 8))) >> 8;
  const uint8_t t = (value * (255 - ((saturation * (255 - remainder)) >> 8))) >> 8;
  switch (region) {
    case 0: return Rgb(value, t, p);
    case 1: return Rgb(q, value, p);
    case 2: return Rgb(p, value, t);
    case 3: return Rgb(p, q, value);
    case 4: return Rgb(t, p, value);
    default: return Rgb(value, p, q);
  }
}

Rgb scale(Rgb color, uint8_t factor) {
  return Rgb((color.r * factor) / 255, (color.g * factor) / 255, (color.b * factor) / 255);
}

Rgb mix(Rgb a, Rgb b, uint8_t amount) {
  const int inverse = 255 - amount;
  return Rgb((a.r * inverse + b.r * amount) / 255, (a.g * inverse + b.g * amount) / 255,
             (a.b * inverse + b.b * amount) / 255);
}

Canvas::Canvas(uint16_t width, uint16_t height)
    : width_(width), height_(height), pixels_(size_t(width) * height * 3, 0) {}

void Canvas::clear(Rgb color) {
  if (color.r == color.g && color.g == color.b) {
    std::memset(pixels_.data(), color.r, pixels_.size());
    return;
  }
  for (size_t i = 0; i < pixels_.size(); i += 3) {
    pixels_[i] = color.r;
    pixels_[i + 1] = color.g;
    pixels_[i + 2] = color.b;
  }
}

void Canvas::fill_span_(int x0, int x1, int y, Rgb color) {
  uint8_t *p = &pixels_[(size_t(y) * width_ + x0) * 3];
  for (int x = x0; x < x1; x++, p += 3) {
    p[0] = color.r;
    p[1] = color.g;
    p[2] = color.b;
  }
}

void Canvas::fill_rect(int x, int y, int w, int h, Rgb color) {
  const int x0 = std::max(x, 0), x1 = std::min(x + w, int(width_));
  const int y0 = std::max(y, 0), y1 = std::min(y + h, int(height_));
  if (x0 >= x1)
    return;
  for (int j = y0; j < y1; j++)
    fill_span_(x0, x1, j, color);
}

void Canvas::blit(const Canvas &from, int x, int y, int w, int h) {
  w = w < 0 || w > int(from.width_) ? int(from.width_) : w;
  h = h < 0 || h > int(from.height_) ? int(from.height_) : h;
  const int x0 = std::max(x, 0), x1 = std::min(x + w, int(width_));
  const int y0 = std::max(y, 0), y1 = std::min(y + h, int(height_));
  if (x0 >= x1)
    return;
  const size_t row = size_t(x1 - x0) * 3;
  for (int j = y0; j < y1; j++)
    std::memcpy(&pixels_[(size_t(j) * width_ + size_t(x0)) * 3],
                &from.pixels_[(size_t(j - y) * from.width_ + size_t(x0 - x)) * 3], row);
}

void Canvas::rect(int x, int y, int w, int h, Rgb color) {
  hline(x, y, w, color);
  hline(x, y + h - 1, w, color);
  vline(x, y, h, color);
  vline(x + w - 1, y, h, color);
}

void Canvas::hline(int x, int y, int w, Rgb color) { fill_rect(x, y, w, 1, color); }

void Canvas::vline(int x, int y, int h, Rgb color) { fill_rect(x, y, 1, h, color); }

void Canvas::line(int x0, int y0, int x1, int y1, Rgb color) {
  for_line(x0, y0, x1, y1, [&](int x, int y) { set(x, y, color); });
}

void Canvas::circle(int cx, int cy, int r, Rgb color) {
  for_circle(cx, cy, r, [&](int x, int y) { set(x, y, color); });
}

void Canvas::fill_circle(int cx, int cy, int r, Rgb color) {
  for_disc(cx, cy, r, [&](int x0, int x1, int y) { fill_rect(x0, y, x1 - x0 + 1, 1, color); });
}

namespace {

// The character at `cursor` as a slot of the fonts (its ASCII stand-in, or kDegreeSlot); `cursor` moves past it.
// `half`: a thin space (U+2009, U+200A, U+202F), drawn as half a space.
uint8_t decode(const char *&cursor, bool &half) {
  uint8_t code = uint8_t(*cursor++);
  const uint8_t next = uint8_t(cursor[0]);
  half = false;
  if (code < 0x80)
    return code;
  if (code == 0xC2 && next == 0xB0) {  // degree sign
    cursor++;
    return kDegreeSlot;
  }
  if (code == 0xC2 && (next == 0xA0 || next == 0xAB || next == 0xBB)) {  // no-break space, « »
    cursor++;
    return next == 0xA0 ? ' ' : '"';
  }
  if (code == 0xC2 && (next == 0xB2 || next == 0xB3 || next == 0xB9 || next == 0xB5 || next == 0xB7)) {
    cursor++;  // the units of Home Assistant: m², m³, µg; superscript one; middle dot
    return next == 0xB2 ? '2' : next == 0xB3 ? '3' : next == 0xB9 ? '1' : next == 0xB5 ? 'u' : '.';
  }
  if (code == 0xE2 && next == 0x80 && typographic(uint8_t(cursor[1])) != 0) {
    const uint8_t last = uint8_t(cursor[1]);
    half = last == 0x89 || last == 0x8A || last == 0xAF;
    cursor += 2;
    return typographic(last);
  }
  if (code == 0xC3 && (next & 0xC0) == 0x80) {  // Latin-1 letters (U+00C0..U+00FF): unaccented
    // The fonts have no accents: e for é, è, ê, ë, and so on, so that French text stays readable.
    static constexpr char kLatin1[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUY?saaaaaaaceeeeiiiidnooooo?ouuuuy?y";
    cursor++;
    return uint8_t(kLatin1[next & 0x3F]);
  }
  if ((code == 0xC4 || code == 0xC5) && (next & 0xC0) == 0x80) {  // Latin Extended-A (U+0100..U+017F): base letter
    static constexpr char kLatinA[] =
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlL"
        "lLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    cursor++;
    return uint8_t(kLatinA[(code - 0xC4) << 6 | (next & 0x3F)]);
  }
  while ((uint8_t(*cursor) & 0xC0) == 0x80)  // another character: skip its continuation bytes, draw '?'
    cursor++;
  return '?';
}

// The slot of the character at `cursor` in `font`, which moves past it (UTF-8 rules: canvas.h).
uint8_t slot(const Font &font, const char *&cursor, bool &half) {
  const uint8_t code = decode(cursor, half);
  if (code >= font.first && code <= font.last)
    return code;
  return '?' >= font.first && '?' <= font.last ? '?' : font.first;  // a font without '?' (digits only)
}

// The glyph of the character at `cursor`, which moves past it; a thin space has half a space's advance.
Glyph glyph(const Font &font, const char *&cursor) {
  bool half;
  Glyph g = font.glyphs[slot(font, cursor, half) - font.first];
  if (half)
    g.advance = uint8_t((g.advance + 1) / 2);
  return g;
}

}  // namespace

std::vector<TextGlyph> text_glyphs(const Font &font, const char *text) {
  std::vector<TextGlyph> out;
  for (const char *cursor = text; *cursor;) {
    const char *at = cursor;
    bool half;
    const uint8_t code = slot(font, cursor, half);
    out.push_back({code, glyph(font, at).advance});
  }
  return out;
}

int text_width(const Font &font, const char *text, int scale) {
  int width = 0;
  for (const char *cursor = text; *cursor;)
    width += glyph(font, cursor).advance * scale;
  return width;
}

void draw_glyph(Canvas &canvas, const Font &font, uint8_t code, int x, int y, Rgb color, int scale, int clip_top,
                int clip_bottom) {
  if (code < font.first || code > font.last)
    return;
  const Glyph &g = font.glyphs[code - font.first];
  const int left = x + g.x_offset * scale, top = y + g.y_offset * scale;
  const int row_bytes = (g.width + 7) / 8;
  for (int row = 0; row < g.height; row++) {
    const uint8_t *bits = font.bitmap + g.offset + row * row_bytes;
    for (int col = 0; col < g.width; col++) {
      if (!(bits[col / 8] & (0x80 >> (col % 8))))
        continue;
      const int px = left + col * scale;
      for (int dy = 0; dy < scale; dy++) {
        const int py = top + row * scale + dy;
        if (py >= clip_top && py < clip_bottom)
          canvas.fill_rect(px, py, scale, 1, color);
      }
    }
  }
}

int Canvas::text(int x, int y, const Font &font, const char *text, Rgb color, int scale, Align align) {
  int width = -1;
  if (align != Align::LEFT) {
    width = text_width(font, text, scale);
    x -= align == Align::CENTER ? width / 2 : width;
  }
  int pen = x;
  for (const char *cursor = text; *cursor;) {
    const Glyph g = glyph(font, cursor);
    const int left = pen + g.x_offset * scale, top = y + g.y_offset * scale;
    pen += g.advance * scale;
    // Only the glyphs that reach the canvas are drawn (a scrolling text is mostly outside it).
    if (left >= width_ || left + g.width * scale <= 0 || top >= height_ || top + g.height * scale <= 0)
      continue;
    const int row_bytes = (g.width + 7) / 8;
    for (int row = 0; row < g.height; row++) {
      const uint8_t *bits = font.bitmap + g.offset + row * row_bytes;
      for (int col = 0; col < g.width; col++) {
        if (!(bits[col / 8] & (0x80 >> (col % 8))))
          continue;
        const int px = left + col * scale, py = top + row * scale;
        if (scale == 1)
          set(px, py, color);
        else
          fill_rect(px, py, scale, scale, color);
      }
    }
  }
  return width >= 0 ? width : pen - x;
}

void draw_rows(Canvas &canvas, const char *const *rows, size_t count, int x, int y, Rgb color, int scale) {
  for (size_t j = 0; j < count; j++)
    for (int i = 0; rows[j][i] != '\0'; i++)
      if (rows[j][i] == '#')
        canvas.fill_rect(x + i * scale, y + int(j) * scale, scale, scale, color);
}

}  // namespace zilloscope
