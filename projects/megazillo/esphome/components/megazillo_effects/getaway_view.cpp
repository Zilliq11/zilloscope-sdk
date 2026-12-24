#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "getaway_view.h"

namespace megazillo {
namespace getaway {

Light::Lamp Light::lamp(float radius, float red, float green, float blue) {
  Lamp lamp;
  lamp.wide = int(std::max(radius, 0.5f) * 8);
  lamp.reach = lamp.wide * lamp.wide;
  lamp.inverse = (1u << 31) / uint32_t(lamp.reach);
  const uint32_t r = uint32_t(red * 16384), g = uint32_t(green * 16384), b = uint32_t(blue * 16384);
  for (int i = 0; i < Lamp::kSteps; i++) {
    const uint32_t left = uint32_t(2 * Lamp::kSteps - 2 * i - 1);  // from the middle of the step to the end
    const uint32_t fall = left * left / Lamp::kSteps;              // 252 in the first one
    lamp.at[i] = (r * fall >> 16) << 21 | (g * fall >> 16) << 11 | (b * fall >> 16);
  }
  return lamp;
}

void Light::begin(float red, float green, float blue) {
  red_ = int(red * 256);
  green_ = int(green * 256);
  blue_ = int(blue * 256);
  first_row_ = kRows;
  last_row_ = -1;
  std::memset(squares_, 0, sizeof(squares_));
}

void Light::add(const Lamp &lamp, float x, float y) {
  // Whole numbers from here: 16ths of a square
  const int across = down(x * 8), along = down(y * 8);
  const int left = std::max(0, (across - lamp.wide + 15) >> 4);
  const int right = std::min(kColumns - 1, (across + lamp.wide) >> 4);
  const int top = std::max(0, (along - lamp.wide + 15) >> 4);
  const int bottom = std::min(kRows - 1, (along + lamp.wide) >> 4);
  if (left > right || top > bottom)
    return;
  first_row_ = std::min(first_row_, top);
  last_row_ = std::max(last_row_, bottom);
  const int reach = lamp.reach, dx = left * 16 - across;
  const uint32_t inverse = lamp.inverse;
  for (int j = top; j <= bottom; j++) {
    const int dy = j * 16 - along;
    int square = dx * dx + dy * dy, more = 32 * dx + 256;
    uint32_t *q = squares_[j] + left;
    for (int i = left; i <= right; i++, q++, square += more, more += 512)
      if (square < reach)
        *q += lamp.at[uint32_t(square) * inverse >> 25];
  }
}

void Light::apply(uint8_t *pixels, const Mask &shining) const {
  const bool day = red_ == 256 && green_ == 256 && blue_ == 256;
  const int from = day ? first_row_ : 0, to = day ? last_row_ + 1 : kRows;
  for (int j = from; j < to; j++) {
    const uint32_t *square = squares_[j];
    uint8_t *q = pixels + j * 2 * kWidth * 3;
    for (int word = 0; word < Mask::kWords; word++) {
      uint32_t above = shining.row(j * 2)[word], below = shining.row(j * 2 + 1)[word];
      for (int i = 0; i < 16; i++, q += 6, above >>= 2, below >>= 2) {
        const uint32_t light = *square++;
        if (day && !light)
          continue;
        const int red = red_ + int(light >> 21) * 4, green = green_ + int(light >> 11 & 1023) * 4;
        const int blue = blue_ + int(light & 2047) * 4;
        const auto lit = [red, green, blue](uint8_t *p) {
          p[0] = uint8_t(std::min(p[0] * red >> 8, 255));
          p[1] = uint8_t(std::min(p[1] * green >> 8, 255));
          p[2] = uint8_t(std::min(p[2] * blue >> 8, 255));
        };
        if (!(above & 1))
          lit(q);
        if (!(above & 2))
          lit(q + 3);
        if (!(below & 1))
          lit(q + kWidth * 3);
        if (!(below & 2))
          lit(q + kWidth * 3 + 3);
      }
    }
  }
}

}  // namespace getaway
}  // namespace megazillo
