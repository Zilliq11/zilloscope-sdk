// Megazillo's vu_meter (megazillo_effects/vu_meter.h): what it makes of the sound, against the figures of its mock-up.
// A sudden sound moves the needle past its mark, by no more than it should and never off the scale; the peak holds,
// then falls; silence brings the needles to rest, the lamps down and the tape to a stop, each in its time, and the
// sound brings them back at once. A level that is missing, not a number or out of range breaks nothing. A mirror that
// takes its snapshot draws the same frames after it; a broken snapshot is refused and changes nothing. The pace is the
// option's; every option counts.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include "../components/zilloscope/hash.h"
#include "../components/zilloscope/types.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/vu_meter.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/vu_meter_art.h"

using megazillo::VuEar;
using megazillo::VuMeterEffect;
using namespace zilloscope;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261224;
const Params kDials{}, kDeck{{"style", "cassette"}};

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

using Bytes = std::vector<uint8_t>;

// An effect that starts, over a canvas full of something else, and hears one level at each frame.
struct Player {
  Canvas canvas{kWidth, kHeight};
  Rng rng;
  VuMeterEffect effect;
  uint64_t now{0};
  explicit Player(const Params &params, uint32_t seed = kSeed, int before = 0x5A) : rng(seed), effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  void draw(float loudness) {
    Sensed sensed;
    sensed.loudness = loudness;
    const EffectContext ctx{now, kStepMs, rng, kAllCapabilities, sensed};
    effect.draw_step(canvas, ctx);
    now += kStepMs;
    frames++;
  }
  Bytes frame() const { return Bytes(canvas.data(), canvas.data() + kBytes); }
  Bytes state() const {
    Bytes out;
    ByteWriter writer(out);
    effect.save_state(writer);
    return out;
  }
  bool load(const Bytes &state) {
    ByteReader reader(state.data(), state.size());
    return effect.load_state(reader) && reader.done();
  }
  // The pixels of a rectangle, one after the other.
  Bytes part(int x, int y, int w, int h) const {
    Bytes out;
    for (int j = y; j < y + h; j++)
      out.insert(out.end(), canvas.data() + (j * kWidth + x) * 3, canvas.data() + (j * kWidth + x + w) * 3);
    return out;
  }
};

double mean(const Bytes &bytes) {
  double sum = 0;
  for (const uint8_t b : bytes)
    sum += b;
  return sum / double(bytes.size());
}

// A sound that changes: beats, noise, and silences of 5 s.
float sound(uint32_t step) {
  if (step % 600 >= 450)
    return float(mix32(step) % 9) / 255;
  const float beat = 1 - float(step % 15) / 15;
  return std::min(1.0f, 0.2f + 0.7f * beat * beat + float(mix32(step) % 26) / 255);
}

// ======================= the ear =======================

void sudden() {
  constexpr float kPast = 1.0362f;  // how far the mock-up's needle goes, in parts of the level
  for (const float level : {0.3f, 0.5f, 0.7f, 0.9f, 1.0f}) {
    VuEar ear;
    float top = 0;
    int reached = -1;
    for (int i = 0; i < 300; i++) {
      ear.step(level);
      top = std::max(top, ear.needle);
      if (reached < 0 && ear.needle >= 0.95f * level)
        reached = i;
    }
    const std::string what = "a sudden " + std::to_string(level) + ": ";
    check(std::fabs(top - level * kPast) < 0.001f, what + "the needle goes up to " + std::to_string(top));
    check(reached == 5, what + "there after " + std::to_string(reached) + " steps");
    check(std::fabs(ear.needle - level) < 0.001f, what + "it does not settle");
  }
  VuEar ear;  // whatever the sound, on the scale
  for (uint32_t i = 0; i < 20000; i++) {
    ear.step(mix32(i / 7) & 1 ? 1.0f : 0.0f);
    check(ear.needle >= -0.02f && ear.needle <= 1.04f && ear.peak >= 0 && ear.peak <= 1 && ear.high >= 0 &&
              ear.high <= 1 && ear.glow >= 0 && ear.glow <= 1 && ear.awake >= 0.3f && ear.awake <= 1,
          "off the scale");
  }
}

