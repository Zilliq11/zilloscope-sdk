// Megazillo's fretboard (megazillo_effects/fretboard.h), its neck upright and along the display. Its songs: the notes
// in order, no lane struck while it is held, nothing after the curtain, a score that only grows, the power in a chorus;
// the three stages in turn, or the one it is told; what the neck hides is never seen, the long neck moves by two whole
// pixels at every step; every word can be written and has room; a frame is the same alone as after all the others,
// after years too (a mirror that joins late has only the time and the seed); every option counts.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/fretboard.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/fretboard_neck.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/pen.h"

using megazillo::FretboardEffect;
using megazillo::kTour;
using megazillo::Pen;
using megazillo::fretboard::Cover;
using megazillo::fretboard::kPlaces;
using megazillo::fretboard::kTitles;
using megazillo::fretboard::LongNeck;
using megazillo::fretboard::Now;
using megazillo::fretboard::Place;
using megazillo::fretboard::Song;
using megazillo::fretboard::Stage;
using megazillo::fretboard::SteepNeck;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261224;
constexpr uint64_t kStep = 33, kDay = 86400000, kYears = 3650 * kDay;
const char *const kPlaceNames[kPlaces] = {"club", "arena", "festival"};

int failures = 0, frames = 0, songs = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

std::string text(const Params &params) {
  std::string out;
  for (const auto &param : params)
    out += param.first + ": " + param.second + ", ";
  return out;
}

// ======================= the songs =======================

void song_is_sound(const Song &song, const std::string &name) {
  const int count = song.count(), curtain = Song::kCurtain * 4;
  check(count > 60 && count < Song::kMost, name + "it has " + std::to_string(count) + " notes");
  int held_until[Song::kLanes] = {}, streak = 0, best = 0, struck = 0, calls = 0;
  for (int i = 0; i < count; i++) {
    const Song::Note &note = song.note(i);
    const std::string here = name + "note " + std::to_string(i) + ": ";
    check(i ? note.at > song.note(i - 1).at : note.at == Song::kFirst * 4, here + "not in order");
    check(note.lanes && note.lanes < 1 << Song::kLanes, here + "no lane");
    check(note.lasts >= 0 && note.at + note.lasts <= curtain, here + "after the curtain");
    for (int lane = 0; lane < Song::kLanes; lane++) {
      if (!(note.lanes >> lane & 1))
        continue;
      check(note.at >= held_until[lane], here + "struck while its lane is held");
      held_until[lane] = note.at + note.lasts;
    }
    streak = note.missed ? 0 : streak + 1;
    struck += !note.missed;
    best = std::max(best, streak);
    const bool power = song.power(note.at / 4);
    const int32_t before = i ? song.note(i - 1).score : 0;
    check(note.streak == streak, here + "another streak");
    check(note.times == std::min(4, 1 + streak / 8) * (power ? 2 : 1), here + "another multiplier");
    check(note.missed ? note.score == before : note.score > before, here + "the score does not grow as it should");
    if (calls < Song::kCalls && streak == (25 << calls))
      check(song.call(calls++) == i, here + "a call is missing");
  }
  for (; calls < Song::kCalls; calls++)
    check(song.call(calls) < 0, name + "a call for a streak that never comes");
  const Song::Note &last = song.note(count - 1);
  check(!last.missed && last.at == song.end() * 4, name + "it does not end on its last note");
  check(song.score() == last.score && last.score > 0 && last.score <= 999999, name + "its score has no room");
  check(song.best() == best && song.percent() >= 100 * struck / count && song.percent() <= 100,
        name + "another result");
  check(song.stars() >= 1 && song.stars() <= 5, name + "its stars");
  // Its last chord is over when the result comes; its figures, 50 steps later, stay for three seconds before the dark
  check(song.result() * 4 > last.at + last.lasts && song.result() + 50 + 90 < Song::kSteps - 10, name + "its result");

  // One section after the other, the power for the whole of one chorus
  int powers = 0, at = Song::kFirst;
  for (int i = 0; i < song.sections(); i++) {
    const Song::Section &section = song.section(i);
    check(section.from == at && section.to > at, name + "a hole between two sections");
    at = section.to;
    int steps = 0;
    for (int step = section.from; step < section.to; step++)
      steps += song.power(step);
    check(!steps || (steps == section.to - section.from && section.kind == Song::CHORUS),
          name + "the power out of a chorus");
    powers += steps > 0;
  }
  check(at == song.end() && powers == 1, name + std::to_string(powers) + " times the power");
  check(!song.power(Song::kFirst - 1) && !song.power(song.end()), name + "the power out of the song");
}

