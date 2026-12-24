#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "vu_meter_dials.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "pen.h"
#include "vu_meter_art.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr int kLefts[2] = {4, 108};  // the left column of each window
constexpr int kTop = 5, kWide = 80, kHigh = 54;
constexpr int kBottom = kTop + kHigh;              // the first row under the windows
constexpr int kLine = Pen::kWidth * 3, kSpan = kWide * 3;  // bytes of a row, of a row of a window
static_assert(kLefts[0] % 4 == 0 && kLefts[1] % 4 == 0 && kWide % 4 == 0, "copy_ mixes four bytes at once");

constexpr int kMiddle = kWide / 2;    // from the left of a window to where its needle turns
constexpr int kPivot = kTop + 66;     // the row it turns round, under the window
constexpr int kArc = 48;              // the radius of the scale
constexpr float kOpening = 60;        // from an end of the scale to the other, in steps of the sine table
constexpr int kHubY = kBottom + 3;    // the hub that hides the foot of the needle: its middle
constexpr int kHub2 = 11 * 11;        // and the square of its radius
constexpr int kSheen = 11;            // what the reflection on the glass adds
constexpr float kDimmed = 0.25f;      // the lamps of dim_

int sq(int v) { return v * v; }

// The reflection: a wide band and a thin one across a window, x and y counted from its corner.
bool in_sheen(int x, int y) {
  const int e = 10 * x + 7 * y;
  return (e > 140 && e < 300) || (e > 340 && e < 380);
}

Rgb sheened(Rgb c) { return Rgb(pen::byte(c.r + kSheen), pen::byte(c.g + kSheen), pen::byte(c.b + kSheen)); }

// The point of a scale: 0 to 1 along it, at a distance from the pivot.
struct Point {
  int x, y;
};
Point point_of(int left, float place, float radius) {
  const float angle = (place - 0.5f) * kOpening;
  return {pen::round(float(left + kMiddle) + radius * fx::wave(angle)),
          pen::round(float(kPivot) - radius * fx::wave(angle + 64))};
}

void mix(Pen &pen, Point at, Rgb c, int k) {
  if (uint8_t *q = pen.at(at.x, at.y))
    Pen::blend(q, c, k);
}

// Two pictures mixed, k 256ths of the second one, four bytes at once (all of them at a multiple of 4).
void mix_rows(uint8_t *out, const uint8_t *down, const uint8_t *lit, int k) {
  const uint32_t a = uint32_t(256 - k), b = uint32_t(k), half = 0x00800080, mask = 0x00FF00FF;
  for (int i = 0; i < kSpan; i += 4) {
    const uint32_t u = fx::load4(down + i), v = fx::load4(lit + i);
    const uint32_t even = ((u & mask) * a + (v & mask) * b + half) >> 8 & mask;
    const uint32_t odd = ((u >> 8 & mask) * a + (v >> 8 & mask) * b + half) & ~mask;
    fx::store4(out + i, even | odd);
  }
}

}  // namespace

// ======================= the front, painted once =======================

void VuDials::start(Rng &rng) {
  const int drawn = fx::below(rng, vu::kFinishCount);  // whatever the option
  finish_ = uint8_t(stay_ == kRandom ? drawn : stay_);
  shown_[0] = shown_[1] = 0;
  paint_();
}

void VuDials::paint_() {
  front_.resize(size_t(kLine) * Pen::kHeight);
  dim_.resize(size_t(kSpan) * 2 * kHigh);
  Pen pen(front_.data());
  paint_front_(pen);
  paint_windows_(pen, kDimmed);
  uint8_t *out = dim_.data();
  for (int y = kTop; y < kBottom; y++)
    for (const int left : kLefts) {
      std::memcpy(out, pen.row(y) + left * 3, size_t(kSpan));
      out += kSpan;
    }
  paint_windows_(pen, 1);
  paint_middle_(pen);
}