void peak() {
  VuEar ear;
  for (int i = 0; i < 100; i++)
    ear.step(0.1f);
  ear.step(0.9f);
  const float held = ear.peak;
  check(held > 0.55f && held < 0.6f && ear.high == 0.9f, "a short sound does not mark the peak");
  check(ear.over == 10, "the red lamp does not light");
  for (int i = 0; i < 14; i++) {
    ear.step(0.1f);
    check(ear.peak == held && ear.high == 0.9f, "the peak does not hold");
  }
  check(ear.over == 0, "the red lamp stays on");
  float last = held;
  for (int i = 0; i < 100; i++) {
    ear.step(0.1f);
    check(ear.peak < last, "the peak does not fall");
    last = ear.peak;
    check((i < 10) == (ear.high == 0.9f), "the mark of the bar holds 24 steps");
  }
  check(ear.peak < 0.15f && ear.high == 0.1f, "the peak does not come back");
}

void silence() {
  for (const float level : {0.8f, 1.0f}) {
    VuEar ear;
    for (int i = 0; i < 100; i++)
      ear.step(level);
    check(ear.awake == 1, "the lamps are not lit");
    int needle = 0, second = 0, high = 0, glow = 0, dimmer = -1, dim = 0;
    for (int i = 1; i <= 600; i++) {  // the steps after which each is, for good, where it should be
      ear.step(0);
      if (std::fabs(ear.needle) > 0.01f)
        needle = i;
      if (ear.peak > 0.02f)
        second = i;
      if (ear.high > 0)
        high = i;
      if (ear.glow > 0.02f)
        glow = i;
      if (dimmer < 0 && ear.awake < 1)
        dimmer = i;
      if (ear.awake > 0.35f)
        dim = i;
    }
    const std::string what = "silence after " + std::to_string(level) + ": ";
    check(needle <= 12, what + "the needle rests after " + std::to_string(needle));
    check(second >= 90 && second <= 110, what + "the peak rests after " + std::to_string(second));
    check(high >= 85 && high <= 110, what + "the mark of the bar rests after " + std::to_string(high));
    check(glow <= 54, what + "the glow rests after " + std::to_string(glow));
    check(dimmer == VuEar::kDim + 1, what + "the lamps go down from " + std::to_string(dimmer));
    check(dim >= 200 && dim <= 221, what + "the lamps are down after " + std::to_string(dim));
    check(ear.needle == ear.needle && std::fabs(ear.needle) < 1e-6f && ear.awake < 0.301f, what + "not at rest");
    int back = 0;
    for (; back < 50 && ear.awake <= 0.95f; back++)
      ear.step(0.5f);
    check(back <= 12, what + "the lamps come back after " + std::to_string(back));
  }
}

// ======================= the pictures =======================

// The windows of the two dials, and what is lit outside them: the pilot light and the red lamp.
bool moves(int x, int y) {
  const bool window = y >= 5 && y < 59 && ((x >= 4 && x < 84) || (x >= 108 && x < 188));
  return window || (x >= 87 && x <= 105 && y >= 43 && y <= 61) || (x >= 170 && y >= 42);
}

