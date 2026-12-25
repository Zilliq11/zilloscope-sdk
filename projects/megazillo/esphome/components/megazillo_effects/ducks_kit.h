#pragma once
// What the scenes of the ducks share: the options, times as angles, ducks on the display, balloons of speech, splashes, the
// sky at every hour and its clouds.
#include <algorithm>
#include <cstdint>

#include "../zilloscope_fx/fx.h"
#include "cycles.h"
#include "ducks_figure.h"
#include "pen.h"

namespace megazillo {
namespace ducks {

using zilloscope::Rgb;
namespace fx = zilloscope::fx;

constexpr int kWidth = Pen::kWidth, kHeight = Pen::kHeight;
constexpr Rgb kInk = toon::kOutline, kWhite{255, 255, 255};
constexpr int kMostDucks = 9;

enum class Time : uint8_t { CYCLING, DAY, SUNSET, NIGHT };

struct Options {
  static constexpr int kMixed = -1, kRandom = -1;
  int ducks{6};             // 2 to kMostDucks
  int plumage{kMixed};      // or one of Plumage
  int costume{kRandom};     // or one of Hat
  Time time{Time::CYCLING};
  const char *word{"QUACK"};  // nullptr: nobody says a thing
  bool gags{true};
  int bubbles{14};          // of the bath

  int hat_of(uint32_t seed, int index) const;
  int plumage_of(uint32_t seed, int index) const;
  // Where the eyes tell the story, no dark glasses by chance.
  int seeing(int hat) const { return hat == SHADES && costume == kRandom ? int(BOW) : hat; }
};

// ======================= times and numbers =======================

// The angle (256ths of a turn) of what turns by `rate` thousandths of a 256th a second.
inline float angle(uint64_t now, uint32_t rate) { return fx::table_phase(now, rate); }
// How far something goes at `rate` thousandths of a pixel a second, in a world of `span` pixels that loops.
inline float travel(uint64_t now, uint32_t rate, uint32_t span) {
  return float(now * rate / 1000 % (uint64_t(span) * 1000)) / 1000;
}
// The pictures of something that has `rate` of them a second.
inline int beat(uint64_t now, uint32_t rate, int count) { return int(now * rate / 1000 % uint32_t(count)); }
// true for `length` ms every `period`.
inline bool blinks(uint64_t now, uint32_t index, uint32_t period, uint32_t length) { return (now + index) % period < length; }
inline int whole(float v) { return fx::round_js(v); }
inline int part256(float k) { return int(k * 256 + 0.5f); }  // 0..1 in 256ths
// Comes, stays and goes: 0 to 1.
inline float pop(float t, float from, float to) {
  return t < from || t > to ? 0.0f : std::min({1.0f, (t - from) / 0.2f, (to - t) / 0.12f});
}

// ======================= on the display =======================

struct Stamp {
  bool left{false};                // the duck looks to the left
  const int16_t *water{nullptr};   // by column, the row from which it is hidden
  int from{0}, to{kWidth};         // the columns it keeps to
};
// A picture with its (0, 0) at (x, y).
void stamp(Pen &pen, const toon::Picture &picture, float x, float y, const Stamp &how = Stamp());
// The same in other colours than its own.
void stamp(Pen &pen, const toon::Picture &picture, float x, float y, const Rgb *palette, const Stamp &how = Stamp());
// What is above the row y, seen in the water under it.
void reflect(Pen &pen, const toon::Picture &picture, float x, float y, uint64_t now);
// A balloon of speech, its tail toward (x, y); k, 0 to 1: how much of it is there.
void say(Pen &pen, const char *text, float x, float y, float k = 1);
// Drops of water, `t` seconds after something fell at (x, y).
void splash(Pen &pen, float x, float y, float t, float force = 1);
// The word of the ducks in letters of 2 x 2 pixels, with an outline, in the middle of the display.
void shout(Pen &pen, const char *text, int x, int y, Rgb color);
int shout_width(const char *text);

// ======================= the hour =======================

struct Hour {
  int from{0}, to{0};  // 0 day, 1 sunset, 2 night
  float part{0};       // of the way from the one to the other
  float night{0};      // 0 to 1

  static Hour at(Time time, uint64_t now);
  Rgb of(const Rgb (&three)[3]) const { return part > 0 ? pen::mixed(three[from], three[to], part) : three[from]; }
};

// Rows 0 to `bottom` - 1; the sun has a face, the moon has none.
void sky(Pen &pen, const Hour &hour, int bottom, uint64_t now, float sun_x, float sun_y);

// A sky's clouds; their shapes never change, their colours follow the hour.
class Clouds {
 public:
  static constexpr int kMost = 12;
  static constexpr int cells(int width) { return (width + 16) * (width / 2 + 10); }  // room for one
  // One more, of about `width` pixels, in the pictures of the flock.
  void add(Flock &flock, uint32_t seed, int width);
  // `count` clouds from `low` to `high` pixels wide, at rows from `top`, that drift.
  void scatter(Flock &flock, uint32_t seed, int count, int low, int high);
  void drift(Pen &pen, const Hour &hour, uint32_t seed, uint64_t now, int count, uint32_t speed, int top, int bottom) const;
  void draw(Pen &pen, const Hour &hour, int index, float x, float y) const;

 private:
  toon::Picture pictures_[kMost];
  int count_{0};
};

}  // namespace ducks
}  // namespace megazillo
