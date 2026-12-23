// The runs of Megazillo's speedster (megazillo_effects/speedster_run.h) over many seeds, in both sizes of the hare: it
// always reaches the gate in time, never goes under the ground nor stops on its way, never jumps from a place to
// another, and the camera never loses it; a run is the same however it was worked out, step by step or at once. In the
// pipe (speedster_pipe.h), it takes every ring and never comes near a bomb. Then the effect itself: a frame is the same
// alone as after all the others (a mirror that joins late has only the time and the seed), and every option counts.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/speedster.h"

using megazillo::SpeedsterEffect;
using megazillo::speedster::Build;
using megazillo::speedster::kLargeBuild;
using megazillo::speedster::kSmallBuild;
using megazillo::speedster::Pipe;
using megazillo::speedster::Run;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr int kSlot = Run::kSlot;
constexpr int kWidth = 192, kHeight = 64;

int failures = 0, frames = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

// ======================= the runs =======================

struct Margins {
  int first_gate{kSlot}, last_gate{0}, length{0};
  float ahead{0}, back{0}, high{0}, under{0};  // the largest moves of a step, the deepest under the ground
  int rings{0}, machines{0}, loops{0}, strips{0}, springs{0}, puffs{0};
};

// Follows a run from its first step to its last one; the first fault found, empty when none.
std::string follow(const Run &run, Margins &margins) {
  std::string fault;
  const auto wrong = [&fault](const char *what, int at) {
    if (fault.empty())
      fault = std::string(what) + " at step " + std::to_string(at);
  };
  const int tall = run.build().tall, gate_at = run.gate_at();
  // The card of the end needs a second and a half after the gate
  if (gate_at > kSlot - 70)
    wrong("the gate too late", gate_at);
  if (run.step(kSlot - 1).pose != Run::Pose::DONE)
    wrong("still running", kSlot - 1);
  margins.first_gate = std::min(margins.first_gate, gate_at);
  margins.last_gate = std::max(margins.last_gate, gate_at);

  float last_x = 0, last_y = 0;
  int still = 0;
  for (int at = 0; at < kSlot; at++) {
    const Run::Step &step = run.step(at);
    const float on_x = float(step.x) / 64, on_y = float(step.y) / 64;
    const float x = float(step.camera_x) + on_x, y = float(step.camera_y) + on_y;
    const int column = int(std::floor(x + 0.5f));
    if (step.camera_x < 0 || step.camera_x + kWidth > run.length())
      wrong("the display over an end of the course", at);
    if (on_x < float(tall) || on_x > float(kWidth - tall) || on_y < float(tall - 2) || on_y > float(kHeight - 2))
      wrong("the hare not on the display", at);
    if (!run.hole(column)) {
      const float under = y - run.height(column);
      margins.under = std::max(margins.under, under);
      if (under > 1)
        wrong("under the ground", at);
    }
    if (at > 0) {
      margins.ahead = std::max(margins.ahead, x - last_x);
      margins.back = std::max(margins.back, last_x - x);
      margins.high = std::max(margins.high, std::fabs(y - last_y));
      // Backwards: in the upper half of a loop
      if (std::fabs(x - last_x) > 11 || std::fabs(y - last_y) > 10)
        wrong("a jump from a place to another", at);
      still = x == last_x ? still + 1 : 0;
      if (still > 40 && at < gate_at)
        wrong("stuck", at);
    }
    last_x = x;
    last_y = y;
  }

  // What is on the course: in order, reached by the hare, and room left for more
  for (int i = 0; i < run.ring_count(); i++) {
    const Run::Ring &ring = run.ring(i);
    const Run::Step &step = run.step(ring.at);
    if (i > 0 && ring.at <= run.ring(i - 1).at)
      wrong("two rings at once", ring.at);
    if (std::fabs(ring.x - float(step.camera_x) - float(step.x) / 64) > float(tall) ||
        std::fabs(ring.y - float(step.camera_y) - float(step.y) / 64) > float(tall))
      wrong("a ring taken from afar", ring.at);
  }
  for (int i = 0; i < run.spring_count(); i++)
    if (run.spring(i).at == Run::kNever)
      wrong("a spring without a jump", 0);
  margins.length = std::max(margins.length, run.length());
  margins.rings = std::max(margins.rings, run.ring_count());
  margins.machines = std::max(margins.machines, run.machine_count());
  margins.loops = std::max(margins.loops, run.loop_count());
  margins.strips = std::max(margins.strips, run.strip_count());
  margins.springs = std::max(margins.springs, run.spring_count());
  margins.puffs = std::max(margins.puffs, run.puff_count());
  return fault;
}