void all_songs() {
  int notes = 0, missed = 0, stars = 0, kinds = 0;
  Song song, again;
  for (uint32_t seed = 1; seed <= 500; seed++)
    for (uint32_t number = 0; number < 6; number++, songs++) {
      const std::string name = "seed " + std::to_string(seed) + ", song " + std::to_string(number) + ", ";
      song.write(seed * 2654435761u, number);
      song_is_sound(song, name);
      notes += song.count();
      stars |= 1 << song.stars();
      for (int i = 0; i < song.count(); i++)
        missed += song.note(i).missed;
      for (int i = 0; i < song.sections(); i++)
        kinds |= 1 << song.section(i).kind;
      // Written over another one, it is the same
      again.write(seed * 2654435761u, number);
      check(again.count() == song.count() && again.score() == song.score() && again.end() == song.end(),
            name + "another song the second time");
      if (seed > 20)
        continue;
      for (int quarter = 0, last = -1; quarter < Song::kSteps * 4; quarter++) {
        while (last + 1 < song.count() && song.note(last + 1).at <= quarter)
          last++;
        check(song.last(quarter) == last, name + "another last note");
      }
    }
  check(missed * 50 > notes && missed * 20 < notes,
        std::to_string(missed) + " notes missed of " + std::to_string(notes));
  check(kinds == 15, "a kind of section that never comes");
  check(stars & 1 << 5 && stars & ~(1 << 5), "always as many stars");
}

// A button is held for as long as its note, and the last note struck is the one it says.
void buttons() {
  Song song;
  for (uint32_t number = 0; number < 12; number++) {
    song.write(kSeed, number);
    for (int quarter = 0; quarter < Song::kSteps * 4; quarter++) {
      Song::Button seen[Song::kLanes];
      song.buttons(quarter, seen);
      for (int lane = 0; lane < Song::kLanes; lane++) {
        int since = Song::kLongAgo;
        bool held = false, pressed = false;
        for (int i = 0; i < song.count(); i++) {
          const Song::Note &note = song.note(i);
          if (note.missed || !(note.lanes >> lane & 1))
            continue;
          const int ago = quarter - note.at;
          pressed |= ago >= -8 && ago < 16;
          if (ago >= 0)
            since = std::min(since, ago), held |= ago < note.lasts;
        }
        const std::string when = "button " + std::to_string(lane) + " at quarter " + std::to_string(quarter);
        check(seen[lane].held == held && seen[lane].pressed == (pressed || held), when + ": held or pressed");
        check(since >= 36 ? seen[lane].since >= 36 : seen[lane].since == since, when + ": another note");
      }
    }
  }
}

// ======================= the words =======================

void words() {
  const auto fits = [](const std::string &line, int scale) {
    for (const char c : line)
      check(c == ' ' || megazillo::pen::letter(c), "the pen has no " + std::string(1, c) + " for " + line);
    check(Pen::text_width(line.c_str(), scale) <= kWidth - 2, line + ": no room for it");
  };
  for (const auto &title : kTitles) {
    fits(title.song, 2);
    fits(std::string(megazillo::fretboard::kPlayedBy) + title.band, 1);
  }
  fits(megazillo::fretboard::kCheer, 2);
  fits(std::string("100") + megazillo::fretboard::kStreak, 1);
  fits(std::string("100") + megazillo::fretboard::kBest + "140", 1);
}

