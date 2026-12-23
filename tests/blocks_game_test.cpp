// The games of Megazillo's blocks (megazillo_effects/blocks_game.h), played from their draws beside a well kept by the
// test: each ends with one winner before its time is up; a piece never goes over another one nor out of the well, a
// full line always goes, the grey lines sent are the ones received; both sides win about as often; the same game comes
// out of the same draw. Those that are shown (blocks_draws.h) are what they were chosen for, and the look, the scenery
// and the animals always change from a game to the next. Then the effect (blocks.h): a frame drawn alone is the one of
// who has seen everything.
//     zs_blocks_game_test choose
// chooses the games again after a change of the rules, and writes the lines of kDraws.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/blocks.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/blocks_draws.h"

using megazillo::BlocksEffect;
using megazillo::BlocksGame;
using namespace megazillo::blocks;

namespace {

using Game = BlocksGame;
using Kind = Game::Kind;

int failures = 0;

void check(bool ok, const char *what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what);
  }
}

// ======================= the rules =======================

struct Pile {
  uint8_t cells[Game::kRows][Game::kColumns];
  static Pile of(const Game::Well &well) {
    Pile pile;
    std::memcpy(pile.cells, well.cells, sizeof(pile.cells));
    return pile;
  }
  bool operator==(const Pile &other) const { return !std::memcmp(cells, other.cells, sizeof(cells)); }
  bool full(int y) const {
    return std::all_of(cells[y], cells[y] + Game::kColumns, [](uint8_t cell) { return cell != 0; });
  }
  uint16_t full_rows() const {
    unsigned rows = 0;
    for (int y = 0; y < Game::kRows; y++)
      rows |= unsigned(full(y)) << y;
    return uint16_t(rows);
  }
  void clear(uint16_t rows) {
    for (int y = 0; y < Game::kRows; y++)  // from the top: what is above comes down
      if (rows >> y & 1) {
        std::memmove(cells[1], cells[0], size_t(y) * Game::kColumns);
        std::memset(cells[0], 0, Game::kColumns);
      }
  }
};

// Whether `after` is `before` with `lines` grey lines under it, all with the same hole.
bool risen(const Pile &before, const Pile &after, int lines) {
  if (std::memcmp(after.cells[0], before.cells[lines], size_t(Game::kRows - lines) * Game::kColumns) != 0)
    return false;
  int hole = -1;
  for (int y = Game::kRows - lines; y < Game::kRows; y++)
    for (int x = 0; x < Game::kColumns; x++) {
      const uint8_t cell = after.cells[y][x];
      if (cell == 0 && (hole < 0 || (hole == x && y > Game::kRows - lines)))
        hole = x;
      else if (cell != Game::kGrey || (hole == x))
        return false;
    }
  return lines == 0 || hole >= 0;
}

int sent_for(int lines) { return lines / 2; }

