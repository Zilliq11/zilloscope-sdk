#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "sunset.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "kit.h"

namespace zillominee {

using namespace zilloscope;
using namespace kit;

namespace {

constexpr int kHorizon = 15;      // horizon row
constexpr float kCX = 17.5f;      // centre column
constexpr float kRadius = 6.5f;   // the sun's
constexpr int kSamples = 3;       // per LED and per axis
constexpr float kSub[kSamples] = {1.0f / 6, 0.5f, 5.0f / 6};

constexpr Stop kSky[] = {{0, rgb(6, 2, 24)}, {0.5f, rgb(44, 8, 74)}, {0.85f, rgb(96, 20, 96)}, {1, rgb(150, 40, 100)}};
constexpr Stop kNight[] = {{0, rgb(1, 1, 8)}, {0.6f, rgb(8, 4, 30)}, {1, rgb(30, 10, 50)}};
constexpr Stop kBody[] = {{0, rgb(255, 236, 110)}, {0.5f, rgb(255, 150, 60)}, {1, rgb(255, 50, 140)}};
constexpr Stop kSea[] = {{0, rgb(40, 8, 60)}, {1, rgb(6, 2, 24)}};

// Megazillo's two ranges, higher towards the sides: top row of each per column.
int far_top(int x) {
  const float e = std::fabs(float(x) + 0.5f - kCX) / kCX;
  return kHorizon - std::max(0, fx::round_js(e * (6.5f + 1.5f * sine(x * 8 + 77) + sine(x * 18 + 140))));
}
int near_top(int x) {
  const float e = std::max(0.0f, (std::fabs(float(x) + 0.5f - kCX) - 6) / 11.5f);
  return kHorizon - std::max(0, fx::round_js(e * (4.5f + sine(x * 12 + 140) + 0.7f * sine(x * 26 + 77))));
}

// What a sample row (its height py) gives every column, computed once per row: its sky and the sun's body and
// stripes above the horizon; below it, the grid's depth and colours, or the sea's colour and reflection. The samples
// then do only what depends on their column (the same expressions as before, so the same floats and pixels).
struct SampleRow {
  bool sky;
  // above the horizon
  Color color, body;  // the sky's colour; the sun's, at this height
  float dy2;          // the squared height above or below the sun's centre
  bool gap;           // a stripe across the sun
  // below it, the grid: depth z = 40 / rows below the horizon; `roll` is how far it has come, 0 to 3
  float z, lx_half;   // z, and half a LED of a line along the depth (z / 16)
  bool lines, across; // lines drawn (faded, not gone); on a line across the depth
  Color line, ground; // dimmed
  // or the sea, the sun's reflection broken into streaks (`glint`: 1 by day, 0 by night)
  Color base, streak;  // the sea's colour; the streak's
  float half, swing, depth;  // a streak's half width, its sideways sway, r * 0.3
  bool plain;          // no streak on this row (night, or its flicker)
};

SampleRow sample_row(float py, bool sea, float dusk, float sun_y, float drift, float roll, float shimmer, float sway,
                     uint64_t flicker, float dim) {
  SampleRow row{};
  row.sky = py < float(kHorizon);
  if (row.sky) {
    const float v = py / float(kHorizon);
    row.color = mix(gradient(kSky, v), gradient(kNight, v), dusk);
    row.body = gradient(kBody, (py - (sun_y - kRadius)) / (2 * kRadius));
    const float dy = py - sun_y;
    row.dy2 = dy * dy;
    const float o = py - (sun_y - 1);  // stripes from just above the middle down, thicker lower down
    row.gap = o >= 0 && wrapf(o - drift, 2.5f) < std::min(1.3f, 0.5f + o / 6);
  } else if (sea) {
    const float glint = 1 - dusk;
    const float r = (py - float(kHorizon)) / float(25 - kHorizon);
    row.base = gradient(kSea, r);
    const int line = int(fx::floor(py * 2));
    row.half = 6 * (1 - r * 0.5f) * (0.6f + 0.4f * wave(float(line * 37) + shimmer));
    row.swing = 1.2f * wave(float(line * 53) + sway);
    row.plain = glint <= 0 || (uint64_t(line) + flicker) % 3 == 0;
    row.streak = gradient(kBody, 0.3f + r * 0.7f);
    row.depth = r * 0.3f;
  } else {
    const float z = 40 / (py - float(kHorizon));
    // Far away the lines would merge: they fade out, down to a dim haze rather than black. At 0, the two rows under
    // the horizon were the background alone, (6, 0, 16), which a screen shows but the LEDs do not.
    const float fade = std::clamp(1.3f - z / 12, 0.15f, 1.0f);
    const float lz = wrapf(z + roll, 3);
    row.z = z;
    row.lines = fade > 0;
    row.across = std::min(lz, 3 - lz) < z * z / 80;  // half a LED
    row.lx_half = z / 16;
    const Color line{255 * fade, 50 * fade, 10 + 200 * fade}, ground = rgb(6, 0, 16);
    row.line = {line.r * dim, line.g * dim, line.b * dim};
    row.ground = {ground.r * dim, ground.g * dim, ground.b * dim};
  }
  return row;
}

// The colour of a sample: its row, and its column as px - kCX.
Color sample(const SampleRow &row, float dx, bool sea, float dusk, float dim) {
  if (row.sky) {
    Color c = row.color;
    const float q = dx * dx + row.dy2;
    if (q >= (kRadius + 4) * (kRadius + 4))  // 10.5 squared, exact: the sun and its glow are within
      return c;
    const float d = std::sqrt(q);
    if (d <= kRadius && !row.gap) {
      c = row.body;
    } else if (d > kRadius && d < kRadius + 4) {
      const float k = 1 - (d - kRadius) / 4, glow = 70 * k * k * (1 - dusk);
      c = {c.r + glow, c.g + glow * 0.35f, c.b + glow * 0.4f};
    }
    return c;
  }
  if (sea) {
    Color c = row.base;
    const float from = std::fabs(dx - row.swing);
    if (!(row.plain || from >= row.half)) {
      const Color streak = mix(row.streak, row.base, std::clamp(from / row.half, 0.0f, 1.0f) * 0.7f + row.depth);
      c = mix(row.base, streak, 1 - dusk);
    }
    return {c.r * dim, c.g * dim, c.b * dim};
  }
  const float lx = wrapf(dx * row.z / 8, 3);
  return row.lines && (row.across || std::min(lx, 3 - lx) < row.lx_half) ? row.line : row.ground;
}

}  // namespace

SunsetEffect::SunsetEffect(const Params &params)
    : pace_(params),
      cycle_(param_bool(params, "cycle", false)),
      city_(param_text(params, "background", "mountains") == "city"),
      sea_(param_text(params, "foreground", "grid") == "sea") {}

void SunsetEffect::render(Canvas &canvas, uint64_t elapsed_ms, uint32_t, Rng &) {
  const uint64_t now = pace_.at(elapsed_ms);
  const int w = canvas.width(), h = canvas.height();
  light_.resize(size_t(w) * h * 3);
  Frame f(light_, w, h);

  // cycle: 0 with the sun up, 1 when it is down, over 90 s.
  const float dusk = cycle_ ? 0.5f - 0.5f * wave(float(now % 90000) * 256 / 90000 + 64) : 0;
  const float sun_y = 10 + dusk * 12, drift = float(now * 8 / 10 % 2500) / 1000;  // stripes drift down 0.8 row/s
  const float roll = float(now * 6 % 3000) / 1000;                                  // the grid: 6 units per second
  const float shimmer = float(now * 60 % 256000) / 1000, sway = float(now * 45 % 256000) / 1000;
  const uint64_t flicker = now * 3 / 1000;
  const float dim = 1 - 0.6f * dusk;

  columns_.resize(size_t(w) * kSamples);  // each sample column's px - kCX
  for (int x = 0; x < w; x++)
    for (int i = 0; i < kSamples; i++)
      columns_[size_t(x) * kSamples + i] = float(x) + kSub[i] - kCX;
  for (int y = 0; y < h; y++) {
    SampleRow rows[kSamples];
    for (int j = 0; j < kSamples; j++)
      rows[j] = sample_row(float(y) + kSub[j], sea_, dusk, sun_y, drift, roll, shimmer, sway, flicker, dim);
    for (int x = 0; x < w; x++) {
      float acc[3] = {0, 0, 0};
      for (const SampleRow &row : rows)
        for (int i = 0; i < kSamples; i++) {
          const Color c = sample(row, columns_[size_t(x) * kSamples + i], sea_, dusk, dim);
          acc[0] += std::min(255.0f, c.r), acc[1] += std::min(255.0f, c.g), acc[2] += std::min(255.0f, c.b);
        }
      f.put(x, y, {acc[0] / 9, acc[1] / 9, acc[2] / 9});
    }
  }

  // Stars, twinkling, brighter at night.
  const float twinkle = float(now * 90 % 256000) / 1000;
  for (int i = 0; i < 16; i++) {
    const float v = (60 + 50 * wave(hashf(i, 3) * 256 + twinkle)) * (0.6f + dusk);
    f.add(fx::floor(hashf(i, 1) * float(w)), fx::floor(hashf(i, 2) * 8), {v, v * 0.85f, v}, 1);
  }

  if (city_) {
    // A skyline, lower in the middle so the sun shows; windows on every other floor, each changing every 4 s.
    int x = 0;
    for (int b = 0; x < w; b++) {
      const int bw = 3 + int(hashf(b, 1) * 4);
      const bool middle = std::fabs(float(x) + float(bw) / 2 - kCX) < 8;
      const int bh = 3 + int(hashf(b, 2) * (middle ? 6 : 9));
      for (int i = x; i < std::min(w, x + bw); i++)
        for (int y = kHorizon - bh; y < kHorizon; y++) {
          const int wy = kHorizon - 1 - y, wi = i - x;
          const bool window = wi > 0 && wi < bw - 1 && wy % 2 == 1 && y > kHorizon - bh;
          const uint64_t slot = (now + uint64_t(hashf(b, wi * 7 + wy) * 4000)) / 4000;
          const bool lit = window && hashf(b * 97 + wi * 13 + wy, int(slot)) < 0.45f;
          f.set(float(i), float(y), lit ? rgb(255, 190, 90) : y == kHorizon - bh ? rgb(90, 30, 110) : rgb(14, 4, 26));
        }
      x += bw + (hashf(b, 3) < 0.3f ? 1 : 0);
    }
  } else {
    for (int x = 0; x < w; x++) {
      const int top = far_top(x), front = near_top(x);
      for (int y = top; y < kHorizon; y++)
        f.set(float(x), float(y), y == top ? rgb(140, 45, 120) : rgb(40, 10, 64));
      for (int y = front; y < kHorizon; y++)
        f.set(float(x), float(y), y == front ? rgb(80, 22, 80) : rgb(16, 3, 30));
    }
  }
  for (int x = 0; x < w; x++)
    f.set(float(x), float(kHorizon), sea_ ? rgb(255, 110, 150) : rgb(255, 130, 170));
  f.out(canvas);
}

void register_sunset(zilloscope::Registry &registry) {
  registry.effects().add("sunset", [](const zilloscope::Params &params, zilloscope::Registry &) {
    return std::unique_ptr<zilloscope::Effect>(new SunsetEffect(params));
  });
}

}  // namespace zillominee
