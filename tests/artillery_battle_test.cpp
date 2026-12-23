// The battles of Megazillo's artillery (megazillo_effects/artillery_battle.h). Those that are shown
// (artillery_draws.h), in every place: one winner in good time, each team as often, everybody lands unhurt at the
// start, nobody ever stands inside the ground nor in the air, the points only go down, every shell comes to an end. The
// same rules hold in battles that nobody chose, whose shots are searched here: the mind of the moles is in this file,
// the display only plays its shots again. Then the effect (artillery.h): a frame drawn alone is the one of who has seen
// everything, and both views show the same battle.
//     zs_artillery_battle_test choose
// chooses the battles again after a change of the rules, and writes the lines of kBattles.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/artillery.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/artillery_draws.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/tour.h"

using Game = megazillo::ArtilleryBattle;
using megazillo::ArtilleryEffect;
using megazillo::hash32;
using zilloscope::Rng;
using namespace megazillo::artillery;

namespace {

using Weapon = Game::Weapon;
using Phase = Game::Phase;
using Shot = Game::Shot;

int failures = 0;

void check(bool ok, const char *what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what);
  }
}

// ======================= the mind =======================

// What a shell is worth where it falls: the points it takes from the others, their loss counted more, those of its own
// twice; failing that, how near it falls.
float worth(const Game &game, float x, float y, const Game::Power &blast, const Game::Unit &me) {
  float value = 0, nearest = 99;
  for (int i = 0; i < Game::kUnits; i++) {
    const Game::Unit &unit = game.unit(i);
    if (unit.dead)
      continue;
    const float dx = unit.x - x, dy = unit.y - 4 - y, away = std::sqrt(dx * dx + dy * dy);
    const float hurt = std::max(0.0f, 1 - away / (blast.reach * 1.9f)) * blast.hurt;
    if (unit.team == me.team) {
      value -= hurt * 2.2f;
      continue;
    }
    value += std::min(hurt, float(unit.points)) + (hurt >= float(unit.points) ? 14 : 0);
    nearest = std::min(nearest, away);
  }
  return value * 10 - nearest * 0.4f + (y > 61 ? -30 : 0);
}

// A mole tries 40 shots, and keeps the best; now and then it calls the bomber instead, on somebody in the open, far
// from its own.
Shot decide(const Game &game, Rng &rng) {
  const Game::Unit &me = *game.playing();
  Shot best{};
  float most = -1e9f;
  for (int n = 0; n < 40; n++) {
    constexpr Weapon kKinds[] = {Weapon::ROCKET, Weapon::ROCKET, Weapon::GRENADE, Weapon::CLUSTER};
    Shot shot;
    shot.weapon = kKinds[rng.below(4)];
    const bool left = rng.below(100) < (me.x > 96 ? 78u : 22u);
    const int angle = 12 + int(rng.below(107));
    shot.angle = int8_t(left ? -angle : angle);
    shot.force = uint8_t(40 + rng.below(61));
    Game::Shell shell = game.launch(me, shot);
    while (!game.fly(shell)) {
    }
    const bool cluster = shot.weapon == Weapon::CLUSTER;
    const float value = worth(game, shell.x, shell.y, Game::power(cluster ? Weapon::BIT : shot.weapon), me) -
                        (cluster ? 20.0f : 0.0f);
    if (value > most) {
      most = value;
      best = shot;
    }
  }
  if (!game.calls(me.team) || rng.below(3))
    return best;
  const Game::Unit *foes[Game::kUnits];
  uint32_t count = 0;
  for (int i = 0; i < Game::kUnits; i++)
    if (!game.unit(i).dead && game.unit(i).team != me.team)
      foes[count++] = &game.unit(i);
  const Game::Unit &foe = *foes[rng.below(count)];
  float roof = 0;
  while (roof < 62 && !game.solid(foe.x, roof))
    roof++;
  bool clear = roof >= foe.y - 2;
  for (int i = 0; i < Game::kUnits; i++)
    clear &= game.unit(i).dead || game.unit(i).team != me.team || std::fabs(game.unit(i).x - foe.x) > 22;
  return clear ? Shot{Weapon::BOMBER, int8_t(foe.x < me.x ? -1 : 1), uint8_t(foe.x)} : best;
}