// Plays a game step by step and works out each well again from the one before; the first fault, empty when none.
struct Played {
  std::string fault;
  int events{0}, shots{0}, fours{0}, grey{0};
};
Played play(Game &game) {
  Played played;
  static Game before;
  const auto expect = [&](bool ok, const char *what) {
    if (!ok && played.fault.empty())
      played.fault = std::string(what) + " at step " + std::to_string(before.at());
    return ok;
  };
  int flying[Game::kSides] = {};  // grey lines on their way to each side
  while (game.at() < Game::kSlot && played.fault.empty()) {
    before = game;
    const int at = game.at();
    game.step();
    played.events = std::max(played.events, game.event_count());
    played.shots = std::max(played.shots, game.shot_count());
    int lost = 0, launched[Game::kSides] = {};
    for (int side = 0; side < Game::kSides; side++) {
      const Game::Well &was = before.well(side), &is = game.well(side);
      lost += is.dead != 0;
      const Pile old = Pile::of(was), now = Pile::of(is);
      // What came to it and what it did
      int due = was.due, lines = 0;
      for (int i = 0; i < game.event_count(); i++) {
        const Game::Event &event = game.event(i);
        if (event.at != at || event.side != side)
          continue;
        if (event.kind == Kind::HIT) {
          due += event.lines;
          flying[side] -= event.lines;
        } else {
          expect(lines == 0, "lines told twice");
          lines = event.lines;
        }
      }
      expect(flying[side] >= 0, "grey lines that nobody sent");
      if (before.over()) {  // the last lines of the winner go, nothing else moves
        Pile left = old;
        if (was.flash == 1)
          left.clear(was.full);
        expect(now == left && lines == 0 && is.due == was.due, "a game that goes on after its end");
        continue;
      }
      due += Game::rises_at(at);
      const int first = at & 1;  // to play at this step
      if (at > Game::kForce && side == (before.well(first ^ 1).height > before.well(first).height ? first ^ 1 : first))
        due += Game::kMostRise;
      if (game.over() && side != first && !is.dead) {  // the other one has just lost: it has nothing left to play
        expect(now == old && is.due == due && is.flash == was.flash, "a winner who plays on");
        continue;
      }
      Pile pile = old;
      bool landed = false;
      if (was.flash == 1) {
        pile.clear(was.full);
        expect(!pile.full_rows(), "a full line that stays");
      } else if (!(now == old)) {  // the piece has landed
        landed = true;
        const Game::Shape &body = Game::body(was);
        const int row = Game::landing(was);
        for (int y = 0; y < body.h; y++)
          for (int x = 0; x < body.w; x++) {
            if (!body.has(x, y))
              continue;
            if (row + y < 0) {
              expect(is.dead == at, "a piece out of the well");
              continue;
            }
            const bool inside = was.x + x >= 0 && was.x + x < Game::kColumns && row + y < Game::kRows;
            if (!expect(inside, "a piece out of the well"))
              return played;
            expect(pile.cells[row + y][was.x + x] == 0, "a piece over another");
            pile.cells[row + y][was.x + x] = uint8_t(was.piece + 1);
          }
        int full = 0;
        for (int y = 0; y < Game::kRows; y++)
          full += pile.full(y);
        expect(full == lines || is.dead, "a full line that is not told");
        if (full && !is.dead)
          expect(is.flash == Game::kFlash && is.full == pile.full_rows() && now == pile,
                 "full lines that do not shine");
      } else {
        expect(lines == 0, "lines without a piece");
      }
      if (lines) {
        const int kept = std::min(sent_for(lines), due);
        due -= kept;
        launched[side ^ 1] = sent_for(lines) - kept;
        played.fours += lines == 4;
      }
      const bool rises = (was.flash == 1 || (landed && !lines)) && !(is.dead && now == pile);
      const int grey = rises ? std::min(due, Game::kMostRise) : 0;
      played.grey += grey;
      expect(is.due == due - grey, "grey lines that are not counted");
      expect(risen(pile, now, grey), "another pile than what fell and rose");
      // Who loses has no room: its pile goes over the top, or the next piece cannot enter
      int height = 0;
      for (int y = 0; y < Game::kRows; y++) {
        unsigned bits = 0;
        for (int x = 0; x < Game::kColumns; x++)
          bits |= unsigned(now.cells[y][x] != 0) << x;
        expect(bits == is.rows[y], "bits that are not the cells");
        if (bits && !height)
          height = Game::kRows - y;
      }
      expect(height == is.height, "another height");
      expect(is.flash || is.dead || !now.full_rows(), "a full line that stays");
      expect(!is.dead || height >= Game::kRows - 1, "lost with room left");
      if (!game.falling(is))
        continue;
      const Game::Shape &body = Game::body(is);
      for (int y = 0; y < body.h; y++)
        for (int x = 0; x < body.w; x++)
          if (body.has(x, y) && is.y + y >= 0)
            expect(is.x + x >= 0 && is.x + x < Game::kColumns && is.y + y < Game::kRows &&
                       now.cells[is.y + y][is.x + x] == 0,
                   "a piece that falls through another");
    }
    for (int side = 0; side < Game::kSides; side++) {
      flying[side] += launched[side];
      int seen = 0;
      for (int i = 0; i < game.shot_count(); i++)
        seen += game.shot(i).from != side ? game.shot(i).lines : 0;
      expect(seen == flying[side], "grey lines lost on their way");
    }
    expect(lost == (game.over() ? 1 : 0), "over when one has lost, not before");
  }
  expect(game.over() > 0, "a game too long");
  expect(!game.well(game.winner()).dead && game.well(game.winner() ^ 1).dead == game.over(), "a winner who has lost");
  expect(!game.well(game.winner()).flash, "lines that shine for ever");
  return played;
}

// ======================= the games that are shown =======================

