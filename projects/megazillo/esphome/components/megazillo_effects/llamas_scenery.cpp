#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "llamas_scenery.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace megazillo {
namespace llamas {

using namespace zilloscope;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;

Colorf blend(Rgb a, Rgb b, float t) {
  return {lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t)};
}
Colorf as_float(Rgb c) { return {float(c.r), float(c.g), float(c.b)}; }
Colorf times(Colorf c, float k) { return {c.r * k, c.g * k, c.b * k}; }

}  // namespace

void Scenery::start(uint32_t seed, Style style) {
  seed_ = seed;
  style_ = style;
  const bool woven = style == Style::WEAVING;
  // A smooth noise along x, a draw every `cell` pixels.
  const auto noise = [seed](float x, float cell, uint32_t key) {
    const float at = x / cell, whole = fx::floor(at);
    return lerp(unit(seed, uint32_t(int(whole)), key), unit(seed, uint32_t(int(whole) + 1), key), fx::smoothstep(at - whole));
  };
  float far[kWidth], near[kWidth], hill[kWidth];
  for (int x = 0; x < kWidth; x++) {
    const float at = float(x), q = float(woven ? x / 4 * 4 : x);
    const float peak = std::max(0.0f, 1 - std::fabs(q - 46) / 40) * 13 + std::max(0.0f, 1 - std::fabs(q - 139) / 48) * 16;
    if (woven) {
      far[x] = fx::floor((24 - peak) / 2) * 2;
      near[x] = 26 - fx::floor(std::fabs(fx::wrapf(q, 48) - 24) / 4);
      hill[x] = 28;
    } else {
      far[x] = 24 - peak - noise(at, 9, 11) * 5 - noise(at, 3, 12) * 1.6f;
      near[x] = 24 - noise(at, 26, 13) * 6 - noise(at, 7, 14) * 1.5f;
      hill[x] = 28 - noise(at, 44, 15) * 3;
    }
    ridge_[x] = uint8_t(std::max(0, pen::ceil(far[x])));
  }

  static constexpr Rgb kDusk[] = {{214, 84, 46}, {236, 140, 50}, {246, 186, 78}, {250, 214, 130}};
  base_.resize(size_t(Pen::size()));
  uint8_t *q = base_.data();
  for (int y = 0; y < kHeight; y++)
    for (int x = 0; x < kWidth; x++, q += 3) {
      const float row = float(y);
      Colorf c;
      if (row >= hill[x]) {
        if (woven) {
          const int band = (y - 28) / 6;
          const float away = std::fabs(fx::wrapf(float(x + band * 6), 12) - 6) + std::fabs(fx::wrapf(row - 28, 6) - 3) * 1.5f;
          c = as_float(away < 2.2f ? Rgb(104, 156, 62) : band & 1 ? Rgb(30, 84, 52) : Rgb(54, 116, 58));
        } else {
          c = blend(Rgb(126, 176, 74), Rgb(42, 118, 40), fx::sqrt((row - hill[x]) / (float(kHeight) - hill[x])));
          const float h = unit_xy(x, y * 3 + 7);
          c = times(c, style == Style::PIXEL ? (h > 0.86f ? 1.2f : h < 0.14f ? 0.82f : 1)
                                             : 0.94f + noise(float(x + y * 5), 11, 20) * 0.16f + (h - 0.5f) * 0.08f);
        }
      } else if (row >= near[x]) {
        c = woven ? as_float(Rgb(122, 40, 72)) : blend(Rgb(92, 128, 104), Rgb(70, 118, 84), (row - near[x]) / 8);
        if (style == Style::PIXEL && unit_xy(x, y) > 0.82f)
          c = times(c, 0.86f);
      } else if (row >= far[x]) {
        const bool snow = row - far[x] < 4 + (woven ? 0 : noise(float(x), 4, 16) * 4) && far[x] < 15;
        const bool lit = far[std::min(kWidth - 1, x + 1)] < far[std::max(0, x - 1)];  // the slope the sun is on
        if (woven)
          c = as_float(snow ? Rgb(240, 226, 196) : Rgb(58, 48, 104));
        else if (snow)
          c = as_float(lit ? Rgb(250, 250, 255) : Rgb(188, 204, 232));
        else
          c = as_float(lit ? Rgb(140, 144, 178) : Rgb(104, 110, 150));
      } else {
        c = woven ? as_float(kDusk[std::min(3, y / 6)]) : blend(Rgb(62, 142, 226), Rgb(178, 220, 246), row / 24);
      }
      q[0] = fx::channel(c.r), q[1] = fx::channel(c.g), q[2] = fx::channel(c.b);
    }
  if (!woven) {
    static constexpr Rgb kFlowers[] = {{255, 240, 120}, {255, 255, 255}, {240, 130, 170}};
    for (uint32_t i = 0; i < 34; i++) {
      const int x = int(hash32(seed, i, 31) % kWidth), y = 34 + int(hash32(seed, i, 32) % 28);
      Pen::write(&base_[size_t((y * kWidth + x) * 3)], kFlowers[i % 3]);
    }
  }

  for (int i = 0; i < 256; i++) {
    threads_[0][i] = uint8_t(i * 215 >> 8);
    threads_[1][i] = uint8_t(std::min(255, i * 266 >> 8));
    wind_[i] = uint8_t(fx::isin(i) > 0.55f ? (fx::isin(i) - 0.45f) * 410 : 0);
  }

  cloud_.assign(size_t(kCloudWide * kCloudHigh * kCloudHigh / 2), 0);  // one box for each height of a cloud (0 to 6)
  const auto oval = [](float u, float v, float wide, float high) {
    return fx::sqrt(u / wide * u / wide + v / high * v / high);
  };
  for (int high = 0; high < kCloudHigh / 2; high++)
    for (int y = 0; y < kCloudHigh; y++)
      for (int x = 0; x < kCloudWide; x++) {
        const float u = float(x - kCloudMiddle), v = float(y - 4 - high);
        const float d = woven ? std::fabs(u) / 13 + std::fabs(fx::floor(v / 2) * 2) / 5
                              : std::min(oval(u, v, 6, 3.4f), std::min(oval(u - 6, v - 1, 6, 2.4f), oval(u + 7, v - 1, 6, 2.2f)));
        if (d < 1)
          cloud_[size_t((high * kCloudHigh + y) * kCloudWide + x)] =
              uint8_t(style == Style::WOOL ? clamp01((1 - d) * 2.6f) * 235 : 243);
      }
}

