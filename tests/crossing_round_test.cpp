// The rounds of Megazillo's crossing (megazillo_effects/crossing_round.h), played from their draws and looked at from
// outside, with the drawings where they are on the display: a lane never jumps and nothing overlaps on it; nobody
// stands on water without something under it, nor under a vehicle, nor in a tree; the signals blink before a train;
// the same round comes out of the same draw. In those that are shown (crossing_draws.h), for every place and every
// number of animals, everybody gets home in good time. Then the effect (crossing.h): a frame drawn alone is the one of
// who has seen everything.
//     zs_crossing_round_test choose
// chooses the rounds again after a change of the rules, and writes the lines of kDraws.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "../projects/megazillo/esphome/components/megazillo_effects/crossing.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/crossing_art.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/crossing_draws.h"
#include "../projects/megazillo/esphome/components/megazillo_effects/tour.h"

using megazillo::CrossingEffect;
using megazillo::CrossingRound;
using namespace megazillo::crossing;

namespace {

using Round = CrossingRound;
using Ground = Round::Ground;

int failures = 0;

void check(bool ok, const char *what) {
  if (!ok) {
    failures++;
    std::printf("FAIL %s\n", what);
  }
}

// ======================= the rules =======================

// Where the drawing of a thing starts and ends on the display at a step, in pixels.
struct Reach {
  int from, to;  // to: the first pixel after it
};
Reach reach_of(const Round::Lane &lane, const Round::Thing &thing, int t) {
  const int from = Round::where(lane, thing, t);
  return {from, from + kRides[thing.ride].w};
}

// The lanes of a round, at every step: the first fault, empty when none.
std::string watch_lanes(const Round &round) {
  bool soil_only = true;
  for (int i = 0; i < Round::kLanes; i++) {
    const Round::Lane &lane = round.lane(i);
    const auto fault = [&](const char *what, int t) {
      return std::string(what) + ", lane " + std::to_string(i) + ", step " + std::to_string(t);
    };
    soil_only &= lane.ground == Ground::SOIL;
    if (lane.ground == Ground::SOIL) {
      if (lane.thing_count)
        return fault("something that moves on soil", 0);
      continue;
    }
    if (i == 0 || i == Round::kLanes - 1)
      return fault("no soil to start from, or at home", 0);
    if (!lane.speed || !lane.thing_count || lane.thing_count > Round::Lane::kMostThings ||
        lane.loop > (lane.ground == Ground::RAILS ? 32767 : Round::Lane::kLongest))
      return fault("a lane that is not one", 0);
    for (int a = 0; a < lane.thing_count; a++) {  // around the loop, one after the other
      const Round::Thing &one = lane.things[a], &next = lane.things[(a + 1) % lane.thing_count];
      const int after = ((next.at - one.at) % lane.loop + lane.loop) % lane.loop;
      const bool first_after = lane.ground != Ground::RAILS || lane.speed > 0;  // a train that goes up: backwards
      if (first_after && after < kRides[one.ride].w)
        return fault("two that overlap on the loop", 0);
      if (one.length < kRides[one.ride].w)
        return fault("longer than it says", 0);
    }
    bool warned = true;  // a train may be there at the start
    int since = 0;
    for (int t = 0; t < Round::kSlot; t++) {
      bool train = false;
      for (int a = 0; a < lane.thing_count; a++) {
        const Reach is = reach_of(lane, lane.things[a], t), then = reach_of(lane, lane.things[a], t + 1);
        const int by = Round::moved(lane, t + 1) - Round::moved(lane, t);
        const bool seen = is.to > 0 && is.from < Round::kSpan, seen_then = then.to > 0 && then.from < Round::kSpan;
        // It goes on by as much as its lane, or it comes back at the other end once nothing of it is seen.
        const bool goes_on = then.from - is.from == by;
        const bool leaves = is.from + by >= Round::kSpan || is.to + by <= 0;
        const bool comes = then.from - by >= Round::kSpan || then.to - by <= 0;
        if (!goes_on && ((seen && !leaves) || (seen_then && !comes)))
          return fault("a lane that jumps", t);
        if (by * lane.speed < 0 || std::abs(by) > std::abs(lane.speed) / Round::kOne + 1)
          return fault("another pace than its own", t);
        train |= seen;
        for (int b = a + 1; b < lane.thing_count; b++) {
          const Reach other = reach_of(lane, lane.things[b], t);
          if (seen && other.to > 0 && other.from < Round::kSpan && is.from < other.to && other.from < is.to)
            return fault("two that overlap", t);
        }
      }
      if (lane.ground != Ground::RAILS)
        continue;
      const bool blinks = Round::train_comes_in(lane, t) < 50;
      since = blinks ? since + 1 : 0;
      if (train && !blinks)
        return fault("a train without its signals", t);
      if (train && !warned && since < 45)
        return fault("signals too late", t);
      warned = train || (warned && blinks);
    }
  }
  return soil_only ? "nothing to cross" : "";
}

struct Played {
  std::string fault;
  int looks{0}, events{0}, longest_stay{0}, longest_pair{0};
};

// Plays a round to its end. Each animal, on its feet or in the air, is compared with what is drawn around it.
Played play(Round &round) {
  Played played;
  int pairs[Round::kMost][Round::kMost] = {}, stays[Round::kMost] = {}, last_lane[Round::kMost] = {};
  int homes[Round::kMost] = {}, home = 0;
  while (round.at() < Round::kSlot && played.fault.empty()) {
    const int t = round.at();
    round.step();
    const auto expect = [&](bool ok, const char *what, int who) {
      if (!ok && played.fault.empty())
        played.fault = std::string(what) + ", animal " + std::to_string(who) + ", step " + std::to_string(t);
    };
    played.looks = std::max(played.looks, round.looks());
    played.events = std::max(played.events, round.event_count());
    home = 0;
    for (int i = 0; i < round.animal_count(); i++) {
      const Round::Animal &animal = round.animal(i);
      home += animal.homes;
      expect(animal.homes >= homes[i] && animal.homes <= round.trips(), "a trip that is lost", i);
      homes[i] = animal.homes;
      expect(animal.lane >= 0 && animal.lane < Round::kLanes, "out of the lanes", i);
      expect(std::abs(animal.lane - last_lane[i]) <= 1 || animal.lane == 0, "two lanes at once", i);
      last_lane[i] = animal.lane;
      expect(!animal.home || animal.lane == Round::kLanes - 1, "at home somewhere else", i);
      const auto on_the_way = [t](const Round::Animal &one) { return t >= one.starts && !one.home && !one.bumped; };
      stays[i] = on_the_way(animal) && !animal.hopped ? stays[i] + 1 : 0;
      played.longest_stay = std::max(played.longest_stay, stays[i]);
      for (int k = 0; k < i; k++) {  // two drawn one over the other
        const Round::Animal &other = round.animal(k);
        const bool as_one = on_the_way(animal) && on_the_way(other) && animal.lane == other.lane &&
                            std::abs(animal.at - other.at) < 7 * Round::kOne;
        pairs[i][k] = as_one ? pairs[i][k] + 1 : 0;
        played.longest_pair = std::max(played.longest_pair, pairs[i][k]);
      }
      expect(!animal.bumped || t - animal.bumped <= Round::kFlight, "a flight without an end", i);
      if (animal.bumped || t < animal.starts)
        continue;
      // Its middle, and the lane it is over.
      const int since = animal.hopped ? t - animal.hopped : 0;
      const bool over_next = since > Round::kTakeOff;
      const Round::Lane &lane = round.lane(over_next ? animal.to : animal.lane);
      const float middle = float(animal.at) / Round::kOne + float(over_next ? animal.aside : 0);
      expect(middle > 0 && middle < Round::kSpan, "out of the display", i);
      if (lane.ground == Ground::WATER && !animal.hopped) {
        bool carried = false;
        for (int k = 0; k < lane.thing_count; k++) {
          const Reach reach = reach_of(lane, lane.things[k], t);
          carried |= middle >= float(reach.from) - 1 && middle <= float(reach.to) + 1;
        }
        expect(carried, "on the water with nothing under it", i);
      } else if (lane.ground == Ground::ROAD || lane.ground == Ground::RAILS) {
        for (int k = 0; k < lane.thing_count; k++) {
          const Reach reach = reach_of(lane, lane.things[k], t);
          expect(middle < float(reach.from) - 3 || middle > float(reach.to) + 3, "under a vehicle", i);
        }
      } else if (lane.ground == Ground::SOIL && !animal.hopped) {
        for (int k = 0; k < lane.tree_count; k++)
          expect(std::abs(middle - float(lane.trees[k])) > 9, "in a tree", i);
      }
    }
    expect((home == round.animal_count() * round.trips()) == (round.end() > 0), "over when all are home only", 0);
  }
  return played;
}

// Whether two rounds are at the same point.
bool same_state(const Round &a, const Round &b) {
  bool same = a.at() == b.at() && a.end() == b.end() && a.event_count() == b.event_count() && a.bumps() == b.bumps();
  for (int i = 0; i < a.animal_count(); i++) {
    const Round::Animal &one = a.animal(i), &other = b.animal(i);
    same &= one.kind == other.kind && one.lane == other.lane && one.at == other.at && one.hopped == other.hopped &&
            one.bumped == other.bumped && one.home == other.home;
  }
  return same;
}

// ======================= the rounds that are shown =======================

// Plays a round to its end; whether it is one to show.
bool shows(Round &round, int place, int animals, uint32_t draw) {
  round.begin(place, animals, draw);
  int roads = 0, water = 0;
  for (int i = 0; i < Round::kLanes; i++) {
    roads += round.lane(i).ground == Ground::ROAD;
    water += round.lane(i).ground == Ground::WATER;
  }
  if (roads < kLeastRoads || water < kLeastRivers)
    return false;
  const Played played = play(round);
  return played.fault.empty() && round.end() >= kFirstEnd && round.end() <= kLastEnd &&
         played.looks <= kMostLooks && played.longest_stay <= kLongestStay && played.longest_pair <= kLongestPair &&
         round.bumps() <= kMostBumps;
}

// The first draws that give rounds to show, with as many bumps as wanted, then mixed.
int choose() {
  static Round round;
  std::string lines;
  for (int place = 0; place < kPlaceCount; place++) {
    lines += std::string("    {  // ") + kPlaces[place].name + ": one animal, two...\n";
    for (int animals = 1; animals <= Round::kMost; animals++) {
      std::vector<uint32_t> chosen;
      int left[2] = {kDrawCount - kBumped, kBumped};  // without a bump, with one
      for (uint32_t draw = 1; draw < 65536 && left[0] + left[1]; draw++)
        if (shows(round, place, animals, draw) && left[round.bumps() > 0]) {
          left[round.bumps() > 0]--;
          chosen.push_back(draw);
        }
      if (left[0] + left[1]) {
        std::printf("%s, %d animal(s): only %d rounds out of 65535 are fit to be shown. Change the rules, or what is "
                    "asked of a round.\n",
                    kPlaces[place].name, animals, int(chosen.size()));
        return 1;
      }
      const auto key = [](uint32_t draw) { return megazillo::hash32(draw, 3); };
      std::sort(chosen.begin(), chosen.end(), [&](uint32_t a, uint32_t b) { return key(a) < key(b); });
      lines += "        {";
      for (size_t i = 0; i < chosen.size(); i++)
        lines += (i ? ", " : "") + std::to_string(chosen[i]);
      lines += "},\n";
    }
    lines += "    },\n";
  }
  std::printf("The lines of kDraws, in projects/megazillo/esphome/components/megazillo_effects/crossing_draws.h:\n%s",
              lines.c_str());
  return 0;
}

void check_shown() {
  static Round round;
  int wrong = 0, twice = 0, uneven = 0, first = Round::kSlot, last = 0, looks = 0;
  for (int place = 0; place < kPlaceCount; place++)
    for (int animals = 1; animals <= Round::kMost; animals++) {
      const uint16_t(&draws)[kDrawCount] = kDraws[place][animals - 1];
      int bumped = 0;
      for (const uint32_t draw : draws) {
        const bool fits = shows(round, place, animals, draw);
        if (!fits && !wrong++)
          std::printf("%s, %d animal(s), draw %u: %s\n", kPlaces[place].name, animals, unsigned(draw),
                      round.end() ? "not one to show" : "not everybody is home");
        bumped += round.bumps() > 0;
        first = std::min(first, round.end());
        last = std::max(last, round.end());
        looks += round.looks();
      }
      uneven += bumped != kBumped;
      twice += kDrawCount - int(std::set<uint32_t>(std::begin(draws), std::end(draws)).size());
    }
  if (wrong || twice || uneven) {
    failures++;
    std::printf("FAIL crossing_round: choose the rounds again. The rules, a length or the list have changed: %d\n"
                "round(s) of kDraws are not fit to be shown, %d are there twice, %d list(s) have another number of "
                "bumps.\n"
                "Run\n"
                "    build/native/zs_crossing_round_test choose\n"
                "and put the lines that it writes in kDraws, in "
                "projects/megazillo/esphome/components/megazillo_effects/crossing_draws.h.\n",
                wrong, twice, uneven);
  }
  std::printf("%d rounds shown, all home between the steps %d and %d of %d\n", kPlaceCount * Round::kMost * kDrawCount,
              first, last, Round::kSlot);
}

// What the rounds of a display are, one after the other.
void check_bills() {
  constexpr int kTour = megazillo::kTour;
  int seen[Round::kMost + 1] = {}, count = 0;
  bool change = true, in_turn = true, stay = true, whole = true;
  for (uint32_t seed = 0; seed < 300; seed++)
    for (const uint32_t from : {0u, 100000u + seed}) {
      CrossingEffect::Bill last = CrossingEffect::bill_of(seed * 104729, from, kTour, 0);
      for (uint32_t number = from + 1; number < from + 200; number++) {
        const CrossingEffect::Bill bill = CrossingEffect::bill_of(seed * 104729, number, kTour, 0);
        change &= bill.animals != last.animals && bill.animals >= 1 && bill.animals <= Round::kMost;
        in_turn &= bill.place == (last.place + 1) % kPlaceCount;
        seen[bill.animals]++;
        count++;
        last = bill;
      }
      const int place = int(seed % uint32_t(kPlaceCount)), animals = int(1 + seed % uint32_t(Round::kMost));
      std::set<uint32_t> here, in_tour;
      for (uint32_t i = 0; i < uint32_t(kDrawCount); i++) {
        const CrossingEffect::Bill bill = CrossingEffect::bill_of(seed, from + i, place, animals);
        stay &= bill.place == place && bill.animals == animals;
        here.insert(bill.draw);
        in_tour.insert(CrossingEffect::bill_of(seed, from + i * uint32_t(kPlaceCount), kTour, animals).draw);
      }
      whole &= int(here.size()) == kDrawCount && int(in_tour.size()) == kDrawCount;
    }
  check(change, "another number of animals each round, 1 to 10");
  check(in_turn, "the places in turn");
  check(stay, "the place and the number that the options name");
  check(whole, "the whole list before a round comes back");
  bool even = true;
  for (int animals = 1; animals <= Round::kMost; animals++)
    even &= seen[animals] > count / 13 && seen[animals] < count / 8;
  check(even, "every number of animals about as often");
}

// ======================= the effect =======================

// The frames of who has seen everything, and those of who comes at a step, with nothing replayed: for one frame here
// and there, and for a while at the seams between two rounds.
bool drawn_alone(const zilloscope::Params &params, uint32_t seed) {
  constexpr uint64_t kStep = 33;
  constexpr int kEnd = 3 * Round::kSlot + 200;
  zilloscope::Canvas canvas(192, 64), late_canvas(192, 64);
  CrossingEffect effect(params);
  zilloscope::Rng rng(seed);
  effect.start(canvas, rng);
  std::vector<CrossingEffect> late;  // the one that came last, if it goes on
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
  constexpr uint32_t kRounds = 25;  // for each place and each number of animals
  static Round round, again;
  int home = 0, count = 0, bumps = 0, events = 0, looks = 0;
  bool same = true;
  for (int place = 0; place < kPlaceCount; place++)
    for (int animals = 1; animals <= Round::kMost; animals++)
      for (uint32_t draw = 0; draw < kRounds; draw++) {
        round.begin(place, animals, draw);
        std::string fault = watch_lanes(round);
        const Played played = play(round);
        if (fault.empty())
          fault = played.fault;
        if (!fault.empty() && failures++ < 10)
          std::printf("FAIL %s, %d animal(s), draw %u: %s\n", kPlaces[place].name, animals, unsigned(draw),
                      fault.c_str());
        count++;
        home += round.end() > 0;
        bumps += round.bumps();
        events = std::max(events, played.events);
        looks = std::max(looks, played.looks);
        // A round depends on nothing but its draw, whatever was played before in the same object.
        if (draw % 8)
          continue;
        again.begin(3 - place, 11 - animals, draw + 1);
        again.begin(place, animals, draw);
        round.begin(place, animals, draw);
        for (int n = 0; n < Round::kSlot; n++) {
          round.step();
          again.step();
          same &= same_state(round, again);
        }
      }
  check(same, "the same round from the same draw");
  check(home > count * 8 / 10, "most rounds end well, whatever the draw");
  check(bumps > count / 4, "somebody bumped now and then");
  check(events < 64, "room for all that happens");

  check_shown();
  check_bills();
  check(drawn_alone({}, 11) && drawn_alone({}, 12), "a frame drawn alone");
  check(drawn_alone({{"place", "city"}, {"animals", "10"}}, 13), "a frame drawn alone, ten in the city");
  check(drawn_alone({{"place", "winter"}, {"animals", "1"}, {"hud", "false"}}, 14), "a frame drawn alone, in the snow");
  check(drawn_alone({{"speed", "2.5"}}, 15), "a frame drawn alone, faster");

  std::printf("%d rounds, %d where all are home, %d bumps; at most %d events at once and %d places looked at in a "
              "step: %d failure(s), %d bytes\n",
              count, home, bumps, events, looks, failures, int(sizeof(Round)));
  return failures ? 1 : 0;
}
