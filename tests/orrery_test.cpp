// Megazillo's orrery (megazillo_effects/orrery.h), in its two styles. The bodies of its art are whole and can be
// written; the names and the figures on the display are theirs; each style shows all of its bodies in turn, or stays
// with the one it is told; nothing jumps from a step to the next, the zoom, the text nor the picture, from a body to
// the next too; no map is painted late while it plays; a frame is the same alone as after all the others, after years
// too (a mirror that joins late has only the time and the seed); every option counts.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/orrery.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/orrery_journey.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/orrery_low.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/pen.h"

using megazillo::OrreryEffect;
using megazillo::Pen;
using megazillo::orrery::Body;
using megazillo::orrery::BodyArt;
using megazillo::orrery::Journey;
using megazillo::orrery::kBodies;
using megazillo::orrery::kBodyCount;
using megazillo::orrery::kWorlds;
using megazillo::orrery::LowOrbit;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rgb;
using zilloscope::Rng;
namespace orrery = megazillo::orrery;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261224;
constexpr uint64_t kStep = 33, kDay = 86400000, kYears = 3650 * kDay;
constexpr int kStop = Journey::kStop, kWorld = LowOrbit::kWorld;
constexpr Rgb kFigures(214, 224, 240);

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

bool low(const Params &params) {
  const auto style = params.find("style");
  return style != params.end() && style->second == "orbit";
}
int turn_of(const Params &params) { return low(params) ? kWorld : kStop; }

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{kWidth, kHeight};
  Rng rng;
  OrreryEffect effect;
  explicit Player(const Params &params, uint32_t seed = kSeed, int before = 0x5A) : rng(seed), effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  void draw(uint64_t now) { effect.render(canvas, now, uint32_t(kStep), rng); }
  std::vector<uint8_t> frame() { return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes); }
  Body body(uint64_t turn) const {
    return effect.low() ? effect.low()->body_of(turn) : effect.journey()->body_of(turn);
  }
};

std::vector<uint8_t> alone(const Params &params, uint64_t now, uint32_t seed = kSeed, int before = 0x5A) {
  Player player(params, seed, before);
  player.draw(now);
  return player.frame();
}

// ======================= the art =======================

void art() {
  for (int i = 0; i < kBodyCount; i++) {
    const BodyArt &body = kBodies[i];
    const std::string key = body.key;
    const auto written = [&](const char *line) {
      check(*line, key + ": an empty line");
      for (const char *c = line; *c; c++)
        check(*c == ' ' || megazillo::pen::letter(*c), key + ": the pen has no " + *c + " for \"" + line + "\"");
    };
    written(body.name);
    if (i < Journey::kStops)
      for (const char *figure : body.figures)
        written(figure);
    for (int j = 0; j < i; j++)
      check(key != kBodies[j].key, key + ": twice the same key");
  }
}

// The bodies of a style, in the order of the art.
std::vector<Body> bodies(bool orbit) {
  std::vector<Body> out;
  for (int i = 0; i < kBodyCount; i++)
    if (orbit ? std::find(std::begin(kWorlds), std::end(kWorlds), Body(i)) != std::end(kWorlds) : i < Journey::kStops)
      out.push_back(Body(i));
  return out;
}

Params staying(bool orbit, Body body) {
  return {{"style", orbit ? "orbit" : "journey"}, {"planet", kBodies[body].key}};
}

// Whether the display has this line there: all the pixels of its letters in this colour, and none around them.
bool shows(const std::vector<uint8_t> &frame, const char *line, int x, int y, int scale, Rgb color) {
  for (; *line; line++, x += 4 * scale) {
    const int cells = megazillo::pen::letter(*line);
    for (int j = 0; j < 5 * scale; j++)
      for (int i = 0; i < 4 * scale; i++) {
        const uint8_t *q = frame.data() + ((y + j) * kWidth + x + i) * 3;
        const bool lit = i < 3 * scale && cells >> (14 - i / scale - j / scale * 3) & 1;
        if ((Rgb(q[0], q[1], q[2]) == color) != lit)
          return false;
      }
  }
  return true;
}

