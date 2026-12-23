#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "screensavers_flying.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "screensavers_flying_art.h"

namespace megazillo {

using namespace zilloscope;
using namespace flying;

namespace {

constexpr Drawing kSetBody = drawing(kSet), kFood[] = {drawing(kDonut), drawing(kToast)};
constexpr Drawing kWings[] = {drawing(kWing0), drawing(kWing1), drawing(kWing2), drawing(kWing3)};
constexpr int kBeat[] = {0, 1, 2, 3, 2, 1};
constexpr int kFarWing = 8;  // where the far wing is, from the left of the set

constexpr Rgb kNight(20, 14, 50);                      // what the distance fades to
constexpr float kNear[] = {0.45f, 0.72f, 1.0f};        // how much of its colours a thing keeps, from the farthest
constexpr float kPace[] = {0.62f, 0.95f, 1.35f};       // in pixels per step
constexpr int kLane = 270;                             // pixels from one crossing of a thing to its next one
constexpr int kProgramme = 110;                        // steps between two programmes of a set

// The pixel (x, y) of the screen of a set, `h` its draw: its programme, and a flurry of snow before the next one.
Rgb programme(uint32_t h, int at, int x, int y) {
  if ((at + int(h % kProgramme)) % kProgramme < 4) {
    const uint8_t v = uint8_t(hash32(uint32_t(at), uint32_t(x), uint32_t(y)));
    return Rgb(v, v, v);
  }
  constexpr Rgb kBars[] = {{230, 230, 230}, {230, 230, 60}, {60, 220, 220}, {60, 210, 70},
                           {220, 70, 210},  {220, 50, 50},  {60, 70, 220},  {20, 20, 30}};
  constexpr Rgb kWhite(255, 255, 255);
  switch ((int(h % 5) + at / kProgramme) % 5) {
    case 0:  // the test card
      return kBars[x & 7];
    case 1:  // a landscape
      if (y > 3)
        return Rgb(60, 150, 70);
      return x >= 5 && x <= 6 && y >= 1 && y <= 2 ? Rgb(255, 230, 110) : Rgb(90, 170, 240);
    case 2:  // a rainbow that slides
      return hsv(uint8_t(x * 16 + y * 13 + at * 256 / 60), 204, 255);
    case 3: {  // a game of tennis
      const int ball = at / 2 % 16;
      if ((x == ball || x == 15 - ball) && y == 2 + (at / 4 & 1))
        return kWhite;
      return (x == 0 && std::abs(y - 3) < 2) || (x == 7 && std::abs(y - 2) < 2) ? Rgb(120, 255, 140) : Rgb(10, 40, 24);
    }
    default:  // a trace
      return std::fabs(float(y) - 2.5f - fx::wave(float(x * 34 + at * 12)) * 2) < 0.8f ? Rgb(120, 255, 160)
                                                                                       : Rgb(8, 30, 26);
  }
}

}  // namespace

void FlyingSaver::begin(uint32_t seed, int) {
  seed_ = seed;
  for (int depth = 0; depth < kDepths; depth++)
    for (const Ink &ink : kInks) {
      bodies_[depth].of[uint8_t(ink.key) & 127] = pen::mixed(kNight, ink.color, kNear[depth]);
      wings_[depth].of[uint8_t(ink.key) & 127] = pen::mixed(kNight, pen::scaled(ink.color, 0.62f), kNear[depth]);
    }
}

void FlyingSaver::sky_(Pen &pen, int at) const {
  for (int y = 0; y < Pen::kHeight; y++)
    pen.span(0, Pen::kWidth - 1, y, pen::mixed(Rgb(8, 8, 30), Rgb(30, 16, 62), float(y) / Pen::kHeight));
  for (uint32_t i = 0; i < kStars; i++) {
    const int x = int(hash32(seed_, i, 1) % Pen::kWidth), y = int(hash32(seed_, i, 2) % Pen::kHeight);
    const uint32_t h = hash32(seed_, i, 3);
    pen.put((x + at / 20) % Pen::kWidth, y,
            pen::scaled(Rgb(210, 220, 255), 0.4f + 0.3f * fx::wave(float(at) * 1.6f + float(h & 255))));
  }
}

void FlyingSaver::thing_(Pen &pen, int at, int i) const {
  const uint32_t h = hash32(seed_, uint32_t(i), 7);
  const int depth = i % kDepths;
  const float pace = kPace[depth] * (0.9f + float(h % 20) / 100);
  const CycleAt lane = cycle_at(uint64_t(pen::floor(float(at) * pace)), kLane, h % kLane);
  const uint32_t q = hash32(seed_, uint32_t(i), lane.index + 20);
  const int x = Pen::kWidth + 14 - int(lane.at);
  const float high = -44 + float(q % 100) + float(lane.at) * 0.26f + fx::wave(float(at) * 1.6f + float(h & 255)) * 1.5f;
  const int y = pen::round(high);
  if (x + kFarWing + kWings[0].w <= 0 || y < -20 || y > Pen::kHeight + 14)
    return;
  const Inks &body = bodies_[depth], &shade = wings_[depth];
  const auto paint = [&pen](const Drawing &what, int left, int top, const Inks &inks) {
    pen.letters(what, left, top, false, [&inks](uint8_t *p, uint8_t key, int, int) { Pen::write(p, inks.of[key]); });
  };
  if (i % 5 > 2) {
    paint(kFood[i % 5 - 3], x, y, body);
    return;
  }
  const int beat = kBeat[pen::floor((float(at) * (0.8f + float(depth) * 0.12f) + float(h % 18)) / 3) % 6];
  const int wing = y + kWingRows[beat];
  paint(kWings[beat], x + kFarWing, wing - 3, shade);
  pen.letters(kSetBody, x, y, false, [&](uint8_t *p, uint8_t key, int px, int py) {
    Pen::write(p, key != 'S' ? body.of[key]
                             : pen::mixed(kNight, programme(h, at, px - x - kScreenX, py - y - kScreenY), kNear[depth]));
  });
  paint(kWings[beat], x + 1, wing + 1, body);
  if (depth == kDepths - 1)  // the light of its screen
    pen.glow(float(x + 7), high + 10, 9, programme(h, at, 3, 2), 0.12f);
}

void FlyingSaver::draw(Pen &pen, int at) {
  sky_(pen, at);
  for (int depth = 0; depth < kDepths; depth++)
    for (int i = depth; i < kThings; i += kDepths)
      thing_(pen, at, i);
}

}  // namespace megazillo
