#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "ducks_scenes.h"

#include <cmath>
#include <cstdio>

namespace megazillo {
namespace ducks {

using namespace zilloscope;
using fx::wave;

namespace {

constexpr int kTileW = 16, kTileH = 12;
constexpr int kBack = 0, kMiddle = 1, kFront = 2;  // the rows of waves
constexpr int kWorld = kWidth + 70;                // where the ducks go round

}  // namespace

void Bath::start(uint32_t seed) {
  seed_ = seed;
  flock_.start(options_.ducks, options_.ducks > 7 ? 105 : 130);
}

// Tiles, and a light that sweeps over them.
void Bath::wall_(Pen &pen, uint64_t now, int bottom) const {
  constexpr Rgb kJoint{77, 32, 88}, kTile{131, 66, 157}, kLit{160, 93, 176}, kPink{200, 96, 136};
  const float sweep = travel(now, 60000, 420) - 60;
  for (int y = 0; y < bottom; y++) {
    const int line = y % kTileH, course = y / kTileH;
    if (line == 0) {
      pen.span(0, kWidth - 1, y, kJoint);
    } else {
      for (int x = 0; x < kWidth; x += kTileW) {
        const bool pink = (x / kTileW + course) % 5 == 0;
        pen.span(x + 1, x + kTileW - 1, y, pink ? kPink : line == 1 ? kLit : kTile);
        pen.put(x, y, kJoint);
        if (!pink)
          pen.put(x + 1, y, kLit);
      }
    }
    const int from = std::max(0, whole(sweep) - y - 11), to = std::min(kWidth - 1, whole(sweep) - y + 11);
    for (int x = from; x <= to; x++) {
      const float near = std::fabs(float(x + y) - sweep);
      const int light = near < 5 ? 34 : near > 9 && near < 11 ? 20 : 0;
      if (light)
        Pen::light(pen.row(y) + x * 3, Rgb(uint8_t(light), uint8_t(light), uint8_t(light)), 256);
    }
  }
}

// The large wave, over the others.
float Bath::surge_(float x, float k) const {
  const float a = (x - crest_) / 24;
  return a > -3 && a < 3 ? k * 15 * fx::decay(a * a) : 0;
}

float Bath::level_(int row, float x) const {
  switch (row) {
    case kBack:
      return 36 + 2.6f * wave(x * 2.3f + phases_[0]) + 1.2f * wave(x * 5.1f - phases_[1]) - surge_(x, 0.7f);
    case kMiddle:
      return 48 + 3.2f * wave(x * 1.7f - phases_[2] + 60) + 1.3f * wave(x * 4.3f + phases_[3]) - surge_(x + 14, 1);
    default:
      return 58 + 2.4f * wave(x * 2.1f + phases_[4] + 120) - surge_(x + 28, 0.6f);
  }
}

// The water of a row of waves, down to `bottom`: what the next one covers for sure is left out.
void Bath::fill_(Pen &pen, int row, uint64_t now, int bottom) const {
  static constexpr Rgb kFill[3] = {{36, 150, 220}, {30, 178, 236}, {84, 214, 250}};
  static constexpr Rgb kEdge[3] = {{130, 214, 250}, {160, 236, 255}, {230, 252, 255}};
  const int16_t *top = rows_[row];
  const auto range = std::minmax_element(top, top + kWidth);
  const int first = std::max<int>(*range.first, 0), plain = std::min<int>(*range.second + 2, bottom);
  for (int y = first; y < plain; y++) {
    uint8_t *q = pen.row(y);
    for (int x = 0; x < kWidth; x++, q += 3)
      if (y >= top[x])
        Pen::write(q, y < top[x] + 2 ? kEdge[row] : kFill[row]);
  }
  if (plain < bottom)
    pen.rect(0, plain, kWidth, bottom - plain, kFill[row]);
  const float gone = travel(now, 12000, 34) + float(row * 40);
  for (int x = 0; x < kWidth; x++)
    if (top[x] + 5 < bottom && fx::wrapf(float(x) * 1.3f + gone, 34) < 12)
      pen.put(x, top[x] + 5, kEdge[row]);
}

void Bath::float_(Pen &pen, int row, int index, int count, uint64_t now) {
  const bool middle = row == kMiddle;
  const int back = int(float(options_.ducks) * 0.45f);
  const uint32_t speed = middle ? 9 : 5;  // pixels a second
  // How far it has gone, in thousandths of a pixel; another duck comes at each turn of the world.
  const uint64_t apart = uint64_t(index * kWorld * 1000 / count) + hash32(seed_, uint32_t(index), uint32_t(row + 3)) % 14 * 1000;
  const uint64_t at = apart + now * speed;
  const float x = float(at % (kWorld * 1000)) / 1000 - 35;
  const int id = index * 2 + row + int(at / (kWorld * 1000) % (kHats * kPlumages)) * 5;
  const float y = level_(row, x), slope = (level_(row, x + 7) - level_(row, x - 7)) / 14;
  const float ride = surge_(x + float(row * 14), 1);
  const bool happy = ride > 5;
  Pose pose;
  pose.scale = int16_t(!middle ? 80 : options_.ducks > 7 ? 105 : 130);
  pose.plumage = int16_t(options_.plumage_of(seed_, id));
  pose.hat = int16_t(options_.hat_of(seed_, id));
  pose.tilt = int16_t(whole(std::clamp(slope * 34, -24.0f, 24.0f) / 6) * 6);
  pose.squash = happy ? -1 : 0;
  pose.eye = happy ? WIDE : blinks(now, uint32_t(id) * 931, 3900, 140) ? SHUT : OPEN;
  pose.beak = happy ? 2 : 0;
  pose.frame = int16_t(beat(now, 14, 4));
  int16_t line[kWidth];
  for (int i = 0; i < kWidth; i++)
    line[i] = int16_t(rows_[row][i] + 1);
  Stamp how;
  how.water = line;
  const float s = float(pose.scale) / 100;
  stamp(pen, flock_.pose(middle ? back + index : index, pose), x, y + 4 * s - std::max(0.0f, ride - 6) * 0.5f, how);
  if (middle && ride > 9 && options_.word != nullptr) {
    char text[8];
    std::snprintf(text, sizeof(text), "%s!", options_.word);
    say(pen, id % 2 ? "WHEEE" : text, x + 30 * s, y - 20 * s);
  }
}

void Bath::foam_(Pen &pen, uint64_t now) const {
  constexpr Rgb kFoam{244, 250, 255}, kShade{170, 206, 246};
  const float gone = travel(now, 3000, 208), breath = angle(now, 60000);
  for (int i = 0; i < 40; i++) {
    const float x = fx::wrapf(float(i) * 5.2f + gone, 208) - 8, r = 2.5f + float(hash_xy(uint32_t(i), 51) % 4);
    const float y = level_(kFront, x) + 5 + 0.7f * wave(breath + float(i * 50)), inner = r - 1.2f;
    Pen::rows_of_disc(x, y, r, [&](int row, int left, int right) {
      const float dy = float(row) - y;
      if (dy <= 0) {
        pen.span(left, right, row, kFoam);
        return;
      }
      pen.span(left, right, row, kShade);  // the lower edge
      if (inner * inner > dy * dy) {
        const float half = std::sqrt(inner * inner - dy * dy);
        pen.span(std::max(left, pen::ceil(x - half)), std::min(right, pen::floor(x + half)), row, kFoam);
      }
    });
  }
}

void Bath::bubbles_(Pen &pen, uint64_t now) const {
  Rgb rainbow[24];  // of a rim, by x + y
  const float turn = angle(now, 51200) / 256;
  for (int i = 0; i < 24; i++) {
    const fx::Colorf c = fx::hsvf(float(i) / 24 + turn, 0.4f, 1);
    rainbow[i] = Rgb(fx::channel(c.r), fx::channel(c.g), fx::channel(c.b));
  }
  for (int i = 0; i < options_.bubbles; i++) {
    const uint32_t index = uint32_t(i), period = 5200 + hash32(seed_, index, 1) % 5000;
    const CycleAt cycle = cycle_at(now, period, hash32(seed_, index, 2) % period);
    Rng rng = rng_of(seed_, index, cycle.index, 4);
    const int column = fx::below(rng, kWidth);
    const float r = float(2 + fx::below(rng, 4)), a = float(cycle.at) / float(period);
    const float x = float(column) + 5 * wave(a * 600 + float(i * 30)), y = 60 - a * 62;
    if (a > 0.93f) {  // it bursts
      const float k = (a - 0.93f) / 0.07f;
      for (int j = 0; j < 8; j++)
        pen.add(whole(x + fx::icos(j * 32) * (r + k * 4)), whole(y + fx::isin(j * 32) * (r + k * 4)), kWhite, part256(1 - k));
      continue;
    }
    const float hollow = (r - 1.1f) * (r - 1.1f);
    Pen::rows_of_disc(x, y, r, [&](int row, int left, int right) {
      const float dy = float(row) - y;
      uint8_t *q = pen.row(row) + left * 3;
      for (int px = left; px <= right; px++, q += 3) {
        const float dx = float(px) - x;
        if (dx * dx + dy * dy > hollow)
          Pen::blend(q, rainbow[(px + row) % 24], 218);
        else
          Pen::blend(q, kWhite, 31);
      }
    });
    pen.put(whole(x - r * 0.4f), whole(y - r * 0.5f), kWhite);
  }
}

void Bath::draw(Pen &pen, uint64_t now) {
  static constexpr uint32_t kRates[5] = {46000, 60000, 52000, 70000, 64000};
  for (int i = 0; i < 5; i++)
    phases_[i] = angle(now, kRates[i]);
  crest_ = options_.gags ? (float(now % kSlot) / 1000 - 5) * 62 - 30 : -999;
  for (int row = 0; row < 3; row++)
    for (int x = 0; x < kWidth; x++)
      rows_[row][x] = int16_t(whole(level_(row, float(x))));
  const int below_back = *std::max_element(rows_[kBack], rows_[kBack] + kWidth);
  const int below_middle = *std::max_element(rows_[kMiddle], rows_[kMiddle] + kWidth);
  const int below_front = *std::max_element(rows_[kFront], rows_[kFront] + kWidth);
  const int back = int(float(options_.ducks) * 0.45f), middle = options_.ducks - back;
  wall_(pen, now, std::min(below_back, kHeight));
  fill_(pen, kBack, now, std::min(below_middle, kHeight));  // the ducks at the back sit in their own water
  for (int i = 0; i < back; i++)
    float_(pen, kBack, i, back, now);
  fill_(pen, kMiddle, now, std::min(below_front, kHeight));
  for (int i = 0; i < middle; i++)
    float_(pen, kMiddle, i, middle, now);
  fill_(pen, kFront, now, kHeight);
  foam_(pen, now);
  bubbles_(pen, now);
}

}  // namespace ducks
}  // namespace megazillo
