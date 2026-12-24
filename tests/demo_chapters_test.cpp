// Megazillo's demo (megazillo_effects/demo.h), its two styles. A frame drawn alone, over anything, is the same as the
// one played after all the others, in every chapter, at several speeds, after years: so the tables made ahead never
// show how far they are. The tour shows every chapter of its style, whichever comes first, and the same pictures as a
// chapter kept alone, which comes back in other colours after a flash. The words of the scrollers: none, one,
// thousands, small letters, signs without a letter; they go on from one time to the next, so that the end of a long
// text is seen too.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../components/zilloscope/hash.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/demo.h"

using megazillo::DemoEffect;
using megazillo::demo::kSteps;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr size_t kBytes = 192 * 64 * 3;
constexpr uint32_t kSeed = 20261224;
constexpr uint64_t kStep = 33, kDay = 86400000 / kStep, kYears = 3650 * kDay;  // in steps

const std::vector<std::string> kHome = {"copper", "scroller", "rotozoom", "solids",
                                        "ball",   "beads",    "twister",  "circles"};
const std::vector<std::string> kPc = {"tunnel", "land", "knot", "bump", "dots"};
struct Style {
  const char *name;
  const std::vector<std::string> &chapters;
};
const Style kStyles[] = {{"home", kHome}, {"pc", kPc}};

int failures = 0, frames = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

std::string text(const Params &params) {
  std::string out;
  for (const auto &param : params)
    out += param.first + ": " + param.second.substr(0, 40) + ", ";
  return out;
}

using Picture = std::vector<uint8_t>;

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{192, 64};
  Rng rng;
  DemoEffect effect;
  explicit Player(const Params &params, uint32_t seed = kSeed, int before = 0x5A) : rng(seed), effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  void draw(uint64_t step) {
    effect.render(canvas, step * kStep, uint32_t(kStep), rng);
    frames++;
  }
  Picture picture() const { return Picture(canvas.data(), canvas.data() + kBytes); }
};

Picture alone(const Params &params, uint64_t step, uint32_t seed = kSeed) {
  Player player(params, seed, 0xFF);
  player.draw(step);
  return player.picture();
}

// The mean of the channels.
double light(const Picture &picture) {
  int64_t sum = 0;
  for (const uint8_t v : picture)
    sum += v;
  return double(sum) / double(kBytes);
}

// Plays `steps` steps; one out of `every`, and those around the end of a chapter, are drawn alone too.
void played(const Params &params, uint64_t from, uint64_t steps, uint64_t every) {
  Player player(params);
  uint32_t hash = zilloscope::kFnvOffset;
  for (uint64_t step = from; step < from + steps; step++) {
    player.draw(step);
    hash = zilloscope::fnv1a(hash, player.canvas.data(), kBytes);
    const uint64_t at = step % uint64_t(kSteps);
    if ((step - from) % every == 0 || at == 0 || at + 1 == uint64_t(kSteps))
      check(player.picture() == alone(params, step),
            text(params) + "not the same frame alone, at step " + std::to_string(step));
  }
  std::printf("%s%d steps from %.0f days: %08x\n", text(params).c_str(), int(steps), double(from) / double(kDay),
              unsigned(hash));
}

// Frames far from each other, then back to the first ones.
void anywhere(const Params &params) {
  Player player(params);
  for (const uint64_t from : {uint64_t(0), kDay, 24 * kDay, kYears, uint64_t(0)})
    for (uint64_t i = 0; i < 16; i++) {
      const uint64_t step = from + i * 397;
      player.draw(step);
      check(player.picture() == alone(params, step),
            text(params) + "another frame alone, at step " + std::to_string(step));
    }
}

// ======================= the chapters =======================

void tours(const Style &style) {
  const int count = int(style.chapters.size());
  int firsts = 0;
  for (uint32_t seed = 1; seed < 200; seed++) {
    Player player({{"style", style.name}}, seed);
    check(player.effect.count() == count, std::string(style.name) + ": another number of chapters");
    const int first = player.effect.chapter_of(0);
    firsts |= 1 << first;
    for (int i = 0; i < 3 * count; i++)
      check(player.effect.chapter_of(uint64_t(i)) == (first + i) % count,
            std::string(style.name) + ": a tour out of order");
  }
  check(firsts == (1 << count) - 1, std::string(style.name) + ": a chapter that never comes first");

  // The same pictures as the chapter kept alone, in the same turn: the tour begins somewhere in turn 0.
  Player tour({{"style", style.name}});
  const int first = tour.effect.chapter_of(0);
  for (int i = 0; i < 2 * count; i++) {
    const int place = first + i, chapter = place % count, turn = place / count;
    if (chapter < first && chapter <= 1 && style.chapters[0] == "copper")
      continue;  // its words are not as far as when it is alone
    const uint64_t at = 137;
    tour.draw(uint64_t(i * kSteps) + at);
    const Params stays{{"style", style.name}, {"chapter", style.chapters[size_t(chapter)]}};
    check(tour.picture() == alone(stays, uint64_t(turn * kSteps) + at),
          std::string(style.name) + ": the tour does not show " + style.chapters[size_t(chapter)] + " in its turn");
  }
}

