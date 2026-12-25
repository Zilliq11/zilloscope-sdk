#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "ducks_scenes.h"

#include <cmath>
#include <cstdio>

namespace megazillo {
namespace ducks {

using namespace zilloscope;
using fx::wave;

void PopArt::start(uint32_t seed) {
  seed_ = seed;
  count_ = std::clamp((options_.ducks * 7 + 5) / 10, 2, kPrints);
  scale_ = count_ < 3 ? 190 : count_ < 5 ? 155 : count_ < 6 ? 125 : 105;
  flock_.start(count_, scale_);
}

// Dots on a plain paper, larger further down, that drift; `turned`, 0 to 1: how much of the next paper is there already.
// A row repeats itself every 24 columns.
void PopArt::paper_(Pen &pen, uint64_t now, int index, int from, int to, int look, int next, float turned) const {
  constexpr int kPeriod = 24;
  const float gone = travel(now, 5000, 6), shift = index & 1 ? gone : 6 - gone;
  const float grown = turned * 6 * turned * 6;
  for (int y = 0; y < kHeight; y++) {
    const float at = float(y) + shift, b = fx::wrapf(at, 3) - 1;
    const float r = 0.4f + float(y) / 32, reach = r * r * 0.7f - b * b * 1.6f;
    const int offset = pen::floor(at / 3) & 1 ? 3 : 0;
    const float across = float(y & 7) - 3.5f;
    Rgb row[kPeriod];
    for (int i = 0; i < kPeriod; i++) {
      const float a = float((i + offset) % 6) - 2.5f, along = float(i & 7) - 3.5f;
      const Paper &paper = kPapers[turned > 0 && along * along + across * across < grown ? next : look];
      row[i] = a * a < reach ? paper.dots : paper.plain;
    }
    uint8_t *q = pen.row(y) + from * 3;
    for (int x = from, i = from % kPeriod; x < to; x++, q += 3) {
      Pen::write(q, row[i]);
      if (++i == kPeriod)
        i = 0;
    }
  }
}

void PopArt::portrait_(Pen &pen, uint64_t now, int index) {
  const uint64_t beats = now / kBeat;
  const uint32_t bar = uint32_t(beats / kBar % (kHats * kPrints * 2)), in_bar = uint32_t(beats % kBar);
  const float f = float(now % kBeat) / kBeat, s = float(scale_) / 100;
  const bool loud = in_bar >= 6 && bar % 2 == 1;
  const int speaker = loud ? -1 : int(in_bar) % count_;
  const int from = (index * kWidth + count_ / 2) / count_, to = ((index + 1) * kWidth + count_ / 2) / count_;
  const int look = int((uint32_t(index) + bar + hash32(seed_, 3) % kPrints) % kPrints), next = (look + 1) % kPrints;
  const float turned = in_bar == kBar - 1 ? std::clamp(f * 1.5f - float(index) * 0.12f, 0.0f, 1.0f) : 0;
  const bool talks = loud || index == speaker;
  const bool left = options_.gags && !loud && (hash32(seed_, bar, uint32_t(index)) & 3) == 0;
  paper_(pen, now, index, from, to, look, next, turned);

  Pose pose;
  pose.scale = int16_t(scale_);
  pose.plumage = int16_t(PRINT + (turned > 0.6f ? next : look));
  pose.hat = int16_t(options_.hat_of(seed_, index + int(bar)));
  pose.beak = !talks ? 0 : f < 0.2f ? 1 : f < 0.6f ? 3 : f < 0.8f ? 1 : 0;
  pose.eye = !talks && blinks(now, uint32_t(index) * 977, 2900, 130) ? SHUT
             : loud                                                 ? WIDE
             : index != speaker && (speaker < index) != left        ? BACK  // toward whoever speaks
                                                                    : OPEN;
  pose.squash = talks && f < 0.3f ? -1 : f < 0.2f ? 1 : 0;
  pose.tilt = talks && f < 0.6f ? -8 : 0;
  pose.frame = int16_t(beat(now, 14, 4));
  Stamp how;
  how.left = left;
  how.from = from;
  how.to = to;
  const int foot = scale_ < 140 ? 63 : 71;
  const float middle = float(from + to) / 2 + (left ? 6.5f : -6.5f) * s;
  stamp(pen, flock_.pose(index, pose), middle, float(foot + (f < 0.2f ? 1 : 0)), how);
  if (talks && f > 0.15f && f < 0.7f) {  // strokes before the beak
    const int x = left ? from + 4 : to - 5;
    for (int j = -1; j <= 1; j++) {
      const int y = whole(float(foot) - 27 * s) + j * 5;
      for_line(x, y, x + (left ? -3 : 3), y + j * 2, [&](int px, int py) { pen.put(px, py, kInk); });
    }
  }
  if (index)
    pen.rect(from - 1, 0, 2, kHeight, kInk);
}

// The shout of all of them, `t` (0 to 1.4) after it began: a word on a star of ten points that quivers.
void PopArt::burst_(Pen &pen, uint64_t now, float t) const {
  constexpr int kCorners = 20;
  char text[8];
  std::snprintf(text, sizeof(text), "%s!", options_.word);
  const int width = shout_width(text);
  const float grown = (t < 0.16f ? t / 0.16f * 1.12f : 1) * (t > 1.28f ? 1 - (t - 1.28f) / 0.12f : 1);
  const float quiver = 0.25f * wave(angle(now, 8000));
  static constexpr struct {
    float more;
    Rgb color;
  } kLayers[3] = {{3, kInk}, {0, {255, 40, 60}}, {-5, {255, 236, 60}}};
  for (const auto &layer : kLayers) {
    const float rx = (float(width) / 2 + 22 + layer.more) * grown, ry = (24 + layer.more) * grown;
    toon::Point corners[kCorners];
    for (int i = 0; i < kCorners; i++) {
      const float turn = (float(i) - quiver - 1) * 12.8f, away = i & 1 ? 0.8f : 1.08f;
      corners[i] = {96 + rx * away * wave(turn + 64), 32 + ry * away * wave(turn)};
    }
    for (int y = 0; y < kHeight; y++) {
      const float at = float(y);
      float cross[kCorners];
      int count = 0;
      for (int i = 0, j = kCorners - 1; i < kCorners; j = i++)
        if ((corners[i].y > at) != (corners[j].y > at))
          cross[count++] = corners[i].x + (corners[j].x - corners[i].x) * (at - corners[i].y) / (corners[j].y - corners[i].y);
      toon::put_in_order(cross, count);
      for (int i = 0; i + 1 < count; i += 2)
        pen.span(pen::ceil(cross[i]), pen::floor(cross[i + 1]), y, layer.color);
    }
  }
  if (grown > 0.9f)
    shout(pen, text, 96 - width / 2 + (t < 0.5f ? beat(now, 30, 2) : 0), 25, kWhite);
}

void PopArt::draw(Pen &pen, uint64_t now) {
  // Each portrait is a display step behind the one before it: on the beat, they are not all baked in the same step.
  for (int i = 0; i < count_; i++)
    portrait_(pen, now - std::min(now, uint64_t(i * 33)), i);
  // The last two beats of one bar in two.
  constexpr uint32_t kAll = kBeat * kBar * 2, kLoud = 2 * kBeat;
  const uint32_t at = uint32_t(now % kAll);
  if (at >= kAll - kLoud && options_.word != nullptr)
    burst_(pen, now, float(at - (kAll - kLoud)) / 1000);
}

}  // namespace ducks
}  // namespace megazillo