void dials() {
  for (const megazillo::vu::Finish &finish : megazillo::vu::kFinishes) {
    const std::string name = std::string(finish.name) + ": ";
    Player player({{"finish", finish.name}});
    player.draw(0);
    const Bytes first = player.frame(), at_rest = player.part(108, 5, 80, 54);
    // Loud, silent and loud again: nothing is drawn out of the windows
    for (uint32_t i = 0; i < 1300; i++) {
      player.draw(i < 200 ? 1.0f : i < 700 ? 0.0f : float(mix32(i / 9) % 256) / 255);
      const uint8_t *p = player.canvas.data();
      bool same = true;
      for (int y = 0; y < kHeight; y++)
        for (int x = 0; x < kWidth; x++)
          same &= moves(x, y) || std::memcmp(p + (y * kWidth + x) * 3, first.data() + (y * kWidth + x) * 3, 3) == 0;
      check(same, name + "frame " + std::to_string(i) + ": the front is touched");
    }
    // The lamps go down, both windows, and come back
    Player lamps({{"finish", finish.name}});
    for (int i = 0; i < 60; i++)
      lamps.draw(0.3f);
    for (int i = 0; i < 89; i++)
      lamps.draw(0);
    const double lit = mean(lamps.part(4, 5, 80, 54)), lit_too = mean(lamps.part(108, 5, 80, 54));
    for (int i = 0; i < 300; i++)
      lamps.draw(0);
    const double low = mean(lamps.part(4, 5, 80, 54)) / lit, low_too = mean(lamps.part(108, 5, 80, 54)) / lit_too;
    check(low < 0.72 && low > 0.45 && low_too < 0.72 && low_too > 0.45,
          name + "the lamps in the silence: " + std::to_string(low));
    const Bytes still = lamps.frame();
    lamps.draw(0);
    check(lamps.frame() == still, name + "something still moves in the silence");
    for (int i = 0; i < 14; i++)
      lamps.draw(0.06f);
    check(mean(lamps.part(4, 5, 80, 54)) / lit > 0.95, name + "the lamps do not come back");
  }
}

void tape() {
  Player player(kDeck);
  // The left reel, the counter, the keys to play and to stop
  const auto reel = [&]() { return player.part(24, 24, 14, 15); };
  const auto counter = [&]() { return player.part(173, 29, 14, 9); };
  const auto play_down = [&]() { return mean(player.part(140, 47, 12, 1)) < 60; };  // the gap above a key that is down
  const auto stop_down = [&]() { return mean(player.part(174, 47, 12, 1)) < 60; };
  int turns = 0;
  for (int i = 0; i < 100; i++) {
    const Bytes before = reel();
    player.draw(0.5f);
    turns += reel() != before;
    check(play_down() && !stop_down(), "the keys while it plays");
  }
  check(turns >= 90, "the tape turns on " + std::to_string(turns) + " frames of 100");
  Bytes last = reel(), count = counter();
  int turned = 0, stop_from = 0, stop_to = 0, played = 0;
  for (int i = 1; i <= 400; i++) {
    player.draw(0);
    const Bytes now = reel(), counted = counter();
    if (now != last || counted != count)
      turned = i;
    last = now, count = counted;
    if (stop_down()) {
      stop_from = stop_from ? stop_from : i;
      stop_to = i;
    }
    if (play_down())
      played = i;
  }
  check(turned > VuEar::kStop && turned <= 131, "the tape stops after " + std::to_string(turned));
  check(played > VuEar::kStop && played <= 105, "the key to play comes up after " + std::to_string(played));
  check(stop_from == played + 1 && stop_to == VuEar::kStop + 29, "the key to stop goes down from " +
        std::to_string(stop_from) + " to " + std::to_string(stop_to));
  int again = 0;
  for (; again < 50 && !play_down(); again++) {
    player.draw(0.5f);
    check(!stop_down(), "the key to stop goes down as it starts again");
  }
  check(again <= 5, "the tape starts again after " + std::to_string(again));
  // Hours of it: the counter and the tape come round, and what it remembers stays what it can read back
  Player long_one({{"style", "cassette"}, {"speed", "4"}});
  for (int i = 0; i < 30000; i++) {
    long_one.draw(0.4f);
    if (i % 500 == 0)
      check(long_one.load(long_one.state()), "its own snapshot refused after " + std::to_string(i));
  }
}

// ======================= a level that is wrong =======================

