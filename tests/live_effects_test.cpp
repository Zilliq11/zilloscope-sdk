// The live effects of the projects that save their state (Effect::saves_state): an effect loaded from another's
// snapshot (save_state, then load_state on a fresh one of the same options), with the same generator and the same
// values from there, draws the same frames; the snapshot's size, for the web channel's messages (1 KB at most each).
// The configurations' own live effects are also followed by a late mirror (join_test.cpp); this one tries the options
// they do not use.
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/marbles.h"

namespace {

using namespace zilloscope;

int g_failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok) {
    std::printf("FAIL %s\n", what.c_str());
    g_failures++;
  }
}

// The effect runs `before` steps with moving values, its state is saved into a second one; both run `after` more:
// the frames that differ, and the snapshot's size.
template <typename Make>
void follows(const std::string &name, int width, int height, Make make, uint32_t before, uint32_t after) {
  std::unique_ptr<Effect> device = make(), mirror = make();
  Canvas device_canvas{uint16_t(width), uint16_t(height)}, mirror_canvas{uint16_t(width), uint16_t(height)};
  Rng device_rng(12345), moving(7);
  device->start(device_canvas, device_rng);
  Sensed sensed;
  auto context = [&](Rng &rng, uint32_t step) {
    return EffectContext{uint64_t(step) * kStepMs, kStepMs, rng, kAllCapabilities, sensed};
  };
  auto shake = [&]() {
    sensed.acceleration[0] = float(int(moving.below(401)) - 200) / 256;
    sensed.acceleration[1] = float(int(moving.below(65)) + 192) / 256;
    if (moving.below(60) == 0)
      sensed.taps++;
  };
  uint32_t step = 0;
  for (; step < before; step++) {
    shake();
    device->draw_step(device_canvas, context(device_rng, step));
  }
  std::vector<uint8_t> state;
  ByteWriter writer(state);
  device->save_state(writer);
  Rng mirror_rng(1);
  mirror->start(mirror_canvas, mirror_rng);
  ByteReader reader(state.data(), state.size());
  check(mirror->load_state(reader) && reader.done(), name + ": its snapshot read back");
  mirror_rng.seed(device_rng.state());
  int different = 0;
  for (uint32_t end = step + after; step < end; step++) {
    shake();
    device->draw_step(device_canvas, context(device_rng, step));
    mirror->draw_step(mirror_canvas, context(mirror_rng, step));
    different += std::memcmp(device_canvas.data(), mirror_canvas.data(), size_t(width) * height * 3) != 0;
  }
  check(different == 0, name + ": the same frames from the snapshot (" + std::to_string(different) + " different)");
  std::printf("%s: snapshot of %zu bytes, %u steps compared\n", name.c_str(), state.size(), after);
}

}  // namespace

int main() {
  for (const char *count : {"34", "80", "4"}) {
    follows(std::string("marbles count ") + count, 192, 64,
            [&]() { return std::unique_ptr<Effect>(new megazillo::MarblesEffect({{"count", count}})); }, 500, 2000);
  }
  // A snapshot of 80 marbles on an effect of 34: refused, nothing changed
  megazillo::MarblesEffect big({{"count", "80"}}), small({{"count", "34"}});
  Canvas canvas(192, 64);
  Rng rng(3);
  big.start(canvas, rng);
  small.start(canvas, rng);
  std::vector<uint8_t> state, before, after;
  ByteWriter writer(state), w1(before), w2(after);
  big.save_state(writer);
  small.save_state(w1);
  ByteReader reader(state.data(), state.size());
  check(!small.load_state(reader), "marbles: a snapshot of another count refused");
  small.save_state(w2);
  check(before == after, "marbles: a refused snapshot changes nothing");
  // Not a number in a snapshot: refused
  std::vector<uint8_t> broken = before;
  const float nan = std::numeric_limits<float>::quiet_NaN();
  std::memcpy(broken.data() + 2, &nan, sizeof nan);
  ByteReader bad(broken.data(), broken.size());
  check(!small.load_state(bad), "marbles: a snapshot with a value that is not a number refused");
  std::printf("live effects: %d failure(s)\n", g_failures);
  return g_failures ? 1 : 0;
}