void Scenery::behind(Pen &pen, uint64_t now) const {
  const bool woven = style_ == Style::WEAVING;
  std::memcpy(pen.row(0), base_.data(), base_.size());
  for (int i = 0; i < kClouds; i++) {
    const uint32_t pace = 900 + uint32_t(i) * 240, road = kCloudRoad * pace;  // ms a pixel, ms a passage
    const uint32_t from = uint32_t(unit(seed_, uint32_t(i), 41) * float(road));
    const int left = int(uint32_t((now + from) % road) / pace) - 34 - kCloudMiddle, high = int(hash32(seed_, uint32_t(i), 42) % 7);
    const uint8_t *k = &cloud_[size_t(high * kCloudHigh * kCloudWide)];
    for (int y = 0; y < kCloudHigh; y++)
      for (int x = 0; x < kCloudWide; x++, k++) {
        const int at = left + x;
        if (*k && at >= 0 && at < kWidth && y < ridge_[at])
          pen.mix(at, y, woven ? Rgb(250, 236, 206) : y - 4 - high > 0 ? Rgb(214, 230, 246) : Rgb(255, 255, 255), *k);
      }
  }
  if (woven)
    return;
  const int wind = int(now % 2304) * 256 / 9;  // on the sine table, in 256ths of its steps
  for (int y = 30; y < kHeight; y++)
    for (int x = y * 7 % 5; x < kWidth; x += 5) {
      const int k = wind_[(x * 563 + y * 1280 - wind) >> 8 & 255];
      if (k)
        pen.add(x + (k > 143 ? 1 : 0), y, Rgb(26, 34, 8), k);
    }
}

void Scenery::in_front(Pen &pen, uint64_t now) const {
  if (style_ == Style::WEAVING) {
    for (int x = 0; x < kWidth; x++)
      for (const int y : {0, 1, kHeight - 2, kHeight - 1})
        pen.put(x, y, kThreads[((x >> 1) + (y & 1)) / 2 % 5]);
    for (int y = 0; y < kHeight; y++) {  // the threads, over and under in turn, two pixels each
      uint8_t *q = pen.row(y);
      for (int x = 0; x < kWidth; x += 2) {
        const uint8_t *thread = threads_[((x >> 1) + y) & 1];
        for (int i = 0; i < 6; i++, q++)
          *q = thread[*q];
      }
    }
    return;
  }
  const float wind = float(now % 2816) / 11;
  for (int x = 0; x < kWidth; x++) {
    const int high = 1 + int(hash32(seed_, uint32_t(x), 51) % 5) - (x % 3 ? 1 : 0);
    const float sway = fx::wave(float(x * 3) - wind) * 1.2f;
    for (int j = 0; j < high; j++)
      pen.mix(fx::round_js(float(x) + sway * float(j) / 4), kHeight - 1 - j, pen::mixed(Rgb(28, 92, 30), Rgb(120, 184, 62), float(j) / 5), 230);
  }
}

}  // namespace llamas
}  // namespace megazillo
