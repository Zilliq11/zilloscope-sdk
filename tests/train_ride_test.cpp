// Megazillo's trains (megazillo_effects/train.h): each of the six in each of the six landscapes, and the tour, draws
// the same frame alone at any time as after all the others, at any speed and after years of uptime (a mirror that joins
// late has only the time and the seed); every option changes the picture, and a value that is not one is the default.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/train.h"

using megazillo::TrainEffect;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261223;
constexpr uint64_t kStep = 33, kDay = 86400000;

const std::vector<std::string> kStyles = {"tour", "steam", "bullet", "freight", "night", "frontier", "metro"};
const std::vector<std::string> kLandscapes = {"own", "country", "bay", "plains", "north", "desert", "city"};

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

// The frame of a train that starts, and is drawn once, `now` ms later, over a canvas full of something else.
std::vector<uint8_t> alone(const Params &params, uint64_t now) {
  Canvas canvas(kWidth, kHeight);
  Rng rng(kSeed);
  TrainEffect effect(params);
  effect.start(canvas, rng);
  std::memset(canvas.data(), 0x5A, kBytes);
  effect.render(canvas, now, uint32_t(kStep), rng);
  return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes);
}

void stateless(const Params &params) {
  Canvas canvas(kWidth, kHeight);
  Rng rng(kSeed);
  TrainEffect effect(params);
  effect.start(canvas, rng);
  for (const uint64_t from : {uint64_t(0), kDay, 24 * kDay, 3650 * kDay})
    for (uint64_t i = 0; i < 16; i++) {
      const uint64_t now = (from / kStep + i * 97) * kStep;  // 3.2 s apart: a chapter of the tour, its cliffs
      effect.render(canvas, now, uint32_t(kStep), rng);
      frames++;
      check(std::memcmp(canvas.data(), alone(params, now).data(), kBytes) == 0,
            text(params) + "not the same frame alone, at " + std::to_string(now) + " ms");
    }
}

void differs(const Params &a, const Params &b, uint64_t now, bool expected) {
  check((alone(a, now) != alone(b, now)) == expected,
        text(a) + "against " + text(b) + (expected ? "the same picture" : "another picture"));
}

}  // namespace

int main() {
  for (const std::string &style : kStyles) {
    for (const std::string &landscape : kLandscapes)
      stateless({{"style", style}, {"landscape", landscape}});
    for (const char *speed : {"0.25", "1.3", "4"})
      stateless({{"style", style}, {"speed", speed}});
    for (const char *light : {"morning", "day", "evening", "night"})
      stateless({{"style", style}, {"light", light}, {"weather", "false"}});
  }

  const uint64_t now = 600 * kStep;
  for (size_t i = 1; i < kStyles.size(); i++)
    for (size_t j = 1; j < i; j++) {
      differs({{"style", kStyles[i]}}, {{"style", kStyles[j]}}, now, true);
      differs({{"landscape", kLandscapes[i]}}, {{"landscape", kLandscapes[j]}}, now, true);
    }
  differs({{"style", "steam"}, {"light", "day"}}, {{"style", "steam"}, {"light", "night"}}, now, true);
  // The city is always at night.
  differs({{"style", "metro"}, {"light", "day"}}, {{"style", "metro"}, {"light", "night"}}, now, false);
  differs({{"style", "night"}}, {{"style", "night"}, {"weather", "false"}}, now, true);
  differs({}, {{"style", "tour"}, {"landscape", "own"}, {"light", "cycle"}, {"weather", "true"}}, now, false);
  differs({}, {{"style", "?"}, {"landscape", "?"}, {"light", "?"}}, now, false);

  std::printf("train ride: %d frames, %d failures\n", frames, failures);
  return failures ? 1 : 0;
}
