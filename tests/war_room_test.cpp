// Megazillo's war room (megazillo_effects/war_room.h). A frame drawn alone is the one played, in each act, at any speed
// and after years of uptime (a mirror that joins late has only the time and the seed). Every missile leaves from a land
// and falls on another one, before the end of its act, its way on the display. Two rounds are not the same.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/war_room.h"

using megazillo::WarRoomEffect;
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
  Rng rng{20261224};
  WarRoomEffect effect;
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

void missiles() {
  for (uint32_t seed = 1; seed <= 2000; seed++) {
    uint32_t before = 0;
    for (int i = 0; i < WarRoomEffect::kMissiles; i++) {
      const auto m = WarRoomEffect::missile_of(seed, i);
      const std::string name = "seed " + std::to_string(seed) + ", missile " + std::to_string(i) + ": ";
      check(WarRoomEffect::land(m.from_x, m.from_y) && WarRoomEffect::land(m.to_x, m.to_y), name + "not on a land");
      check(m.from_x != m.to_x || m.from_y != m.to_y, name + "falls where it left");
      check(m.leaves >= before, name + "leaves before the one before it");
      check(m.leaves + WarRoomEffect::kFlight < WarRoomEffect::kLaunches, name + "falls after the end of the act");
      before = m.leaves;
      for (int j = 0; j <= 100; j++) {
        const float k = float(j) / 100;
        const float y = float(m.from_y) + float(m.to_y - m.from_y) * k - m.top * 4 * k * (1 - k);
        check(y >= 0 && y < 56, name + "its way leaves the map");
      }
    }
  }
}

}  // namespace

int main() {
  stateless({}, 0, 440, 6);  // two rounds, all of their moments
  for (const uint32_t end : {WarRoomEffect::kAlert, WarRoomEffect::kAlert + WarRoomEffect::kLaunches, WarRoomEffect::kRound})
    stateless({}, end / kStep - 15, 30, 1);
  for (const uint64_t from : {kDay, 24 * kDay, 3650 * kDay})
    stateless({}, from / kStep, 40, 59);
  for (const char *speed : {"0.25", "1.3", "4"})
    stateless({{"speed", speed}}, 0, 60, 41);
  missiles();
  Player one({}, 0), two({}, 0);
  check(one.frame(600) != two.frame(600 + 14000), "two rounds are the same");
  std::printf("war room: %d frames, 2000 rounds of missiles, %d failure(s)\n", frames, failures);
  return failures ? 1 : 0;
}
