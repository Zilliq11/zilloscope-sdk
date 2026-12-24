// Megazillo's storm (megazillo_effects/storm.h). A frame drawn alone is the one played, in each place, at any speed and
// after years of uptime (a mirror that joins late has only the time and the seed), however far ahead its round was
// painted. The lightning strikes at every round, as it did in the mock-up that was chosen: never more often, and the
// display as a whole never flashes more than its strikes say. Two signs of a street never say the same. The tour shows
// the three places, each in its three moods. Every option counts.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/pen.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/storm.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/storm_street.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/storm_window.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/tour.h"

using megazillo::kTour;
using megazillo::StormEffect;
using megazillo::storm::Flash;
using megazillo::storm::kRound;
using megazillo::storm::Lightning;
using megazillo::storm::Place;
using megazillo::storm::Sign;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261224;
constexpr uint64_t kStep = 33, kDay = 86400000, kYears = 3650 * kDay;
const char *const kPlaces[] = {"window", "street", "sea"};

int failures = 0, frames = 0;
int least_lit = 100, most_unlit = 0;  // hundredths of the display that brighten at a strike, and without one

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

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{kWidth, kHeight};
  Rng rng;
  StormEffect effect;
  explicit Player(const Params &params, int before = 0x5A) : rng(kSeed), effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  void draw(uint64_t step) { effect.render(canvas, step * kStep, uint32_t(kStep), rng); }
  std::vector<uint8_t> frame() { return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes); }
};

uint32_t seed_of_player() { return Rng(kSeed).next(); }  // the effect's own draw

std::vector<uint8_t> alone(const Params &params, uint64_t step) {
  Player player(params, 0xFF);
  player.draw(step);
  return player.frame();
}

// ======================= a frame depends on the time alone =======================

// Plays from a step on, `every` steps apart, over whatever a round and the next one take; each frame is also drawn alone.
void stateless(const Params &params, uint64_t from, int count, uint64_t every) {
  Player player(params);
  for (int i = 0; i < count; i++, frames++) {
    const uint64_t step = from + uint64_t(i) * every;
    player.draw(step);
    check(player.frame() == alone(params, step),
          text(params) + "not the same frame alone, at step " + std::to_string(step));
  }
}

// A display that has been playing for a while, and another one that starts in the middle of the painting of the next
// round: the same frames when it comes.
void painted_ahead(const Params &params) {
  Player player(params);
  for (uint64_t step = 0; step < kRound; step++)
    player.draw(step);
  for (const int joined : {1, 40, Place::kPaintSteps - 1}) {
    Player late(params, 0xFF);
    for (uint64_t step = uint64_t(kRound - joined); step < kRound; step++)
      late.draw(step);
    for (const uint64_t step : {kRound + 0, kRound + 1, kRound + 30, kRound + 400}) {
      player.draw(step);
      late.draw(step);
      check(player.frame() == late.frame(),
            text(params) + "another round when it is joined " + std::to_string(joined) + " steps before it");
      frames += 2;
    }
  }
}

// The effect started again, with another seed: nothing is left of what it had painted.
void started_again() {
  Player player({{"place", "street"}});
  player.draw(300);
  Rng other(kSeed + 1);
  player.effect.start(player.canvas, other);
  player.draw(300);
  Canvas canvas(kWidth, kHeight);
  Rng same(kSeed + 1);
  StormEffect fresh({{"place", "street"}});
  fresh.start(canvas, same);
  fresh.render(canvas, 300 * kStep, uint32_t(kStep), same);
  check(std::memcmp(canvas.data(), player.canvas.data(), kBytes) == 0, "started again, it keeps a round of before");
}

// ======================= the lightning =======================

// The strikes of the mock-up, for the seed 1234: the steps of its first three rounds.
const std::vector<std::vector<int>> kMockUp = {{164, 311, 518, 708, 883, 1109, 1136},
                                               {145, 292, 432, 691, 946, 1134},
                                               {170, 424, 454, 610, 737, 949}};

