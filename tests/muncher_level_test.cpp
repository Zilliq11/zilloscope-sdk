// The levels of Megazillo's muncher (megazillo_effects/muncher_level.h), from their draws: every maze is whole (each
// cell but the pen can be reached, no dead end, the same on both sides); nobody goes through a wall nor jumps, except
// from one side to the other in the tunnel and when a life is lost; who is caught comes home and out again; the same
// level comes out of the same draw. Those that are shown (muncher_draws.h) are won in time with a life left, or for one in
// eight lost with little left to eat; all four pursuers are caught in them now and then, in one hunt too. Then the effect (muncher.h): a frame drawn alone is the
// one of who has seen everything.
//     zs_muncher_level_test choose
// chooses the levels again after a change of the rules, and writes the lines of kDraws.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/muncher.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/muncher_draws.h"

using megazillo::MuncherEffect;
using megazillo::MuncherLevel;
using megazillo::MuncherMaze;
using namespace megazillo::muncher;

namespace {

using Level = MuncherLevel;
using Maze = MuncherMaze;
using Mood = Level::Mood;

int failures = 0;

void check(bool ok, const char *what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what);
  }
}

// ======================= the maze =======================

// The first fault of a maze, empty when it is whole.
std::string fault_of(const Maze &maze) {
  constexpr int kColumns = Maze::kColumns;
  int tunnels = 0;
  for (int cell = 0; cell < Maze::kCells; cell++) {
    const int x = cell % kColumns, y = cell / kColumns, reflection = y * kColumns + kColumns - 1 - x;
    for (int way = 0; way < Maze::kWays; way++) {
      if (!maze.open(cell, way))
        continue;
      const int to_x = x + Maze::kWayX[way], to_y = y + Maze::kWayY[way], next = Maze::next(cell, way);
      if (to_y < 0 || to_y >= Maze::kRows)
        return "a way out through the top or the foot";
      if (to_x < 0 || to_x >= kColumns)
        tunnels++;
      if (next != to_y * kColumns + (to_x + kColumns) % kColumns)
        return "a way that leads elsewhere";
      if (!maze.open(next, Maze::back(way)))
        return "a way open on one side only";
      if (!maze.open(reflection, way == Maze::RIGHT || way == Maze::LEFT ? Maze::back(way) : way))
        return "two sides that differ";
    }
    if (maze.ways(cell) < (Maze::pen(cell) ? 0 : 2) || (Maze::pen(cell) && maze.ways(cell)))
      return "a dead end, or a way into the pen";
  }
  if (tunnels != 2 || !maze.open(maze.tunnel() * kColumns, Maze::LEFT))
    return "not one tunnel";
  int reached[Maze::kCells] = {Maze::kDoor}, count = 1;
  bool seen[Maze::kCells] = {};
  seen[Maze::kDoor] = true;
  for (int i = 0; i < count; i++)
    for (int way = 0; way < Maze::kWays; way++)
      if (const int next = Maze::next(reached[i], way); maze.open(reached[i], way) && !seen[next]) {
        seen[next] = true;
        reached[count++] = next;
      }
  return count == Maze::kCells - 3 ? "" : "a cell that nobody can reach";
}

// ======================= a level =======================

struct Played {
  std::string fault;
  int caught[Level::kPursuers]{};  // how many times each of them
  int together{0};                 // the most of them in one hunt
  int events{0}, longest_way_home{0};
};