// What is written about each body is what the art says, on both sides of the display.
void figures() {
  for (const Body body : bodies(false)) {
    const BodyArt &art = kBodies[body];
    for (const int stop : {0, 1}) {
      const std::vector<uint8_t> frame = alone(staying(false, body), uint64_t(stop * kStop + 390) * kStep);
      const int x = stop ? 96 : 8, scale = Pen::text_width(art.name, 3) <= 88 ? 3 : 2, under = 12 + scale * 5 + 9;
      check(shows(frame, art.name, x, 12, scale, art.tint), std::string(art.key) + ": another name");
      for (int i = 0; i < int(std::size(art.figures)); i++)
        check(shows(frame, art.figures[i], x, under + i * 8, 1, kFigures),
              std::string(art.key) + ": another figure than " + art.figures[i]);
    }
  }
  for (const Body body : bodies(true)) {
    const char *name = kBodies[body].name;
    const std::vector<uint8_t> frame = alone(staying(true, body), 130 * kStep);
    const Rgb color = megazillo::pen::mixed(kBodies[body].tint, Rgb(255, 255, 255), 0.5f);
    check(shows(frame, name, kWidth - Pen::text_width(name, 2) - 8, 48, 2, color),
          std::string(name) + ": another name in orbit");
  }
}

// ======================= the bodies in turn =======================

void tours() {
  for (const bool orbit : {false, true}) {
    const std::vector<Body> all = bodies(orbit);
    const uint32_t count = uint32_t(all.size());
    const Params tour{{"style", orbit ? "orbit" : "journey"}};
    uint32_t firsts = 0, whole = 0;
    for (const Body body : all)
      whole |= 1u << body;
    for (uint32_t seed = 1; seed < 120; seed++) {
      const Player player(tour, seed);
      uint32_t seen = 0;
      for (uint64_t turn = 0; turn < count; turn++) {
        seen |= 1u << player.body(turn);
        check(player.body(turn + count) == player.body(turn), text(tour) + "another order the second time");
        check(player.body(turn + 1) != player.body(turn), text(tour) + "twice the same");
      }
      check(seen == whole, text(tour) + "a body that never comes");
      firsts |= 1u << player.body(0);
    }
    // The journey starts anywhere, the orbit with one of its first four worlds
    const int most = __builtin_popcount(firsts);
    check(most == (orbit ? 4 : int(count)), text(tour) + std::to_string(most) + " bodies come first");
    for (const Body body : all) {
      const Player player(staying(orbit, body));
      check(player.body(0) == body && player.body(7) == body, std::string(kBodies[body].key) + " does not stay");
    }
  }
  // A body that the style does not have: each in turn
  check(Player(staying(false, orrery::MOON)).body(0) != Player(staying(false, orrery::MOON)).body(1), "the Moon stays");
  check(Player(staying(true, orrery::SUN)).body(0) != Player(staying(true, orrery::SUN)).body(1), "the Sun stays");
}

// ======================= from a step to the next =======================

// The zoom starts and ends at 1, and never changes by more than an eighth in a step.
void zooms() {
  for (const Body body : bodies(false)) {
    const std::string key = kBodies[body].key;
    const float most = kBodies[body].near / kBodies[body].size;
    float last = Journey::zoom(body, 0), sharpest = 1;
    check(last == 1 && Journey::zoom(body, float(kStop)) < 1.0001f, key + ": it does not start from afar");
    for (int at = 1; at <= kStop; at++) {
      const float zoom = Journey::zoom(body, float(at)), ratio = zoom / last;
      check(zoom >= 0.9999f && zoom <= most * 1.0001f, key + ": out of its range at step " + std::to_string(at));
      check(at <= 170 ? ratio >= 0.9999f : ratio <= 1.0001f, key + ": it goes back at step " + std::to_string(at));
      sharpest = std::max({sharpest, ratio, 1 / ratio});
      last = zoom;
    }
    check(Journey::zoom(body, 300) == most, key + ": not as near as it should");
    check(sharpest < 1.125f, key + ": the zoom jumps, by " + std::to_string(sharpest));
  }
}