// ======================= the rules =======================

struct Played {
  std::string fault;  // the first one, empty when none
  bool unhurt{true}, apart{true};
  int turns{0}, shells{0}, events{0}, longest{0};
  bool fired[4] = {};
};

// Plays a battle to the end of its time; with `mind`, its shots are searched and written in `battle`.
Played play(Game &game, int place, Battle &battle, bool mind) {
  Played played;
  Rng rng(hash32(battle.draw, uint32_t(place), 99) | 1);
  if (mind)
    battle.turns = 0;
  game.begin(place, battle.draw, battle.shots, mind ? kMostTurns : battle.turns);
  const auto expect = [&](bool ok, const char *what) {
    if (!ok && played.fault.empty())
      played.fault = std::string(what) + " at step " + std::to_string(game.at());
  };
  for (int i = 0; i < Game::kUnits; i++)
    for (int j = 0; j < i; j++)
      played.apart &= std::fabs(game.unit(i).x - game.unit(j).x) >= kApart;
  Game::Unit before[Game::kUnits];
  while (game.at() < Game::kSlot) {
    for (int i = 0; i < Game::kUnits; i++)
      before[i] = game.unit(i);
    if (game.phase() == Phase::THINK && !game.over()) {
      if (mind && game.turns() < kMostTurns) {
        battle.shots[game.turns()] = decide(game, rng);
        battle.turns++;
      }
      if (game.turns() < kMostTurns)
        played.fired[int(battle.shots[game.turns()].weapon)] = true;
    }
    game.step();
    bool blast = false;  // in this step: who stood there falls from the next one on
    for (int i = 0; i < game.event_count(); i++)
      blast |= game.event(i).at == game.at() && game.event(i).kind == Game::Kind::BLAST;
    played.shells = std::max(played.shells, game.shell_count());
    played.events = std::max(played.events, game.event_count());
    for (int i = 0; i < game.shell_count(); i++)
      played.longest = std::max(played.longest, game.shell(i).age);
    for (int i = 0; i < Game::kUnits; i++) {
      const Game::Unit &unit = game.unit(i);
      expect(unit.points <= before[i].points && unit.shown <= before[i].shown && unit.shown >= unit.points,
             "points that go up");
      expect(!before[i].dead || unit.dead == before[i].dead, "a mole that comes back");
      if (unit.air || unit.sunk || blast)
        continue;
      expect(!game.solid(unit.x, unit.y - 0.25f), "a mole inside the ground");
      const float under = unit.y + 0.25f;
      expect(game.solid(unit.x, under) || game.solid(unit.x - 1.4f, under) || game.solid(unit.x + 1.4f, under),
             "a mole in the air");
    }
    if (game.at() == Game::kReady)
      for (int i = 0; i < Game::kUnits; i++)
        played.unhurt &= !game.unit(i).air && !game.unit(i).sunk && game.unit(i).points == Game::kPoints;
  }
  played.turns = game.turns();
  if (game.over()) {
    expect(game.winner() < 0 ? !game.alive(0) && !game.alive(1)
                             : game.alive(game.winner()) && !game.alive(game.winner() ^ 1),
           "a winner who has lost");
    expect(!game.shell_count(), "a shell that still flies");
  }
  return played;
}

// Whether the land, before anything falls on it, holds in large pieces.
bool whole(int place, uint32_t draw) {
  static Game game;
  game.begin(place, draw, nullptr, 0);
  std::vector<bool> seen(size_t(Game::kColumns * Game::kRows));
  std::vector<int> piece;
  for (int start = 0; start < Game::kColumns * Game::kRows; start++) {
    const auto take = [&](int column, int row) {
      if (column < 0 || row < 0 || column >= Game::kColumns || row >= Game::kRows || !game.cell(column, row))
        return;
      const int at = row * Game::kColumns + column;
      if (!seen[size_t(at)]) {
        seen[size_t(at)] = true;
        piece.push_back(at);
      }
    };
    piece.clear();
    take(start % Game::kColumns, start / Game::kColumns);
    if (piece.empty())
      continue;
    for (size_t i = 0; i < piece.size(); i++) {
      const int column = piece[i] % Game::kColumns, row = piece[i] / Game::kColumns;
      take(column - 1, row);
      take(column + 1, row);
      take(column, row - 1);
      take(column, row + 1);
    }
    if (int(piece.size()) < kLeastPiece)
      return false;
  }
  return true;
}

