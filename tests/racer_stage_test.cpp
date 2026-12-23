// The stages of Megazillo's racer (megazillo_effects/racer.h), over many seeds, for the three vehicles and in every
// place: no other vehicle ever touches ours, nor goes through another one that can be seen, the road is one that can be
// driven, the grand prix always ends first, and a stage is the same whatever was asked before. Then the effect itself:
// a frame is the same alone as after all the others (a mirror that joins late has only the time and the seed), and
// every option changes the picture.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/racer.h"

using megazillo::RacerEffect;
using megazillo::RacerStage;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;

namespace {

constexpr int kSlot = RacerStage::kSlot;
constexpr float kInView = 200;  // metres: further, a vehicle is a pixel or two

int failures = 0, frames = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

// ======================= the stages =======================

struct Margins {
  float beside{99}, between{99}, drift{0}, x{0};  // the least room beside us and between two others, our largest moves
  int others{0};
};

// Drives a stage, half a step at a time; the first fault found, empty when none.
std::string drive(const RacerStage &stage, Margins &margins) {
  std::string fault;
  const auto wrong = [&fault](const char *what, float t) {
    if (fault.empty())
      fault = std::string(what) + " at step " + std::to_string(t);
  };
  const int others = stage.other_count();
  margins.others = std::max(margins.others, others);
  float last_x = stage.x(0), last_z = -0.001f;
  int last_rank = 99;
  for (int half = 0; half < kSlot * 2; half++) {
    const float t = float(half) / 2, x = stage.ours(t), z = stage.distance(t);
    if (z < last_z)
      wrong("going backwards", t);
    if (std::fabs(stage.x(t) - last_x) > 0.25f)
      wrong("a jump to the side", t);
    if (std::fabs(x) + stage.width() / 2 > RacerStage::kHalf)
      wrong("off the road", t);
    last_x = stage.x(t);
    last_z = z;
    margins.drift = std::max(margins.drift, std::fabs(stage.drift(t)));
    margins.x = std::max(margins.x, std::fabs(x));
    float gaps[64];
    for (int i = 0; i < others; i++) {
      const RacerStage::Other &other = stage.other(i);
      const float gap = gaps[i] = stage.gap(other, t);
      // Side by side: the back of each one before the front of the other. Ours is kAhead in front of the camera.
      if (gap >= RacerStage::kAhead + stage.length() || gap + RacerStage::length_of(other.body) <= RacerStage::kAhead)
        continue;
      const float room = std::fabs(other.x - x) - (RacerStage::width_of(other.body) + stage.width()) / 2;
      margins.beside = std::min(margins.beside, room);
      if (room <= 0.1f)
        wrong("another vehicle touches ours", t);
    }
    for (int i = 0; i < others; i++)
      for (int j = 0; j < i; j++) {
        const RacerStage::Other &a = stage.other(i), &b = stage.other(j);
        if (gaps[i] < 0 || gaps[j] < 0 || std::min(gaps[i], gaps[j]) > kInView || std::fabs(a.x - b.x) > 2)
          continue;
        const float room = gaps[i] > gaps[j] ? gaps[i] - gaps[j] - RacerStage::length_of(b.body)
                                             : gaps[j] - gaps[i] - RacerStage::length_of(a.body);
        margins.between = std::min(margins.between, room);
        if (room <= 0)
          wrong("a vehicle through another one", t);
      }
    if (stage.race()) {
      const int rank = stage.rank(t);
      if (rank > last_rank)
        wrong("a place lost", t);
      if (t <= RacerStage::kLights && (z != 0 || rank != others + 1))
        wrong("off before the lights", t);
      if (t >= RacerStage::kFinish && rank != 1)
        wrong("not the first one at the finish", t);
      last_rank = rank;
    }
  }
  for (int i = 0; i < others; i++)
    if (stage.gap(stage.other(i), float(kSlot)) > 0)
      wrong("a vehicle left in front", kSlot);
  if (std::fabs(stage.x(float(kSlot))) > 0.001f || std::fabs(stage.x(0)) > 0.001f)
    wrong("not in the middle where two stages meet", 0);
  if (stage.high(0) != 0 || std::fabs(stage.high(stage.slices())) > 0.001f)
    wrong("not level where two stages meet", 0);
  return fault;
}

bool same(const RacerStage &a, const RacerStage &b) {
  if (a.place() != b.place() || a.other_count() != b.other_count())
    return false;
  for (int i = 0; i < RacerStage::kSlices; i++)
    for (int side = 0; side < 2; side++)
      if (a.bend(i) != b.bend(i) || a.high(i) != b.high(i) || a.thing(i, side).kind != b.thing(i, side).kind ||
          a.thing(i, side).away != b.thing(i, side).away)
        return false;
  for (int t = 0; t < kSlot; t += 7) {
    if (a.x(float(t)) != b.x(float(t)) || a.distance(float(t)) != b.distance(float(t)))
      return false;
    for (int i = 0; i < a.other_count(); i++)
      if (a.gap(a.other(i), float(t)) != b.gap(b.other(i), float(t)) || a.other(i).paint != b.other(i).paint)
        return false;
  }
  return true;
}

void stages(RacerStage::Vehicle vehicle, const char *name) {
  constexpr uint32_t kStages = 160;
  static RacerStage played(RacerStage::CAR), alone(RacerStage::CAR);
  played = RacerStage(vehicle);
  Margins margins;
  int places[RacerStage::kPlaces + 1] = {};
  for (uint32_t i = 0; i < kStages; i++) {
    const uint32_t seed = i * 7919 + 1, number = i % 64;
    played.begin(seed, number);
    places[played.place()]++;
    const std::string fault = drive(played, margins);
    check(fault.empty(), std::string(name) + ", seed " + std::to_string(seed) + ", stage " + std::to_string(number) +
                             ": " + fault);
    if (i % 16 == 0) {
      alone = RacerStage(vehicle);
      alone.begin(seed, number);
      check(same(played, alone), std::string(name) + ": not the same stage alone");
    }
  }
  for (int place = 0; place <= RacerStage::kPlaces; place++)
    check((places[place] > 0) == (played.race() == (place == RacerStage::CIRCUIT)), "a place that never comes");
  for (int stay = 0; stay < RacerStage::kPlaces; stay++)  // one place for good, but not one stage
    for (uint32_t number = 0; number < 8; number++) {
      played.begin(5, number, stay);
      check(played.place() == (played.race() ? int(RacerStage::CIRCUIT) : stay), "a stage in the place to stay in");
      check(drive(played, margins).empty(), "a stage in the place to stay in: a fault");
    }
  std::printf("%s: at least %.2f m beside us, %.1f m between two others, %.2f m from the middle at most, %.2f m a step "
              "to the side, %d others at most\n",
              name, double(margins.beside), double(margins.between), double(margins.x), double(margins.drift),
              margins.others);
}

// ======================= the frames =======================

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261223;
constexpr uint64_t kStep = 33, kDay = 86400000;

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
  RacerEffect effect(params);
  effect.start(canvas, rng);
  std::memset(canvas.data(), 0x5A, kBytes);
  effect.render(canvas, now, uint32_t(kStep), rng);
  return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes);
}