// Plays a level to its end and looks at every step of everybody.
Played play(Level &level) {
  Played played;
  static Level before;
  const auto expect = [&](bool ok, const char *what) {
    if (!ok && played.fault.empty())
      played.fault = std::string(what) + " at step " + std::to_string(before.at());
  };
  const auto near = [](Level::Spot a, Level::Spot b) {  // from a step to the next, through the tunnel or not
    const int dx = std::abs(a.x - b.x), around = std::abs(dx - Maze::kColumns * Level::kParts);
    return std::min(dx, around) + std::abs(a.y - b.y) <= Level::kReturns;
  };
  const auto inside = [&](const Level::Actor &actor) {  // on an open way, less than a cell from where it started
    return actor.cell >= 0 && actor.cell < Maze::kCells && actor.walked >= 0 && actor.walked < Level::kParts &&
           (!actor.walked || level.maze().open(actor.cell, actor.way));
  };
  int home[Level::kPursuers] = {};  // steps since it was caught
  while (level.at() < 4 * Level::kSlot && !level.won() && !level.beaten() && played.fault.empty()) {
    before = level;
    level.step();
    played.events = std::max(played.events, level.event_count());
    const bool again = before.dying() && !level.dying();  // everybody back to the start
    expect(level.lives() == before.lives() - (again || level.beaten()), "a life lost without a word");
    expect(inside(level.hero()), "the hero in a wall");
    expect(again || near(Level::spot(before.hero()), Level::spot(level.hero())), "a hero who jumps");
    int left = 0;
    for (int cell = 0; cell < Maze::kCells; cell++) {
      left += (level.crumb(cell) != 0) + level.crumb_after(cell, Maze::RIGHT) + level.crumb_after(cell, Maze::DOWN);
      expect(!level.crumb(cell) || !Maze::pen(cell), "a crumb in the pen");
    }
    expect(left == level.crumbs(), "crumbs that are not counted");
    for (int i = 0; i < Level::kPursuers; i++) {
      const Level::Pursuer &was = before.pursuer(i), &is = level.pursuer(i);
      expect(is.mood == Mood::WAITS || inside(is), "a pursuer in a wall");
      expect(again || near(before.pursuer_spot(i), level.pursuer_spot(i)), "a pursuer who jumps");
      if (again) {
        home[i] = 0;
        continue;
      }
      if (was.mood != Mood::RETURNS && is.mood == Mood::RETURNS) {
        const bool just_now = was.mood == Mood::HUNTS && level.afraid() == Level::kAfraid;  // the large crumb first
        expect(was.mood == Mood::FLEES || just_now, "caught without being afraid");
        played.caught[i]++;
      }
      if (was.mood == Mood::RETURNS)
        expect(is.mood == Mood::RETURNS || (is.mood == Mood::WAITS && was.cell == Maze::kDoor),
               "one who does not go home");
      if (was.mood == Mood::WAITS)
        expect(is.mood == Mood::WAITS || (is.mood == Mood::HUNTS && is.cell == Maze::kDoor), "out by another way");
      home[i] = is.mood == Mood::RETURNS && !level.dying() ? home[i] + 1 : 0;
      played.longest_way_home = std::max(played.longest_way_home, home[i]);
      expect(home[i] < 200, "one who never comes home");  // 28 cells at most, and the others who are caught meanwhile
    }
    for (int i = 0; i < level.event_count(); i++)
      if (level.event(i).kind == Level::Kind::CAUGHT)
        for (int n = 1; n <= Level::kPursuers; n++)
          if (level.event(i).points == 100 << n)
            played.together = std::max(played.together, n);
  }
  expect(!level.won() || (!level.crumbs() && level.lives() > 0), "won with crumbs left, or without a life");
  expect(!level.beaten() || !level.lives(), "beaten with a life left");
  return played;
}

// ======================= the levels that are shown =======================

// Plays a level; whether it is one to show, among those that are lost or those that are won.
bool shows(Level &level, uint32_t draw, bool lost) {
  level.begin(draw);
  while (!level.over() && level.at() < Level::kSlot)
    level.step();
  const bool ends = lost ? level.beaten() && level.crumbs() <= kMostLeft : level.won() && level.lives() > 0;
  return ends && level.over() >= kFirstEnd && level.over() <= kLastEnd && (lost || !level.crumbs()) &&
         level.score() - (level.all_crumbs() - level.crumbs()) * 10 >= kLeastCaught;
}

// The first draws that give levels to show, `count` of them, written as the lines of a list; empty when there are too few.
std::string first_draws(bool lost, int count) {
  static Level level;
  std::string lines;
  int chosen = 0;
  for (uint32_t draw = 1; draw < 65536 && chosen < count; draw++)
    if (shows(level, draw, lost)) {
      lines += (chosen % 16 ? " " : "    ") + std::to_string(draw) + (chosen % 16 == 15 ? ",\n" : ",");
      chosen++;
    }
  return chosen == count ? lines : "";
}

