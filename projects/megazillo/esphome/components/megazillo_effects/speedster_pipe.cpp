#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "speedster_pipe.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

#include "cycles.h"
#include "pen.h"
#include "speedster.h"
#include "speedster_art.h"

namespace megazillo {
namespace speedster {

using namespace zilloscope;

namespace {

// The eye: pixels for a length of 1 at a distance of 1, the middle of the display's horizon, its height over the axis
// of the pipe. The pipe is a part of an ellipse, kWide times as wide as it is deep.
constexpr float kFocal = 46, kEyeX = 96, kEyeY = 15, kEye = 0.42f, kWide = 2.7f;
constexpr float kFarZ = 25;
constexpr int kFine = 24, kCoarse = 32;  // rows
constexpr float kRowStep = 0.75f, kRowLong = 3.75f, kGroupLong = 8.6f;  // along the pipe: rings, rows, groups
constexpr float kDegree = 256.0f / 360;                                // in steps of the sine table
constexpr Rgb kWhite(255, 255, 255), kDark(0, 0, 20);

}  // namespace

// ======================= the way through the pipe =======================

Pipe::Pipe() {
  // Fog: ((z - 5) / 20)^1.3, by sixteenths; no power on the display
  constexpr float kPower[17] = {0, 0.02720f, 0.06699f, 0.11348f, 0.16494f, 0.22045f, 0.27941f, 0.34141f, 0.40613f,
                                0.47332f, 0.54281f, 0.61440f, 0.68799f, 0.76343f, 0.84064f, 0.91952f, 1};
  for (int i = 0; i < kNear; i++) {
    const float z = std::min(kFarZ, 1024 / (float(i) + 0.5f));
    distance_[i] = uint16_t(z * 1024);
    const float deep = std::clamp((z - 5) / 20, 0.0f, 1.0f) * 16;
    const int j = std::min(15, int(deep));
    mist_[i] = uint8_t((kPower[j] + (kPower[j + 1] - kPower[j]) * (deep - float(j))) * 0.9f * 256);
  }
}

void Pipe::begin(uint32_t seed, uint32_t number) {
  seed_ = seed;
  number_ = number;
  begun_ = true;
  Rng rng = rng_of(seed, number, 9);
  float z = 9;
  int angle = 0;
  for (int i = 0; i < kGroups; i++, z += kGroupLong) {
    const int side = angle > 24 ? -1 : angle < -24 ? 1 : rng.below(2) ? 1 : -1;
    const int from = std::clamp(angle + side * (26 + fx::below(rng, 40)), -52, 52);
    const int turn = from > 30 ? -1 : from < -30 ? 1 : fx::below(rng, 3) - 1;  // the row goes along the pipe or across
    for (int k = 0; k < kRow; k++)
      groups_[i].rings[k] = {z + float(k) * kRowStep, float(from + turn * k * 4)};
    const int away = from > 0 ? -1 : 1;  // the bombs, on the other side
    groups_[i].bombs[0] = {z + 1.6f, float(from + away * 46)};
    groups_[i].bombs[1] = {z + 3, float(from + away * 64)};
    from_[i] = float(from);
    angle = from + turn * (kRow - 1) * 4;
    to_[i] = float(angle);
  }
  wind_x_ = fx::below(rng, 256);
  wind_y_ = fx::below(rng, 256);
}

float Pipe::hare(float z) const {
  float left_z = 0, left = 0;
  for (int i = 0; i < kGroups; i++) {
    const float start = groups_[i].rings[0].z;
    if (z < start)
      return left + (from_[i] - left) * fx::smoothstep((z - left_z) / (start - left_z));
    if (z < start + kRowLong)
      return from_[i] + (to_[i] - from_[i]) * (z - start) / kRowLong;
    left_z = start + kRowLong;
    left = to_[i];
  }
  return left * (1 - fx::smoothstep(std::min(1.0f, (z - left_z) / 6)));
}

float Pipe::sway_x_(float z) const {
  return 1.6f * fx::wave(z * 4.1f + float(wind_x_)) + 0.9f * fx::wave(z * 7.3f + float(wind_y_));
}
float Pipe::sway_y_(float z) const { return 0.5f * fx::wave(z * 5.2f + float(wind_y_)); }

// Where a point of the wall, `up` over it, is on the display, z from the eye.
Pipe::Spot Pipe::spot_(float z, float angle, float up) const {
  const float bend_x = sway_x_(z_ + z) - sway_x_(z_) - z * slope_x_;
  const float bend_y = sway_y_(z_ + z) - sway_y_(z_) - z * slope_y_;
  const float turn = angle * kDegree, size = kFocal / z;
  return {kEyeX + (fx::wave(turn) * (1 - up) * kWide + bend_x) * size,
          kEyeY + (fx::wave(turn + 64) * (1 - up) + kEye + bend_y) * size, size};
}

// ======================= the walls =======================
//
// The rows are worked out every 2 pixels above kFine, where the pipe is far and bends, every 4 below, and from kCoarse
// on one row in two: compared with every pixel worked out, some 30 of the 12288 change.

void Pipe::paint_(int zone) {
  const Zone &z = kZones[zone];
  zone_ = zone;
  end_ = z.sky[1];
  for (int y = 0; y < kHeight; y++)
    sky_[y] = pen::mixed(z.sky[0], z.sky[1], std::min(1.0f, float(y) / 34));
  for (int depth = 0; depth <= 16; depth++)
    hills_[depth] = pen::mixed(z.far[1], z.far[0], float(depth) / 16);
  for (int i = 0; i < kAround; i++) {
    const float angle = (float(i) + 0.5f) * 180 / kAround - 90, side = std::fabs(angle);
    const int column = int(angle + 180) / 20;
    const bool rim = side > 82, line = std::fabs(side - 30) < 1.4f;
    const float shade = 0.72f + 0.4f * (1 - side / 90);
    Rgb tones[3] = {pen::scaled(z.soil[0], shade), pen::scaled(z.soil[1], shade), z.top[1]};
    if (line)
      for (Rgb &tone : tones)
        tone = pen::mixed(tone, z.top[0], 0.6f);
    for (int kind = 0; kind < kKinds; kind++)
      wall_[kind][i] = rim             ? (kind & kStripe ? z.ink : z.top[1])
                       : kind & kHoop ? tones[2]
                                      : tones[((kind & kSquare) + column) & 1 ? 0 : 1];
  }
}

// What the eye sees from there: the bends ahead, what each distance gives to the walls.
void Pipe::look_(int at) {
  at_ = at;
  z_ = float(at) * kPace;
  const float x = sway_x_(z_), y = sway_y_(z_);
  slope_x_ = (sway_x_(z_ + 0.5f) - x) * 2;
  slope_y_ = (sway_y_(z_ + 0.5f) - y) * 2;
  for (int i = 0; i < kBends; i++) {
    const float z = std::min(kFarZ, 128 / std::max(0.5f, float(i)));
    bend_x_[i] = (sway_x_(z_ + z) - x - z * slope_x_) / (z * kWide);
    bend_y_[i] = (sway_y_(z_ + z) - y - z * slope_y_) / z;
  }
  const int here = int(z_ * 1024);
  for (int i = kFarthest; i < kNear; i++) {
    const int z = here + distance_[i], half = z * 12 / 5 >> 10;  // halves of a square
    const int hoop = (z & 4095) - 2048;                          // one every 4
    kind_[i] = uint8_t((half >> 1 & 1) * kSquare + (half & 1) * kStripe + (hoop > -123 && hoop < 123) * kHoop);
  }
}

// The nearness and the place around the pipe of the pixels of a row, every `cell` of them. What a pixel shows depends
// on the bend, and the bend on how far it shows: a first round at a distance of 4, then one more, two far away.
void Pipe::solve_(int y, int cell, Row &row) const {
  constexpr float kShort = 1 - kEye * kEye, kAcross = 1 / (kFocal * kWide);
  constexpr int kFirst = 32;  // the bend at a distance of 4
  const float down = (float(y) - kEyeY) / kFocal, first_b = down - bend_y_[kFirst];
  const int rounds = y < kFine ? 2 : 1;
  // How near the wall is where the eye looks along (a, b), a of the width of the pipe
  const auto meet = [](float a, float b) {
    return std::max(1 / kFarZ * 0.9f, (std::sqrt(b * b + kShort * a * a) - b * kEye) * (1 / kShort));
  };
  for (int i = 0, x = 0; x <= kWidth; i++, x += cell) {
    const float across = (float(x) - kEyeX) * kAcross;
    float a = across - bend_x_[kFirst], b = first_b, near = meet(a, b);
    for (int round = 0; round < rounds; round++) {
      const float place = std::min(near * 128, float(kBends - 2) + 0.99f);
      const int j = int(place);
      const float part = place - float(j);
      a = across - (bend_x_[j] + (bend_x_[j + 1] - bend_x_[j]) * part);
      b = down - (bend_y_[j] + (bend_y_[j + 1] - bend_y_[j]) * part);
      near = meet(a, b);
    }
    // (a, b - kEye near) is the point of the wall, seen along the pipe, at the scale `near`: the tangent of half its
    // angle, then the angle, in halves of the pipe
    const float over = near + b - kEye * near;  // almost nothing right above the far end, far from the walls
    const float t = over > 0.001f ? a / over : 9.0f, side = std::fabs(t);
    const float angle =
        side < 1 ? side * (1 + (1 - side) * (0.3116f + 0.0844f * side)) : std::min(1 + (side - 1) * 0.64f, 3.0f);
    row.nearness[i] = int(std::min(near, 1.24f) * (1024 * 256));
    row.around[i] = int((t < 0 ? 1 - angle : 1 + angle) * (kAround / 2 * 256));
  }
}

void Pipe::draw_row_(Pen &pen, int y, int cell, const Row &row) const {
  const int shift = cell == 4 ? 2 : cell == 2 ? 1 : 0, points = kWidth >> shift;
  constexpr int kEnd = kAround * 256, kFar = kFarthest * 256;
  uint8_t *q = pen.row(y);
  for (int i = 0; i < points; i++) {
    int nearness = row.nearness[i], around = row.around[i];
    const int next = row.nearness[i + 1], then = row.around[i + 1];
    const bool in = around >= 0 && around < kEnd, then_in = then >= 0 && then < kEnd;
    if (!(in || then_in) || (nearness < kFar && next < kFar)) {  // over the rims, or too far
      q += cell * 3;
      continue;
    }
    const int more = (next - nearness) >> shift, further = (then - around) >> shift;
    for (int x = 0; x < cell; x++, q += 3, nearness += more, around += further) {
      if (around < 0 || around >= kEnd || nearness < kFar)
        continue;
      const int j = nearness >> 8;
      Pen::write(q, wall_[kind_[j]][around >> 8]);
      if (const int mist = mist_[j])
        Pen::blend(q, end_, mist);
    }
  }
}

void Pipe::walls_(Pen &pen) {
  float top = kHeight;  // of the pipe: the highest of its rims, on the display
  for (int i = kFarthest * (kBends - 1) / kNear; i < kBends; i++)
    top = std::min(top, kEyeY + kFocal * (kEye * float(i) / 128 + bend_y_[i]));
  int y = std::max(0, pen::floor(top));
  for (; y < kFine; y++) {
    solve_(y, 2, rows_[0]);
    draw_row_(pen, y, 2, rows_[0]);
  }
  for (; y < kCoarse; y++) {
    solve_(y, 4, rows_[0]);
    draw_row_(pen, y, 4, rows_[0]);
  }
  solve_(y, 4, rows_[0]);
  for (int now = 0; y < kHeight; y += 2, now = 1 - now) {
    Row &row = rows_[now], &next = rows_[1 - now];
    draw_row_(pen, y, 4, row);
    solve_(y + 2, 4, next);
    for (int i = 0; i <= kWidth / 4; i++) {
      row.nearness[i] = (row.nearness[i] + next.nearness[i]) >> 1;
      row.around[i] = (row.around[i] + next.around[i]) >> 1;
    }
    draw_row_(pen, y + 1, 4, row);
  }
}

// ======================= the picture =======================

void Pipe::back_(Pen &pen) const {
  constexpr int kLow = 40;  // the pipe hides everything from there on
  for (int y = 0; y < kLow; y++)
    pen.span(0, kWidth - 1, y, sky_[y]);
  float heights[kWidth];
  hills_of(zone_, 0, 400 + pen::round(slope_x_ * 60), heights);
  for (int x = 0; x < kWidth; x++) {
    const int top = pen::round(20 - heights[x] * 0.6f - slope_y_ * 10);
    int y = std::max(0, top);
    uint8_t *q = pen.row(y) + x * 3;
    for (; y < kLow; y++, q += kWidth * 3)
      Pen::write(q, hills_[std::min(16, y - top)]);
  }
}

// The rings and the bombs, the farthest first, and the hare among them.
void Pipe::things_(Pen &pen) const {
  struct Seen {
    float z;  // from the eye
    const Thing *thing;
    bool bomb;
  };
  Seen seen[4 * (kRow + kBombs)];
  int count = 0;
  const auto look = [&](const Thing &thing, bool bomb) {
    const float z = thing.z - z_;
    if (z <= 1 || z >= 18 || count == int(sizeof(seen) / sizeof(seen[0])))
      return;
    int i = count++;
    for (; i > 0 && seen[i - 1].z < z; i--)
      seen[i] = seen[i - 1];
    seen[i] = {z, &thing, bomb};
  };
  for (const Group &group : groups_) {
    if (group.rings[0].z > z_ + 18 || group.rings[0].z < z_ - kRowLong)
      continue;
    for (const Thing &ring : group.rings)
      look(ring, false);
    for (const Thing &bomb : group.bombs)
      look(bomb, true);
  }
  bool shown = false;
  for (int i = 0; i < count; i++) {
    const float z = seen[i].z, place = seen[i].thing->z;
    if (z < kAhead && !shown) {
      hare_(pen);
      shown = true;
    }
    const Spot spot = spot_(z, seen[i].thing->angle, 0.16f);
    if (!seen[i].bomb && z > kAhead) {
      draw_ring(pen, spot.x, spot.y, std::max(1, pen::round(spot.size * 0.17f)), at_ + pen::round(place * 9));
    } else if (!seen[i].bomb) {  // taken
      const float since = (kAhead - z) / kPace, light = 1 - since / 5;
      for (int spark = 0; spark < 6 && light > 0; spark++)
        pen.add(pen::floor(spot.x + fx::wave(float(spark * 43 + 64)) * since * 1.6f),
                pen::floor(spot.y - 6 + fx::wave(float(spark * 43)) * since * 1.4f), kGold[0], int(light * 256));
    } else {
      const float r = std::max(1.0f, spot.size * 0.17f);
      Pen::rows_of_disc(spot.x, spot.y, r, [&](int y, int left, int right) {
        for (int x = left; x <= right; x++) {
          const float shade = (float(x) - spot.x + float(y) - spot.y) / r * 0.5f + 0.5f;
          pen.put(x, y, pen::mixed(Rgb(90, 90, 120), Rgb(24, 22, 40), std::clamp(shade, 0.0f, 1.0f)));
        }
      });
      if (r <= 2)
        continue;
      for (int spike = 0; spike < 8; spike++)
        pen.put(pen::floor(spot.x + fx::icos(spike * 32) * (r + 1.2f)),
                pen::floor(spot.y + fx::isin(spike * 32) * (r + 1.2f)), Rgb(200, 206, 230));
      pen.disc(spot.x, spot.y, r * 0.4f, at_ & 4 ? Rgb(255, 70, 50) : Rgb(150, 20, 30));
    }
  }
  if (!shown)
    hare_(pen);
}

void Pipe::hare_(Pen &pen) const {
  const float angle = hare(z_ + kAhead), ahead = hare(z_ + kAhead + 0.15f) - angle;  // where it goes
  const Spot foot = spot_(kAhead, angle, 0);
  const int x = pen::round(foot.x), y = pen::round(foot.y);
  for (int i = -9; i <= 9; i++)  // its shadow
    if (uint8_t *q = pen.at(x + i, y))
      Pen::blend(q, Rgb(), 90);
  const float turn = angle * kDegree * -0.62f + std::clamp(ahead * 2, -14.0f, 14.0f);
  const float s = fx::wave(turn), c = fx::wave(turn + 64);
  for (int i = 0; i < 12; i++) {  // its scarf
    const float along = float(i);
    const float u = -1 + fx::wave(float(at_ * 24 + i * 20)) * along * 0.3f - ahead * along * 0.12f;
    const float v = -15 + along * 0.75f;
    for (int j = -1; j <= 1; j++)
      pen.put(pen::round(foot.x + (u + float(j)) * c - v * s), pen::round(foot.y + (u + float(j)) * s + v * c),
              j ? kScarfShade : kScarf);
  }
  draw_turned(pen, kBackRun[at_ >> 1 & 3], foot.x, foot.y, kBackFootX, kBackFootY, turn, drawing_inks());
}

void Pipe::words_(Pen &pen, bool hud) const {
  constexpr int kAll = kGroups * kRow;
  int taken = 0;
  for (const Group &group : groups_)
    for (const Thing &ring : group.rings)
      taken += ring.z <= z_ + kAhead;
  if (hud) {
    char text[12];
    pen.veil(76, 1, 40, 9, kDark, 128);
    draw_ring(pen, 81, 5, 3, at_);
    std::snprintf(text, sizeof(text), "%d/%d", taken, kAll);
    write_label(pen, text, 87, 3, kWhite);
  }
  if (const char *say = taken == kAll ? "PERFECT!" : at_ < 50 ? "GET THE RINGS" : nullptr) {
    pen.veil(0, 16, kWidth, 15, kDark, 128);
    pen.text(say, (kWidth - Pen::text_width(say, 2)) / 2, 19, kZones[zone_].ink, 2);
  }
  // From one run to the next, through white
  constexpr int kIn = 12, kOut = 14;
  const int white = std::max((kIn - at_) * 256 / kIn, (at_ - Run::kSlot + kOut) * 256 / kOut);
  if (white > 0)
    pen.veil(0, 0, kWidth, kHeight, kWhite, white);
}

void Pipe::draw(Pen &pen, uint32_t seed, uint32_t number, int zone, int at, bool hud) {
  if (!begun_ || seed != seed_ || number != number_)
    begin(seed, number);
  if (zone != zone_)
    paint_(zone);
  look_(at);
  back_(pen);
  walls_(pen);
  things_(pen);
  words_(pen, hud);
}

}  // namespace speedster
}  // namespace megazillo
