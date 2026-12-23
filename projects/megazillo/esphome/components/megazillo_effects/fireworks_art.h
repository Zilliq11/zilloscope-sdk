#pragma once
// What the fireworks effect sends up (fireworks.cpp): the colours, the kinds of shells, and the letters made of sparks.
// No code here: change a number, a colour or a letter, and build. The build stops when something does not fit.
// Times are in steps of 33 ms (30 steps: a second), sizes in pixels.
#include "drawing.h"

namespace megazillo {
namespace fireworks {

using zilloscope::Rgb;

// ======================= the colours =======================

inline constexpr Rgb kRed(255, 60, 50);
inline constexpr Rgb kGold(255, 176, 70);
inline constexpr Rgb kGreen(70, 255, 110);
inline constexpr Rgb kBlue(80, 130, 255);
inline constexpr Rgb kPink(255, 90, 190);
inline constexpr Rgb kCyan(70, 230, 255);
inline constexpr Rgb kViolet(180, 90, 255);
inline constexpr Rgb kLemon(255, 240, 110);
inline constexpr Rgb kOrange(255, 128, 40);  // the tail of a shell that goes up
inline constexpr Rgb kWhite(255, 250, 235);  // every spark, for a moment, when its shell opens
inline constexpr Rgb kEmber(150, 44, 10);    // gold that goes out

// The two colours of a shell: its sparks go from the first to the second as they age. A shell in two parts (the ring,
// saturn) keeps the first for one and the second for the other.
struct Colors {
  Rgb first, second;
};

// Most kinds draw a pair among these.
inline constexpr Colors kPairs[] = {
    {kRed, kGold},    {kGreen, kLemon},  {kBlue, kWhite}, {kPink, kCyan},   {kViolet, kLemon},
    {kCyan, kPink},   {kOrange, kBlue},  {kWhite, kRed},  {kGold, kGreen},  {kLemon, kViolet},
};
// The willow and the palm.
inline constexpr Colors kEmbers[] = {{kGold, kEmber}};
// The heart: red two times out of three.
inline constexpr Colors kLoves[] = {{kPink, kPink}, {kRed, kPink}, {kRed, kPink}};
inline constexpr Colors kSmiles[] = {{kLemon, kLemon}};
// The salute.
inline constexpr Colors kFlashes[] = {{kWhite, kWhite}};

// ======================= the shells =======================

// Their names, in the order of kKinds. All but the salute are drawn in turn, like cards from a pack.
enum KindName : uint8_t {
  PEONY,
  CHRYSANTHEMUM,
  RING,
  SATURN,
  HEART,
  STAR,
  PALM,
  CROSS,
  CRACKLE,
  STROBE,
  SPIRAL,
  WILLOW,
  SMILE,
  SALUTE,
  kKindCount
};

struct Kind {
  int16_t sparks;       // how many
  int16_t part;         // how many of them make its first part: the outer ring, the ball of saturn, the face; or 0
  int16_t life;         // of a spark (each has its own, 0.8 to 1.05 times that)
  int16_t trail;        // points drawn behind a spark, half as many again in a close-up
  int16_t gap;          // steps between two of these points: a longer trail, but dotted
  float sink;           // how much the sparks fall: 0 not at all, 1 for a heavy one
  float size;           // from the middle to the farthest sparks (a close-up makes it 1.75 times larger)
  const Colors *colors;  // its colours are drawn among these
  int16_t color_count;
};

template<size_t N>
constexpr Kind kind(int sparks, int part, int life, int trail, int gap, float sink, float size,
                    const Colors (&colors)[N]) {
  return {int16_t(sparks), int16_t(part), int16_t(life), int16_t(trail), int16_t(gap), sink, size, colors, int16_t(N)};
}

// The points to draw at each step are what costs: sparks x (trail + 1). The test (tests/fireworks_show_test.cpp) says
// when a show has too many of them for the display.
inline constexpr Kind kKinds[kKindCount] = {
    // sparks, part, life, trail, gap, sink, size, colours
    kind(110, 0, 62, 2, 1, 1.0f, 17, kPairs),    // peony: a plain ball, the classic one
    kind(78, 0, 76, 8, 2, 0.9f, 19, kPairs),     // chrysanthemum: a ball whose sparks leave trails
    kind(76, 54, 64, 3, 2, 0.9f, 18, kPairs),    // ring: a leaning ring around a small circle
    kind(116, 70, 66, 2, 1, 0.9f, 18, kPairs),   // saturn: a ball and its leaning ring
    kind(64, 0, 78, 3, 2, 0.55f, 14, kLoves),    // heart
    kind(80, 0, 74, 3, 2, 0.55f, 16, kPairs),    // star: the outline of a star with five points
    kind(13, 0, 84, 14, 2, 1.25f, 20, kEmbers),  // palm: a few thick branches that bend
    kind(18, 0, 74, 5, 2, 0.8f, 18, kPairs),     // cross: each spark splits in four
    kind(84, 0, 82, 2, 2, 0.9f, 17, kPairs),     // crackle: a ball that ends in little white flashes
    kind(64, 0, 118, 0, 1, 0.6f, 18, kPairs),    // strobe: white sparks that blink for a long time
    kind(80, 0, 70, 4, 2, 0.8f, 17, kPairs),     // spiral: a galaxy with four arms
    kind(64, 0, 138, 14, 3, 0.95f, 21, kEmbers),  // willow: long golden trails that hang and fall, the end of the show
    kind(76, 48, 80, 1, 2, 0.5f, 14, kSmiles),   // smile: a face (48 sparks), two eyes (8) and a mouth (the others)
    kind(26, 0, 16, 0, 1, 0.0f, 7, kFlashes),    // salute: a bang, a flash and nothing more
};

// The kinds of the last volley, that open one over the other.
inline constexpr KindName kVolley[] = {PEONY, CHRYSANTHEMUM, CRACKLE, RING, SATURN, CROSS};

// The three fountains by the river, from left to right; they swap colours as they go.
inline constexpr Rgb kFountains[3] = {kGold, kCyan, kPink};

// ======================= the new year =======================

// The countdown, a colour per digit, and the column of its middle.
inline constexpr char kCountdown[] = "54321";
inline constexpr Rgb kCountdownColors[5] = {kGold, kGold, kOrange, kOrange, kRed};
inline constexpr int kCountdownMiddle = 96;

// The wishes: words of the letters below, side by side, each with the column of its middle (a letter takes 12 columns).
struct Word {
  const char *text;
  int middle;
  Rgb color;
};
inline constexpr Word kWishes[] = {{"HAPPY", 36, kGold}, {"NEW", 96, kWhite}, {"YEAR", 150, kGold}};

// The letters and the digits, 5 x 7, a spark per '#'.
struct Letter {
  char key;
  const char *rows[7];
};
inline constexpr Letter kLetters[] = {
    {'H',
     {"#...#",
      "#...#",
      "#...#",
      "#####",
      "#...#",
      "#...#",
      "#...#"}},
    {'A',
     {".###.",
      "#...#",
      "#...#",
      "#####",
      "#...#",
      "#...#",
      "#...#"}},
    {'P',
     {"####.",
      "#...#",
      "#...#",
      "####.",
      "#....",
      "#....",
      "#...."}},
    {'Y',
     {"#...#",
      "#...#",
      ".#.#.",
      "..#..",
      "..#..",
      "..#..",
      "..#.."}},
    {'N',
     {"#...#",
      "##..#",
      "#.#.#",
      "#.#.#",
      "#..##",
      "#...#",
      "#...#"}},
    {'E',
     {"#####",
      "#....",
      "#....",
      "####.",
      "#....",
      "#....",
      "#####"}},
    {'W',
     {"#...#",
      "#...#",
      "#...#",
      "#.#.#",
      "#.#.#",
      "##.##",
      "#...#"}},
    {'R',
     {"####.",
      "#...#",
      "#...#",
      "####.",
      "#.#..",
      "#..#.",
      "#...#"}},
    {'1',
     {"..#..",
      ".##..",
      "..#..",
      "..#..",
      "..#..",
      "..#..",
      ".###."}},
    {'2',
     {".###.",
      "#...#",
      "....#",
      "..##.",
      ".#...",
      "#....",
      "#####"}},
    {'3',
     {"####.",
      "....#",
      "....#",
      ".###.",
      "....#",
      "....#",
      "####."}},
    {'4',
     {"...#.",
      "..##.",
      ".#.#.",
      "#..#.",
      "#####",
      "...#.",
      "...#."}},
    {'5',
     {"#####",
      "#....",
      "####.",
      "....#",
      "....#",
      "#...#",
      ".###."}},
};

// ---- what the build checks ----

constexpr bool letters_fit() {
  for (const Letter &letter : kLetters)
    for (const char *row : letter.rows) {
      if (row_length(row) != 5)
        return false;
      for (const char *p = row; *p; p++)
        if (*p != '#' && *p != '.')
          return false;
    }
  return true;
}
static_assert(letters_fit(), "kLetters: a row that is not 5 long, or a sign that is neither '#' nor '.'");

constexpr bool spelled(const char *text) {
  for (; *text; text++) {
    bool known = false;
    for (const Letter &letter : kLetters)
      known = known || letter.key == *text;
    if (!known)
      return false;
  }
  return true;
}
constexpr bool wishes_spelled() {
  for (const Word &word : kWishes)
    if (!spelled(word.text))
      return false;
  return true;
}
static_assert(spelled(kCountdown) && wishes_spelled(), "a countdown or a wish with a letter that kLetters lacks");
static_assert(row_length(kCountdown) == 5, "kCountdown: five digits, one per colour of kCountdownColors");

constexpr bool kinds_fit() {
  for (const Kind &kind : kKinds)
    if (kind.sparks < 1 || kind.part < 0 || kind.part >= kind.sparks || kind.life < 1 || kind.life > 150 ||
        kind.trail < 0 || kind.trail > 20 || kind.gap < 1 || !(kind.size > 0 && kind.size <= 32) ||
        !(kind.sink >= 0 && kind.sink <= 4))
      return false;
  return kKinds[RING].part > 0 && kKinds[SATURN].part > 0 && kKinds[SMILE].part > 0 &&
         kKinds[SMILE].sparks > kKinds[SMILE].part + 9;
}
static_assert(kinds_fit(), "kKinds: a shell without sparks, a first part as large as the shell, a life over 150 steps, "
                           "a trail over 20 points, a gap of 0, a size over 32 or a fall that is not from 0 to 4");

}  // namespace fireworks
}  // namespace megazillo
