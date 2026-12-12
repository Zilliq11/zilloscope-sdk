#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "aurora.h"

#include <algorithm>
#include <cmath>

#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

constexpr float kHorizon = 46;  // Megazillo's horizon row: its sky, rows 0..46, fills our rows
constexpr int kSamples = 3;     // per LED and per axis
constexpr float kSub[kSamples] = {1.0f / 6, 0.5f, 5.0f / 6};
constexpr float kX0 = 30;       // Megazillo column at the screen's left

// Colour x intensity of each curtain by height above its hem, in Megazillo rows: its AuroraLut, written as constants
// (std::exp may round differently on the device and in WebAssembly).
constexpr float kCurtain1[40][3] = {
    {5.400f, 34.425f, 16.200f},
    {16.200f, 103.275f, 48.600f},
    {27.000f, 172.125f, 81.000f},
    {37.800f, 240.975f, 113.400f},
    {54.000f, 344.250f, 162.000f},
    {52.702f, 337.111f, 168.490f},
    {51.404f, 329.971f, 174.981f},
    {50.106f, 322.832f, 181.471f},
    {43.675f, 282.494f, 168.195f},
    {38.043f, 247.070f, 155.705f},
    {33.112f, 215.972f, 143.981f},
    {28.798f, 188.683f, 133.002f},
    {25.024f, 164.744f, 122.739f},
    {21.726f, 143.754f, 113.164f},
    {18.845f, 125.357f, 104.245f},
    {19.212f, 108.012f, 95.418f},
    {21.012f, 92.196f, 86.975f},
    {22.221f, 78.513f, 79.253f},
    {22.943f, 66.687f, 72.193f},
    {23.268f, 56.481f, 65.742f},
    {23.270f, 47.683f, 59.849f},
    {23.015f, 40.112f, 54.469f},
    {22.556f, 33.605f, 49.558f},
    {21.939f, 28.024f, 45.078f},
    {21.203f, 23.244f, 40.992f},
    {20.378f, 19.160f, 37.267f},
    {19.493f, 15.678f, 33.872f},
    {18.568f, 12.717f, 30.779f},
    {17.623f, 10.204f, 27.961f},
    {16.671f, 8.080f, 25.397f},
    {15.724f, 6.290f, 23.062f},
    {14.070f, 5.628f, 20.637f},
    {12.591f, 5.036f, 18.466f},
    {11.267f, 4.507f, 16.524f},
    {10.082f, 4.033f, 14.787f},
    {9.022f, 3.609f, 13.232f},
    {8.073f, 3.229f, 11.840f},
    {7.224f, 2.890f, 10.595f},
    {6.464f, 2.586f, 9.481f},
    {5.785f, 2.314f, 8.484f}};
constexpr float kCurtain2[40][3] = {
    {9.000f, 7.200f, 12.000f},
    {27.000f, 21.600f, 36.000f},
    {45.000f, 36.000f, 60.000f},
    {63.000f, 50.400f, 84.000f},
    {90.000f, 72.000f, 120.000f},
    {91.385f, 70.615f, 120.000f},
    {92.769f, 69.231f, 120.000f},
    {94.154f, 67.846f, 120.000f},
    {85.492f, 59.472f, 107.381f},
    {77.610f, 52.110f, 96.088f},
    {70.441f, 45.638f, 85.984f},
    {63.921f, 39.950f, 76.942f},
    {57.993f, 34.955f, 68.850f},
    {52.606f, 30.568f, 61.610f},
    {47.710f, 26.717f, 55.131f},
    {43.262f, 23.339f, 49.333f},
    {39.222f, 20.375f, 44.146f},
    {35.553f, 17.776f, 39.503f},
    {32.222f, 15.499f, 35.349f},
    {29.198f, 13.504f, 31.632f},
    {26.455f, 11.758f, 28.305f},
    {23.965f, 10.229f, 25.329f},
    {21.706f, 8.892f, 22.665f},
    {19.658f, 7.723f, 20.282f},
    {17.800f, 6.701f, 18.149f},
    {16.115f, 5.809f, 16.240f},
    {14.588f, 5.030f, 14.532f},
    {13.204f, 4.351f, 13.004f},
    {11.950f, 3.760f, 11.637f},
    {10.813f, 3.244f, 10.413f},
    {9.784f, 2.795f, 9.318f},
    {8.755f, 2.501f, 8.338f},
    {7.834f, 2.238f, 7.461f},
    {7.010f, 2.003f, 6.677f},
    {6.273f, 1.792f, 5.974f},
    {5.613f, 1.604f, 5.346f},
    {5.023f, 1.435f, 4.784f},
    {4.495f, 1.284f, 4.281f},
    {4.022f, 1.149f, 3.831f},
    {3.599f, 1.028f, 3.428f}};