bool same(const Run &a, const Run &b) {
  if (a.length() != b.length() || a.gate() != b.gate() || a.gate_at() != b.gate_at() ||
      a.ring_count() != b.ring_count() || a.machine_count() != b.machine_count() || a.loop_count() != b.loop_count() ||
      a.strip_count() != b.strip_count() || a.spring_count() != b.spring_count() || a.puff_count() != b.puff_count())
    return false;
  for (int at = 0; at < kSlot; at++) {
    const Run::Step &p = a.step(at), &q = b.step(at);
    if (p.camera_x != q.camera_x || p.camera_y != q.camera_y || p.x != q.x || p.y != q.y || p.turn != q.turn ||
        p.pose != q.pose || p.stride != q.stride || p.fast != q.fast || p.slow != q.slow)
      return false;
  }
  for (int x = 0; x < a.length(); x++)
    if (a.hole(x) != b.hole(x) || a.height(x) != b.height(x))
      return false;
  for (int i = 0; i < a.ring_count(); i++)
    if (a.ring(i).x != b.ring(i).x || a.ring(i).y != b.ring(i).y || a.ring(i).at != b.ring(i).at)
      return false;
  return true;
}

void runs(const Build &build, const char *name) {
  constexpr uint32_t kRuns = 4000;
  const auto run = std::make_unique<Run>(), again = std::make_unique<Run>();
  Margins margins;
  for (uint32_t i = 0; i < kRuns; i++) {
    const uint32_t seed = i * 2654435761u + 1, number = i % 97;
    const std::string which = std::string(name) + ", seed " + std::to_string(seed) + ", run " + std::to_string(number);
    run->begin(build, seed, number);
    run->finish();
    const std::string fault = follow(*run, margins);
    check(fault.empty(), which + ": " + fault);
    if (i % 40 == 0) {  // a few steps for each picture, after another run
      again->begin(build, seed + 1, number);
      again->work(int(i % 1379));
      again->begin(build, seed, number);
      for (int picture = 0; !again->ready(); picture++)
        again->work(1 + (picture + int(i)) % 5);
      check(same(*run, *again), which + ": another run when it is worked out step by step");
    }
  }
  check(margins.length < Run::kLong && margins.rings < Run::kRings && margins.machines < Run::kMachines &&
            margins.loops < Run::kLoops && margins.strips < Run::kStrips && margins.springs < Run::kSprings &&
            margins.puffs < Run::kPuffs,
        std::string(name) + ": no room left for a run");
  std::printf("%s: the gate from step %d to %d, %.1f pixels ahead in a step at most, %.1f back in a loop, %.1f up or "
              "down, %.2f under the ground; at most %d columns, %d rings, %d machines, %d loops, %d strips, "
              "%d springs, %d puffs\n",
              name, margins.first_gate, margins.last_gate, double(margins.ahead), double(margins.back),
              double(margins.high), double(margins.under), margins.length, margins.rings, margins.machines,
              margins.loops, margins.strips, margins.springs, margins.puffs);
}

// ======================= the pipe =======================

void pipes() {
  constexpr uint32_t kRuns = 4000;
  constexpr float kBody = 0.4f;  // half the length of the pipe that the hare and a bomb take together
  const auto pipe = std::make_unique<Pipe>();
  float nearest = 180, turn = 0, side = 0;
  for (uint32_t i = 0; i < kRuns; i++) {
    const uint32_t seed = i * 2654435761u + 1, number = i % 97;
    const std::string which = "pipe, seed " + std::to_string(seed) + ", run " + std::to_string(number);
    pipe->begin(seed, number);
    for (int g = 0; g < Pipe::kGroups; g++) {
      for (const Pipe::Thing &ring : pipe->group(g).rings)
        check(std::fabs(pipe->hare(ring.z) - ring.angle) < 1, which + ": a ring that it misses");
      for (const Pipe::Thing &bomb : pipe->group(g).bombs) {
        for (int k = -8; k <= 8; k++)
          nearest = std::min(nearest, std::fabs(pipe->hare(bomb.z + float(k) * kBody / 8) - bomb.angle));
        check(std::fabs(bomb.angle) < 180, which + ": a bomb out of the pipe");
      }
    }
    check(pipe->group(Pipe::kGroups - 1).rings[Pipe::kRow - 1].z < float(kSlot - 40) * Pipe::kPace + Pipe::kAhead,
          which + ": the last ring too late");
    float last = pipe->hare(Pipe::kAhead);
    for (int at = 1; at < kSlot; at++) {
      const float angle = pipe->hare(float(at) * Pipe::kPace + Pipe::kAhead);
      turn = std::max(turn, std::fabs(angle - last));
      side = std::max(side, std::fabs(angle));
      last = angle;
    }
  }
  check(nearest > 30, "pipe: too near a bomb");
  check(turn < 6, "pipe: a jump to the side");
  check(side < 82, "pipe: over the rim");
  std::printf("pipe: %.1f degrees from a bomb at least, %.1f in a step at most, %.1f from the bottom at most\n",
              double(nearest), double(turn), double(side));
}

// ======================= the frames =======================

constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261223;
constexpr uint64_t kStep = 33, kDay = 86400000;

