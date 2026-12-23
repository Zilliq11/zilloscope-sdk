// The shows of Megazillo's fireworks (megazillo_effects/fireworks.h): every frame of a show, drawn alone, is the one
// drawn after all the others, at any speed and after years of uptime (a mirror that joins late has only the time and
// the seed); every shell and every spark stays where it can be drawn (a value that is not a number would not); the
// sparks and the points of light of the worst step stay within what the display has the time to draw; no kind of shell
// is missing for long; and the options change the picture.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/fireworks.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/fireworks_art.h"

using megazillo::FireworksEffect;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;
using namespace megazillo::fireworks;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261231;
constexpr uint64_t kStep = 33, kDay = 86400000;
// What a step may ask of the display's ESP32-S3, whose budget is 12 ms a frame (zilloscope_fx/PERFORMANCE.md): the
// points of light are most of the work, some 150 instructions each. The sparks are what the effect reserves: within
// that, it never allocates while it plays.
constexpr int kMostPoints = 9000, kMostSparks = 1200;

int failures = 0, frames = 0, most_points = 0, most_sparks = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

bool within(float v, float low, float high) { return v >= low && v <= high; }  // false for a NaN too

std::string text(const Params &params) {
  std::string out;
  for (const auto &param : params)
    out += param.first + ": " + param.second + ", ";
  return out;
}

// The frame of an effect that starts, and is drawn once, `now` ms later, over a canvas full of something else.
std::vector<uint8_t> alone(const Params &params, uint64_t now) {
  Canvas canvas(kWidth, kHeight);
  Rng rng(kSeed);
  FireworksEffect effect(params);
  effect.start(canvas, rng);
  std::memset(canvas.data(), 0x5A, kBytes);
  effect.render(canvas, now, uint32_t(kStep), rng);
  return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes);
}

// Plays `count` frames, `every` steps apart, from each of these times; each is also drawn alone.
void stateless(const Params &params, const std::vector<uint64_t> &starts, int count, uint64_t every) {
  Canvas canvas(kWidth, kHeight);
  Rng rng(kSeed);
  FireworksEffect effect(params);
  effect.start(canvas, rng);
  for (const uint64_t from : starts)
    for (int i = 0; i < count; i++) {
      const uint64_t now = (from / kStep + uint64_t(i) * every) * kStep;
      effect.render(canvas, now, uint32_t(kStep), rng);
      frames++;
      check(std::memcmp(canvas.data(), alone(params, now).data(), kBytes) == 0,
            text(params) + "not the same frame alone, at " + std::to_string(now) + " ms");
    }
}

// What the steps of some shows cost.
void measure(const Params &params, int shows) {
  Canvas canvas(kWidth, kHeight);
  Rng rng(kSeed + 1);
  FireworksEffect effect(params);
  effect.start(canvas, rng);
  int points = 0, worst = 0;
  for (int i = 0; i < shows * kShowSteps; i++) {
    effect.render(canvas, uint64_t(i) * kStep, uint32_t(kStep), rng);
    frames++;
    if (effect.points() > points) {
      points = effect.points();
      worst = i;
    }
    most_sparks = std::max(most_sparks, effect.sparks());
  }
  most_points = std::max(most_points, points);
  check(points <= kMostPoints, text(params) + std::to_string(points) + " points of light at step " +
                                   std::to_string(worst % kShowSteps) + " of show " +
                                   std::to_string(worst / kShowSteps));
}

// The shells of thousands of shows, as they are written.
void shows(bool close_up, bool new_year) {
  std::vector<Shell> show;
  const std::string name = std::string(close_up ? "close_up, " : "") + (new_year ? "new_year, " : "");
  for (uint32_t seed = 1; seed <= 1000; seed++) {
    uint32_t seen = 0;
    for (uint32_t number = 0; number < 3; number++) {
      write_show(show, seed * 7919, number, close_up, new_year);
      check(!show.empty() && show.size() <= 96, name + "a show of " + std::to_string(show.size()) + " shells");
      for (const Shell &shell : show) {
        check(shell.kind < kKindCount, name + "a shell of no kind");
        seen |= 1u << shell.kind;
        check(within(shell.x, 0, kWidth - 1) && within(shell.y, 0, 50) && within(shell.from, -8, kWidth + 8) &&
                  within(shell.size, 1, 70),
              name + "a shell lost");
        check(shell.at >= (new_year ? 330 : 0), name + "a shell among the wishes");
        check(!alive(shell.kind, float(kShowSteps - shell.at - kRise)), name + "a shell that outlives its show");
      }
    }
    check(seen == (1u << kKindCount) - 1, name + "a kind of shell missing from three shows");
  }
}

void flights() {
  for (int kind = 0; kind < kKindCount; kind++)
    for (uint32_t seed = 1; seed <= 500; seed++)
      for (int i = 0; i < kKinds[kind].sparks; i++) {
        const Aim to = aim(kind, seed * 104729, i);
        check(within(to.x, -1.3f, 1.3f) && within(to.y, -1.3f, 1.3f),
              "a spark of kind " + std::to_string(kind) + " lost");
      }
  check(way(0) == 0 && fall(0) == 0 && way(-5) == 0 && fall(-5) == 0, "a spark that moves before its shell opens");
  for (float age = 0; age < 400; age += 0.21f)
    check(way(age + 0.21f) >= way(age) && within(way(age), 0, 1) && fall(age + 0.21f) >= fall(age) &&
              within(fall(age), 0, 70),
          "the way or the fall of a spark, " + std::to_string(age) + " steps after its shell opened");
}

void differs(const Params &a, const Params &b, int step, bool expected) {
  const uint64_t now = uint64_t(step) * kStep;
  check((alone(a, now) != alone(b, now)) == expected,
        text(a) + "against " + text(b) + (expected ? "the same picture" : "another picture"));
}

}  // namespace

int main() {
  for (const char *new_year : {"false", "true"})
    for (const char *close_up : {"false", "true"}) {
      const Params params = {{"new_year", new_year}, {"close_up", close_up}};
      stateless(params, {0}, kShowSteps + 60, 1);  // a whole show, and the change to the next one
      stateless(params, {kDay, 24 * kDay, 3650 * kDay}, 40, 97);
      stateless(params, {5 * kDay}, 40, 1);
      for (const char *speed : {"0.25", "1.3", "4"}) {
        Params paced = params;
        paced["speed"] = speed;
        stateless(paced, {0, 24 * kDay}, 60, 71);
      }
      measure(params, 6);
      shows(params.at("close_up") == "true", params.at("new_year") == "true");
    }
  check(most_sparks <= kMostSparks, std::to_string(most_sparks) + " sparks at once");
  flights();

  differs({}, {{"new_year", "true"}}, 60, true);
  differs({}, {{"close_up", "true"}}, 0, true);
  differs({{"new_year", "true"}}, {{"new_year", "true"}, {"close_up", "true"}}, 60, true);
  differs({}, {{"new_year", "false"}, {"close_up", "false"}, {"speed", "1"}}, 600, false);

  std::printf("fireworks: %d frames, at most %d sparks and %d points of light, %d failures\n", frames, most_sparks,
              most_points, failures);
  return failures ? 1 : 0;
}
