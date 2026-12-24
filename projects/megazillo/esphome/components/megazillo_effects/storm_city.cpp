#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "storm_city.h"

#include <algorithm>
#include <cstring>

#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace storm {

using namespace zilloscope;

namespace {

constexpr Rgb kCloud(150, 140, 170);
constexpr Rgb kWarmWindow(255, 206, 120), kColdWindow(170, 210, 255);
constexpr Rgb kSignBack(8, 6, 16), kWhite(255, 255, 255);

float hundredths(Rng &rng) { return float(fx::below(rng, 100)) / 100; }  // 0 to 0.99

}  // namespace

// ======================= painted once a round =======================

void paint_sky(uint8_t *pixels, int from, int to, int bottom, const Mood &mood, uint32_t number) {
  const NoiseColumns columns(24);
  const float drift = float(number * 9 % 64);  // another part of the clouds each round
  uint8_t cloud[kWidth];
  for (int y = from; y < to; y++) {
    columns.row(cloud, 6, float(y) / 7 + drift);
    const float low = float(y) / float(bottom);
    const Rgb sky = pen::mixed(mood.high, mood.low, low * low);
    const int thick = part(0.5f * (1 - low * 0.6f));
    uint8_t *q = pixels + y * kWidth * 3;
    for (int x = 0; x < kWidth; x++, q += 3) {
      Pen::write(q, sky);
      if (cloud[x] > 140)  // 0.55
        Pen::blend(q, kCloud, (cloud[x] - 140) * thick >> 8);
    }
  }
}

void Houses::begin(uint32_t seed, uint32_t number, uint32_t city) {
  rng_ = rng_of(seed, number, city);
  mast_count_ = 0;
  std::fill(tops_, tops_ + kWidth, uint8_t(kHeight));
}

void Houses::paint(uint8_t *pixels, const Mood &mood, const Look &look, int piece) {
  if (piece == 0)
    x_ = -fx::below(rng_, 8);
  Pen pen(pixels);
  for (int i = 0; i < (look.far ? 2 : 1); i++)
    if (x_ < kWidth)
      build_(pen, mood, look);
}

// A house, its windows, and a mast when it is one of the tallest.
void Houses::build_(Pen &pen, const Mood &mood, const Look &look) {
  const int wide = look.far ? 8 + fx::below(rng_, 12) : 13 + fx::below(rng_, 16);
  const int high = pen::round(float(look.tall) * (0.45f + 0.55f * hundredths(rng_))), top = look.ground - high;
  const Rgb wall = pen::mixed(look.far ? mood.far_wall : mood.near_wall, mood.low, look.far ? 0.3f : 0.05f);
  pen.rect(x_, top, wide, high, wall);
  pen.rect(x_, top, 1, high, pen::scaled(wall, 1.25f));
  pen.rect(x_ + wide - 1, top, 1, high, pen::scaled(wall, 0.7f));
  pen.rect(x_, top, wide, 1, pen::scaled(wall, 1.5f));

  const Rgb lit = rng_.below(3) ? kWarmWindow : kColdWindow, dark = pen::scaled(wall, 0.72f);
  const int every = look.far ? 3 : 4, size = look.far ? 1 : 2;
  const uint32_t awake = look.far ? 34 : 30;  // windows in a hundred
  for (int y = top + 2; y < look.ground - 3; y += every)
    for (int x = 2; x < wide - 2; x += every) {
      Rgb color = dark;
      if (rng_.below(100) < awake)
        color = pen::scaled(lit, 0.45f + 0.5f * hundredths(rng_));
      pen.rect(x_ + x, y, size, size, color);
    }

  const int middle = x_ + (wide >> 1);
  const bool tallest = float(high) > float(look.tall) * 0.8f;
  if (tallest) {
    pen.rect(middle, top - 5, 1, 5, pen::scaled(wall, 1.3f));
    if (look.far && mast_count_ < kMostMasts)
      masts_[mast_count_++] = {int16_t(middle), int16_t(top - 6)};
  }
  for (int x = std::max(x_, 0); x < std::min(x_ + wide, kWidth); x++) {
    const int first = tallest && x == middle ? top - 5 : top;
    tops_[x] = uint8_t(std::min(int(tops_[x]), std::max(first, 0)));
  }
  x_ += wide;
  if (!rng_.below(3))
    x_++;  // a gap
}

// ======================= the neon signs =======================

void hang_signs(Sign (&signs)[kHung], Rng &rng, int x0, int x1, int y0, int y1) {
  const int first = fx::below(rng, kSignCount);
  for (int i = 0; i < kHung; i++) {
    Sign &sign = signs[i];
    sign.text = kSigns[(first + i * 5) % kSignCount];
    const int letters = int(std::strlen(sign.text));
    sign.down = rng.below(2) == 0 && letters < 6;
    sign.w = int16_t(sign.down ? 7 : letters * 4 + 3);
    sign.h = int16_t(sign.down ? letters * 6 + 2 : 9);
    const float along = float(i) + 0.15f + 0.6f * hundredths(rng);
    sign.x = int16_t(std::min(pen::round(float(x0) + along * float(x1 - x0) / kHung), kWidth - sign.w - 1));
    sign.y = int16_t(std::min(y1 - sign.h, y0 + fx::below(rng, std::max(1, y1 - y0 - sign.h))));
    sign.color = kNeons[rng.below(uint32_t(kNeonCount))];
    sign.id = rng.below(999);
  }
}

float light_of(const Sign &sign, int at) {
  const CycleAt now = cycle_at(uint64_t(at), 160 + sign.id % 90, sign.id);
  if (sign.id % 3 == 0 && now.index % 3 == 0 && now.at < 26)  // a bad contact
    return hash32(sign.id, now.at >> 1) % 3 ? 0.15f : 1.0f;
  return 0.92f + 0.08f * fx::isin(at * 11 + int(sign.id));
}

void draw_sign(Pen &pen, const Sign &sign, float light) {
  const Rgb frame = pen::scaled(sign.color, light), letter = pen::mixed(frame, kWhite, 0.45f * light);
  pen.veil(sign.x, sign.y, sign.w, sign.h, kSignBack, part(0.85f));
  pen.rect(sign.x, sign.y, sign.w, 1, frame);
  pen.rect(sign.x, sign.y + sign.h - 1, sign.w, 1, frame);
  pen.rect(sign.x, sign.y, 1, sign.h, frame);
  pen.rect(sign.x + sign.w - 1, sign.y, 1, sign.h, frame);
  if (!sign.down) {
    pen.text(sign.text, sign.x + 2, sign.y + 2, letter);
    return;
  }
  char one[2] = {0, 0};
  for (int i = 0; sign.text[i]; i++) {
    one[0] = sign.text[i];
    pen.text(one, sign.x + 2, sign.y + 2 + i * 6, letter);
  }
}

}  // namespace storm
}  // namespace megazillo
