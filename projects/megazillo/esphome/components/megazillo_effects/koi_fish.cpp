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
  season_ = &season;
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
void Shoal::take_bones_(const Carp &carp, float t) {
  constexpr int kPlaces = 2 * (kBones - 1) + 1;  // two for a bone
  Place back[kPlaces];
  const float apart = carp.length / (kPlaces - 1);
  Place from = way_(carp, t);
  back[0] = from;
  int count = 1;
  float gone = 0, next = apart;
  int at = (int(t) + kStride - 1) / kStride * kStride;
  if (float(at) >= t)
    at -= kStride;
  for (int i = 0; i < kLongest && count < kPlaces; i++, at -= kStride) {
    const Place to = way_(carp, float(at));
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

  const float beat = t * 5 * school_.pace + carp.a * 3;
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
}

// Between two bones, as many ribs as the longer of its two sides asks for: more on the outside of a bend.
void Shoal::take_ribs_(const Carp &carp) {
  static_assert(kAlong == 4 * (kBones - 1) + 1, "a place of the coat every quarter of a bone");
  const auto square = [](float x, float y) { return x * x + y * y; };
  const float scale = carp.length / (100 * 1.7f);  // rows of scales, 1.7 pixels each, for a place of the coat
  rib_count_ = 0;
  for (int i = 0; i + 1 < kBones; i++) {
    const Bone &a = bones_[i], &b = bones_[i + 1];
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float side_x = b.side_x - a.side_x, side_y = b.side_y - a.side_y, half = b.half - a.half;
    const float out_x = b.side_x * b.half - a.side_x * a.half, out_y = b.side_y * b.half - a.side_y * a.half;
    const float longest = std::max(square(dx + out_x, dy + out_y), square(dx - out_x, dy - out_y));
    int ribs = 1;
    while (ribs < 8 && float(ribs * ribs) * (0.66f * 0.66f) < longest)
      ribs++;
    for (int j = 0; j < ribs && rib_count_ < kMostRibs; j++) {
      const float k = float(j) * kParts.of[ribs], width = a.half + half * k;
      const float nx = a.side_x + side_x * k, ny = a.side_y + side_y * k;
      const float along = (float(i) + k) * 4, row = along * scale;
      const int points = std::min(kMostPoints, int(2 * width * kPointsAPixel) + 2);
      const float apart = 2 * width * kParts.of[points - 1];
      Rib &rib = ribs_[rib_count_++];
      rib.x = fixed(a.x + dx * k + nx * width + 0.5f);
      rib.y = fixed(a.y + dy * k + ny * width + 0.5f);
      rib.dx = fixed(-nx * apart);
      rib.dy = fixed(-ny * apart);
      rib.step = fixed(2 * kParts.of[points - 1]);
      rib.slant = int16_t(part(0.14f) * (nx + ny));
      rib.half = int16_t(width * 256);
      rib.points = uint8_t(points);
      rib.along = uint8_t(along + 0.5f);
      const int scales = int(row);
      rib.scales = carp.coat->scaled && along > 20 && row - float(scales) < 0.36f ? int8_t(scales & 1) : int8_t(-1);
      rib.ridge = along > 36 && along < 62;
    }
  }
}

// ======================= the pixels, each one once =======================

// Calls ink(k) for the points of a row that fall in a pixel which is not taken yet, and keeps what it gives there: the
// ink and the light. From (x, y), in 65536ths of a pixel, by equal steps.
template<typename Ink>
inline int Shoal::take_row_(int count, int x, int y, int points, int step_x, int step_y, const Ink &ink) {
  constexpr uint32_t kAcross = kWidth + 2 * kAroundX, kDown = kHeight + 2 * kAroundY;
  x += kAroundX * kOne;
  y += kAroundY * kOne;
  const int last_x = x + (points - 1) * step_x, last_y = y + (points - 1) * step_y;
  // Between two points that are in there, all of them are
  const auto out = [](int across, int down) {
    return uint32_t(across >> 16) >= kAcross || uint32_t(down >> 16) >= kDown;
  };
  const bool cut = out(x, y) || out(last_x, last_y);
  if (count + points > kMostPixels)
    return count;
  for (int k = 0; k < points; k++, x += step_x, y += step_y) {
    if (cut && out(x, y))
      continue;
    const uint32_t column = uint32_t(x) >> 16, row = uint32_t(y) >> 16, bit = 1u << (column & 31);
    uint32_t &word = taken_[row * kTakenWords + (column >> 5)];
    if (word & bit)
      continue;
    word |= bit;
    pixels_[count++] = pixel_of(column, row, 0, 0) | ink(k);
  }
  return count;
}

// From the nose: a pixel takes the first point that falls in it.
void Shoal::take_body_(const Carp &carp) {
  const int ridge = pen::round(128 * school_.size);
  std::memset(taken_, 0, sizeof(taken_));
  int count = 0;
  for (int i = 0; i < rib_count_; i++) {
    const Rib rib = ribs_[i];
    const uint8_t *skin = carp.skin + rib.along * kAcross;
    count = take_row_(count, rib.x, rib.y, rib.points, rib.dx, rib.dy, [&](int k) {
      const int e = (kOne - k * rib.step) >> 8, off = e * rib.half >> 8;  // 256: at the edge; a pixel from the middle
      int light = part(1.06f) - (e * e * part(0.42f) >> 16) - (e * rib.slant >> 8);
      if (rib.scales >= 0 && std::abs((((off * 160 >> 8) + rib.scales * 128) & 255) - 128) > 31)
        light = light * part(0.74f) >> 8;
      if (rib.ridge && std::abs(off) < ridge)
        light = light * part(0.7f) >> 8;
      return pixel_of(0, 0, skin[(e + 256 + 16) >> 5], uint32_t(light) >> 1);
    });
  }
  pixel_count_ = count;
}

// The fins and the tail, where the body is not.
void Shoal::take_fins_(const Carp &carp, float t) {
  constexpr float kApart = 0.66f;
  const float length = carp.length;
  // A row of points along (dx, dy), `wide` on each side of its middle; hole: nothing so near the middle; rays: how many
  // for a pixel, light and dark in turn.
  const auto row = [&](float x, float y, float dx, float dy, float wide, float hole, float rays, Fin fin) {
    const int step_x = fixed(dx * kApart), step_y = fixed(dy * kApart), step = fixed(kApart * rays);
    const int px = fixed(x - dx * wide + 0.5f), py = fixed(y - dy * wide + 0.5f), ray = fixed(90 - wide * rays);
    const int points = int(2 * wide / kApart) + 1;
    const auto some = [&](int from, int count) {
      pixel_count_ = take_row_(pixel_count_, px + from * step_x, py + from * step_y, count, step_x, step_y, [&](int k) {
        return pixel_of(0, 0, fin + (~(ray + (from + k) * step) >> 16 & 1), 0);
      });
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
  const float bend = fx::wave(t * 5 * school_.pace + carp.a * 3 - 215) * 0.45f / tail;
  for (float far = 0; far < tail; far += kApart) {
    const float swing = bend * far * far;
    row(end.x + tx * far + end.side_x * swing, end.y + ty * far + end.side_y * swing, end.side_x, end.side_y,
        length * 0.026f + far * 0.42f, (far - split) * 0.95f, 1.1f, TAIL);
  }
}

// ======================= a carp =======================

// On the bed, and on the carps that are deeper. By whole pixels from the carp: it moves with it, and with the sun.
void Shoal::draw_shade_(Pen &pen, const Shade &shade) const {
  const int dark = pen::round(shade.depth * 0.34f * 256);
  if (dark <= 0)
    return;
  const int away_x = pen::round(shade.x * school_.size) - kAroundX, away_y = pen::round(shade.y * school_.size) - kAroundY;
  const Rgb color = under_water(kUnderShade, *season_);
  for (int i = 0; i < pixel_count_; i++) {
    const uint32_t pixel = pixels_[i];
    if (uint8_t *q = pen.at(int(pixel & 255) + away_x, int(pixel >> 8 & 255) + away_y))
      Pen::blend(q, color, dark);
  }
}

void Shoal::draw_carp_(Pen &pen, const Carp &carp, const Waves &waves) const {
  const Coat &coat = *carp.coat;
  // What is left of a colour under water, and the water over it
  const Rgb black = under_water(Rgb(), *season_);
  const auto sunk = [&](Rgb c) {
    const Rgb under = under_water(c, *season_);
    return Rgb(uint8_t(under.r - black.r), uint8_t(under.g - black.g), uint8_t(under.b - black.b));
  };
  const Rgb inks[kInks] = {sunk(coat.base), sunk(coat.patches[0].color), sunk(coat.patches[1].color),
                           sunk(coat.crown)};
  const Rgb fin = pen::mixed(coat.base, Rgb(255, 255, 255), 0.25f);
  const Rgb rays[2] = {under_water(fin, *season_), under_water(pen::scaled(fin, 0.81f), *season_)};
  constexpr int kCovers[3] = {part(0.8f), part(0.82f), part(0.92f)};  // of the front fins, the rear ones, the tail
  for (int i = 0; i < pixel_count_; i++) {
    const uint32_t pixel = pixels_[i], ink = pixel >> 16 & 255;
    const int x = int(pixel & 255) - kAroundX, y = int(pixel >> 8 & 255) - kAroundY;
    uint8_t *q = pen.at(x, y);
    if (!q)
      continue;
    const uint8_t *over = waves.light(x, y);
    if (ink < uint32_t(kInks)) {
      const Rgb c = inks[ink];
      const int k = int(pixel >> 24);
      q[0] = uint8_t(std::min(255, (c.r * k >> 7) + black.r + over[0]));
      q[1] = uint8_t(std::min(255, (c.g * k >> 7) + black.g + over[1]));
      q[2] = uint8_t(std::min(255, (c.b * k >> 7) + black.b + over[2]));
    } else {
      const Rgb c = rays[ink & 1];
      const int cover = kCovers[(ink - uint32_t(kInks)) >> 1];
      q[0] = uint8_t(std::min(255, q[0] + ((c.r + over[0] - q[0]) * cover >> 8)));
      q[1] = uint8_t(std::min(255, q[1] + ((c.g + over[1] - q[1]) * cover >> 8)));
      q[2] = uint8_t(std::min(255, q[2] + ((c.b + over[2] - q[2]) * cover >> 8)));
    }
  }
  // The eyes
  const Bone &a = bones_[1], &b = bones_[2];
  const float half = 0.69f * kFat * carp.length, corner = school_.size * 0.3f;
  const Rgb eye = under_water(kEye, *season_);
  for (const float side : {1.0f, -1.0f})
    pen.put(pen::round((a.x + b.x) / 2 + a.side_x * half * side - corner),
            pen::round((a.y + b.y) / 2 + a.side_y * half * side - corner), eye);
}

void Shoal::draw(Pen &pen, float t, const Shade &shade, const Waves &waves) {
  for (int i = 0; i < school_.count; i++) {
    const Carp &carp = carps_[i];
    take_bones_(carp, t);
    take_ribs_(carp);
    take_body_(carp);
    take_fins_(carp, t);
    draw_shade_(pen, shade);
    draw_carp_(pen, carp, waves);
  }
}

}  // namespace koi
}  // namespace megazillo
