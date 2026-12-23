// Megazillo's dungeon (megazillo_effects/dungeon.h). Its levels are whole, over many draws and in every place
// (dungeon_plan.h): a way to the stairs, a door, a chest, gold, a potion and two monsters on it, all in the time of a
// level; nobody walks through a wall, a shut door or a monster, and nobody dies. Then the stones of each place, and
// the effect: its places in turn or a single one, a level made ahead or at once, the frames of a mirror that joins
// late.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../components/zilloscope_gfx/canvas.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/dungeon.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/dungeon_art.h"

using megazillo::DungeonEffect;
using namespace megazillo::dungeon;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

// ---- the levels ----

constexpr int kSlot = Plan::kSlot, kSide = Plan::kSide;
constexpr Kind kDwellers[kPlaceCount][2] = {{WRAITH, MUMMY}, {SLIME, WATCHER}, {MUMMY, GOLEM}, {GOLEM, WATCHER}};

struct Tally {
  int levels{0}, mazes{0}, parts{0}, life{100}, turns{0}, torches{0};
  float slowest{0}, fastest{1000}, end{0}, step{0};
};

int step_to(int way) { return kDirections[way][1] * kSide + kDirections[way][0]; }

// What is wrong with the maze and the way through it, the first fault found; empty when none.
std::string fault_of_way(const Plan &plan) {
  for (int i = 0; i < kSide; i++)
    if (!plan.wall(Plan::cell(i, 0)) || !plan.wall(Plan::cell(i, kSide - 1)) || !plan.wall(Plan::cell(0, i)) ||
        !plan.wall(Plan::cell(kSide - 1, i)))
      return "a maze that is open on its edge";
  if (plan.length() < Plan::kShortest || plan.length() > Plan::kLongest)
    return "a way too short or too long";
  std::set<int> cells;
  int way = -1;
  for (int i = 0; i <= plan.length(); i++) {
    if (plan.wall(plan.way(i)) || !cells.insert(plan.way(i)).second)
      return "a way through a wall, or twice through a cell";
    if (i == plan.length())
      break;
    way = -1;
    for (int k = 0; k < 4; k++)
      if (plan.way(i + 1) - plan.way(i) == step_to(k))
        way = k;
    if (way < 0)
      return "a way with a hole in it";
  }
  if (!plan.wall(plan.stairs()) || plan.stairs() != plan.way(plan.length()) + step_to(way) ||
      plan.face(plan.stairs(), way) != Plan::Face::STAIRS)
    return "stairs that are not straight ahead at the end of the way";
  int stairs = 0;
  for (int cell = 0; cell < Plan::kCells; cell++)
    for (int k = 0; k < 4; k++)
      stairs += plan.wall(cell) && plan.face(cell, k) == Plan::Face::STAIRS;
  if (stairs != 1)
    return "not one flight of stairs";

  const auto index_of = [&](int cell) {
    for (int i = 0; i <= plan.length(); i++)
      if (plan.way(i) == cell)
        return i;
    return -1;
  };
  std::vector<int> taken{index_of(plan.door().cell)};
  const int door = plan.door().cell, beside = plan.door().across_y ? 0 : 1;
  if (taken[0] < 1 || taken[0] >= plan.length())
    return "a door that is not on the way";
  for (const int k : {beside, beside + 2}) {
    if (!plan.wall(door + step_to(k)))
      return "a door with an opening beside it";
    if (plan.face(door + step_to(k), k) != Plan::Face::PLAIN)
      return "something on the wall where the door is";
  }
  for (int i = 0; i < Plan::kThings; i++) {
    const Plan::Thing &thing = plan.thing(i);
    const int index = index_of(Plan::cell(int(thing.x), int(thing.y)));
    if (index < 1 || index >= plan.length())
      return "a thing that is not on the way";
    for (const int other : taken)
      if (std::abs(other - index) < 3)
        return "two things too close";
    taken.push_back(index);
  }
  if (plan.thing(Plan::COINS).kind != GOLD || plan.thing(Plan::DRINK).kind != POTION ||
      plan.thing(Plan::BOX).kind != CHEST)
    return "a thing that is missing";
  const Kind first = plan.thing(Plan::BEASTS).kind, second = plan.thing(Plan::BEASTS + 1).kind;
  const Kind *here = kDwellers[plan.place()];
  if (first == second || (first != here[0] && first != here[1]) || (second != here[0] && second != here[1]))
    return "a monster of another place";
  return "";
}

