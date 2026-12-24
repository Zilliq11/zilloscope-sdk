#pragma once
// A song of the fretboard effect (fretboard.h), without any drawing: its notes, who strikes them and who misses them,
// the score. It is made up from the seed and its number when it begins, and never changes after: a frame only reads it.
// Notes are in quarters of a step of 33 ms, all whole.
#include <cstdint>

namespace megazillo {
namespace fretboard {

class Song {
 public:
  static constexpr int kSteps = 1515;    // how long a song lasts, its title and its result included
  static constexpr int kFirst = 100;     // its first beat
  static constexpr int kCurtain = 1370;  // no note after this step
  static constexpr int kMost = 140;      // notes
  static constexpr int kLanes = 5;
  static constexpr int kCalls = 3;

  enum Kind : uint8_t { RIFF, VERSE, CHORUS, SOLO };
  struct Section {
    Kind kind;
    int16_t from, to;  // steps
  };
  struct Note {
    int16_t at, lasts;  // quarters of a step; lasts: 0 for a short one
    uint8_t lanes;      // a bit each
    uint8_t times;      // the multiplier, this note counted
    bool missed, star;
    int16_t streak;     // notes struck since the last one missed, this one counted
    int32_t score;
  };
  // A button at some time.
  struct Button {
    bool pressed{false};  // a little before the note, and after it
    bool held{false};     // under a long note
    int since{kLongAgo};  // the last note struck, in quarters
  };
  static constexpr int kLongAgo = 9999;

  void write(uint32_t seed, uint32_t number);

  int beat() const { return beat_; }  // steps
  int end() const { return end_; }    // the step of the last note
  int result() const { return end_ + 3 * beat_ + 14; }  // the step when the result comes
  int count() const { return count_; }
  const Note &note(int i) const { return notes_[i]; }
  int sections() const { return sections_; }
  const Section &section(int i) const { return section_[i]; }
  // The whole of one chorus.
  bool power(int step) const { return step >= power_from_ && step < power_to_; }

  int percent() const { return percent_; }
  int best() const { return best_; }
  int32_t score() const { return notes_[count_ - 1].score; }
  int stars() const;  // 1 to 5

  // The last note begun, -1 before the first one.
  int last(int quarter) const;
  // How the crowd likes it, 0 to 1, after note i.
  float mood(int i) const;
  // The first note of the song that ends a streak of 25, 50, 100; -1 when there is none.
  int call(int i) const { return calls_[i]; }
  void buttons(int quarter, Button (&out)[kLanes]) const;

 private:
  void add_(int at, int lasts, int lanes, bool star);

  int beat_{13}, end_{kFirst}, power_from_{0}, power_to_{0};
  int count_{0}, sections_{0}, percent_{0}, best_{0};
  int16_t calls_[kCalls]{};
  Section section_[6]{};
  Note notes_[kMost]{};
};

}  // namespace fretboard
}  // namespace megazillo
