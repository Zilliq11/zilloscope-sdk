// Megazillo's demons (megazillo_effects/demons.h). Its maps are whole (demons_level.h): five rooms, a way from the
// start to the gate, no step that the soldier cannot climb. Its games (demons_draws.h) are played from their draw: the
// gate reached in time, every demon dead, every weapon fired, nobody inside a wall, never a halt, and a game is the
// same whatever was played before. Then the view, whose columns may run out of windows, the stones of each place, and
// the effect: its places in turn or a single one, and the frames of a mirror that joins late.
//     zs_demons_game_test choose
// chooses the games again after a change of the maps or of the rules, and writes the lines of kDraws.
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
#include "../projects/megazillo/esphome/components/megazillo_effects/demons.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/demons_art.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/demons_draws.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/pen.h"

using megazillo::DemonsEffect;
using namespace megazillo::demons;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

// ---- the maps ----

// What is wrong with a map, the first fault found; empty when none.
std::string fault_of(const Level &level) {
  constexpr float kClimbs = 0.5f;  // the highest step the soldier goes up
  constexpr int kNeighbours[] = {1, -1, Level::kSide, -Level::kSide};
  int cells_of[Level::kRooms] = {};
  for (int cell = 0; cell < Level::kCells; cell++) {
    const int x = cell % Level::kSide, y = cell / Level::kSide;
    if (x == 0 || y == 0 || x == Level::kSide - 1 || y == Level::kSide - 1) {
      if (!level.solid(cell))
        return "a map that is open on its edge";
      continue;
    }
    if (level.solid(cell)) {
      if (level.free(cell))
        return "a way through a wall";
      continue;
    }
    if (level.cells()[cell].room >= Level::kRooms)
      return "a cell of no room";
    if (!level.cells()[cell].passage)
      cells_of[level.cells()[cell].room]++;
    if (level.ceiling(cell).height - level.floor(cell).height < (level.free(cell) ? 0.9f : 0.5f))
      return "a ceiling that is too low";
  }
  for (const int cells : cells_of)
    if (cells < 9)
      return "a room that is missing";
  // From the start, by the cells where the soldier may walk
  const auto cell_of = [&](const Level::Stop &stop) { return Level::cell(stop.x, stop.y); };
  std::vector<bool> reached(Level::kCells);
  std::vector<int> queue{cell_of(level.stop(0))};
  reached[size_t(queue[0])] = true;
  for (size_t i = 0; i < queue.size(); i++)
    for (const int step : kNeighbours) {
      const int next = queue[i] + step;
      if (!level.free(next) || reached[size_t(next)])
        continue;
      if (std::fabs(level.floor(next).height - level.floor(queue[i]).height) > kClimbs)
        return "a step that is too high";
      reached[size_t(next)] = true;
      queue.push_back(next);
    }
  for (int i = 0; i < Level::kStops; i++) {
    if (!reached[size_t(cell_of(level.stop(i)))])
      return "a stop that cannot be reached";
    if (level.stop(i).room != i / 4)
      return "a stop in another room";
  }
  const auto stands = [&](float x, float y, int room) {
    const int cell = Level::cell(int(x), int(y));
    return !level.solid(cell) && level.cells()[cell].room == room;
  };
  int lords = 0;
  for (int i = 0; i < level.foe_count(); i++) {
    const Level::Foe &foe = level.foe(i);
    if (!stands(foe.x, foe.y, foe.room))
      return "a demon out of its room";
    if (foe.kind == LORD && foe.room != Level::kRooms - 1)
      return "a lord who is not in the last room";
    lords += foe.kind == LORD;
  }
  if (lords != 1)
    return "not one lord";
  for (int i = 0; i < level.find_count(); i++)
    if (!stands(level.find(i).x, level.find(i).y, level.find(i).room))
      return "a thing out of its room";
  for (int i = 0; i < level.keg_count(); i++)
    if (!stands(level.keg(i).x, level.keg(i).y, level.keg(i).room))
      return "a barrel out of its room";
  return "";
}

// ---- the games ----

struct Tally {
  int games{0}, first{1 << 30}, last{0}, halt{0}, shots{0}, events{0}, searches{0}, windows{0};
  int wounded{0}, dying{0};  // the games where his life goes that low
  int life{100};
};

