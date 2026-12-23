// The races of Megazillo's tiny racers (megazillo_effects/tiny_racers_race.h), played from their draws on every table:
// each ends with one winner, whose points are the highest, before its time is up; nobody leaves the road nor jumps
// along it; whoever is left behind is out, and all four start again after a point; the picture never jumps and keeps
// the first one in it; the four drivers win about as often. The roads never touch themselves, and nothing lies on them.
// The races that are shown (tiny_racers_draws.h) are what they were chosen for. Then the effect (tiny_racers.h): in
// each place, a frame drawn alone is the one of who has seen everything, and what it paints in a step stays within
// bounds.
//     zs_tiny_racers_test choose
// chooses the races again after a change of the rules, and writes the lines of kDraws.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/tiny_racers.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/tiny_racers_draws.h"

using megazillo::TinyRacersEffect;
using namespace megazillo::tiny_racers;

namespace {

constexpr const char *kNames[kPlaceCount] = {"breakfast", "desk", "workbench", "billiards",
                                             "bath",      "pond", "bedroom",   "garden"};
constexpr uint64_t kStep = 33;
constexpr int kWide = 192, kHigh = 64;

int failures = 0;

void check(bool ok, const char *what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what);
  }
}

float distance(Point a, Point b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

// The first fault found, empty when none.
struct Fault {
  std::string what;
  void expect(bool ok, const char *wanted, int at) {
    if (!ok && what.empty())
      what = std::string("not so: ") + wanted + ", at " + std::to_string(at);
  }
};

// ---- the roads ----

struct RoadSizes {
  int most_marks{0};
  float nearest{1e9f};  // two parts of the road from each other
  float side{1e9f};     // the middle of the road from the sides of the table
};
std::string look_at_road(const Circuit &road, RoadSizes &sizes) {
  Fault fault;
  const int n = road.count();
  sizes.most_marks = std::max(sizes.most_marks, n);
  fault.expect(n < Circuit::kMost, "all the marks of the road are kept", n);
  for (int i = 0; i < n; i++) {
    const Point a = road.mark(i);
    const float apart = distance(a, road.mark(road.wrap(i + 1)));
    fault.expect(apart > 1.4f && apart < 6.6f, "the marks are evenly spaced, the last and the first too", i);
    sizes.side = std::min({sizes.side, a.x, a.y, Circuit::kWide - a.x, Circuit::kHigh - a.y});
    for (int j = i + 20; j < n && n - j + i > 20; j++)
      sizes.nearest = std::min(sizes.nearest, distance(a, road.mark(j)));
    // No bend so tight that the inside of the road folds.
    fault.expect(std::fabs(road.bend(i)) * Circuit::kRoad < 1, "no fold in a bend", i);
  }
  for (int i = 0; i < road.spill_count(); i++)
    fault.expect(std::fabs(road.spill(i).d) + 4 < Circuit::kRoad, "what is spilt is on the road", i);
  // The map gives the distance to the road, wherever it is asked.
  zilloscope::Rng rng{uint32_t(n)};
  for (int i = 0; i < 300; i++) {
    const float x = float(rng.below(Circuit::kWide * 8)) / 8, y = float(rng.below(Circuit::kHigh * 8)) / 8;
    float least = 1e9f;
    for (int k = 0; k < n * 4; k++)
      least = std::min(least, distance({x, y}, road.at(float(k) / 4)));
    // Exact beside the road, where it draws; away from it, enough to lay things.
    const float wrong = std::fabs(road.off(x, y).away - least);
    fault.expect(wrong < (least < Circuit::kRoad + 3 ? 0.5f : 6.0f), "the map knows how far the road is", i);
  }
  return fault.what;
}

// ---- the races ----

struct RaceSizes {
  float ahead{0};    // pixels in a step, along the table, for who races
  int view_x{0}, view_y{0};  // pixels that the picture moves by in a step
  float off_x{0}, off_y{0};  // the first one from the middle of the picture
};
// How far the first one is from the middle of the picture.
Point first_one(const Race &race) {
  const Race::Car &lead = race.car(race.leader());
  return {std::fabs(lead.x - float(race.view_x()) - kWide / 2.0f),
          std::fabs(lead.y - float(race.view_y()) - kHigh / 2.0f)};
}
// Plays a race to the end of its time.
std::string play(Race &race, const Circuit &road, RaceSizes &sizes) {
  Fault fault;
  Race::Car before[Race::kDrivers];
  int view_x = race.view_x(), view_y = race.view_y(), heat = 0, points = 0, over = 0;
  for (int i = 0; i < Race::kDrivers; i++)
    before[i] = race.car(i);
  while (race.at() < Race::kSlot) {
    race.step();
    const int at = race.at() - 1;
    const bool lined_up = race.heat() != heat;
    int sum = 0;
    for (int i = 0; i < Race::kDrivers; i++) {
      const Race::Car &car = race.car(i), &was = before[i];
      sum += car.points;
      fault.expect(car.points >= was.points && car.points <= Race::kGoal, "points are kept", at);
      if (lined_up)
        fault.expect(!car.out, "all start again after a point", at);
      else if (was.out)
        fault.expect(car.out == was.out, "who is out stays out", at);
      if (car.out)
        continue;
      fault.expect(std::fabs(car.d) <= 15.01f && road.off(car.x, car.y).away < 15.6f, "nobody leaves the road", at);
      if (lined_up)
        continue;
      fault.expect(car.v >= 0 && car.s >= was.s, "nobody goes backwards", at);
      sizes.ahead = std::max(sizes.ahead, distance({car.x, car.y}, {was.x, was.y}));
    }
    fault.expect(race.alive() >= 1, "somebody is left", at);
    fault.expect(sum <= points + 1, "a point at a time", at);
    points = sum;
    heat = race.heat();
    const int x = race.view_x(), y = race.view_y();
    fault.expect(x >= 0 && y >= 0 && x <= Circuit::kWide - kWide && y <= Circuit::kHigh - kHigh,
                 "the picture is on the table", at);
    sizes.view_x = std::max(sizes.view_x, std::abs(x - view_x));
    sizes.view_y = std::max(sizes.view_y, std::abs(y - view_y));
    view_x = x;
    view_y = y;
    if (!over) {
      const Point lead = first_one(race);
      sizes.off_x = std::max(sizes.off_x, lead.x);
      sizes.off_y = std::max(sizes.off_y, lead.y);
    }
    if (over)
      fault.expect(race.over() == over, "a race ends once", at);
    over = race.over();
    for (int i = 0; i < Race::kDrivers; i++)
      before[i] = race.car(i);
  }
  fault.expect(over > 0 && over <= Race::kStop + 1, "a race ends in good time", over);
  for (int i = 0; i < Race::kDrivers; i++)
    fault.expect(race.car(i).points <= race.car(race.winner()).points, "the winner has the most points", i);
  return fault.what;
}

// ---- what lies on the tables ----

struct TableSizes {
  int fewest{1000}, most{0}, rows{0}, bytes{0};
};
// Paints all the things of a table and looks where they are.
std::string look_at_things(Table &table, Shelf &shelf, TableSizes &sizes) {
  Fault fault;
  while (table.brush({0, 0, 0, 0}, 0, table.circuit().count())) {
  }
  static int8_t owner[Circuit::kHigh][Circuit::kWide];
  std::memset(owner, -1, sizeof(owner));
  for (int i = 0; i < table.thing_count(); i++) {
    const Table::Thing &thing = table.thing(i);
    int covered = 0;
    for (int y = thing.box.y0; y < thing.box.y1; y++)
      for (int x = thing.box.x0; x < thing.box.x1; x++) {
        if (!table.covers(thing, x, y))
          continue;
        covered++;
        if (x < 0 || y < 0 || x >= Circuit::kWide || y >= Circuit::kHigh)
          continue;
        fault.expect(table.circuit().off(float(x) + 0.5f, float(y) + 0.5f).away > Circuit::kRoad + 1,
                     "nothing lies on the road", i);
        fault.expect(owner[y][x] < 0, "nothing lies on something else", i);
        owner[y][x] = int8_t(i);
      }
    fault.expect(covered > 20, "every thing is painted", i);
  }
  fault.expect(!shelf.full(), "the shelf holds the table", 0);
  sizes.fewest = std::min(sizes.fewest, table.thing_count());
  sizes.most = std::max(sizes.most, table.thing_count());
  sizes.rows = std::max(sizes.rows, table.row_count());
  sizes.bytes = std::max(sizes.bytes, shelf.used(0));
  return fault.what;
}

// ---- the races that are shown ----

// Plays a race to its end; whether it is one to show.
bool shows(Race &race, const Circuit &road, uint32_t draw) {
  race.begin(road, draw);
  bool seen = true;
  while (!race.over() && race.at() < Race::kSlot) {
    race.step();
    seen &= first_one(race).y <= kFirstOne;
  }
  return seen && race.over() >= kFirstEnd && race.over() <= kLastEnd && race.car(race.winner()).points == Race::kGoal;
}

void lay(Circuit &road, Place place, uint32_t draw) {
  for (int part = 0; part < Circuit::kParts; part++)
    road.begin(place, draw, part);
}

// The first draws of each place that give races to show, as many for each winner, then mixed: the winner of a race must
// say nothing of the next one.
int choose() {
  constexpr size_t kEach = size_t(kDrawCount / Race::kDrivers);
  static Circuit road;
  static Race race;
  std::printf("The lines of kDraws, in projects/megazillo/esphome/components/megazillo_effects/tiny_racers_draws.h:\n");
  for (int place = 0; place < kPlaceCount; place++) {
    std::vector<uint32_t> chosen;
    size_t wins[Race::kDrivers] = {};
    uint32_t draw = 1;
    for (; draw < 65536 && chosen.size() < size_t(kDrawCount); draw++) {
      lay(road, Place(place), draw);
      if (shows(race, road, draw) && wins[race.winner()] < kEach) {
        wins[race.winner()]++;
        chosen.push_back(draw);
      }
    }
    if (chosen.size() < size_t(kDrawCount)) {
      std::printf("Only %d races of the %s are fit to be shown: change the rules, or what is asked of a race.\n",
                  int(chosen.size()), kNames[place]);
      return 1;
    }
    const auto key = [](uint32_t a) { return megazillo::hash32(a, 3); };
    std::sort(chosen.begin(), chosen.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
    std::printf("    {");
    for (size_t i = 0; i < chosen.size(); i++)
      std::printf("%s%u", i ? ", " : "", unsigned(chosen[i]));
    std::printf("},  // %s\n", kNames[place]);
  }
  return 0;
}

struct Shown {
  int first_end{Race::kSlot}, last_end{0};
  TableSizes sizes;
  int first_view{0};  // bytes of what a table shows at its start
};
Shown check_shown() {
  static Table table;
  static Race race;
  static Shelf shelf;
  Shown shown;
  int wrong = 0, uneven = 0, twice = 0;
  for (int place = 0; place < kPlaceCount; place++) {
    int wins[Race::kDrivers] = {};
    for (const uint32_t draw : kDraws[place]) {
      shelf.begin();
      table.begin(Place(place), draw, shelf, 0);
      while (!table.ready())
        table.prepare();
      race.begin(table.circuit(), draw);
      const int x = race.view_x(), y = race.view_y();
      while (table.brush({x, y, x + kWide, y + kHigh}, 0, 0)) {
      }
      shown.first_view = std::max(shown.first_view, shelf.used(0));
      wrong += !shows(race, table.circuit(), draw);
      wins[race.winner()]++;
      shown.first_end = std::min(shown.first_end, race.over());
      shown.last_end = std::max(shown.last_end, race.over());
      if (const std::string fault = look_at_things(table, shelf, shown.sizes); !fault.empty() && failures++ < 10)
        std::printf("FAIL %s, draw %u, shown: %s\n", kNames[place], unsigned(draw), fault.c_str());
    }
    for (const int count : wins)
      uneven += count != kDrawCount / Race::kDrivers;
    twice += kDrawCount - int(std::set<uint32_t>(std::begin(kDraws[place]), std::end(kDraws[place])).size());
  }
  if (wrong || uneven || twice) {
    failures++;
    std::printf("FAIL tiny_racers: choose the races again. The rules or the lists have changed: %d race(s) of kDraws\n"
                "are not fit to be shown, %d are there twice, and %d driver(s) do not win a quarter of those of a\n"
                "place. Run\n"
                "    build/native/zs_tiny_racers_test choose\n"
                "and put the lines that it writes in kDraws, in "
                "projects/megazillo/esphome/components/megazillo_effects/tiny_racers_draws.h.\n",
                wrong, twice, uneven);
  }
  check(shown.sizes.bytes + shown.first_view <= Shelf::kBytes, "the shelf holds any table and the start of the next");
  bool whole = true;  // whatever the seed, and from any race on
  for (uint32_t seed = 0; seed < 200; seed++)
    for (const uint32_t from : {0u, 1000u + seed, 0xFFFFFFF0u}) {
      std::set<uint32_t> seen;
      for (uint32_t i = 0; i < uint32_t(kDrawCount); i++)
        seen.insert(draw_of(seed * 7919, Place(seed % kPlaceCount), from + i));
      whole &= twice || int(seen.size()) == kDrawCount;
    }
  check(whole, "the whole list of a place before a race comes back");
  return shown;
}

// ---- the effect ----

struct Player {
  zilloscope::Canvas canvas{kWide, kHigh};
  TinyRacersEffect effect;
  zilloscope::Rng rng;
  Player(const zilloscope::Params &params, uint32_t seed) : effect(params), rng(seed) { effect.start(canvas, rng); }
  void draw(int step) { effect.render(canvas, uint64_t(step) * kStep, uint32_t(kStep), rng); }
  bool same(const Player &other) const {
    return !std::memcmp(canvas.data(), other.canvas.data(), size_t(kWide) * kHigh * 3);
  }
};

// The most painted in a step (Table::Work): while the title is alone, just after, and then.
struct Work {
  int opening{0}, opened{0}, brushed{0}, laid{0}, spent{0};
};
// Plays races one after the other in a place, or in all of them. Now and then somebody joins, with nothing replayed,
// and stays for a while: they must draw the same frames.
bool plays_alike(const char *place, uint32_t seed, int races, Work &most) {
  const zilloscope::Params params{{"place", place}};
  Player all(params, seed);
  Table::Work before;
  for (int from = 0; from < races * Race::kSlot; from += 487) {
    Player late(params, seed);
    for (int step = from; step < from + 487; step++) {
      all.draw(step);
      const Table::Work work = all.effect.work();
      const int spent = work.spent - before.spent;
      if (step < TinyRacersEffect::kOpening) {
        most.opening = std::max(most.opening, spent);
      } else if (step == TinyRacersEffect::kOpening) {
        most.opened = std::max(most.opened, spent);
      } else {
        most.brushed = std::max(most.brushed, work.brushed - before.brushed);
        most.laid = std::max(most.laid, work.laid - before.laid);
        most.spent = std::max(most.spent, spent);
      }
      before = work;
      if (step - from >= 60)
        continue;
      late.draw(step);
      if (!late.same(all)) {
        std::printf("%s, seed %u: who joins at step %d draws another frame at step %d\n", place, unsigned(seed), from,
                    step);
        return false;
      }
    }
  }
  if (all.effect.shelf().full()) {
    std::printf("%s, seed %u: the shelf is full\n", place, unsigned(seed));
    return false;
  }
  return true;
}

// Twice as fast, every second frame; and `hud` only changes the corner.
void check_options() {
  for (const char *place : kNames) {
    Player normal({{"place", place}}, 21), fast({{"place", place}, {"speed", "2"}}, 21),
        bare({{"place", place}, {"hud", "false"}}, 21);
    bool same = true, corner = true;
    for (int step = 0; step < 2 * Race::kSlot; step++) {
      normal.draw(step);
      if (step % 2 == 0) {
        fast.draw(step / 2);
        same &= fast.same(normal);
      }
      if (step % 7 == 0) {
        bare.draw(step);
        for (int y = 0; y < kHigh; y++) {
          const int from = y < 26 ? 17 : 0;  // columns
          corner &= !std::memcmp(bare.canvas.data() + (y * kWide + from) * 3,
                                 normal.canvas.data() + (y * kWide + from) * 3, size_t(kWide - from) * 3);
        }
      }
    }
    check(same, "at twice the speed, every second frame");
    check(corner, "hud: the points in the corner, and nothing else");
  }
}

// The tour shows all the places, one race each.
void check_tour() {
  for (uint32_t seed = 1; seed < 6; seed++) {
    Player tour({}, seed);
    std::set<int> seen;
    for (int race = 0; race < kPlaceCount; race++) {
      tour.draw(race * Race::kSlot + 40);
      seen.insert(tour.effect.table().place());
    }
    check(seen.size() == size_t(kPlaceCount), "a tour of all the places");
  }
}

}  // namespace

int main(int argc, char **argv) {
  if (argc > 1 && !std::strcmp(argv[1], "choose"))
    return choose();
  constexpr uint32_t kRaces = 150;  // on each table
  static Table table;
  static Shelf shelf;
  static Race race, again;
  int wins[Race::kDrivers] = {}, first_end = Race::kSlot, last_end = 0;
  RoadSizes roads;
  RaceSizes races;
  TableSizes things;
  for (int place = 0; place < kPlaceCount; place++)
    for (uint32_t i = 0; i < kRaces; i++) {
      // Its own draws for each place: the same one gives the same drivers, and often the same winner, on every table.
      const uint32_t draw = uint32_t(place) * kRaces + i;
      const auto report = [&](const std::string &fault) {
        if (!fault.empty() && failures++ < 20)
          std::printf("FAIL %s, draw %u: %s\n", kNames[place], unsigned(draw), fault.c_str());
      };
      shelf.begin();
      table.begin(Place(place), draw, shelf, 0);
      while (!table.ready())
        table.prepare();
      if (i < 20)
        report(look_at_road(table.circuit(), roads));
      if (i < 40)
        report(look_at_things(table, shelf, things));
      race.begin(table.circuit(), draw);
      report(play(race, table.circuit(), races));
      wins[race.winner()]++;
      first_end = std::min(first_end, race.over());
      last_end = std::max(last_end, race.over());
    }
  constexpr int kAll = int(kRaces) * kPlaceCount;
  for (const int count : wins)
    check(count > kAll / 5 && count < kAll * 3 / 10, "the four drivers win about as often");
  check(roads.nearest > 2 * Circuit::kRoad + 6, "a road never touches itself");
  check(races.ahead < 6, "nobody jumps along the road");
  check(races.view_x <= 6 && races.view_y <= 6, "the picture never jumps");
  check(races.off_x < kWide / 2.0f && races.off_y < kHigh / 2.0f, "the first one is in the picture");

  // A race depends on nothing but its place and its draw, whatever was played before in the same object.
  race.begin(table.circuit(), 5);
  again = Race();
  again.begin(table.circuit(), 5);
  bool same = true;
  for (int n = 0; n < Race::kSlot; n++) {
    race.step();
    again.step();
    same &= race.over() == again.over() && race.view_x() == again.view_x() && race.view_y() == again.view_y();
    for (int i = 0; i < Race::kDrivers; i++)
      same &= race.car(i).x == again.car(i).x && race.car(i).y == again.car(i).y && race.car(i).out == again.car(i).out;
  }
  check(same, "the same race from the same draw");

  const Shown shown = check_shown();
  Work most;
  for (const char *place : kNames)
    check(plays_alike(place, 31, 3, most), "a frame drawn alone is the one of who has seen everything");
  for (const uint32_t seed : {41u, 42u})
    check(plays_alike("tour", seed, 9, most), "a tour, for who joins it");
  // What a row of a thing may add to it, and a picture that scrolls in both directions.
  check(most.opening < TinyRacersEffect::kOpeningWork + 600 && most.opened < 1000, "an opening without a long step");
  check(most.spent < 1000, "no step that paints too much: the next race and what comes are ready in time");
  check_options();
  check_tour();

  std::printf("%d races, over between the steps %d and %d of %d, wins %d %d %d %d\n", kAll, first_end, last_end,
              Race::kSlot, wins[0], wins[1], wins[2], wins[3]);
  std::printf("roads: at most %d marks, %.1f pixels from a part to another, %.1f from the sides of the table\n",
              roads.most_marks, double(roads.nearest), double(roads.side));
  std::printf("in a step: a driver %.2f pixels, the picture %d and %d; the first one within %.0f and %.0f of its "
              "middle\n",
              double(races.ahead), races.view_x, races.view_y, double(races.off_x), double(races.off_y));
  std::printf("tables: %d to %d things, at most %d rows and %d bytes; shown: %d to %d, %d rows, %d bytes and %d at the "
              "start of the next, of %d\n",
              things.fewest, things.most, things.rows, things.bytes, shown.sizes.fewest, shown.sizes.most,
              shown.sizes.rows, shown.sizes.bytes, shown.first_view, Shelf::kBytes);
  std::printf("%d races shown for each place, over between %d and %d\n", kDrawCount, shown.first_end, shown.last_end);
  std::printf("painted in a step, at most: %d pixels of things, %d pixels of the table, as long as %d pixels in all; "
              "%d while the title is alone, %d just after\n",
              most.brushed, most.laid, most.spent, most.opening, most.opened);
  std::printf("%d failure(s); %d bytes for the effect, two tables of %d\n", failures, int(sizeof(TinyRacersEffect)),
              int(sizeof(Table)));
  return failures ? 1 : 0;
}
