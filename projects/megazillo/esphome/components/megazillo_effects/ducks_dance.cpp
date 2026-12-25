#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "ducks_scenes.h"

#include <cmath>
#include <cstdio>

namespace megazillo {
namespace ducks {

using namespace zilloscope;
using fx::wave;

namespace {

constexpr int kFloor = 47;   // the first row of the floor
constexpr int kMiddle = 96;  // the column of the ball
constexpr uint32_t kStep = 33;  // ms, a display step

enum Move { BOUNCE, FLAP, TWIST, RIPPLE, POINT, SPIN, MARCH };

// What a dancer does at a moment of a move.
struct Figure {
  int squash{0}, tilt{0}, left{24}, right{24}, look{0}, beak{0}, leg{0};
  float up{0};
  int turn{0};  // quarters of a turn on itself
};

// k: the beat; f: how far into it, 0 to 1; step: the display steps since the start.
Figure figure_of(int move, uint32_t step, int dancer) {
  const uint32_t k = step / Dance::kBeat;
  const float f = float(step % Dance::kBeat) / Dance::kBeat;
  const bool odd = k & 1;
  Figure a;
  switch (move) {
    case BOUNCE:
      a.squash = f < 0.35f ? 2 : f < 0.6f ? 0 : -1;
      a.up = f < 0.35f ? 0 : 3 * wave((f - 0.35f) / 0.65f * 128);
      a.tilt = odd ? 6 : -6;
      break;
    case FLAP: {
      static constexpr int kLook[4] = {-1, 0, 1, 0};
      a.left = a.right = f < 0.5f ? 40 : 88;
      a.squash = a.beak = f < 0.5f ? 1 : 0;
      a.look = kLook[k & 3];
      break;
    }
    case TWIST:
      a.tilt = whole(fx::isin(int(step & 31) * 8) * 2) * 6;  // two beats there and back
      a.left = 40 + a.tilt * 2;
      a.right = 40 - a.tilt * 2;
      a.squash = 1;
      a.leg = a.tilt > 5 ? 1 : a.tilt < -5 ? -1 : 0;
      break;
    case RIPPLE: {
      const float wave_ = fx::isin(int(step & 63) * 4 - dancer * 32), up = std::max(0.0f, wave_);
      a.up = up * 11;
      a.left = a.right = 24 + whole(up * 6) * 16;
      a.beak = up > 0.7f ? 2 : 0;
      a.squash = wave_ < -0.6f ? 2 : up > 0.4f ? -1 : 0;
      break;
    }
    case POINT: {
      const bool right = (k >> 1) & 1;
      a.left = right ? 20 : 112;
      a.right = right ? 112 : 20;
      a.tilt = right ? 6 : -6;
      a.look = right ? 1 : -1;
      a.leg = right ? -1 : 1;
      a.squash = f < 0.3f ? 1 : 0;
      break;
    }
    case SPIN:
      a.turn = int((step / 4 + uint32_t(dancer)) & 3);
      a.left = a.right = 64;
      a.up = 2;
      break;
    default: {  // MARCH
      const bool side = (k + uint32_t(dancer)) & 1;
      a.leg = side ? 1 : -1;
      a.up = f < 0.5f ? 2 : 0;
      a.left = side ? 60 : 16;
      a.right = side ? 16 : 60;
      a.tilt = side ? 4 : -4;
      break;
    }
  }
  return a;
}

Rgb hue_of(float hue, float saturation, float value) {
  const fx::Colorf c = fx::hsvf(hue, saturation, value);
  return Rgb(fx::channel(c.r), fx::channel(c.g), fx::channel(c.b));
}

}  // namespace

void Dance::start(uint32_t seed) {
  seed_ = seed;
  flock_.start(std::min(options_.ducks, kMostDancers), 116);
}

// The wall, the rays, the ball and the floor. hit: 1 on the beat, down to 0 before the next one.
void Dance::hall_(Pen &pen, uint64_t now, int beats, float hit, float hue) const {
  for (int y = 0; y < kFloor; y++)
    pen.span(0, kWidth - 1, y, pen::mixed(Rgb(14, 6, 40), Rgb(58, 14, 92), float(y) / kFloor));
  const float swing = angle(now, 18000);
  for (int j = 0; j < 7; j++) {
    const float slant = wave(swing + float(j * 37)) * 2.55f;
    const Rgb c = hue_of(hue + float(j) / 7, 0.8f, 1);
    const int light = part256(((beats + j) % 3 != 0 ? 0.36f : 0.12f) * (0.55f + 0.45f * hit));
    const Rgb lit(uint8_t(c.r * light >> 8), uint8_t(c.g * light >> 8), uint8_t(c.b * light >> 8));
    for (int y = 6; y < kFloor; y++) {
      const float x = kMiddle + slant * float(y - 4), half = 1 + float(y - 4) * 0.16f;
      const int from = std::max(0, whole(x - half)), to = std::min(kWidth, pen::ceil(x + half));
      uint8_t *q = pen.row(y) + from * 3;
      for (int i = from; i < to; i++, q += 3)
        Pen::light(q, lit, 256);
    }
  }
  const float drift = angle(now, 14000);
  for (int i = 0; i < 40; i++) {  // the specks of the ball on the wall
    const uint32_t index = uint32_t(i);
    const float a = float(hash_xy(index, 71) % 256) + drift, away = float(26 + hash_xy(index, 72) % 90);
    const int x = whole(kMiddle + wave(a) * away), y = whole(20 + wave(a + 64) * away * 0.32f);
    if (y > 0 && y < kFloor)
      pen.veil(x, y, 2, 1, hue_of(float(i) * 0.13f + hue, 0.35f, 1), 154);
  }
  // The floor: at the row y the tiles are y - 37 pixels wide.
  Rgb tiles[2][7];
  for (int i = 0; i < 7; i++) {
    tiles[0][i] = hue_of(hue + float(i) / 7, 0.85f, 0.16f);
    tiles[1][i] = hue_of(hue + float(i) / 7, 0.85f, 0.45f + 0.45f * hit);
  }
  for (int y = kFloor; y < kHeight; y++) {
    const int wide = y - kFloor + 10, row = int(34.0f / float(wide) * 1.7f + 0.3f);
    int column = 100 - (kMiddle + wide - 1) / wide;  // of the tile whose left is at or before the display's
    for (int x = kMiddle + (column - 100) * wide; x < kWidth; x += wide, column++)
      pen.span(x, x + wide - 1, y, tiles[(column + row + beats) % 2 == 0][(column * 3 + row * 5) % 7]);
  }
  pen.span(0, kWidth - 1, kFloor, Rgb(255, 220, 255));

  pen.rect(kMiddle, 0, 1, 3, Rgb(150, 150, 170));
  const uint32_t turned = uint32_t(now * 3 / 1000);
  const float part = float(now * 3 % 1000) / 1000;
  for (int y = 2; y <= 14; y++) {
    const float dy = float(y - 8), bend = 3.4f / std::sqrt(std::max(1.0f, 43 - dy * dy));
    for (int dx = -6; dx <= 6; dx++) {
      const int square = dx * dx + (y - 8) * (y - 8);
      if (square > 42)
        continue;
      const uint32_t facet = turned + uint32_t(pen::floor(float(dx) * bend + part));
      const float light = float(hash_xy(facet, uint32_t(y >> 1)) & 7) / 7;
      pen.put(kMiddle + dx, y, square > 36 ? Rgb(90, 90, 130) : pen::mixed(Rgb(120, 130, 180), kWhite, light));
    }
  }
  if (hit > 0.6f) {
    pen.veil(kMiddle - 8, 6, 5, 1, kWhite, part256(hit));
    pen.veil(kMiddle - 6, 4, 1, 5, kWhite, part256(hit));
  }
  for (int x = 2; x < kWidth; x += 6)
    pen.rect(x, 1, 2, 2, (x / 6 + beats) % 3 == 0 ? Rgb(255, 240, 140) : Rgb(130, 60, 30));
}

int Dance::move_(uint32_t bar) const {
  return options_.gags && bar % 4 == 3 ? int(RIPPLE) : int((bar + hash32(seed_, 1) % kMoves) % kMoves);
}

void Dance::dancer_(Pen &pen, int index, int count, uint32_t step) {
  const float from_middle = float(index) - float(count - 1) / 2;
  const bool star = count > 1 && std::fabs(from_middle) < 0.6f;
  const float x = kMiddle + from_middle * std::min(44.0f, 186 / float(count)), y = star ? 61 : 57;
  const Figure a = figure_of(move_(step / kBeat / 8), step, index);
  Pose pose;
  pose.scale = count > 5 ? (star ? 100 : 84) : star ? 116 : 100;
  pose.plumage = int16_t(options_.plumage_of(seed_, index));
  pose.hat = int16_t(options_.costume == Options::kRandom && star ? int(SHADES)
                                                                  : options_.seeing(options_.hat_of(seed_, index)));
  pose.frame = int16_t(step >> 1 & 3);
  const float s = float(pose.scale) / 100;
  Pen::rows_of_disc(x, y - 0.5f, 12 * s, [&](int row, int left, int right) {  // its shadow
    uint8_t *q = pen.row(row) + left * 3;
    for (int i = left; i <= right; i++, q += 3)
      Pen::blend(q, Rgb(10, 4, 26), 154);
  }, int(y) - 2, std::min(int(y) + 3, kHeight));
  if (a.turn & 1) {  // seen from the side
    pose.wing = 2;
    pose.legs = 1;
    Stamp how;
    how.left = a.turn == 3;
    stamp(pen, flock_.pose(index, pose), x + (how.left ? 2 : -2), y - a.up - 5 * s, how);
    return;
  }
  pose.front = 1;
  pose.back = a.turn == 2;
  pose.tilt = int16_t(a.tilt);
  pose.squash = int16_t(a.squash);
  pose.left_wing = int16_t(a.left);
  pose.right_wing = int16_t(a.right);
  pose.look = int16_t(a.look);
  pose.beak = int16_t(a.beak);
  pose.leg = int16_t(a.leg);
  stamp(pen, flock_.pose(index, pose), x, y - a.up);
}

void Dance::draw(Pen &pen, uint64_t now) {
  constexpr uint32_t kBars = 21 * 100;  // the moves, the rounds and the hues all come back after as many bars
  const uint32_t step = uint32_t(now / kStep % (kBars * 8 * kBeat));
  const uint32_t beats = step / kBeat, bar = beats / 8;
  const float f = float(step % kBeat) / kBeat, hit = 1 - f;
  const float hue = float(bar * 17 % 100 + hash32(seed_, 2) % 100) / 100;
  const int count = std::min(options_.ducks, kMostDancers);
  hall_(pen, now, int(beats), hit, hue);
  // From the ends to the middle: the star is in front. On the beat they would all be baked in the same step: some are a
  // step or two behind the others, which nobody sees.
  for (int i = 0; i < count; i++)
    dancer_(pen, i & 1 ? count - 1 - i / 2 : i / 2, count, step - std::min(step, uint32_t(i % 3)));

  for (int i = 0; i < 5; i++) {  // notes of music
    const CycleAt cycle = cycle_at(now, 3400, uint32_t(i) * 680);
    Rng rng = rng_of(seed_, uint32_t(i), cycle.index, 8);
    const float a = float(cycle.at) / 3400;
    const int column = fx::below(rng, 172), x = whole(float(10 + column) + 4 * wave(a * 500)), y = whole(40 - a * 34);
    const Rgb c = hue_of(fx::rangef(rng, 0, 1), 0.5f, 1);
    pen.rect(x, y, 1, 5, c);
    pen.rect(x - 2, y + 4, 3, 2, c);
    pen.rect(x, y, 3, 1, c);
    pen.put(x + 2, y + 1, c);
  }
  if (options_.word != nullptr && beats % 8 == 7) {
    char text[8];
    std::snprintf(text, sizeof(text), "%s!", options_.word);
    shout(pen, text, kMiddle - shout_width(text) / 2, 16 - whole(3 * hit), hue_of(hue + f, 0.7f, 1));
  }
}

}  // namespace ducks
}  // namespace megazillo
