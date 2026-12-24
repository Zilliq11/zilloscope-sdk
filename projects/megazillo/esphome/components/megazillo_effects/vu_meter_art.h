#pragma once
// What the vu_meter effect looks like: the finishes of its dials, their scale, the colours of its cassette deck and its
// tapes. No code of the meters here (vu_meter_dials.cpp, vu_meter_deck.cpp): change a colour, a word or a mark, and
// build. The build stops at a word that the 3 x 5 letters cannot write, or that is too long for its place. A finish
// added here also takes its name in the option `finish` (__init__.py).
#include <cstdint>

#include "pen.h"

namespace megazillo {
namespace vu {

using zilloscope::Rgb;

// Where the red begins on every scale, 0 (the quiet of the room) to 1 (a loud noise): above it the red lamp lights.
inline constexpr float kRed = 0.755f;

// ======================= the dials =======================

// What the front of the machine is made of: brushed metal, wood, or a dark glass with a sheen across it.
enum class Front : uint8_t { BRUSHED, WOOD, GLASS };

struct Finish {
  const char *name;  // as in the option `finish`
  // The face of a dial, away from its lamp and near it.
  Rgb low, high;
  // What is printed on it, its red zone, the needle.
  Rgb ink, red, hand;
  bool backlit;  // the print goes down with the lamp too
  // The front: its two colours, from one to the other along the grain, and its light at the top and at the bottom.
  Front front;
  Rgb dark, light;
  float top, bottom;
  Rgb edge;  // the two sides of a dial's frame that catch the light
  // The knob, its cap, the dots round it, its pointer; the lamp under it.
  Rgb knob, cap, dots, pointer, jewel;
};

inline constexpr Finish kFinishes[] = {
    // Cream faces lit by amber lamps, on brushed silver.
    {"cream",
     {196, 128, 58}, {255, 238, 190},
     {52, 28, 18}, {208, 40, 28}, {26, 14, 12}, false,
     Front::BRUSHED, {138, 140, 148}, {206, 208, 214}, 1.08f, 0.69f,
     {232, 232, 236},
     {214, 214, 220}, {190, 190, 198}, {40, 36, 36}, {230, 70, 40}, {255, 150, 50}},
    // Blue faces, white print and needles, behind a black glass.
    {"blue",
     {2, 24, 70}, {48, 164, 246},
     {214, 244, 255}, {255, 110, 120}, {255, 252, 240}, true,
     Front::GLASS, {8, 9, 14}, {22, 24, 32}, 1.0f, 1.0f,
     {74, 72, 78},
     {86, 86, 96}, {58, 58, 66}, {214, 244, 255}, {90, 255, 170}, {90, 255, 150}},
    // Pale green faces in walnut.
    {"green",
     {24, 62, 34}, {176, 236, 132},
     {12, 34, 18}, {190, 44, 26}, {10, 16, 10}, false,
     Front::WOOD, {58, 28, 14}, {140, 78, 38}, 1.0f, 1.0f,
     {74, 72, 78},
     {214, 214, 220}, {190, 190, 198}, {40, 36, 36}, {230, 70, 40}, {255, 90, 60}},
    // Almost black, amber print, red needles.
    {"night",
     {10, 8, 12}, {40, 28, 30},
     {255, 170, 80}, {255, 56, 40}, {255, 90, 50}, true,
     Front::BRUSHED, {26, 26, 30}, {44, 44, 50}, 1.0f, 1.0f,
     {74, 72, 78},
     {86, 86, 96}, {58, 58, 66}, {255, 170, 80}, {230, 70, 40}, {255, 60, 50}},
};
inline constexpr int kFinishCount = int(sizeof(kFinishes) / sizeof(kFinishes[0]));

// The marks of the scale: the figure in decibels ("" for a mark without one), its place from 0 to 1.
struct Mark {
  const char *figure;
  float place;
};
inline constexpr Mark kMarks[] = {{"20", 0.03f}, {"10", 0.24f}, {"", 0.36f}, {"5", 0.46f},  {"", 0.575f},
                                  {"", 0.69f},   {"0", kRed},   {"", 0.82f}, {"", 0.89f}, {"3", 0.965f}};

// The words of the two dials.
inline constexpr const char *kLevelWord = "VU", *kPeakWord = "PEAK";

inline constexpr Rgb kFrame{18, 16, 18};                         // the two dark sides of a dial's frame
inline constexpr Rgb kHub{20, 18, 22}, kHubRim{70, 66, 70};      // where the needle turns
inline constexpr Rgb kLampOn{255, 90, 70}, kLampOnTop{255, 230, 210}, kLampGlow{255, 40, 30};  // the red lamp
inline constexpr Rgb kLampOff{70, 14, 12}, kLampOffTop{130, 50, 44};
inline constexpr Rgb kKnobShadow{12, 11, 14}, kJewelFrame{14, 13, 16};
inline constexpr Rgb kScrew{90, 88, 92}, kScrewLight{160, 158, 160}, kScrewDark{60, 58, 62};

// ======================= the cassette deck =======================

struct Tape {
  const char *name;  // 16 letters at most
  Rgb shell, label, pen;
};
inline constexpr Tape kTapes[] = {
    {"SUMMER MIX", {232, 226, 210}, {250, 130, 70}, {40, 40, 110}},   // ivory and orange
    {"ROAD TRIP", {46, 48, 58}, {96, 196, 210}, {20, 30, 60}},        // black and turquoise
    {"SLOW SONGS", {120, 60, 92}, {250, 214, 226}, {120, 30, 70}},    // plum and pink
    {"PARTY 2", {60, 84, 60}, {250, 226, 110}, {60, 40, 20}},         // bottle green and yellow
};
inline constexpr int kTapeCount = int(sizeof(kTapes) / sizeof(kTapes[0]));

inline constexpr Rgb kDeckDark{44, 46, 54}, kDeckLight{70, 72, 82};  // the front, along its grain
inline constexpr Rgb kDoorFrame{10, 10, 14}, kDoor{24, 24, 30};      // what the cassette sits in
inline constexpr Rgb kPaper{250, 246, 234}, kSide{210, 40, 40};      // where the name is written, the side
inline constexpr Rgb kInside{16, 12, 14}, kRibbon{92, 58, 40};       // the window of the cassette, the tape in it
inline constexpr Rgb kHole{20, 18, 22}, kCassetteScrew{110, 106, 104};
inline constexpr Rgb kReel{236, 234, 226}, kAxle{120, 118, 122}, kReelDot{214, 60, 50};

inline constexpr Rgb kGlass{8, 10, 12}, kGlassTop{30, 30, 36}, kGlassBottom{96, 98, 108};  // the display
inline constexpr Rgb kWords{120, 220, 210}, kFigures{90, 130, 130}, kRedFigures{230, 90, 70};
inline constexpr Rgb kGreenBar{70, 240, 170}, kYellowBar{255, 214, 70}, kRedBar{255, 66, 50};
inline constexpr float kYellow = 0.6f;  // where the bars turn yellow; red from kRed
inline constexpr Rgb kPast{90, 230, 220}, kOverGlow{255, 50, 40};
inline constexpr Rgb kCounter{2, 2, 4}, kDigit{236, 236, 240}, kLastDigit{255, 130, 90};

inline constexpr Rgb kKeyGap{12, 12, 16}, kKey{176, 178, 188}, kKeyTop{232, 232, 238}, kKeyFoot{92, 92, 102};
inline constexpr Rgb kSign{40, 40, 48}, kRecord{206, 40, 36}, kPlaying{30, 150, 70};

// ======================= what the build checks =======================

constexpr bool word_fits(const char *word, int longest) {
  int n = 0;
  for (; word[n]; n++)
    if (word[n] != ' ' && !pen::letter(word[n]))
      return false;
  return n <= longest;
}
constexpr bool tapes_fit() {
  for (const Tape &tape : kTapes)
    if (!word_fits(tape.name, 16))
      return false;
  return true;
}
constexpr bool marks_fit() {
  for (const Mark &mark : kMarks)
    if (!word_fits(mark.figure, 2) || !(mark.place >= 0 && mark.place <= 1))
      return false;
  return true;
}
static_assert(tapes_fit(), "kTapes: a name longer than 16 letters, or with something else than capitals and digits");
static_assert(marks_fit(), "kMarks: a figure longer than 2 digits, or a place that is not from 0 to 1");
static_assert(word_fits(kLevelWord, 4) && word_fits(kPeakWord, 8), "the word of a dial: too long, or not in capitals");

}  // namespace vu
}  // namespace megazillo