// Whether a battle that was played is one to show.
bool shows(const Game &game, const Played &played) {
  int kinds = 0;
  for (const bool fired : played.fired)
    kinds += fired;
  return played.fault.empty() && played.unhurt && played.apart && kinds >= 3 && game.over() >= kFirstEnd &&
         game.over() <= kLastEnd && game.winner() >= 0 && played.turns <= kMostTurns;
}

// ======================= the battles that are shown =======================

// The first draws that give battles to show, as many for each team, enough of them with the bomber and with a cluster;
// then mixed: the winner of a battle must say nothing of the next one.
int choose() {
  constexpr int kHalf = kEach / 2;
  static Game game;
  std::printf("The lines of kBattles, in projects/megazillo/esphome/components/megazillo_effects/artillery_draws.h:\n");
  for (int place = 0; place < Game::kPlaces; place++) {
    std::vector<Battle> taken;
    int wins[2] = {}, bombers = 0, clusters = 0;
    for (uint32_t draw = 1; draw < 65536 && int(taken.size()) < kEach; draw++) {
      if (!whole(place, draw))
        continue;
      Battle battle{};
      battle.draw = uint16_t(draw);
      const Played played = play(game, place, battle, true);
      if (!shows(game, played) || wins[game.winner()] == kHalf)
        continue;
      const int left = kEach - int(taken.size()) - 1;  // to take after this one
      const bool bomber = played.fired[int(Weapon::BOMBER)], cluster = played.fired[int(Weapon::CLUSTER)];
      if (kWithBomber - bombers - bomber > left || kWithCluster - clusters - cluster > left)
        continue;
      wins[game.winner()]++;
      bombers += bomber;
      clusters += cluster;
      taken.push_back(battle);
    }
    if (int(taken.size()) < kEach) {
      std::printf("Not enough battles are fit to be shown: change the rules, or what is asked of a battle.\n");
      return 1;
    }
    const auto key = [](const Battle &battle) { return hash32(battle.draw, 3); };
    std::sort(taken.begin(), taken.end(), [&](const Battle &a, const Battle &b) { return key(a) < key(b); });
    std::printf("    {\n");
    for (const Battle &battle : taken) {
      std::string line = "        {" + std::to_string(battle.draw) + ", " + std::to_string(battle.turns) + ", {";
      for (int i = 0; i < battle.turns; i++) {
        const Shot &shot = battle.shots[i];
        const std::string next = std::string("{") + "RGCB"[int(shot.weapon)] + ", " + std::to_string(shot.angle) +
                                 ", " + std::to_string(shot.force) + "}" + (i + 1 < battle.turns ? "," : "}},");
        if (line.size() + next.size() > 119) {
          std::printf("%s\n", line.c_str());
          line = "         ";
        }
        line += (line.back() == '{' ? "" : " ") + next;
      }
      std::printf("%s\n", line.c_str());
    }
    std::printf("    },\n");
  }
  return 0;
}

// Those of kBattles are fit to be shown, all different, as many for each team, and everything is seen in each place.
void check_shown() {
  static Game game;
  int wrong = 0, twice = 0, uneven = 0, missing = 0;
  for (int place = 0; place < Game::kPlaces; place++) {
    std::set<uint32_t> draws;
    int wins[2] = {}, with[4] = {};
    for (Battle battle : kBattles[place]) {
      draws.insert(battle.draw);
      const int turns = battle.turns;
      if (turns < 1 || turns > kMostTurns) {
        wrong++;
        continue;
      }
      const Played played = play(game, place, battle, false);
      wrong += !whole(place, battle.draw) || !shows(game, played) || played.turns != turns;
      wins[game.winner() == 1]++;
      for (int weapon = 0; weapon < 4; weapon++)
        with[weapon] += played.fired[weapon];
    }
    twice += kEach - int(draws.size());
    uneven += wins[0] != wins[1];
    missing += !with[int(Weapon::ROCKET)] || !with[int(Weapon::GRENADE)] || with[int(Weapon::CLUSTER)] < kWithCluster ||
               with[int(Weapon::BOMBER)] < kWithBomber;
  }
  if (!wrong && !twice && !uneven && !missing)
    return;
  failures++;
  std::printf("FAIL artillery_battle: choose the battles again. The rules or the list have changed: %d battle(s) of\n"
              "kBattles are not fit to be shown, %d are there twice; in %d place(s) the teams do not win as often, in\n"
              "%d a weapon is not seen enough.\n"
              "Run\n"
              "    build/native/zs_artillery_battle_test choose\n"
              "and put the lines that it writes in kBattles, in "
              "projects/megazillo/esphome/components/megazillo_effects/artillery_draws.h.\n",
              wrong, twice, uneven, missing);
}

