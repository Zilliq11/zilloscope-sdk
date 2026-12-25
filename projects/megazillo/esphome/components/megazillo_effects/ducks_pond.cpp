#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "ducks_scenes.h"

#include <cmath>
#include <cstdio>

namespace megazillo {
namespace ducks {

using namespace zilloscope;
using fx::wave;

namespace {

constexpr int kSpeed = 13;     // pixels a second
constexpr int kLine = 47;      // the row of the water around the ducks
constexpr int kShore = 28;     // the first row of the water
constexpr int kSmall = 64, kLarge = 112;  // the scales of a duckling and of its mother
constexpr Rgb kWater[4][3] = {{{112, 214, 236}, {255, 156, 100}, {40, 60, 128}},
                              {{58, 182, 226}, {214, 84, 124}, {26, 44, 104}},
                              {{26, 146, 208}, {146, 54, 134}, {18, 30, 82}},
                              {{16, 110, 180}, {92, 38, 116}, {12, 22, 62}}};
constexpr Rgb kShine[3] = {{220, 250, 255}, {255, 214, 150}, {110, 134, 214}};
enum Gag { CALL, CASCADE, ASLEEP, DRAGONFLY, FISHING };

}  // namespace

struct Pond::Moment {
  uint64_t now;
  Hour hour;
  Rgb water[4], shine;
  int gag;       // -1: none
  float t;       // seconds into the slot
  int ducklings;
  float gap, mother_x;
  float fly_x, fly_y;