// A chapter kept alone: a flash as it begins, dark as it ends, nothing in between; other colours the next time.
void stays(const Style &style, const std::string &chapter) {
  const Params params{{"style", style.name}, {"chapter", chapter}};
  Player player(params);
  for (const uint64_t number : {uint64_t(0), uint64_t(7), kDay})
    check(style.chapters[size_t(player.effect.chapter_of(number))] == chapter, chapter + " does not stay");
  for (const uint64_t turn : {uint64_t(1), uint64_t(2)}) {
    const uint64_t begins = turn * uint64_t(kSteps);
    check(light(alone(params, begins)) > 254, chapter + ": no flash");
    check(light(alone(params, begins + 1)) > light(alone(params, begins + 5)), chapter + ": the flash does not go");
    check(light(alone(params, begins - 1)) < light(alone(params, begins - 12)) * 0.15,
          chapter + ": not dark at its end");
    check(alone(params, begins + 60) != alone(params, begins - uint64_t(kSteps) + 60),
          chapter + ": the same colours again");
  }
  // Something moves (before the solids come down, their water alone may keep still for some steps), and shows
  int still = 0;
  Picture last = alone(params, 9);
  for (uint64_t step = 10; step <= uint64_t(kSteps) - 10; step++) {
    player.draw(step);
    const Picture now = player.picture();
    still += now == last;
    check(light(now) > 1 && light(now) < 254, chapter + ": an empty picture at step " + std::to_string(step));
    last = now;
  }
  check(still <= 6, chapter + ": nothing moves for " + std::to_string(still) + " steps");
}

// The tables of a chapter and those of the next one are never in the same place; made in pieces, or at once.
void tables(const Style &style) {
  Player player({{"style", style.name}});
  megazillo::demo::Style &made = player.effect.style();
  const int count = int(style.chapters.size());
  for (int i = 0; i < count; i++) {
    const int next = (i + 1) % count;
    check(made.pieces(i) == 0 || made.pieces(next) == 0 || made.place(i) != made.place(next),
          style.chapters[size_t(i)] + " and the next chapter have their tables in the same place");
  }
}

// ======================= the words =======================

Params saying(const char *chapter, const std::string &words) { return {{"chapter", chapter}, {"text", words}}; }

void words() {
  const auto shown = [](const std::string &words) { return Player(saying("copper", words)).effect.words(); };
  check(shown("Megazillo 2026!") == "MEGAZILLO 2026!   ", "small letters are not capitals");
  check(shown("a#b\tc\\d\xC3\xA9" "e\xE2\x82\xAC" "f") == "A B C D E F   ", "a sign without a letter is not one blank");
  check(shown(".!?-',:*<@") == ".!?-',:*<@   ", "a sign that has a letter is lost");
  check(shown("") == "   ", "no words are not blanks");

  for (const char *chapter : {"copper", "scroller"}) {
    const auto same = [chapter](const std::string &a, const std::string &b, uint64_t step) {
      return alone(saying(chapter, a), step) == alone(saying(chapter, b), step);
    };
    const std::string name = chapter;
    for (const uint64_t step : {uint64_t(40), uint64_t(150), uint64_t(280), uint64_t(5 * kSteps + 150), kYears + 77}) {
      const std::string at = " at step " + std::to_string(step);
      check(same("Hello, wall", "HELLO, WALL", step), name + ": capitals and small letters differ" + at);
      check(same("", "      ", step) && same("", "\x01\x7F#", step), name + ": something is shown without words" + at);
    }
    check(!same("", "HELLO", 60) && !same("", "I", 90), name + ": no words are shown");
    // The end of a long text comes when the chapter comes back
    const std::string late = std::string(70, ' ') + "THE END";
    int seen = 0;
    for (uint64_t step = 20; step < uint64_t(4 * kSteps); step += 40)
      seen += !same("", late, step);
    check(seen > 0, name + ": the end of a long text is never seen");
    check(same("", late, 280), name + ": the end of a long text comes at once");
    for (const std::string &words :
         {std::string(), std::string("I"), std::string(10000, 'W'), std::string(300, '\xC3')}) {
      played(saying(chapter, words), 0, 2 * uint64_t(kSteps), 41);
      anywhere(saying(chapter, words));
    }
  }
  for (const char *chapter : {"rotozoom", "solids", "ball", "beads", "twister", "circles"})
    check(alone(saying(chapter, "HELLO"), 100) == alone(saying(chapter, ""), 100),
          std::string(chapter) + " shows the words");
}

// ======================= the options =======================

void options() {
  const auto same = [](const Params &a, const Params &b) { return alone(a, 100) == alone(b, 100); };
  check(same({}, {{"style", "home"}, {"chapter", "tour"}, {"speed", "1"}}), "the defaults");
  check(!same({}, {{"style", "pc"}}), "the two styles are the same");
  check(!same({}, {{"speed", "2"}}), "the speed does nothing");
  // The test bench may send what the schema refuses: a chapter of the other style leaves the tour
  check(same({}, {{"chapter", "land"}}), "a chapter of the other style");
  check(same({{"style", "pc"}}, {{"style", "pc"}, {"chapter", "copper"}}), "a chapter of the other style, on the PC");
}

}  // namespace

int main() {
  options();
  for (const Style &style : kStyles) {
    const uint64_t round = uint64_t(kSteps) * style.chapters.size();
    tables(style);
    tours(style);
    played({{"style", style.name}}, 0, 2 * round, 19);
    played({{"style", style.name}}, kYears, round, 67);
    for (const char *speed : {"0.25", "1.7", "4"})
      played({{"style", style.name}, {"speed", speed}}, 0, round, 53);
    for (const std::string &chapter : style.chapters) {
      stays(style, chapter);
      anywhere({{"style", style.name}, {"chapter", chapter}});
    }
  }
  words();
  std::printf("demo: %d frames, %d failure(s)\n", frames, failures);
  return failures ? 1 : 0;
}
