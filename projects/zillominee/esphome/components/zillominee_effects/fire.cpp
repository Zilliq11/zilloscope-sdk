#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
// The fire effect algorithm is Liemmerle's (credited by the original firmware: "thanks to Liemmerle for the fire
// effect algorithm"); see fire.h.
#include "fire.h"

#include <algorithm>
#include <vector>

namespace zillominee {

using namespace zilloscope;

namespace {

// The flame's shape, in thousandths: it grows from its initial values to its max values over the first second,
// then swings slowly towards its min values and back, over two hours.
struct Shape {
  int flame_height, heat_spots, x_attenuation;
};
constexpr Shape kInitial{1, 1000, 5000}, kMax{1000, 1000, 500}, kMin{300, 300, 500};
constexpr uint32_t kStartingMs = 1000;
constexpr uint32_t kPeriodMs = 7200000;
constexpr int kOctaves = 4;  // lattice steps 8, 4, 2, 1 pixels, weighted 8, 4, 2, 1
constexpr int kWeights = 8 + 4 + 2 + 1;

// 1000 + (a - 1000) * b / 1000: a power-like curve of a (thousandths) by b.
int apow(int a, int b) { return 1000 + (a - 1000) * b / 1000; }

int lerp(int a, int b, int c) {
  if (c <= 0)
    return a;
  if (c >= 1000)
    return b;
  return (a * (1000 - c) + b * c) / 1000;
}

Shape lerp(const Shape &a, const Shape &b, int c) {
  return {lerp(a.flame_height, b.flame_height, c), lerp(a.heat_spots, b.heat_spots, c),
          lerp(a.x_attenuation, b.x_attenuation, c)};
}

// The lattice value at (x, y), 0..999. The products wrap on 32 bits, as the original's int arithmetic did on the
// ESP32 (written unsigned here: a signed overflow is undefined in C++).
int lattice(int x, int y) {
  const uint32_t X = uint32_t(x ^ 64228), Y = uint32_t(y ^ 61356);
  const int v = int32_t(X * 71521u + Y * 13547u) ^ 35135;
  return (v % 1000 + 1000) % 1000;
}

// Black, red, yellow, white over 0..999.
Rgb heat_color(int heat) {
  return Rgb(uint8_t(std::min(255, heat * 255 / 333)), uint8_t(std::clamp((heat - 333) * 255 / 333, 0, 255)),
             uint8_t(std::clamp((heat - 667) * 255 / 333, 0, 255)));
}

}  // namespace

FireEffect::FireEffect(const Params &params) : speed_(int(param_int(params, "speed", 10))) {}

void FireEffect::render(Canvas &canvas, uint64_t now_ms, uint32_t, Rng &) {
  const int width = canvas.width(), height = canvas.height();

  int swing = int(uint64_t(now_ms % kPeriodMs) * 1000 / kPeriodMs);
  if (swing > 500)
    swing = 1000 - swing;
  const int start = now_ms > kStartingMs ? 1000 : int(now_ms * 1000 / kStartingMs);
  const Shape shape = lerp(lerp(kInitial, kMax, start), kMin, swing);

  // Attenuation = a vertical part (stronger towards the top) + a horizontal one (towards the sides), per row and
  // per column; the noise is raised to a power that grows with it, so the flame thins out before it fades.
  std::vector<int> &row_attenuation = row_attenuation_, &column_attenuation = column_attenuation_;
  row_attenuation.resize(height);
  column_attenuation.resize(width);
  for (int y = 0; y < height; y++)
    row_attenuation[y] = (height - y) * 1000 / height * 1000 / shape.flame_height;
  for (int x = 0; x < width; x++)
    column_attenuation[x] =
        shape.x_attenuation == 0
            ? 0
            : std::max(0, apow(1000 - (x + 1) * (width - x) * 4000 / ((width + 2) * (width + 2)),
                               1000000 / shape.x_attenuation));
  const int spots = 1000000 / shape.heat_spots * 1000;

  // The noise scrolls up: octave k (lattice step 2^k) is read t * 8 / 2^k rows lower.
  const int t = int(uint64_t(now_ms) * uint32_t(speed_) / 1000);
  for (int y = 0; y < height; y++) {
    int row[kOctaves];
    for (int k = 0; k < kOctaves; k++)
      row[k] = y + int(uint32_t(t) * 8u / (1u << k));  // unsigned: wraps, as it must after weeks at speed 100
    for (int x = 0; x < width; x++) {
      // Bilinear value noise, octave by octave; weighting an octave by its step then dividing by step² is a
      // division by the step.
      int n = 0;
      for (int k = 0; k < kOctaves; k++) {
        const int step = 1 << k, cx = x >> k, cy = row[k] >> k, dx = x & (step - 1), dy = row[k] & (step - 1);
        const int top = lattice(cx, cy) * (step - dx) + lattice(cx + 1, cy) * dx;
        const int bottom = lattice(cx, cy + 1) * (step - dx) + lattice(cx + 1, cy + 1) * dx;
        n += (top * (step - dy) + bottom * dy) >> k;
      }
      const int attenuation = row_attenuation[y] + column_attenuation[x];
      const int heat = std::max(0, apow(n / kWeights, spots / (attenuation + 1000)) - attenuation);
      canvas.set(x, y, heat_color(heat));
    }
  }
}

void register_fire(zilloscope::Registry &registry) {
  registry.effects().add<FireEffect>("fire");
}

}  // namespace zillominee