std::string fault_of_fights(const Plan &plan) {
  float before = 0;
  for (int i = 0; i < Plan::kFights; i++) {
    const Plan::Fight &fight = plan.fight(i);
    if (fight.at < before || fight.end > plan.end() || fight.kind != plan.thing(Plan::BEASTS + i).kind)
      return "a fight out of its time";
    before = fight.end;
    if (fight.blow_count < 8 || fight.blow_count > Plan::kBlows || fight.strike_count < 2 ||
        fight.strike_count > Plan::kStrikes)
      return "a fight without its blows";
    int strength = 0;
    float at = fight.at;
    for (int k = 0; k < fight.blow_count; k++) {
      if (fight.blows[k].at < at + 11 || fight.blows[k].who >= kParty || fight.blows[k].strength < 1)
        return "blows that are too close";
      at = fight.blows[k].at;
      strength += fight.blows[k].strength;
    }
    if (strength != fight.strength || at + Plan::kLands > fight.dead)
      return "a monster that falls before the last blow";
    for (int k = 0; k < fight.strike_count; k++)
      if (fight.strikes[k].at < fight.at || fight.strikes[k].at + Plan::kStrikeLands > fight.dead)
        return "a monster that strikes when it is dead";
    if (plan.thing(Plan::BEASTS + i).gone > fight.end)
      return "a monster still there after the fight";
  }
  return "";
}

// The whole level, step by step.
std::string fault_of_walk(const Plan &plan, Tally &tally) {
  if (plan.end() > float(kSlot))
    return "a level that is too long";
  const int door = plan.door().cell;
  int lives[kParty] = {100, 100, 100, 100}, reached = 0;
  Plan::Pose last = plan.pose(0);
  for (int at = 0; at < kSlot; at++) {
    const Plan::Pose pose = plan.pose(at);
    const std::string when = " at step " + std::to_string(at);
    const float moved = std::fabs(pose.x - last.x) + std::fabs(pose.y - last.y);
    tally.step = std::max(tally.step, moved);
    const float turned = std::fabs(pose.angle - last.angle);
    if (moved > 0.2f || std::min(turned, std::fabs(turned - 256)) > 10)
      return "a jump" + when;
    last = pose;
    const int cell = Plan::cell(int(pose.x), int(pose.y));
    if (cell != (plan.wall(cell) ? plan.stairs() : cell) || (plan.wall(cell) && pose.leaving <= 0))
      return "the party in a wall" + when;
    // In the middle of the corridor: never both off the middle of a cell
    const auto off = [](float place) { return std::fabs(place - std::floor(place) - 0.5f); };
    if (std::min(off(pose.x), off(pose.y)) > 0.001f)
      return "the party out of its way" + when;
    while (reached < plan.length() && plan.way(reached) != cell && plan.way(reached + 1) == cell)
      reached++;
    if (cell == door && plan.door_up(at) < 1)
      return "the party through a shut door" + when;
    for (int i = 0; i < Plan::kThings; i++) {
      const Plan::Thing &thing = plan.thing(i);
      // Gold and the potion go when the party comes on to them, a third of a cell before
      if (float(at) < thing.gone && std::fabs(pose.x - thing.x) + std::fabs(pose.y - thing.y) < 0.3f)
        return "the party through a thing" + when;
    }
    if (!plan.seen(cell, at) && cell != plan.stairs())
      return "a cell that is not on the map" + when;
    for (int member = 0; member < kParty; member++) {
      const int life = plan.life(member, at);
      if (life < 1 || life > 100)
        return "somebody who dies" + when;
      if (life > lives[member] && life != std::min(100, lives[member] + 30))
        return "a life that goes up" + when;
      tally.life = std::min(tally.life, life);
      lives[member] = life;
    }
  }
  if (reached != plan.length())
    return "a way that is not walked to its end";
  if (std::fabs(plan.pose(kSlot - 1).leaving - 1) > 0.2f)
    return "a party that does not leave";
  return "";
}

