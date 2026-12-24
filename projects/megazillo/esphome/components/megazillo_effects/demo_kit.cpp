#include "../zilloscope_fx/hot.h"  // first: -O2 in a -Os firmware
#include "demo_kit.h"

#include <cmath>

namespace megazillo {
namespace demo {

using namespace zilloscope;

namespace {

// A letter at twice its size, its stairs smoothed: a corner of a pixel takes the colour of the two pixels it touches
// when they are the same, and the two opposite ones are not.
constexpr Fine smooth_letter(const Letter &letter) {
  Fine fine{};
  const auto at = [&letter](int x, int y) {
    return x >= 0 && y >= 0 && x < kFine / 2 && y < kFine / 2 && letter.rows[y][x] == 'X';
  };
  for (int y = 0; y < kFine / 2; y++)
    for (int x = 0; x < kFine / 2; x++) {
      const bool here = at(x, y), up = at(x, y - 1), left = at(x - 1, y), right = at(x + 1, y), down = at(x, y + 1);
      const bool corner[4] = {left == up && up != right && left != down ? left : here,
                              up == right && up != left && right != down ? right : here,
                              left == down && left != up && down != right ? left : here,
                              down == right && left != down && up != right ? right : here};
      for (int i = 0; i < 4; i++)
        if (corner[i])
          fine.rows[y * 2 + i / 2] = uint16_t(fine.rows[y * 2 + i / 2] | 1 << (kFine - 1 - (x * 2 + i % 2)));
    }
  return fine;
}

struct Alphabet {
  Fine letters[kLetterCount];
  int8_t of[128];
};
constexpr Alphabet make_alphabet() {
  Alphabet alphabet{};
  for (int8_t &letter : alphabet.of)
    letter = -1;
  for (int i = 0; i < kLetterCount; i++) {
    alphabet.letters[i] = smooth_letter(kLetters[i]);
    alphabet.of[uint8_t(kLetters[i].sign) & 127] = int8_t(i);
  }
  return alphabet;
}
constexpr Alphabet kAlphabet = make_alphabet();

constexpr int kGap = 3;  // blanks between the end of the words and their return

}  // namespace

// ======================= the tables of the chapters =======================

void Style::prepare(int chapter, int before) {
  const int count = pieces(chapter);
  if (count == 0)
    return;
  Made &made = made_[place(chapter)];
  if (made.chapter != chapter)
    made = {chapter, 0};
  // From the 30th step of the chapter before to its 270th
  const int wanted = before >= kSteps ? count : std::clamp((before - 30) * count / 240, 0, count);
  for (; made.pieces < wanted; made.pieces++)
    make(chapter, made.pieces);
}

// ======================= colours =======================

Rgb hue(float h, float s, float v) {
  h = fx::wrapf(h, 1) * 6;
  const int part = std::min(5, int(h));
  const float f = h - float(part), most = v * 255;
  const uint8_t top = fx::channel(most), low = fx::channel(most * (1 - s));
  const uint8_t falls = fx::channel(most * (1 - f * s)), rises = fx::channel(most * (1 - (1 - f) * s));
  switch (part) {
    case 0: return {top, rises, low};
    case 1: return {falls, top, low};
    case 2: return {low, top, rises};
    case 3: return {low, falls, top};
    case 4: return {rises, low, top};
    default: return {top, low, falls};
  }
}

void fill_shade(Pen &pen, const Shade &shade, int top, int bottom) {
  for (int y = top; y < bottom; y++)
    pen.span(0, kWidth - 1, y, pen::mixed(shade.from, shade.to, float(y - top) / float(bottom - top)));
}

// ======================= space =======================

Turn::Turn(float upright, float across, float sight) {
  const float su = wave(upright), cu = cosine(upright), sa = wave(across), ca = cosine(across);
  const float ss = wave(sight), cs = cosine(sight);
  // Where each of the three turns takes the three axes, one after the other.
  const Point after[2] = {{cu, 0, su}, {su * sa, ca, -cu * sa}};
  row_[0] = {after[0].x * cs - after[1].x * ss, -after[1].y * ss, after[0].z * cs - after[1].z * ss};
  row_[1] = {after[0].x * ss + after[1].x * cs, after[1].y * cs, after[0].z * ss + after[1].z * cs};
  row_[2] = {-su * ca, sa, cu * ca};
}

float angle_of(float y, float x) {
  const float side = std::fabs(y), least = std::min(side, x), most = std::max(side, x);
  if (!(most > 0))
    return 0;
  const float t = least / most, s = t * t;
  float a = t * (0.9998660f + s * (-0.3302995f + s * (0.1801410f + s * (-0.0851330f + s * 0.0208351f)))) * fx::kUnits;
  if (side > x)
    a = kQuarter - a;
  return y < 0 ? -a : a;
}

// ======================= letters =======================

int letter_of(char sign) { return uint8_t(sign) < 128 ? kAlphabet.of[uint8_t(sign)] : -1; }

const Fine &fine_letter(int letter) { return kAlphabet.letters[letter]; }

std::string words_of(const std::string &text) {
  std::string words;
  words.reserve(text.size() + kGap);
  for (const char c : text) {
    if ((uint8_t(c) & 0xC0) == 0x80)
      continue;  // the rest of a sign of several bytes
    const char sign = c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
    words += letter_of(sign) >= 0 ? sign : ' ';
  }
  words.append(kGap, ' ');
  return words;
}

}  // namespace demo
}  // namespace megazillo
