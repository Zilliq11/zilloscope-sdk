#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "getaway_garage.h"

#include <algorithm>
#include <cmath>

#include "../zilloscope_fx/fx.h"

namespace megazillo {
namespace getaway {

namespace fx = zilloscope::fx;

namespace {

template<size_t N> uint8_t number_of(const Ink (&inks)[N], char letter) {
  for (size_t i = 0; i < N; i++)
    if (inks[i].key == letter)
      return uint8_t(i + 1);
  return 0;
}

}  // namespace

Garage::Garage() : shot_(std::make_unique<Shot>()) {
  static_assert(sizeof(Garage) < 16384 && sizeof(Shot) < 16384, "small enough for the internal memory");
  static_assert(std::size(kVehicleInks) < kMostInks && std::size(kCopterInks) < kMostInks, "a place for every ink");
  static_assert(std::size(kCopter) == kHigh, "the helicopter's rows");
  for (int kind = 0; kind < kVehicleKinds; kind++) {
    const Drawing &half = kVehicles[kind].half;
    pictures_[kind].wide = half.w;
    for (int y = 0; y < kHigh / 2; y++)
      for (int x = 0; x < half.w; x++) {
        const char upper = half.rows[y][x];
        char lower = upper;
        for (const Shade &shade : kLowerHalf)
          if (shade.upper == upper)
            lower = shade.lower;
        pictures_[kind].ink[y][x] = number_of(kVehicleInks, upper);
        pictures_[kind].ink[kHigh - 1 - y][x] = number_of(kVehicleInks, lower);
      }
  }
  Picture &copter = pictures_[kVehicleKinds];
  copter.wide = int16_t(row_length(kCopter[0]));
  for (int y = 0; y < kHigh; y++)
    for (int x = 0; x < copter.wide; x++)
      copter.ink[y][x] = number_of(kCopterInks, kCopter[y][x]);

  const auto color = [](Rgb c) { return Color{uint32_t(c.r) << 16 | c.b, uint32_t(c.g) << 16 | 1}; };
  for (int paint = 0; paint <= kTaxiPaints; paint++) {
    const Paint &own = paint == kTaxiPaints ? kTaxiPaint : kPaints[paint];
    for (size_t i = 0; i < std::size(kVehicleInks); i++) {
      const Ink &ink = kVehicleInks[i];
      palettes_[paint][i + 1] = color(ink.key == 'P'   ? own.shade
                                      : ink.key == 'Q' ? own.body
                                      : ink.key == 'R' ? own.light
                                                          : ink.color);
    }
  }
  for (size_t i = 0; i < std::size(kCopterInks); i++)
    palettes_[kTaxiPaints + 1][i + 1] = color(kCopterInks[i].color);
}

void Garage::draw(uint8_t *pixels, VehicleKind kind, int paint, const Pose &pose, const Shadow &shadow, int light) {
  take_(pictures_[kind], palettes_[paint], pose, shadow);
  put_(pixels, shadow, light);
}

void Garage::draw_copter(uint8_t *pixels, const Pose &pose, const Shadow &shadow) {
  take_(pictures_[kVehicleKinds], palettes_[kTaxiPaints + 1], pose, shadow);
  put_(pixels, shadow, 256);
}

// Row by row, between the four sides of the picture.
void Garage::take_(const Picture &picture, const Palette &palette, const Pose &pose, const Shadow &shadow) {
  constexpr float kOne = 65536;  // fixed point: columns and rows of the picture
  // The points of a pixel, on none of the same rows and columns, in eighths: an edge along an axis moves in quarters
  constexpr int kPoints[4][2] = {{3, 1}, {7, 3}, {1, 5}, {5, 7}};
  rows_ = 0;
  if (!(pose.size > 1))
    return;
  const float per_pixel = float(picture.wide) / pose.size, c = fx::wave(pose.angle + 64), s = fx::wave(pose.angle);
  const float wide = pose.size / 2 + 0.7f, high = pose.size * kHigh / float(picture.wide) / 2 + 0.7f;  // half of it
  const float across = std::fabs(c) * wide + std::fabs(s) * high, along = std::fabs(s) * wide + std::fabs(c) * high;
  // Also the pixels whose shadow alone is on the display
  left_ = std::max(-std::max(shadow.x, 0), down(pose.x - across));
  top_ = std::max(-std::max(shadow.y, 0), down(pose.y - along));
  const int right = std::min({kWidth, down(pose.x + across) + 1, left_ + kSide});
  const int bottom = std::min({kHeight, down(pose.y + along) + 1, top_ + kSide});
  if (left_ >= right || top_ >= bottom)
    return;
  rows_ = bottom - top_;

  const int step_u = int(c * per_pixel * kOne), step_v = int(-s * per_pixel * kOne);
  int point_u[4], point_v[4];
  for (int i = 0; i < 4; i++) {
    point_u[i] = (step_u * kPoints[i][0] - step_v * kPoints[i][1]) / 8;
    point_v[i] = (step_v * kPoints[i][0] + step_u * kPoints[i][1]) / 8;
  }
  // Where |slope * x + at| < most, x from the middle
  const bool leans_c = std::fabs(c) > 0.02f, leans_s = std::fabs(s) > 0.02f;
  const float per_c = leans_c ? 1 / c : 0, per_s = leans_s ? -1 / s : 0;
  const float half_c = std::fabs(per_c) * wide, half_s = std::fabs(per_s) * high;
  const unsigned columns = unsigned(picture.wide);
  for (int j = 0; j < rows_; j++) {
    const float dy = float(top_ + j) + 0.5f - pose.y;
    float first = float(left_) - pose.x, last = float(right) - pose.x;
    if (leans_c) {
      first = std::max(first, -dy * s * per_c - half_c);
      last = std::min(last, -dy * s * per_c + half_c);
    }
    if (leans_s) {
      first = std::max(first, -dy * c * per_s - half_s);
      last = std::min(last, -dy * c * per_s + half_s);
    }
    const int from = std::max(left_, down(pose.x + first)), to = std::min(right, down(pose.x + last) + 1);
    shot_->from[j] = int16_t(from - left_);
    shot_->to[j] = int16_t(std::max(from, to) - left_);
    if (from >= to)
      continue;
    const float dx = float(from) - pose.x, up = float(top_ + j) - pose.y;
    int u = int(((dx * c + up * s) * per_pixel + float(picture.wide) / 2) * kOne);
    int v = int(((up * c - dx * s) * per_pixel + float(kHigh) / 2) * kOne);
    uint32_t *out = shot_->pixels + j * kSide + from - left_;
    for (int i = from; i < to; i++, u += step_u, v += step_v) {
      uint32_t red_blue = 0, green_points = 0;
      for (int k = 0; k < 4; k++) {
        const unsigned column = unsigned((u + point_u[k]) >> 16), row = unsigned((v + point_v[k]) >> 16);
        if (column >= columns || row >= unsigned(kHigh))
          continue;
        const Color &color = palette[picture.ink[row][column]];
        red_blue += color.red_blue;
        green_points += color.green_one;
      }
      *out++ = (red_blue >> 2 & 0xFF00FF) | (green_points >> 10 & 0xFF00) | green_points << 24;
    }
  }
}

void Garage::put_(uint8_t *pixels, const Shadow &shadow, int light) const {
  if (shadow.part > 0) {
    int left_of[5];  // the light left under a shadow, by the points of a pixel
    for (int i = 0; i < 5; i++)
      left_of[i] = 256 - shadow.part * i / 4;
    for (int j = 0; j < rows_; j++) {
      const int y = top_ + j + shadow.y, x = left_ + shadow.x;
      if (y < 0 || y >= kHeight)
        continue;
      const int from = std::max(int(shot_->from[j]), -x), to = std::min(int(shot_->to[j]), kWidth - x);
      const uint32_t *in = shot_->pixels + j * kSide + from;
      uint8_t *q = pixels + (y * kWidth + x + from) * 3;
      for (int i = from; i < to; i++, q += 3) {
        const int left = left_of[*in++ >> 24];
        q[0] = uint8_t(q[0] * left >> 8);
        q[1] = uint8_t(q[1] * left >> 8);
        q[2] = uint8_t(q[2] * left >> 8);
      }
    }
  }
  for (int j = std::max(0, -top_); j < rows_; j++) {
    const int from = std::max(int(shot_->from[j]), -left_);
    const uint32_t *in = shot_->pixels + j * kSide + from;
    uint8_t *q = pixels + ((top_ + j) * kWidth + left_ + from) * 3;
    for (int i = from; i < shot_->to[j]; i++, q += 3) {
      const uint32_t c = *in++;
      const int behind = 4 - int(c >> 24);
      if (behind == 4)
        continue;
      q[0] = uint8_t((q[0] * behind >> 2) + ((c >> 16 & 255) * uint32_t(light) >> 8));
      q[1] = uint8_t((q[1] * behind >> 2) + ((c >> 8 & 255) * uint32_t(light) >> 8));
      q[2] = uint8_t((q[2] * behind >> 2) + ((c & 255) * uint32_t(light) >> 8));
    }
  }
}

}  // namespace getaway
}  // namespace megazillo