void stateless(const Params &params) {
  Canvas canvas(kWidth, kHeight);
  Rng rng(kSeed);
  RacerEffect effect(params);
  effect.start(canvas, rng);
  for (const uint64_t from : {uint64_t(0), kDay, 24 * kDay, 3650 * kDay})
    for (uint64_t i = 0; i < 60; i++) {
      const uint64_t now = (from / kStep + i * 97) * kStep;  // 3.2 s apart, over four stages
      effect.render(canvas, now, uint32_t(kStep), rng);
      frames++;
      check(std::memcmp(canvas.data(), alone(params, now).data(), kBytes) == 0,
            text(params) + "not the same frame alone, at " + std::to_string(now) + " ms");
    }
}

void differs(const Params &a, const Params &b, bool expected) {
  const uint64_t now = 300 * kStep;
  check((alone(a, now) != alone(b, now)) == expected,
        text(a) + "against " + text(b) + (expected ? "the same picture" : "another picture"));
}

}  // namespace

int main() {
  stages(RacerStage::CAR, "car");
  stages(RacerStage::MOTORBIKE, "motorbike");
  stages(RacerStage::FORMULA, "formula");

  const std::vector<std::string> styles = {"tour", "coast", "desert", "city", "alps"};
  for (const char *vehicle : {"car", "motorbike", "formula"}) {
    for (const std::string &style : styles)
      stateless({{"vehicle", vehicle}, {"style", style}});
    for (const char *speed : {"0.25", "1.3", "4"})
      stateless({{"vehicle", vehicle}, {"speed", speed}});
    differs({{"vehicle", vehicle}}, {{"vehicle", vehicle}, {"hud", "false"}}, true);
    differs({{"vehicle", vehicle}}, {{"vehicle", vehicle}, {"speed", "2"}}, true);
  }
  for (size_t i = 1; i < styles.size(); i++)
    for (size_t j = 1; j < i; j++) {
      differs({{"style", styles[i]}}, {{"style", styles[j]}}, true);
      differs({{"vehicle", "formula"}, {"style", styles[i]}}, {{"vehicle", "formula"}, {"style", styles[j]}}, false);
    }
  differs({}, {{"vehicle", "motorbike"}}, true);
  differs({}, {{"vehicle", "formula"}}, true);
  differs({}, {{"vehicle", "car"}, {"style", "tour"}, {"hud", "true"}, {"speed", "1"}}, false);
  differs({}, {{"vehicle", "?"}, {"style", "?"}}, false);

  std::printf("racer: %d frames, %d failure(s), %d bytes a stage, %d in all\n", frames, failures,
              int(sizeof(RacerStage)), int(sizeof(RacerEffect)));
  return failures ? 1 : 0;
}
