#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "ducks_kit.h"

#include <cmath>

namespace megazillo {
namespace ducks {

using namespace zilloscope;
using fx::wave;

// ======================= who wears what =======================

int Options::hat_of(uint32_t seed, int index) const {
  return costume == kRandom ? int((hash32(seed, 5) % kHats + uint32_t(index) * 3) % kHats) : costume;
}

int Options::plumage_of(uint32_t seed, int index) const {
  return plumage == kMixed ? int((hash32(seed, 9) % kPlumages + uint32_t(index)) % kPlumages) : plumage;
}

// ======================= on the display =======================

void stamp(Pen &pen, const toon::Picture &picture, float x, float y, const Rgb *palette, const Stamp &how) {
  const int left = whole(x) + (how.left ? 1 - picture.w - picture.left : picture.left), top = whole(y) + picture.top;
  const int first = std::max({left, how.from, 0}), last = std::min({left + picture.w, how.to, kWidth});
  if (first >= last)
    return;
  for (int row = std::max(top, 0); row < std::min(top + picture.h, kHeight); row++) {
    const uint8_t *cells = picture.cells + (row - top) * picture.w;
    const uint8_t *cell = how.left ? cells + (left + picture.w - 1 - first) : cells + (first - left);
    const int step = how.left ? -1 : 1;
    uint8_t *q = pen.row(row) + first * 3;
    for (int column = first; column < last; column++, cell += step, q += 3)
      if (*cell && (how.water == nullptr || row < how.water[column]))
        Pen::write(q, palette[*cell]);
  }
}

void stamp(Pen &pen, const toon::Picture &picture, float x, float y, const Stamp &how) {
  stamp(pen, picture, x, y, picture.palette, how);
}

void reflect(Pen &pen, const toon::Picture &picture, float x, float y, uint64_t now) {
  constexpr float kSqueezed = 0.55f;
  const int left = whole(x) + picture.left, up = -picture.top, line = whole(y);
  const float ripple = angle(now, 160000);
  const int hole = beat(now, 3, 4);  // rows without a reflection, that move
  for (int j = 1; float(j) < float(up) * kSqueezed; j++) {
    const int row = std::min(picture.h - 1, up - whole(float(j) / kSqueezed)), to = line + j;
    if (row < 0 || to >= kHeight)
      break;
    if (((to + hole) & 3) == 0)
      continue;
    const int at = left + whole(1.6f * wave(float(to * 34) + ripple));
    const uint8_t *cell = picture.cells + row * picture.w;
    for (int i = std::max(0, -at); i < std::min(int(picture.w), kWidth - at); i++)
      if (cell[i])
        Pen::blend(pen.row(to) + (at + i) * 3, picture.palette[cell[i]], 87);
  }
}

void say(Pen &pen, const char *text, float x, float y, float k) {
  if (k <= 0)
    return;
  const float grown = k < 0.5f ? k * 2.3f : 1.15f - (k - 0.5f) * 0.3f;  // a little too large, then right
  const int width = Pen::text_width(text), half = whole(float(width + 7) * grown / 2), high = whole(11 * grown / 2);
  const int middle = whole(std::clamp(x + float(half) / 2, float(half + 1), float(kWidth - half - 2)));
  const int row = whole(std::max(float(high + 1), y - float(high) - 3));
  const auto box = [&](int more, Rgb c) {
    for (int j = -high - more; j <= high + more; j++) {
      const int cut = std::max(0, 2 - (high + more - std::abs(j)));  // round corners
      pen.span(middle - half - more + cut, middle + half + more - cut, row + j, c);
    }
  };
  const int tail = middle - whole(float(half) / 2);
  box(1, kInk);
  for (int j = 0; j < 5; j++)
    pen.rect(tail - 1 - (j >> 1), row + high + j, 6 - j, 1, kInk);
  box(0, kWhite);
  for (int j = 0; j < 4; j++)
    pen.rect(tail - (j >> 1), row + high + j, 4 - j, 1, kWhite);
  if (k > 0.4f)
    pen.text(text, middle - (width >> 1), row - 2, kInk);
}

void splash(Pen &pen, float x, float y, float t, float force) {
  if (t < 0 || t > 0.9f)
    return;
  for (int i = 0; i < 11; i++) {
    const float side = float(i - 5) / 5;
    const float to_x = x + side * 26 * t * force;
    const float to_y = y - (26 - 12 * std::fabs(side)) * force * t * 2.2f + 62 * t * t;
    const int size = t < 0.5f && i % 3 == 0 ? 2 : 1;
    if (to_y <= y)
      pen.rect(whole(to_x), whole(to_y), size, size, Rgb(220, 246, 255));
  }
}

int shout_width(const char *text) { return fx::text_width(text, 2); }

void shout(Pen &pen, const char *text, int x, int y, Rgb color) {
  // The outline first, all of it: a square around each point of the letters.
  fx::text_pixels(0, 0, text, 1, 1, [&](int i, int j) { pen.rect(x + 2 * i - 1, y + 2 * j - 1, 5, 5, kInk); });
  fx::text_pixels(0, 0, text, 1, 1, [&](int i, int j) { pen.rect(x + 2 * i, y + 2 * j, 2, 2, color); });
}

// ======================= the hour =======================

Hour Hour::at(Time time, uint64_t now) {
  Hour hour;
  if (time != Time::CYCLING) {
    hour.from = hour.to = int(time) - int(Time::DAY);
  } else {
    static constexpr int kOrder[4] = {0, 1, 2, 1};
    constexpr uint32_t kEach = 24000;  // ms, the last quarter of them on the way to the next
    const uint32_t at = uint32_t(now % (4 * kEach)), place = at / kEach;
    hour.from = kOrder[place];
    hour.to = kOrder[(place + 1) & 3];
    hour.part = fx::ease(float(int(at % kEach) - int(kEach * 3 / 4)) / float(kEach / 4));
  }
  hour.night = hour.from == 2 ? 1 - (hour.to == 2 ? 0 : hour.part) : hour.to == 2 ? hour.part : 0;
  return hour;
}

void sky(Pen &pen, const Hour &hour, int bottom, uint64_t now, float sun_x, float sun_y) {
  static constexpr Rgb kBands[4][3] = {{{34, 140, 236}, {92, 40, 140}, {10, 10, 44}},
                                       {{86, 186, 252}, {206, 62, 130}, {16, 20, 70}},
                                       {{150, 220, 255}, {255, 122, 80}, {28, 36, 102}},
                                       {{206, 240, 255}, {255, 190, 80}, {44, 58, 134}}};
  for (int i = 0; i < 4; i++) {
    const int from = (bottom * i + 3) / 4, to = (bottom * (i + 1) + 3) / 4;
    pen.rect(0, from, kWidth, to - from, hour.of(kBands[i]));
  }
  if (hour.night > 0.3f) {
    constexpr Rgb kStar{255, 250, 210};
    const float twinkle = angle(now, 60000);
    for (int i = 0; i < 34; i++) {
      const int x = int(hash_xy(uint32_t(i), 3) % kWidth), y = int(hash_xy(uint32_t(i), 8) % uint32_t(bottom));
      const float light = 0.5f + 0.5f * wave(twinkle + float(i * 40));
      pen.mix(x, y, kStar, part256(hour.night * light));
      if (i % 9 == 0 && light > 0.6f)
        for (const auto &by : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
          pen.mix(x + by.first, y + by.second, kStar, part256(hour.night * light * 0.4f));
    }
  }
  static constexpr Rgb kHalo[3] = {{190, 236, 255}, {255, 170, 90}, {54, 66, 146}};
  static constexpr Rgb kDisc[3] = {{255, 236, 90}, {255, 220, 90}, {250, 246, 214}};
  // Lower at sunset.
  sun_y += 9 * ((hour.from == 1 ? 1 - hour.part : 0) + (hour.to == 1 ? hour.part : 0));
  const Rgb halo = hour.of(kHalo), disc = hour.of(kDisc);
  const float breath = 0.6f * wave(angle(now, 40000));
  for (const auto &ring : {std::pair<float, int>{17, 90}, {13, 128}})
    Pen::rows_of_disc(sun_x, sun_y, ring.first + breath, [&](int y, int left, int right) {
      uint8_t *q = pen.row(y) + left * 3;
      for (int x = left; x <= right; x++, q += 3)
        Pen::blend(q, halo, ring.second);
    }, 0, bottom);
  const auto spot = [&](float x, float y, float r, Rgb c) {
    Pen::rows_of_disc(x, y, r, [&](int row, int left, int right) { pen.span(left, right, row, c); }, 0, bottom);
  };
  spot(sun_x, sun_y, 8.5f, disc);
  if (hour.night > 0.5f) {
    constexpr Rgb kCrater{222, 212, 176};
    spot(sun_x - 3, sun_y - 2, 1.6f, kCrater);
    spot(sun_x + 2, sun_y + 2, 2.1f, kCrater);
    spot(sun_x + 3, sun_y - 4, 1, kCrater);
  } else {
    const int x = whole(sun_x), y = whole(sun_y);
    pen.rect(x - 4, y - 2, 2, 3, kInk);
    pen.rect(x + 3, y - 2, 2, 3, kInk);
    for (int i = -3; i <= 3; i++)
      pen.put(x + i, y + (std::abs(i) > 2 ? 3 : 4), kInk);
  }
}

// ======================= the clouds =======================

namespace {

// A cloud is baked in these colours, and drawn in those of the hour, in the same order.
constexpr toon::Tones kCloudKeys{{1, 0, 0}, {2, 0, 0}, {3, 0, 0}};

}  // namespace

void Clouds::add(Flock &flock, uint32_t seed, int width) {
  if (count_ == kMost)
    return;
  Rng rng = rng_of(seed, 77);
  toon::Toon &t = flock.pen().start(1);
  t.group(0);
  const int puffs = std::max(3, whole(float(width) / 9));
  const float w = float(width);
  for (int i = 0; i < puffs; i++) {
    const float u = (float(i) + 0.5f) / float(puffs), h = w * (0.12f + 0.14f * wave(u * 128)) + fx::rangef(rng, -1, 1.5f);
    t.ellipse((u - 0.5f) * w, -h * 0.7f, w * 0.62f / float(puffs) + 2.5f, h, kCloudKeys);
  }
  t.stroke(-w * 0.42f, -1.5f, w * 0.42f, -1.5f, 2.2f, 2.2f, kCloudKeys.dark);
  pictures_[count_++] = flock.keep();
}

void Clouds::scatter(Flock &flock, uint32_t seed, int count, int low, int high) {
  for (int i = 0; i < count; i++)
    add(flock, uint32_t(i) + (seed & 7), low + int(hash32(seed, uint32_t(i), 61) % uint32_t(high - low)));
}

void Clouds::draw(Pen &pen, const Hour &hour, int index, float x, float y) const {
  static constexpr Rgb kTones[3][3] = {{{238, 248, 255}, {255, 178, 150}, {66, 74, 140}},
                                       {{255, 255, 255}, {255, 220, 176}, {96, 106, 176}},
                                       {{188, 220, 246}, {206, 104, 140}, {44, 48, 106}}};
  const toon::Picture &picture = pictures_[index];
  Rgb palette[toon::kColors];
  for (int i = 0; i < picture.colors; i++)
    for (int tone = 0; tone < 3; tone++)
      if (picture.palette[i] == (tone == 0 ? kCloudKeys.base : tone == 1 ? kCloudKeys.light : kCloudKeys.dark))
        palette[i] = hour.of(kTones[tone]);
  stamp(pen, picture, x, y, palette);
}

void Clouds::drift(Pen &pen, const Hour &hour, uint32_t seed, uint64_t now, int count, uint32_t speed, int top,
                   int bottom) const {
  constexpr int kSpan = kWidth + 80;
  const float gone = travel(now, speed, kSpan);
  for (int i = 0; i < count; i++) {
    const uint32_t index = uint32_t(i);
    const float x = fx::wrapf(float(i * kSpan / count + int(hash32(seed, index, 62) % 30)) - gone, kSpan) - 40;
    draw(pen, hour, i, x, float(top + int(hash32(seed, index, 63) % uint32_t(std::max(1, bottom - top)))));
  }
}

}  // namespace ducks
}  // namespace megazillo