void strikes() {
  Lightning lightning;
  for (uint32_t number = 0; number < kMockUp.size(); number++) {
    lightning.draw(1234, number);
    std::vector<int> steps;
    for (int i = 0; i < lightning.count; i++)
      steps.push_back(lightning.strikes[i].at);
    check(steps == kMockUp[number], "round " + std::to_string(number) + ": other strikes than the mock-up's");
  }
  int most = 0, closest = kRound, bolts = 0, all = 0;
  for (uint32_t seed = 1; seed <= 2000; seed++)
    for (uint32_t number = 0; number < 5; number++) {
      lightning.draw(seed * 7919, number);
      check(lightning.count > 0, "a round without lightning");
      most = std::max(most, lightning.count);
      for (int i = 0; i < lightning.count; i++, all++) {
        const auto &strike = lightning.strikes[i];
        check(strike.at >= 120 && strike.at < kRound - 60, "a strike too near an end of its round");
        check(strike.x >= 20 && strike.x <= 172 && strike.force >= 0.65f && strike.force <= 1, "a strike lost");
        bolts += strike.bolt;
        if (i)
          closest = std::min(closest, strike.at - lightning.strikes[i - 1].at);
      }
    }
  check(closest >= 22, "two strikes " + std::to_string(closest) + " steps apart");
  std::printf("lightning: %.1f strikes a round, %d at most, %d steps apart at least, %d %% of them seen\n",
              double(all) / 10000, most, closest, bolts * 100 / all);
}

// The pixels that are brighter than in the frame before, by more than what drifts or rains, in hundredths of the display.
int brighter(const std::vector<uint8_t> &before, const std::vector<uint8_t> &after) {
  int count = 0;
  for (size_t i = 0; i < kBytes; i += 3)
    count += after[i] + after[i + 1] + after[i + 2] > before[i] + before[i + 1] + before[i + 2] + 8;
  return count * 100 / (kWidth * kHeight);
}

// What is seen of them: at each strike a good part of the display brightens at once. It never does otherwise, whatever
// the signs do, and a strike flickers three times at most.
void flashes(const char *place, uint32_t number) {
  constexpr int kFlickers = 3, kFrom = 20, kTo = kRound - 20, kGoodPart = 30;
  Player player({{"place", place}});
  Lightning lightning;
  lightning.draw(seed_of_player(), number);
  int rises = 0;
  bool rising = false;
  player.draw(uint64_t(number) * kRound + kFrom - 1);
  std::vector<uint8_t> before = player.frame();
  for (int at = kFrom; at < kTo; at++, frames++) {
    player.draw(uint64_t(number) * kRound + uint64_t(at));
    const std::vector<uint8_t> after = player.frame();
    const int part = brighter(before, after);
    const bool lit = Flash(lightning, at).light > 0, rose = part > kGoodPart;
    for (int i = 0; i < lightning.count; i++)
      if (lightning.strikes[i].at == at) {
        check(rose, std::string(place) + ": a strike that nobody sees, at step " + std::to_string(at) + ": " +
                        std::to_string(part) + " %");
        least_lit = std::min(least_lit, part);
      }
    check(!rose || lit, std::string(place) + ": a flash without lightning, at step " + std::to_string(at) + ": " +
                            std::to_string(part) + " %");
    if (!lit)
      most_unlit = std::max(most_unlit, part);
    rises += rose && !rising;
    rising = rose;
    before = after;
  }
  check(rises >= lightning.count && rises <= lightning.count * kFlickers,
        std::string(place) + ": " + std::to_string(rises) + " flashes for " + std::to_string(lightning.count) +
            " strikes");
}

// ======================= the signs, the tour, the options =======================

template<typename Kind> void signs(Kind &&place, const char *name) {
  for (uint32_t seed = 1; seed <= 300; seed++) {
    place.paint({seed * 104729, seed % 7, int(seed % 3)}, Place::kPaintSteps);
    const Sign(&hung)[megazillo::storm::kHung] = place.signs();
    for (int i = 0; i < megazillo::storm::kHung; i++) {
      const Sign &sign = hung[i];
      check(sign.x >= 0 && sign.x + sign.w <= kWidth && sign.y >= 0 && sign.y + sign.h <= 56,
            std::string(name) + ": a sign that leaves the street");
      for (int j = 0; j < i; j++)
        check(std::strcmp(sign.text, hung[j].text) != 0, std::string(name) + ": two signs that say " + sign.text);
    }
  }
}

