// Megazillo's getaway (megazillo_effects/getaway.h). Over many jobs: the car reaches the paint shop in time, by the
// streets, and leaps over its road block when there is one; the police comes, and never reaches it; nobody is under a
// vehicle; the eye goes neither in jumps nor out of the city, at every zoom, the one that follows the speed too. The
// tour shows every district. A frame is the same alone as after all the others (a mirror that joins late has only the
// time and the seed), whatever the hour, the zoom and what was made ready before; every option counts; the words of the
// art can be written.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/getaway.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/getaway_art.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/getaway_chase.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/pen.h"

using megazillo::GetawayEffect;
using zilloscope::Canvas;
using zilloscope::Params;
using zilloscope::Rng;
using namespace megazillo::getaway;

namespace {

constexpr int kWidth = 192, kHeight = 64;
constexpr size_t kBytes = size_t(kWidth) * kHeight * 3;
constexpr uint32_t kSeed = 20261224;
constexpr uint64_t kStep = 33;

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

// The same for what is checked at every step: say() is asked for its words only when it is wrong.
template<typename Say> void check_step(bool ok, const Say &say) {
  if (!ok)
    check(false, say());
}

std::string text(const Params &params) {
  std::string out;
  for (const auto &param : params)
    out += param.first + ": " + param.second + ", ";
  return out;
}

// An effect that starts, over a canvas full of something else.
struct Player {
  Canvas canvas{kWidth, kHeight};
  Rng rng;
  GetawayEffect effect;
  explicit Player(const Params &params, uint32_t seed = kSeed, int before = 0x5A) : rng(seed), effect(params) {
    effect.start(canvas, rng);
    std::memset(canvas.data(), before, kBytes);
  }
  void draw(uint64_t step) { effect.render(canvas, step * kStep, uint32_t(kStep), rng); }
  std::vector<uint8_t> frame() { return std::vector<uint8_t>(canvas.data(), canvas.data() + kBytes); }
};

std::vector<uint8_t> alone(const Params &params, uint64_t step, uint32_t seed = kSeed, int before = 0x5A) {
  Player player(params, seed, before);
  player.draw(step);
  return player.frame();
}

// ======================= the art =======================

void art() {
  const auto written = [](const char *line, size_t most) {
    check(*line && std::strlen(line) <= most, std::string("the length of \"") + line + "\"");
    for (const char *c = line; *c; c++)
      check(*c == ' ' || megazillo::pen::letter(*c), std::string("the pen has no ") + *c + " for \"" + line + "\"");
  };
  for (const char *words : kJobs)
    written(words, 46);  // before the pager goes
  for (const District &district : kDistricts) {
    written(district.name, 23);
    check(district.high < 64 && district.low < district.high, std::string(district.key) + ": its heights");
    check(district.wall_count <= kMostWalls && district.roof_count <= kMostRoofs,
          std::string(district.key) + ": colours");
  }
  written(kShopWord, 5);
  for (const char *more : {"$", "+500", "JOB DONE"})
    written(more, 8);
}

// ======================= the jobs =======================

struct Seen {
  int jobs{0}, blocks{0}, hits{0}, wrecks{0}, copter{0}, tight{0};
  int least_police{99};
  float nearest{1000}, apart{1000}, lowest{10}, highest{0}, turn{0}, move{0}, pieces{0};
};

struct Box {
  float x, y, angle, length;
};
// Whether a point is on a vehicle.
bool on(const Box &box, float x, float y, float more = 0) {
  const float radians = box.angle * 3.14159265f / 128, c = std::cos(radians), s = std::sin(radians);
  const float dx = x - box.x, dy = y - box.y;
  return std::fabs(dx * c + dy * s) < box.length / 2 + more && std::fabs(dy * c - dx * s) < 3.5f + more;
}

void play(uint32_t seed, uint32_t number, int district, float zoom, Seen &seen) {
  const std::string name = "seed " + std::to_string(seed) + ", job " + std::to_string(number) + ", " +
                           kDistricts[district].key + ", zoom " + std::to_string(zoom) + ": ";
  static Plan plan;
  static Chase chase;
  plan.begin(seed, number, district);
  int pieces = 1;
  while (plan.work())
    pieces++;
  check(pieces <= 260, name + "too long to make ready, " + std::to_string(pieces) + " pieces");
  seen.pieces = std::max(seen.pieces, float(pieces));
  check(plan.ready(), name + "not ready");
  seen.jobs++;

  // The way, the time
  check(plan.parked() > kStarAt[3] + 100 && plan.parked() < kJob - kDoneAfter - 40,
        name + "in the shop at step " + std::to_string(plan.parked()));
  const Shop &shop = plan.city().shop();
  const Place end = plan.way().at(float(plan.way().length()));
  check(std::fabs(end.x - shop.x) < 1 && std::fabs(end.y - (shop.y - Shop::kInside)) < 2, name + "not in the shop");
  const Streets &streets = plan.city().streets();
  for (int s = 0; s < plan.way().length() - Shop::kInside - 5; s++) {  // the last pixels are in the way of the shop
    const Place place = plan.way().at(float(s));
    float x = 1000, y = 1000;
    for (const int16_t street : streets.x)
      x = std::min(x, std::fabs(place.x - street));
    for (const int16_t street : streets.y)
      y = std::min(y, std::fabs(place.y - street));
    if (std::min(x, y) > 5.5f)
      return check(false, name + "out of the streets");
  }
  for (int step = 1; step <= kJob; step++)
    check_step(plan.speed(step) >= 0 && plan.speed(step) <= 3.001f, [&] { return name + "too fast"; });

  chase.begin(plan, zoom);
  bool leapt = false;
  int police = 0, here[Chase::kPolice] = {};
  float eye_x = 0, eye_y = 0, eye_zoom = 0;
  for (int step = 0; step < kJob; step++) {
    chase.step();
    const auto when = [&] { return name + "step " + std::to_string(step) + ": "; };
    const Place &hero = chase.hero();

    // The eye
    check_step(std::isfinite(chase.zoom()) && std::isfinite(chase.eye_x()) && std::isfinite(chase.eye_y()),
               [&] { return when() + "lost"; });
    if (step) {
      seen.turn = std::max(seen.turn, std::fabs(chase.zoom() - eye_zoom));
      seen.move = std::max({seen.move, std::fabs(chase.eye_x() - eye_x), std::fabs(chase.eye_y() - eye_y)});
    }
    eye_x = chase.eye_x();
    eye_y = chase.eye_y();
    eye_zoom = chase.zoom();
    seen.lowest = std::min(seen.lowest, eye_zoom);
    seen.highest = std::max(seen.highest, eye_zoom);
    check_step(eye_x - 96 / eye_zoom > streets.x[0] && eye_x + 96 / eye_zoom < streets.x[kStreetsX - 1],
               [&] { return when() + "the end of the city is seen"; });
    check_step(std::fabs(hero.x - eye_x) * eye_zoom < 80 && std::fabs(hero.y - eye_y) * eye_zoom < 27,
               [&] { return when() + "the car is out of the display"; });

    // The road block
    if (plan.block() && step <= plan.parked()) {
      const float to = plan.reached(step) - float(plan.block());
      if (std::fabs(to) < 40)
        check_step((hero.x - plan.way().at(float(plan.block())).x) * float(plan.block_toward()) * to >= 0,
                   [&] { return when() + "the ramp is behind the road block"; });
      if (std::fabs(to) < 9) {
        leapt = true;
        check_step(chase.air() > 2, [&] { return when() + "through the road block"; });
      }
      if (chase.air() > 0)
        check_step(to > -float(Plan::kRampEnds) - 14, [&] { return when() + "it leaps before the ramp"; });
    }

    // The police
    int count = 0;
    for (int i = 0; i < Chase::kPolice; i++) {
      const Chase::Cruiser &car = chase.cruiser(i);
      if (!car.here)
        continue;
      count++;
      here[i]++;
      seen.wrecks += car.wreck && car.since == 1;
      if (car.air <= 0 && !chase.inside() && chase.air() <= 0) {
        const float dx = car.x - hero.x, dy = car.y - hero.y;
        check_step(dx * dx + dy * dy > 64, [&] { return when() + "a police car over the car"; });
      }
      for (int j = 0; j < i; j++)
        if (const Chase::Cruiser &other = chase.cruiser(j); other.here && !other.wreck && !car.wreck) {
          const float dx = car.x - other.x, dy = car.y - other.y;
          seen.apart = std::min(seen.apart, std::sqrt(dx * dx + dy * dy));
        }
      if (step < plan.parked() - 4) {
        const float behind = plan.reached(step) - car.s - float(plan.route(i).shift);
        seen.nearest = std::min(seen.nearest, behind);
        check_step(behind > 15, [&] { return when() + "the police has reached the car"; });
      }
    }
    police = std::max(police, count);
    seen.copter += step == kCopterAt && step < plan.parked();

    // What the feats bring, "+500" at most: 15 pixels by 5
    for (int i = 0; i < chase.pop_count(); i++)
      for (int j = 0; j < i; j++) {
        const Chase::Pop &pop = chase.pops()[i], &other = chase.pops()[j];
        const float dx = (pop.x - other.x) * chase.zoom();
        const float dy = (pop.y - other.y) * chase.zoom() + float(pop.step - other.step) * Chase::kPopRise;
        check_step(std::fabs(dx) >= 15 || std::fabs(dy) >= 5, [&] { return when() + "a gain is written over another"; });
      }

    // Those who walk
    Box boxes[Chase::kMostCars + Chase::kPolice + 1];
    int vehicles = 0;
    for (const Chase::Car &car : chase.cars())
      boxes[vehicles++] = {car.x, car.y, car.angle, kVehicles[car.kind].length};
    for (int i = 0; i < Chase::kPolice; i++)
      if (chase.cruiser(i).here && chase.cruiser(i).air <= 0)
        boxes[vehicles++] = {chase.cruiser(i).x, chase.cruiser(i).y, chase.cruiser(i).angle, kVehicles[POLICE].length};
    if (!chase.inside() && chase.air() <= 0)
      boxes[vehicles++] = {hero.x, hero.y, hero.angle, kVehicles[SPORTS].length};
    if (step % 3 == 0)
      for (int column = 0; column < City::kColumns; column++)
        for (int row = 0; row < City::kRows; row++) {
          const City::Block &block = plan.city().block(column, row);
          if (block.x1 < eye_x - 260 || block.x0 > eye_x + 260 || block.y1 < eye_y - 100 || block.y0 > eye_y + 100)
            continue;
          for (int k = 0; k < Chase::kWalkers; k++) {
            const Chase::Walker walker = chase.walker(block, k);
            if (walker.hidden)
              continue;
            for (int i = 0; i < vehicles; i++)
              check_step(!on(boxes[i], walker.x, walker.y), [&] { return when() + "somebody is under a vehicle"; });
          }
        }
  }
  check(leapt == (plan.block() > 0), name + "the road block is not on the way");
  check(chase.money() >= 4000 + (plan.block() ? 500 : 0) && chase.money() < 10000, name + "the money");
  seen.blocks += plan.block() > 0;
  for (const Chase::Car &car : chase.cars())
    seen.hits += car.bumped > 0;
  seen.least_police = std::min(seen.least_police, police);
  for (int i = 0; i < Chase::kPolice; i++)
    check(here[i] > 100, name + "the police car " + std::to_string(i) + " is not seen");
}

void jobs() {
  for (const float zoom : {1.0f, 0.5f, 1.5f, 0.0f}) {
    Seen seen;
    const int seeds = zoom == 1 ? 60 : 20;
    for (int i = 0; i < seeds; i++)
      for (uint32_t number = 0; number < 3; number++)
        play(kSeed + uint32_t(i) * 7919, number, int(number), zoom, seen);
    std::printf("zoom %.1f: %d jobs, %d road blocks, %d ends of a run, the police %.1f behind and %.1f apart, "
                "zoom %.2f to %.2f, %.4f and %.2f pixels a step at most, %.0f pieces\n",
                double(zoom), seen.jobs, seen.blocks, seen.wrecks, double(seen.nearest), double(seen.apart),
                double(seen.lowest), double(seen.highest), double(seen.turn), double(seen.move), double(seen.pieces));
    check(seen.blocks * 2 > seen.jobs, "road blocks are too rare");
    check(seen.wrecks * 2 > seen.jobs, "the police misses no corner");
    check(seen.least_police >= 3, "the police does not come");
    check(seen.copter == seen.jobs, "the helicopter does not come");
    check(seen.turn < 0.04f && seen.move < 6, "the eye jumps");
    if (zoom == 0)
      check(seen.lowest < 0.66f && seen.lowest > 0.5f && seen.highest > 1.45f && seen.highest <= 1.5f,
            "the zoom does not follow the speed");
  }
}

// ======================= the frames =======================

void joins() {
  const auto compare = [](const Params &params, std::initializer_list<uint64_t> steps, uint64_t from) {
    Player player(params);
    uint64_t step = from;
    for (const uint64_t at : steps) {
      for (; step <= at; step++)
        player.draw(step);
      const std::vector<uint8_t> played = player.frame();
      check(played == alone(params, at) && played == alone(params, at, kSeed, 0xFF),
            text(params) + "step " + std::to_string(at) + ": a mirror that joins late draws another frame");
    }
  };
  for (const char *time : {"day", "night", "cycling"})
    for (const char *zoom : {"0.5", "1", "1.5", "dynamic"})
      compare({{"time", time}, {"zoom_level", zoom}}, {0, 1, 60, 280, 500, 777, 930, 1100, 1260, 1400, 1514, 1515, 1560,
                                                      2100, 2700, 3029, 3030, 3200}, 0);
  // From somewhere in a job, then after a jump, faster, slower
  compare({{"zoom_level", "dynamic"}}, {400, 1300, 1700}, 390);
  for (const char *speed : {"0.5", "2", "3"}) {
    const Params params{{"speed", speed}, {"time", "cycling"}};
    compare(params, {700, 1200, 1530, 1700}, 0);
  }
  Player player({});
  player.draw(900);
  player.draw(100);  // back
  check(player.frame() == alone({}, 100), "back in time: another frame");
  player.draw(30 * 1515 + 700);
  check(player.frame() == alone({}, 30 * 1515 + 700), "far ahead: another frame");
}

void tour() {
  for (uint32_t seed = 1; seed < 20; seed++) {
    Player player({}, seed);
    bool shown[kDistrictCount] = {};
    for (uint32_t number = 0; number < uint32_t(kDistrictCount); number++) {
      player.draw(uint64_t(number) * kJob + 20);
      const int district = player.effect.chase().plan().district();
      check(district == player.effect.district_of(number), "the district of a job");
      shown[district] = true;
    }
    check(std::all_of(shown, shown + kDistrictCount, [](bool b) { return b; }), "the tour misses a district");
  }
  for (int i = 0; i < kDistrictCount; i++) {
    Player player({{"district", kDistricts[i].key}});
    for (uint64_t number = 0; number < 3; number++) {
      player.draw(number * kJob + 20);
      check(player.effect.chase().plan().district() == i, std::string("it leaves ") + kDistricts[i].key);
    }
  }
}

void options() {
  const std::vector<uint8_t> plain = alone({}, 1000);
  const Params defaults{{"time", "day"}, {"zoom_level", "1"}, {"district", "tour"}, {"hud", "true"}, {"speed", "1"}};
  check(plain == alone(defaults, 1000), "the default values");
  for (const Params &params :
       {Params{{"time", "night"}}, Params{{"zoom_level", "0.5"}}, Params{{"zoom_level", "1.5"}},
        Params{{"zoom_level", "dynamic"}}, Params{{"hud", "false"}}, Params{{"speed", "2"}}})
    check(plain != alone(params, 1000), text(params) + "changes nothing");
  check(plain == alone({{"time", "cycling"}}, 1000), "the cycle starts by day");
  check(alone({{"time", "night"}}, kJob + 700) == alone({{"time", "cycling"}}, kJob + 700), "then it is night");
  int districts = 0;
  for (const District &district : kDistricts)
    districts += plain == alone({{"district", district.key}}, 1000);
  check(districts == 1, "the option district");
  check(alone({}, 1000) != alone({}, 1000, kSeed + 1), "the seed changes nothing");
  Player player({});
  player.draw(0);
  std::printf("%zu bytes\n", player.effect.bytes());
}

}  // namespace

int main() {
  art();
  jobs();
  joins();
  tour();
  options();
  if (failures)
    std::printf("getaway: %d failures\n", failures);
  else
    std::printf("getaway: ok\n");
  return failures ? 1 : 0;
}
