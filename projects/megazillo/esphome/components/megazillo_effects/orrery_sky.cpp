#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "orrery_sky.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace orrery {

using namespace zilloscope;

namespace {

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr Rgb kNight(2, 3, 10), kClouds(40, 34, 66);
constexpr int kAcross = 210, kHigh = 80;       // the sky that the stars go round, in pixels
constexpr float kDrift = 0.0048f;              // pixels a step, for the farthest stars and the clouds
constexpr float kNear = 0.8f, kFar = 0.4f;     // of the way of the camera
constexpr int kTurn = 900, kTile = 512;        // pixels: the milky way's middle and its clouds come back after them

}  // namespace

uint8_t grain(int x, int y, int seed) {
  const uint32_t place = uint32_t((x + seed * 37) & 255) << 8 | uint32_t((y + seed * 101) & 255);
  return uint8_t((hash32(310, place) & 1023) >> 2);
}

void write_text(Pen &pen, const char *text, int letters, int x, int y, Rgb color, int scale, int k) {
  if (k <= 0)
    return;
  for (; *text && letters > 0; text++, letters--, x += 4 * scale) {
    const int cells = pen::letter(*text);
    for (int i = 0; i < 15 && cells; i++) {
      if (!(cells >> (14 - i) & 1))
        continue;
      if (k >= 256)
        pen.rect(x + i % 3 * scale, y + i / 3 * scale, scale, scale, color);
      else
        pen.veil(x + i % 3 * scale, y + i / 3 * scale, scale, scale, color, k);
    }
  }
}

void Sky::start() {
  for (int i = 0; i < kStars; i++) {
    const uint32_t h = hash32(uint32_t(i), 41);
    Star &star = stars_[i];
    star.x = float(h % 1000) / 1000;
    star.y = float((h >> 10) % 1000) / 1000;
    star.near = i % 3 == 0;
    star.rate = uint8_t(2 + i % 5);
    star.phase = uint8_t(i * 31);
    const float b = float((h >> 20) % 100) / 100, light = 0.16f + 0.8f * b * b * b;
    const Rgb color = i % 7 == 0 ? Rgb(255, 206, 160) : i % 5 == 0 ? Rgb(170, 200, 255) : Rgb(236, 240, 255);
    star.red = float(color.r) * light;
    star.green = float(color.g) * light;
    star.blue = float(color.b) * light;
  }
  for (int j = 0; j < kDown; j++)
    for (int i = 0; i <= kAround; i++)
      clouds_[j][i] = grain(i % kAround, j, 121);
  // The middle: a line of this noise at a height that never changes
  constexpr int kBetween = 230;  // ease(0.8), in 256ths
  for (int i = 0; i <= kWaves; i++)
    wave_[i] = uint8_t((grain(i % kWaves, 1, 120) * (256 - kBetween) + grain(i % kWaves, 2, 120) * kBetween) >> 8);
  for (int i = 0; i <= kReach; i++) {
    const float t = 1 - float(i) / kReach;
    fall_[i] = fx::channel(t * std::sqrt(t) * 255);
  }
  for (int i = 0; i < 256; i++) {
    gleam_[i] = fx::channel((float(i) / 255 - 0.3f) * 1.7f * 255);
    const float light = float(i) / 255 * 0.7f;
    tones_[i] = Rgb(fx::channel(kNight.r + kClouds.r * light), fx::channel(kNight.g + kClouds.g * light),
                    fx::channel(kNight.b + kClouds.b * light));
  }
}

// The light of the milky way on pairs of pixels: `line`, the clouds of this row by cell; `down`, the row, in eighths of
// a pixel. A function that stays one, as the loops of orrery_globes.cpp.
__attribute__((noinline)) void Sky::light_pairs_(uint8_t *o, const Pair *pair, const Pair *end, const int *line,
                                                 int down) const {
  const uint8_t *gleam = gleam_, *fall = fall_;
  const Rgb *tones = tones_;
  for (; pair != end; pair++, o += 6) {
    const int d = std::abs(pair->middle + down);
    if (d >= kReach)
      continue;
    const int here = line[pair->cell], next = line[pair->cell + 1];
    const int tone = gleam[(here + ((next - here) * pair->part >> 8)) >> 8] * fall[d] >> 8;
    if (!tone)
      continue;
    const Rgb c = tones[tone];
    Pen::write(o, c);
    Pen::write(o + 3, c);
  }
}

