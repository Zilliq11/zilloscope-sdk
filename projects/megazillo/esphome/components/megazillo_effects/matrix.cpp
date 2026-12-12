#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "matrix.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace megazillo {

using namespace zilloscope;

namespace {

// ---- origin: the Zillominee's original effect, its integer maths ----

// Its hash: the products wrap on 32 bits, as they did on the ESP32.
int32_t rnd(int32_t x, int32_t y, int32_t z) {
  const uint32_t X = uint32_t(x ^ 1273419445), Y = uint32_t(y ^ 897982756), Z = uint32_t(z ^ 165135135);
  int32_t t = int32_t((X * 315132157u + Y * 1325782542u + Z * 315132189u) ^ 351356521u);
  if (t < 0)
    t = int32_t(0u - uint32_t(t));
  return t ^ (t >> 8) ^ int32_t(uint32_t(t) << 8);
}

int apow(int a, int b) { return 1000 + (a - 1000) * b / 1000; }


// Brightness 0..255 to trail colour.
struct MatrixLut {
  uint8_t c[256 * 3];
  MatrixLut() {
    for (int v = 0; v < 256; v++) {
      const float k = v / 255.0f;
      c[v * 3] = uint8_t(k * k * k * 120);
      c[v * 3 + 1] = uint8_t(k * 235 + (k > 0 ? 20 : 0));
      c[v * 3 + 2] = uint8_t(k * k * 90);
    }
  }
};

const MatrixLut &lut() {
  static const MatrixLut l;
  return l;
}

}  // namespace

void MatrixEffect::start(Canvas &canvas, Rng &rng) {
  lut();
  for (int i = 0; i < kGlyphs; i++) {
    for (;;) {
      const uint32_t g = rng.next() & 0x7FFF;
      int n = 0;
      for (int b = 0; b < 15; b++)
        n += (g >> b) & 1;
      const uint32_t left = g & 0b100100100100100, right = g & 0b001001001001001;  // column 0 / 2 of each row
      if (n >= 6 && n <= 10 && left && right) {
        glyph_[i] = uint16_t(g);
        break;
      }
    }
  }
  seed_ = rng.next();
  for (int c = 0; c < kCols; c++) {
    period_[c] = 3000 + hash32(seed_, c, 1) % 5000;
    offset_[c] = hash32(seed_, c, 2) % period_[c];
  }
  fx::Fb(canvas).fill(0);
}

// The fall of column c in a cycle: it ends below the screen (row R + 6) within the column's period.
MatrixEffect::Fall MatrixEffect::fall_(int c, uint32_t cycle) const {
  Rng rng = rng_of(seed_, c, cycle);
  Fall f;
  f.head0 = float(-1 - fx::below(rng, 14));
  const float slowest = (kRows + 6 - f.head0) * 1000.0f / float(period_[c]);
  f.speed = fx::rangef(rng, std::max(4.0f, slowest), 15);
  f.rate = fx::rangef(rng, 0.21f, 0.73f);
  f.dim = 140 + fx::below(rng, 116);
  return f;
}

MatrixEffect::MatrixEffect(const Params &params)
    : origin_on_(param_text(params, "style", "megazillo") == "origin"),
      pace_(params) {
  for (int l = 0; l < 4; l++) {
    const int size = (l + 1) * 20;
    for (int dist = 0; dist < size; dist++) {
      line_[l][dist][0] = uint8_t(std::clamp(200 * apow(2716, (dist - size) * 1000 / size) / 1000, 0, 255));
      line_[l][dist][1] = uint8_t(std::clamp(255 * apow(2716, (dist - size) * 500 / size) / 1000, 0, 255));
    }
  }
}

