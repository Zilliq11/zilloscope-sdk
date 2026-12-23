// Megazillo's gold runner (megazillo_effects/gold_runner.h). Its games (gold_runner_levels.h) are played from their
// level and their seed: the runner wins each one in the time written, nobody stands in a brick, and a game is the same
// whatever was played before. Then the effect: its worlds in turn or a single one, and the frames of a mirror that joins
// late, for each style, close up or not.
//     zs_gold_runner_test choose
// chooses the games again after a change of a level (or of the rules), and writes the lines of kGames.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../components/zilloscope_gfx/canvas.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/gold_runner.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/gold_runner_art.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/gold_runner_levels.h"

using megazillo::GoldRunnerEffect;
using megazillo::GoldRunnerGame;
using megazillo::gold_runner::kGameCount;
using megazillo::gold_runner::kGames;
using megazillo::gold_runner::kLevelCount;
using megazillo::gold_runner::kLevels;
using megazillo::gold_runner::kWorldCount;
using megazillo::gold_runner::kWorlds;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

// What a game is made of, in one number per step.
uint32_t state(const GoldRunnerGame &game) {
  uint32_t hash = 2166136261u;
  const auto mix = [&](int value) { hash = (hash ^ uint32_t(value)) * 16777619u; };
  const auto actor = [&](const GoldRunnerGame::Actor &who) {
    const GoldRunnerGame::Spot spot = GoldRunnerGame::spot(who);
    for (const int value : {spot.x, spot.y, who.face, who.strides, who.held, who.away, int(who.way)})
      mix(value);
  };
  actor(game.runner());
  for (int i = 0; i < game.guard_count(); i++)
    actor(game.guard(i));
  for (int i = 0; i < game.hole_count(); i++)
    mix(game.hole(i).x * 100 + game.hole(i).y);
  for (const int value : {game.at(), game.digging(), game.taken(), game.opened(), game.done(), game.dead(),
                          game.event_count(), int(game.eye_x() * 256), int(game.eye_y() * 256)})
    mix(value);
  return hash;
}

struct Tally {
  long steps{0}, visited{0};
  int worst{0}, caught{0}, lost{0}, waited{0}, events{0}, holes{0};
};

// Plays a game for so many steps; what is wrong with it, the first fault found; empty when none.
std::string play(GoldRunnerGame &game, int steps, Tally &tally) {
  std::string fault;
  const auto expect = [&](bool ok, const char *what) {
    if (!ok && fault.empty())
      fault = std::string(what) + " at step " + std::to_string(game.at());
  };
  const auto stands = [&](const GoldRunnerGame::Actor &who, int top) {
    expect(who.x >= 0 && who.x < GoldRunnerGame::kColumns && who.to_x >= 0 && who.to_x < GoldRunnerGame::kColumns &&
               who.y >= top && who.to_y >= top && who.y < GoldRunnerGame::kRows && who.to_y < GoldRunnerGame::kRows,
           "someone out of the level");
    expect(!GoldRunnerGame::solid(game.tile(who.x, who.y)) && !GoldRunnerGame::solid(game.tile(who.to_x, who.to_y)),
           "someone in a brick");
    expect(std::abs(who.x - who.to_x) + std::abs(who.y - who.to_y) == (who.pace ? 1 : 0),
           "a step that is not a cell long");
    expect(who.walked >= 0 && who.walked < std::max(1, who.pace), "someone who never arrives");
  };
  while (game.at() < steps) {
    game.step();
    stands(game.runner(), game.opened() ? -1 : 0);  // he leaves through the top
    for (int i = 0; i < game.guard_count(); i++)
      if (!game.guard(i).away)
        stands(game.guard(i), 0);
    tally.steps++;
    tally.visited += game.visited();
    tally.worst = std::max(tally.worst, game.visited());
    tally.waited = std::max(tally.waited, game.waited());
    tally.events = std::max(tally.events, game.event_count());
    tally.holes = std::max(tally.holes, game.hole_count());
  }
  tally.caught += game.caught();
  tally.lost += game.lost();
  return fault;
}

std::string name_of(int index) {
  return "game " + std::to_string(index) + " of kGames (" + kLevels[kGames[index].level].name + ", seed " +
         std::to_string(kGames[index].seed) + ")";
}