// Before the zoom, the name of the next body goes with it: from a pixel to the next, never from a side to the other.
void names() {
  for (const Body body : bodies(false)) {
    const BodyArt &art = kBodies[body];
    const Rgb color = megazillo::pen::mixed(art.tint, Rgb(255, 255, 255), 0.4f);
    Player player(staying(false, body));
    for (const int stop : {0, 1, 2, 7}) {
      int last_x = -1, last_y = -1;
      for (int at = 31; at <= 75; at++) {
        player.draw(uint64_t(stop * kStop + at) * kStep);
        const std::vector<uint8_t> frame = player.frame();
        int x = -1, y = -1;
        for (int j = 0; j <= kHeight - 5 && y < 0; j++)
          for (int i = 0; i < kWidth - Pen::text_width(art.name) && y < 0; i++)
            if (shows(frame, art.name, i, j, 1, color))
              x = i, y = j;
        const std::string when =
            std::string(art.key) + ", stop " + std::to_string(stop) + ", step " + std::to_string(at);
        check(y >= 0, when + ": its name is not whole");
        check(last_y < 0 || (std::abs(x - last_x) <= 1 && std::abs(y - last_y) <= 1), when + ": its name jumps");
        last_x = x, last_y = y;
      }
    }
  }
}

// How much a picture changes, in levels a channel.
double change(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b) {
  int64_t sum = 0;
  for (size_t i = 0; i < kBytes; i++)
    sum += std::abs(int(a[i]) - int(b[i]));
  return double(sum) / double(kBytes);
}

// Every step of two turns: none changes the picture much more than those around it. `still`: a change that is too small
// to be seen as a jump; larger with the name of a planet, that goes with it from a pixel to the next.
void goes_on(const Params &params, double still) {
  Player player(params);
  const int turn = turn_of(params), steps = 2 * turn + 20;
  std::vector<double> changes;
  std::vector<uint8_t> last;
  for (int step = 0; step < steps; step++) {
    player.draw(uint64_t(step) * kStep);
    const std::vector<uint8_t> frame = player.frame();
    if (step)
      changes.push_back(change(last, frame));
    last = frame;
  }
  frames += steps;
  for (int i = 0; i < int(changes.size()); i++) {
    double around = still;
    for (int k = std::max(i - 4, 0); k <= std::min(i + 4, int(changes.size()) - 1); k++)
      if (k != i)
        around = std::max(around, changes[size_t(k)]);
    const double much = changes[size_t(i)] / around;
    check(much < 1.6, text(params) + "a jump at step " + std::to_string(i + 1) + ": " +
                          std::to_string(changes[size_t(i)]) + " against " + std::to_string(around));
  }
}

// From a body to the next, seen from afar, the picture changes no more than in the step before, the last of the zoom,
// nor than in those after it: the planets, the rocks and the stars are where they were.
void changes_body() {
  Player player({{"style", "journey"}});
  for (const uint64_t stop : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, int(kDay / kStep / kStop)}) {
    const uint64_t first = stop * kStop;
    double around = 0, between = 0;
    player.draw((first - 2) * kStep);
    std::vector<uint8_t> last = player.frame();
    for (uint64_t step = first - 1; step < first + 12; step++) {
      player.draw(step * kStep);
      const std::vector<uint8_t> frame = player.frame();
      double &most = step == first ? between : around;
      most = std::max(most, change(last, frame));
      last = frame;
    }
    check(between > 0 && between <= around * 1.2,
          "a jump as body " + std::to_string(stop) + " begins: " + std::to_string(between) + " against " +
              std::to_string(around));
  }
}

