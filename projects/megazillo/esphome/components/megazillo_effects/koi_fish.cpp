#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "koi_fish.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "pen.h"

namespace megazillo {
namespace koi {

using namespace zilloscope;

namespace {

constexpr int kOne = 65536;  // a pixel, in the loops
constexpr int part(float k) { return int(k * 256); }
int fixed(float v) { return int(v * kOne); }

// The way back is made of lines between points this many steps apart: less than a tenth of a pixel from the way itself.
constexpr int kStride = 6;
constexpr int kLongest = 110;  // of these points

// Half the width of the body from the nose to the tail, 1 at its widest, a value per bone: blunt at the nose, the
// widest at a third of it. In the mock-up, 1 - 0.86 ((u - 0.3) / 0.7)^1.35 from there on, no less than 0.17.
constexpr float kGirth[26] = {0.5f,    0.72f,   0.8522f, 0.8951f, 0.9335f, 0.9649f, 0.9871f, 0.9985f, 0.9929f,
                              0.9688f, 0.9378f, 0.9021f, 0.8625f, 0.8197f, 0.7741f, 0.726f,  0.6756f, 0.623f,
                              0.5685f, 0.5121f, 0.454f,  0.3942f, 0.3328f, 0.27f,   0.2057f, 0.17f};
constexpr float kFat = 0.118f;  // half its width at the widest, for a length of 1

// Points across a rib: at 0.66 pixel from each other at most, every pixel of the body has one.
constexpr float kPointsAPixel = 1 / 0.66f;
constexpr int kMostPoints = 24;
struct Parts {
  float of[kMostPoints];
};
constexpr Parts make_parts() {
  Parts parts{};
  for (int i = 1; i < kMostPoints; i++)
    parts.of[i] = 1.0f / float(i);
  return parts;
}
constexpr Parts kParts = make_parts();

}  // namespace

// ======================= a round =======================

void Shoal::begin(const School &school, uint32_t seed, uint32_t number, bool day, const Season &season) {
  school_ = school;
  day_ = day;
  black_ = under_water(Rgb(), season);
  shade_ = under_water(kUnderShade, season);
  eye_ = under_water(kEye, season);
  Rng plates = rng_of(seed, number, 51);
  for (Place &meal : meals_) {
    meal.x = float(plates.range(62, 130));
    meal.y = float(plates.range(26, 38));
  }
  Rng rng = rng_of(seed, number, 31);
  const uint32_t first = rng.below(uint32_t(kCoatCount));
  for (int i = 0; i < school.count; i++) {
    Carp &carp = carps_[i];
    carp.coat = &kCoats[(first + uint32_t(i) * 3) % uint32_t(kCoatCount)];  // all of them before the same again
    carp.pattern = rng.below(9999) % 97;
    carp.length = school.length * fx::rangef(rng, 0.78f, 1.15f);
    carp.a = float(rng.below(256));
    carp.b = float(rng.below(256));
    carp.c = float(rng.below(256));
    carp.u = fx::rangef(rng, 0.8f, 1.2f);
    if (!rng.below(2))
      carp.u = -carp.u;
    carp.v = fx::rangef(rng, 0.8f, 1.25f);
    carp.turn = float(i) * 256 / float(school.count);
    carp.reach = school.ring * (i & 1 ? 1.5f : 1.0f);
    const auto sunk = [&](Rgb c) {
      const Rgb under = under_water(c, season);
      return Ink{uint32_t(under.r - black_.r) | uint32_t(under.b - black_.b) << 16, uint32_t(under.g - black_.g)};
    };
    const Coat &coat = *carp.coat;
    carp.inks[0] = sunk(coat.base);
    carp.inks[1] = sunk(coat.patches[0].color);
    carp.inks[2] = sunk(coat.patches[1].color);
    carp.inks[3] = sunk(coat.crown);
    const Rgb fin = pen::mixed(coat.base, Rgb(255, 255, 255), 0.25f);
    carp.rays[0] = under_water(fin, season);
    carp.rays[1] = under_water(pen::scaled(fin, 0.81f), season);
  }
}

void Shoal::paint_coat(int piece) {
  const int across = piece % kAcross, index = piece / kAcross;
  if (index >= school_.count)
    return;
  Carp &carp = carps_[index];
  const Coat &coat = *carp.coat;
  uint8_t *skin = carp.skin + across;
  const float v = float(across) / 8 - 1;
  for (int i = 0; i < kAlong; i++)
    skin[i * kAcross] = 0;
  for (int k = 0; k < coat.patch_count; k++) {
    const Patches &patches = coat.patches[k];
    float draw[kAlong];
    noise_row(draw, kAlong, 7.3f * float(k), patches.count / 100, v * 0.8f + 1.7f + float(k) * 5, carp.pattern + 20);
    for (int i = 5; i < kAlong; i++)  // none on the nose
      if (draw[i] < patches.share)
        skin[i * kAcross] = uint8_t(k + 1);
  }
  if (coat.crowned)
    for (int i = 0; i < kAlong; i++) {
      const float u = float(i) / 100 - 0.13f;
      if (u * u * 60 + v * v < 0.42f)
        skin[i * kAcross] = kInks - 1;
    }
}

// ======================= the way =======================

float Shoal::at_meal(float t) const {
  if (day_ && t >= kRound)
    t -= kRound;
  return t < 620 || t > 1090 ? 0.0f : fx::smoothstep(620, 770, t) * (1 - fx::smoothstep(960, 1090, t));
}

Place Shoal::way_(const Carp &carp, float t) const {
  const float p = t * school_.pace;
  Place at = {kWidth / 2 + school_.wide * fx::wave(p * 0.26f * carp.u + carp.a) + 10 * fx::wave(p * 0.7f + carp.c),
              kHeight / 2 + school_.high * fx::wave(p * 0.4f * carp.v + carp.b) + 4 * fx::wave(p * 0.95f + carp.c)};
  const float hungry = at_meal(t);
  if (hungry > 0) {
    const Place plate = meal(t);
    const float turn = carp.turn + p * 0.8f;
    at.x += (plate.x + carp.reach * fx::wave(turn + 64) * 1.4f - at.x) * hungry;
    at.y += (plate.y + carp.reach * fx::wave(turn) * 0.8f - at.y) * hungry;
  }
  return at;
}

// Its back lies on the way that it has come by: places at equal distances from the nose, then it sways, more and more
// toward the tail.
void Swim::take_bones_(const Shoal &shoal, const Carp &carp, float t) {
  constexpr int kPlaces = 2 * (kBones - 1) + 1;  // two for a bone
  Place back[kPlaces];
  const float apart = carp.length / (kPlaces - 1);
  Place from = shoal.way_(carp, t);
  back[0] = from;
  int count = 1;
  float gone = 0, next = apart;
  int at = (int(t) + kStride - 1) / kStride * kStride;
  if (float(at) >= t)
    at -= kStride;
  for (int i = 0; i < kLongest && count < kPlaces; i++, at -= kStride) {
    const Place to = shoal.way_(carp, float(at));
    const float dx = to.x - from.x, dy = to.y - from.y, far = std::sqrt(dx * dx + dy * dy);
    if (gone + far >= next) {
      const float inverse = 1 / far;
      for (; count < kPlaces && gone + far >= next; next += apart) {
        const float k = (next - gone) * inverse;
        back[count++] = {from.x + dx * k, from.y + dy * k};
      }
    }
    gone += far;
    from = to;
  }
  for (; count < kPlaces; count++)
    back[count] = from;

  const float beat = t * 5 * shoal.school_.pace + carp.a * 3;
  for (int i = 0; i < kBones; i++) {
    const Place &a = back[std::max(0, 2 * i - 3)], &b = back[std::min(kPlaces - 1, 2 * i + 3)];
    const float dx = b.x - a.x, dy = b.y - a.y, square = dx * dx + dy * dy;
    const float inverse = square > 0 ? 1 / std::sqrt(square) : 0.0f;
    const float u = float(i) / (kBones - 1);
    const float sway = carp.length * (0.012f + 0.085f * u * u) * fx::wave(beat - u * 170);
    Bone &bone = bones_[i];
    bone.side_x = -dy * inverse;
    bone.side_y = dx * inverse;
    bone.x = back[2 * i].x + bone.side_x * sway;
    bone.y = back[2 * i].y + bone.side_y * sway;
    bone.half = kGirth[i] * carp.length * kFat;
  }

  // What is around them all. The tail goes the furthest from a bone: 0.24 of the length, and 0.235 to the side
  float left = bones_[0].x, right = left, top = bones_[0].y, bottom = top;
  for (const Bone &bone : bones_) {
    left = std::min(left, bone.x);
    right = std::max(right, bone.x);
    top = std::min(top, bone.y);
    bottom = std::max(bottom, bone.y);
  }
  const float reach = carp.length * 0.48f + 1;
  left_ = pen::floor(left - reach);
  top_ = pen::floor(top - reach);
  rows_ = pen::floor(bottom + reach) + 1 - top_;
  fits_ = rows_ <= kRows && pen::floor(right + reach) < left_ + kColumns;  // so are all of them
}

// ======================= the pixels, each one once =======================

// Points at equal steps from (x, y), in 65536ths of a pixel. Keeps the pixels that they fall in and that are not taken
// yet, each one with the number of points that were left, down to 1, in the place of its tone. Returns the first of them;
// the last one is before fresh_end_. The tones come after, in a loop of their own: two points in three are not kept.
inline uint32_t *Swim::take_row_(int x, int y, int points, int step_x, int step_y) {
  uint32_t *fresh = fresh_end_;
  if (fresh + points > fresh_ + kMostOfACarp)
    return fresh;
  x -= left_ * kOne;
  y -= top_ * kOne;
  uint32_t *const taken = taken_;
  for (int left = points; left > 0; left--, x += step_x, y += step_y) {
    const uint32_t column = uint32_t(x) >> 16, row = uint32_t(y) >> 16;
    uint32_t &word = taken[row * kTakenWords + (column >> 5)];
    const uint32_t others = word;
    // Expected: else the chip's compiler makes ready what is kept before it knows that it is
    if (__builtin_expect(others >> (column & 31) & 1, 1))
      continue;
    word = others | 1u << (column & 31);
    *fresh++ = row << 16 | uint32_t(left) << 7 | column;
  }
  uint32_t *const first = fresh_end_;
  fresh_end_ = fresh;
  return first;
}

// Rows of points across the body, from the nose, less than a pixel apart, and rows less than a pixel apart too: between
// two bones, as many as the longer of its two sides asks for, more on the outside of a bend. A pixel takes the first
// point that falls in it.
void Swim::take_body_(const Shoal &shoal, const Carp &carp) {
  static_assert(kAlong == 4 * (kBones - 1) + 1, "a place of the coat every quarter of a bone");
  const auto square = [](float x, float y) { return x * x + y * y; };
  const float scale = carp.length / (100 * 1.7f);  // rows of scales, 1.7 pixels each, for a place of the coat
  const int ridge = pen::round(128 * shoal.school_.size);
  for (int i = 0; i + 1 < kBones; i++) {
    const Bone &a = bones_[i], &b = bones_[i + 1];
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float side_x = b.side_x - a.side_x, side_y = b.side_y - a.side_y, half = b.half - a.half;
    const float out_x = b.side_x * b.half - a.side_x * a.half, out_y = b.side_y * b.half - a.side_y * a.half;
    const float longest = std::max(square(dx + out_x, dy + out_y), square(dx - out_x, dy - out_y));
    int ribs = 1;
    while (ribs < 8 && float(ribs * ribs) * (0.66f * 0.66f) < longest)
      ribs++;
    for (int j = 0; j < ribs; j++) {
      const float k = float(j) * kParts.of[ribs], width = a.half + half * k;
      const float nx = a.side_x + side_x * k, ny = a.side_y + side_y * k;
      const float along = (float(i) + k) * 4, row = along * scale;
      const int points = std::min(kMostPoints, int(2 * width * kPointsAPixel) + 2);
      const float apart = 2 * width * kParts.of[points - 1];
      const int step = fixed(2 * kParts.of[points - 1]), first = kOne - points * step;  // across, from 1 to -1
      const int slant = int(part(0.14f) * (nx + ny));     // how much more light the right side has
      const int wide = int(width * 256);
      const uint8_t *skin = carp.skin + int(along + 0.5f) * kAcross;
      const int line = int(row);
      const bool scales = carp.coat->scaled && along > 20 && row - float(line) < 0.36f;  // every other row is shifted
      const int shift = (line & 1) * 128;
      const bool back = along > 36 && along < 62;  // the fin on it
      uint32_t *pixel = take_row_(fixed(a.x + dx * k + nx * width + 0.5f), fixed(a.y + dy * k + ny * width + 0.5f), points,
                                  fixed(-nx * apart), fixed(-ny * apart));
      for (uint32_t *const end = fresh_end_; pixel < end; pixel++) {
        const int left = int(*pixel >> 7 & 511);
        const int e = (first + left * step) >> 8, off = e * wide >> 8;  // 256: at the edge; a pixel from the middle
        int light = part(1.06f) - (e * e * part(0.42f) >> 16) - (e * slant >> 8);
        if (scales && std::abs((((off * 160 >> 8) + shift) & 255) - 128) > 31)
          light = light * part(0.74f) >> 8;
        if (back && std::abs(off) < ridge)
          light = light * part(0.7f) >> 8;
        *pixel += (tone(skin[(e + 256 + 16) >> 5], uint32_t(light) >> 1) - uint32_t(left)) << 7;
      }
    }
  }
}

// The fins and the tail, where the body is not.
void Swim::take_fins_(const Shoal &shoal, const Carp &carp, float t) {
  constexpr float kApart = 0.66f;
  const float length = carp.length;
  // A row of points along (dx, dy), `wide` on each side of its middle; hole: nothing so near the middle; rays: how many
  // for a pixel, light and dark in turn.
  const auto row = [&](float x, float y, float dx, float dy, float wide, float hole, float rays, Fin fin) {
    const int step_x = fixed(dx * kApart), step_y = fixed(dy * kApart), step = fixed(kApart * rays);
    const int px = fixed(x - dx * wide + 0.5f), py = fixed(y - dy * wide + 0.5f), ray = fixed(90 - wide * rays);
    const int points = int(2 * wide / kApart) + 1;
    const auto some = [&](int from, int count) {
      const int last = ray + (from + count) * step;
      uint32_t *pixel = take_row_(px + from * step_x, py + from * step_y, count, step_x, step_y);
      for (; pixel < fresh_end_; pixel++) {
        const int left = int(*pixel >> 7 & 511);
        *pixel += (uint32_t(fin) + (~uint32_t(last - left * step) >> 16 & 1) - uint32_t(left)) << 7;
      }
    };
    const int side = hole > 0 ? int((wide - hole) / kApart) + 1 : points;  // points on each side of the hole
    if (2 * side >= points) {
      some(0, points);
    } else {
      some(0, side);
      some(points - side, side);
    }
  };
  const auto fins = [&](int bone, float far, float wide, float flap, Fin fin) {
    const Bone &a = bones_[bone], &b = bones_[bone + 1], &c = bones_[bone + 2];
    const float x = (a.x + b.x) / 2, y = (a.y + b.y) / 2, nx = (a.side_x + b.side_x) / 2, ny = (a.side_y + b.side_y) / 2;
    const float back_x = (b.x + c.x) / 2 - x, back_y = (b.y + c.y) / 2 - y;
    const float square = back_x * back_x + back_y * back_y, inverse = square > 0 ? 1 / std::sqrt(square) : 0.0f;
    const float tx = back_x * inverse, ty = back_y * inverse, from = (a.half + b.half) * 0.4f, whole = 1 / far;
    for (float at = 0; at < far; at += kApart) {
      const float z = at * whole, half = wide * std::sqrt(z) * (1 - 0.3f * z * z * z * z), out = from + at * flap;
      for (const float side : {1.0f, -1.0f})
        row(x + nx * side * out + tx * at * 0.75f, y + ny * side * out + ty * at * 0.75f, tx, ty, half, 0, 1.2f, fin);
    }
  };
  fins(6, length * 0.17f, length * 0.05f, 0.75f + 0.22f * fx::wave(t * 3 + carp.b), FRONT);
  if (length > 26)
    fins(14, length * 0.09f, length * 0.03f, 0.6f, REAR);

  // The tail, split at its end, bends with the body.
  const Bone &end = bones_[kBones - 1], &before = bones_[kBones - 4];
  const float dx = end.x - before.x, dy = end.y - before.y, square = dx * dx + dy * dy;
  const float inverse = square > 0 ? 1 / std::sqrt(square) : 0.0f, tx = dx * inverse, ty = dy * inverse;
  const float tail = length * 0.24f, split = tail * 0.62f;
  const float bend = fx::wave(t * 5 * shoal.school_.pace + carp.a * 3 - 215) * 0.45f / tail;
  for (float far = 0; far < tail; far += kApart) {
    const float swing = bend * far * far;
    row(end.x + tx * far + end.side_x * swing, end.y + ty * far + end.side_y * swing, end.side_x, end.side_y,
        length * 0.026f + far * 0.42f, (far - split) * 0.95f, 1.1f, TAIL);
  }
}

// The pixels of the carp that is taken, with those of the others: row after row.
void Swim::sort_(int index) {
  Shown &shown = shown_[index];
  uint16_t *const from = shown.from;
  shown.left = int16_t(left_);
  shown.top = int16_t(top_);
  shown.rows = int16_t(rows_);
  const uint32_t *const end = std::min(fresh_end_, fresh_ + (kMostPixels - count_));
  // Each row is counted two places further, then its place is the one before: it ends up as the start of the next one
  std::memset(from, 0, size_t(rows_ + 2) * sizeof(from[0]));
  for (const uint32_t *pixel = fresh_; pixel < end; pixel++)
    from[(*pixel >> 16) + 2]++;
  uint32_t at = uint32_t(count_);
  for (int row = 0; row < rows_ + 2; row++) {
    at += from[row];
    from[row] = uint16_t(at);
  }
  for (const uint32_t *pixel = fresh_; pixel < end; pixel++)
    pixels_[from[(*pixel >> 16) + 1]++] = uint16_t(*pixel);
  count_ = int(at);
}

void Swim::take(const Shoal &shoal, float t) {
  static_assert(tone(kInks - 1, kDarkest + kLights - 1) < 512 && kColumns <= 128, "9 bits for the tone, 7 for the column");
  shoal_ = &shoal;
  count_ = 0;
  for (int i = 0; i < shoal.count(); i++) {
    const Carp &carp = shoal.carps_[i];
    take_bones_(shoal, carp, t);
    fresh_end_ = fresh_;
    if (fits_) {
      std::memset(taken_, 0, size_t(rows_ * kTakenWords) * sizeof(taken_[0]));
      take_body_(shoal, carp);
      take_fins_(shoal, carp, t);
    } else {
      rows_ = 0;
    }
    sort_(i);
    const Bone &a = bones_[1], &b = bones_[2];
    const float half = 0.69f * kFat * carp.length, corner = shoal.school_.size * 0.3f;
    for (int eye = 0; eye < 2; eye++) {
      const float side = eye ? -1.0f : 1.0f;
      shown_[i].eyes[eye][0] = int16_t(pen::round((a.x + b.x) / 2 + a.side_x * half * side - corner));
      shown_[i].eyes[eye][1] = int16_t(pen::round((a.y + b.y) / 2 + a.side_y * half * side - corner));
    }
  }
}

// ======================= a carp =======================

// On the bed, and on the carps that are deeper. By whole pixels from the carp: it moves with it, and with the sun.
void Swim::draw_shade_(Band &pen, int index, const Shade &shade) const {
  const int dark = pen::round(shade.depth * 0.34f * 256);
  if (dark <= 0)
    return;
  const Shown &shown = shown_[index];
  const float size = shoal_->school_.size;
  const int left = shown.left + pen::round(shade.x * size), down = pen::round(shade.y * size);
  const int keep = 256 - dark;
  const Rgb color = shoal_->shade_;
  const int red = color.r * dark, green = color.g * dark, blue = color.b * dark;
  const int top = shown.top + down, bottom = std::min(top + shown.rows, pen.bottom());
  for (int y = std::max(top, pen.top()); y < bottom; y++) {
    const uint16_t *const from = shown.from + (y - top), *const end = pixels_ + from[1];
    uint8_t *const line = pen.row(y);
    for (const uint16_t *pixel = pixels_ + from[0]; pixel < end; pixel++) {
      const int x = left + (*pixel & 127);
      if (uint32_t(x) >= uint32_t(kWidth))
        continue;
      uint8_t *q = line + x * 3;
      q[0] = uint8_t((q[0] * keep + red) >> 8);
      q[1] = uint8_t((q[1] * keep + green) >> 8);
      q[2] = uint8_t((q[2] * keep + blue) >> 8);
    }
  }
}

void Swim::draw_carp_(Band &pen, int index, const Waves &waves) const {
  const Shown &shown = shown_[index];
  const Carp &carp = shoal_->carps_[index];
  const Rgb black = shoal_->black_;
  const uint32_t water = black.r | black.g << 8 | black.b << 16;  // over the body
  constexpr int kCovers[kFins / 2] = {part(0.8f), part(0.82f), part(0.92f)};  // of the front fins, the rear ones, the tail
  const int bottom = std::min(shown.top + shown.rows, pen.bottom());
  for (int y = std::max(int(shown.top), pen.top()); y < bottom; y++) {
    const uint16_t *const from = shown.from + (y - shown.top), *const end = pixels_ + from[1];
    const uint16_t *at = pixels_ + from[0];
    if (at == end)
      continue;
    const Waves::Row light = waves.row(y);
    uint8_t *const line = pen.row(y);
    static_assert(kLights == 128, "the ink is in the highest two bits");
    // The body first, then the fins: a row keeps the order they were taken in
    for (; at < end && *at >> 7 >= kFins; at++) {
      const uint32_t pixel = *at;
      const int x = shown.left + int(pixel & 127);
      if (uint32_t(x) >= uint32_t(kWidth))
        continue;
      // Red and blue go together, 16 bits each: no more than 255 x 143 / 128 + 255
      constexpr uint32_t kBoth = 0x01ff01ff;
      const Ink &ink = carp.inks[pixel >> 14];
      const uint32_t k = (pixel >> 7) % kLights + kDarkest, over = light.at(x) + water;
      const uint32_t both = (ink.red_blue * k >> 7 & kBoth) + (over & 0xff00ff);
      uint8_t *q = line + x * 3;
      q[0] = uint8_t(std::min(255u, unsigned(both & 0xffff)));
      q[1] = uint8_t(std::min(255u, unsigned((ink.green * k >> 7) + (over >> 8 & 255))));
      q[2] = uint8_t(std::min(255u, unsigned(both >> 16)));
    }
    for (; at < end; at++) {
      const int x = shown.left + int(*at & 127), tone = *at >> 7;
      if (uint32_t(x) >= uint32_t(kWidth))
        continue;
      const uint32_t over = light.at(x);
      const Rgb c = carp.rays[tone & 1];
      const int cover = kCovers[tone >> 1];
      uint8_t *q = line + x * 3;
      q[0] = uint8_t(std::min(255, q[0] + ((c.r + int(over & 255) - q[0]) * cover >> 8)));
      q[1] = uint8_t(std::min(255, q[1] + ((c.g + int(over >> 8 & 255) - q[1]) * cover >> 8)));
      q[2] = uint8_t(std::min(255, q[2] + ((c.b + int(over >> 16) - q[2]) * cover >> 8)));
    }
  }
  for (const auto &eye : shown.eyes)
    pen.put(eye[0], eye[1], shoal_->eye_);
}

void Swim::draw(Band &pen, const Shade &shade, const Waves &waves) const {
  for (int i = 0; i < shoal_->count(); i++) {
    draw_shade_(pen, i, shade);
    draw_carp_(pen, i, waves);
  }
}

}  // namespace koi
}  // namespace megazillo