// ======================= the effect =======================

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{kWidth, kHeight};
  Rng rng;
  FretboardEffect effect;
  explicit Player(const Params &params, uint32_t seed = kSeed, int before = 0x5A) : rng(seed), effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  void draw(uint64_t now) { effect.render(canvas, now, uint32_t(kStep), rng); }
  std::vector<uint8_t> frame() { return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes); }
};

std::vector<uint8_t> alone(const Params &params, uint64_t now) {
  Player player(params, kSeed, 0xFF);
  player.draw(now);
  return player.frame();
}

void tours() {
  int firsts = 0;
  for (uint32_t seed = 1; seed < 60; seed++) {
    Player player({}, seed);
    int seen = 0, last = -1;
    for (uint64_t number = 0; number < 6; number++) {
      player.draw((number * Song::kSteps + 200) * kStep);
      const int place = player.effect.place();
      check(place != last, "twice the same stage");
      check(place >= 0 && place < kPlaces, "no such stage");
      if (number < kPlaces)
        seen |= 1 << place;
      if (!number)
        firsts |= 1 << place;
      last = place;
    }
    check(seen == (1 << kPlaces) - 1, "a stage that never comes");
  }
  check(firsts == (1 << kPlaces) - 1, "the same stage always comes first");
  for (int place = 0; place < kPlaces; place++) {
    Player player({{"stage", kPlaceNames[place]}});
    for (uint64_t number = 0; number < 5; number++) {
      player.draw((number * Song::kSteps + 200) * kStep);
      check(player.effect.place() == place, std::string(kPlaceNames[place]) + " does not stay");
    }
  }
}

// Every wall is painted long before its song, a little at every step.
void in_time() {
  for (const char *orientation : {"vertical", "horizontal"}) {
    Player player({{"orientation", orientation}});
    int step = 0;
    for (; step < 300 && !player.effect.stage().ready(); step++)
      player.draw(uint64_t(step) * kStep);
    check(player.effect.stage().ready() && step > 20,
          std::string(orientation) + ": the walls take " + std::to_string(step) + " steps");
  }
}

// What the neck covers is drawn by nobody else, and nobody sees the difference.
template<typename Neck> void hidden(int rows, const char *name) {
  Neck neck;
  Song song;
  song.write(kSeed, 2);
  Stage saving, whole;
  saving.start(neck.cover(), rows, kTour);
  whole.start(Cover(), kHeight, kTour);
  Canvas one(kWidth, kHeight), other(kWidth, kHeight);
  for (int step = 0; step < Song::kSteps; step += 7) {
    Now now{step, step * 4, float(step - Song::kFirst) / float(song.beat()), 0, 0, true, song.power(step)};
    now.part = now.beat - zilloscope::fx::floor(now.beat);
    now.pulse = (1 - now.part) * (1 - now.part);
    int i = 0;
    for (Stage *stage : {&saving, &whole}) {
      Canvas &canvas = i++ ? other : one;
      std::memset(canvas.data(), i * 100, kBytes);
      Pen pen(canvas.data());
      stage->draw_back(pen, Place(step % kPlaces), now, rows == kHeight ? 48 : 30);
      stage->draw_crowd(pen, rows == kHeight ? 53 : 26, now, true);
      neck.draw(pen, song, now);
    }
    frames++;
    check(!std::memcmp(one.data(), other.data(), kBytes),
          std::string(name) + ": the neck lets something through, step " + std::to_string(step));
  }
}

// The long neck and its notes: two pixels to the left at every step, exactly. Away from the buttons, where nothing
// wavers under a long note nor twinkles.
void slides() {
  constexpr int kFrom = 60;
  Player player({{"orientation", "horizontal"}, {"hud", "false"}});
  player.draw(0);
  const Song &song = player.effect.song();
  int compared = 0;
  for (const int k : {0, 2}) {
    std::vector<uint8_t> last;
    for (int step = song.section(k).from; step < song.section(k).to - 90; step++) {
      player.draw(uint64_t(step) * kStep);
      std::vector<uint8_t> frame = player.frame();
      Song::Button seen[Song::kLanes];
      song.buttons(step * 4, seen);
      if (std::any_of(std::begin(seen), std::end(seen), [](const Song::Button &button) { return button.held; }))
        frame.clear();
      if (!last.empty() && !frame.empty()) {
        compared++;
        for (int y = LongNeck::kTop; y < kHeight; y++)
          check(!std::memcmp(&last[size_t(y * kWidth + kFrom + 2) * 3], &frame[size_t(y * kWidth + kFrom) * 3],
                             size_t(kWidth - kFrom - 2) * 3),
                "the long neck does not move by two pixels at step " + std::to_string(step) + ", row " +
                    std::to_string(y));
      }
      last = frame;
    }
  }
  check(compared > 120, "the long neck was compared " + std::to_string(compared) + " times only");
}

