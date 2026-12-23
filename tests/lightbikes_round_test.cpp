// The rounds of Megazillo's lightbikes (megazillo_effects/lightbikes_round.h), played from their draws: each ends with
// one winner, who has not lost, before its time is up; nobody goes through a wall nor out of the arena, and who runs
// into one loses; the four colours win about as often; the same round comes out of the same draw. Those that are shown
// (lightbikes_draws.h) are what they were chosen for. Then the effect (lightbikes.h): in each style, a mirror that
// joins late draws the same frames.
//     zs_lightbikes_round_test choose
// chooses the rounds again after a change of the rules, and writes the lines of kDraws.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/lightbikes.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/lightbikes_draws.h"

using megazillo::BikeRound;
using megazillo::LightbikesEffect;
using namespace megazillo::lightbikes;

namespace {

int failures = 0;

void check(bool ok, const char *what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what);
  }
}

// The straight pieces of a path: a sheet each in the views in depth, and one more up to the rider.
int pieces(const BikeRound::Rider &rider) {
  int count = 1;
  for (int j = 1; j + 1 < rider.length; j++) {
    const BikeRound::Cell *cell = rider.path + j;
    count += cell[1].x - cell[0].x != cell[0].x - cell[-1].x || cell[1].y - cell[0].y != cell[0].y - cell[-1].y;
  }
  return count + 1;
}

// Plays a round beside a board of its own; the first fault found, empty when none.
struct Played {
  std::string fault;
  int length{0}, sheets{0};
};
Played play(BikeRound &round) {
  constexpr int kNobody = -1;
  Played played;
  const auto expect = [&](bool ok, const char *what) {
    if (!ok && played.fault.empty())
      played.fault = std::string(what) + " at step " + std::to_string(round.at());
  };
  int8_t board[BikeRound::kHeight][BikeRound::kWidth];
  std::memset(board, kNobody, sizeof(board));
  int lengths[BikeRound::kRiders] = {};
  while (round.at() < BikeRound::kSlot) {
    round.step();
    int riding = 0, sheets = 4;  // the arena's sides
    for (int i = 0; i < BikeRound::kRiders; i++) {
      const BikeRound::Rider &rider = round.rider(i);
      riding += !rider.dead;
      sheets += pieces(rider);
      played.length = std::max(played.length, rider.length);
      expect(rider.length <= BikeRound::kMostPath, "a path too long");
      expect(rider.x >= 0 && rider.y >= 0 && rider.x < BikeRound::kWidth && rider.y < BikeRound::kHeight,
             "a rider out of the arena");
      expect(rider.length >= lengths[i] && rider.length <= lengths[i] + 1, "more than a cell at once");
      for (int j = lengths[i]; j < rider.length; j++) {  // the cells just taken
        const BikeRound::Cell cell = rider.path[j];
        expect(board[cell.y][cell.x] == kNobody, "through a wall");
        expect(j == 0 || std::abs(cell.x - rider.path[j - 1].x) + std::abs(cell.y - rider.path[j - 1].y) == 1,
               "a wall with a hole");
        board[cell.y][cell.x] = int8_t(i);
      }
      lengths[i] = rider.length;
    }
    for (int i = 0; i < BikeRound::kRiders; i++) {  // the wall of who has lost is gone
      const BikeRound::Rider &rider = round.rider(i);
      if (rider.dead && !round.over())
        for (int8_t *cell = board[0]; cell < board[0] + sizeof(board); cell++)
          if (*cell == i)
            *cell = kNobody;
    }
    played.sheets = std::max(played.sheets, sheets);
    expect(riding >= 1, "nobody left");
    expect((riding == 1) == (round.over() > 0), "over when one is left, not before");
  }
  expect(round.over() > 0, "a round too long");
  expect(!round.rider(round.winner()).dead, "a winner who has lost");
  return played;
}

// ---- the rounds that are shown ----

// Plays a round to its end; whether it is one to show.
bool shows(BikeRound &round, uint32_t draw) {
  round.begin(draw);
  while (!round.over() && round.at() < BikeRound::kSlot)
    round.step();
  if (round.over() < kFirstEnd || round.over() > kLastEnd || round.blast_count() != BikeRound::kRiders - 1)
    return false;
  int last = kNobodyOut - kApart;
  for (int i = 0; i < round.blast_count(); i++) {
    if (round.blast(i).at - last < kApart)
      return false;
    last = round.blast(i).at;
  }
  return true;
}

