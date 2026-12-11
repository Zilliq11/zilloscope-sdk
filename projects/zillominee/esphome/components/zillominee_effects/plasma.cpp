#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "plasma.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

// The classic plasma: four waves, the last one rings around a centre wandering over the display. -4 to 4.
struct Field {
  explicit Field(uint64_t t)
      : p1(fx::table_phase(t, 24446)), p2(fx::table_phase(t, 18335)), p3(fx::table_phase(t, 20372)), p4(fx::table_phase(t, 36669)),
        cx(17 + 12 * wave(fx::table_phase(t, 9371))), cy(12 + 8 * wave(fx::table_phase(t, 12631) + kUnits)) {}
  float at(float x, float y) const {
    const float dx = x - cx, dy = y - cy;
    return wave(x * 8.5562f + p1) + wave(y * 11.0008f - p2) + wave((x + y) * 6.1115f + p3) +
           wave(std::sqrt(dx * dx + dy * dy) * 13.4454f - p4);
  }
  float p1, p2, p3, p4, cx, cy;
};

// Megazillo's 8-bit sine table: uint8_t(127.5 + 127.5 sin), written as constants.
constexpr uint8_t kSine8[256] = {
    127, 130, 133, 136, 139, 143, 146, 149, 152, 155, 158, 161, 164, 167, 170, 173,
    176, 179, 182, 184, 187, 190, 193, 195, 198, 200, 203, 205, 208, 210, 213, 215,
    217, 219, 221, 224, 226, 228, 229, 231, 233, 235, 236, 238, 239, 241, 242, 244,
    245, 246, 247, 248, 249, 250, 251, 251, 252, 253, 253, 254, 254, 254, 254, 254,
    255, 254, 254, 254, 254, 254, 253, 253, 252, 251, 251, 250, 249, 248, 247, 246,
    245, 244, 242, 241, 239, 238, 236, 235, 233, 231, 229, 228, 226, 224, 221, 219,
    217, 215, 213, 210, 208, 205, 203, 200, 198, 195, 193, 190, 187, 184, 182, 179,
    176, 173, 170, 167, 164, 161, 158, 155, 152, 149, 146, 143, 139, 136, 133, 130,
    127, 124, 121, 118, 115, 111, 108, 105, 102,  99,  96,  93,  90,  87,  84,  81,
     78,  75,  72,  70,  67,  64,  61,  59,  56,  54,  51,  49,  46,  44,  41,  39,
     37,  35,  33,  30,  28,  26,  25,  23,  21,  19,  18,  16,  15,  13,  12,  10,
      9,   8,   7,   6,   5,   4,   3,   3,   2,   1,   1,   0,   0,   0,   0,   0,
      0,   0,   0,   0,   0,   0,   1,   1,   2,   3,   3,   4,   5,   6,   7,   8,
      9,  10,  12,  13,  15,  16,  18,  19,  21,  23,  25,  26,  28,  30,  33,  35,
     37,  39,  41,  44,  46,  49,  51,  54,  56,  59,  61,  64,  67,  70,  72,  75,
     78,  81,  84,  87,  90,  93,  96,  99, 102, 105, 108, 111, 115, 118, 121, 124,
};

constexpr int kBlobs = 6;

}  // namespace

PlasmaEffect::PlasmaEffect(const Params &params)
    : pace_(uint32_t(std::max(1L, std::lround(param_float(params, "speed", 1.0f) * 1000)))) {
  const std::string style = param_text(params, "style", "megazillo");
  style_ = style == "rainbow" ? Style::RAINBOW : style == "lava" ? Style::LAVA : style == "neon" ? Style::NEON
                                                                                                  : Style::MEGAZILLO;
}

void PlasmaEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = uint64_t(elapsed_ms) * pace_ / 1000;
  switch (style_) {
    case Style::MEGAZILLO:
      megazillo_(canvas, now);
      break;
    case Style::RAINBOW:
      rainbow_(canvas, now);
      break;
    case Style::LAVA:
      lava_(canvas, now);
      break;
    case Style::NEON:
      neon_(canvas, now);
      break;
  }
}

void PlasmaEffect::megazillo_(Canvas &canvas, uint64_t now) {
  const uint32_t t = uint32_t(now / 16);
  uint8_t *o = canvas.data();
  for (int y = 0; y < canvas.height(); y++) {
    const uint8_t row = kSine8[(uint32_t(y) * 4 + t) & 255];
    for (int x = 0; x < canvas.width(); x++, o += 3) {
      const uint8_t v = uint8_t(kSine8[(uint32_t(x) * 3 + t * 2) & 255] / 3 + kSine8[(uint32_t(x + y * 2) - t) & 255] / 3 +
                                row / 3);
      const Rgb c = hsv(uint8_t(v + t), 230, 200);
      o[0] = c.r, o[1] = c.g, o[2] = c.b;
    }
  }
}