// Plays a game to its end; what is wrong with it, the first fault found; empty when none.
std::string play(Game &game, Tally &tally) {
  std::string fault;
  const auto expect = [&](bool ok, const char *what) {
    if (!ok && fault.empty())
      fault = std::string(what) + " at step " + std::to_string(game.at());
  };
  const Level &level = game.level();
  const auto open = [&](float x, float y) { return !level.solid(Level::cell(int(x), int(y))); };
  while (game.at() < DemonsEffect::kSlot && !game.done()) {
    game.step();
    expect(level.free(Level::cell(int(game.x()), int(game.y()))), "the soldier out of the way");
    for (int i = 0; i < game.foe_count(); i++)
      expect(open(game.foe(i).x, game.foe(i).y), "a demon in a wall");
    for (int i = 0; i < game.shot_count(); i++)
      expect(open(game.shot(i).x, game.shot(i).y), "a shot in a wall");
    expect(game.stuck() <= kLongestHalt && !game.pushed(), "a halt");
    expect(game.eye() - game.ground(game.x(), game.y()) > 0.05f, "an eye under the ground");
    tally.life = std::min(tally.life, game.life());
    tally.halt = std::max(tally.halt, game.stuck());
    tally.shots = std::max(tally.shots, game.shot_count());
    tally.events = std::max(tally.events, game.event_count());
  }
  expect(game.done() > 0, "a gate that is not reached");
  expect(game.kills() == game.foe_count(), "a demon that is left");
  for (int i = 0; i < game.find_count(); i++)
    expect(game.find(i).taken > 0, "a thing that is left");
  if (game.done()) {
    tally.games++;
    tally.first = std::min(tally.first, game.done());
    tally.last = std::max(tally.last, game.done());
    tally.searches = std::max(tally.searches, game.searches());
  }
  return fault;
}

// Whether a game that is over is one to show.
bool good(const Game &game, int least_life) {
  bool fired = true;
  for (const Gun gun : {SHOTGUN, CHAINGUN, LAUNCHER})
    fired &= game.rounds(gun) >= kRounds[gun];
  return fired && game.done() >= kFirstEnd && game.done() <= kLastEnd && least_life >= kLeastLife;
}

// What a game is made of, in one number.
uint32_t state(const Game &game) {
  uint32_t hash = 2166136261u;
  const auto mix = [&](float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    hash = (hash ^ bits) * 16777619u;
  };
  for (const float value : {game.x(), game.y(), game.eye(), game.angle(), game.walked(), float(game.life()),
                            float(game.shield()), float(game.shells()), float(game.gun()), float(game.swap()),
                            float(game.fired()), float(game.hurt()), float(game.pleased()), float(game.done())})
    mix(value);
  for (int i = 0; i < game.foe_count(); i++)
    for (const float value : {game.foe(i).x, game.foe(i).y, game.foe(i).strength, float(game.foe(i).dead)})
      mix(value);
  for (int i = 0; i < game.shot_count(); i++)
    for (const float value : {game.shot(i).x, game.shot(i).y})
      mix(value);
  for (int i = 0; i < game.event_count(); i++)
    for (const float value : {game.event(i).x, game.event(i).y, float(game.event(i).at)})
      mix(value);
  return hash;
}

// Every map that the draws give, and its game: whole, and won, even those that are not shown.
int check_maps() {
  constexpr int kDrawn = 3000;
  const auto game = std::make_unique<Game>();
  int maps = 0;
  Tally tally;
  for (int draw = 0; draw < kDrawn; draw++) {
    if (!game->begin(uint32_t(draw)))
      continue;
    maps++;
    const std::string name = "the map of the draw " + std::to_string(draw) + ": ";
    std::string fault = fault_of(game->level());
    check(fault.empty(), name + fault);
  }
  check(maps > kDrawn / 10, "maps enough among the draws");
  return maps;
}

void check_games(Tally &tally) {
  const auto game = std::make_unique<Game>(), other = std::make_unique<Game>();
  int stale = 0;
  std::set<uint32_t> draws;
  for (int i = 0; i < kDrawCount; i++) {
    const std::string name = "game " + std::to_string(i) + " of kDraws (" + std::to_string(kDraws[i]) + "): ";
    draws.insert(kDraws[i]);
    if (!game->begin(kDraws[i])) {
      stale++;
      continue;
    }
    std::string fault = fault_of(game->level());
    check(fault.empty(), name + fault);
    Tally one;
    fault = play(*game, one);
    if (!fault.empty())
      std::printf("%s%s\n", name.c_str(), fault.c_str());
    stale += !fault.empty() || !good(*game, one.life);
    tally.games += one.games;
    tally.first = std::min(tally.first, one.first);
    tally.last = std::max(tally.last, one.last);
    tally.life = std::min(tally.life, one.life);
    tally.wounded += one.life <= kWounded;
    tally.dying += one.life <= kDying;
    tally.halt = std::max(tally.halt, one.halt);
    tally.shots = std::max(tally.shots, one.shots);
    tally.events = std::max(tally.events, one.events);
    tally.searches = std::max(tally.searches, one.searches);
    // The same game after another one, in the same object, step by step
    game->begin(kDraws[i]);
    other->begin(kDraws[(i + 1) % kDrawCount]);
    for (int step = 0; step < 90 + i * 19; step++)
      other->step();
    other->begin(kDraws[i]);
    bool same = state(*game) == state(*other);
    for (int step = 0; step < DemonsEffect::kSlot; step++) {
      game->step();
      other->step();
      same &= state(*game) == state(*other);
    }
    check(same, name + "another game after another one");
  }
  stale += kDrawCount - int(draws.size()) + std::max(0, kRough - tally.wounded);
  if (stale) {
    failures++;
    std::printf("FAIL demons: choose the games again. The maps or the rules have changed: %d game(s) of kDraws are\n"
                "not won in time any more, are there twice, or are not rough enough. Run\n"
                "    build/native/zs_demons_game_test choose\n"
                "and put the lines that it writes in kDraws, in "
                "projects/megazillo/esphome/components/megazillo_effects/demons_draws.h.\n",
                stale);
  }
  check(tally.events < Game::kMostEvents && tally.shots < Game::kMostShots, "a game holds all that comes");
}