std::string text(const Params &params) {
  std::string out;
  for (const auto &param : params)
    out += param.first + ": " + param.second + ", ";
  return out;
}

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{kWidth, kHeight};
  Rng rng{kSeed};
  SpeedsterEffect effect;
  explicit Player(const Params &params) : effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), 0x5A, kBytes);
  }
  void draw(uint64_t now) { effect.render(canvas, now, uint32_t(kStep), rng); }
  std::vector<uint8_t> frame() { return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes); }
};

std::vector<uint8_t> alone(const Params &params, uint64_t now) {
  Player player(params);
  player.draw(now);
  return player.frame();
}

void compare(const Params &params, Player &player, uint64_t now) {
  frames++;
  check(player.frame() == alone(params, now),
        text(params) + "not the same frame alone, at " + std::to_string(now) + " ms");
}

// Frames far from each other: each one alone, and after the others.
void stateless(const Params &params) {
  Player player(params);
  for (const uint64_t from : {uint64_t(0), kDay, 24 * kDay, 3650 * kDay})
    for (uint64_t i = 0; i < 40; i++) {
      const uint64_t now = (from / kStep + i * 149) * kStep;  // over four runs
      player.draw(now);
      compare(params, player, now);
    }
}

// Every step in turn, `every` of them at a time, over the ends of two runs: the first picture works out what it shows,
// the others a few steps each, never a whole run; and a frame alone, whose run is hardly worked out, is the same.
void played(const Params &params, int speed, int every, int most) {
  constexpr int kFirst = 128;
  Player player(params);
  const uint64_t last = uint64_t(kSlot) * 5 / 2 / uint64_t(speed);
  int first = 0, others = 0;
  for (uint64_t step = 0, drawn = 0; step < last; step += uint64_t(every), drawn++) {
    player.draw(step * kStep);
    int &worked = step == 0 ? first : others;
    worked = std::max(worked, player.effect.worked());
    if (drawn % 19 == 0 || step * uint64_t(speed) % kSlot < 5)
      compare(params, player, step * kStep);
  }
  check(first <= kFirst && others <= most, text(params) + "too many steps worked out in a picture");
  std::printf("%sone picture in %d: %d steps worked out for the first picture, %d for each other one at most\n",
              text(params).c_str(), every, first, others);
}

void differs(const Params &a, const Params &b, bool expected) {
  const uint64_t now = 300 * kStep;
  check((alone(a, now) != alone(b, now)) == expected,
        text(a) + "against " + text(b) + (expected ? "the same picture" : "another picture"));
}

// The tour goes through the four zones, whatever the first one.
void tours() {
  int firsts = 0;
  for (uint32_t seed = 1; seed < 40; seed++) {
    Canvas canvas(kWidth, kHeight);
    Rng rng(seed);
    SpeedsterEffect effect(Params{});
    effect.start(canvas, rng);
    int seen = 0;
    for (uint32_t number = 0; number < 4; number++)
      seen |= 1 << effect.zone_of(number);
    check(seen == 15, "a zone that never comes");
    firsts |= 1 << effect.zone_of(0);
  }
  check(firsts == 15, "a zone that never comes first");
}

}  // namespace

int main() {
  runs(kLargeBuild, "large");
  runs(kSmallBuild, "small");
  pipes();
  tours();

  const std::vector<std::string> zones = {"tour", "meadow", "canyon", "neon", "glacier"};
  for (const char *style : {"run", "course", "pipe"}) {
    for (const std::string &zone : zones)
      stateless({{"style", style}, {"zone", zone}});
    for (const char *speed : {"0.25", "1.3", "4"})
      stateless({{"style", style}, {"speed", speed}});
    for (size_t i = 1; i < zones.size(); i++)
      for (size_t j = 1; j < i; j++)
        differs({{"style", style}, {"zone", zones[i]}}, {{"style", style}, {"zone", zones[j]}}, true);
    differs({{"style", style}}, {{"style", style}, {"hud", "false"}}, true);
    differs({{"style", style}}, {{"style", style}, {"speed", "2"}}, true);
  }
  for (const char *style : {"run", "course"}) {
    played({{"style", style}}, 1, 1, 4);
    played({{"style", style}}, 1, 3, 12);
    played({{"style", style}, {"speed", "4"}}, 4, 1, 16);
  }
  differs({}, {{"style", "course"}}, true);
  differs({}, {{"style", "pipe"}}, true);
  differs({}, {{"style", "run"}, {"zone", "tour"}, {"hud", "true"}, {"speed", "1"}}, false);
  differs({}, {{"style", "?"}, {"zone", "?"}}, false);

  std::printf("speedster: %d frames, %d failure(s), %d bytes a run, %d the pipe, %d the rest\n", frames, failures,
              int(sizeof(Run)), int(sizeof(Pipe)), int(sizeof(SpeedsterEffect)));
  return failures ? 1 : 0;
}