// Plays a game to its end; whether it is one to show.
bool shows(Game &game, uint32_t draw) {
  game.begin(draw);
  int fours = 0, behind[Game::kSides] = {};
  while (!game.over() && game.at() < Game::kSlot) {
    game.step();
    for (int i = 0; i < game.event_count(); i++)
      fours += game.event(i).kind == Kind::LINES && game.event(i).lines == 4 && game.event(i).at == game.at() - 1;
    for (int side = 0; side < Game::kSides; side++) {
      const int height = game.well(side).height;
      behind[side] += height >= kHighPile && height - game.well(side ^ 1).height >= kBehind;
    }
  }
  return game.over() >= kFirstEnd && game.over() <= kLastEnd && (fours || behind[game.winner()] >= kLongBehind);
}

// The first draws that give games to show, as many for each side, then mixed: the winner of a game must say nothing of
// the next one.
int choose() {
  constexpr size_t kEach = size_t(kDrawCount / Game::kSides);
  static Game game;
  std::vector<uint32_t> chosen;
  size_t wins[Game::kSides] = {};
  for (uint32_t draw = 1; draw < 65536 && chosen.size() < size_t(kDrawCount); draw++)
    if (shows(game, draw) && wins[game.winner()] < kEach) {
      wins[game.winner()]++;
      chosen.push_back(draw);
    }
  if (chosen.size() < size_t(kDrawCount)) {
    std::printf("Only %d games out of 65535 are fit to be shown: change the rules, or what is asked of a game.\n",
                int(chosen.size()));
    return 1;
  }
  const auto key = [](uint32_t draw) { return megazillo::hash32(draw, 3); };
  std::sort(chosen.begin(), chosen.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
  std::printf("The lines of kDraws, in projects/megazillo/esphome/components/megazillo_effects/blocks_draws.h:\n");
  for (size_t i = 0; i < chosen.size(); i++)
    std::printf("%s%u,%s", i % 16 ? " " : "    ", unsigned(chosen[i]), i % 16 == 15 ? "\n" : "");
  return 0;
}

void check_shown() {
  static Game game;
  int wrong = 0, wins[Game::kSides] = {};
  for (const uint32_t draw : kDraws) {
    wrong += !shows(game, draw);
    wins[game.winner()]++;
  }
  const int twice = kDrawCount - int(std::set<uint32_t>(std::begin(kDraws), std::end(kDraws)).size());
  if (wrong || twice || wins[0] != wins[1]) {
    failures++;
    std::printf("FAIL blocks_game: choose the games again. The rules or the list have changed: %d game(s) of kDraws\n"
                "are not fit to be shown, %d are there twice, and the left wins %d times, the right %d.\n"
                "Run\n"
                "    build/native/zs_blocks_game_test choose\n"
                "and put the lines that it writes in kDraws, in "
                "projects/megazillo/esphome/components/megazillo_effects/blocks_draws.h.\n",
                wrong, twice, wins[0], wins[1]);
  }
  bool whole = true;  // whatever the seed, and from any game on
  for (uint32_t seed = 0; seed < 200; seed++)
    for (const uint32_t from : {0u, 1000u + seed, 0xFFFFFFE0u}) {
      std::set<uint32_t> seen;
      for (uint32_t i = 0; i < uint32_t(kDrawCount); i++)
        seen.insert(draw_of(seed * 7919, from + i));
      whole &= int(seen.size()) == kDrawCount - twice;
    }
  check(whole, "the whole list before a game comes back");
}

// The look, the scenery and the animals of the games, on many displays.
void check_casts() {
  int looks[4] = {}, sceneries[4] = {}, animals[4] = {}, same = 0, count = 0;
  bool change = true, differ = true;
  for (uint32_t seed = 0; seed < 300; seed++) {
    const auto cast_of = [&](uint32_t number) { return BlocksEffect::cast_of(seed * 104729, number); };
    for (const uint32_t from : {0u, 100000u + seed}) {
      BlocksEffect::Cast last = cast_of(from);
      for (uint32_t number = from + 1; number < from + 200; number++) {
        const BlocksEffect::Cast cast = cast_of(number);
        const auto pair = [](const BlocksEffect::Cast &c) { return std::minmax({c.animals[0], c.animals[1]}); };
        change &= cast.look != last.look && cast.scenery != last.scenery && pair(cast) != pair(last);
        differ &= cast.animals[0] != cast.animals[1];
        looks[cast.look]++;
        sceneries[cast.scenery]++;
        animals[cast.animals[0]]++;
        same += cast.look == cast.scenery;
        count++;
        last = cast;
      }
    }
  }
  check(change, "another look, another scenery and other animals in each game");
  check(differ, "two animals that differ");
  bool even = same > count / 5 && same < count * 3 / 10;  // apart from one another
  for (int i = 0; i < 4; i++)
    for (const int seen : {looks[i], sceneries[i], animals[i]})
      even &= seen > count / 5 && seen < count * 3 / 10;
  check(even, "looks, sceneries and animals as often as each other");
}

// ======================= the effect =======================

// The frames of who has seen everything, and those of who comes at a step, with nothing replayed: for one frame here
// and there, and for a while at the seams between two games.
bool drawn_alone(const zilloscope::Params &params, uint32_t seed) {
  constexpr uint64_t kStep = 33;
  constexpr int kEnd = 4 * Game::kSlot + 200;
  zilloscope::Canvas canvas(192, 64), late_canvas(192, 64);
  BlocksEffect effect(params);
  zilloscope::Rng rng(seed);
  effect.start(canvas, rng);
  std::vector<BlocksEffect> late;  // the one that came last, if it goes on
  zilloscope::Rng late_rng(seed);
  for (int n = 0; n < kEnd; n++) {
    effect.render(canvas, uint64_t(n) * kStep, uint32_t(kStep), rng);
    if (n % 101 == 0) {
      late.clear();
      late.emplace_back(params);
      late_rng = zilloscope::Rng(seed);
      late.back().start(late_canvas, late_rng);
      std::fill(late_canvas.data(), late_canvas.data() + 192 * 64 * 3, uint8_t(77));
    }
    if (n % 101 > 0 && n / 101 % 3)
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
  constexpr uint32_t kGames = 3000;
  static Game game, again;
  int wins[Game::kSides] = {}, shortest = Game::kSlot, longest = 0, events = 0, shots = 0, fours = 0, grey = 0;
  for (uint32_t draw = 0; draw < kGames; draw++) {
    game.begin(draw);
    const Played played = play(game);
    if (!played.fault.empty() && failures++ < 10)
      std::printf("FAIL draw %u: %s\n", unsigned(draw), played.fault.c_str());
    wins[game.winner()]++;
    shortest = std::min(shortest, game.over());
    longest = std::max(longest, game.over());
    events = std::max(events, played.events);
    shots = std::max(shots, played.shots);
    fours += played.fours;
    grey += played.grey;
  }
  check(std::abs(wins[0] - wins[1]) < int(kGames) / 10, "both sides win about as often");
  check(longest < Game::kSlot - 100, "a winner who is not seen");
  check(events < 16 && shots < 4, "room for all that happens");

  // A game depends on nothing but its draw, whatever was played before in the same object.
  game.begin(5);
  again = Game();
  again.begin(5);
  bool same = true;
  for (int n = 0; n < Game::kSlot; n++) {
    game.step();
    again.step();
    same &= game.over() == again.over() && game.winner() == again.winner() && game.event_count() == again.event_count();
    for (int side = 0; side < Game::kSides; side++) {
      const Game::Well &a = game.well(side), &b = again.well(side);
      same &= Pile::of(a) == Pile::of(b) && a.piece == b.piece && a.x == b.x && a.y == b.y && a.turn == b.turn &&
              a.due == b.due && a.next == b.next;
    }
  }
  check(same, "the same game from the same draw");

  check_shown();
  check_casts();
  check(drawn_alone({}, 11) && drawn_alone({}, 12), "a frame drawn alone");
  check(drawn_alone({{"blocks", "wood"}, {"scene", "candy"}}, 13), "a frame drawn alone, in one look");
  check(drawn_alone({{"speed", "2.5"}}, 14), "a frame drawn alone, faster");

  std::printf("%u games, over between the steps %d and %d of %d, wins %d %d; %d fours, %d grey lines; at "
              "most %d events and %d shots at once; %d games shown: %d failure(s), %d bytes\n",
              unsigned(kGames), shortest, longest, Game::kSlot, wins[0], wins[1], fours, grey, events, shots, kDrawCount,
              failures, int(sizeof(Game)));
  return failures ? 1 : 0;
}