void VuDials::paint_front_(Pen &pen) const {
  const vu::Finish &f = vu::kFinishes[finish_];
  VuGrain grain, fine;
  for (int y = 0; y < Pen::kHeight; y++) {
    const float light = (f.top + (f.bottom - f.top) * float(y) / float(Pen::kHeight - 1)) *
                        (y == 0 ? 1.35f : y == Pen::kHeight - 1 ? 0.55f : 1.0f);
    const float wave = f.front == vu::Front::WOOD ? 0.6f * fx::isin(y * 9) : 0;  // wood is not quite straight
    if (f.front == vu::Front::WOOD) {
      grain.row(1, float(y) * 0.8f, -1, 9);
      fine.row(2, float(y) * 1.6f, 0, 25);
    } else if (f.front == vu::Front::BRUSHED) {
      grain.row(3, float(y) * 1.3f, 0, 6);
    }
    uint8_t *q = pen.row(y);
    for (int x = 0; x < Pen::kWidth; x++, q += 3) {
      if (y >= kTop && y < kBottom && (x == kLefts[0] || x == kLefts[1])) {  // a window: painted later
        x += kWide - 1;
        q += (kWide - 1) * 3;
        continue;
      }
      float part;
      if (f.front == vu::Front::WOOD)
        part = grain.at(float(x) / 30 + wave) * 0.7f + fine.at(float(x) / 8) * 0.3f;
      else if (f.front == vu::Front::BRUSHED)
        part = grain.at(float(x) / 40);
      else
        part = std::max(0.0f, 1 - std::fabs(float(x) - float(y) * 1.4f - 40) / 60);
      Pen::write(q, pen::scaled(pen::mixed(f.dark, f.light, part), light));
    }
  }
  for (const int left : kLefts) {  // the frames, two pixels wide, dark above and on the left, without their corners
    pen.rect(left - 1, kTop - 2, kWide + 2, 1, vu::kFrame);
    pen.rect(left - 2, kTop - 1, kWide + 4, 1, vu::kFrame);
    pen.rect(left - 2, kTop, 2, kHigh + 1, vu::kFrame);
    pen.put(left - 1, kBottom + 1, vu::kFrame);
    pen.rect(left + kWide, kTop, 2, kHigh + 1, f.edge);
    pen.rect(left, kBottom, kWide, 1, f.edge);
    pen.rect(left, kBottom + 1, kWide + 1, 1, f.edge);
  }
}

// The two windows, `lit` by their lamps: the faces, their print, the hub, the reflection of the glass.
void VuDials::paint_windows_(Pen &pen, float lit) const {
  const vu::Finish &f = vu::kFinishes[finish_];
  for (int y = 0; y < kHigh; y++) {
    const float dy = float(y - kHigh + 6) / 40;
    const float shade = (0.35f + 0.65f * lit) * (y < 3 ? 0.72f + 0.09f * float(y) : 1.0f);  // the frame's shadow
    for (int away = 0; away <= kMiddle; away++) {  // both faces, and both sides of each, are the same
      const float dx = float(away) / 46, near = std::clamp(1.12f - std::sqrt(dx * dx + dy * dy) * 0.62f, 0.0f, 1.0f);
      const Rgb c = pen::scaled(pen::mixed(f.low, f.high, fx::smoothstep(near)), shade);
      for (const int left : kLefts) {
        uint8_t *q = pen.row(kTop + y) + (left + kMiddle) * 3;
        Pen::write(q - away * 3, c);
        if (away < kMiddle)
          Pen::write(q + away * 3, c);
      }
    }
  }
  paint_scale_(pen, kLefts[0], vu::kLevelWord, 2, kTop + 29, lit);
  paint_scale_(pen, kLefts[1], vu::kPeakWord, 1, kTop + 32, lit);
  for (const int left : kLefts) {
    for (int y = kTop; y < kBottom; y++)
      for (int x = 0; x < kWide; x++) {
        uint8_t *q = pen.row(y) + (left + x) * 3;
        const int away = sq(x - kMiddle) + sq(y - kHubY);
        if (away <= kHub2)
          Pen::write(q, away > 100 ? vu::kHubRim : vu::kHub);
        else if (in_sheen(x, y - kTop))
          Pen::write(q, sheened(Rgb(q[0], q[1], q[2])));
      }
  }
  // The red lamp, out.
  pen.disc(float(kLefts[1] + kWide - 7), float(kBottom - 6), 2.2f, vu::kLampOff);
  pen.put(kLefts[1] + kWide - 8, kBottom - 7, vu::kLampOffTop);
}

