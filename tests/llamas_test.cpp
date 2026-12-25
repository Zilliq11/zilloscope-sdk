// Megazillo's llamas (megazillo_effects/llamas.h). In each style, a frame drawn alone is the one played, in each visit, at
// any speed and after years of uptime (a mirror that joins late has only the time and the seed). Every visit ends within
// its slot, and all of them come. No llama of the herd jumps from a step to the next; when its mother turns round, the
// baby gallops three laps and a half around her, and stops behind her.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/llamas.h"

using megazillo::LlamasEffect;
using megazillo::llamas::kCoatList;
using megazillo::llamas::kCoats;
using megazillo::llamas::kPi;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint64_t kStep = 33, kDay = 86400000;

int failures = 0, frames = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{kWidth, kHeight};
  Rng rng{20261225};
  LlamasEffect effect;
  Player(const Params &params, int before) : effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  std::vector<uint8_t> frame(uint64_t step) {
    effect.render(canvas, step * kStep, uint32_t(kStep), rng);
    return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes);
  }
};

void stateless(const Params &params, uint64_t from, int count, uint64_t every) {
  Player player(params, 0x5A);
  for (int i = 0; i < count; i++, frames++) {
    const uint64_t step = from + uint64_t(i) * every;
    check(player.frame(step) == Player(params, 0xFF).frame(step), "not the same frame alone, at step " + std::to_string(step));
  }
}

// Each kind of visit, from before its beginning to after its end.
void visits(const char *style) {
  const Params params{{"style", style}};
  const uint32_t seed = Player(params, 0).effect.seed();
  for (int kind = 0; kind < 4; kind++) {
    uint32_t slot = 0;
    while (int(LlamasEffect::event_of(seed, uint64_t(slot) * LlamasEffect::kSlot).visit) != kind)
      slot++;
    const auto event = LlamasEffect::event_of(seed, uint64_t(slot) * LlamasEffect::kSlot);
    const uint64_t first = (uint64_t(slot) * LlamasEffect::kSlot + uint64_t(event.start)) / kStep;
    const int steps = LlamasEffect::length_of(event.visit) / int(kStep);
    stateless(params, first - 3, 8, 1);
    stateless(params, first, steps / 7 + 2, 7);
    stateless(params, first + uint64_t(steps) - 4, 10, 1);
  }
}

void events() {
  int seen[4] = {}, coats[kCoats] = {};
  for (uint32_t seed = 1; seed <= 200; seed++)
    for (uint32_t slot = 0; slot < 50; slot++) {
      const auto event = LlamasEffect::event_of(seed, uint64_t(slot) * LlamasEffect::kSlot);
      seen[int(event.visit)]++;
      coats[event.coat - kCoatList]++;
      check(event.start > 0 && event.start + LlamasEffect::length_of(event.visit) < int32_t(LlamasEffect::kSlot),
            "a visit leaves its slot");
    }
  for (const int count : seen)
    check(count > 500, "a kind of visit hardly comes");
  for (const int count : coats)
    check(count > 300, "a coat is hardly seen");
}

float turn_between(float a, float b) {
  float d = std::fabs(a - b);
  while (d > kPi)
    d = std::fabs(d - 2 * kPi);
  return d;
}

void herd() {
  constexpr float kFastest = 3.5f;  // pixels a step
  int runs = 0;
  for (uint32_t seed = 1; seed <= 40; seed++)
    for (int who = 0; who < LlamasEffect::kHerd; who++) {
      const std::string name = "seed " + std::to_string(seed) + ", llama " + std::to_string(who) + ": ";
      auto before = LlamasEffect::grazer_at(seed, who, 0);
      float laps = 0, angle = 0;
      bool whole = false;  // a run seen from its start
      for (uint64_t step = 1; step < 6000; step++) {
        const auto now = LlamasEffect::grazer_at(seed, who, step * kStep);
        check(std::hypot(now.x - before.x, now.y - before.y) < kFastest, name + "it jumps");
        check(turn_between(now.heading, before.heading) < 0.4f, name + "it turns at once");
        check(now.x > -10 && now.x < kWidth + 10, name + "it leaves the field");
        if (who == LlamasEffect::kBaby) {
          const auto mother = LlamasEffect::grazer_at(seed, LlamasEffect::kMother, step * kStep);
          const float at = std::atan2((now.y - mother.y - 1) / LlamasEffect::kLapHigh, (now.x - mother.x) / LlamasEffect::kLapWide);
          if (now.run >= 0 && before.run < 0)
            laps = 0, whole = true;
          if (now.run >= 0 || before.run >= 0)
            laps += turn_between(at, angle) / (2 * kPi);
          angle = at;
          if (now.run < 0) {
            const float ahead = std::cos(mother.is ? kPi : 0) * (now.x - mother.x);
            if (before.run >= 0 && whole) {
              runs++;
              check(std::fabs(laps - LlamasEffect::kLaps - 0.5f) < 0.05f, name + "not three laps: " + std::to_string(laps));
            }
            if (now.at > 1000)
              check(ahead < -LlamasEffect::kLapWide + 1, name + "not behind its mother");
          }
        }
        before = now;
      }
    }
  check(runs > 200, "the baby hardly runs");
  std::printf("llamas: %d runs around the mother\n", runs);
}

}  // namespace

int main() {
  for (const char *style : {"pixel", "wool", "weaving"}) {
    const Params params{{"style", style}};
    visits(style);
    stateless(params, 0, 100, 1);
    for (const uint64_t from : {kDay, 24 * kDay, 3650 * kDay})
      stateless(params, from / kStep, 30, 59);
    for (const char *speed : {"0.25", "1.3", "4"})
      stateless({{"style", style}, {"speed", speed}}, 0, 60, 41);
  }
  const auto first = Player({{"style", "pixel"}}, 0).frame(100);
  check(Player({}, 0).frame(100) == first, "pixel is not the default");
  check(Player({{"style", "wool"}}, 0).frame(100) != first, "wool looks like pixel");
  check(Player({{"style", "weaving"}}, 0).frame(100) != first, "weaving looks like pixel");
  events();
  herd();
  std::printf("llamas: %d frames, %d failure(s)\n", frames, failures);
  return failures ? 1 : 0;
}