void check_plans(Tally &tally) {
  constexpr int kDrawn = 3000;
  const auto plan = std::make_unique<Plan>(), other = std::make_unique<Plan>();
  for (int draw = 0; draw < kDrawn; draw++) {
    const uint32_t seed = uint32_t(draw) * 2654435761u, number = uint32_t(draw % 11);
    for (int place = 0; place < kPlaceCount; place++) {
      const std::string name = "the level of the draw " + std::to_string(draw) + " in " + kPlaces[place].name + ": ";
      plan->begin(seed, number, place);
      int parts = 0;
      while (!plan->ready() && parts < 200) {
        plan->work();
        parts++;
      }
      check(plan->ready(), name + "never ready");
      if (!plan->ready())
        return;
      tally.levels++;
      tally.parts = std::max(tally.parts, parts);
      tally.mazes = std::max(tally.mazes, plan->mazes());
      tally.slowest = std::max(tally.slowest, plan->walk());
      tally.fastest = std::min(tally.fastest, plan->walk());
      tally.end = std::max(tally.end, plan->end());
      for (std::string fault : {fault_of_way(*plan), fault_of_fights(*plan), fault_of_walk(*plan, tally)})
        check(fault.empty(), name + fault);
      if (place != draw % kPlaceCount)
        continue;
      // The same level in an object that had others before
      other->begin(seed, number, place);
      while (!other->ready())
        other->work();
      bool same = !std::memcmp(plan->walls(), other->walls(), Plan::kCells);
      for (int at = 0; at < kSlot; at += 13) {
        const Plan::Pose a = plan->pose(at), b = other->pose(at);
        same &= a.x == b.x && a.y == b.y && a.angle == b.angle && plan->life(1, at) == other->life(1, at);
      }
      check(same, name + "another level after another one");
    }
  }
}

// The stones of each place: whole after so many rows, whatever the number painted at a time, their colours all apart.
int check_stones() {
  const auto at_once = std::make_unique<Stones>(), by_rows = std::make_unique<Stones>();
  int most = 0;
  for (int place = 0; place < kPlaceCount; place++) {
    const std::string name = std::string("the stones of ") + kPlaces[place].name;
    at_once->begin(place);
    at_once->paint(Stones::kRows);
    by_rows->begin(place);
    for (int rows = 1; !by_rows->ready(); rows = rows % 7 + 1)
      by_rows->paint(rows);
    most = std::max(most, at_once->tones());
    check(at_once->ready() && at_once->tones() == by_rows->tones(), name + ": painted by rows");
    check(at_once->tones() < Stones::kTones, name + ": colours enough");  // else some are only near
    for (int pattern = 0; pattern < Stones::kPatterns; pattern++)
      check(!std::memcmp(at_once->texels(pattern), by_rows->texels(pattern), Stones::kSide * Stones::kSide),
            name + ": the same pattern by rows");
  }
  return most;
}

// ---- the effect ----

using Frame = std::vector<uint8_t>;
constexpr uint32_t kStepMs = 33;
constexpr int kSize = 192 * 64 * 3;

struct Show {
  explicit Show(const zilloscope::Params &params, uint32_t seed = 77) : effect(new DungeonEffect(params)) {
    zilloscope::Rng rng(seed);
    effect->start(canvas, rng);
  }
  Frame draw(int step) {
    zilloscope::Rng rng(1);
    effect->render(canvas, uint64_t(step) * kStepMs, kStepMs, rng);
    return Frame(canvas.data(), canvas.data() + kSize);
  }
  zilloscope::Canvas canvas{192, 64};
  std::unique_ptr<DungeonEffect> effect;
};