void Sky::draw(Pen &pen, uint64_t now_ms, float x, float y, bool drifts, const Span *hidden) const {
  constexpr int kPairs = kWidth / 2, kCells = kWidth * kAround / kTile + 3;  // the cells of the lattice on the display
  // Per pair of columns: how far above the display the middle of the milky way is, in eighths of a pixel, and the place
  // in the lattice of the clouds, from the first cell on. The two come back after 187500 and 106666.67 steps.
  Pair pairs[kPairs];
  const float along = drifts ? steps_in(now_ms, 187500) * kDrift : 0;
  const float tile = drifts ? steps_in(now_ms * 3, 320000) / 625 : 0;
  int first = 0;
  for (int i = 0; i < kPairs; i++) {
    const float here = float(i * 2) + x * kFar;
    const float w = fx::wrapf(here + 400 + along, float(kTurn)) * (float(kWaves) / kTurn);
    const int a = std::min(int(w), kWaves - 1);
    const float wave = float(wave_[a]) + float(wave_[a + 1] - wave_[a]) * ease(w - float(a));
    pairs[i].middle = int16_t(8 * (float(i * 2 - 96) * 0.22f + y * kFar + 9 * (wave / 255 - 0.5f) - 32));
    const float c = fx::wrapf(here + 900 + tile, float(kTile)) * (float(kAround) / kTile);
    const int place = std::min(int(c), kAround - 1);
    if (i == 0)
      first = place;
    pairs[i].cell = uint16_t(place < first ? place - first + kAround : place - first);
    pairs[i].part = kEase.at[std::min(int((c - float(place)) * 256), 255)];
  }
  for (int j = 0; j < kHeight; j++) {
    uint8_t *o = pen.row(j);
    // The pairs that are seen: those before `gone`, and from `back` on
    const int gone = hidden ? std::min((hidden[j].left + 1) / 2, kPairs) : kPairs;
    const int back = hidden ? std::max((hidden[j].right + 1) / 2, gone) : kPairs;
    if (gone == 0 && back == kPairs)
      continue;
    // The night everywhere, twelve bytes at a time, then what the milky way lights
    constexpr uint32_t kOne = kNight.r | kNight.g << 8 | kNight.b << 16;
    constexpr uint32_t kFours[3] = {kOne | kOne << 24, kOne >> 8 | kOne << 16, kOne >> 16 | kOne << 8};
    for (int i = 0; i < kWidth * 3; i += 12) {
      fx::store4(o + i, kFours[0]);
      fx::store4(o + i + 4, kFours[1]);
      fx::store4(o + i + 8, kFours[2]);
    }
    const float v = std::max((float(j) + y * kFar + 40) * (float(kAround) / kTile), 0.0f);
    const int b = std::min(int(v), kDown - 2), g = kEase.at[std::min(int((v - float(b)) * 256), 255)];
    int line[kCells];
    for (int i = 0, at = first; i < kCells; i++, at = at + 1 == kAround ? 0 : at + 1)
      line[i] = clouds_[b][at] * 256 + (clouds_[b + 1][at] - clouds_[b][at]) * g;
    light_pairs_(o, pairs, pairs + gone, line, j * 8);
    light_pairs_(o + back * 6, pairs + back, pairs + kPairs, line, j * 8);
  }

  const float turn = steps_in(now_ms, 256);
  const float far = x * kFar + (drifts ? steps_in(now_ms, 43750) * kDrift : 0);
  const float near = x * kNear + (drifts ? steps_in(now_ms, 21875) * 2 * kDrift : 0);
  for (const Star &star : stars_) {
    const int sx = pen::round(fx::wrapf(star.x * kAcross + (star.near ? near : far), float(kAcross))) - 9;
    const int sy = pen::round(fx::wrapf(star.y * kHigh + y * (star.near ? kNear : kFar), float(kHigh))) - 8;
    uint8_t *q = pen.at(sx, sy);
    if (!q || (hidden && sx >= hidden[sy].left && sx <= hidden[sy].right))
      continue;
    const float light = 0.75f + 0.25f * sine(turn * float(star.rate) + float(star.phase));
    q[0] = uint8_t(std::min(255, q[0] + int(star.red * light)));
    q[1] = uint8_t(std::min(255, q[1] + int(star.green * light)));
    q[2] = uint8_t(std::min(255, q[2] + int(star.blue * light)));
  }
}

}  // namespace orrery
}  // namespace megazillo