void VuDials::paint_scale_(Pen &pen, int left, const char *word, int scale, int word_y, float lit) const {
  const vu::Finish &f = vu::kFinishes[finish_];
  const Rgb ink = f.backlit ? pen::scaled(f.ink, 0.45f + 0.55f * lit) : f.ink;
  for (int i = 0; i < 250; i++) {  // the arc, three times as wide in the red
    const float place = float(i) / 250;
    const bool red = place > vu::kRed;
    for (int k = 0; k < (red ? 3 : 1); k++)
      mix(pen, point_of(left, place, float(kArc + k)), red ? f.red : ink, 218);
  }
  for (const vu::Mark &mark : vu::kMarks) {
    const Rgb c = mark.place > vu::kRed ? f.red : ink;
    for (int k = 1; k <= 4; k++)
      mix(pen, point_of(left, mark.place, float(kArc + k)), c, 256);
    if (!*mark.figure)
      continue;
    const int wide = Pen::text_width(mark.figure);
    const float angle = (mark.place - 0.5f) * kOpening;
    const float x = float(left + kMiddle) + float(kArc + 9) * fx::wave(angle) - float(wide) / 2;
    const float y = float(kPivot) - float(kArc + 9) * fx::wave(angle + 64) - 2;
    pen.text(mark.figure, std::clamp(pen::round(x), left + 2, left + kWide - 2 - wide), pen::round(y), c);
  }
  for (int i = 0; i <= 10; i++)  // the dots under it
    mix(pen, point_of(left, 0.03f + float(i) * 0.0725f, float(kArc - 3)), ink, 154);
  pen.text(word, left + kMiddle - (Pen::text_width(word, scale) >> 1), word_y, ink, scale);
}

// Between the dials: a knob, the frame of the pilot light, four screws.
void VuDials::paint_middle_(Pen &pen) const {
  const vu::Finish &f = vu::kFinishes[finish_];
  constexpr int kX = 96, kY = 25;
  // Turned metal: twice as many lights as a turn has, `from` steps of the sine table from the right.
  const auto turned = [&](float r, Rgb c, float low, float more, int from) {
    Pen::rows_of_disc(kX, kY, r, [&](int y, int left, int right) {
      for (int x = left; x <= right; x++) {
        const float dx = float(x - kX), dy = float(y - kY), square = dx * dx + dy * dy;
        const float twice_sin = square > 0 ? 2 * dx * dy / square : 0;
        const float twice_cos = square > 0 ? (dx * dx - dy * dy) / square : 1;
        pen.put(x, y, pen::scaled(c, low + more * (twice_sin * fx::icos(from) + twice_cos * fx::isin(from))));
      }
    });
  };
  pen.disc(kX, kY, 9.4f, vu::kKnobShadow);
  turned(8.4f, f.knob, 0.72f, 0.34f, 40);
  turned(5.4f, f.cap, 0.85f, 0.25f, 100);
  for (int i = -3; i <= 3; i++)
    pen.put(pen::round(kX + 11.6f * fx::isin(i * 27)), pen::round(kY - 11.6f * fx::icos(i * 27)), f.dots);
  for (int i = 3; i < 8; i++)
    pen.put(pen::round(kX + float(i) * fx::isin(22)), pen::round(kY - float(i) * fx::icos(22)), f.pointer);
  pen.rect(kX - 5, 49, 11, 7, vu::kJewelFrame);
  for (const int x : {88, 104})
    for (const int y : {3, 60}) {
      pen.put(x, y, vu::kScrew);
      pen.put(x - 1, y, vu::kScrewLight);
      pen.put(x, y - 1, vu::kScrewLight);
      pen.put(x - 1, y - 1, vu::kScrewDark);
    }
}

// ======================= a frame =======================

void VuDials::copy_(Pen &pen, int lit) const {
  constexpr int kFirst = kLefts[0] * 3, kSecond = kLefts[1] * 3;
  const uint8_t *front = front_.data(), *dim = dim_.data();
  std::memcpy(pen.row(0), front, size_t(kLine) * kTop);
  for (int y = kTop; y < kBottom; y++, dim += 2 * kSpan) {
    uint8_t *out = pen.row(y);
    const uint8_t *in = front + y * kLine;
    std::memcpy(out, in, size_t(kFirst));
    mix_rows(out + kFirst, dim, in + kFirst, lit);
    std::memcpy(out + kFirst + kSpan, in + kFirst + kSpan, size_t(kSecond - kFirst - kSpan));
    mix_rows(out + kSecond, dim + kSpan, in + kSecond, lit);
    std::memcpy(out + kSecond + kSpan, in + kSecond + kSpan, size_t(kLine - kSecond - kSpan));
  }
  std::memcpy(pen.row(kBottom), front + kBottom * kLine, size_t(kLine) * (Pen::kHeight - kBottom));
}