void wrong_levels() {
  const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
  struct Case {
    float level, as;
  };
  for (const Params &params : {kDials, kDeck})
    for (const Case &c : {Case{nan, 0}, Case{-inf, 0}, Case{-3, 0}, Case{inf, 1}, Case{7, 1}, Case{1e30f, 1}}) {
      Player wrong(params), right(params);
      for (uint32_t i = 0; i < 400; i++) {
        const bool bad = i % 150 >= 40;
        wrong.draw(bad ? c.level : sound(i));
        right.draw(bad ? c.as : sound(i));
        check(wrong.frame() == right.frame(), text(params) + "a level of " + std::to_string(c.level));
      }
    }
  Player player(kDials);
  const EffectCapabilities uses = player.effect.capabilities();
  check(uses.required == capability_bit(Capability::MIC) && uses.live == uses.required && uses.optional == 0,
        "the microphone is not required, or not live");
}

// ======================= the snapshot =======================

void snapshots() {
  for (const char *style : {"dials", "cassette"})
    for (const char *speed : {"0.25", "0.6", "1", "1.7", "4"})
      for (const int before : {1, 2, 97, 520, 700}) {
        const Params params{{"style", style}, {"speed", speed}};
        Player device(params), mirror(params, 1, 0xA5);  // started with other draws: the snapshot says them all
        uint32_t step = 0;
        for (; step < uint32_t(before); step++)
          device.draw(sound(step));
        for (int i = 0; i < 33; i++)
          mirror.draw(0.9f);  // it had gone another way
        const Bytes state = device.state();
        check(state.size() < 200, "a snapshot of " + std::to_string(state.size()) + " bytes");
        check(mirror.load(state), text(params) + "its snapshot refused");
        check(mirror.state() == state, text(params) + "its snapshot not read back");
        mirror.now = device.now;
        int different = 0;
        for (int i = 0; i < 700; i++, step++) {
          device.draw(sound(step));
          mirror.draw(sound(step));
          different += device.frame() != mirror.frame();
        }
        check(different == 0, text(params) + std::to_string(different) + " frames differ after a snapshot");
      }
}

void broken_snapshots() {
  const float bad[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1e20f, 1e20f};
  const Params all[] = {kDials, kDeck};
  for (int which = 0; which < 2; which++) {
    Player device(all[which]), other(all[1 - which]), mirror(all[which]);
    for (uint32_t i = 0; i < 300; i++) {
      device.draw(sound(i));
      other.draw(sound(i));
      mirror.draw(sound(i + 7));
    }
    const Bytes state = device.state(), kept = mirror.state();
    const std::string what = text(all[which]);
    const auto refused = [&](const Bytes &bytes, const std::string &why) {
      check(!mirror.load(bytes), what + "a snapshot taken, " + why);
      check(mirror.state() == kept, what + "a refused snapshot changes something, " + why);
    };
    refused(other.state(), "of the other machine");
    for (size_t size = 0; size < state.size(); size++)
      refused(Bytes(state.begin(), state.begin() + long(size)), "cut at " + std::to_string(size));
    Bytes longer = state;
    longer.push_back(0);
    refused(longer, "too long");
    // Each float: 8 of the ear after the machine's byte, then 4 bytes, the machine's draw, its own floats
    std::vector<size_t> floats;
    for (size_t i = 0; i < 8; i++)
      floats.push_back(1 + i * 4);
    for (size_t i = 0; i < (which ? 4u : 2u); i++)
      floats.push_back(1 + 32 + 4 + 1 + i * 4);
    for (const size_t at : floats)
      for (const float value : bad) {
        Bytes broken = state;
        std::memcpy(broken.data() + at, &value, sizeof(value));
        refused(broken, "a value of " + std::to_string(value) + " at " + std::to_string(at));
      }
    // Any byte: refused, or good enough to go on
    Rng noise(5);
    for (int i = 0; i < 400; i++) {
      Bytes broken = state;
      const size_t at = 1 + noise.below(uint32_t(state.size() - 1));
      broken[at] = uint8_t(noise.next() >> 8);
      Player taker(all[which]);
      if (taker.load(broken))
        for (int k = 0; k < 5; k++)
          taker.draw(0.7f);
    }
  }
  Player cream({{"finish", "cream"}}), blue({{"finish", "blue"}});
  cream.draw(0.5f);
  check(!blue.load(cream.state()), "blue dials take the snapshot of cream ones");
}

