// The rounds of Megazillo's bombers (megazillo_effects/bombers.h), played from a seed and a number: over thousands of
// them, every round ends in time with one winner, nobody walks through a wall, a crate or a bomb, the four colours win
// as often, the flames catch the players now and then, and the same round comes out of the same seed. Then the effect: its
// arenas in turn or a single one, whose rounds still differ, and the frames of a mirror that joins late.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../components/zilloscope_gfx/canvas.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/bombers.h"

using megazillo::BomberRound;
using megazillo::BombersEffect;
using Block = BomberRound::Block;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
  if (!ok && failures++ < 20)
    std::printf("FAIL %s\n", what.c_str());
}

bool neighbours(int a, int b) {
  constexpr int kColumns = BomberRound::kColumns;
  return std::abs(a % kColumns - b % kColumns) + std::abs(a / kColumns - b / kColumns) == 1;
}

int alive(const BomberRound &round) {
  int count = 0;
  for (int i = 0; i < BomberRound::kPlayers; i++)
    count += !round.player(i).dead;
  return count;
}

int crates(const BomberRound &round) {
  int count = 0;
  for (int c = 0; c < BomberRound::kCells; c++)
    count += round.block(c) == Block::CRATE;
  return count;
}

struct Tally {
  int wins[BomberRound::kPlayers] = {};
  int hearts{0}, burnt{0}, crushed{0}, broken{0}, over{0}, bombs{0}, sparks{0}, fires{0};
};

// Plays a round; what is wrong with it, the first fault found; empty when none.
std::string play(BomberRound &round, Tally &tally) {
  std::string fault;
  const auto expect = [&](bool ok, const char *what) {
    if (!ok && fault.empty())
      fault = std::string(what) + " at step " + std::to_string(round.at() - 1);
  };
  const int crates_first = crates(round);
  while (round.at() < BomberRound::kSlot) {
    BomberRound::Player before[BomberRound::kPlayers];
    for (int i = 0; i < BomberRound::kPlayers; i++)
      before[i] = round.player(i);
    round.step();
    const int now = round.at() - 1, left = alive(round);  // the step just played
    expect(left >= 1, "nobody left");
    if (now < BomberRound::kStart)
      expect(round.bomb_count() == 0, "a bomb before the start");
    for (int i = 0; i < BomberRound::kPlayers; i++) {
      const BomberRound::Player &p = round.player(i), &was = before[i];
      if (was.dead) {
        expect(p.dead == was.dead && p.cell == was.cell && p.to == was.to, "a dead player who moves");
        continue;
      }
      expect(p.cell == p.to || neighbours(p.cell, p.to), "a step longer than a cell");
      expect(p.cell == was.cell || (p.cell == was.to && was.left == 1), "a player elsewhere");
      expect(p.left ? p.left <= p.pace : p.cell == p.to, "a player who never arrives");
      if (p.left && p.left == p.pace && !round.over()) {  // he sets off
        expect(round.block(p.to) == Block::NONE, "a player in a wall");
        for (int k = 0; k < round.bomb_count(); k++)
          expect(round.bomb(k).cell != p.to || round.bomb(k).born == now, "a player on a bomb");
      }
      if (!p.dead && left > 1)
        expect(round.block(BomberRound::stands(p)) == Block::NONE, "a player under a block");
      expect(p.reach >= 2 && p.reach <= BomberRound::kLongest && p.pace >= 5 && p.pace <= 9 && p.bombs >= 1 &&
                 p.bombs <= BomberRound::kMostBombs && (p.out <= p.bombs || round.over()) && p.out >= 0,
             "a player out of his limits");
      if (p.dead) {
        tally.crushed += p.flat || now == BomberRound::kStop - 2;
        tally.burnt += !p.flat && now != BomberRound::kStop - 2;
      }
      tally.hearts += p.hurt == now;
    }
    int fires = 0;
    for (int c = 0; c < BomberRound::kCells; c++)
      fires += round.burning(c) > 0;
    tally.fires = std::max(tally.fires, fires);
    tally.bombs = std::max(tally.bombs, round.bomb_count());
    tally.sparks = std::max(tally.sparks, round.spark_count());
    expect(!round.over() || round.winner() >= 0, "an end without a winner");
    if (now == BomberRound::kFall)
      tally.broken += crates_first - crates(round);
  }
  expect(alive(round) == 1, "one player left, no more, no less");
  expect(round.over() > BomberRound::kStart && round.over() <= BomberRound::kStop, "a round that does not end in time");
  expect(round.winner() >= 0 && !round.player(std::max(0, round.winner())).dead, "a winner who is dead");
  if (round.winner() >= 0)
    tally.wins[round.suit(round.winner())]++;
  tally.over += round.over();
  return fault;
}

using Frame = std::vector<uint8_t>;
constexpr uint32_t kStepMs = 33;

