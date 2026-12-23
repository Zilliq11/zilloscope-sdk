// Megazillo's screen savers (megazillo_effects/screensavers.h): each of them drawn alone at any step, on a canvas that holds
// anything, equals the one that has played all its chapter, at several speeds and durations (a mirror that joins); the
// tour takes every saver left in it once a round and never the same twice in a row; the tube is shut between two chapters;
// the logo hits a corner once a chapter, no more; the way out of the maze is reached in every chapter, in time.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "../projects/megazillo/esphome/components/megazillo_effects/screensavers.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/screensavers_logo.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/screensavers_maze.h"

using megazillo::LogoSaver;
using megazillo::MazeSaver;
using megazillo::ScreensaversEffect;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr const char *kNames[ScreensaversEffect::kCount] = {"pipes", "flying", "lines", "logo", "maze", "skyline"};
constexpr uint32_t kSeed = 20261223;
constexpr uint32_t kStep = 33;

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what.c_str());
  }
}

struct Running {
  ScreensaversEffect effect;
  Canvas canvas{192, 64};
  Rng rng{kSeed};
  explicit Running(const Params &params, uint8_t dirt = 0) : effect(params) {
    std::memset(canvas.data(), dirt, 192 * 64 * 3);
    effect.start(canvas, rng);
  }
  void draw(uint64_t step) { effect.render(canvas, step * kStep, kStep, rng); }
};

bool same(const Canvas &a, const Canvas &b) { return std::memcmp(a.data(), b.data(), 192 * 64 * 3) == 0; }

bool dark(const Canvas &canvas) {
  for (size_t i = 0; i < 192 * 64 * 3; i++)
    if (canvas.data()[i])
      return false;
  return true;
}

// A chapter of a saver from its first step, and others that join it on their way.
void joins(const char *name, const char *speed, const char *duration, uint64_t chapter) {
  const Params params{{"style", name}, {"speed", speed}, {"duration", duration}};
  Running played(params);
  // The steps of the display where the chapter begins and ends, at that speed
  const double pace = std::stod(speed);
  const uint64_t first = uint64_t(std::ceil(double(chapter * uint64_t(played.effect.length())) / pace)) + 1;
  const uint64_t steps = uint64_t(double(played.effect.length()) / pace) + 40;  // and the start of the next one
  const uint64_t every = steps / 7;
  int wrong = 0;
  for (uint64_t step = first; step < first + steps; step++) {
    played.draw(step);
    if ((step - first) % every != every / 2 && step + 1 != first + steps)
      continue;
    Running late(params, 0x5a);
    late.draw(step);
    wrong += !same(played.canvas, late.canvas);
  }
  check(wrong == 0, std::string(name) + " at speed " + speed + ", " + duration + " s: a mirror that joins draws " +
                        std::to_string(wrong) + " picture(s) otherwise");
}

// The savers of the first chapters of a tour, with those left out; what is wrong with their order.
void tour(const Params &params, const std::set<int> &expected, bool shuffled, const std::string &what) {
  Running running(params);
  const uint32_t count = uint32_t(expected.size());
  bool fair = true, twice = false, in_order = true;
  std::set<std::string> orders;
  int last = -1;
  for (uint32_t round = 0; round < 200; round++) {
    std::set<int> seen;
    std::string order;
    auto next = expected.begin();
    for (uint32_t i = 0; i < count; i++, ++next) {
      const int saver = running.effect.saver_of(round * count + i);
      seen.insert(saver);
      order += kNames[saver];
      twice |= saver == last;
      in_order &= saver == *next;
      last = saver;
    }
    orders.insert(order);
    fair &= seen == expected;
  }
  check(fair, what + ": every saver once a round");
  check(!twice || count == 1, what + ": the same saver twice in a row");
  check(shuffled ? count < 3 || orders.size() > 3 : in_order, what + ": the order of the rounds");
}

void logo() {
  int wrong = 0;
  for (uint32_t seed = 1; seed <= 3000; seed++)
    for (const int length : {606, 1363, 1666}) {
      LogoSaver saver;
      saver.begin(seed * 7919, length);
      int corners = 0;
      bool in = false, hit = false;
      for (int at = 0; at < length; at++) {
        const LogoSaver::Place place = saver.place(float(at - saver.hit()));
        const bool corner = (place.x == 0 || place.x == 140) && (place.y == 0 || place.y == 40);
        corners += corner && !in;
        in = corner;
        hit |= corner && at == saver.hit();
        wrong += place.x < 0 || place.x > 140 || place.y < 0 || place.y > 40;
      }
      wrong += corners != 1 || !hit || saver.hit() + 90 > length - 26;  // its fireworks before the tube shuts
    }
  check(wrong == 0, "the logo hits a corner once a chapter: " + std::to_string(wrong) + " fault(s)");
}

