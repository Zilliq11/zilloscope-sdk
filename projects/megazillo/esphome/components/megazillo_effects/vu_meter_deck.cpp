#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "vu_meter_deck.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "pen.h"
#include "vu_meter_art.h"

namespace megazillo {

using namespace zilloscope;

namespace {

constexpr int kShellX = 8, kShellY = 6, kShellWide = 86, kShellHigh = 52;  // the cassette
constexpr int kReels[2] = {31, 71}, kReelY = 31;                           // the middles of its reels
constexpr float kReelPace[2] = {1.2f, 0.9f};
constexpr float kTurns = 2560;  // a whole number of turns of both reels, at their paces
constexpr int kInsideX = 38, kInsideY = 24;
constexpr int kDisplayX = 105, kDisplayY = 3, kDisplayWide = 84, kDisplayHigh = 40;
constexpr int kBarX = 130, kLevelY = 7, kPeakY = 21, kCells = 19;
constexpr int kPastX = 109, kPastBottom = 40, kPastHigh = 12;
constexpr int kCounterX = 173, kCounterY = 29;
constexpr int kSheen = 13;  // what the reflection on the door adds

enum Key { REC, BACK, PLAY, FORWARD, STOP, KEYS };

int sq(int v) { return v * v; }

// The reflection on the door of the cassette: a wide band and a thin one.
bool in_sheen(int x, int y) {
  const int e = 5 * x + 4 * y;
  return (e > 200 && e < 290) || (e > 315 && e < 335);
}
Rgb sheened(Rgb c) { return Rgb(pen::byte(c.r + kSheen), pen::byte(c.g + kSheen), pen::byte(c.b + kSheen)); }
Rgb behind_door(int x, int y, Rgb c) { return in_sheen(x, y) ? sheened(c) : c; }

Rgb cell_color(float place) {
  return place > vu::kRed ? vu::kRedBar : place > vu::kYellow ? vu::kYellowBar : vu::kGreenBar;
}
void draw_cell(Pen &pen, int x, int y, Rgb c, float light) {
  pen.rect(x, y, 2, 1, pen::scaled(c, light));
  pen.rect(x, y + 1, 2, 3, pen::scaled(c, light * 0.9f));
}

}  // namespace

// ======================= the front, painted once =======================

void VuDeck::start(Rng &rng) {
  tape_ = uint8_t(fx::below(rng, vu::kTapeCount));
  turn_ = float(fx::below(rng, 256));
  count_ = float(100 + fx::below(rng, 700));
  run_ = 1;
  wound_ = 0.25f;
  std::fill(past_, past_ + kPast, uint8_t(1));
  paint_();
}

void VuDeck::paint_() {
  front_.resize(size_t(Pen::kWidth) * Pen::kHeight * 3);
  Pen pen(front_.data());
  paint_front_(pen);
  paint_cassette_(pen);
  paint_display_(pen);
  for (int key = 0; key < KEYS; key++)
    draw_key_(pen, key, false);
}

void VuDeck::paint_front_(Pen &pen) const {
  VuGrain grain;
  for (int y = 0; y < Pen::kHeight; y++) {
    const float light = y == 0 ? 1.5f : 1.05f - float(y) / 200;
    grain.row(11, float(y) * 1.4f, 0, 5);
    uint8_t *q = pen.row(y);
    for (int x = 0; x < Pen::kWidth; x++, q += 3)
      Pen::write(q, pen::scaled(pen::mixed(vu::kDeckDark, vu::kDeckLight, grain.at(float(x) / 50)), light));
  }
}

void VuDeck::paint_cassette_(Pen &pen) {
  const vu::Tape &tape = vu::kTapes[tape_];
  pen.rect(3, 2, 97, 60, vu::kDoorFrame);
  pen.rect(4, 3, 95, 58, vu::kDoor);
  for (int y = 0; y < kShellHigh; y++) {
    const bool end = y == 0 || y == kShellHigh - 1, near_end = y < 2 || y >= kShellHigh - 2;
    const Rgb c = pen::scaled(tape.shell, y == 0 ? 1.12f : 0.94f - float(y) / 260);
    const int cut = end ? 2 : near_end ? 1 : 0;  // the round corners
    pen.span(kShellX + cut, kShellX + kShellWide - 1 - cut, kShellY + y, c);
    if (!near_end)
      pen.put(kShellX, kShellY + y, pen::scaled(tape.shell, 1.05f));
  }
  pen.rect(13, 9, 76, 35, tape.label);
  pen.rect(13, 9, 76, 9, vu::kPaper);
  pen.text(tape.name, 17, 11, tape.pen);
  pen.rect(16, 16, 70, 1, pen::scaled(tape.pen, 1.3f));
  pen.text("A", 83, 11, vu::kSide);
  for (const int y : {20, 41})
    pen.rect(13, y, 76, 1, pen::scaled(tape.label, 0.72f));
  pen.rect(24, 22, 54, 18, pen::scaled(tape.shell, 0.62f));
  pen.rect(kInsideX, kInsideY, kInsideWide, kInsideHigh, vu::kInside);
  pen.rect(27, 51, 48, 6, pen::scaled(tape.shell, 0.78f));
  pen.rect(29, 57, 44, 1, pen::scaled(tape.shell, 0.78f));
  for (const int x : {34, 48, 54, 68})
    pen.rect(x - 1, 54, 3, 3, vu::kHole);
  for (const int x : {11, 91})
    for (const int y : {9, 54}) {
      pen.put(x, y, vu::kCassetteScrew);
      pen.put(x, y - 1, pen::scaled(tape.shell, 0.6f));
    }
  for (const int middle : kReels) {  // the reels without their teeth: they turn
    pen.disc(float(middle), kReelY, 7.4f, pen::scaled(tape.shell, 0.5f));
    pen.disc(float(middle), kReelY, 6, vu::kReel);
    pen.disc(float(middle), kReelY, 4.6f, vu::kHole);
    pen.disc(float(middle), kReelY, 1.5f, vu::kAxle);
  }
  for (int y = 3; y < 61; y++)
    for (int x = 4; x < 99; x++)
      if (in_sheen(x, y)) {
        uint8_t *q = pen.at(x, y);
        Pen::write(q, sheened(Rgb(q[0], q[1], q[2])));
      }
  // The tape at each pixel of the window, on a reel or on the other: its turns shine.
  Spot *spot = spots_;
  for (int y = kInsideY; y < kInsideY + kInsideHigh; y++)
    for (int x = kInsideX; x < kInsideX + kInsideWide; x++, spot++) {
      const float shine = 0.75f + 0.25f * std::max(0.0f, 1 - float(std::abs(x - y - 20)) / 8);
      const auto wound = [&](int square) {
        const float light = shine + 0.2f * fx::wave(std::sqrt(float(square)) * 90);
        return behind_door(x, y, pen::scaled(vu::kRibbon, light));
      };
      spot->left_square = uint16_t(sq(x - kReels[0]) + sq(y - kReelY));
      spot->right_square = uint16_t(sq(x - kReels[1]) + sq(y - kReelY));
      spot->left = wound(spot->left_square);
      spot->right = wound(spot->right_square);
    }
}

void VuDeck::paint_display_(Pen &pen) const {
  pen.rect(kDisplayX, kDisplayY, kDisplayWide, kDisplayHigh, vu::kGlass);
  pen.rect(kDisplayX, kDisplayY, kDisplayWide, 1, vu::kGlassTop);
  pen.rect(kDisplayX, kDisplayY + kDisplayHigh - 1, kDisplayWide, 1, vu::kGlassBottom);
  pen.text("LEVEL", 108, 6, vu::kWords);
  pen.text("PEAK", 108, 20, vu::kWords);
  pen.text("20", 130, 13, vu::kFigures);
  pen.text("10", 142, 13, vu::kFigures);
  pen.text("5", 155, 13, vu::kFigures);
  pen.text("0", 172, 13, vu::kRedFigures);
  pen.text("3", 184, 13, vu::kRedFigures);
  for (int i = 0; i < kCells; i++)
    for (const int y : {kLevelY, kPeakY})
      draw_cell(pen, kBarX + i * 3, y, cell_color((float(i) + 0.5f) / kCells), 0.11f);
  pen.rect(kCounterX, kCounterY, 14, 9, vu::kCounter);
}

// ======================= a step =======================

void VuDeck::step(const VuEar &ear, uint64_t index) {
  const bool silent = ear.quiet > VuEar::kStop;
  run_ += ((silent ? 0.0f : 1.0f) - run_) * 0.14f;
  if (silent && run_ < 0.01f)
    run_ = 0;
  turn_ += 3.2f * run_;
  if (turn_ >= kTurns)
    turn_ -= kTurns;
  wound_ += 0.000018f * run_;
  if (wound_ >= 1)  // the end of the tape, after half an hour: the other side
    wound_ -= 1;
  count_ += 0.02f * run_;
  if (count_ >= 1000)
    count_ -= 1000;
  if (index % 3 == 2) {
    std::memmove(past_, past_ + 1, kPast - 1);
    past_[kPast - 1] = uint8_t(std::clamp(pen::round(ear.glow * kPastHigh), 1, kPastHigh));
  }
}

// ======================= a frame =======================

void VuDeck::draw_tape_(Pen &pen) const {
  const auto reach = [](float part) {  // the square of the radius of a reel that holds this part of the tape
    const float radius = 13 + 9 * std::sqrt(std::max(0.0f, part));
    return pen::ceil(radius * radius);
  };
  const int left = reach(1 - wound_), right = reach(wound_);
  const Spot *spot = spots_;
  for (int y = kInsideY; y < kInsideY + kInsideHigh; y++) {
    uint8_t *q = pen.row(y) + kInsideX * 3;
    for (int x = 0; x < kInsideWide; x++, q += 3, spot++) {
      if (spot->left_square <= 54)  // the reel itself
        continue;
      if (spot->left_square < left)
        Pen::write(q, spot->left);
      else if (spot->right_square < right)
        Pen::write(q, spot->right);
    }
  }
}

void VuDeck::draw_reel_(Pen &pen, int middle, float angle) const {
  const auto put = [&](float radius, float at, Rgb c) {
    const int x = pen::round(float(middle) + radius * fx::wave(at + 64));
    const int y = pen::round(kReelY + radius * fx::wave(at));
    pen.put(x, y, behind_door(x, y, c));
  };
  for (int tooth = 0; tooth < 6; tooth++)
    for (int i = 0; i < 4; i++)
      put(3.2f + 0.7f * float(i), angle + float(tooth) * 42.67f, vu::kReel);
  put(6, angle + 20, vu::kReelDot);
}

// The cells up to a level, and one alone at the mark.
void VuDeck::draw_bar_(Pen &pen, int y, float level, float mark) const {
  for (int i = 0; i < kCells; i++) {
    const float place = (float(i) + 0.5f) / kCells;
    const bool lit = level > place, marked = mark > place && mark <= place + 1.0f / kCells;
    if (!lit && !marked)
      continue;
    const int x = kBarX + i * 3;
    const Rgb c = cell_color(place);
    draw_cell(pen, x, y, c, lit ? 1.0f : 0.95f);
    pen.add(x, y - 1, c, 36);
    pen.add(x + 1, y - 1, c, 36);
    pen.add(x + 1, y + 4, c, 36);
  }
}

void VuDeck::draw_past_(Pen &pen) const {
  for (int i = 0; i < kPast; i++) {
    const float age = 0.65f * float(i) / kPast;
    const Rgb under = pen::scaled(vu::kPast, 0.35f + age * 0.55f);
    const int top = past_[i] - 1;
    for (int j = 0; j < top; j++)
      pen.put(kPastX + i, kPastBottom - j, under);
    pen.put(kPastX + i, kPastBottom - top, pen::scaled(vu::kPast, 0.35f + age));
  }
}

// Three figures on wheels: the last one rolls to the next, and takes the others along when it goes past 9.
void VuDeck::draw_counter_(Pen &pen) const {
  const int whole = int(count_);
  const float part = count_ - float(whole);
  const int roll = pen::round(fx::smoothstep(0.7f, 1.0f, part) * 7);
  const auto wheel = [&](int x, int figure, int up, Rgb c) {
    for (int i = 0; i < 2; i++, figure = (figure + 1) % 10) {
      const int cells = pen::kDigits[figure], top = kCounterY + 2 - up + i * 7;
      for (int j = 0; j < 5; j++)
        if (top + j > kCounterY && top + j < kCounterY + 8)
          for (int k = 0; k < 3; k++)
            if (cells >> (14 - j * 3 - k) & 1)
              pen.put(x + k, top + j, c);
    }
  };
  wheel(kCounterX + 1, whole / 100 % 10, whole % 100 == 99 ? roll : 0, vu::kDigit);
  wheel(kCounterX + 5, whole / 10 % 10, whole % 10 == 9 ? roll : 0, vu::kDigit);
  wheel(kCounterX + 9, whole % 10, roll, vu::kLastDigit);
}

void VuDeck::draw_key_(Pen &pen, int key, bool down) {
  const int left = 105 + key * 17, top = down ? 49 : 47, x = left + 7, y = top + 6;
  pen.rect(left, 46, 16, 15, vu::kKeyGap);
  pen.rect(left, top, 15, 60 - top, pen::scaled(vu::kKey, down ? 0.72f : 0.95f));
  pen.rect(left, top, 15, 1, vu::kKeyTop);
  pen.rect(left, 59, 15, 1, vu::kKeyFoot);
  // A triangle that points to the right, or to the left.
  const auto arrow = [&](int from, int half, bool right, Rgb c) {
    for (int j = -half; j <= half; j++) {
      const int length = half - std::abs(j);
      pen.span(right ? from : from - length, right ? from + length : from, y + j, c);
    }
  };
  switch (key) {
    case REC: pen.disc(float(x), float(y), 2.3f, vu::kRecord); break;
    case BACK: arrow(x + 3, 2, false, vu::kSign); arrow(x - 1, 2, false, vu::kSign); break;
    case PLAY: arrow(x - 1, 3, true, down ? vu::kPlaying : vu::kSign); break;
    case FORWARD: arrow(x - 3, 2, true, vu::kSign); arrow(x + 1, 2, true, vu::kSign); break;
    default: pen.rect(x - 2, y - 2, 5, 5, vu::kSign);
  }
}

void VuDeck::draw(Pen &pen, const VuEar &ear, float) {
  std::memcpy(pen.row(0), front_.data(), front_.size());
  draw_tape_(pen);
  for (int i = 0; i < 2; i++)
    draw_reel_(pen, kReels[i], turn_ * kReelPace[i]);
  draw_bar_(pen, kLevelY, ear.needle, -1);
  draw_bar_(pen, kPeakY, ear.glow, ear.high);
  draw_past_(pen);
  draw_counter_(pen);
  if (run_ > 0.5f)
    draw_key_(pen, PLAY, true);
  else if (ear.quiet > VuEar::kStop && ear.quiet < VuEar::kStop + 30)  // pressed for a second, as the tape stops
    draw_key_(pen, STOP, true);
  if (ear.over > 0)
    pen.glow(184, 23, 9, vu::kOverGlow, 0.4f);
}

// ======================= the snapshot =======================

void VuDeck::save(ByteWriter &out) const {
  out.u8(tape_).f32(run_).f32(turn_).f32(wound_).f32(count_).bytes(past_, kPast);
}

bool VuDeck::load(ByteReader &in) {
  const uint8_t tape = in.u8();
  const float run = in.f32(), turn = in.f32(), wound = in.f32(), count = in.f32();
  const uint8_t *past = in.bytes(kPast);
  if (!in.done() || tape >= vu::kTapeCount)
    return false;
  if (!(run >= 0 && run <= 1 && turn >= 0 && turn < kTurns && wound >= 0 && wound < 1 && count >= 0 && count < 1000))
    return false;  // not a number neither: it would reach an int
  for (int i = 0; i < kPast; i++)
    if (past[i] < 1 || past[i] > kPastHigh)
      return false;
  run_ = run;
  turn_ = turn;
  wound_ = wound;
  count_ = count;
  std::memcpy(past_, past, kPast);
  if (tape != tape_) {
    tape_ = tape;
    paint_();
  }
  return true;
}

}  // namespace megazillo
