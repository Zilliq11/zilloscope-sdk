#pragma once
// The pen of pixel art, for a display of any size: plain shapes, light added to what is there, the drawings in letters
// (../zilloscope_gfx/drawing.h) and 3 x 5 letters, straight on the bytes of a canvas of W x H pixels. Everything may go
// past the edges, nothing is drawn there. Colours are whole, light is in 256ths: integers in the inner loops, a square
// root per row of a round shape (PERFORMANCE.md). The size is the template's: a project names its pen once
// (Megazillo: megazillo_effects/pen.h), and the width and the height stay constants in every loop.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "../zilloscope_gfx/drawing.h"
#include "../zilloscope_gfx/raster.h"
#include "fx.h"

namespace zilloscope {
namespace fx {

namespace pen {


// Of a number that an int holds. No branch, for the drawings that round at each row: int() goes toward zero.
inline int ceil(float v) {
  const int whole = int(v);
  return whole + int(float(whole) < v);
}
inline int floor(float v) {
  const int whole = int(v);
  return whole - int(float(whole) > v);
}
inline int round(float v) { return floor(v + 0.5f); }
inline uint8_t byte(int v) { return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

inline Rgb scaled(Rgb c, float k) {
  return Rgb(channel(float(c.r) * k), channel(float(c.g) * k), channel(float(c.b) * k));
}
inline Rgb mixed(Rgb a, Rgb b, float k) {
  return Rgb(channel(float(a.r) + float(b.r - a.r) * k), channel(float(a.g) + float(b.g - a.g) * k),
             channel(float(a.b) + float(b.b - a.b) * k));
}

// How the light of a spot falls: (1 - q)^2 in 256ths, by q in 128ths, the squared distance over the squared radius.
struct Fall {
  uint16_t at[129];
};
constexpr Fall make_fall() {
  Fall fall{};
  for (int i = 0; i <= 128; i++)
    fall.at[i] = uint16_t((128 - i) * (128 - i) / 64);
  return fall;
}
inline constexpr Fall kFall = make_fall();

// 3 x 5 letters, a digit of three bits per row.
inline constexpr uint16_t kDigits[10] = {075557, 026227, 071747, 071317, 055711, 074717, 074757, 071122, 075757, 075717};
inline constexpr uint16_t kLetters[26] = {025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755, 072227,
                                          011152, 055655, 044447, 057755, 065555, 025552, 065644, 025563, 065655,
                                          034216, 072222, 055557, 055552, 055775, 055255, 055222, 071247};
// The letter of a character, 0 for a blank.
constexpr int letter(char c) {
  if (c >= '0' && c <= '9')
    return kDigits[c - '0'];
  if (c >= 'A' && c <= 'Z')
    return kLetters[c - 'A'];
  switch (c) {
    case '!':
      return 022202;
    case '?':
      return 061202;
    case '+':
      return 002720;
    case '-':
      return 000700;
    case ':':
      return 002020;
    case '.':
      return 000002;
    case ',':
      return 000024;
    case '/':
      return 011244;
    case '%':
      return 051245;
    case '$':
      return 036236;
    default:
      return 0;
  }
}

}  // namespace pen

template<int W, int H> class Pen {
 public:
  using Rgb = zilloscope::Rgb;
  static constexpr int kWidth = W, kHeight = H;

  explicit Pen(uint8_t *pixels) : pixels_(pixels) {}

  uint8_t *row(int y) { return pixels_ + y * kWidth * 3; }
  // The pixel at (x, y), nullptr outside.
  uint8_t *at(int x, int y) {
    return x < 0 || y < 0 || x >= kWidth || y >= kHeight ? nullptr : pixels_ + (y * kWidth + x) * 3;
  }
  static void write(uint8_t *q, Rgb c) {
    q[0] = c.r;
    q[1] = c.g;
    q[2] = c.b;
  }
  // k: 256 for the whole colour.
  static void light(uint8_t *q, Rgb c, int k) {
    q[0] = uint8_t(std::min(255, q[0] + (c.r * k >> 8)));
    q[1] = uint8_t(std::min(255, q[1] + (c.g * k >> 8)));
    q[2] = uint8_t(std::min(255, q[2] + (c.b * k >> 8)));
  }
  static void blend(uint8_t *q, Rgb c, int k) {
    q[0] = uint8_t(q[0] + ((c.r - q[0]) * k >> 8));
    q[1] = uint8_t(q[1] + ((c.g - q[1]) * k >> 8));
    q[2] = uint8_t(q[2] + ((c.b - q[2]) * k >> 8));
  }
  // The brighter, for each channel, of what is there and of k 256ths of the colour.
  static void brighten(uint8_t *q, Rgb c, int k) {
    const int r = c.r * k >> 8, g = c.g * k >> 8, b = c.b * k >> 8;
    if (r > q[0])
      q[0] = uint8_t(r);
    if (g > q[1])
      q[1] = uint8_t(g);
    if (b > q[2])
      q[2] = uint8_t(b);
  }

  void put(int x, int y, Rgb c) {
    if (uint8_t *q = at(x, y))
      write(q, c);
  }
  void add(int x, int y, Rgb c, int k = 256) {
    if (uint8_t *q = at(x, y))
      light(q, c, k);
  }
  // k 256ths of the way to the colour.
  void mix(int x, int y, Rgb c, int k) {
    if (uint8_t *q = at(x, y))
      blend(q, c, k);
  }
  // Columns `left` to `right` of a row, both included.
  void span(int left, int right, int y, Rgb c) {
    if (y < 0 || y >= kHeight)
      return;
    left = std::max(left, 0);
    right = std::min(right, kWidth - 1);
    uint8_t *q = pixels_ + (y * kWidth + left) * 3;
    for (int x = left; x <= right; x++, q += 3)
      write(q, c);
  }
  void rect(int x, int y, int w, int h, Rgb c) {
    for (int j = 0; j < h; j++)
      span(x, x + w - 1, y + j, c);
  }
  // A rectangle over what is there, k 256ths of it.
  void veil(int x, int y, int w, int h, Rgb c, int k) {
    const int left = std::max(x, 0), right = std::min(x + w, kWidth), bottom = std::min(y + h, kHeight);
    for (int j = std::max(y, 0); j < bottom; j++) {
      uint8_t *q = pixels_ + (j * kWidth + left) * 3;
      for (int i = left; i < right; i++, q += 3)
        blend(q, c, k);
    }
  }

  // Calls draw(y, left, right) for each row of a disc on the display: its columns, both included. first, end: only the
  // rows from the one to the other, which is left out.
  template<typename Draw>
  static void rows_of_disc(float cx, float cy, float r, const Draw &draw, int first = 0, int end = kHeight) {
    if (!(r > 0))
      return;
    const int bottom = std::min(end - 1, pen::floor(cy + r));
    for (int y = std::max(first, pen::ceil(cy - r)); y <= bottom; y++) {
      const float dy = float(y) - cy, square = r * r - dy * dy;
      if (square < 0)
        continue;
      const float half = std::sqrt(square);
      const int left = std::max(0, pen::ceil(cx - half)), right = std::min(kWidth - 1, pen::floor(cx + half));
      if (left <= right)
        draw(y, left, right);
    }
  }
  void disc(float cx, float cy, float r, Rgb c) {
    rows_of_disc(cx, cy, r, [&](int y, int left, int right) { span(left, right, y, c); });
  }

  // A spot of light: the colour at its middle, nothing at r pixels from it. The colour may be negative: a shadow. first,
  // end: as rows_of_disc().
  void glow(float cx, float cy, float r, int red, int green, int blue, int first = 0, int end = kHeight) {
    if (!(r > 0.1f))
      return;
    const int x16 = pen::round(cx * 16), y16 = pen::round(cy * 16);  // sixteenths of a pixel
    const int reach = int(r * r * 256);
    const uint32_t inverse = (1u << 31) / uint32_t(reach);
    const int bottom = std::min(end - 1, pen::floor(cy + r));
    for (int y = std::max(first, pen::ceil(cy - r)); y <= bottom; y++) {
      const int dy = y * 16 - y16, square = reach - dy * dy;
      if (square <= 0)
        continue;
      const int half = int(std::sqrt(float(square)));
      const int left = std::max(0, (x16 - half + 15) >> 4), right = std::min(kWidth - 1, (x16 + half) >> 4);
      int dx = left * 16 - x16, q = dx * dx + dy * dy;
      uint8_t *p = pixels_ + (y * kWidth + left) * 3;
      for (int x = left; x <= right; x++, p += 3) {
        const int fall = pen::kFall.at[uint32_t(q) * inverse >> 24];
        p[0] = pen::byte(p[0] + ((red * fall + 128) >> 8));
        p[1] = pen::byte(p[1] + ((green * fall + 128) >> 8));
        p[2] = pen::byte(p[2] + ((blue * fall + 128) >> 8));
        q += 32 * dx + 256;
        dx += 16;
      }
    }
  }
  void glow(float cx, float cy, float r, Rgb c, float k) {
    glow(cx, cy, r, int(float(c.r) * k), int(float(c.g) * k), int(float(c.b) * k));
  }

  // A ring of light, `wide` pixels on each side of its radius.
  void ring(float cx, float cy, float r, float wide, Rgb c, float k) {
    const float outer = r + wide, inner = r - wide, slope = 256 * k / wide;
    const auto shine = [&](int y, int left, int right, float dy) {
      uint8_t *q = pixels_ + (y * kWidth + left) * 3;
      for (int x = left; x <= right; x++, q += 3) {
        const float dx = float(x) - cx;
        const int part = int((wide - std::fabs(std::sqrt(dx * dx + dy * dy) - r)) * slope);
        if (part > 0)
          light(q, c, part);
      }
    };
    rows_of_disc(cx, cy, outer, [&](int y, int left, int right) {
      const float dy = float(y) - cy, square = inner > 0 ? inner * inner - dy * dy : -1.0f;
      if (square <= 0) {
        shine(y, left, right, dy);
        return;
      }
      const float hole = std::sqrt(square);  // dark in the middle
      shine(y, left, std::min(right, pen::floor(cx - hole)), dy);
      shine(y, std::max(left, pen::ceil(cx + hole)), right, dy);
    });
  }

  // Calls draw(pixel, letter, x, y) for each letter of a drawing on the display, its top left corner at (x, y).
  // mirrored: seen in a mirror, its left on the right.
  template<typename Draw>
  void letters(const Drawing &drawing, int x, int y, bool upside_down, const Draw &draw, bool mirrored = false) {
    const int first = std::max(0, -x), last = std::min(int(drawing.w), kWidth - x);
    const int bottom = std::min(int(drawing.h), kHeight - y);
    for (int j = std::max(0, -y); j < bottom; j++) {
      if (first >= last)
        return;
      const char *keys = drawing.rows[upside_down ? drawing.h - 1 - j : j];
      uint8_t *q = pixels_ + ((y + j) * kWidth + x + first) * 3;
      for (int i = first; i < last; i++, q += 3) {
        const char key = keys[mirrored ? drawing.w - 1 - i : i];
        if (key != '.')
          draw(q, uint8_t(key), x + i, y + j);
      }
    }
  }
  // A drawing in the colours of its letters, its top left corner at (x, y).
  void draw(const Drawing &drawing, int x, int y, const Inks &inks, bool mirrored = false) {
    letters(
        drawing, x, y, false, [&inks](uint8_t *q, uint8_t key, int, int) { write(q, inks.of[key]); }, mirrored);
  }

  // Digits, capitals and ! ? + - : . , / % $ of 3 x 5 pixels, 4 apart, each pixel a square of `scale`; anything else is a
  // blank.
  void text(const char *str, int x, int y, Rgb c, int scale = 1) {
    for (; *str; str++, x += 4 * scale) {
      const int cells = pen::letter(*str);
      for (int i = 0; i < 15 && cells; i++)
        if (cells >> (14 - i) & 1)
          rect(x + i % 3 * scale, y + i / 3 * scale, scale, scale, c);
    }
  }
  static int text_width(const char *str, int scale = 1) { return (int(std::strlen(str)) * 4 - 1) * scale; }
  // The x of a text in the middle of the display.
  static int centred(const char *str, int scale = 1) { return (kWidth - text_width(str, scale)) / 2; }
  // The first `count` letters of a text, k 256ths over what is there (256 or more: the whole colour).
  void text(const char *str, int x, int y, Rgb c, int scale, int count, int k) {
    if (k <= 0)
      return;
    for (; *str && count > 0; str++, count--, x += 4 * scale) {
      const int cells = pen::letter(*str);
      for (int i = 0; i < 15 && cells; i++) {
        if (!(cells >> (14 - i) & 1))
          continue;
        if (k >= 256)
          rect(x + i % 3 * scale, y + i / 3 * scale, scale, scale, c);
        else
          veil(x + i % 3 * scale, y + i / 3 * scale, scale, scale, c, k);
      }
    }
  }
  // A text with an edge of another colour: a pixel on each side of its letters, above, below and at the bottom right.
  void outlined(const char *str, int x, int y, Rgb c, Rgb edge, int scale = 1) {
    static constexpr int kAround[5][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 1}};
    for (const auto &by : kAround)
      text(str, x + by[0], y + by[1], edge, scale);
    text(str, x, y, c, scale);
  }