// The games that fit, among so many draws: the roughest ones, and the first of the others. In an order without order,
// so that the rough ones do not follow each other.
int choose() {
  constexpr uint32_t kDrawn = 1 << 20;
  struct Candidate {
    uint32_t draw;
    int life;  // at its lowest
  };
  const auto game = std::make_unique<Game>();
  std::vector<Candidate> rough, chosen;
  int maps = 0, fit = 0;
  for (uint32_t draw = 0; draw < kDrawn; draw++) {
    if (!game->begin(draw))
      continue;
    maps++;
    Tally one;
    if (!play(*game, one).empty() || !good(*game, one.life))
      continue;
    fit++;
    if (one.life <= kWounded)
      rough.push_back({draw, one.life});
    else if (int(chosen.size()) < kDrawCount - kRough)
      chosen.push_back({draw, one.life});
  }
  std::stable_sort(rough.begin(), rough.end(), [](const Candidate &a, const Candidate &b) { return a.life < b.life; });
  std::fprintf(stderr, "%d games that fit among the %d maps of %u draws, %d of them rough\n", fit, maps,
               unsigned(kDrawn), int(rough.size()));
  rough.resize(std::min(rough.size(), size_t(kRough)));
  chosen.insert(chosen.end(), rough.begin(), rough.end());
  std::sort(chosen.begin(), chosen.end(), [](const Candidate &a, const Candidate &b) {
    return megazillo::hash32(a.draw, 1) < megazillo::hash32(b.draw, 1);
  });
  std::printf("inline constexpr uint32_t kDraws[kDrawCount] = {");
  for (size_t i = 0; i < chosen.size(); i++)
    std::printf("%s%u,", i % 12 ? " " : "\n    ", unsigned(chosen[i].draw));
  std::printf("\n};\n");
  return int(chosen.size()) == kDrawCount ? 0 : 1;
}

// ---- the effect ----

using Frame = std::vector<uint8_t>;
constexpr uint32_t kStepMs = 33;
constexpr int kSize = 192 * 64 * 3;

struct Show {
  explicit Show(const zilloscope::Params &params, uint32_t seed = 77) : effect(new DemonsEffect(params)) {
    zilloscope::Rng rng(seed);
    effect->start(canvas, rng);
  }
  Frame draw(int step) {
    zilloscope::Rng rng(1);
    effect->render(canvas, uint64_t(step) * kStepMs, kStepMs, rng);
    return Frame(canvas.data(), canvas.data() + kSize);
  }
  zilloscope::Canvas canvas{192, 64};
  std::unique_ptr<DemonsEffect> effect;
};

// A column that has more windows than it may keep: the walls stay the same, and what stands in the world is only seen a
// little too much or too little, never out of the picture.
void check_windows(Tally &tally) {
  const auto game = std::make_unique<Game>();
  View view, narrow;
  zilloscope::Canvas canvas(192, 64), other(192, 64);
  int full = 0, apart = 0, frames = 0;
  for (int i = 0; i < kDrawCount; i++) {
    game->begin(kDraws[i]);
    for (int step = 0; step < DemonsEffect::kSlot; step++) {
      game->step();
      if (step % 7)
        continue;
      const int high = step % 2 ? 64 : DemonsEffect::kBarTop;
      megazillo::Pen pen(canvas.data()), pen_of_other(other.data());
      view.draw(pen, *game, i % 4, high);
      tally.windows = std::max(tally.windows, view.most_windows());
      if (step % 5)
        continue;
      const int most = 1 + step / 5 % 3;
      narrow.limit_windows(most);
      narrow.draw(pen_of_other, *game, i % 4, high);
      check(narrow.most_windows() <= most, "a column keeps no more windows than it may");
      full += narrow.most_windows() == most;
      long differ = 0;
      for (int byte = 0; byte < kSize; byte++)
        differ += canvas.data()[byte] != other.data()[byte];
      frames++;
      apart += differ > kSize / 4;
    }
  }
  check(tally.windows <= View::kWindows, "windows enough");
  check(full > frames / 2, "columns that are full");
  check(apart < frames / 50, "a view without its windows is nearly the same");
}