void check_games(Tally &tally) {
  GoldRunnerGame game, other;
  int games_of[kLevelCount] = {}, stale = 0;
  for (int i = 0; i < kGameCount; i++) {
    const auto &chosen = kGames[i];
    games_of[chosen.level]++;
    game.begin(chosen.level, chosen.seed);
    const std::string fault = play(game, chosen.steps, tally);
    check(fault.empty(), name_of(i) + ": " + fault);
    stale += game.done() != chosen.steps;
    check(GoldRunnerEffect::kIntro + chosen.steps + GoldRunnerEffect::kOutro <= 1200, name_of(i) + ": too long");
    // The same game after another one, in the same object, step by step
    const auto &before = kGames[(i + 1) % kGameCount];
    other.begin(before.level, before.seed);
    for (int step = 0; step < 100 + i * 37; step++)
      other.step();
    game.begin(chosen.level, chosen.seed);
    other.begin(chosen.level, chosen.seed);
    bool same = state(game) == state(other);
    for (int step = 0; step < chosen.steps; step++) {
      game.step();
      other.step();
      same &= state(game) == state(other);
    }
    check(same, name_of(i) + ": another game after another one");
  }
  for (int level = 0; level < kLevelCount; level++)
    stale += games_of[level] < 2;
  if (stale) {
    failures++;
    std::printf("FAIL gold_runner: choose the games again. A level or the rules have changed: %d game(s) of kGames are\n"
                "not won at their last step, or are missing (two a level). Run\n"
                "    build/native/zs_gold_runner_test choose\n"
                "and put the lines that it writes in kGames, in "
                "projects/megazillo/esphome/components/megazillo_effects/gold_runner_levels.h.\n",
                stale);
  }
  check(tally.events < GoldRunnerGame::kMostEvents && tally.holes < GoldRunnerGame::kMostHoles,
        "a game holds all that comes");
}

// ---- choose ----

struct Candidate {
  int seed, steps, caught, lost, waited, score;
  std::vector<int> route;  // the first gold taken
};

// Games of 18 to 30 s, two guards caught at least, no long wait; four a level, that do not begin the same way.
int choose() {
  constexpr int kSeeds = 8000, kShortest = 546, kLongest = 909, kWaited = 20, kEach = 4;
  std::vector<std::vector<Candidate>> chosen(static_cast<size_t>(kLevelCount));
  GoldRunnerGame game;
  bool enough = true;
  for (int level = 0; level < kLevelCount; level++) {
    std::vector<Candidate> found;
    for (int seed = 1; seed <= kSeeds; seed++) {
      Candidate one{seed, 0, 0, 0, 0, 0, {}};
      game.begin(level, uint32_t(seed));
      while (game.at() < kLongest && !game.done() && !game.dead() && one.waited <= kWaited) {
        const int taken = game.taken();
        game.step();
        one.waited = std::max(one.waited, game.waited());
        if (game.taken() > taken && one.route.size() < 3)
          one.route.push_back(game.runner().y * GoldRunnerGame::kColumns + game.runner().x);
      }
      if (!game.done() || game.done() < kShortest || game.caught() < 2 || one.waited > kWaited)
        continue;
      one.steps = game.done();
      one.caught = game.caught();
      one.lost = game.lost();
      one.score = std::min(5, one.caught) * 60 + std::min(3, one.lost) * 70 - one.waited * 10 -
                  std::abs(one.steps - 730) / 4;
      found.push_back(one);
    }
    std::stable_sort(found.begin(), found.end(),
                     [](const Candidate &a, const Candidate &b) { return a.score > b.score; });
    auto &games = chosen[size_t(level)];
    for (const bool other_route : {true, false})
      for (const Candidate &one : found) {
        const bool known = std::any_of(games.begin(), games.end(), [&](const Candidate &game_) {
          return game_.seed == one.seed || (other_route && game_.route == one.route);
        });
        if (!known && games.size() < size_t(kEach))
          games.push_back(one);
      }
    std::fprintf(stderr, "%s: %d good games among %d\n", kLevels[level].name, int(found.size()), kSeeds);
    enough &= games.size() >= 2;
  }
  std::printf("inline constexpr ChosenGame kGames[] = {\n");
  for (size_t i = 0; i < size_t(kEach); i++)
    for (int level = 0; level < kLevelCount; level++)
      if (const auto &games = chosen[size_t(level)]; i < games.size())
        std::printf("    {%d, %d, %d},  // %d guards caught, %d of them lost\n", level, games[i].seed, games[i].steps,
                    games[i].caught, games[i].lost);
  std::printf("};\n");
  if (!enough)
    std::fprintf(stderr, "a level has less than two good games: make it easier for the runner\n");
  return enough ? 0 : 1;
}

// ---- the effect ----

using Frame = std::vector<uint8_t>;
constexpr uint32_t kStepMs = 33;