// The four places in turn, or only one, and in each of them the whole list before a battle comes back.
void check_order() {
  bool turns = true, stays = true, all = true;
  for (uint32_t seed = 0; seed < 300; seed++)
    for (const uint32_t from : {0u, 1000u + seed}) {
      std::set<int> seen[Game::kPlaces], alone;
      for (uint32_t i = 0; i < uint32_t(Game::kPlaces * kEach); i++) {
        const Pick pick = battle_of(seed * 7919, from + i, megazillo::kTour);
        turns &= battle_of(seed * 7919, from + i + 1, megazillo::kTour).place == (pick.place + 1) % Game::kPlaces;
        seen[pick.place].insert(pick.battle);
      }
      const int stay = int(seed % uint32_t(Game::kPlaces));
      for (uint32_t i = 0; i < uint32_t(kEach); i++) {
        const Pick pick = battle_of(seed * 7919, from + i, stay);
        stays &= pick.place == stay;
        alone.insert(pick.battle);
      }
      all &= int(alone.size()) == kEach;
      for (const std::set<int> &battles : seen)
        all &= int(battles.size()) == kEach;
    }
  check(turns, "the four places in turn");
  check(stays, "always the place that the option names");
  check(all, "the whole list before a battle comes back");
}

bool same(const Game &a, const Game &b) {
  bool same = a.at() == b.at() && a.over() == b.over() && a.winner() == b.winner() && a.phase() == b.phase() &&
              a.wind() == b.wind() && a.shell_count() == b.shell_count() && a.event_count() == b.event_count();
  for (int i = 0; i < Game::kUnits; i++) {
    const Game::Unit &one = a.unit(i), &other = b.unit(i);
    same &= one.x == other.x && one.y == other.y && one.vx == other.vx && one.vy == other.vy &&
            one.points == other.points && one.shown == other.shown && one.team == other.team && one.dead == other.dead;
  }
  for (int i = 0; same && i < a.shell_count(); i++)
    same &= a.shell(i).x == b.shell(i).x && a.shell(i).y == b.shell(i).y;
  return same;
}
bool same_land(const Game &a, const Game &b) {
  for (int row = 0; row < Game::kRows; row++)
    for (int column = 0; column < Game::kColumns; column++)
      if (a.cell(column, row) != b.cell(column, row))
        return false;
  return true;
}