// No map is painted at once while it plays, whatever comes first. In orbit, the first one is: nothing is there yet.
void in_time(const Params &params) {
  const uint32_t seeds = low(params) ? 6 : 24;  // enough for any body to come first
  for (uint32_t seed = 1; seed < seeds; seed++) {
    Player player(params, seed);
    if (low(params)) {
      check(player.effect.low()->covered(), text(params) + "it sees more of a globe than its map has");
      for (int step = 0; step < 3 * kWorld; step++) {
        player.draw(uint64_t(step) * kStep);
        check(player.effect.low()->late() == (step ? 0 : LowOrbit::kRows),
              text(params) + "a map painted late, seed " + std::to_string(seed) + ", step " + std::to_string(step));
      }
      frames += 3 * kWorld;
      continue;
    }
    for (int step = 0; step < kStop; step++)
      player.draw(uint64_t(step) * kStep);
    frames += kStop;
    const orrery::Globes &globes = player.effect.journey()->globes();
    check(globes.late() == 0, text(params) + std::to_string(globes.late()) + " rows painted late, seed " +
                                  std::to_string(seed) + ", " + kBodies[player.body(0)].key);
    check(globes.ready(), text(params) + "a map is still missing after a stop");
  }
}

// ======================= the frames =======================

void compare(const Params &params, Player &player, uint64_t now) {
  frames++;
  check(player.frame() == alone(params, now, kSeed, 0xFF),
        text(params) + "not the same frame alone, at " + std::to_string(now) + " ms");
}

// Frames far from each other: each one alone, and after the others.
void stateless(const Params &params, int count) {
  Player player(params);
  for (const uint64_t from : {uint64_t(0), kDay, 24 * kDay, kYears})
    for (int i = 0; i < count; i++) {
      const uint64_t now = (from / kStep + uint64_t(i) * 73) * kStep;
      player.draw(now);
      compare(params, player, now);
    }
}

// Every other step in turn over a body, then into the next one.
void played(const Params &params) {
  Player player(params);
  for (int at = 0; at < turn_of(params) + 40; at++) {
    player.draw(uint64_t(at) * kStep);
    if (at % 2)
      compare(params, player, uint64_t(at) * kStep);
  }
}

void differs(const Params &a, const Params &b, bool expected, int at) {
  check((alone(a, uint64_t(at) * kStep) != alone(b, uint64_t(at) * kStep)) == expected,
        text(a) + "against " + text(b) + (expected ? "the same picture" : "another picture") + " at step " +
            std::to_string(at));
}

}  // namespace

int main() {
  art();
  figures();
  tours();
  zooms();
  names();
  changes_body();

  const Params journey{{"style", "journey"}}, orbit{{"style", "orbit"}};
  for (const Params &style : {journey, orbit}) {
    const bool is_low = low(style);
    in_time(style);
    stateless(style, 40);
    played(style);
    for (const Body body : bodies(is_low)) {
      stateless(staying(is_low, body), 8);
      Params plain = staying(is_low, body);
      plain["hud"] = "false";
      goes_on(plain, 0.12);
    }
    Params plain = style;
    plain["hud"] = "false";
    stateless(plain, 16);
    goes_on(style, 1.4);
    goes_on(plain, 0.12);
    for (const char *speed : {"0.25", "1.3", "4"}) {
      Params paced = style;
      paced["speed"] = speed;
      stateless(paced, 8);
    }
    Params same = style, faster = style;
    same["hud"] = "true", same["speed"] = "1", same["planet"] = "tour";
    faster["speed"] = "2";
    for (const int at : {60, 130, 200, 380}) {
      differs(style, plain, at != 380 || !is_low, at);
      differs(style, faster, true, at);
      differs(style, same, false, at);
      differs(journey, orbit, true, at);
    }
  }
  differs({}, journey, false, 200);
  differs({{"style", ""}, {"planet", ""}, {"hud", ""}}, journey, false, 200);  // the test bench, all left empty

  const Player one(journey), other(orbit);
  std::printf("orrery: %d frames, %d failure(s); maps: %d bytes for the journey, %d for the orbit; objects: %d, %d, "
              "%d for the globes' painter\n",
              frames, failures, int(one.effect.journey()->globes().bytes()), int(other.effect.low()->bytes()),
              int(sizeof(Journey)), int(sizeof(LowOrbit)), int(sizeof(orrery::Painter)));
  return failures ? 1 : 0;
}
