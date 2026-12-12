#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "matrix.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

// ---- rain and glyphs: Megazillo's drops, as a function of time ----

// One rain: each column (and each of its streams) falls at its own pace; its drops follow one another, each with its
// own trail and its own gap before it. Rows and lengths in cells, speeds in thousandths of a cell per second.
struct Rain {
  int rows, speed_lo, speed_hi, trail_lo, trail_hi, gap_lo, gap_hi, seed;
};
constexpr Rain kRain = {0, 6000, 15000, 6, 16, 0, 10, 1};  // rows: the display's height
constexpr int kStreams = 2;
constexpr Rain kGlyphRain = {5, 2000, 4500, 3, 6, 0, 2, 4};

struct Drop {
  int head, len;  // head row (below 0: not there yet) and trail length, in cells
  uint32_t k;     // which drop of the column
  float dim;      // the column's brightness, 0.6 to 1
};

Drop drop(const Rain &o, int rows, int x, int stream, uint64_t now) {
  const int seed = o.seed * 977 + stream * 131;
  auto h = [&](int k, int j) { return hashf(x * 7919 + seed + j, k); };
  const uint64_t speed = uint64_t(o.speed_lo) + uint64_t(h(-1, 1) * float(o.speed_hi - o.speed_lo));
  const uint64_t span = uint64_t(rows + o.trail_hi + o.gap_hi) * 1000;  // one drop per span travelled
  const uint64_t p = now * speed / 1000 + uint64_t(h(-2, 2) * 97) * span;
  const uint64_t k = p / span;
  const int gap = o.gap_lo + int(h(int(k), 3) * float(o.gap_hi - o.gap_lo + 1));
  const int len = o.trail_lo + int(h(int(k), 4) * float(o.trail_hi - o.trail_lo + 1));
  const int64_t local = int64_t(p - k * span) - int64_t(gap) * 1000;
  return {local < 0 ? -1 : int(local / 1000), len, uint32_t(k), 0.6f + 0.4f * h(-3, 5)};
}

// Brightness of row y: 1 at the head, fading to 0 along the trail.
float lit(const Drop &d, int y) {
  const int behind = d.head - y;
  return behind < 0 || behind >= d.len ? 0.0f : 1.0f - float(behind) / float(d.len);
}

// Megazillo's trail colour by brightness (its MatrixLut): green, a touch of red and blue as it brightens.
Color trail(float k, float dim) { return {k * k * k * 120 * dim, (k * 235 + 20) * dim, k * k * 90 * dim}; }
constexpr Color kHead = rgb(200, 255, 215);

void brighten(std::vector<float> &light, int w, int x, int y, const Color &c) {
  float *p = light.data() + (size_t(y) * w + x) * 3;
  p[0] = std::max(p[0], c.r), p[1] = std::max(p[1], c.g), p[2] = std::max(p[2], c.b);
}

// ---- origin: the original's integer maths ----

// Its hash: the products wrap on 32 bits, as they did on the ESP32.
int32_t rnd(int32_t x, int32_t y, int32_t z) {
  const uint32_t X = uint32_t(x ^ 1273419445), Y = uint32_t(y ^ 897982756), Z = uint32_t(z ^ 165135135);
  int32_t t = int32_t((X * 315132157u + Y * 1325782542u + Z * 315132189u) ^ 351356521u);
  if (t < 0)
    t = int32_t(0u - uint32_t(t));
  return t ^ (t >> 8) ^ int32_t(uint32_t(t) << 8);
}

int apow(int a, int b) { return 1000 + (a - 1000) * b / 1000; }

Color line_color(int dist, int size) {
  const int r = std::clamp(200 * apow(2716, (dist - size) * 1000 / size) / 1000, 0, 255);
  const int g = std::clamp(255 * apow(2716, (dist - size) * 500 / size) / 1000, 0, 255);
  return rgb(r, g, r);
}

// Lines 8, 16, 24 and 32 rows long, the longer falling faster and drawn over the shorter; the original's noise().
Color noise(int x, int y, int64_t t) {
  Color n = rgb(0x01, 0x19, 0x02);  // its background, 0x011902
  for (int i = 8; i <= 32; i += 8) {
    const int64_t yy = -y + t * i / 1000, yi = yy - yy % i;
    for (int64_t y0 = yi; y0 <= yi + i * 2; y0 += i) {
      const int64_t yp = rnd(x, int32_t(y0), 0) % i + y0;
      if ((rnd(x, int32_t(y0), 1) & (64 | 2048 | 4096)) == 0 && yp >= yy && yp - yy < i) {
        n = line_color(int(yp - yy), i);
        break;
      }
    }
  }
  return n;
}

}  // namespace