int choose() {
  const std::string won = first_draws(false, kDrawCount), lost = first_draws(true, kLostCount);
  if (won.empty() || lost.empty()) {
    std::printf("Not enough levels out of 65535 are fit to be shown as %s: change the rules, or what is asked of a "
                "level.\n",
                won.empty() ? "won" : "lost");
    return 1;
  }
  std::printf("In projects/megazillo/esphome/components/megazillo_effects/muncher_draws.h, the lines of kDraws:\n%s"
              "those of kLostDraws:\n%s",
              won.c_str(), lost.c_str());
  return 0;
}

void check_shown() {
  static Level level;
  int wrong = 0, caught[Level::kPursuers] = {}, all_four = 0, whole_life = 0;
  for (const uint32_t draw : kLostDraws)
    wrong += !shows(level, draw, true);
  for (const uint32_t draw : kDraws) {
    wrong += !shows(level, draw, false);
    whole_life += level.lives() == Level::kLives;
    level.begin(draw);
    const Played played = play(level);
    for (int i = 0; i < Level::kPursuers; i++)
      caught[i] += played.caught[i] > 0;
    all_four += played.together == Level::kPursuers;
  }
  const int twice = kDrawCount - int(std::set<uint32_t>(std::begin(kDraws), std::end(kDraws)).size()) + kLostCount -
                    int(std::set<uint32_t>(std::begin(kLostDraws), std::end(kLostDraws)).size());
  if (wrong || twice) {
    failures++;
    std::printf("FAIL muncher_level: choose the levels again. The rules or the list have changed: %d level(s) of\n"
                "kDraws or kLostDraws are not fit to be shown, %d are there twice. Run\n"
                "    build/native/zs_muncher_level_test choose\n"
                "and put the lines that it writes in these lists, in "
                "projects/megazillo/esphome/components/megazillo_effects/muncher_draws.h.\n",
                wrong, twice);
  }
  for (const int levels : caught)
    check(levels > kDrawCount / 4, "each pursuer caught in a level out of four at least");
  check(all_four > kDrawCount / 20, "the four pursuers caught in one hunt, now and then");
  check(whole_life > 0 && whole_life < kDrawCount, "lives lost in some levels, not in all");
  // Whatever the seed, and from any level on
  bool whole = true, apart = true, everywhere = true;
  for (uint32_t seed = 0; seed < 200; seed++)
    for (const uint32_t from : {0u, 1000u + seed, 0xFFFFF000u}) {
      std::vector<uint32_t> won, beaten;
      std::set<uint32_t> worlds;  // where a level is lost, as the tour goes
      uint32_t last = from - kLostEvery;
      for (uint32_t number = from; int(won.size()) < kDrawCount || int(beaten.size()) < kLostCount; number++) {
        const bool is_lost = lost(seed * 7919, number);
        (is_lost ? beaten : won).push_back(draw_of(seed * 7919, number));
        if (is_lost) {
          apart &= number - last >= 5 || last == from - kLostEvery;
          last = number;
          worlds.insert(number % 4);
        }
      }
      won.resize(kDrawCount);
      beaten.resize(kLostCount);
      whole &= int(std::set<uint32_t>(won.begin(), won.end()).size()) == kDrawCount &&
               int(std::set<uint32_t>(beaten.begin(), beaten.end()).size()) == kLostCount;
      everywhere &= worlds.size() == 4;
    }
  check(whole || twice, "the whole of both lists before a level comes back");
  check(apart, "some levels won between two that are lost");
  check(everywhere, "levels lost in every world of the tour");
  std::printf("%d levels shown that are won, %d lost: in the first, the pursuers caught in %d, %d, %d and %d of them, all four in one hunt in %d; no life "
              "lost in %d\n",
              kDrawCount, kLostCount, caught[0], caught[1], caught[2], caught[3], all_four, whole_life);
}

// ======================= the effect =======================