void tours() {
  int firsts = 0;
  for (uint32_t seed = 1; seed <= 60; seed++) {
    const uint32_t own = seed * 15485863;
    bool seen[3][3] = {};
    for (uint32_t number = 0; number < 9; number++) {
      const auto bill = StormEffect::bill_of(own, number, kTour), next = StormEffect::bill_of(own, number + 1, kTour);
      check(bill.place >= 0 && bill.place < 3 && bill.mood >= 0 && bill.mood < 3, "a round nowhere");
      check(bill.place != next.place, "the same place twice in a row");
      seen[bill.place][bill.mood] = true;
      for (int place = 0; place < 3; place++) {
        const auto stay = StormEffect::bill_of(own, number, place), after = StormEffect::bill_of(own, number + 1, place);
        check(stay.place == place && stay.mood != after.mood, "a place that does not stay, or keeps its mood");
      }
    }
    for (int place = 0; place < 3; place++)
      for (int mood = 0; mood < 3; mood++)
        check(seen[place][mood], std::string(kPlaces[place]) + ": a mood that never comes");
    firsts |= 1 << StormEffect::bill_of(own, 0, kTour).place;
  }
  check(firsts == 7, "a place that never comes first");
}

void differs(const Params &a, const Params &b, bool expected, uint64_t step) {
  check((alone(a, step) != alone(b, step)) == expected,
        text(a) + "against " + text(b) + (expected ? "the same picture" : "another picture") + " at step " +
            std::to_string(step));
}

void options() {
  // On the display too: every place in turn. A round of the tour has the picture of its place when the mood is the same.
  for (uint32_t number = 0; number < 9; number++) {
    const uint32_t seed = seed_of_player();
    const auto bill = StormEffect::bill_of(seed, number, kTour);
    for (int place = 0; place < 3; place++) {
      const bool same = bill.place == place && bill.mood == StormEffect::bill_of(seed, number, place).mood;
      differs({}, {{"place", kPlaces[place]}}, !same, uint64_t(number) * kRound + 200);
    }
  }
  differs({{"place", "window"}}, {{"place", "window"}, {"cat", "false"}}, true, 200);
  differs({{"place", "street"}}, {{"place", "street"}, {"cat", "false"}}, false, 200);
  differs({{"place", "sea"}}, {{"place", "sea"}, {"cat", "false"}}, false, 200);
  differs({{"place", "sea"}}, {{"place", "sea"}, {"speed", "2"}}, true, 200);
  differs({}, {{"place", "tour"}, {"cat", "true"}, {"speed", "1"}}, false, 200);
  differs({}, {{"place", ""}}, false, 200);  // the test bench, the option left empty
}

}  // namespace

int main() {
  for (const char *place : kPlaces) {
    const Params params{{"place", place}};
    stateless(params, 0, 40, 1);
    stateless(params, 0, 380, 7);  // two rounds and more, all of their moments
    stateless(params, kRound - 15, 30, 1);
    for (const uint64_t from : {kDay, 24 * kDay, kYears})
      stateless(params, from / kStep, 40, 59);
    painted_ahead(params);
    // Every step of a strike
    Lightning lightning;
    lightning.draw(seed_of_player(), 0);
    for (int i = 0; i < std::min(lightning.count, 4); i++)
      stateless(params, uint64_t(lightning.strikes[i].at) - 1, 20, 1);
    for (uint32_t number = 0; number < 3; number++)
      flashes(place, number);
  }
  stateless({}, 0, 540, 7);  // the tour: from a place to the next
  stateless({{"cat", "false"}}, 3, 60, 61);
  for (const char *speed : {"0.25", "1.3", "4"}) {
    stateless({{"speed", speed}}, 0, 60, 41);
    stateless({{"speed", speed}}, 24 * kDay / kStep, 40, 41);
  }
  painted_ahead({});
  started_again();

  strikes();
  signs(megazillo::storm::Window(true), "window");
  signs(megazillo::storm::Street(), "street");
  tours();
  options();

  std::printf("storm: %d frames, %d %% of the display brighter at a strike at least, %d %% without one at most, "
              "%d failure(s)\n",
              frames, least_lit, most_unlit, failures);
  return failures ? 1 : 0;
}