// ======================= the frames =======================

void compare(const Params &params, Player &player, uint64_t now) {
  frames++;
  check(player.frame() == alone(params, now),
        text(params) + "not the same frame alone, at " + std::to_string(now) + " ms");
}

// Frames far from each other: each one alone, and after the others.
void stateless(const Params &params, int count) {
  Player player(params);
  for (const uint64_t from : {uint64_t(0), kDay, 24 * kDay, kYears})
    for (int i = 0; i < count; i++) {
      const uint64_t now = (from / kStep + uint64_t(i) * 113) * kStep;
      player.draw(now);
      compare(params, player, now);
    }
}

// Every step in turn over a song, then into the next one.
void played(const Params &params) {
  Player player(params);
  for (int at = 0; at < Song::kSteps + 60; at++) {
    player.draw(uint64_t(at) * kStep);
    if (at % 3 == 0)
      compare(params, player, uint64_t(at) * kStep);
  }
}

void differs(const Params &a, const Params &b, bool expected, int at) {
  check((alone(a, uint64_t(at) * kStep) != alone(b, uint64_t(at) * kStep)) == expected,
        text(a) + "against " + text(b) + (expected ? "the same picture" : "another picture") + " at step " +
            std::to_string(at));
}

}  // namespace

int main() {
  all_songs();
  buttons();
  words();
  tours();
  in_time();
  hidden<SteepNeck>(kHeight, "in perspective");
  hidden<LongNeck>(LongNeck::kTop, "along the display");
  slides();

  const Params vertical{{"orientation", "vertical"}}, horizontal{{"orientation", "horizontal"}};
  for (const Params &orientation : {vertical, horizontal}) {
    stateless(orientation, 40);
    played(orientation);
    for (const char *place : kPlaceNames) {
      Params stays = orientation;
      stays["stage"] = place;
      stateless(stays, 16);
    }
    for (const char *speed : {"0.25", "0.7", "1.3", "4"}) {
      Params paced = orientation;
      paced["speed"] = speed;
      stateless(paced, 16);
    }
    Params plain = orientation, same = orientation, faster = orientation;
    plain["hud"] = "false";
    same["hud"] = "true", same["speed"] = "1", same["stage"] = "tour";
    faster["speed"] = "2";
    stateless(plain, 16);
    for (const int at : {40, 130, 700, 1000}) {
      differs(orientation, plain, at != 40, at);  // the title is there without it
      differs(orientation, faster, true, at);
      differs(orientation, same, false, at);
      differs(vertical, horizontal, true, at);
      for (int place = 0; place < kPlaces; place++) {
        Params one = orientation, other = orientation;
        one["stage"] = kPlaceNames[place], other["stage"] = kPlaceNames[(place + 1) % kPlaces];
        differs(one, other, true, at);
      }
    }
    differs(orientation, plain, false, 1490);  // so is the result
  }
  differs({}, vertical, false, 700);
  differs({{"orientation", ""}, {"stage", ""}, {"hud", ""}}, vertical, false, 700);  // the test bench, all left empty

  const Player one(vertical), other(horizontal);
  std::printf("fretboard: %d songs, %d frames, %d failure(s); stage and neck: %d bytes in perspective, %d along the "
              "display; the effect: %d\n",
              songs, frames, failures, int(one.effect.bytes()), int(other.effect.bytes()),
              int(sizeof(FretboardEffect)));
  return failures ? 1 : 0;
}