// The stones of each place: whole after so many rows, whatever the number painted at a time, their colours all apart.
void check_stones() {
  const auto at_once = std::make_unique<Stones>(), by_rows = std::make_unique<Stones>();
  for (int place = 0; place < kPlaceCount; place++) {
    const std::string name = std::string("the stones of ") + kPlaces[place].name;
    at_once->begin(place);
    at_once->paint(Stones::kRows);
    by_rows->begin(place);
    for (int rows = 1; !by_rows->ready(); rows = rows % 7 + 1)
      by_rows->paint(rows);
    check(at_once->ready() && at_once->tones() == by_rows->tones(), name + ": painted by rows");
    check(at_once->tones() < Stones::kTones, name + ": colours enough");  // else some are only near
    for (int pattern = 0; pattern < Stones::kPatterns; pattern++)
      check(!std::memcmp(at_once->texels(pattern), by_rows->texels(pattern), Stones::kSide * Stones::kSide),
            name + ": the same pattern by rows");
  }
}

void check_places() {
  const char *const kNames[] = {"base", "citadel", "foundry", "inferno"};
  constexpr int kSlot = DemonsEffect::kSlot;
  Show tour({});
  std::set<int> turn;
  std::set<uint32_t> games;
  for (int number = 0; number < 8; number++) {
    tour.draw(number * kSlot + 40);
    turn.insert(tour.effect->place_of_game(uint32_t(number)));
    games.insert(state(tour.effect->game()));
    check(tour.effect->place_of_game(uint32_t(number)) == tour.effect->place_of_game(uint32_t(number + 4)),
          "the places come back in the same order");
  }
  check(turn.size() == 4, "every place in turn");
  check(games.size() == 8, "a game is another one than the one before");
  std::set<int> first;
  for (uint32_t seed = 1; seed <= 40; seed++)
    first.insert(Show({}, seed).effect->place_of_game(0));
  check(first.size() == 4, "the first place depends on the seed");
  std::set<Frame> views;
  for (int place = 0; place < 4; place++) {
    Show stay({{"place", kNames[place]}});
    for (uint32_t number = 0; number < 5; number++)
      check(stay.effect->place_of_game(number) == place, std::string("a single place: ") + kNames[place]);
    views.insert(stay.draw(300));
  }
  check(views.size() == 4, "each place has its colours");
  check(Show({{"place", "tour"}}).draw(500) == Show({}).draw(500), "the tour is the default");
  check(Show({{"hud", "true"}}).draw(500) == Show({}).draw(500), "the bar is there by default");
  check(Show({{"hud", "false"}}).draw(500) != Show({}).draw(500), "the view without the bar");
}

// Whatever the options, a mirror that joins at any step draws what the display draws, from its first frame on, and so
// does a frame drawn alone.
void check_late_mirror() {
  using zilloscope::Params;
  for (const Params &params :
       {Params{}, Params{{"hud", "false"}}, Params{{"place", "base"}, {"speed", "2.5"}},
        Params{{"place", "inferno"}, {"hud", "false"}, {"speed", "0.5"}}}) {
    std::string name = "a late mirror";
    for (const auto &[key, value] : params)
      name += ", " + key + " " + value;
    constexpr int kSteps = 2 * DemonsEffect::kSlot + 200, kLong = 8;
    Show display(params);
    std::vector<Frame> frames;
    for (int step = 0; step < kSteps; step++)
      frames.push_back(display.draw(step));
    for (int from = 1; from + kLong < kSteps; from += 97) {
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

int main(int argc, char **argv) {
  if (argc > 1 && !std::strcmp(argv[1], "choose"))
    return choose();
  Tally tally;
  const int maps = check_maps();
  check_games(tally);
  check_windows(tally);
  check_stones();
  check_places();
  check_late_mirror();
  std::printf("%d maps, %d games of %.0f to %.0f s, %d of them rough and %d where he nearly dies, life never under %d: "
              "%d steps without a move at most, %d ways looked for in a game, %d windows in a column, %d shots and %d "
              "events at once; %d failure(s), %d + %d bytes\n",
              maps, tally.games, double(tally.first * int(kStepMs)) / 1000, double(tally.last * int(kStepMs)) / 1000,
              tally.wounded, tally.dying, tally.life, tally.halt, tally.searches, tally.windows, tally.shots,
              tally.events, failures, int(sizeof(Game)), int(sizeof(View)));
  return failures ? 1 : 0;
}