  // A drawing stretched to wide x high pixels, its top left corner at (x, y): each pixel takes the letter it falls on.
  void draw_scaled(const Drawing &drawing, int x, int y, int wide, int high, const Inks &inks, bool mirrored = false) {
    for (int ty = 0; ty < high; ty++) {
      const char *keys = drawing.rows[ty * drawing.h / high];
      for (int tx = 0; tx < wide; tx++) {
        const int column = tx * drawing.w / wide;
        const char key = keys[mirrored ? drawing.w - 1 - column : column];
        if (key != '.')
          put(x + tx, y + ty, inks.of[uint8_t(key)]);
      }
    }
  }

  // ======================= with the coordinates of an animation written in floats =======================
  //
  // For an effect ported line by line from such an animation (Megazillo's animation lab, design/animations/ in its
  // original repository): a coordinate is cut toward zero like the lab's "| 0" (-0.5 is outside), a channel is a whole
  // number, bounded to 0..255, and a coordinate that is not a number (an effect's division by zero) is outside: every
  // comparison with NaN is false, and int(NaN) would point anywhere. New drawings use the whole pixels above.

  uint8_t *data() { return pixels_; }
  static constexpr int width() { return W; }
  static constexpr int height() { return H; }
  static constexpr int size() { return W * H * 3; }