void PlasmaEffect::rainbow_(Canvas &canvas, uint64_t now) {
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);
  const Field field(now);
  const float turn = float(now % 50000) / 50000.0f;  // the colours go round once in 50 s
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      f.put(x, y, hsvf(field.at(float(x), float(y)) / 8 + turn, 0.85f, 0.8f));
  f.out(canvas);
}

void PlasmaEffect::lava_(Canvas &canvas, uint64_t now) {
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);
  // Each blob goes up and down the glass in 18 to 40 s, slow at both ends, and sways a little sideways. They start
  // spread out: each its own sixth of the width, and their places in the up-and-down taken in a shuffled order.
  float bx[kBlobs], by[kBlobs], r2[kBlobs];
  for (int b = 0; b < kBlobs; b++) {
    const uint64_t period = 18000 + uint64_t(hashf(b, 4) * 22000);
    const float start = (float(b * 5 % kBlobs) + hashf(b, 5) * 0.6f) / kBlobs;
    const float u = float((now * 256000 / period + uint64_t(start * 256000)) % 256000) / 1000.0f;
    by[b] = 12 + 9 * wave(u + 64);
    const uint64_t sway_rate = 12800 + uint64_t(hashf(b, 3) * 15360);  // 0.05 to 0.11 turn per second
    const float column = 3 + (float(b) + 0.2f + hashf(b, 1) * 0.6f) * 29 / kBlobs;
    bx[b] = column + (1.5f + hashf(b, 2) * 2.5f) * wave(fx::table_phase(now, sway_rate) + start * 7 * kUnits);
    const float r = 2.1f + hashf(b, 6) * 1.6f;
    r2[b] = r * r;
  }
  for (int y = 0; y < h; y++) {
    const Color glass = mix(rgb(18, 0, 12), rgb(60, 6, 10), float(y) / float(h - 1));  // warmer at the bottom
    for (int x = 0; x < w; x++) {
      float field = 0;
      for (int b = 0; b < kBlobs; b++) {
        const float dx = float(x) + 0.5f - bx[b], dy = (float(y) + 0.5f - by[b]) * 0.8f;  // a little taller than wide
        field += r2[b] / (dx * dx + dy * dy + 0.5f);
      }
      const float heat = std::clamp((field - 1) / 3, 0.0f, 1.0f);
      const Color wax = heat < 0.5f ? mix(rgb(200, 40, 0), rgb(255, 110, 0), heat / 0.5f)
                                    : mix(rgb(255, 110, 0), rgb(255, 210, 60), (heat - 0.5f) / 0.5f);
      f.put(x, y, mix(glass, wax, fx::smoothstep(0.8f, 1.15f, field)));
    }
  }
  f.out(canvas);
}

void PlasmaEffect::neon_(Canvas &canvas, uint64_t now) {
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);
  const Field field(now * 7 / 10);
  const float drift = float(now % 5000) / 5000.0f;  // the lines move up one level every 5 s
  const float hue_phase = fx::table_phase(now, 6112);
  constexpr float kSub[2] = {0.25f, 0.75f};  // 2 x 2 samples per LED
  // Field::at, its terms computed once each: the waves of x, of y and of x + y (sample positions are exact in a
  // float, x + y is a whole number of halves), and the squared distances to the centre. Same floats, same pixels.
  columns_.resize(size_t(w) * 2);
  rows_.resize(size_t(h) * 2);
  diagonals_.resize(size_t(w + h) * 2);
  for (int i = 0; i < w * 2; i++) {
    const float x = float(i / 2) + kSub[i % 2], dx = x - field.cx;
    columns_[i] = {wave(x * 8.5562f + field.p1), dx * dx};
  }
  for (int i = 0; i < h * 2; i++) {
    const float y = float(i / 2) + kSub[i % 2], dy = y - field.cy;
    rows_[i] = {wave(y * 11.0008f - field.p2), dy * dy};
  }
  for (int i = 0; i < (w + h) * 2; i++)
    diagonals_[i] = wave(float(i) * 0.5f * 6.1115f + field.p3);  // x + y = i / 2
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      float line = 0;
      for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
          const Term &column = columns_[x * 2 + i], &row = rows_[y * 2 + j];
          const float at = column.wave + row.wave + diagonals_[(x + y) * 2 + i + j + 1] +
                           wave(std::sqrt(column.square + row.square) * 13.4454f - field.p4);
          const float v = at * 0.55f + drift;
          line += std::max(0.0f, 1 - std::fabs(v - fx::floor(v) - 0.5f) * 3.2f) / 4;
        }
      const Color c = hsvf(0.83f + 0.2f * wave(float(x) * 3.2595f + float(y) * 2.0372f + hue_phase), 0.75f, 1);
      const float k = line * line;
      f.put(x, y, {c.r * k, c.g * k, c.b * k});
    }
  f.out(canvas);
}

void register_plasma(zilloscope::Registry &registry) {
  registry.effects().add("plasma", [](const zilloscope::Params &params, zilloscope::Registry &) {
    return std::unique_ptr<zilloscope::Effect>(new PlasmaEffect(params));
  });
}

}  // namespace zillominee