void check_places() {
  const char *const kNames[] = {"crypt", "sewers", "temple", "forge"};
  Show tour({});
  std::set<int> turn;
  std::set<Frame> ends;
  for (int number = 0; number < 8; number++) {
    ends.insert(tour.draw(number * kSlot + 700));
    turn.insert(tour.effect->place_of_level(uint32_t(number)));
    check(tour.effect->plan().number() == uint32_t(number), "the levels follow each other");
    check(tour.effect->place_of_level(uint32_t(number)) == tour.effect->place_of_level(uint32_t(number + 4)),
          "the places come back in the same order");
  }
  check(turn.size() == 4, "every place in turn");
  check(ends.size() == 8, "a level is another one than the one before");
  std::set<int> first;
  for (uint32_t seed = 1; seed <= 40; seed++)
    first.insert(Show({}, seed).effect->place_of_level(0));
  check(first.size() == 4, "the first place depends on the seed");
  std::set<Frame> views;
  for (int place = 0; place < 4; place++) {
    Show stay({{"place", kNames[place]}});
    for (uint32_t number = 0; number < 5; number++)
      check(stay.effect->place_of_level(number) == place, std::string("a single place: ") + kNames[place]);
    views.insert(stay.draw(300));
  }
  check(views.size() == 4, "each place has its colours");
  check(Show({{"place", "tour"}}).draw(500) == Show({}).draw(500), "the tour is the default");
  check(Show({{"hud", "true"}}).draw(500) == Show({}).draw(500), "the faces are there by default");
}

// Without the hud, nothing changes but its own places: the corners and the line of text.
void check_hud() {
  Show with({}), without({{"hud", "false"}});
  for (int step = 0; step < kSlot; step += 7) {
    const Frame a = with.draw(step), b = without.draw(step);
    check(a != b, "a hud at step " + std::to_string(step));
    bool same = true;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 192; x++) {
        const bool face = y >= 42 && (x < 35 || x >= 157), map = y < 18 && x >= 174, line = y >= 55;
        if (!face && !map && !line)
          same &= !std::memcmp(&a[size_t(y * 192 + x) * 3], &b[size_t(y * 192 + x) * 3], 3);
      }
    check(same, "a view that depends on the hud at step " + std::to_string(step));
  }
}

// The next level is made ahead, a part a step: ready long before it begins, at any speed.
void check_ahead() {
  for (const char *speed : {"1", "4"}) {
    Show display({{"speed", speed}});
    const int steps = kSlot / std::atoi(speed);
    int ready = -1;
    for (int step = 0; step < steps; step++) {
      display.draw(step);
      if (ready < 0 && display.effect->next_plan().ready())
        ready = step;
    }
    check(ready > 0 && ready < steps / 2, std::string("the next level ready ahead, speed ") + speed);
    display.draw(steps);
    check(display.effect->plan().number() == 1, std::string("the next level, speed ") + speed);
  }
}

// Whatever the options, a mirror that joins at any step draws what the display draws, from its first frame on, and so
// does a frame drawn alone.
void check_late_mirror() {
  using zilloscope::Params;
  for (const Params &params :
       {Params{}, Params{{"hud", "false"}}, Params{{"place", "sewers"}, {"speed", "2.5"}},
        Params{{"place", "forge"}, {"hud", "false"}, {"speed", "0.5"}}}) {
    std::string name = "a late mirror";
    for (const auto &[key, value] : params)
      name += ", " + key + " " + value;
    constexpr int kSteps = 2 * kSlot + 200, kLong = 8;
    Show display(params);
    std::vector<Frame> frames;
    for (int step = 0; step < kSteps; step++)
      frames.push_back(display.draw(step));
    for (int from = 1; from + kLong < kSteps; from += 53) {
      Show mirror(params);
      bool same = true;
      for (int step = from; step < from + kLong; step++)
        same &= mirror.draw(step) == frames[size_t(step)];
      check(same, name + ", from step " + std::to_string(from));
    }
    // Back and forth, in the same object
    for (int step = kSteps - 1; step > 0; step -= 311)
      check(display.draw(step) == frames[size_t(step)], name + ", again step " + std::to_string(step));
  }
}

}  // namespace

int main() {
  Tally tally;
  check_plans(tally);
  const int tones = check_stones();
  check_places();
  check_hud();
  check_ahead();
  check_late_mirror();
  std::printf("%d levels, over after %.1f s at most, %.1f to %.1f steps for a cell (%.3f cell a step at most), %d "
              "mazes and %d parts for one level at most, life never under %d; %d colours of stone in a place at most; "
              "%d failure(s), %d + %d + %d bytes\n",
              tally.levels, double(tally.end) * kStepMs / 1000, double(tally.fastest), double(tally.slowest),
              double(tally.step), tally.mazes, tally.parts, tally.life, tones, failures, int(sizeof(DungeonEffect)),
              int(sizeof(Stones)), int(sizeof(Plan)));
  return failures ? 1 : 0;
}