// The frames of who has seen everything, and those of who comes at a step, with nothing replayed: for one frame here
// and there, or for a while.
bool drawn_alone(const zilloscope::Params &params, uint32_t seed, int levels = 2) {
  constexpr uint64_t kStep = 33;
  constexpr int kEvery = 53;
  const int end = levels * Level::kSlot + 300;
  zilloscope::Canvas canvas(192, 64), late_canvas(192, 64);
  MuncherEffect effect(params);
  zilloscope::Rng rng(seed);
  effect.start(canvas, rng);
  std::vector<MuncherEffect> late;  // the one that came last, if it goes on
  zilloscope::Rng late_rng(seed);
  for (int n = 0; n < end; n++) {
    effect.render(canvas, uint64_t(n) * kStep, uint32_t(kStep), rng);
    if (n % kEvery == 0) {
      late.clear();
      late.emplace_back(params);
      late_rng = zilloscope::Rng(seed);
      late.back().start(late_canvas, late_rng);
      std::fill(late_canvas.data(), late_canvas.data() + 192 * 64 * 3, uint8_t(77));
    }
    if (n % kEvery > 0 && n / kEvery % 3)
      continue;
    late.back().render(late_canvas, uint64_t(n) * kStep, uint32_t(kStep), late_rng);
    if (std::memcmp(canvas.data(), late_canvas.data(), 192 * 64 * 3) != 0) {
      std::printf("seed %u: another frame at step %d\n", unsigned(seed), n);
      return false;
    }
  }
  return true;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc > 1 && !std::strcmp(argv[1], "choose"))
    return choose();
  constexpr uint32_t kLevels = 3000, kMazes = 30000;
  static Level level, again;
  int won = 0, events = 0, longest = 0;
  for (uint32_t draw = 0; draw < kLevels; draw++) {
    level.begin(draw);
    std::string fault = fault_of(level.maze());
    const Maze alone = Level::maze_of(draw);
    for (int cell = 0; cell < Maze::kCells; cell++)
      for (int way = 0; way < Maze::kWays; way++)
        if (alone.open(cell, way) != level.maze().open(cell, way))
          fault = "another maze when it is made alone";
    const Played played = play(level);
    if (fault.empty())
      fault = played.fault;
    if (!fault.empty() && failures++ < 10)
      std::printf("FAIL draw %u: %s\n", unsigned(draw), fault.c_str());
    won += level.won() > 0;
    events = std::max(events, played.events);
    longest = std::max(longest, played.longest_way_home);
  }
  for (uint32_t draw = kLevels; draw < kMazes; draw++)
    if (const std::string fault = fault_of(Level::maze_of(draw)); !fault.empty() && failures++ < 10)
      std::printf("FAIL draw %u: %s\n", unsigned(draw), fault.c_str());
  check(events < 8, "room for all that happens");

  // A level depends on nothing but its draw, whatever was played before in the same object.
  level.begin(5);
  again = Level();
  again.begin(5);
  bool same = true;
  for (int n = 0; n < Level::kSlot; n++) {
    level.step();
    again.step();
    same &= level.won() == again.won() && level.lives() == again.lives() && level.score() == again.score() &&
            level.crumbs() == again.crumbs() && level.hero().cell == again.hero().cell;
    for (int i = 0; i < Level::kPursuers; i++)
      same &= level.pursuer(i).cell == again.pursuer(i).cell && level.pursuer(i).mood == again.pursuer(i).mood;
  }
  check(same, "the same level from the same draw");

  check_shown();
  check(drawn_alone({}, 11) && drawn_alone({}, 12, 6), "a frame drawn alone");  // six levels: one is lost
  check(drawn_alone({{"style", "retro"}, {"world", "manor"}}, 13), "a frame drawn alone, in retro");
  check(drawn_alone({{"speed", "2.5"}, {"hud", "false"}}, 14), "a frame drawn alone, faster");

  std::printf("%u mazes, %u levels, %d won; at most %d events at once, %d steps to go home: %d failure(s), %d bytes\n",
              unsigned(kMazes), unsigned(kLevels), won, events, longest, failures, int(sizeof(Level)));
  return failures ? 1 : 0;
}
