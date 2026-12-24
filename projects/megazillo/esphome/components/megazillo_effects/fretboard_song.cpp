#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "fretboard_song.h"

#include <algorithm>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"

namespace megazillo {
namespace fretboard {

using zilloscope::Rng;
using zilloscope::fx::below;

namespace {

constexpr Song::Kind kPlan[] = {Song::RIFF, Song::VERSE, Song::CHORUS, Song::SOLO, Song::CHORUS, Song::CHORUS};
constexpr int kStreaks[Song::kCalls] = {25, 50, 100};
constexpr int kBeatsOfSection = 16;

// Two bars: eight beats, in quarters of a beat.
struct Riff {
  struct Bit {
    int at, lasts, lanes;
  };
  int count{0};
  Bit bits[24];
  void add(int at, int lanes, int lasts = 0) { bits[count++] = {at, lasts, lanes}; }
};

// Two lanes at once, one or two apart.
int chord(Rng &rng) {
  const int low = below(rng, 3);
  const int high = low + 1 + below(rng, 2);
  return 1 << low | 1 << high;
}

// A long note always ends before the next one.
Riff riff_of(Song::Kind kind, Rng &rng) {
  static constexpr int kMoves[] = {-2, -1, -1, 1, 1, 2};
  Riff out;
  int lane = below(rng, Song::kLanes);
  const auto walk = [&] {
    lane = std::clamp(lane + kMoves[below(rng, 6)], 0, Song::kLanes - 1);
    return 1 << lane;
  };
  switch (kind) {
    case Song::CHORUS:
      for (const int at : {0, 6, 12, 16, 22, 26, 28})
        out.add(at, chord(rng), at % 16 ? 0 : 5);
      break;
    case Song::SOLO:
      for (int at = 0; at < 32; at += at % 8 < 4 ? 1 : 2)
        out.add(at, walk());
      break;
    case Song::VERSE:
      for (int at = 0; at < 32; at += 4) {
        const bool held = at % 16 == 12;
        out.add(at, walk(), held ? 3 : 0);
        if (!held && below(rng, 3) == 0)
          out.add(at + 2, walk());
      }
      break;
    case Song::RIFF:
      for (int at = 0; at < 32; at += 2)
        if (at % 8 == 0 || below(rng, 10) < 7)
          out.add(at, at % 16 ? walk() : chord(rng));
      break;
  }
  return out;
}

}  // namespace

void Song::add_(int at, int lasts, int lanes, bool star) {
  if (count_ == kMost)
    return;
  Note &note = notes_[count_++];
  note = {};
  note.at = int16_t(at);
  note.lasts = int16_t(lasts);
  note.lanes = uint8_t(lanes);
  note.star = star;
}

void Song::write(uint32_t seed, uint32_t number) {
  Rng rng = rng_of(seed, number, 40);
  beat_ = 13 + below(rng, 4);
  count_ = 0;
  const int span = kBeatsOfSection * beat_;
  sections_ = (kCurtain - 40 - kFirst) / span;
  // Each section plays its two bars twice, their end another one the second time
  for (int k = 0; k < sections_; k++) {
    const int from = kFirst + k * span;
    const Kind kind = k == sections_ - 1 ? CHORUS : kPlan[k];
    section_[k] = {kind, int16_t(from), int16_t(from + span)};
    const Riff riff = riff_of(kind, rng);
    const Riff other = riff_of(kind, rng);
    const auto play = [&](const Riff &of, int first, int last, int half) {
      for (int i = 0; i < of.count; i++)
        if (const Riff::Bit &bit = of.bits[i]; bit.at >= first && bit.at < last)
          add_(from * 4 + (half * 32 + bit.at) * beat_, bit.lasts * beat_, bit.lanes, k % 3 == 1 && half == 0);
    };
    play(riff, 0, 32, 0);
    play(riff, 0, 24, 1);
    play(other, 24, 32, 1);
  }
  end_ = kFirst + sections_ * span;
  add_(end_ * 4, 12 * beat_, 0b00111, false);

  // The power: the first chorus after the third section begins, the last one is always a chorus
  int rise = sections_ - 1;
  for (int k = sections_ - 1; k > 1; k--)
    if (section_[k].kind == CHORUS)
      rise = k;
  power_from_ = section_[rise].from;
  power_to_ = section_[rise].to;

  int streak = 0, struck = 0;
  int32_t score = 0;
  best_ = 0;
  std::fill(std::begin(calls_), std::end(calls_), int16_t(-1));
  for (int i = 0; i < count_; i++) {
    Note &note = notes_[i];
    note.missed = !note.star && i < count_ - 1 && hash32(seed, number, uint32_t(i), 90) % 29 == 0;
    streak = note.missed ? 0 : streak + 1;
    struck += !note.missed;
    best_ = std::max(best_, streak);
    const int times = std::min(4, 1 + streak / 8) * (power(note.at / 4) ? 2 : 1);
    if (!note.missed)
      score += 50 * times * __builtin_popcount(note.lanes);
    note.streak = int16_t(streak);
    note.times = uint8_t(times);
    note.score = score;
    for (int k = 0; k < kCalls; k++)
      if (streak == kStreaks[k] && calls_[k] < 0)
        calls_[k] = int16_t(i);
  }
  percent_ = (200 * struck + count_) / (2 * count_);
}

int Song::stars() const { return std::clamp((percent_ - 70 + 3) / 6, 1, 5); }

int Song::last(int quarter) const {
  int low = 0, high = count_;
  while (low < high) {
    const int middle = (low + high) / 2;
    if (notes_[middle].at <= quarter)
      low = middle + 1;
    else
      high = middle;
  }
  return low - 1;
}

float Song::mood(int i) const {
  float mood = 0.5f;
  for (int k = std::max(0, i - 40); k <= i; k++)
    mood = std::clamp(mood + (notes_[k].missed ? -0.13f : 0.022f), 0.05f, 1.0f);
  return mood;
}

void Song::buttons(int quarter, Button (&out)[kLanes]) const {
  for (int i = std::max(0, last(quarter) - 8); i < count_ && notes_[i].at <= quarter + 8; i++) {
    const Note &note = notes_[i];
    if (note.missed)
      continue;
    const int since = quarter - note.at;
    for (int lane = 0; lane < kLanes; lane++) {
      if (!(note.lanes >> lane & 1))
        continue;
      Button &button = out[lane];
      button.pressed |= since < 16;
      if (since < 0)
        continue;
      button.since = std::min(button.since, since);
      if (since < note.lasts)
        button.pressed = button.held = true;
    }
  }
}

}  // namespace fretboard
}  // namespace megazillo