// Battles that nobody chose, their shots searched here: what must hold in any of them. Then a battle depends on nothing
// but its place, its draw and its shots, whatever was played before in the same object.
void check_rules() {
  constexpr uint32_t kDraws = 250;
  static Game game, again;
  int wins[2] = {}, over = 0, shells = 0, events = 0, longest = 0, faults = 0;
  for (int place = 0; place < Game::kPlaces; place++)
    for (uint32_t draw = 1; draw <= kDraws; draw++) {
      Battle battle{};
      battle.draw = uint16_t(draw * 31);
      const Played played = play(game, place, battle, true);
      if (!played.fault.empty() && faults++ < 10)
        std::printf("FAIL place %d, draw %u: %s\n", place, unsigned(battle.draw), played.fault.c_str());
      over += game.over() > 0;
      if (game.over() && game.winner() >= 0)
        wins[game.winner()]++;
      shells = std::max(shells, played.shells);
      events = std::max(events, played.events);
      longest = std::max(longest, played.longest);
    }
  failures += faults;
  check(std::abs(wins[0] - wins[1]) < int(kDraws) * Game::kPlaces / 10, "both teams win about as often");
  check(shells < 10 && events < 20, "room for all that flies and happens");
  check(longest < 300, "a shell without an end");

  bool alike = true;
  for (int place = 0; place < Game::kPlaces; place++) {
    const Battle &battle = kBattles[place][0];
    again = Game();
    again.begin(place, battle.draw, battle.shots, battle.turns);
    game.begin(place, battle.draw, battle.shots, battle.turns);
    for (int n = 0; n < Game::kSlot; n++) {
      game.step();
      again.step();
      alike &= same(game, again);
    }
    alike &= same_land(game, again);
  }
  check(alike, "the same battle from the same draw");
  std::printf("%d battles searched: %d over in time, wins %d %d; at most %d shells and %d events at once, a shell "
              "flies %d steps at most; %d bytes\n",
              int(kDraws) * Game::kPlaces, over, wins[0], wins[1], shells, events, longest, int(sizeof(Game)));
}

// ======================= the effect =======================

// The frames of who has seen everything, and those of who comes at a step, with nothing replayed: for one frame here
// and there, and for a while at the seams between two battles and while a land is painted.
bool drawn_alone(const zilloscope::Params &params, uint32_t seed) {
  constexpr uint64_t kStep = 33;
  constexpr int kEnd = 2 * Game::kSlot + 200;
  zilloscope::Canvas canvas(192, 64), late_canvas(192, 64);
  ArtilleryEffect effect(params);
  Rng rng(seed);
  effect.start(canvas, rng);
  std::vector<ArtilleryEffect> late;  // the one that came last, if it goes on
  Rng late_rng(seed);
  for (int n = 0; n < kEnd; n++) {
    effect.render(canvas, uint64_t(n) * kStep, uint32_t(kStep), rng);
    const bool seam = n % Game::kSlot < 70;
    if (n % 101 == 0 || (seam && n % 13 == 0)) {
      late.clear();
      late.emplace_back(params);
      late_rng = Rng(seed);
      late.back().start(late_canvas, late_rng);
      std::fill(late_canvas.data(), late_canvas.data() + 192 * 64 * 3, uint8_t(77));
    } else if (!seam && n / 101 % 3) {
      continue;
    }
    late.back().render(late_canvas, uint64_t(n) * kStep, uint32_t(kStep), late_rng);
    if (std::memcmp(canvas.data(), late_canvas.data(), 192 * 64 * 3) != 0) {
      std::printf("seed %u: another frame at step %d\n", unsigned(seed), n);
      return false;
    }
  }
  return true;
}

// Close up or not, the same battles.
bool one_battle(uint32_t seed) {
  zilloscope::Canvas canvas(192, 64);
  ArtilleryEffect field({}), close({{"close_up", "true"}});
  Rng rng(seed), close_rng(seed);
  field.start(canvas, rng);
  close.start(canvas, close_rng);
  for (int n = 0; n < 4 * Game::kSlot; n += 7) {
    field.render(canvas, uint64_t(n) * 33, 33, rng);
    close.render(canvas, uint64_t(n) * 33, 33, close_rng);
    if (!same(field.battle(), close.battle()) || (n % 350 == 0 && !same_land(field.battle(), close.battle())))
      return false;
  }
  return true;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc > 1 && !std::strcmp(argv[1], "choose"))
    return choose();
  check_rules();
  check_shown();
  check_order();
  check(drawn_alone({}, 11), "a frame drawn alone, the whole field");
  check(drawn_alone({{"close_up", "true"}}, 12), "a frame drawn alone, close up");
  check(drawn_alone({{"place", "snow"}, {"hud", "false"}}, 13), "a frame drawn alone, in one place");
  check(drawn_alone({{"place", "moon"}, {"close_up", "true"}, {"speed", "2.5"}}, 14), "a frame drawn alone, faster");
  check(one_battle(15) && one_battle(16), "one battle for both views");
  std::printf("%d battles shown: %d failure(s)\n", kEach * Game::kPlaces, failures);
  return failures ? 1 : 0;
}
