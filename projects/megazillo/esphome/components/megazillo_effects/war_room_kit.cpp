#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "war_room_kit.h"

#include <cstdlib>

#include "cycles.h"

namespace megazillo {
namespace war_room {

using namespace zilloscope;

float direction(int x, int y) {
  if (x == 0 && y == 0)
    return 0;
  const float ax = float(std::abs(x)), ay = float(std::abs(y));
  const float q = std::min(ax, ay) / std::max(ax, ay);
  float a = q * (0.9953545f + q * q * (-0.2887679f + q * q * 0.0793392f)) * fx::kUnits;  // an arctangent, to 0.05 degree
  if (ay > ax)
    a = 64 - a;
  if (x < 0)
    a = 128 - a;
  return y < 0 ? 256 - a : a;
}

void Cloud::draw(Pen &pen, float s, int ground, uint32_t seed, const Rgb *colors) {
  constexpr float kX = 96;
  int count = 0;
  const float heat = decay(s / 6.5f), wide = ease(s, 4), thick = ease(s, 3);
  const float cap = float(ground - 9) - 25 * ease(s, 3.2f), ring = 4 + 25 * ease(s, 4.5f), roll = 5 + 5.5f * thick;
  for (int i = 0; i < kDust; i++) {
    const float side = unit(seed, 3, uint32_t(i)) * 2 - 1, high = unit(seed, 4, uint32_t(i)) * 4;
    puffs_[count++] = {float(i - 40), kX + side * (8 + 78 * wide), float(ground - 1) - high,
                       3 + 5 * thick * (1.2f - std::fabs(side)), heat * 0.75f * (1 - std::fabs(side) * 0.5f)};
  }
  for (int i = 0; i < kStem; i++) {  // smoke that goes up
    const float up = fx::wrapf(float(i) / kStem + s * 0.16f, 1), bend = up - 0.45f;
    const float r = 3 + 4 * wide * (1 + 2.24f * bend * bend);
    puffs_[count++] = {up - 10, kX + fx::wave(float(i * 97) + s * 20) * r * 0.55f,
                       float(ground) - up * (float(ground) - cap), r, heat * (1.15f - 0.4f * up)};
  }
  for (int a = 0; a < kAround; a++)
    for (int b = 0; b < kAcross; b++) {
      const uint32_t id = uint32_t(a * kAcross + b);
      const float around = (float(a) + 0.5f * float(b & 1)) * 16 + unit(seed, 5, id) * 6;
      const float across = float(b) * 42.7f - s * 26 + unit(seed, 6, id) * 14;
      const float out = fx::wave(across), down = fx::wave(across + 64);
      const float away = ring + roll * 0.8f * out, depth = away * fx::wave(around);
      puffs_[count++] = {depth, kX + away * fx::wave(around + 64), cap + roll * 0.75f * down + depth * 0.13f,
                         roll * (0.62f + 0.25f * unit(seed, 7, id)), heat * (0.78f + 0.3f * down - 0.2f * out)};
    }
  for (int i = 0; i < kTop; i++) {
    const float side = float(i - 4) / 4;
    puffs_[count++] = {ring * 0.35f + float(i), kX + side * ring * 0.72f,
                       cap - roll * 0.62f - (1 - side * side) * roll * 0.6f, roll * 0.85f, heat * 0.72f};
  }
  uint8_t order[kPuffs];
  for (int i = 0; i < kPuffs; i++)
    order[i] = uint8_t(i);
  // Two of the same depth stay in their order: the same picture whatever the library's sort.
  std::sort(order, order + kPuffs, [this](uint8_t a, uint8_t b) {
    return puffs_[a].depth != puffs_[b].depth ? puffs_[a].depth < puffs_[b].depth : a < b;
  });
  for (const uint8_t i : order) {
    const Puff &p = puffs_[i];
    const float slope = 0.5625f / p.r;
    Pen::rows_of_disc(p.x, p.y, p.r, [&](int y, int left, int right) {
      const float below = unit01(0.5f + (float(y) - p.y) * slope);
      pen.span(left, right, y, colors[int(255 * unit01(p.heat - 0.16f + 0.36f * below))]);
    });
  }
}

}  // namespace war_room
}  // namespace megazillo