struct Show {
  explicit Show(const zilloscope::Params &params, uint32_t seed = 77) : effect(params) {
    zilloscope::Rng rng(seed);
    effect.start(canvas, rng);
  }
  Frame draw(int step) {
    zilloscope::Rng rng(1);
    effect.render(canvas, uint64_t(step) * kStepMs, kStepMs, rng);
    return Frame(canvas.data(), canvas.data() + 192 * 64 * 3);
  }
  zilloscope::Canvas canvas{192, 64};
  GoldRunnerEffect effect;
};

// The world of a frame of the whole level, by the last row of the ground.
int world_of(const Frame &frame) {
  const uint8_t *p = &frame[(63 * 192 + 100) * 3];
  int best = 1 << 30, world = -1;
  for (int i = 0; i < kWorldCount; i++) {
    const zilloscope::Rgb c = kWorlds[i].gap;
    const int far = std::abs(p[0] - c.r) + std::abs(p[1] - c.g) + std::abs(p[2] - c.b);
    if (far < best) {
      best = far;
      world = i;
    }
  }
  return world;
}

int slot_of(int index) { return GoldRunnerEffect::kIntro + kGames[index].steps + GoldRunnerEffect::kOutro; }

void check_worlds() {
  int round = 0;
  for (int i = 0; i < kGameCount; i++)
    round += slot_of(i);
  Show tour({});
  std::set<int> turn;
  for (int step = 100; step < round; step += 300)
    turn.insert(world_of(tour.draw(step)));
  check(int(turn.size()) == kWorldCount, "every world in turn");
  check(tour.draw(round + 100) == Show({}).draw(100), "the games come back in the same order");
  std::set<int> first;
  for (uint32_t seed = 1; seed <= 40; seed++)
    first.insert(world_of(Show({}, seed).draw(100)));
  check(int(first.size()) == kWorldCount, "the first world depends on the seed");
  int world = 0;
  for (const char *name : {"mine", "temple", "ice", "castle"}) {
    int games = 0, length = 0;
    for (int i = 0; i < kGameCount; i++)
      if (kLevels[kGames[i].level].world == world) {
        games++;
        length += slot_of(i);
      }
    Show stay({{"world", name}});
    std::set<int> seen;
    std::set<Frame> middles;
    for (int step = 100; step < length; step += 300) {
      const Frame frame = stay.draw(step);
      seen.insert(world_of(frame));
      middles.insert(frame);
    }
    check(seen == std::set<int>{world}, std::string("a single world: ") + name);
    check(games >= 2 && int(middles.size()) == (length + 199) / 300, std::string("games that differ in: ") + name);
    world++;
  }
  Show all({{"world", "tour"}});
  check(all.draw(500) == Show({}).draw(500), "the tour is the default");
}

// Whatever the options, a mirror that joins at any step draws what the display draws, from its first frame on.
void check_late_mirror() {
  using zilloscope::Params;
  for (const Params &params :
       {Params{}, Params{{"close_up", "true"}}, Params{{"style", "retro"}},
        Params{{"style", "retro"}, {"close_up", "true"}}, Params{{"world", "ice"}, {"hud", "false"}},
        Params{{"world", "castle"}, {"close_up", "true"}, {"speed", "2.5"}},
        Params{{"world", "temple"}, {"style", "retro"}, {"hud", "false"}, {"close_up", "true"}, {"speed", "0.5"}}}) {
    std::string name = "a late mirror";
    for (const auto &[key, value] : params)
      name += ", " + key + " " + value;
    constexpr int kSteps = 1900, kLong = 12;
    Show display(params);
    std::vector<Frame> frames;
    for (int step = 0; step < kSteps; step++)
      frames.push_back(display.draw(step));
    for (int from = 1; from + kLong < kSteps; from += 131) {
      Show mirror(params);
      bool same = true;
      for (int step = from; step < from + kLong; step++)
        same &= mirror.draw(step) == frames[size_t(step)];
      check(same, name + ", from step " + std::to_string(from));
    }
  }
}

}  // namespace

int main(int argc, char **argv) {
  if (argc > 1 && !std::strcmp(argv[1], "choose"))
    return choose();
  Tally tally;
  check_games(tally);
  check_worlds();
  check_late_mirror();
  std::printf("%d games in %d levels, %.0f s on average: %d guards caught, %d lost, at most %d steps without a move; the "
              "searches go through %.0f cells a step on average, %d at worst: %d failure(s), %d bytes\n",
              kGameCount, kLevelCount, double(tally.steps) / kGameCount * kStepMs / 1000, tally.caught, tally.lost,
              tally.waited, double(tally.visited) / double(tally.steps), tally.worst, failures,
              int(sizeof(GoldRunnerGame)));
  return failures ? 1 : 0;
}