void MatrixEffect::origin_(Canvas &canvas, uint64_t now) {
  // The original drew noise(x, y, millis() * 15 / 10): for each length i (8, 16, 24, 32 rows), the column's blocks of
  // i rows, numbered by y0, each holding a line or not, ending at y0 plus a hash, at a height scrolling with t * i;
  // a pixel took the line of its first block, the longer lines drawn over the shorter. Here the lengths are 2.5 times
  // longer, and each block's line is drawn on its own pixels, the blocks from the last to the first.
  const int W = canvas.width(), H = canvas.height();
  uint8_t *p = canvas.data();
  for (int i = 0; i < W * H; i++)
    p[i * 3] = 0x01, p[i * 3 + 1] = 0x19, p[i * 3 + 2] = 0x02;
  const int64_t t = int64_t(now * 15 / 10);
  for (int l = 0; l < 4; l++) {
    const int len = (l + 1) * 20;
    const int64_t shift = t * len / 1000;  // row y shows the height yy = shift - y
    const int64_t lo = shift - (H - 1), first = lo - ((lo % len) + len) % len - len;
    const int64_t last = first + (shift + len - first) / len * len;
    for (int x = 0; x < W; x++)
      for (int64_t y0 = last; y0 >= first; y0 -= len) {
        if ((rnd(x, int32_t(y0), 1) & (64 | 2048 | 4096)) != 0)
          continue;
        const int64_t yp = rnd(x, int32_t(y0), 0) % len + y0;  // the line covers the heights yp - len + 1 .. yp
        const int64_t from = std::max(yp - len + 1, lo), to = std::min(yp, shift);
        for (int64_t yy = from; yy <= to; yy++) {
          const uint8_t *c = line_[l][yp - yy];
          uint8_t *q = p + (size_t(shift - yy) * W + x) * 3;
          q[0] = c[0], q[1] = c[1], q[2] = c[0];
        }
      }
  }
}

void MatrixEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now_ms = pace_.at(elapsed_ms);
  if (origin_on_) {
    origin_(canvas, now_ms);
    return;
  }
  const int C = kCols, R = kRows;
  fx::Fb fb(canvas);
  fb.fill(0);
  const uint8_t *table = lut().c;
  for (int c = 0; c < C; c++) {
    const CycleAt at = cycle_at(now_ms, period_[c], offset_[c]);
    const Fall now = fall_(c, at.index), before = fall_(c, at.index - 1);
    const float t = float(at.at);
    const int head = int(std::floor(now.head0 + now.speed * t / 1000));
    for (int r = 0; r < R; r++) {
      // When the head reached row r: in this fall, else in the one before.
      const float passed = (float(r) - now.head0) * 1000 / now.speed;
      const bool this_fall = t >= passed;
      const Fall &f = this_fall ? now : before;
      const float age = this_fall ? t - passed : t + float(period_[c]) - (float(r) - before.head0) * 1000 / before.speed;
      const int b = 255 - int(f.rate * age);
      if (b <= 0)
        continue;
      int cr, cgr, cbl;
      if (this_fall && head == r) {
        cr = 200, cgr = 255, cbl = 215;
      } else {
        const int j = b * 3;
        cr = (table[j] * f.dim) >> 8;
        cgr = (table[j + 1] * f.dim) >> 8;
        cbl = (table[j + 2] * f.dim) >> 8;
      }
      const uint32_t cell = uint32_t(r * C + c), fall = this_fall ? at.index : at.index - 1;
      const uint32_t change = uint32_t((uint64_t(now_ms) + hash32(seed_, cell, 3) % kGlyphChangeMs) / kGlyphChangeMs);
      const uint32_t g = glyph_[hash32(seed_, 100 + cell, fall, change) % kGlyphs];
      const int x0 = c * 4, y0 = r * 6;
      for (int bit = 0; bit < 15; bit++)
        if (g & (1u << (14 - bit)))
          fb.set(float(x0 + bit % 3), float(y0 + bit / 3), cr, cgr, cbl);
    }
  }
}

void register_matrix(Registry &registry) {
  registry.effects().add("matrix", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new MatrixEffect(params));
  });
}

}  // namespace megazillo