// The effect from its start, at the steps `from` to `to`; keeps the last frame.
struct Show {
  explicit Show(const zilloscope::Params &params) : effect(params) {
    zilloscope::Rng rng(77);
    effect.start(canvas, rng);
  }
  Frame draw(int step) {
    zilloscope::Rng rng(1);
    effect.render(canvas, uint64_t(step) * kStepMs, kStepMs, rng);
    return Frame(canvas.data(), canvas.data() + 192 * 64 * 3);
  }
  zilloscope::Canvas canvas{192, 64};
  BombersEffect effect;
};

// The colour of the border, that tells the arena.
uint32_t border(const Frame &frame) {
  const uint8_t *p = &frame[(30 * 192 + 1) * 3];
  return uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
}

void check_arenas() {
  constexpr int kSlot = BomberRound::kSlot, kMiddle = 200;
  std::set<uint32_t> turn;
  Show tour({});
  for (int n = 0; n < 4; n++) {
    const uint32_t color = border(tour.draw(n * kSlot + kMiddle));
    turn.insert(color);
    check(border(tour.draw((n + 4) * kSlot + kMiddle)) == color, "the arenas come back in the same order");
  }
  check(turn.size() == 4, "four arenas in turn");
  std::set<uint32_t> single;
  for (const char *arena : {"garden", "ice", "factory", "beach"}) {
    Show stay({{"arena", arena}});
    std::set<uint32_t> colors;
    std::set<Frame> frames;
    for (int n = 0; n < 5; n++) {
      const Frame frame = stay.draw(n * kSlot + kMiddle);
      colors.insert(border(frame));
      frames.insert(frame);
    }
    check(colors.size() == 1, std::string("a single arena: ") + arena);
    check(frames.size() == 5, std::string("rounds that differ in a single arena: ") + arena);
    single.insert(*colors.begin());
  }
  check(single == turn, "a single arena is one of the tour's");
  Show all({{"arena", "tour"}});
  check(all.draw(kMiddle) == Show({}).draw(kMiddle), "the tour is the default");
}

// Whatever the options, a mirror that joins at any step draws what the display draws.
void check_late_mirror() {
  for (const zilloscope::Params &params :
       {zilloscope::Params{}, zilloscope::Params{{"style", "dark"}}, zilloscope::Params{{"arena", "ice"}},
        zilloscope::Params{{"style", "dark"}, {"arena", "beach"}, {"speed", "2.5"}}}) {
    std::string name = "a late mirror";
    for (const auto &[key, value] : params)
      name += ", " + key + " " + value;
    Show display(params);
    std::vector<Frame> frames;
    for (int step = 0; step < 2 * BomberRound::kSlot + 100; step++)
      frames.push_back(display.draw(step));
    for (const int from : {1, 730, 1287, 1499, 1500, 2999, 3000}) {
      Show mirror(params);
      bool same = true;
      for (int step = from; step < from + 60; step++)
        same &= mirror.draw(step) == frames[size_t(step)];
      check(same, name + ", from step " + std::to_string(from));
    }
  }
}

}  // namespace

int main() {
  constexpr uint32_t kRounds = 2000;
  BomberRound round, again;
  Tally tally;
  for (uint32_t i = 0; i < kRounds; i++) {
    const uint32_t seed = i * 7919 + 1, number = i % 64;
    round.begin(seed, number);
    const std::string fault = play(round, tally);
    check(fault.empty(), "seed " + std::to_string(seed) + " round " + std::to_string(number) + ": " + fault);
  }
  const auto each = [](int count) { return double(count) / kRounds; };
  for (const int wins : tally.wins)
    check(wins > int(kRounds) * 22 / 100 && wins < int(kRounds) * 28 / 100, "the four colours win as often");
  check(each(tally.hearts) > 1, "the flames catch the players now and then");
  check(tally.burnt > int(kRounds), "the flames take a player out of a round");
  check(each(tally.broken) > 30, "the players break crates");
  check(tally.bombs <= BomberRound::kBombs && tally.sparks < BomberRound::kSparks, "a round holds all that comes");

  // A round depends on nothing but the seed and the number, whatever was played before in the same object.
  round.begin(5, 2);
  again.begin(5, 2);
  bool same = true;
  for (int n = 0; n < BomberRound::kSlot; n++) {
    round.step();
    again.step();
    for (int i = 0; i < BomberRound::kPlayers; i++)
      same &= round.player(i).cell == again.player(i).cell && round.player(i).hearts == again.player(i).hearts;
    same &= round.bomb_count() == again.bomb_count() && round.over() == again.over() && round.winner() == again.winner();
  }
  check(same, "the same round from the same seed");
  check_arenas();
  check_late_mirror();
  std::printf("%u rounds, wins %d %d %d %d, over at step %.0f; a round: %.2f hearts lost, %.2f players burnt, %.2f "
              "crushed, %.1f crates broken before the blocks fall; at most %d bombs, %d cells in flames, %d sparks: "
              "%d failure(s), %d bytes\n",
              unsigned(kRounds), tally.wins[0], tally.wins[1], tally.wins[2], tally.wins[3], each(tally.over),
              each(tally.hearts), each(tally.burnt), each(tally.crushed), each(tally.broken), tally.bombs, tally.fires,
              tally.sparks, failures, int(sizeof(BomberRound)));
  return failures ? 1 : 0;
}