// Whatever the duration, the walk goes along the corridors, at a pace that stays natural, to a door straight ahead, and is
// there a little before the tube shuts.
void maze() {
  constexpr int kSide = MazeSaver::kSide;
  int wrong = 0, walks = 0;
  float slowest = 9, fastest = 0;
  for (long duration = 20; duration <= 55; duration++) {
    const int length = ScreensaversEffect({{"duration", std::to_string(duration)}}).length();
    for (uint32_t seed = 1; seed <= 60; seed++) {
      MazeSaver saver;
      saver.begin(seed * 7919 + uint32_t(duration), length);
      walks++;
      for (int i = 0; i < kSide; i++)  // closed: a ray always meets a wall
        wrong += !saver.wall(i, 0) + !saver.wall(i, kSide - 1) + !saver.wall(0, i) + !saver.wall(kSide - 1, i);
      const float pace = float(saver.walk()) / float(saver.arrival());
      slowest = std::min(slowest, pace);
      fastest = std::max(fastest, pace);
      const int look = length - megazillo::ScreenSaver::kShutting - saver.arrival();  // steps in front of the door
      wrong += look < 30 || look > 60;
      MazeSaver::Eye before = saver.eye(0);
      for (int at = 0; at < length; at++) {
        const MazeSaver::Eye eye = saver.eye(at);
        wrong += saver.wall(int(eye.x), int(eye.y));
        const float gone = std::fabs(eye.x - before.x) + std::fabs(eye.y - before.y);
        wrong += gone > 0.1f;                                          // no jump
        wrong += eye.cos * before.cos + eye.sin * before.sin < 0.9f;   // nor a sudden turn
        wrong += at > saver.arrival() && gone != 0;
        before = eye;
      }
      // Half a cell ahead at most, the door, in the outer wall
      const int x = int(before.x + before.cos * 0.6f), y = int(before.y + before.sin * 0.6f);
      wrong += !saver.door(x, y) || !saver.wall(x, y) || (x % (kSide - 1) != 0 && y % (kSide - 1) != 0);
    }
  }
  wrong += slowest < 0.85f || fastest > 1.15f;
  char pace[64];
  std::snprintf(pace, sizeof(pace), "a pace of %.2f to %.2f", double(slowest), double(fastest));
  check(wrong == 0, "the way out of the maze: " + std::to_string(wrong) + " fault(s), " + pace);
  std::printf("%d walks to the way out of a maze, at %s\n", walks, pace);
}

}  // namespace

int main() {
  for (const char *name : kNames) {
    joins(name, "1", "45", 0);
    joins(name, "1.7", "20", 3);
    joins(name, "4", "55", 60000);
    joins(name, "0.3", "20", 2);
  }
  joins("tour", "1", "20", 7);

  tour({}, {0, 1, 2, 3, 4, 5}, true, "the tour");
  tour({{"shuffle", "false"}}, {0, 1, 2, 3, 4, 5}, false, "the tour, not shuffled");
  tour({{"pipes", "false"}, {"maze", "false"}, {"logo", "false"}}, {1, 2, 5}, true, "three savers");
  tour({{"flying", "false"}, {"shuffle", "false"}}, {0, 2, 3, 4, 5}, false, "five savers, not shuffled");
  tour({{"pipes", "false"}, {"maze", "false"}, {"logo", "false"}, {"lines", "false"}}, {1, 5}, true, "two savers");
  Params none;
  for (int i = 0; i < ScreensaversEffect::kCount; i++) {
    none[kNames[i]] = "false";
    tour({{"style", kNames[i]}, {kNames[i], "false"}}, {i}, true, std::string("the style ") + kNames[i]);
  }
  tour(none, {0, 1, 2, 3, 4, 5}, true, "every saver left out");
  none.erase("logo");
  tour(none, {3}, true, "one saver left");

  check(ScreensaversEffect({}).length() == 1363 && ScreensaversEffect({{"duration", "20"}}).length() == 606 &&
            ScreensaversEffect({{"duration", "900"}}).length() == 1666,
        "the length of a chapter");
  Running tube({{"style", "maze"}}), cut({{"style", "maze"}, {"tube", "false"}});
  for (const uint64_t step : {0, 1362, 1363}) {
    tube.draw(step);
    cut.draw(step);
    check(dark(tube.canvas) && !dark(cut.canvas), "the tube shut between two chapters");
  }
  for (const uint64_t step : {1376, 1376 + 1300}) {
    tube.draw(step);
    cut.draw(step);
    check(same(tube.canvas, cut.canvas), "the tube open within a chapter");
  }
  logo();
  maze();
  std::printf("screensavers: %d failure(s)\n", failures);
  return failures ? 1 : 0;
}