// A line from under the window to `length` pixels from the pivot, shared by two pixels on each row. aside: pixels down
// and to the right (a shadow). strength: 256 for the whole colour.
void VuDials::draw_needle_(Pen &pen, int left, float place, int aside, Rgb color, int strength, int length) const {
  const float angle = (place - 0.5f) * kOpening, cosine = fx::wave(angle + 64), slope = fx::wave(angle) / cosine;
  const int first = std::max(kTop + 2, pen::ceil(float(kPivot + aside) - float(length) * cosine));
  const Rgb under_glass = sheened(color);
  // From the left of the window, in 4096ths of a pixel
  int at = pen::round((float(kMiddle + aside) + float(kPivot + aside - first) * slope) * 4096);
  const int fall = pen::round(slope * 4096);
  for (int y = first; y < kBottom; y++, at -= fall) {
    const int x = at >> 12, beside = at >> 4 & 255;
    if (x < 1 || x >= kWide - 1)
      continue;
    uint8_t *q = pen.row(y) + (left + x) * 3;
    const int hub = kHub2 - sq(y - kHubY);
    for (int i = 0; i < 2; i++, q += 3)
      if (sq(x + i - kMiddle) > hub)
        Pen::blend(q, in_sheen(x + i, y - kTop) ? under_glass : color, strength * (i ? beside : 256 - beside) >> 8);
  }
}

void VuDials::draw(Pen &pen, const VuEar &ear, float part) {
  const vu::Finish &f = vu::kFinishes[finish_];
  const float light = std::clamp((ear.awake - 0.25f) / 0.75f, 0.0f, 1.0f) * (0.93f + 0.07f * ear.glow);
  copy_(pen, std::clamp(pen::round(light * 256), 0, 256));
  const float levels[2] = {ear.needle_before + (ear.needle - ear.needle_before) * part,
                           ear.peak_before + (ear.peak - ear.peak_before) * part};
  for (int i = 0; i < 2; i++) {
    const float place = 0.02f + levels[i] * 0.955f;
    draw_needle_(pen, kLefts[i], place, 2, Rgb(), 56, kArc + 4);
    draw_needle_(pen, kLefts[i], (place + shown_[i]) * 0.5f, 0, f.hand, 77, kArc + 5);
    draw_needle_(pen, kLefts[i], place, 0, f.hand, 256, kArc + 5);
    shown_[i] = place;
  }
  if (ear.over > 0) {
    constexpr int kX = kLefts[1] + kWide - 7, kY = kBottom - 6;
    pen.disc(kX, kY, 2.2f, vu::kLampOn);
    pen.put(kX - 1, kY - 1, vu::kLampOnTop);
    pen.glow(kX, kY, 11, vu::kLampGlow, 0.075f * float(ear.over));
  }
  const Rgb jewel = pen::scaled(f.jewel, 0.3f + 0.7f * light);
  pen.rect(93, 50, 7, 5, jewel);
  pen.rect(94, 51, 3, 1, pen::mixed(jewel, Rgb(255, 255, 255), 0.6f));
  pen.glow(96, 52, 9, f.jewel, 0.4f * light);
}

// ======================= the snapshot =======================

void VuDials::save(ByteWriter &out) const { out.u8(finish_).f32(shown_[0]).f32(shown_[1]); }

bool VuDials::load(ByteReader &in) {
  const uint8_t finish = in.u8();
  const float left = in.f32(), right = in.f32();
  if (!in.done() || finish >= vu::kFinishCount || (stay_ != kRandom && finish != stay_))
    return false;
  if (!(std::fabs(left) <= 2) || !(std::fabs(right) <= 2))  // not a number neither
    return false;
  shown_[0] = left;
  shown_[1] = right;
  if (finish != finish_) {
    finish_ = finish;
    paint_();
  }
  return true;
}

}  // namespace megazillo
