#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "plasma.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "cycles.h"

namespace megazillo {

using namespace zilloscope;

namespace {

// The Zillominee's scenes, redrawn: one of its LEDs is 64 / 25 pixels here, so the scenes keep its proportions in
// height and get 2.2 times as much room sideways (kUnitsWide x 25 units).
constexpr float kUnit = 25.0f / 64.0f;  // a pixel, in units (exact in a float)
constexpr float kUnitsWide = 192 * kUnit;

constexpr int kBlobs = 13;
constexpr float kReach = 16.0f;  // a blob is summed up to this distance, in units (beyond, it adds less than 0.06)
constexpr int kInverseSteps = 8;  // per unit^2
constexpr int kWaxLevels = 1024, kWaxSteps = 64;  // field values 0 .. 16, in steps of 1/64
constexpr int kDistanceSteps = 16;  // per unit

float unit_of(uint32_t seed, uint32_t blob, uint32_t key) { return float(hash32(seed, blob, key) >> 8) / 16777216.0f; }

uint8_t channel(float v) { return uint8_t(std::clamp(fx::round_js(v), 0, 255)); }

}  // namespace

PlasmaEffect::PlasmaEffect(const Params &params)
    : pace_(uint32_t(std::max(1L, std::lround(param_float(params, "speed", 1.0f) * 1000)))) {
  const std::string style = param_text(params, "style", "megazillo");
  style_ = style == "lava" ? Style::LAVA : style == "neon" ? Style::NEON : Style::MEGAZILLO;
}

void PlasmaEffect::start(Canvas &canvas, Rng &rng) {
  for (int i = 0; i < 256; i++)
    sine_[i] = uint8_t(127.5f + 127.5f * fx::isin(i));  // the core's table, the same on every platform
  const int width = canvas.width(), height = canvas.height();
  if (style_ == Style::LAVA) {
    // Each blob goes up and down the tank in 18 to 40 s and sways a little; they start spread out, each in its own
    // thirteenth of the width, their places in the up-and-down taken in a shuffled order (5 is prime with 13).
    const uint32_t seed = rng.next();
    blobs_.resize(kBlobs);
    for (int b = 0; b < kBlobs; b++) {
      Blob &blob = blobs_[b];
      blob.period = 18000 + uint32_t(unit_of(seed, b, 4) * 22000);
      blob.start = (float(b * 5 % kBlobs) + unit_of(seed, b, 5) * 0.6f) / kBlobs;
      blob.sway = 12800 + uint32_t(unit_of(seed, b, 3) * 15360);  // 0.05 to 0.11 turn per second
      blob.column = 1.5f + (float(b) + 0.2f + unit_of(seed, b, 1) * 0.6f) * (kUnitsWide - 3) / kBlobs;
      blob.amplitude = 1.5f + unit_of(seed, b, 2) * 2.5f;
      const float radius = 2.1f + unit_of(seed, b, 6) * 1.6f;
      blob.square_radius = uint32_t(fx::round_js(radius * radius * 64));
    }
    // A little past kReach: a row's ends, rounded to whole pixels, may reach slightly beyond it
    inverses_.resize(size_t(kReach * kReach + 16) * kInverseSteps);
    for (size_t i = 0; i < inverses_.size(); i++)
      inverses_[i] = uint32_t(fx::round_js(32768.0f / ((float(i) + 0.5f) / kInverseSteps + 0.5f)));
    columns_square_.resize(width);
    // The wax by field value: dark red, orange, then yellow at the heart of a blob; its edge blends into the glass
    wax_.resize(kWaxLevels);
    for (int i = 0; i < kWaxLevels; i++) {
      const float v = (float(i) + 0.5f) / kWaxSteps, heat = std::clamp((v - 1) / 3, 0.0f, 1.0f);
      const float k = heat < 0.5f ? heat / 0.5f : (heat - 0.5f) / 0.5f;
      const float r = heat < 0.5f ? 200 + 55 * k : 255.0f, g = heat < 0.5f ? 40 + 70 * k : 110 + 100 * k,
                  b = heat < 0.5f ? 0.0f : 60 * k;
      wax_[i] = {channel(r), channel(g), channel(b), uint16_t(fx::round_js(fx::smoothstep(0.8f, 1.15f, v) * 256))};
    }
    field_.resize(size_t(width) * height);
  } else if (style_ == Style::NEON) {
    distances_.resize(size_t(width) * height);
    uint16_t farthest = 0;
    for (int dy = 0; dy < height; dy++)
      for (int dx = 0; dx < width; dx++) {
        const float d = std::sqrt(float(dx * dx + dy * dy)) * kUnit * kDistanceSteps;
        distances_[size_t(dy) * width + dx] = uint16_t(fx::round_js(d));
        farthest = std::max(farthest, distances_[size_t(dy) * width + dx]);
      }
    rings_.resize(size_t(farthest) + 1);
    columns_.resize(width);
    rows_.resize(height);
    diagonals_.resize(size_t(width) + height);
    hues_.resize(size_t((width + 3) / 4) * ((height + 3) / 4));
  }
}

void PlasmaEffect::render(Canvas &canvas, uint64_t now_ms, uint32_t dt_ms, Rng &rng) {
  const uint64_t now = now_ms * pace_ / 1000;
  switch (style_) {
    case Style::MEGAZILLO:
      megazillo_(canvas, now);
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
  const uint32_t t = now / 16;
  for (int y = 0; y < canvas.height(); y++) {
    const uint8_t row = sine_[uint8_t(y * 4 + t)];
    for (int x = 0; x < canvas.width(); x++) {
      const uint8_t v = uint8_t(sine_[uint8_t(x * 3 + t * 2)] / 3 + sine_[uint8_t(x + y * 2 - t)] / 3 + row / 3);
      canvas.set(x, y, hsv(uint8_t(v + t), 230, 200));
    }
  }
}

void PlasmaEffect::lava_(Canvas &canvas, uint64_t now) {
  const int width = canvas.width(), height = canvas.height();
  // The field: each blob summed only within kReach of its centre (a little taller than wide), row by row over the
  // columns within that reach, in integers: d^2 = dx^2 + dy^2 in steps of 1/8 unit^2, then square radius x 64 times
  // the inverse x 32768, >> 11 = x 1024
  std::fill(field_.begin(), field_.end(), 0);
  for (const Blob &blob : blobs_) {
    const float u = float((now * 256000 / blob.period + uint64_t(blob.start * 256000)) % 256000) / 1000.0f;
    const float by = 12 + 9 * fx::wave(u + 64);
    const float bx = blob.column + blob.amplitude * fx::wave(fx::table_phase(now, blob.sway) + blob.start * 7 * 64);
    const int x0 = std::max(0, int((bx - kReach) / kUnit)), x1 = std::min(width - 1, int((bx + kReach) / kUnit) + 1);
    for (int x = x0; x <= x1; x++) {
      const float dx = (float(x) + 0.5f) * kUnit - bx;
      columns_square_[x] = uint32_t(dx * dx * kInverseSteps);
    }
    for (int y = 0; y < height; y++) {
      const float dy = ((float(y) + 0.5f) * kUnit - by) * 0.8f, dy2 = dy * dy;
      if (dy2 >= kReach * kReach)
        continue;
      const float half = std::sqrt(kReach * kReach - dy2);  // the row's columns within reach
      const int from = std::max(x0, int(fx::floor((bx - half) / kUnit - 0.5f)) + 1);
      const int to = std::min(x1, int(fx::floor((bx + half) / kUnit - 0.5f)));
      const uint32_t row_square = uint32_t(dy2 * kInverseSteps), weight = blob.square_radius;
      uint16_t *f = &field_[size_t(y) * width];
      for (int x = from; x <= to; x++) {
        const uint32_t sum = f[x] + ((weight * inverses_[columns_square_[x] + row_square]) >> 11);
        f[x] = uint16_t(std::min<uint32_t>(sum, 65535));
      }
    }
  }
  // The colours: the wax of the field's value over the glass, warmer at the bottom
  uint8_t *o = canvas.data();
  for (int y = 0; y < height; y++) {
    const int gr = fx::round_js(18 + 42.0f * y / (height - 1)), gg = fx::round_js(6.0f * y / (height - 1)),
              gb = fx::round_js(12 - 2.0f * y / (height - 1));
    const uint16_t *f = &field_[size_t(y) * width];
    for (int x = 0; x < width; x++, o += 3) {
      const Wax &w = wax_[std::min(f[x] >> 4, kWaxLevels - 1)];
      const int a = w.alpha, g = 256 - a;
      o[0] = uint8_t((gr * g + w.r * a) >> 8), o[1] = uint8_t((gg * g + w.g * a) >> 8),
      o[2] = uint8_t((gb * g + w.b * a) >> 8);
    }
  }
}

void PlasmaEffect::neon_(Canvas &canvas, uint64_t now) {
  const int width = canvas.width(), height = canvas.height();
  // The Zillominee's field: three waves on tables, a fourth ringing around a centre that wanders over the whole width
  const uint64_t t = now * 7 / 10;
  const float p1 = fx::table_phase(t, 24446), p2 = fx::table_phase(t, 18335), p3 = fx::table_phase(t, 20372), p4 = fx::table_phase(t, 36669);
  const float cx = kUnitsWide / 2 + (kUnitsWide / 2 - 6) * fx::wave(fx::table_phase(t, 9371));
  const float cy = 12 + 8 * fx::wave(fx::table_phase(t, 12631) + 64);
  const int centre_x = std::clamp(int(cx / kUnit), 0, width - 1), centre_y = std::clamp(int(cy / kUnit), 0, height - 1);
  for (int x = 0; x < width; x++)
    columns_[x] = fx::wave((float(x) + 0.5f) * kUnit * 8.5562f + p1);
  for (int y = 0; y < height; y++)
    rows_[y] = fx::wave((float(y) + 0.5f) * kUnit * 11.0008f - p2);
  for (int i = 0; i < width + height; i++)
    diagonals_[i] = fx::wave(float(i + 1) * kUnit * 6.1115f + p3);  // (x + 0.5) + (y + 0.5) = i + 1
  for (size_t k = 0; k < rings_.size(); k++)
    rings_[k] = fx::wave(float(k) / kDistanceSteps * 13.4454f - p4);
  // The colour, magenta to blue, changes slowly: one per 4 x 4 block
  const float hue_phase = fx::table_phase(now, 6112);
  const int blocks = (width + 3) / 4;
  for (int by = 0; by < (height + 3) / 4; by++)
    for (int bx = 0; bx < blocks; bx++) {
      const float hue = 0.83f + 0.2f * fx::wave(float(bx * 4 + 2) * kUnit * 3.2595f + float(by * 4 + 2) * kUnit * 2.0372f +
                                                  hue_phase);
      hues_[size_t(by) * blocks + bx] = hsv(uint8_t(int(fx::floor(hue * 256)) & 255), 191, 255);
    }
  // The contour lines climb one level every 5 s
  const float drift = float(now % 5000) / 5000.0f;
  uint8_t *o = canvas.data();
  for (int y = 0; y < height; y++) {
    const uint16_t *ring = &distances_[size_t(std::abs(y - centre_y)) * width];
    const Rgb *hue_row = &hues_[size_t(y / 4) * blocks];
    for (int x = 0; x < width; x++, o += 3) {
      const float v = (columns_[x] + rows_[y] + diagonals_[x + y] + rings_[ring[std::abs(x - centre_x)]]) * 0.55f + drift;
      const float line = 1 - std::fabs(v - fx::floor(v) - 0.5f) * 3.2f;
      if (line <= 0) {
        o[0] = o[1] = o[2] = 0;
        continue;
      }
      const int k = int(line * line * 256);
      const Rgb c = hue_row[x / 4];
      o[0] = uint8_t((c.r * k) >> 8), o[1] = uint8_t((c.g * k) >> 8), o[2] = uint8_t((c.b * k) >> 8);
    }
  }
}

void register_plasma(Registry &registry) {
  registry.effects().add("plasma", [](const Params &params, Registry &) {
    return std::unique_ptr<Effect>(new PlasmaEffect(params));
  });
}

}  // namespace megazillo