// The first draws that give rounds to show, as many for each winner, then mixed: the winner of a round must say nothing
// of the next one.
int choose() {
  constexpr size_t kEach = size_t(kDrawCount / BikeRound::kRiders);
  static BikeRound round;
  std::vector<uint32_t> chosen;
  size_t wins[BikeRound::kRiders] = {};
  for (uint32_t draw = 1; draw < 65536 && chosen.size() < size_t(kDrawCount); draw++)
    if (shows(round, draw) && wins[round.winner()] < kEach) {
      wins[round.winner()]++;
      chosen.push_back(draw);
    }
  if (chosen.size() < size_t(kDrawCount)) {
    std::printf("Only %d rounds out of 65535 are fit to be shown: change the rules, or what is asked of a round.\n",
                int(chosen.size()));
    return 1;
  }
  const auto key = [](uint32_t draw) { return megazillo::hash32(draw, 3); };
  std::sort(chosen.begin(), chosen.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
  std::printf("The lines of kDraws, in projects/megazillo/esphome/components/megazillo_effects/lightbikes_draws.h:\n");
  for (size_t i = 0; i < chosen.size(); i++)
    std::printf("%s%u,%s", i % 16 ? " " : "    ", unsigned(chosen[i]), i % 16 == 15 ? "\n" : "");
  return 0;
}

struct Shown {
  int first_end{BikeRound::kSlot}, last_end{0}, wins[BikeRound::kRiders] = {};
};
Shown check_shown() {
  static BikeRound round;
  Shown shown;
  int wrong = 0;
  for (const uint32_t draw : kDraws) {
    wrong += !shows(round, draw);
    shown.wins[round.winner()]++;
    shown.first_end = std::min(shown.first_end, round.over());
    shown.last_end = std::max(shown.last_end, round.over());
  }
  int uneven = 0;
  for (const int count : shown.wins)
    uneven += count != kDrawCount / BikeRound::kRiders;
  const int twice = kDrawCount - int(std::set<uint32_t>(std::begin(kDraws), std::end(kDraws)).size());
  if (wrong || uneven || twice) {
    failures++;
    std::printf("FAIL lightbikes_round: choose the rounds again. The rules or the list have changed: %d round(s) of\n"
                "kDraws are not fit to be shown, %d are there twice, and the wins are %d %d %d %d instead of %d each.\n"
                "Run\n"
                "    build/native/zs_lightbikes_round_test choose\n"
                "and put the lines that it writes in kDraws, in "
                "projects/megazillo/esphome/components/megazillo_effects/lightbikes_draws.h.\n",
                wrong, twice, shown.wins[0], shown.wins[1], shown.wins[2], shown.wins[3],
                kDrawCount / BikeRound::kRiders);
  }
  bool whole = true;  // whatever the seed, and from any round on
  for (uint32_t seed = 0; seed < 200; seed++)
    for (const uint32_t from : {0u, 1000u + seed, 0xFFFFFFE0u}) {
      std::set<uint32_t> seen;
      for (uint32_t i = 0; i < uint32_t(kDrawCount); i++)
        seen.insert(draw_of(seed * 7919, from + i));
      whole &= int(seen.size()) == kDrawCount - twice;
    }
  check(whole, "the whole list before a round comes back");
  return shown;
}

// The frames drawn by who has seen everything, and by who joins in the middle of a round, with nothing replayed.
bool mirrors(const char *style, uint32_t seed) {
  constexpr uint64_t kStep = 33;
  zilloscope::Canvas canvas(192, 64), late_canvas(192, 64);
  LightbikesEffect effect(zilloscope::Params{{"style", style}}), late(zilloscope::Params{{"style", style}});
  zilloscope::Rng rng(seed), late_rng(seed);
  effect.start(canvas, rng);
  late.start(late_canvas, late_rng);
  const int joins = 7 * BikeRound::kSlot + 420, end = joins + 2 * BikeRound::kSlot;
  for (int n = 0; n < end; n++) {
    effect.render(canvas, uint64_t(n) * kStep, uint32_t(kStep), rng);
    if (n < joins)
      continue;
    late.render(late_canvas, uint64_t(n) * kStep, uint32_t(kStep), late_rng);
    if (std::memcmp(canvas.data(), late_canvas.data(), 192 * 64 * 3) != 0) {
      std::printf("%s, seed %u: another frame at step %d\n", style, unsigned(seed), n);
      return false;
    }
  }
  return true;
}

}  // namespace

int main(int argc, char **argv) {
  if (argc > 1 && !std::strcmp(argv[1], "choose"))
    return choose();
  constexpr uint32_t kRounds = 2000;
  static BikeRound round, again;
  int wins[BikeRound::kRiders] = {}, shortest = BikeRound::kSlot, longest = 0, length = 0, sheets = 0;
  for (uint32_t draw = 0; draw < kRounds; draw++) {
    round.begin(draw);
    const Played played = play(round);
    if (!played.fault.empty() && failures++ < 10)
      std::printf("FAIL draw %u: %s\n", unsigned(draw), played.fault.c_str());
    wins[round.winner()]++;
    shortest = std::min(shortest, round.over());
    longest = std::max(longest, round.over());
    length = std::max(length, played.length);
    sheets = std::max(sheets, played.sheets);
  }
  for (const int count : wins)
    check(count > int(kRounds) / 5 && count < int(kRounds) * 3 / 10, "the four colours win about as often");
  check(shortest > BikeRound::kStart + 60, "a round that is over at once");
  check(sheets <= LightbikesEffect::kSheets, "a frame holds all the walls");

  // A round depends on nothing but its draw, whatever was played before in the same object.
  round.begin(5);
  again = BikeRound();
  again.begin(5);
  bool same = true;
  for (int n = 0; n < BikeRound::kSlot; n++) {
    round.step();
    again.step();
    same &= round.over() == again.over() && round.winner() == again.winner() && round.closed() == again.closed();
    for (int i = 0; i < BikeRound::kRiders; i++) {
      const BikeRound::Rider &a = round.rider(i), &b = again.rider(i);
      same &= a.x == b.x && a.y == b.y && a.way == b.way && a.dead == b.dead && a.look == b.look &&
              a.length == b.length;
    }
  }
  check(same, "the same round from the same draw");

  const Shown shown = check_shown();
  for (const char *style : {"above", "arena", "behind"})
    check(mirrors(style, 11) && mirrors(style, 12), "a late mirror draws the same frames");

  std::printf("%u rounds, over between the steps %d and %d of %d; wins %d %d %d %d; at most %d cells of wall, "
              "%d sheets. %d are shown, over between %d and %d, wins %d %d %d %d: %d failure(s), %d bytes\n",
              unsigned(kRounds), shortest, longest, BikeRound::kSlot, wins[0], wins[1], wins[2], wins[3], length,
              sheets, kDrawCount, shown.first_end, shown.last_end, shown.wins[0], shown.wins[1], shown.wins[2],
              shown.wins[3], failures, int(sizeof(BikeRound)));
  return failures ? 1 : 0;
}