// Megazillo's sky gradient, 0 at its top, 1 at its horizon.
constexpr Stop kSky[] = {{0, rgb(0, 2, 10)}, {0.7f, rgb(3, 10, 26)}, {1, rgb(10, 24, 40)}};

}  // namespace

AuroraEffect::AuroraEffect(const Params &params)
    : pace_(params) {}

void AuroraEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = pace_.at(elapsed_ms);
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);

  // Megazillo's time terms, as whole angles on the sine table (its fx::tmul): they loop every 256.
  auto phase = [&](uint64_t num, uint64_t den) { return float(now * num / den % 256); };
  const float tA = phase(11, 1000), tB = phase(17, 1000), tC = phase(1, 20), tD = phase(23, 1000);
  const float tA13 = phase(143, 10000), tC17 = phase(17, 200), tC08 = phase(1, 25);
  const float glow = 0.75f + 0.25f * sine(int(now / 250));
  const float scale = kHorizon / float(h);  // Megazillo pixels per LED

  curtains_.resize(size_t(w) * kSamples);
  Curtains *cols = curtains_.data();
  for (int x = 0; x < w; x++)
    for (int s = 0; s < kSamples; s++) {
      const float xm = kX0 + (float(x) + kSub[s]) * scale;
      const float r1 = 0.62f + 0.5f * wave(xm * 9 + tC) * wave(xm * 4 - tD) + 0.3f * wave(xm * 23 - tC17);
      cols[size_t(x) * kSamples + s] = {28 + 5 * wave(xm + tA) + 3 * wave(xm * 3 - tB), std::clamp(r1, 0.0f, 1.0f) * glow,
                                        17 + 4 * wave(xm * 2 - tA13 + 80) + 2 * wave(xm * 5 + tB),
                                        (0.4f + 0.4f * wave(xm * 7 - tC08 + 40)) * glow};
    }

  for (int y = 0; y < h; y++) {
    // The sample rows of this row: their height (Megazillo rows) and their sky, the same for every column
    float rows[kSamples];
    Color bases[kSamples];
    for (int sy = 0; sy < kSamples; sy++) {
      rows[sy] = kHorizon - (float(h) - float(y) - kSub[sy]) * scale;
      bases[sy] = gradient(kSky, rows[sy] / kHorizon);
    }
    for (int x = 0; x < w; x++) {
      float acc[3] = {0, 0, 0};
      for (int sy = 0; sy < kSamples; sy++) {
        const float ym = rows[sy];
        const Color &base = bases[sy];
        for (int sx = 0; sx < kSamples; sx++) {
          const Curtains &c = cols[size_t(x) * kSamples + sx];
          float px[3] = {base.r, base.g, base.b};
          const int d1 = int(fx::floor(c.hem1 - ym + 4)), d2 = int(fx::floor(c.hem2 - ym + 4));
          if (d1 >= 0 && d1 < 40)
            for (int i = 0; i < 3; i++)
              px[i] += kCurtain1[d1][i] * c.rays1;
          if (d2 >= 0 && d2 < 40)
            for (int i = 0; i < 3; i++)
              px[i] += kCurtain2[d2][i] * c.rays2;
          for (int i = 0; i < 3; i++)
            acc[i] += std::min(255.0f, px[i]);
        }
      }
      f.put(x, y, {acc[0] / 9, acc[1] / 9, acc[2] / 9});
    }
  }

  // Stars, twinkling.
  const int twinkle = int(now * 8 / 100 % 256);
  for (int i = 0; i < 14; i++) {
    const float v = 70 + 60 * sine(int(hashf(i, 3) * 256) + twinkle);
    f.add(fx::floor(hashf(i, 1) * float(w)), fx::floor(hashf(i, 2) * float(h - 4)), {v, v, v * 1.1f}, 0.8f);
  }

  // Pines in shadow along the bottom, one every 3 columns, 3 to 5 LED tall.
  for (int x = 0; x < w; x += 3) {
    const int ht = 3 + int(hashf(x, 7) * 3), px = x + int(hashf(x, 8) * 2);
    for (int j = 0; j < ht; j++)
      for (int d = -(j >> 1); d <= (j >> 1); d++)
        f.set(float(px + d), float(h - ht + j), rgb(2, 5, 8));
  }

  f.out(canvas);
}

void register_aurora(zilloscope::Registry &registry) {
  registry.effects().add("aurora", [](const zilloscope::Params &params, zilloscope::Registry &) {
    return std::unique_ptr<zilloscope::Effect>(new AuroraEffect(params));
  });
}

}  // namespace zillominee
