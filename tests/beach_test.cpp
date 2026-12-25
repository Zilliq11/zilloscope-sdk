// Megazillo's beach (megazillo_effects/beach.h). In each scene, a frame drawn alone is the one played, at any speed and after
// years of uptime (a mirror that joins late has only the time and the seed). Nessie comes once a minute, whole, in each of
// her outfits; every figure has room in its picture; two seeds do not give the same scene.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/beach.h"

using megazillo::BeachEffect;
using megazillo::beach::Visit;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint64_t kStep = 33, kDay = 86400000;
constexpr const char *kScenes[3] = {"cove", "sky", "waterline"};

int failures = 0, frames = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{kWidth, kHeight};
  Rng rng;
  BeachEffect effect;
  Player(const Params &params, int before, uint32_t seed = 20261225) : rng(seed), effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  std::vector<uint8_t> frame(uint64_t step) {
    effect.render(canvas, step * kStep, uint32_t(kStep), rng);
    return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes);
  }
};

// `count` frames, one every `every` steps, all of them drawn by the same effect; one in `alone` is drawn alone too.
void play(const Params &params, uint64_t from, int count, uint64_t every, int alone) {
  const std::string name = params.at("scene");
  Player player(params, 0x5A);
  for (int i = 0; i < count; i++, frames++) {
    const uint64_t step = from + uint64_t(i) * every;
    const std::vector<uint8_t> played = player.frame(step);
    if (i % alone == 0)
      check(played == Player(params, 0xFF).frame(step), name + " is not the same frame alone, at step " + std::to_string(step));
  }
  check(player.effect.fits(), name + ": a figure does not fit in its picture");
}

// She comes in each minute and is gone before the next; four minutes show her four outfits; she goes both ways.
void visits() {
  int ways[2] = {};
  for (uint32_t seed = 1; seed <= 300; seed++) {
    int outfits = 0;
    for (uint32_t slot = 0; slot < 4; slot++) {
      const uint64_t from = uint64_t(slot) * Visit::kSlot, begins = from + Visit::start_of(seed, slot);
      check(!Visit::at(seed, from).there && !Visit::at(seed, from + Visit::kSlot - 1).there, "she is there between two minutes");
      check(!Visit::at(seed, begins - 1).there && Visit::at(seed, begins).there, "she does not come in time");
      float before = -1;
      bool looks = false;
      for (uint64_t now = begins; now < begins + Visit::kLength; now += kStep) {
        const Visit visit = Visit::at(seed, now);
        check(visit.there && visit.way > -1e-5f && visit.way < 1 + 1e-5f && visit.way > before, "she stops or goes back");
        before = visit.way;
        looks = looks || visit.looks;
      }
      check(looks, "she does not look at us");
      const Visit visit = Visit::at(seed, begins);
      outfits |= 1 << int(visit.outfit);
      ways[visit.right]++;
    }
    check(outfits == 15, "an outfit is missing in four minutes");
  }
  check(ways[0] > 400 && ways[1] > 400, "she always goes the same way");
}

}  // namespace

int main() {
  visits();
  for (const char *scene : kScenes) {
    const Params params{{"scene", scene}};
    Params fast = params;
    fast["speed"] = "2.5";
    play(params, 0, 4000, 2, 40);                       // four minutes: a day of the cove, every outfit
    play(params, 20 * 365 * kDay / kStep, 300, 25, 20);  // after 20 years
    play(fast, 1000, 200, 7, 20);
    for (uint32_t seed = 1; seed <= 12; seed++) {  // her two ways, in every outfit
      Player player(params, 0, seed);
      for (uint64_t step = 0; step < 7400; step += 60, frames++)
        player.frame(step);
      check(player.effect.fits(), std::string(scene) + ": a figure does not fit in its picture");
    }
    check(Player(params, 0, 1).frame(200) != Player(params, 0, 2).frame(200), std::string(scene) + ": two seeds, one scene");
  }
  std::printf("beach: %d frames, %s\n", frames, failures ? "FAILED" : "ok");
  return failures ? 1 : 0;
}