  void fill(uint8_t v) { std::memset(pixels_, v, size_t(size())); }
  void set(float x, float y, int r, int g, int b) {
    if (uint8_t *q = spot_(x, y)) {
      q[0] = pen::byte(r);
      q[1] = pen::byte(g);
      q[2] = pen::byte(b);
    }
  }
  void add(float x, float y, int r, int g, int b) {
    if (uint8_t *q = spot_(x, y)) {
      q[0] = pen::byte(q[0] + r);
      q[1] = pen::byte(q[1] + g);
      q[2] = pen::byte(q[2] + b);
    }
  }
  void max(float x, float y, int r, int g, int b) {
    if (uint8_t *q = spot_(x, y)) {
      if (r > q[0])
        q[0] = pen::byte(r);
      if (g > q[1])
        q[1] = pen::byte(g);
      if (b > q[2])
        q[2] = pen::byte(b);
    }
  }
  void plot(float x, float y, int r, int g, int b, Blend blend) {
    if (blend == Blend::ADD)
      add(x, y, r, g, b);
    else if (blend == Blend::MAX)
      max(x, y, r, g, b);
    else
      set(x, y, r, g, b);
  }
  void fill_rect(float x, float y, float w, float h, int r, int g, int b) {
    int x0 = int(x), y0 = int(y), x1 = x0 + int(w), y1 = y0 + int(h);
    if (x0 < 0)
      x0 = 0;
    if (y0 < 0)
      y0 = 0;
    if (x1 > W)
      x1 = W;
    if (y1 > H)
      y1 = H;
    for (int yy = y0; yy < y1; yy++)
      for (int xx = x0; xx < x1; xx++) {
        uint8_t *q = pixels_ + (yy * W + xx) * 3;
        q[0] = pen::byte(r);
        q[1] = pen::byte(g);
        q[2] = pen::byte(b);
      }
  }
  // Its ends rounded to the nearest pixel; a line stops after 512 pixels.
  void line(float x0, float y0, float x1, float y1, int r, int g, int b, Blend blend) {
    for_line(
        round_js(x0), round_js(y0), round_js(x1), round_js(y1),
        [&](int x, int y) { plot(float(x), float(y), r, g, b, blend); }, 512);
  }
  void circle(float cx, float cy, int rad, int r, int g, int b, Blend blend) {
    for_circle(round_js(cx), round_js(cy), rad, [&](int x, int y) { plot(float(x), float(y), r, g, b, blend); });
  }
  void fill_circle(float cx, float cy, int rad, int r, int g, int b, Blend blend) {
    for_disc(round_js(cx), round_js(cy), rad, [&](int x0, int x1, int y) {
      for (int x = x0; x <= x1; x++)
        plot(float(x), float(y), r, g, b, blend);
    });
  }
  // The 5 x 7 font of the kit (fx.h: text_pixels, text_width), 6 px advance, each of its pixels sx x sy. Returns x
  // after the last advance.
  int text(float x, float y, const char *str, int r, int g, int b, int sx = 1, int sy = 0) {
    return text_pixels(x, y, str, sx, sy, [&](int px, int py) {
      if (px >= 0 && py >= 0 && px < W && py < H) {
        uint8_t *q = pixels_ + (py * W + px) * 3;
        q[0] = pen::byte(r);
        q[1] = pen::byte(g);
        q[2] = pen::byte(b);
      }
    });
  }

 private:
  // The pixel at (x, y) cut toward zero, nullptr outside (compared as floats).
  uint8_t *spot_(float x, float y) {
    if (!(x >= 0 && y >= 0 && x < W && y < H))
      return nullptr;
    return pixels_ + (int(y) * W + int(x)) * 3;
  }

  uint8_t *pixels_;
};

}  // namespace fx
}  // namespace zilloscope