MatrixEffect::MatrixEffect(const Params &params)
    : pace_(params) {
  const std::string style = param_text(params, "style", "rain");
  style_ = style == "glyphs" ? Style::GLYPHS : style == "origin" ? Style::ORIGIN : Style::RAIN;
  // 5 to 8 LED lit out of 12, touching all four sides of the cell.
  int n = 0;
  for (int attempt = 0; n < kGlyphs; attempt++) {
    const uint32_t g = hash(attempt, 2718) & 0xFFF;
    int bits = 0;
    for (int b = 0; b < 12; b++)
      bits += (g >> b) & 1;
    if (bits >= 5 && bits <= 8 && (g & 0b100100100100) && (g & 0b001001001001) && (g & 0b111000000000) && (g & 0b111))
      glyph_[n++] = uint16_t(g);
  }
}

void MatrixEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = pace_.at(elapsed_ms);
  switch (style_) {
    case Style::RAIN:
      rain_(canvas, now);
      break;
    case Style::GLYPHS:
      glyphs_(canvas, now);
      break;
    case Style::ORIGIN:
      origin_(canvas, now);
      break;
  }
}

void MatrixEffect::rain_(Canvas &canvas, uint64_t now) {
  const int w = canvas.width(), h = canvas.height();
  light_.assign(size_t(w) * h * 3, 0.0f);
  for (int x = 0; x < w; x++)
    for (int s = 0; s < kStreams; s++) {
      const Drop d = drop(kRain, h, x, s, now);
      for (int y = std::max(0, d.head - d.len + 1); y <= std::min(h - 1, d.head); y++) {
        if (y == d.head) {
          brighten(light_, w, x, y, kHead);
          continue;
        }
        // Each LED is a character that changes now and then: its brightness, 55 to 100 %.
        const uint64_t tick = (now + uint64_t(hashf(x * 37 + y, 9) * 550)) / 110;
        const float glyph = 0.55f + 0.45f * hashf(x * 131 + y * 7 + s, int(tick + uint64_t(d.k) * 31));
        const Color c = trail(lit(d, y), d.dim);
        brighten(light_, w, x, y, {c.r * glyph, c.g * glyph, c.b * glyph});
      }
    }
  Frame(light_, w, h).out(canvas);
}

void MatrixEffect::glyphs_(Canvas &canvas, uint64_t now) {
  const int w = canvas.width(), h = canvas.height(), cols = (w + 1) / 4, rows = h / 5;
  light_.assign(size_t(w) * h * 3, 0.0f);
  Frame f(light_, w, h);
  for (int cx = 0; cx < cols; cx++) {
    const Drop d = drop(kGlyphRain, rows, cx, 0, now);
    for (int cy = std::max(0, d.head - d.len + 1); cy <= std::min(rows - 1, d.head); cy++) {
      // Each cell's glyph changes every 0.26 to 0.76 s, and with each drop.
      const uint64_t tick = now / uint64_t(260 + int(hashf(cx, cy * 3 + 1) * 500));
      const uint16_t g = glyph_[int(hashf(cx * 17 + cy, int(tick * 7 + d.k)) * kGlyphs)];
      const Color c = cy == d.head ? kHead : trail(lit(d, cy), d.dim);
      for (int bit = 0; bit < 12; bit++)
        if (g & (1u << (11 - bit)))
          f.set(float(cx * 4 + bit % 3), float(cy * 5 + bit / 3), c);
    }
  }
  f.out(canvas);
}

void MatrixEffect::origin_(Canvas &canvas, uint64_t now) {
  // The original drew noise(x, y, millis() * speed / 10) with its speed 15.
  const int64_t t = int64_t(now * 15 / 10);
  uint8_t *o = canvas.data();
  for (int y = 0; y < canvas.height(); y++)
    for (int x = 0; x < canvas.width(); x++, o += 3) {
      const Color c = noise(x, y, t);
      o[0] = uint8_t(c.r), o[1] = uint8_t(c.g), o[2] = uint8_t(c.b);
    }
}

void register_matrix(zilloscope::Registry &registry) {
  registry.effects().add("matrix", [](const zilloscope::Params &params, zilloscope::Registry &) {
    return std::unique_ptr<zilloscope::Effect>(new MatrixEffect(params));
  });
}

}  // namespace zillominee