// ======================= the options =======================

void paces() {
  // The deck has no blur: at another speed, on the same sound, the frames are those of speed 1 at another time. Every
  // four steps hear one level: a frame at speed 4, sixteen at 0.25.
  std::vector<Bytes> usual;
  Player one(kDeck);
  for (uint32_t i = 0; i < 800; i++) {
    one.draw(sound((i + 3) / 4));
    usual.push_back(one.frame());
  }
  Player four({{"style", "cassette"}, {"speed", "4"}}), slow({{"style", "cassette"}, {"speed", "0.25"}});
  int same = 0;
  for (uint32_t i = 0; i < 200; i++) {
    four.draw(sound(i));
    same += four.frame() == usual[i * 4];
  }
  check(same == 200, "speed 4: " + std::to_string(same) + " frames of 200 are those of speed 1");
  same = 0;
  for (uint32_t i = 0; i < 799; i++) {
    slow.draw(sound(((i + 3) / 4 + 3) / 4));
    if (i % 4 == 0)
      same += slow.frame() == usual[i / 4];
  }
  check(same == 200, "speed 0.25: " + std::to_string(same) + " frames of 200 are those of speed 1");
  // Slow needles go on at every frame
  Player needles({{"finish", "cream"}, {"speed", "0.25"}});
  needles.draw(0);
  Bytes last = needles.frame();
  for (int i = 0; i < 12; i++) {
    needles.draw(0.6f);
    check(needles.frame() != last, "speed 0.25: a needle waits");
    last = needles.frame();
  }
  // After years, or from anywhere: no more steps than for one frame
  for (const uint64_t now : {uint64_t(0), uint64_t(33), uint64_t(3650) * 86400000 / 33 * 33}) {
    Player late({{"speed", "4"}});
    late.now = now;
    for (int i = 0; i < 10; i++)
      late.draw(0.5f);
  }
}

void options() {
  const auto look = [](const Params &params, uint32_t seed) {
    Player player(params, seed);
    player.draw(0.3f);
    return player.frame();
  };
  std::set<Bytes> fixed, drawn, tapes;
  for (const megazillo::vu::Finish &finish : megazillo::vu::kFinishes) {
    const Bytes picture = look({{"finish", finish.name}}, 1);
    fixed.insert(picture);
    check(look({{"finish", finish.name}, {"style", "dials"}}, 99) == picture, "a finish asked for depends on the seed");
  }
  check(fixed.size() == size_t(megazillo::vu::kFinishCount), "two finishes look the same");
  for (uint32_t seed = 1; seed < 60; seed++) {
    drawn.insert(look(kDials, mix32(seed)));
    Player deck(kDeck, mix32(seed));
    deck.draw(0.3f);
    tapes.insert(deck.part(13, 9, 60, 13));
  }
  check(drawn == fixed, "random: not all the finishes, or others");
  check(tapes.size() == size_t(megazillo::vu::kTapeCount), "not all the tapes are drawn");
  for (const Params &params : {kDials, kDeck}) {  // the whole picture is drawn, whatever was there
    Player a(params, 3, 0), b(params, 3, 255);
    for (uint32_t i = 0; i < 20; i++) {
      a.draw(sound(i));
      b.draw(sound(i));
      check(a.frame() == b.frame(), text(params) + "what was there shows");
    }
  }
}

}  // namespace

int main() {
  sudden();
  peak();
  silence();
  dials();
  tape();
  wrong_levels();
  snapshots();
  broken_snapshots();
  paces();
  options();
  std::printf("vu meter: %d frames, %d failure(s)\n", frames, failures);
  return failures ? 1 : 0;
}
