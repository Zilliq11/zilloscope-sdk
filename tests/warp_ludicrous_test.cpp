// Megazillo's warp (megazillo_effects/warp.h) and its ludicrous jump (warp_ludicrous.h). Without the option, the four
// entries of the effect draw what they drew before it came. With it: every tartan is a whole cloth; the depth flown
// never goes back nor jumps, from a cycle to the next too, and stays exact after years; a frame is the same alone as
// after all the others (a mirror that joins late has only the time and the seed); the picture goes on from a cycle to
// the next; the tour shows every tartan; every option counts.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../components/zilloscope/hash.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/warp.h"

using megazillo::kTour;
using megazillo::LudicrousJump;
using megazillo::WarpEffect;
using megazillo::ludicrous::kTartanCount;
using megazillo::ludicrous::kTartans;
using megazillo::ludicrous::kThreads;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rgb;
using zilloscope::Rng;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261223;
constexpr uint64_t kStep = 33, kDay = 86400000, kYears = 3650 * kDay;
constexpr int kSlot = LudicrousJump::kSlot;
const char *const kNames[] = {"red", "green", "blue", "gold"};  // the tartans, in their order

int failures = 0, frames = 0;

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
  WarpEffect effect;
  explicit Player(const Params &params, uint32_t seed = kSeed, int before = 0x5A) : rng(seed), effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  void draw(uint64_t now) { effect.render(canvas, now, uint32_t(kStep), rng); }
  std::vector<uint8_t> frame() { return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes); }
};

std::vector<uint8_t> alone(const Params &params, uint64_t now, uint32_t seed = kSeed, int before = 0x5A) {
  Player player(params, seed, before);
  player.draw(now);
  return player.frame();
}

// ======================= without the option =======================

// A hash of 1,840 frames of each entry, over a jump and more from four times: recorded before the option came. A
// difference is a regression, or a deliberate change of the usual jump.
void unchanged() {
  struct Entry {
    Params params;
    uint32_t hash;
  };
  const Entry entries[] = {
      {{}, 0xbbaf6cb9},                                                           // warp
      {{{"hud", "false"}}, 0x546b7bc0},                                           // hyperspace
      {{{"hud", "false"}, {"tunnel", "true"}}, 0x3db0c0c5},                       // warp_tunnel
      {{{"hud", "false"}, {"colors", "true"}}, 0x026f358e},                       // warp_rainbow
      {{{"tunnel", "true"}, {"colors", "true"}, {"speed", "1.7"}}, 0x015398c2},  // all of it
  };
  for (const Entry &entry : entries) {
    Player player(entry.params);
    uint32_t hash = zilloscope::kFnvOffset;
    for (const uint64_t from : {uint64_t(0), kDay, 24 * kDay, kYears})
      for (uint64_t i = 0; i < 460; i++, frames++) {
        player.draw((from / kStep + i) * kStep);
        hash = zilloscope::fnv1a(hash, player.canvas.data(), kBytes);
      }
    char found[80];
    std::snprintf(found, sizeof(found), "the usual jump changed: 0x%08x instead of 0x%08x", unsigned(hash),
                  unsigned(entry.hash));
    check(hash == entry.hash, text(entry.params) + found);
  }
}

// ======================= the tartans =======================

void tartans() {
  check(kTartanCount == int(sizeof(kNames) / sizeof(kNames[0])), "a tartan without a name");
  for (int i = 0; i < kTartanCount; i++) {
    const Rgb *thread = kTartans[i].thread;
    int colors = 0;
    for (int t = 0; t < kThreads; t++) {
      check(thread[t] == thread[kThreads - 1 - t], std::string(kNames[i]) + ": not its own mirror");
      check(!(thread[t] == Rgb()), std::string(kNames[i]) + ": a thread is missing");
      colors += std::find(thread, thread + t, thread[t]) == thread + t;
    }
    check(colors >= 3, std::string(kNames[i]) + ": hardly a tartan");
  }
  static_assert(kThreads == 48, "the cloth: over and under by twos, haze by fours");
}

// ======================= the depth =======================

void depths() {
  LudicrousJump jump(kTour, true);
  jump.start(kSeed);
  constexpr uint64_t kCycle = uint64_t(kSlot) * kStep;
  constexpr int64_t kOne = 1 << LudicrousJump::kDepthBits;
  const uint64_t cycle_depth = jump.depth(kCycle);
  check(jump.depth(0) == 0, "a depth before the start");
  int64_t longest = 0, sharpest = 0;
  for (const uint64_t cycle : {uint64_t(0), uint64_t(1), kDay / kCycle, 24 * kDay / kCycle, kYears / kCycle}) {
    const uint64_t from = cycle * kCycle;
    // Exact whatever the time: a whole number of cycles, and the same way in each of them
    check(jump.depth(from) == cycle * cycle_depth, "cycle " + std::to_string(cycle) + ": it starts elsewhere");
    uint64_t last = jump.depth(from);
    int64_t move = -1;
    for (uint64_t at = 1; at <= uint64_t(kSlot) + 20; at++) {
      const uint64_t depth = jump.depth(from + at * kStep);
      const int64_t moved = int64_t(depth - last);
      check(depth >= last, "it goes back at step " + std::to_string(at));
      check(depth - jump.depth(from) == jump.depth(at * kStep), "another way at step " + std::to_string(at));
      longest = std::max(longest, moved);
      if (move >= 0)
        sharpest = std::max(sharpest, std::abs(moved - move));
      last = depth, move = moved;
    }
    // Between the steps too (the speed option)
    for (uint64_t now = from + 1; now < from + kCycle + 500; now++)
      check(jump.depth(now) >= jump.depth(now - 1), "it goes back at " + std::to_string(now) + " ms");
  }
  check(longest <= kOne * 34 / 100, "too fast");
  check(sharpest <= kOne * 3 / 100, "a jolt from a step to the next");
  std::printf("depth: %.2f a cycle, %.3f in a step at most, %.4f more or less than the step before\n",
              double(cycle_depth) / kOne, double(longest) / kOne, double(sharpest) / kOne);
}

