// Megazillo's ducks (megazillo_effects/ducks.h). In each style, a frame drawn alone is the one played, whatever the options,
// at any speed and after years of uptime (a mirror that joins late has only the time and the seed); two seeds do not give
// the same scene; every duck, in every pose and every costume, has room in its picture; the options are seen.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/ducks.h"

using megazillo::DucksEffect;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;
namespace ducks = megazillo::ducks;

namespace {

constexpr size_t kBytes = size_t(ducks::kWidth) * ducks::kHeight * 3;
constexpr uint64_t kStep = 33, kDay = 86400000;
constexpr const char *kStyles[5] = {"pond", "bath", "dance", "squadron", "popart"};

int failures = 0, frames = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

std::string text_of(const Params &params) {
  std::string text;
  for (const auto &option : params)
    text += option.first + "=" + option.second + " ";
  return text;
}

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{ducks::kWidth, ducks::kHeight};
  Rng rng;
  DucksEffect effect;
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
  Player player(params, 0x5A);
  for (int i = 0; i < count; i++, frames++) {
    const uint64_t step = from + uint64_t(i) * every;
    const std::vector<uint8_t> played = player.frame(step);
    if (i % alone == 0)
      check(played == Player(params, 0xFF).frame(step),
            text_of(params) + "is not the same frame alone, at step " + std::to_string(step));
  }
  check(player.effect.whole(), text_of(params) + "a duck does not fit in its picture");
}

Params with(Params params, const char *option, const std::string &value) {
  params[option] = value;
  return params;
}

// Every costume and every plumage in the poses that the scenes do not all reach.
void poses() {
  for (const int scale : {62, 100, 130, 190}) {
    ducks::Flock flock;
    flock.start(1, scale);
    for (int hat = 0; hat <= ducks::BARE; hat++)
      for (int plumage = 0; plumage < ducks::PRINT + ducks::kPrints; plumage++)
        for (int i = 0; i < 24; i++) {
          ducks::Pose pose;
          pose.scale = int16_t(scale);
          pose.hat = int16_t(hat);
          pose.plumage = int16_t(plumage);
          pose.beak = int16_t(i % 4);
          pose.eye = int16_t(i % 5);
          pose.squash = int16_t(i % 5 - 2);
          pose.frame = int16_t(i % 4);
          pose.tilt = int16_t(i * 32 % 256);
          pose.front = int16_t(i % 2);
          pose.back = int16_t(i % 4 == 3);
          pose.left_wing = pose.right_wing = int16_t(i * 16 % 144);
          pose.wing = int16_t(i % 9);
          pose.flies = int16_t(i % 3 == 0);
          pose.extra = int16_t(i % 4);
          flock.pose(0, pose);
        }
    check(flock.whole(), "a pose does not fit in its picture, at " + std::to_string(scale));
  }
}

}  // namespace

int main() {
  for (const char *style : kStyles) {
    const Params params{{"style", style}};
    play(params, 0, 1500, 2, 30);                            // a day of the sky, every scene
    play(params, 20 * 365 * kDay / kStep, 200, 7, 20);       // after 20 years
    play(with(params, "speed", "2.5"), 1000, 200, 7, 20);
    for (const char *count : {"2", "3", "4", "5", "7", "8", "9"})
      play(with(params, "ducks", count), 0, 240, 11, 40);
    check(Player(params, 0, 1).frame(200) != Player(params, 0, 2).frame(200), std::string(style) + ": two seeds, one scene");
  }
  // An option that says something is seen in the styles it is for.
  const auto seen = [](const char *style, const char *option, const char *value) {
    const Params plain{{"style", style}}, changed = with(plain, option, value);
    Player a(plain, 0), b(changed, 0);
    bool differs = false;
    for (uint64_t step = 0; step < 1300 && !differs; step += 10)
      differs = a.frame(step) != b.frame(step);
    check(differs, text_of(changed) + "changes nothing");
    play(changed, 5, 100, 13, 25);
  };
  for (const char *style : kStyles) {
    for (const char *costume : {"none", "party", "crown", "top_hat", "pirate", "cap", "propeller", "viking", "santa", "bow",
                                "shades"})
      seen(style, "costume", costume);
    for (const char *word : {"coin", "none"})
      seen(style, "quack", word);
    seen(style, "gags", "false");
    if (std::string(style) != "popart")
      for (const char *plumage : {"yellow", "white", "mallard", "pink", "blue"})
        seen(style, "plumage", plumage);
  }
  for (const char *style : {"pond", "squadron"})
    for (const char *time : {"day", "sunset", "night"})
      seen(style, "time", time);
  for (const char *bubbles : {"0", "30"})
    seen("bath", "bubbles", bubbles);
  poses();
  std::printf("ducks: %d frames, %s\n", frames, failures ? "FAILED" : "ok");
  return failures ? 1 : 0;
}