  float bob(int index) const { return wave(angle(now, 150000) + float(index * 47)); }
  // How much of its word a duckling is saying, 0 to 1; the mother: -1.
  float call(int index) const {
    if (gag != CALL)
      return 0;
    const float together = pop(t, 6.6f, 8), n = float(ducklings);
    const float alone = index < 0 ? pop(t, 1, 2) : pop(t, 2.4f + float(index) * 4 / n, 2.3f + float(index + 1) * 4 / n);
    return std::max(together, alone);
  }
};

void Pond::start(uint32_t seed) {
  seed_ = seed;
  flock_.start(options_.ducks + 1, kLarge, 4 * Clouds::cells(40));
  clouds_ = Clouds();
  clouds_.scatter(flock_, seed, 4, 20, 40);
}

// The banks, the reeds and the water, up to the light of the sun on it.
void Pond::water_(Pen &pen, const Moment &m) {
  static constexpr Rgb kFar[3] = {{96, 196, 130}, {170, 66, 110}, {24, 44, 88}};
  static constexpr Rgb kNear[3] = {{52, 160, 74}, {112, 40, 92}, {16, 34, 62}};
  static constexpr Rgb kReed[3] = {{28, 116, 60}, {76, 26, 74}, {10, 24, 46}};
  static constexpr Rgb kHead[3] = {{140, 76, 34}, {90, 30, 50}, {40, 28, 50}};
  const Rgb far = m.hour.of(kFar), near = m.hour.of(kNear), reed = m.hour.of(kReed), head = m.hour.of(kHead);
  // Two banks, that go by at 0.15 and 0.35 of the ducks' speed.
  const float far1 = angle(m.now, 2925), far2 = angle(m.now, 7215) + 40;
  const float near1 = angle(m.now, 11830), near2 = angle(m.now, 29575);
  for (int x = 0; x < kWidth; x++) {
    const float at = float(x);
    const int back = whole(19 - 4 * wave(at * 1.5f + far1) - 2 * wave(at * 3.7f + far2));
    const int front = whole(23 - 1.6f * wave(at * 2.6f + near1) - 1.6f * std::fabs(wave(at * 6.5f + near2)));
    uint8_t *q = pen.row(back) + x * 3;
    for (int y = back; y < kShore; y++, q += kWidth * 3)
      Pen::write(q, y < front ? far : near);
  }
  const float gone = travel(m.now, 6500, 260), sway_at = angle(m.now, 30000);
  for (int i = 0; i < 26; i++) {
    const int x = whole(fx::wrapf(float(hash_xy(uint32_t(i), 21) % 260) - gone, 260) - 30);
    const int high = 6 + int(hash_xy(uint32_t(i), 22) % 7);
    const int sway = whole(wave(sway_at + float(i * 30)));
    for_line(x, kShore, x + sway, kShore - high, [&](int px, int py) { pen.put(px, py, reed); });
    if (i % 3 == 0)
      pen.rect(x + sway - 1, kShore - 2 - high, 3, 4, head);
  }

  // Four bands of water; the edges between them ripple by a pixel or two, only the rows around them look at each column.
  static constexpr int kFrom[5] = {kShore, 34, 43, 54, kHeight};
  int8_t edges[4][kWidth];
  for (int i = 1; i < 4; i++) {
    const float turns = float(9 - i), shift = angle(m.now, uint32_t(kSpeed * (500 + 250 * i) * (9 - i))) + float(i * 70);
    for (int x = 0; x < kWidth; x++)
      edges[i][x] = int8_t(kFrom[i] + whole(1.3f * wave(float(x) * turns + shift)));
  }
  for (int i = 0; i < 4; i++) {
    const int from = i ? kFrom[i] - 1 : kShore, plain = i ? kFrom[i] + 1 : kShore, end = i < 3 ? kFrom[i + 1] + 1 : kHeight;
    for (int y = from; y < plain; y++) {
      uint8_t *q = pen.row(y);
      for (int x = 0; x < kWidth; x++, q += 3)
        if (y >= edges[i][x])
          Pen::write(q, m.water[i]);
    }
    pen.rect(0, plain, kWidth, end - plain, m.water[i]);
  }
  const float glint = angle(m.now, 50000);
  for (int i = 0; i < 24; i++) {
    const uint32_t index = uint32_t(i);
    if (wave(glint + float(i * 60)) <= -0.4f)
      continue;
    const int deep = 8 + int(hash_xy(index, 31) % 33);
    const float at = float(hash_xy(index, 33) % 220) - travel(m.now, uint32_t(500 * deep), 220);
    const int wide = whole(float((2 + hash_xy(index, 32) % 5) * uint32_t(deep)) / 26) + 1;
    pen.rect(whole(fx::wrapf(at, 220) - 14), 22 + deep, wide, 1, m.shine);
  }
  const float column = angle(m.now, 120000);  // the light under the sun
  for (int y = kShore + 1; y < 44; y += 2) {
    const int half = 5 + whole(3 * wave(float(y * 30) + column));
    pen.veil(34 - half, y, 2 * half, 1, m.shine, 192);
  }
}

// A duck in the water at the column x, `dive` seconds after it began to dive (negative: it does not).
void Pond::swim_(Pen &pen, const Moment &m, int index, float x, const Pose &pose, float dive) {
  const float y = float(kLine + 2) + m.bob(index) * 1.1f, scale = float(pose.scale) / 100;
  float under = 0;
  Pose seen = pose;
  if (dive > 0 && dive < 2.6f) {
    if (dive < 0.35f) {
      seen.tilt = int16_t(whole(dive / 0.35f * 6) * 8);
      seen.hat = BARE;
      under = dive * 12;
    } else if (dive < 2.2f) {
      seen = Pose();
      seen.scale = pose.scale;
      seen.plumage = pose.plumage;
      seen.dives = 1;
      seen.frame = int16_t(beat(m.now, 9, 2));
    } else {
      under = (2.6f - dive) * -14;
    }
  }
  const toon::Picture &picture = flock_.pose(index + 1, seen);
  reflect(pen, picture, x, y, m.now);
  const float wake = 9 * scale;
  for (int j = 1; j < 4; j++) {
    const int light = part256(0.5f - float(j) * 0.12f);
    pen.veil(whole(x - wake - float(j * 3) * scale), kLine + 1 + j, whole(wake * 1.5f), 1, m.shine, light);
  }
  Stamp how;
  int16_t line[kWidth];
  how.water = line_;
  if (pose.scale > 100) {  // the mother is nearer
    for (int i = 0; i < kWidth; i++)
      line[i] = int16_t(line_[i] + 1);
    how.water = line;
  }
  stamp(pen, picture, x, y + under, how);
  const auto row = [&](float column) { return int(line_[std::clamp(whole(column), 0, kWidth - 1)]); };
  pen.rect(whole(x + 9 * scale), row(x + 9 * scale), whole(5 * scale), 1, kWhite);
  pen.rect(whole(x - 11 * scale), row(x - 11 * scale), whole(4 * scale), 1, m.shine);
  if (dive > 0) {
    splash(pen, x + 3, kLine, dive - 0.2f, scale);
    splash(pen, x + 2, kLine, dive - 2.2f, scale);
  }
}

void Pond::duckling_(Pen &pen, const Moment &m, int i) {
  const bool last = i == m.ducklings - 1, late = last && m.gag == ASLEEP;
  float behind = 0;  // the one who fell asleep
  if (late)
    behind = m.t < 5.2f ? 26 * fx::ease(m.t / 3.5f) : 26 * (1 - fx::ease((m.t - 5.2f) / 1.1f));
  const float x = m.mother_x - 24 - float(i) * m.gap - behind;
  const float dive = m.gag == CASCADE ? m.t - 1.4f - float(i) * 0.4f : -1;
  const float jump = m.gag == DRAGONFLY ? std::max(0.0f, 1 - std::fabs(m.fly_x - x - 4) / 13) : 0;
  const bool asleep = late && m.t > 0.6f && m.t < 4.4f, hurries = late && m.t > 5.2f && m.t < 6.3f;
  const float call = m.call(i);
  Pose pose;
  pose.scale = kSmall;
  pose.baby = 1;
  pose.plumage = int16_t(options_.plumage_of(seed_, i + 1));
  pose.hat = int16_t(i % 3 == 1 || m.ducklings < 4 ? options_.hat_of(seed_, i + 1) : int(BARE));
  pose.beak = call > 0.3f ? 2 : 0;
  pose.eye = asleep || blinks(m.now, uint32_t(i) * 731, 3700, 130) ? SHUT : OPEN;
  pose.tilt = int16_t(whole(m.bob(i + 2) * 2) - (jump > 0.3f ? 8 : 0) - (hurries ? 8 : 0));
  pose.wing = int16_t(jump > 0.1f ? 1 + beat(m.now, 16, 8) : hurries ? 1 + beat(m.now, 18, 8) : 0);
  pose.frame = int16_t(beat(m.now, 12, 4));
  if (jump > 0.1f) {
    const toon::Picture &picture = flock_.pose(i + 1, pose);
    Stamp how;
    how.water = line_;
    reflect(pen, picture, x, kLine + 2, m.now);
    stamp(pen, picture, x, kLine + 2 - jump * 9, how);
    if (jump < 0.5f)
      splash(pen, x, kLine, 0.25f, 0.4f);
  } else {
    swim_(pen, m, i, x, pose, dive);
  }
  if (hurries)
    for (int k = 0; k < 3; k++)
      splash(pen, x - 9, kLine, fx::wrapf(m.t * 2.2f + float(k) / 3, 1) * 0.6f, 0.55f);
  if (asleep)
    for (int k = 0; k < 2; k++) {
      const float a = fx::wrapf(m.t * 0.6f + float(k) / 2, 1);
      pen.text("Z", whole(x + 7 + a * 5), whole(kLine - 19 - a * 9), pen::mixed(m.water[0], kWhite, 1 - a));
    }
  if (late)
    say(pen, "!", x + 4, kLine - 17, pop(m.t, 4.4f, 5.3f));
  if (options_.word == nullptr)
    return;
  if (m.gag == FISHING && m.t > 2 && m.t < 5.6f)
    say(pen, "?", x, float(kLine - 17 + (i & 1) * 2), pop(m.t, 2 + float(i) * 0.12f, 5.4f));
  if (m.t < 6)
    say(pen, options_.word, x + 4, kLine - 17, call);
}

void Pond::mother_(Pen &pen, const Moment &m) {
  const float call = m.call(-1), x = m.mother_x, t = m.t;
  const bool fishing = m.gag == FISHING, back = fishing && t > 5.6f;
  Pose pose;
  pose.scale = kLarge;
  pose.plumage = int16_t(options_.plumage_of(seed_, 0));
  pose.hat = int16_t(options_.seeing(options_.hat_of(seed_, 0)));
  pose.beak = call > 0.3f ? 3 : 0;
  pose.eye = blinks(m.now, 0, 4300, 140)                   ? SHUT
             : m.gag == CASCADE && t > 1.8f && t < 7       ? BACK
             : m.gag == DRAGONFLY && t > 0.5f && t < 7     ? UP
                                                           : OPEN;
  pose.tilt = int16_t(whole(m.bob(0) * 2));
  pose.frame = int16_t(beat(m.now, 12, 4));
  pose.extra = back ? FISH : NOTHING;
  const bool gone = fishing && t > 1.35f && t < 5.6f;
  swim_(pen, m, -1, x, pose, !fishing ? -1 : gone ? 1 : t < 1.35f ? t - 1 : t - 5.6f + 2.2f);
  if (gone)
    for (int k = 0; k < 3; k++) {
      const float a = fx::wrapf(t * 1.4f + float(k) / 3, 1);
      pen.ring(x + 14 + float(k * 4), kLine + 3, a * 4, 1, kWhite, 1 - a);
    }
  if (back)
    splash(pen, x, kLine, t - 5.6f, 1.3f);
  if (options_.word != nullptr && call > 0) {
    char text[8];
    std::snprintf(text, sizeof(text), t > 6 ? "%s!" : "%s", options_.word);
    say(pen, text, x + 6, kLine - 31, call);
  }
}

// Water lilies, nearer than the ducks.
void Pond::pads_(Pen &pen, const Moment &m) const {
  static constexpr Rgb kLit[3] = {{120, 220, 90}, {150, 80, 100}, {36, 84, 80}};
  static constexpr Rgb kDim[3] = {{60, 168, 70}, {108, 48, 90}, {22, 58, 64}};
  static constexpr int kHalf[5] = {7, 10, 11, 10, 7};
  const float gone = travel(m.now, kSpeed * 1500, 312);
  const Rgb lit = m.hour.of(kLit), dim = m.hour.of(kDim);
  for (int i = 0; i < 4; i++) {
    const int x = whole(fx::wrapf(float(i * 78 + int(hash_xy(uint32_t(i), 41) % 30)) - gone, 312) - 40), y = 60 + i % 2;
    for (int j = 0; j < 5; j++)
      pen.rect(x - kHalf[j], y - 2 + j, 2 * kHalf[j], 1, j < 2 ? lit : dim);
    if (i % 2) {
      pen.rect(x - 2, y - 5, 5, 3, Rgb(255, 140, 190));
      pen.rect(x - 1, y - 6, 3, 2, Rgb(255, 210, 230));
    }
  }
}

void Pond::draw(Pen &pen, uint64_t now) {
  Moment m;
  m.now = now;
  m.hour = Hour::at(options_.time, now);
  for (int i = 0; i < 4; i++)
    m.water[i] = m.hour.of(kWater[i]);
  m.shine = m.hour.of(kShine);
  m.gag = options_.gags ? int((now / kSlot + hash32(seed_, 1) % kGags) % kGags) : -1;
  m.t = float(now % kSlot) / 1000;
  m.ducklings = options_.ducks;
  m.gap = m.ducklings > 7 ? 15 : 18;
  m.mother_x = std::min(158.0f, 100 + float(m.ducklings) * m.gap / 2);
  m.fly_x = m.gag == DRAGONFLY ? 205 - (m.t - 0.8f) * 27 : 999;
  m.fly_y = 15 + 5 * wave(angle(now, 90000));

  sky(pen, m.hour, 25, now, 34, 10);
  clouds_.drift(pen, m.hour, seed_, now, 4, 3000, 7, 17);
  water_(pen, m);
  const float ripple = angle(now, kSpeed * 7000);
  for (int x = 0; x < kWidth; x++)
    line_[x] = int16_t(whole(kLine + 1.2f * wave(float(x * 7) + ripple)));
  for (int i = m.ducklings - 1; i >= 0; i--)
    duckling_(pen, m, i);
  mother_(pen, m);
  if (m.gag == DRAGONFLY && m.fly_x > -20) {
    const int x = whole(m.fly_x), y = whole(m.fly_y), up = beat(now, 14, 2) ? 5 : 3;
    const auto line = [&](int x0, int y0, int x1, int y1, Rgb c) {
      for_line(x0, y0, x1, y1, [&](int px, int py) { pen.put(px, py, c); });
    };
    line(x, y, x + 8, y + 1, Rgb(30, 90, 200));
    line(x, y + 1, x + 5, y + 1, Rgb(80, 220, 240));
    pen.rect(x - 2, y - 1, 3, 3, Rgb(40, 200, 160));
    for (const int by : {1, 4})
      line(x + by, y - 1, x + by + 2, y - up, Rgb(230, 250, 255));
  }
  pads_(pen, m);
}

}  // namespace ducks
}  // namespace megazillo