// ======================= the frames =======================

void compare(const Params &params, Player &player, uint64_t now) {
  frames++;
  check(player.frame() == alone(params, now, kSeed, 0xFF),
        text(params) + "not the same frame alone, at " + std::to_string(now) + " ms");
}

// Frames far from each other: each one alone, and after the others.
void stateless(const Params &params) {
  Player player(params);
  for (const uint64_t from : {uint64_t(0), kDay, 24 * kDay, kYears})
    for (uint64_t i = 0; i < 50; i++) {
      const uint64_t now = (from / kStep + i * 59) * kStep;  // over four cycles, all of their moments
      player.draw(now);
      compare(params, player, now);
    }
}

// Every step in turn over the cloth, from the step before the flash to the full stop, then into the next cycle.
void played(const Params &params) {
  Player player(params);
  for (int at = 425; at < kSlot + 5; at++) {
    player.draw(uint64_t(at) * kStep);
    compare(params, player, uint64_t(at) * kStep);
  }
}

// How much a picture changes, in levels a channel.
double change(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b) {
  int64_t sum = 0;
  for (size_t i = 0; i < kBytes; i++)
    sum += std::abs(int(a[i]) - int(b[i]));
  return double(sum) / double(kBytes);
}

// From a cycle to the next, with another tartan, the picture changes no more than during the cruise around it.
void goes_on() {
  const Params params{{"ludicrous", "tour"}};
  Player player(params);
  for (const uint64_t cycle : {uint64_t(1), uint64_t(2), uint64_t(3), uint64_t(4), kDay / kStep / kSlot}) {
    const uint64_t first = cycle * kSlot;
    double around = 0, between = 0;
    player.draw((first - 12) * kStep);
    std::vector<uint8_t> last = player.frame();
    for (uint64_t step = first - 11; step < first + 12; step++) {
      player.draw(step * kStep);
      const std::vector<uint8_t> frame = player.frame();
      double &most = step == first ? between : around;
      most = std::max(most, change(last, frame));
      last = frame;
    }
    check(between > 0 && between <= around * 1.25,
          "a jump of the picture as cycle " + std::to_string(cycle) + " begins: " + std::to_string(between) +
              " against " + std::to_string(around));
  }
}

void differs(const Params &a, const Params &b, bool expected, int at) {
  check((alone(a, uint64_t(at) * kStep) != alone(b, uint64_t(at) * kStep)) == expected,
        text(a) + "against " + text(b) + (expected ? "the same picture" : "another picture") + " at step " +
            std::to_string(at));
}

// The tour shows the four tartans in four cycles, whatever the first one, and any of them may come first. A tartan that
// is asked for stays.
void tours() {
  int firsts = 0;
  for (uint32_t seed = 1; seed < 60; seed++) {
    LudicrousJump jump(kTour, true);
    jump.start(seed);
    int seen = 0;
    for (uint64_t cycle = 0; cycle < 4; cycle++) {
      seen |= 1 << jump.tartan(cycle);
      check(jump.tartan(cycle + 4) == jump.tartan(cycle), "a tour in another order");
    }
    check(seen == 15, "a tartan that never comes");
    firsts |= 1 << jump.tartan(0);
  }
  check(firsts == 15, "a tartan that never comes first");
  // On the display: at its fullest, the cloth of the option's name, the same as the tour's when its turn comes
  constexpr int kFull = 520;
  for (int i = 0; i < kTartanCount; i++) {
    LudicrousJump stays(i, true);
    stays.start(kSeed);
    check(stays.tartan(0) == i && stays.tartan(3) == i, std::string(kNames[i]) + " does not stay");
    LudicrousJump tour(kTour, true);
    tour.start(Rng(kSeed).next());  // the effect's own draw
    for (int cycle = 0; cycle < 4; cycle++)
      differs({{"ludicrous", "tour"}}, {{"ludicrous", kNames[i]}}, tour.tartan(uint64_t(cycle)) != i,
              cycle * kSlot + kFull);
  }
}

}  // namespace

int main() {
  unchanged();
  tartans();
  depths();
  tours();
  goes_on();

  for (const char *name : {"tour", "red", "green", "blue", "gold"})
    stateless({{"ludicrous", name}});
  stateless({{"ludicrous", "tour"}, {"hud", "false"}});
  for (const char *speed : {"0.25", "1.3", "4"})
    stateless({{"ludicrous", "tour"}, {"speed", speed}});
  played({{"ludicrous", "tour"}});
  played({{"ludicrous", "green"}, {"hud", "false"}});

  for (const int at : {100, 200, 300, 380, 440, 520, 588, 616}) {
    differs({}, {{"ludicrous", "tour"}}, true, at);
    differs({{"ludicrous", "red"}}, {{"ludicrous", "red"}, {"hud", "false"}}, at != 520 && at != 588, at);
    differs({{"ludicrous", "red"}}, {{"ludicrous", "red"}, {"speed", "2"}}, true, at);
    differs({{"ludicrous", "red"}}, {{"ludicrous", "red"}, {"hud", "true"}, {"speed", "1"}}, false, at);
    differs({}, {{"ludicrous", ""}}, false, at);  // the test bench, the option left empty
  }

  std::printf("warp: %d frames, %d failure(s), %d bytes the effect, %d its ludicrous jump\n", frames, failures,
              int(sizeof(WarpEffect)), int(sizeof(LudicrousJump)));
  return failures ? 1 : 0;
}
